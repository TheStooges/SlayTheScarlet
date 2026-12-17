/* Each player's deck changes between matches, online: sent by the players' mods, and shown to a
 * spectator.
 *
 * A player with a run in use sends its deck change as soon as it is made (peers.h delivers it to every
 * machine with the mod), so a spectator sees it while the players are still choosing: the players' own
 * Deck changes screen opens over its loading screen (changes_screen.cpp, ST_WATCH). A spectator also receives
 * both players' decks in each GAME_MATCH, with the match's number, and works the changes out from those.
 * That comparison is the fallback, drawn here as small cards under each player's HP bar at the start of
 * the match, only for a player whose change did not arrive: it works whether the players have the mod
 * or not. Everything here only draws or sends the mod's own packets, so it cannot change the match.
 *
 * A spectator is sometimes sent back to the last match to catch up on it, so the notice is tied to
 * the match the spectator is watching (the number in its replay requests, which counts the same way as
 * GAME_MATCH), not to the battle scene starting. */
#include <string.h>
#include "internal.h"
#include "peers.h"
#include "spectator.h"

/* How long the start-of-match notice stays, from when the match it belongs to is first shown, and how
 * long of that it takes to fade. Real time, as it only draws. */
#define NOTICE_MS 8000
#define NOTICE_FADE_MS 1000
/* Cards per side: each copy that came in or left is a card of its own, at half size, under that
 * player's half of the screen. What came in comes first and what left after it, on one row of 8, as a
 * reward swaps at most 4 copies. More (owed rewards, or a different deck slot) continue to further rows. */
#define NOTICE_CARDS 16
#define NOTICE_ROW_CARDS 8
#define NOTICE_TOP 61
#define NOTICE_GAP 4
#define NOTICE_MARGIN 11

typedef struct {
    int character;
    sts_deck deck;
} side_deck;

/* One side's change, for the notice. */
typedef struct {
    int has;
    int character;
    int match;
    sts_deck added;
    sts_deck removed;
} side_change;

/* Packets arrive on another thread from the one that draws. */
static CRITICAL_SECTION g_lock;

/* The last GAME_MATCH with both decks (a spectator's), and its match number (-1 before any). */
static side_deck g_last[2];
static int g_last_match = -1;

/* What each side's deck gained and lost by the last GAME_MATCH, worked out from the decks. */
static side_change g_compared[2];
/* The newest change each side's player sent. */
static side_change g_received[2];
/* Why no change of a side will come, from the status sent at the start of a battle, and the match it is
 * for (as side_change's match). PEER_CHANGE_CARDS when none has come. */
typedef struct {
    peer_change_kind kind;
    int match;
} side_status;
static side_status g_side_status[2];
/* Counts up whenever either of those changes, so the notice is rebuilt. */
static int g_content_serial = 0;

/* The match the spectator is asking inputs for, which is the one on screen. */
static int g_watching_match = -1;

/* A player's own deck in the last GAME_MATCH it sent, the starting point of its next change. Between the
 * players GAME_MATCH's match byte does not count up, so matches are counted here: one sent more than
 * GAME_MATCH_RESEND_MS after the last is a new match, not a resend. */
#define GAME_MATCH_RESEND_MS 2000
static int g_own_known = 0;
static int g_own_was_run_deck = 0;
static int g_own_side = 0;
static int g_own_match = 0;
static DWORD g_own_sent_at = 0;
static sts_deck g_own_deck;
/* The opponent's change since the last match, for a player sharing with them, and whether they have
 * finished with the screen after it. Cleared when the next battle starts: the first GAME_MATCH goes
 * out at character select, before any match has been played, so it cannot mark the start. */
static side_change g_opponent;
static int g_opponent_finished = 0;
/* This player's own change: the serial of the newest sent, and whether the finished one has gone. */
static int g_serial = 0;
static int g_finished_sent = 0;
/* A battle has started since that was cleared, so there is a match to be finished with. */
static int g_match_played = 0;
/* When the opponent last left the screen after a match (Giuroll's 0x6E, which the game sends on
 * leaving it, also by Esc on the win quote), or 0. */
static volatile LONG g_opponent_left_at = 0;

void spectator_install() {
    InitializeCriticalSection(&g_lock);
}

/* One side of GAME_MATCH: u8 character, u8 skin, u8 deck slot, u8 card count, u16 cards[count], u8
 * buttons. Returns the offset after it, or -1 if it does not fit. */
static int read_side(const unsigned char *packet, int len, int offset, side_deck *side) {
    int count;
    int wau;

    if (offset + 4 > len)
        return -1;
    side->character = packet[offset];
    count = packet[offset + 3];
    offset += 4;
    if (offset + count * 2 + 1 > len)
        return -1;
    sts_deck_clear(&side->deck);
    for (wau = 0; wau < count; wau++)
        sts_deck_add(&side->deck, (uint16_t)(packet[offset + wau * 2] | (packet[offset + wau * 2 + 1] << 8)));
    return offset + count * 2 + 1;
}

/* Both sides and the match number of a GAME_MATCH. Returns the match number, or -1. */
static int read_game_match(const unsigned char *packet, int len, side_deck sides[2]) {
    int offset = read_side(packet, len, 2, &sides[0]);

    if (offset >= 0)
        offset = read_side(packet, len, offset, &sides[1]);
    if (offset < 0 || offset + 7 > len)
        return -1;
    return packet[offset + 6];
}

static void log_ids(const char *what, const sts_deck *deck) {
    char text[STS_MAX_DECK * 6 + 1];
    size_t used = 0;
    int wau;

    text[0] = 0;
    for (wau = 0; wau < deck->count; wau++)
        used += (size_t)format_bounded(text + used, sizeof text - used, " %u", (unsigned)deck->ids[wau]);
    slog("   %s:%s", what, deck->count ? text : " none");
}

void spectator_on_match(const unsigned char *packet, int len) {
    side_deck sides[2];
    int match;
    int side;

    match = read_game_match(packet, len, sides);
    /* Between the players, each GAME_MATCH holds only the sender's deck. A spectator's holds both. */
    if (match < 0 || sides[0].deck.count == 0 || sides[1].deck.count == 0)
        return;

    EnterCriticalSection(&g_lock);
    /* GAME_MATCH is sent again until acknowledged, and passed on to other spectators. */
    if (match != g_last_match) {
        /* Only the match straight after the last one has changes to show. Anything else is a new set of
         * players, or a spectator that joined late. */
        int follows = g_last_match >= 0 && match == ((g_last_match + 1) & 0xFF);

        for (side = 0; side < 2; side++) {
            side_change *compared = &g_compared[side];

            compared->has = 0;
            compared->match = match;
            compared->character = sides[side].character;
            if (!follows || g_last[side].character != sides[side].character)
                continue;
            sts_deck_changes(&g_last[side].deck, &sides[side].deck, &compared->added, &compared->removed);
            compared->has = compared->added.count > 0 || compared->removed.count > 0;
            if (compared->has) {
                slog("spectator: match %d, %s (character %d) deck changed", match, side ? "right" : "left",
                     sides[side].character);
                log_ids("in", &compared->added);
                log_ids("out", &compared->removed);
            }
        }
        /* A change or status that came before the spectator knew any match number belongs to this match. */
        for (side = 0; side < 2; side++) {
            if (g_received[side].has && g_received[side].match < 0)
                g_received[side].match = match;
            if (g_side_status[side].kind != PEER_CHANGE_CARDS && g_side_status[side].match < 0)
                g_side_status[side].match = match;
        }
        g_last[0] = sides[0];
        g_last[1] = sides[1];
        g_last_match = match;
        g_content_serial++;
    }
    LeaveCriticalSection(&g_lock);
}

void spectator_on_sent_match(const unsigned char *packet, int len) {
    side_deck sides[2];
    DWORD now = GetTickCount();
    int side;

    if (SokuLib::mainMode != SokuLib::BATTLE_MODE_VSCLIENT && SokuLib::mainMode != SokuLib::BATTLE_MODE_VSSERVER)
        return;
    /* mainMode 4 (VSCLIENT in SokuLib's names) is the host. Its deck is the first side. */
    side = SokuLib::mainMode == SokuLib::BATTLE_MODE_VSCLIENT ? 0 : 1;
    if (read_game_match(packet, len, sides) < 0 || sides[side].deck.count == 0)
        return;
    EnterCriticalSection(&g_lock);
    if (!g_own_known || now - g_own_sent_at > GAME_MATCH_RESEND_MS) {
        g_own_known = 1;
        g_own_side = side;
        g_own_match++;
        g_own_deck = sides[side].deck;
        /* The character byte of a client's own side can be junk, so the deck itself says whether the
         * match was played with the run deck. */
        g_own_was_run_deck = deck_is_active(sides[side].deck.ids, sides[side].deck.count);
    }
    g_own_sent_at = now;
    LeaveCriticalSection(&g_lock);
}

void spectator_on_replay_request(int match) {
    EnterCriticalSection(&g_lock);
    g_watching_match = match;
    LeaveCriticalSection(&g_lock);
}

void changes_on_connection_end() {
    EnterCriticalSection(&g_lock);
    /* The deck this player last played was this connection's: measured against it, a run deck changed
     * in between (a new draft) would be sent as a change. The next GAME_MATCH sets it again. */
    g_own_known = 0;
    g_own_was_run_deck = 0;
    memset(&g_opponent, 0, sizeof g_opponent);
    g_opponent_finished = 0;
    g_finished_sent = 0;
    g_match_played = 0;
    /* A spectator's record of the players and their changes, which a new pair does not follow on from. */
    g_last_match = -1;
    memset(g_compared, 0, sizeof g_compared);
    memset(g_received, 0, sizeof g_received);
    memset(g_side_status, 0, sizeof g_side_status);
    g_content_serial++;
    LeaveCriticalSection(&g_lock);
    slog("changes: the connection is over, so its deck changes are forgotten");
}

/* The match a change arriving now goes with. A spectator numbers matches by its own GAME_MATCH, which
 * counts (and arrives just before each battle, long before a reward). -1 before any: shown on the next
 * one. Call with the lock held. */
static int arriving_change_match() {
    return g_last_match >= 0 ? (g_last_match + 1) & 0xFF : -1;
}

void changes_on_received(const peer_deck_change *change) {
    side_change *received = &g_received[change->side];

    if (change->kind != PEER_CHANGE_CARDS) {
        EnterCriticalSection(&g_lock);
        g_side_status[change->side].kind = change->kind;
        g_side_status[change->side].match = arriving_change_match();
        LeaveCriticalSection(&g_lock);
        return;
    }
    EnterCriticalSection(&g_lock);
    /* A player's opponent: kept for the screen after the match, if both share. */
    if ((SokuLib::mainMode == SokuLib::BATTLE_MODE_VSCLIENT || SokuLib::mainMode == SokuLib::BATTLE_MODE_VSSERVER)
        && g_own_known && change->side != g_own_side) {
        g_opponent.has = change->added.count > 0 || change->removed.count > 0;
        g_opponent.character = change->character;
        g_opponent.added = change->added;
        g_opponent.removed = change->removed;
        if (change->finished)
            g_opponent_finished = 1;
    }
    received->has = change->added.count > 0 || change->removed.count > 0;
    received->character = change->character;
    received->match = arriving_change_match();
    received->added = change->added;
    received->removed = change->removed;
    g_content_serial++;
    LeaveCriticalSection(&g_lock);
    log_ids("in", &change->added);
    log_ids("out", &change->removed);
}

static int online_player() {
    return SokuLib::mainMode == SokuLib::BATTLE_MODE_VSCLIENT || SokuLib::mainMode == SokuLib::BATTLE_MODE_VSSERVER;
}

int share_active() {
    return online_player() && g_settings.share_changes && peers_opponent_shares();
}

int share_opponent_finished() {
    int finished;

    EnterCriticalSection(&g_lock);
    finished = g_opponent_finished;
    LeaveCriticalSection(&g_lock);
    return finished;
}

int share_opponent_change(int *character, sts_deck *added, sts_deck *removed) {
    int has;

    EnterCriticalSection(&g_lock);
    has = g_opponent.has;
    *character = g_opponent.character;
    *added = g_opponent.added;
    *removed = g_opponent.removed;
    LeaveCriticalSection(&g_lock);
    return has;
}

/* The character a change is sent with: the run deck's, or 0 if none is in use. */
static int own_character() {
    int character = run_deck_character();

    return character < 0 ? 0 : character;
}

/* This player's whole change since the last match: none if it was not played with the run deck. */
static void own_change(sts_deck *added, sts_deck *removed, int *side, int *match) {
    sts_deck own_deck;
    sts_deck run_deck;
    int was_run_deck;

    EnterCriticalSection(&g_lock);
    own_deck = g_own_deck;
    was_run_deck = g_own_known && g_own_was_run_deck;
    *side = g_own_side;
    *match = g_own_match;
    LeaveCriticalSection(&g_lock);
    sts_deck_clear(added);
    sts_deck_clear(removed);
    if (was_run_deck && g_player == 0 && run_deck_cards(&run_deck))
        sts_deck_changes(&own_deck, &run_deck, added, removed);
}

void share_note_opponent_left() {
    DWORD now = GetTickCount();

    InterlockedExchange(&g_opponent_left_at, (LONG)(now ? now : 1));
}

int share_opponent_left_since(DWORD since, DWORD grace) {
    DWORD left_at = (DWORD)g_opponent_left_at;

    return left_at && (LONG)(left_at - since) >= 0 && GetTickCount() - left_at >= grace;
}

int share_own_side() {
    return SokuLib::mainMode == SokuLib::BATTLE_MODE_VSCLIENT ? 0 : 1;
}

void share_profile_name(int side, char *name, size_t size) {
    name[0] = 0;
    if (size == 0)
        return;
    __try {
        SokuLib::NetObject &net = SokuLib::getNetObject();

        format_bounded(name, size, "%s", side ? net.profile2name : net.profile1name);
    }
    __except (EXCEPTION_EXECUTE_HANDLER) {
        name[0] = 0;
    }
}

void share_opponent_name(char *name, size_t size) {
    share_profile_name(1 - share_own_side(), name, size);
}

int share_own_change(int *character, sts_deck *added, sts_deck *removed) {
    int side;
    int match;

    own_change(added, removed, &side, &match);
    *character = own_character();
    return added->count > 0 || removed->count > 0;
}

void share_send_finished() {
    peer_deck_change change;
    int match;

    if (!share_active() || g_finished_sent || !g_own_known || !g_match_played)
        return;
    g_finished_sent = 1;
    memset(&change, 0, sizeof change);
    own_change(&change.added, &change.removed, &change.side, &match);
    change.character = own_character();
    g_serial = (g_serial + 1) & 0xFF;
    change.serial = g_serial;
    change.opponent_may_see = 1;
    change.finished = 1;
    slog("changes: finished with the screen after match %d (counted since the game started), "
         "sending change %d (%d in, %d out)", match, change.serial, change.added.count, change.removed.count);
    peers_send_change(&change);
}

/* At the start of each battle, for spectators: if this match is not played with the run deck, no change
 * of this player's will come after it, and the same for an opponent without the mod, so say so. Without
 * it, a spectator's screen could only say that no change has come yet. */
static void send_match_status() {
    static int opponent_serial = 0;
    peer_deck_change status;
    int known;
    int side;
    int was_run_deck;

    EnterCriticalSection(&g_lock);
    known = g_own_known;
    side = g_own_side;
    was_run_deck = g_own_was_run_deck;
    LeaveCriticalSection(&g_lock);
    if (!known)
        return;
    if (!was_run_deck) {
        memset(&status, 0, sizeof status);
        status.kind = PEER_STATUS_NO_RUN_DECK;
        status.side = side;
        g_serial = (g_serial + 1) & 0xFF;
        status.serial = g_serial;
        slog("changes: this match is not played with the run deck, so spectators are told no change will come");
        peers_send_change(&status);
    }
    if (peers_opponent_lacks_mod()) {
        memset(&status, 0, sizeof status);
        status.kind = PEER_STATUS_NO_MOD;
        status.side = 1 - side;
        opponent_serial = (opponent_serial + 1) & 0xFF;
        status.serial = opponent_serial;
        slog("changes: the opponent does not have the mod, so spectators are told no change of theirs will come");
        peers_send_change(&status);
    }
}

/* Every frame online: once a reward has changed the run deck, the change since the last match goes to
 * the other machines with the mod. Taking an owed reward as well sends a newer change covering both. */
void spectator_player_frame(int at_select) {
    static sts_deck announced;
    static int announced_match = -1;
    static int last_at_select = 1;
    sts_deck own_deck;
    sts_deck run_deck;
    sts_deck added;
    sts_deck removed;
    sts_deck since;
    peer_deck_change change;
    int own_match;
    int own_side;
    int was_run_deck;

    if (!online_player())
        return;
    /* A battle starting is a new match: what the opponent sent about the last one is done with. */
    if (!at_select && last_at_select) {
        EnterCriticalSection(&g_lock);
        memset(&g_opponent, 0, sizeof g_opponent);
        g_opponent_finished = 0;
        g_finished_sent = 0;
        g_match_played = 1;
        LeaveCriticalSection(&g_lock);
        send_match_status();
    }
    last_at_select = at_select;
    /* A player who saw the game's own list after the match (not a run match) is done by now. */
    if (at_select)
        share_send_finished();
    if (g_player != 0 || !run_deck_cards(&run_deck))
        return;
    EnterCriticalSection(&g_lock);
    if (!g_own_known) {
        LeaveCriticalSection(&g_lock);
        return;
    }
    own_deck = g_own_deck;
    own_match = g_own_match;
    own_side = g_own_side;
    was_run_deck = g_own_was_run_deck;
    LeaveCriticalSection(&g_lock);
    if (!was_run_deck)
        return;
    /* What has been sent since that match was played, or the deck it was played with. */
    if (announced_match != own_match) {
        announced = own_deck;
        announced_match = own_match;
    }
    sts_deck_changes(&announced, &run_deck, &added, &since);
    if (!added.count && !since.count)
        return;
    announced = run_deck;

    sts_deck_changes(&own_deck, &run_deck, &added, &removed);
    if (!added.count && !removed.count)
        return;
    memset(&change, 0, sizeof change);
    change.side = own_side;
    change.character = run_deck_character();
    g_serial = (g_serial + 1) & 0xFF;
    change.serial = g_serial;
    change.opponent_may_see = g_settings.share_changes;
    change.added = added;
    change.removed = removed;
    slog("changes: sending change %d of this player's deck, made after match %d (counted since the game started)",
         change.serial, own_match);
    log_ids("in", &added);
    log_ids("out", &removed);
    peers_send_change(&change);
}

/* The notice, made into sprites when it changes. */
typedef struct {
    Sprite image;
    int loaded;
    int added;   /* 1 came in, 0 left */
    int row;
    int column;
} notice_card;

static notice_card g_cards[2][NOTICE_CARDS];
static int g_card_count[2];
static RectangleShape g_outline;
static int g_built_serial = -1;
static int g_built_match = -1;
/* When the notice was first on screen (GetTickCount), 0 before it was. */
static DWORD g_shown_since = 0;

/* Adds the cards after the ones already there, at half size. */
static void add_cards(int side, int character, const sts_deck *cards, int added) {
    int wau;

    for (wau = 0; wau < cards->count && g_card_count[side] < NOTICE_CARDS; wau++) {
        int index = g_card_count[side]++;
        notice_card *card = &g_cards[side][index];

        card->added = added;
        card->row = index / NOTICE_ROW_CARDS;
        card->column = index % NOTICE_ROW_CARDS;
        card->loaded = load_card_sprite(&card->image, character, cards->ids[wau], 0, 0, 1);
        if (card->loaded) {
            SokuLib::Vector2u size = card->image.texture.getSize();

            card->image.setSize({size.x / 2, size.y / 2});
        }
    }
}

/* What to show at the start of a match: the changes worked out from the decks, for each player whose own
 * change did not arrive. */
static void build_notice() {
    int side;

    g_built_match = g_last_match;
    for (side = 0; side < 2; side++) {
        const side_change *received = &g_received[side];
        const side_change *compared = &g_compared[side];

        g_card_count[side] = 0;
        if (!compared->has || compared->match != g_last_match || (received->has && received->match == g_last_match))
            continue;
        add_cards(side, compared->character, &compared->added, 1);
        add_cards(side, compared->character, &compared->removed, 0);
    }
}

/* 1 if what arrived for that match is for the coming one: the match after the last GAME_MATCH, or that
 * match itself while its battle is not on screen yet (its GAME_MATCH comes during the loading screen).
 * Call with the lock held. */
static int for_coming_match(int match) {
    return match != g_watching_match && (match < 0 || match == arriving_change_match() || match == g_last_match);
}

int spectator_next_change(int side, int *character, sts_deck *added, sts_deck *removed) {
    const side_change *received = &g_received[side];
    int has;

    EnterCriticalSection(&g_lock);
    has = received->has && for_coming_match(received->match);
    *character = has ? received->character : g_last_match >= 0 ? g_last[side].character : -1;
    if (has) {
        *added = received->added;
        *removed = received->removed;
    } else {
        sts_deck_clear(added);
        sts_deck_clear(removed);
    }
    LeaveCriticalSection(&g_lock);
    return has;
}

/* A colour with its alpha scaled by strength, out of 255. */
peer_change_kind spectator_side_status(int side) {
    peer_change_kind kind;

    EnterCriticalSection(&g_lock);
    kind = for_coming_match(g_side_status[side].match) ? g_side_status[side].kind : PEER_CHANGE_CARDS;
    LeaveCriticalSection(&g_lock);
    return kind;
}

static unsigned faded(unsigned color, int strength) {
    unsigned alpha = (color >> 24) * (unsigned)strength / 255u;

    return (alpha << 24) | (color & 0x00FFFFFFu);
}

static void draw_cards(int strength) {
    int side;
    int wau;

    for (side = 0; side < 2; side++) {
        for (wau = 0; wau < g_card_count[side]; wau++) {
            notice_card *card = &g_cards[side][wau];
            SokuLib::Vector2u size;
            int column = card->column;
            int row = card->row;
            int pos_x;
            int pos_y;
            unsigned border = card->added ? COLOR_GREEN : COLOR_RED;

            if (!card->loaded)
                continue;
            size = card->image.texture.getSize();
            size.x /= 2;
            size.y /= 2;
            /* The left player's cards run in from the left edge, the right player's from the right, each
             * outline in line with the end of its HP bar (the last pixel is 639, so the mirror of x is
             * 639 - x). */
            pos_x = side ? 639 - NOTICE_MARGIN - (column + 1) * ((int)size.x + NOTICE_GAP) + NOTICE_GAP
                         : NOTICE_MARGIN + column * ((int)size.x + NOTICE_GAP);
            pos_y = NOTICE_TOP + row * ((int)size.y + NOTICE_GAP);
            g_outline.setPosition({pos_x - 1, pos_y - 1});
            g_outline.setSize({size.x + 2, size.y + 2});
            g_outline.setFillColor(faded(border & 0x60FFFFFFu, strength));
            g_outline.setBorderColor(faded(border, strength));
            g_outline.draw();
            card->image.setPosition({pos_x, pos_y});
            card->image.tint = faded(COLOR_WHITE, strength);
            card->image.draw();
        }
    }
}

void spectator_render_battle() {
    DWORD now = GetTickCount();
    DWORD elapsed;
    int strength;

    if (!g_settings.spectator_changes)
        return;
    EnterCriticalSection(&g_lock);
    if (g_built_serial != g_content_serial) {
        int match_before = g_built_match;

        build_notice();
        if (g_built_match != match_before)
            g_shown_since = 0;
        g_built_serial = g_content_serial;
    }
    LeaveCriticalSection(&g_lock);

    if (!g_card_count[0] && !g_card_count[1])
        return;
    /* Only over the match it belongs to, not a catch-up of the one before. */
    if (g_built_match < 0 || g_watching_match != g_built_match)
        return;
    if (!g_shown_since)
        g_shown_since = now ? now : 1;
    elapsed = now - g_shown_since;
    if (elapsed >= NOTICE_MS)
        return;
    strength = elapsed + NOTICE_FADE_MS > NOTICE_MS ? (int)((NOTICE_MS - elapsed) * 255 / NOTICE_FADE_MS) : 255;
    draw_cards(strength);
}

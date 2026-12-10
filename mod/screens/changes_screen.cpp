/* The Deck changes screens: after a match online, waiting for the opponent and then both players'
 * changes; and a spectator's, the same changes on the loading screen as they come. */
#include <string.h>
#include "internal.h"
#include "screen_draw.h"
#include "spectator.h"

/* The opponent screen. With a time limit their change closes by itself, as the deck screen does. */
#define OPPONENT_SECONDS 15
static int g_opponent_shown = 0;   /* 0 while waiting for the opponent, 1 once their change shows */
static int g_opponent_frames_left = 0;
static DWORD g_opponent_waiting_since = 0;
/* How long after the opponent leaves the screen after the match their finished change may still be on
 * its way. Both go out on the same frame. */
#define OPPONENT_LEFT_GRACE_MS 1000

void screen_open_opponent() {
    g_state = ST_OPPONENT;
    g_opponent_shown = 0;
    g_opponent_frames_left = 0;
    g_opponent_waiting_since = GetTickCount();
    g_error[0] = 0;
    g_dirty = 1;
}

int opponent_seconds_left() {
    return g_state == ST_OPPONENT && g_opponent_frames_left > 0 ? (g_opponent_frames_left + 59) / 60 : -1;
}

void opponent_tick() {
    sts_deck added;
    sts_deck removed;
    int character;

    if (g_state != ST_OPPONENT)
        return;
    if (!g_opponent_shown) {
        if (!share_active()) {
            slog("changes: the opponent is no longer there, so no more waiting");
            g_state = ST_CLOSED;
            return;
        }
        if (!share_opponent_finished()) {
            /* Their finished change should come with it, but a lost one must not leave this player
             * waiting with nothing to wait for. */
            if (!share_opponent_left_since(g_opponent_waiting_since, OPPONENT_LEFT_GRACE_MS))
                return;
            slog("changes: the opponent left the screen after the match without a finished change");
        }
        if (!share_opponent_change(&character, &added, &removed) && !share_own_change(&character, &added, &removed)) {
            slog("changes: neither player's deck changed");
            g_state = ST_CLOSED;
            return;
        }
        g_opponent_shown = 1;
        g_dirty = 1;
        SokuLib::playSEWaveBuffer(SokuLib::SFX_MENU_CONFIRM);
        if (g_settings.time_limit > 0)
            g_opponent_frames_left = OPPONENT_SECONDS * 60;
        return;
    }
    if (g_opponent_frames_left > 0) {
        g_opponent_frames_left--;
        if (g_opponent_frames_left == 0)
            g_state = ST_CLOSED;
        else if (g_opponent_frames_left % 60 == 0)
            g_dirty = 1;
    }
}

/* ---------- a spectator's screen: the players' deck changes, while the next match loads ---------- */
typedef struct {
    int has;
    int character;
    peer_change_kind status;
    sts_deck added;
    sts_deck removed;
} watch_side;
static watch_side g_watch[2];

void screen_watch_render() {
    watch_side now[2];
    int side;

    if (!g_settings.spectator_changes || (g_state != ST_CLOSED && g_state != ST_WATCH)) {
        screen_watch_close();
        return;
    }
    memset(now, 0, sizeof now);
    for (side = 0; side < 2; side++) {
        now[side].has = spectator_next_change(side, &now[side].character, &now[side].added, &now[side].removed);
        now[side].status = spectator_side_status(side);
    }
    if (!now[0].has && !now[1].has) {
        screen_watch_close();
        return;
    }
    if (g_state == ST_CLOSED) {
        slog("changes: showing the players' deck changes while the match loads");
        g_state = ST_WATCH;
        g_error[0] = 0;
        g_dirty = 1;
    }
    if (memcmp(now, g_watch, sizeof now) != 0) {
        memcpy(g_watch, now, sizeof now);
        g_dirty = 1;
    }
    screen_render(1);
}

void screen_watch_close() {
    if (g_state == ST_WATCH)
        g_state = ST_CLOSED;
}

/* A side's change for the coming match. Returns 0 if it has not come yet. character is -1 if not known. */
static int watch_change(int side, int *character, sts_deck *added, sts_deck *removed) {
    *character = g_watch[side].character;
    *added = g_watch[side].added;
    *removed = g_watch[side].removed;
    return g_watch[side].has;
}

/* What a side shows while it has no change: why none will come, if its status said, else that none has
 * come yet. */
static const char *watch_no_change(int side) {
    switch (g_watch[side].status) {
    case PEER_STATUS_NO_MOD:      return tr("Not using the mod.");
    case PEER_STATUS_NO_RUN_DECK: return tr("Not playing a run deck.");
    default:                      return tr("No change yet.");
    }
}

/* Confirm moves on from the deck changes. While waiting, cancel stops waiting: the change is then
 * not seen. */
void on_opponent_event(screen_event event) {
    if (g_opponent_shown && event == EV_CONFIRM) {
        SokuLib::playSEWaveBuffer(SokuLib::SFX_MENU_CONFIRM);
        g_state = ST_CLOSED;
    } else if (!g_opponent_shown && event == EV_CANCEL) {
        SokuLib::playSEWaveBuffer(SokuLib::SFX_MENU_CANCEL);
        slog("changes: stopped waiting for the opponent");
        g_state = ST_CLOSED;
    }
}

/* ---------- drawing ---------- */

/* Both players' deck changes, once both have finished with the screen after the match: player 1's (the
 * host, on the left in the match) on top and player 2's below, as in the match, each with the cards that
 * came in on the left and the ones that left on the right, a little larger than the deck screen's cards.
 * 4 a side, as a reward brings at most 4 copies. */
#define SHARE_CARDS 4
#define SHARE_IN_X 28
#define SHARE_OUT_X 336
#define SHARE_PITCH_X 68
#define SHARE_SECTION_Y(player) ((player) ? 216 : 56)
#define SHARE_CARDS_Y(player) (SHARE_SECTION_Y(player) + 44)
static Sprite g_share_art[2][2][SHARE_CARDS];   /* player (0 the host), kind (0 in, 1 out), card */
static int g_share_art_loaded[2][2][SHARE_CARDS];
static int g_share_art_count[2][2];

static void load_share_cards(int player, int kind, int character, const sts_deck *cards) {
    int wau;

    g_share_art_count[player][kind] = cards->count < SHARE_CARDS ? cards->count : SHARE_CARDS;
    for (wau = 0; wau < g_share_art_count[player][kind]; wau++) {
        Sprite *sprite = &g_share_art[player][kind][wau];
        int *loaded = &g_share_art_loaded[player][kind][wau];

        *loaded = load_card_sprite(sprite, character, cards->ids[wau], 0, 0, 1);
        if (*loaded) {
            SokuLib::Vector2u size = sprite->texture.getSize();

            sprite->setSize({size.x * 3 / 2, size.y * 3 / 2});
        }
    }
}

/* One player's part: whose deck (their profile name and character; character -1 if not known), then what
 * came in and what left, or no_change if neither. */
static void add_share_section(int player, int character, const sts_deck *added, const sts_deck *removed,
                              const char *no_change) {
    int pos_y = SHARE_SECTION_Y(player);
    char line[160];
    char name[32];
    const char *shown_name;

    share_profile_name(player, name, sizeof name);
    shown_name = name[0] ? name : (player ? tr("Player 2") : tr("Player 1"));
    if (character >= 0)
        format_text(line, tr("%s (%s)"), shown_name, character_label(character));
    else
        format_text(line, "%s", shown_name);
    add_label(line, small_font(), 20, pos_y, 600, 20, COLOR_GOLD);
    if (!added->count && !removed->count) {
        add_label(no_change, small_font(), SHARE_IN_X, pos_y + 22, 300, 20, COLOR_GREY);
        return;
    }
    add_label(tr("Came in"), small_font(), SHARE_IN_X, pos_y + 22, 120, 20, COLOR_GREEN);
    add_label(tr("Left"), small_font(), SHARE_OUT_X, pos_y + 22, 120, 20, COLOR_RED);
    if (added->count > SHARE_CARDS) {
        format_text(line, tr("And %d more."), added->count - SHARE_CARDS);
        add_label(line, small_font(), SHARE_IN_X + 130, pos_y + 22, 160, 20, COLOR_GREY);
    }
    if (removed->count > SHARE_CARDS) {
        format_text(line, tr("And %d more."), removed->count - SHARE_CARDS);
        add_label(line, small_font(), SHARE_OUT_X + 130, pos_y + 22, 160, 20, COLOR_GREY);
    }
    load_share_cards(player, 0, character, added);
    load_share_cards(player, 1, character, removed);
}

static void rebuild_opponent() {
    sts_deck added;
    sts_deck removed;
    char line[160];
    int character;
    int player;

    memset(g_share_art_count, 0, sizeof g_share_art_count);
    if (!g_opponent_shown) {
        add_label(tr("Girls are now praying..."), big_font(), 20, 200, 600, 30, COLOR_WHITE);
        add_label(tr("Your opponent is still taking their reward."), small_font(), 20, 236, 600, 20, COLOR_GREY);
        format_text(line, tr("%s: stop waiting"), BUTTON_B);
        add_prompts(NULL, line);
        return;
    }
    add_label(tr("Deck changes"), big_font(), 20, 16, 600, 30, COLOR_WHITE);
    for (player = 0; player < 2; player++) {
        if (player == share_own_side())
            share_own_change(&character, &added, &removed);
        else
            share_opponent_change(&character, &added, &removed);
        add_share_section(player, character, &added, &removed, tr("No change."));
    }
    format_text(line, tr("%s: continue"), BUTTON_A);
    add_prompts(NULL, line);
}

/* A spectator's: the same screen, each player's part filling in as their change comes. No prompts, as it
 * takes no input: the battle starting closes it. */
static void rebuild_watch() {
    sts_deck added;
    sts_deck removed;
    int character;
    int player;

    memset(g_share_art_count, 0, sizeof g_share_art_count);
    add_label(tr("Deck changes"), big_font(), 20, 16, 600, 30, COLOR_WHITE);
    for (player = 0; player < 2; player++) {
        watch_change(player, &character, &added, &removed);
        add_share_section(player, character, &added, &removed, watch_no_change(player));
    }
}

/* One card of a player's changes: kind 0 for the cards that came in, 1 for the ones that left. */
static void draw_share_card(int player, int kind, int wau) {
    Sprite *sprite = &g_share_art[player][kind][wau];
    SokuLib::Vector2u size;
    int pos_x = (kind ? SHARE_OUT_X : SHARE_IN_X) + wau * SHARE_PITCH_X;
    int pos_y = SHARE_CARDS_Y(player);

    if (!g_share_art_loaded[player][kind][wau])
        return;
    size = sprite->texture.getSize();
    size.x = size.x * 3 / 2;
    size.y = size.y * 3 / 2;
    draw_box(pos_x - 2, pos_y - 2, (int)size.x + 4, (int)size.y + 4, kind ? 0x60FF9090u : 0x6090FF90u,
             kind ? COLOR_RED : COLOR_GREEN);
    sprite->tint = COLOR_WHITE;
    sprite->setPosition({pos_x, pos_y});
    sprite->draw();
}

void changes_draw() {
    for (int player = 0; player < 2; player++)
        for (int kind = 0; kind < 2; kind++)
            for (int wau = 0; wau < g_share_art_count[player][kind]; wau++)
                draw_share_card(player, kind, wau);
}

void changes_rebuild() {
    if (g_state == ST_OPPONENT)
        rebuild_opponent();
    else
        rebuild_watch();
}

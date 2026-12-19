/* Keeping the run deck in place from one scene to the next, and working out whether a
 * finished match earned a reward. */
#include <string.h>
#include "internal.h"
#include "netlog.h"
#include "peers.h"
#include "spectator.h"

/* What the last battle scene showed, kept for when the scene has gone, for each player: whether their
 * run deck was played, on which side, and against whom. */
static int g_match_used_run_deck[RUN_PLAYERS];
static int g_match_run_on_right[RUN_PLAYERS];
static int g_match_opponent[RUN_PLAYERS] = {-1, -1};
static sts_opponent g_match_against[RUN_PLAYERS];
static int g_match_score_left = 0;
static int g_match_score_right = 0;
/* For each player: g_match_reward_due asks for the reward screen, after a new match (g_match_new) or
 * to show an offer that was already waiting when the game started. */
static int g_match_reward_due[RUN_PLAYERS];
static int g_match_new[RUN_PLAYERS];
/* The last finished match, from each run deck's side. */
static sts_match_result g_match_result[RUN_PLAYERS] = {{0, 0, 0, -1, 0, {}}, {0, 0, 0, -1, 0, {}}};
static int g_match_no_offer = 0;
/* For each player: whether the set they were playing is still to be looked at on the title, having played
 * or been at character select since, and the online match that never finished, if the last one did not. */
static int g_set_unchecked[RUN_PLAYERS];
static int g_match_was_cut_off[RUN_PLAYERS];
static sts_match_result g_match_cut_off[RUN_PLAYERS];

void match_check_set(int player) {
    g_set_unchecked[player] = 1;
}

/* Away from the title, where a set may be played. */
static void note_away_from_title() {
    for (int player = 0; player < RUN_PLAYERS; player++)
        g_set_unchecked[player] = 1;
}

/* Back on the title, players have left their sets: one at a time, as each may be asked about theirs, and
 * only once nothing else is on screen, such as the offer of the last match. */
static void check_sets_left() {
    int selected = g_player;

    for (int player = 0; player < RUN_PLAYERS; player++) {
        if (g_state != ST_CLOSED)
            return;
        if (!g_set_unchecked[player])
            continue;
        g_set_unchecked[player] = 0;
        select_player(player);
        /* Only player 1 plays online. */
        leave_set(g_match_was_cut_off[player] ? &g_match_cut_off[player] : NULL, player == 0 && peers_take_quit());
        g_match_was_cut_off[player] = 0;
    }
    if (g_state == ST_CLOSED)
        select_player(selected);
}

int match_reward_due(int player) {
    return g_match_reward_due[player];
}

int match_reward_is_new() {
    return g_match_new[g_player];
}

const sts_match_result *match_result() {
    return &g_match_result[g_player];
}

int match_take_reward() {
    int new_match = g_match_new[g_player];

    g_match_reward_due[g_player] = 0;
    g_match_new[g_player] = 0;
    return new_match;
}

void match_reward_begun() {
    g_match_new[g_player] = 0;
}

void match_owe_waiting_reward(int player) {
    g_match_reward_due[player] = 1;
}

void match_earned_no_offer() {
    g_match_no_offer = 1;
}

/* The roll that picks the rarity of this match's rewards, the same for both players: online from the
 * match's seed, which the opponent's mod has too, and offline (both players on this machine) local.
 * Online without the seed, it is local too, so the players' tiers and copy totals may differ: logged. */
static uint32_t match_tier_roll() {
    LARGE_INTEGER ticks;
    uint32_t seed;

    if (SokuLib::mainMode == SokuLib::BATTLE_MODE_VSCLIENT || SokuLib::mainMode == SokuLib::BATTLE_MODE_VSSERVER) {
        if (netlog_match_seed(&seed))
            return sts_match_tier_roll(seed);
        slog("warning: no match seed seen online, so this reward's rarity and copies are rolled locally "
             "and may differ from the opponent's");
    }
    QueryPerformanceCounter(&ticks);
    return sts_match_tier_roll((uint32_t)ticks.QuadPart ^ (uint32_t)(ticks.QuadPart >> 32));
}

/* Called when a scene after the battle starts: was that a finished match with a run deck? Each side
 * that played its player's run deck gets its own result and reward. */
static void finish_match() {
    int left = g_match_score_left;
    int right = g_match_score_right;
    int player;
    int rolled = 0;
    uint32_t tier_roll = 0;

    for (player = 0; player < RUN_PLAYERS; player++) {
        sts_match_result *result = &g_match_result[player];

        if (!g_match_used_run_deck[player])
            continue;
        g_match_used_run_deck[player] = 0;
        slog("match over for player %d: rounds won %d to %d", player + 1, left, right);
        if (left == right || (left < 2 && right < 2)) {
            slog("match was not finished, no reward");
            /* Offline, leaving a match is the player's own choice. */
            if (g_match_against[player].online) {
                g_match_was_cut_off[player] = 1;
                memset(&g_match_cut_off[player], 0, sizeof g_match_cut_off[player]);
                g_match_cut_off[player].against = g_match_against[player];
            }
            continue;
        }
        g_match_was_cut_off[player] = 0;
        result->against = g_match_against[player];
        result->rounds_won = g_match_run_on_right[player] ? right : left;
        result->rounds_lost = g_match_run_on_right[player] ? left : right;
        result->won = result->rounds_won > result->rounds_lost;
        result->opponent = g_match_opponent[player];
        if (!rolled) {
            tier_roll = match_tier_roll();
            rolled = 1;
        }
        result->tier_roll = tier_roll;
        g_match_reward_due[player] = 1;
        g_match_new[player] = 1;
    }
}

/* An online battle went straight on to character select. If the screen after the match was skipped
 * (Esc on the win quote), the match has not been counted yet: it is now, and player 1's reward is
 * started without a screen, so it waits with the run for the next one. After a screen that ran
 * normally this finds nothing to do. */
void deck_on_skipped_result() {
    int selected = g_player;

    /* A no-offer match whose screen was skipped must not close the next match's screen. */
    g_match_no_offer = 0;
    finish_match();
    if (!g_match_reward_due[0])
        return;
    select_player(0);
    record_skipped_reward();
    select_player(selected);
}

/* The battle manager's match state during the win quote, after the last round. */
#define MATCH_STATE_WIN_QUOTE 6
/* How many frames the game has seen each watched key held, one int per DirectInput scan code, updated
 * from the raw keyboard buffer (0x8A01B8) before the scene runs (0x40A950 on the object at 0x8998D8).
 * The game's key check (0x43DE30, through 0x40AA60) takes a key as pressed when its count is exactly 1;
 * the win quote's Esc is checked that way (scan code 1). Clearing the raw buffer comes too late. */
#define KEY_HELD_FRAMES 0x8998D8u
#define SCAN_ESCAPE 1

int deck_on_win_quote_frame() {
    static int in_quote = 0;
    static int moving_on = 0;
    int state;
    int selected = g_player;
    int *held_frames = (int *)KEY_HELD_FRAMES;

    __try {
        state = SokuLib::getBattleMgr().matchState;
    }
    __except (EXCEPTION_EXECUTE_HANDLER) {
        state = -1;
    }
    if (state != MATCH_STATE_WIN_QUOTE) {
        in_quote = 0;
        moving_on = 0;
        return 0;
    }
    if (SokuLib::mainMode != SokuLib::BATTLE_MODE_VSCLIENT && SokuLib::mainMode != SokuLib::BATTLE_MODE_VSSERVER)
        return 0;
    if (!in_quote) {
        in_quote = 1;
        /* The match is decided: its reward starts now, so closing the game here keeps it. */
        finish_match();
        if (g_match_reward_due[0]) {
            select_player(0);
            begin_reward_early();
            select_player(selected);
        }
    }
    /* With a reward to show, Esc would skip the screen it is on: the game goes there instead. */
    if (reward_waits_for_screen() && held_frames[SCAN_ESCAPE] == 1) {
        /* Held, not pressed: the game counts on from 2 while it stays down, so it never sees a press. */
        held_frames[SCAN_ESCAPE] = 2;
        if (!moving_on)
            slog("win quote: Esc caught, going on to the screen after the match");
        moving_on = 1;
    }
    return moving_on;
}

void deck_on_result_frame() {
    finish_match();
    maybe_start_reward();
}

/* Only changes: the menu returns the same value on every frame of its exit fade. */
int deck_take_result_skip() {
    int skip = g_match_no_offer;

    g_match_no_offer = 0;
    return skip;
}

void deck_log_result_close(int result) {
    static int last = -1;

    if (result != last)
        slog("result menu closing, it returned %d", result);
    last = result;
}

void deck_on_title_frame() {
    int selected = g_player;
    int player;

    players_on_title_frame();
    finish_match();
    maybe_start_reward();
    /* A reward now on screen keeps its player selected: its run is saved in their folder. */
    if (g_state != ST_CLOSED)
        selected = g_player;
    for (player = 0; player < RUN_PLAYERS; player++) {
        select_player(player);
        note_slot_change("title");
    }
    select_player(selected);
    check_sets_left();
}

/* Online, only player 1's deck is kept up: player 2 never plays online. Pausing an online scene for a
 * late reward could stall the connection, so a reward that did not reach the screen after the match
 * waits for the title. */
void deck_on_net_select_frame() {
    int selected = g_player;

    note_away_from_title();
    select_player(0);
    keep_run_deck_in_place("online character select");
    select_player(selected);
}

/* Character select is the point a write is known to reach the next match. */
void deck_on_select_frame() {
    static DWORD last_tick = 0;
    DWORD now = GetTickCount();
    int selected = g_player;
    int player;

    if (now - last_tick > 1000)
        slog("character select entered, run deck %s", run_deck_character() >= 0 ? "active" : "not active");
    last_tick = now;

    note_away_from_title();
    finish_match();
    maybe_start_reward();
    /* As on the title. */
    if (g_state != ST_CLOSED)
        selected = g_player;

    /* Player 2's run deck only plays in VS Player, against player 1. */
    for (player = 0; player < RUN_PLAYERS; player++) {
        if (player == 1 && (SokuLib::mainMode != SokuLib::BATTLE_MODE_VSPLAYER || !player_available(1)))
            continue;
        select_player(player);
        keep_run_deck_in_place("character select");
    }
    select_player(selected);
}

/* Who each player is up against, to tell one set from the next. */
static void note_opponents(int online, int two_players) {
    memset(g_match_against, 0, sizeof g_match_against);
    peers_take_quit();   /* about the connection before this one */
    g_match_against[0].online = online;
    if (online) {
        share_opponent_name(g_match_against[0].name, sizeof g_match_against[0].name);
    } else if (SokuLib::mainMode == SokuLib::BATTLE_MODE_VSPLAYER) {
        format_text(g_match_against[0].name, "%s", player_profile_name(1));
    }
    if (two_players)
        format_text(g_match_against[1].name, "%s", player_profile_name(0));
}

/* Returns 1 if this side is playing the selected player's run deck. */
static int log_battle_side(const char *name, int character, int deck_slot, SokuLib::CharacterManager &player) {
    /* Player::deckInfo.original; see the probe findings in docs/findings.md */
    auto *original = reinterpret_cast<SokuLib::Dequeue<unsigned short> *>(
        reinterpret_cast<char *>(&player) + 0x57C + 0x20);
    unsigned short ids[STS_MAX_DECK];
    char text[1100];
    int wau;

    ids_text(text, sizeof text, *original);
    slog("match %s: character %d, deck choice %d, loaded %d cards: %s",
         name, character, deck_slot, original->size, text);
    if (character != run_deck_character() || original->size > STS_MAX_DECK)
        return 0;

    for (wau = 0; wau < original->size; wau++)
        ids[wau] = (*original)[wau];
    if (deck_is_active(ids, original->size)) {
        slog("match %s uses the RUN deck", name);
        return 1;
    }
    slog("match %s does NOT use the run deck", name);
    return 0;
}

/* How many frames Esc has been held, counted by the game (docs/findings.md, Keyboard keys): 1 the frame it
 * is pressed. */
#define ESC_HELD_FRAMES (*(volatile int *)0x8998DC)

static WNDPROC g_og_window_proc = NULL;

/* Closing the game (the window's X, Alt+F4) is the player choosing to go. */
static LRESULT CALLBACK on_window_message(HWND window, UINT message, WPARAM wparam, LPARAM lparam) {
    if (message == WM_CLOSE || message == WM_DESTROY || (message == WM_SYSCOMMAND && (wparam & 0xFFF0) == SC_CLOSE))
        peers_note_quitting();
    return CallWindowProcA(g_og_window_proc, window, message, wparam, lparam);
}

void watch_for_quitting() {
    if (g_og_window_proc || !SokuLib::window)
        return;
    g_og_window_proc = (WNDPROC)SetWindowLongPtrA(SokuLib::window, GWLP_WNDPROC, (LONG_PTR)on_window_message);
    slog("window messages watched over %p", (void *)g_og_window_proc);
}

void deck_on_battle_frame() {
    static DWORD last_tick = 0;
    DWORD now = GetTickCount();

    /* A player quitting a match online: Esc, should it leave the connection. */
    if (ESC_HELD_FRAMES == 1)
        peers_note_quitting();
    note_away_from_title();
    /* Diagnostics only, and they read game memory directly: a bad read must not end the match. */
    if (now - last_tick > 1000) {
        __try {
            auto &mgr = SokuLib::getBattleMgr();
            int offline = SokuLib::mainMode == SokuLib::BATTLE_MODE_VSCOM
                || SokuLib::mainMode == SokuLib::BATTLE_MODE_VSPLAYER;
            int two_players = SokuLib::mainMode == SokuLib::BATTLE_MODE_VSPLAYER && player_available(1);
            /* SokuLib's names are from the opponent's view: "VSCLIENT" means you are the host. */
            int host = SokuLib::mainMode == SokuLib::BATTLE_MODE_VSCLIENT;
            int client = SokuLib::mainMode == SokuLib::BATTLE_MODE_VSSERVER;
            int replay = SokuLib::subMode == SokuLib::BATTLE_SUBMODE_REPLAY;
            int selected = g_player;
            int first_left;
            int first_right;
            int second_right = 0;

            /* Player 1's run deck: on the left offline and as host, on the right as client. */
            select_player(0);
            first_left = log_battle_side("left", (int)SokuLib::leftPlayerInfo.character, SokuLib::leftPlayerInfo.deck,
                                         mgr.leftCharacterManager);
            first_right = log_battle_side("right", (int)SokuLib::rightPlayerInfo.character,
                                          SokuLib::rightPlayerInfo.deck, mgr.rightCharacterManager);
            /* Player 2's: on the right, in VS Player. */
            if (two_players) {
                select_player(1);
                second_right = log_battle_side("right", (int)SokuLib::rightPlayerInfo.character,
                                               SokuLib::rightPlayerInfo.deck, mgr.rightCharacterManager);
            }
            select_player(selected);

            /* Only VS matches played by a person earn a reward: not practice, replays or spectating. */
            note_opponents(host || client, two_players);
            g_match_run_on_right[0] = client;
            g_match_opponent[0] = (int)(client ? SokuLib::leftPlayerInfo.character
                                               : SokuLib::rightPlayerInfo.character);
            g_match_used_run_deck[0] = !replay && (((offline || host) && first_left) || (client && first_right));
            g_match_run_on_right[1] = 1;
            g_match_opponent[1] = (int)SokuLib::leftPlayerInfo.character;
            g_match_used_run_deck[1] = !replay && two_players && second_right;
            g_match_score_left = 0;
            g_match_score_right = 0;
            slog("match mode %d submode %d, counts for a reward: player 1 %d, player 2 %d", (int)SokuLib::mainMode,
                 (int)SokuLib::subMode, g_match_used_run_deck[0], g_match_used_run_deck[1]);
        }
        __except (EXCEPTION_EXECUTE_HANDLER) {
            slog("match: could not read the decks");
        }
    }
    last_tick = now;

    __try {
        auto &mgr = SokuLib::getBattleMgr();
        g_match_score_left = mgr.leftCharacterManager.score;
        g_match_score_right = mgr.rightCharacterManager.score;
    }
    __except (EXCEPTION_EXECUTE_HANDLER) {
        /* The scores keep their last values: a bad read must not end the match. */
    }
}

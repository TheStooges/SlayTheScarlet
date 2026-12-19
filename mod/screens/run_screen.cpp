/* The run's screens: the draft, the deck, the offers after a match and the choices a reward asks for,
 * with the roulette and the sweep that show a random result; and the reward flow that brings a finished
 * match's offers to them. */
#include <stdio.h>
#include <string.h>
#include "animations.h"
#include "internal.h"
#include "screen_draw.h"

/* The reward being resolved. */
static int g_pending_offer = 0;
static int g_selected[MAX_DECK_ART];   /* cards marked to leave, or by the sweep */
static int g_selected_count = 0;
static int g_last_selected = 0;
static int g_close_after_deck = 0;
/* The ban or pin (an sts_reward_action) an offer is being chosen for, or -1. */
static int g_choosing_for = -1;
/* Melee was pressed once for a skip, reroll, pin or ban: the second press does it, as none can be undone. */
static int g_action_armed = 0;
static int g_row_cursor = 0;   /* the offer to go back to from the slots under the offers */

/* What the last reward changed, listed on the deck screen beside the card details. */
static deck_change g_changes_removed[MAX_CHANGE_LINES];
static deck_change g_changes_added[MAX_CHANGE_LINES];
static int g_changes_removed_count = 0;
static int g_changes_added_count = 0;
static int g_deck_art_dirty = 1;   /* the deck screen's card images must be loaded again */

/* After a reward the deck screen shows the change, and with a time limit moves on by itself after
 * this long, as if the confirm button were pressed. */
#define DECK_SCREEN_FRAMES (15 * 60)
static int g_deck_frames_left = 0;

/* With a time limit, the deck screen after a reward moves on by itself. */
static void start_deck_timer() {
    g_deck_frames_left = g_settings.time_limit > 0 ? DECK_SCREEN_FRAMES : 0;
}

static void set_deck_status() {
    if (run_deck_in_use())
        format_text(g_status, tr("In use as %s's Deck %d. Your own deck is safe in your profile."),
                    character_label(g_run.character), run_deck_slot() + 1);
    else
        format_text(g_status, tr("Not in use. %s's Deck %d is your own deck."),
                    character_label(g_run.character), run_deck_slot() + 1);
}

void enter_phase() {
    g_cursor = 0;
    g_alt_armed = 0;
    g_choosing_for = -1;
    g_action_armed = 0;
    g_row_cursor = 0;
    g_dirty = 1;
    g_deck_art_dirty = 1;
    if (g_run.phase == STS_PHASE_DRAFT) {
        g_state = ST_DRAFT;
    } else if (g_run.phase == STS_PHASE_FINISHED) {
        open_score();
    } else if (g_run.phase == STS_PHASE_ENDING) {
        open_end_screen();
    } else {
        g_state = g_run.phase == STS_PHASE_REWARD ? ST_REWARD : ST_DECK;
        /* Opening a run only looks at it. A run already in use picks up any new deck. */
        if (run_deck_in_use())
            activate_run_deck();
        set_deck_status();
    }
}

void open_run() {
    if (sts_run_asks_end(&g_run, &g_settings))
        save_run();
    enter_phase();
}

/* The deck screen, whatever the phase. With offers waiting it leads on to them. */
static void show_deck() {
    enter_phase();
    g_state = ST_DECK;
}

static int on_reward_screen() {
    return g_state == ST_REWARD || g_state == ST_REWARD_TYPE || g_state == ST_REWARD_REMOVE
        || g_state == ST_REWARD_CONFIRM;
}

/* ---------- after the roulette and the sweep (animations.cpp) ---------- */

/* What follows the roulette: the pick's result, or with the time limit, taking that offer. */
typedef enum { ROULETTE_THEN_SHOW, ROULETTE_THEN_TIME_OUT } roulette_then;
static roulette_then g_roulette_then = ROULETTE_THEN_SHOW;
/* What follows the sweep: the run's phase, or the deck screen with the change. */
typedef enum { SWEEP_THEN_ENTER_PHASE, SWEEP_THEN_SHOW_DECK } sweep_then;
static sweep_then g_sweep_then = SWEEP_THEN_ENTER_PHASE;

static void time_out_reward_at(int index);

static int start_roulette(const sts_offer *offers, int count, int target, roulette_then then) {
    if (!roulette_start(offers, count, target))
        return 0;
    g_roulette_then = then;
    return 1;
}

/* Sets up the sweep of the cards the last reward took out at random, from the deck before it. */
static int prepare_sweep(const sts_deck *before, sweep_then then) {
    uint16_t incoming = g_changes_added_count > 0 ? g_changes_added[0].id : 0xFFFF;

    if (!sweep_prepare(before, g_changes_removed, g_changes_removed_count, incoming))
        return 0;
    g_sweep_then = then;
    return 1;
}

/* After a pick, or the roulette showing one: the sweep if cards left at random, else the run's phase,
 * with the deck screen's timer if that is where it goes. */
static void show_after_pick() {
    if (sweep_waiting()) {
        sweep_start();
        return;
    }
    enter_phase();
    if (g_state == ST_DECK)
        start_deck_timer();
}

static void finish_roulette() {
    g_dirty = 1;
    if (g_roulette_then == ROULETTE_THEN_TIME_OUT) {
        g_state = ST_REWARD;
        time_out_reward_at(roulette_target());
        return;
    }
    show_after_pick();
}

static void finish_sweep() {
    if (g_sweep_then == SWEEP_THEN_SHOW_DECK)
        show_deck();
    else
        enter_phase();
    if (g_state == ST_DECK)
        start_deck_timer();
}

static void on_roulette_event(screen_event event) {
    if (roulette_skip(event))
        finish_roulette();
}

static void on_sweep_event(screen_event event) {
    if (sweep_skip(event))
        finish_sweep();
}

static void tick_animations() {
    if (g_state == ST_ROULETTE && roulette_tick())
        finish_roulette();
    if (g_state == ST_SWEEP && sweep_tick())
        finish_sweep();
}

/* Offers just picked at random by the run (offer_pick random) are shown by the roulette, once. */
static int roulette_for_rolled_pick() {
    int shown = g_run.rolled_count > 1
        && start_roulette(g_run.rolled, g_run.rolled_count, g_run.rolled_pick, ROULETTE_THEN_SHOW);

    g_run.rolled_count = 0;
    return shown;
}

/* The run just ended: Deck 1 goes back to the player's own deck. */
void on_run_finished() {
    slog("the run for character %d is finished after %d matches", g_run.character, g_run.matches_played);
    if (run_deck_in_use())
        deactivate_run_deck();
}

void end_run_by_hand() {
    g_error[0] = 0;
    g_status[0] = 0;
    sts_run_end(&g_run, &g_settings);
    save_run();
    on_run_finished();
    enter_phase();
}

/* The mod's screen was already open when a match ended. If it is an offer from an earlier match (a
 * disconnect left it under the game's network menu and the player reconnected from there), this
 * match's reward waits behind it, and comes up once it is taken. Anything else on screen loses it. */
static void owe_reward_behind_open_screen(int new_match) {
    sts_reward_outcome outcome = STS_REWARD_NONE;
    sts_run_status status;

    if (!new_match)
        return;
    if (!on_reward_screen() || g_run.character != run_deck_character()) {
        slog("reward lost: the mod's screen was open on something other than an offer");
        return;
    }
    status = sts_run_begin_reward(&g_run, &g_db, &g_settings, match_result(), &outcome);
    slog("reward: won %d, owed behind the offer on screen, status %s, owed %d",
         match_result()->won, sts_run_status_str(status), g_run.owed_count);
    if (status == STS_RUN_OK)
        save_run();
    g_dirty = 1;
}

static int load_active_run();

/* The reward was started on the win quote and waits for the screen after the match to show it. */
static int g_reward_begun = 0;

int reward_waits_for_screen() {
    return g_reward_begun;
}

void record_skipped_reward() {
    sts_reward_outcome outcome = STS_REWARD_NONE;
    sts_run_status status;
    int new_match = match_take_reward();

    /* Started on the win quote but never shown: its offers wait with the run for the next screen. */
    if (g_reward_begun) {
        g_reward_begun = 0;
        slog("the reward started on the win quote was not shown, so it waits for the next match");
        activate_run_deck();
        return;
    }
    if (run_deck_character() < 0 || !new_match)
        return;
    if (g_state != ST_CLOSED) {
        owe_reward_behind_open_screen(new_match);
        return;
    }
    if (!load_active_run())
        return;
    status = sts_run_begin_reward(&g_run, &g_db, &g_settings, match_result(), &outcome);
    slog("reward for player %d after a skipped screen: won %d, status %s, outcome %d, owed %d", g_player + 1,
         match_result()->won, sts_run_status_str(status), (int)outcome, g_run.owed_count);
    if (status != STS_RUN_OK)
        return;
    save_run();
    /* Whether the run is over is asked on the title. */
    if (outcome == STS_REWARD_AUTO)
        activate_run_deck();   /* nothing to choose: the deck changed, and the next match plays it */
}

/* Loads the run in use into g_run, which may hold another character if the screen was used since
 * this deck became active. Returns 0 if it cannot be loaded. */
static int load_active_run() {
    char path[MAX_PATH + 96];
    sts_run_status status;

    run_path(path, sizeof path, run_deck_character());
    status = sts_run_load(path, &g_run);
    if (status == STS_RUN_OK)
        status = sts_run_validate(&g_run, &g_db, &g_settings);
    if (status != STS_RUN_OK) {
        slog("the run in use could not be loaded, so it gets no reward and its set is not looked at: %s",
             sts_run_status_str(status));
        return 0;
    }
    load_card_text(run_deck_character());
    return 1;
}

void leave_set(const sts_match_result *cut_off, int quit) {
    if (run_deck_character() < 0 || !load_active_run())
        return;
    if (sts_run_leave_set(&g_run, cut_off, quit)) {
        slog("player %d left a set at %d-%d, %s", g_player + 1, g_run.set.won, g_run.set.matches - g_run.set.won,
             g_run.set.status == STS_SET_CUT_OFF ? "the connection dropped during a match"
             : quit ? "a player quit" : "between matches");
        save_run();
    }
    if (sts_run_asks_end(&g_run, &g_settings)) {
        save_run();
        g_status[0] = 0;
        g_close_after_deck = 1;
        open_end_screen();
    }
}

/* Begins the reward for the match just played, and saves it. An offer still waiting from before is
 * shown again, and this match's reward is owed. Returns 1 if there is something to show. */
static int begin_match_reward() {
    sts_reward_outcome outcome = STS_REWARD_NONE;
    sts_deck before = g_run.deck;
    sts_run_status status = sts_run_begin_reward(&g_run, &g_db, &g_settings, match_result(), &outcome);

    sweep_forget();
    if (outcome == STS_REWARD_AUTO) {
        describe_deck_change(&before);
        prepare_sweep(&before, SWEEP_THEN_ENTER_PHASE);
    }
    slog("reward for player %d: won %d, status %s, outcome %d, owed %d", g_player + 1, match_result()->won,
         sts_run_status_str(status),
         (int)outcome, g_run.owed_count);
    if (status != STS_RUN_OK)
        return 0;
    save_run();
    if (outcome == STS_REWARD_NONE) {
        match_earned_no_offer();
        return 0;
    }
    return 1;
}

void begin_reward_early() {
    if (!match_reward_due(g_player) || !match_reward_is_new() || run_deck_character() < 0 || g_state != ST_CLOSED)
        return;
    if (!load_active_run())
        return;
    match_reward_begun();
    if (!begin_match_reward()) {
        match_take_reward();
        return;
    }
    g_reward_begun = 1;
    slog("reward started on the win quote, so it is kept if the game closes there");
}

/* Opens the screen on the reward: a random pick or removal shown first, else the run's phase. */
static void show_reward(int new_match) {
    g_error[0] = 0;
    g_status[0] = 0;
    g_close_after_deck = 1;
    SokuLib::playSEWaveBuffer(SokuLib::SFX_MENU_CONFIRM);
    if (new_match && roulette_for_rolled_pick())
        return;
    show_after_pick();
}

/* The selected player's reward: see maybe_start_reward. */
static void start_player_reward() {
    int new_match = match_take_reward();

    if (g_reward_begun) {
        g_reward_begun = 0;
        if (g_state == ST_CLOSED)
            show_reward(1);
        return;
    }
    if (run_deck_character() < 0)
        return;
    if (g_state != ST_CLOSED) {
        owe_reward_behind_open_screen(new_match);
        return;
    }
    if (!load_active_run())
        return;
    if (new_match) {
        if (!begin_match_reward())
            return;
    } else if (g_run.phase == STS_PHASE_REWARD) {
        slog("showing the offer that was already waiting");
    } else {
        return;
    }
    show_reward(new_match);
}

/* Runs on the first title or character select frame after a finished match, and when the game
 * starts with an offer still waiting. Each player whose run deck played gets their reward, player 1
 * first: while one player's reward is on screen, the other's waits its turn. */
void maybe_start_reward() {
    int player;

    for (player = 0; player < RUN_PLAYERS; player++) {
        if (!match_reward_due(player))
            continue;
        if (g_state != ST_CLOSED && player != g_player)
            return;
        select_player(player);
        start_player_reward();
        if (g_state != ST_CLOSED)
            return;
    }
}

/* Records what a reward changed, comparing the deck with its old contents. */
void describe_deck_change(const sts_deck *before) {
    const sts_deck *decks[2];
    int which;
    int wau;

    clear_deck_change();
    decks[0] = before;
    decks[1] = &g_run.deck;
    for (which = 0; which < 2; which++) {
        for (wau = 0; wau < decks[which]->count; wau++) {
            uint16_t id = decks[which]->ids[wau];
            int difference = sts_deck_count_of(&g_run.deck, id) - sts_deck_count_of(before, id);
            deck_change *list = which == 0 ? g_changes_removed : g_changes_added;
            int *count = which == 0 ? &g_changes_removed_count : &g_changes_added_count;

            /* Each distinct card once: at its first position in the deck being scanned. */
            if (wau > 0 && decks[which]->ids[wau - 1] == id)
                continue;
            if (which == 0)
                difference = -difference;
            if (difference > 0 && *count < MAX_CHANGE_LINES) {
                list[*count].id = id;
                list[*count].copies = difference;
                (*count)++;
            }
        }
    }
}

void clear_deck_change() {
    g_changes_removed_count = 0;
    g_changes_added_count = 0;
}

/* Applies the chosen offer and shows the new deck. */
static void after_reward_taken(const sts_deck *before, int random_removal);

static void commit_reward(const sts_replace_choice *choice) {
    sts_deck before = g_run.deck;
    sts_run_status status = sts_run_reward_pick(&g_run, &g_db, &g_settings, g_pending_offer, choice);

    if (status != STS_RUN_OK) {
        set_error(tr("Reward"), sts_run_status_str(status));
        slog("reward pick refused: %s", sts_run_status_str(status));
        return;
    }
    slog("reward taken: card %u", (unsigned)g_run.offers[g_pending_offer].id);
    after_reward_taken(&before, g_settings.reward.mode == STS_REWARD_REPLACE
                                    && g_settings.reward.replace != STS_REPLACE_CHOOSE);
}

/* The time limit ran out: the choices made so far are kept and the rest made at random. With no offer
 * chosen yet, the roulette shows which one is taken first. */
static void time_out_reward() {
    g_choosing_for = -1;
    g_action_armed = 0;
    if (g_state == ST_REWARD && g_run.offer_count > 1 && g_settings.reward_roulette) {
        int index = sts_run_random_offer(&g_run);

        if (!start_roulette(g_run.offers, g_run.offer_count, index, ROULETTE_THEN_TIME_OUT))
            time_out_reward_at(index);
        return;
    }
    time_out_reward_at(-1);
}

/* index: the offer, or -1 for the one being looked at (or one at random, if none is yet). */
static void time_out_reward_at(int index) {
    static int failed = 0;
    uint16_t ids[MAX_DECK_ART];
    sts_deck before = g_run.deck;
    int wau;
    int count = 0;
    int copies;
    sts_run_status status;

    if (index < 0 && (g_state == ST_REWARD_REMOVE || g_state == ST_REWARD_CONFIRM || g_state == ST_REWARD_TYPE))
        index = g_pending_offer;
    if (g_state == ST_REWARD_REMOVE || g_state == ST_REWARD_CONFIRM)
        for (wau = 0; wau < g_run.deck.count && wau < MAX_DECK_ART; wau++)
            if (g_selected[wau])
                ids[count++] = g_run.deck.ids[wau];
    /* All the cards that leave had been chosen only if as many as the offer's copies were. */
    copies = index >= 0 && index < g_run.offer_count ? g_run.offers[index].copies : STS_MAX_DECK;
    status = sts_run_reward_time_out(&g_run, &g_db, &g_settings, index, ids, count, -1);
    if (status != STS_RUN_OK) {
        /* Not expected, as offers are only made if they can be taken. Once, so it is not every frame. */
        if (!failed)
            slog("time ran out, but the reward could not be taken at random: %s", sts_run_status_str(status));
        failed = 1;
        return;
    }
    failed = 0;
    slog("time ran out: reward taken at random, %d cards had been chosen", count);
    after_reward_taken(&before, g_settings.reward.mode == STS_REWARD_REPLACE
                                && (g_settings.reward.replace != STS_REPLACE_CHOOSE || count < copies));
}

/* The same after any reward: the deck screen shows what changed, then the score or more offers. */
static void after_reward_taken(const sts_deck *before, int random_removal) {
    sweep_then then = g_run.phase == STS_PHASE_READY ? SWEEP_THEN_ENTER_PHASE : SWEEP_THEN_SHOW_DECK;

    SokuLib::playSEWaveBuffer(SokuLib::SFX_MENU_CONFIRM);
    g_selected_count = 0;
    describe_deck_change(before);
    save_run();
    /* An ENDING run's match owed behind this offer is where it ends: this change, then the question. */
    if (g_run.phase == STS_PHASE_REWARD)
        slog("owed reward: new offers, %d more owed", g_run.owed_count);
    /* Cards that left at random are shown leaving first. */
    if (random_removal && prepare_sweep(before, then)) {
        sweep_start();
        return;
    }
    sweep_forget();
    if (then == SWEEP_THEN_SHOW_DECK)
        show_deck();
    else
        enter_phase();
    start_deck_timer();
}

int reward_seconds_left() {
    int left;

    if (g_settings.time_limit <= 0 || g_run.phase != STS_PHASE_REWARD || !on_reward_screen())
        return -1;
    left = g_settings.time_limit * 60 - g_run.offer_frames;
    return left > 0 ? (left + 59) / 60 : 0;
}

int deck_seconds_left() {
    return g_state == ST_DECK && g_deck_frames_left > 0 ? (g_deck_frames_left + 59) / 60 : -1;
}

static void on_deck_event(screen_event event);

/* Once a frame while the mod's screen is open: the animations, the reward's clock, kept in the run so a restart
 * goes on from where it was, and the deck screen's. */
void run_tick() {
    tick_animations();
    if (reward_seconds_left() >= 0) {
        g_run.offer_frames++;
        if (g_run.offer_frames % 60 == 0) {
            save_run();
            g_dirty = 1;
        }
        if (g_run.offer_frames >= g_settings.time_limit * 60)
            time_out_reward();
    }
    if (g_state != ST_DECK) {
        g_deck_frames_left = 0;
    } else if (g_deck_frames_left > 0) {
        g_deck_frames_left--;
        if (g_deck_frames_left % 60 == 0)
            g_dirty = 1;
        if (g_deck_frames_left == 0)
            on_deck_event(EV_CONFIRM);
    }
}

static void commit_selected_removals() {
    uint16_t ids[MAX_DECK_ART];
    sts_replace_choice choice;
    int wau;
    int count = 0;

    for (wau = 0; wau < g_run.deck.count && wau < MAX_DECK_ART; wau++)
        if (g_selected[wau])
            ids[count++] = g_run.deck.ids[wau];
    choice.remove_ids = ids;
    choice.remove_count = count;
    choice.type = 0;
    commit_reward(&choice);
}

/* Fills the change list with what the chosen swap would do, for the confirm screen. */
static void preview_selected_swap() {
    const sts_offer *offer = &g_run.offers[g_pending_offer];
    int wau;

    clear_deck_change();
    for (wau = 0; wau < g_run.deck.count && wau < MAX_DECK_ART; wau++) {
        uint16_t id;
        int count;

        if (!g_selected[wau])
            continue;
        id = g_run.deck.ids[wau];
        /* The deck is sorted, so copies of a card are together. */
        count = g_changes_removed_count - 1;
        if (count >= 0 && g_changes_removed[count].id == id) {
            g_changes_removed[count].copies++;
        } else if (g_changes_removed_count < MAX_CHANGE_LINES) {
            g_changes_removed[g_changes_removed_count].id = id;
            g_changes_removed[g_changes_removed_count].copies = 1;
            g_changes_removed_count++;
        }
    }
    g_changes_added[0].id = offer->id;
    g_changes_added[0].copies = offer->copies;
    g_changes_added_count = 1;
}

/* The card grid shared by the deck and removal screens. */
void move_grid_cursor(screen_event event) {
    move_card_grid(event, g_run.deck.count < MAX_DECK_ART ? g_run.deck.count : MAX_DECK_ART, 0);
}

static void next_available_type(int direction) {
    const sts_offer *offer = &g_run.offers[g_pending_offer];
    unsigned mask = sts_replace_types_available(&g_db, g_run.character, &g_run.deck, offer->id, offer->copies);
    int wau;

    for (wau = 0; wau < 3; wau++) {
        g_cursor = (g_cursor + direction + 3) % 3;
        if (mask & STS_TYPE_BIT(g_cursor))
            break;
    }
}

void discard_run(int character) {
    char path[MAX_PATH + 96];
    static sts_run old;

    run_path(path, sizeof path, character);
    if (run_file_exists(character))
        count_restart(character,
                      sts_run_load(path, &old) == STS_RUN_OK ? old.settings_hash : sts_settings_hash(&g_settings));
    if (run_deck_character() == character)
        deactivate_run_deck();
    forget_rules_changed(character);
}

void start_new_run(int character) {
    LARGE_INTEGER ticks;
    sts_run_status status;
    static sts_run fresh;

    g_close_after_deck = 0;   /* the new run's screens stay open */
    /* Offers are only seen by this player, so a local seed is fine, unless the rules set one. */
    QueryPerformanceCounter(&ticks);
    status = sts_run_start(&fresh, &g_db, &g_settings, character, (uint64_t)ticks.QuadPart);
    if (status != STS_RUN_OK) {
        set_error(tr("Could not start a run"), sts_run_status_str(status));
        return;
    }
    discard_run(character);
    g_run = fresh;
    /* The starting deck's cards are found for the gallery, as they are never offered. */
    note_found_deck(character, &g_run.deck);
    g_run.restarts = restart_count(character, g_run.settings_hash);
    save_run();
    enter_phase();
}

void run_screens_from_menu() {
    g_close_after_deck = 0;
}

int run_opened_from_menu() {
    return !g_close_after_deck;
}

void start_over_on_second_press() {
    if (!run_opened_from_menu())
        return;
    if (alt_twice()) {
        g_error[0] = 0;
        g_status[0] = 0;
        if (sts_run_has_results(&g_run)) {
            slog("the run for character %d was ended from the deck screen", g_run.character);
            end_run_by_hand();
        } else {
            start_new_run(g_run.character);
        }
    }
    g_dirty = 1;
}

void show_owed_reward(const sts_deck *before) {
    g_error[0] = 0;
    g_status[0] = 0;
    clear_deck_change();
    sweep_forget();
    SokuLib::playSEWaveBuffer(SokuLib::SFX_MENU_CONFIRM);
    /* With nothing to choose, the change was made already, and is shown as after a match. */
    if (g_run.phase == STS_PHASE_READY) {
        describe_deck_change(before);
        prepare_sweep(before, SWEEP_THEN_ENTER_PHASE);
    }
    if (!roulette_for_rolled_pick())
        show_after_pick();
}

/* Leaving the deck or score screen: it closes if it opened after a match, else the characters show. */
void leave_deck_screen() {
    SokuLib::playSEWaveBuffer(SokuLib::SFX_MENU_CANCEL);
    if (g_close_after_deck) {
        g_close_after_deck = 0;
        g_state = ST_CLOSED;
    } else {
        go_to_chooser();
    }
}

static int offers_in_row(int offer_count);

/* The draft and the reward screen both move along a row of offers. */
static void move_offer_cursor(screen_event event) {
    int count = offers_in_row(g_run.offer_count);

    if (count > 0) {
        int step = event == EV_RIGHT ? 1 : count - 1;
        g_cursor = (g_cursor + step) % count;
        SokuLib::playSEWaveBuffer(SokuLib::SFX_MENU_MOVE);
        g_dirty = 1;
    }
}

static void take_draft_offer() {
    sts_run_status status = sts_run_draft_pick(&g_run, &g_db, &g_settings, g_cursor);

    if (status != STS_RUN_OK) {
        set_error(tr("Draft"), sts_run_status_str(status));
        return;
    }
    SokuLib::playSEWaveBuffer(SokuLib::SFX_MENU_CONFIRM);
    save_run();
    /* A finished draft is meant to be played. */
    if (g_run.phase == STS_PHASE_READY)
        activate_run_deck();
    enter_phase();
}

static void on_draft_event(screen_event event) {
    switch (event) {
    case EV_LEFT:
    case EV_RIGHT:
        move_offer_cursor(event);
        break;
    case EV_CONFIRM:
        take_draft_offer();
        break;
    case EV_CANCEL:
        SokuLib::playSEWaveBuffer(SokuLib::SFX_MENU_CANCEL);
        go_to_chooser();
        break;
    default:
        break;
    }
}

static void on_deck_event(screen_event event) {
    if (g_run.phase == STS_PHASE_FINISHED) {
        on_finished_deck_event(event);
        return;
    }
    switch (event) {
    case EV_LEFT:
    case EV_RIGHT:
    case EV_UP:
    case EV_DOWN:
        move_grid_cursor(event);
        break;
    case EV_TOGGLE:
        if (!run_opened_from_menu())
            break;
        g_error[0] = 0;
        if (run_deck_in_use())
            deactivate_run_deck();
        else
            activate_run_deck();
        set_deck_status();
        SokuLib::playSEWaveBuffer(SokuLib::SFX_MENU_CONFIRM);
        g_dirty = 1;
        break;
    case EV_CONFIRM:
    case EV_CANCEL:
        clear_deck_change();
        if (g_run.phase == STS_PHASE_REWARD || g_run.phase == STS_PHASE_ENDING) {
            SokuLib::playSEWaveBuffer(SokuLib::SFX_MENU_CONFIRM);
            if (!roulette_for_rolled_pick())
                enter_phase();
            break;
        }
        leave_deck_screen();
        break;
    case EV_ALT:
        /* Not on the way to an owed reward's offers or the question. */
        if (g_run.phase != STS_PHASE_REWARD && g_run.phase != STS_PHASE_ENDING)
            start_over_on_second_press();
        break;
    default:
        break;
    }
}

/* Takes the offer under the cursor, first asking what leaves the deck if the rules want that. */
static void take_reward_offer() {
    if (g_cursor >= g_run.offer_count)
        return;
    g_pending_offer = g_cursor;
    g_error[0] = 0;
    g_dirty = 1;
    if (g_settings.reward.mode == STS_REWARD_REPLACE && g_settings.reward.replace == STS_REPLACE_CHOOSE) {
        memset(g_selected, 0, sizeof g_selected);
        g_selected_count = 0;
        g_cursor = 0;
        g_state = ST_REWARD_REMOVE;
        SokuLib::playSEWaveBuffer(SokuLib::SFX_MENU_CONFIRM);
    } else if (g_settings.reward.mode == STS_REWARD_REPLACE && g_settings.reward.replace == STS_REPLACE_BY_TYPE) {
        /* One step on from the last type wraps round to the first that is available. */
        g_cursor = 2;
        next_available_type(1);
        g_state = ST_REWARD_TYPE;
        SokuLib::playSEWaveBuffer(SokuLib::SFX_MENU_CONFIRM);
    } else {
        commit_reward(NULL);
    }
}

/* ---------- skip, reroll, pin and ban ----------
 * A slot for each action, in three columns under the offers: skip with reroll below it, pin, and ban.
 * The cursor is on an offer of the run when it is below the run's offer count, as on every offer screen:
 * the pinned offer, the run's last, counts as on its slot. Any other slot is SLOT_CURSOR of its action. */
#define SLOT_CURSOR(action) (STS_OFFER_MAX + (action))
#define SLOT_COLUMNS 3
#define SLOT_HELP_COLUMNS 36   /* bytes of help text in a line, left of the slots */

static int slot_column(int action) {
    return action == STS_ACTION_PIN ? 1 : action == STS_ACTION_BAN ? 2 : 0;
}

/* With the actions off, only a card pinned before the rules changed has a slot, so that it can be taken. */
static int slot_shown(int action) {
    return g_settings.action_use != STS_USE_NEVER || (action == STS_ACTION_PIN && g_run.pinned.copies > 0);
}

/* The slot of a column, its top or bottom one; with the actions off, the pinned card's. */
static int slot_in_column(int column, int bottom) {
    if (g_settings.action_use == STS_USE_NEVER)
        return STS_ACTION_PIN;
    if (column == 0)
        return bottom ? STS_ACTION_REROLL : STS_ACTION_SKIP;
    return column == 1 ? STS_ACTION_PIN : STS_ACTION_BAN;
}

/* A pin and a ban are for one offer, chosen first. */
static int action_needs_offer(int action) {
    return action == STS_ACTION_PIN || action == STS_ACTION_BAN;
}

/* Shown for a reward the player chooses from, and while the roulette picks for one whose time ran out. */
static int slots_shown() {
    return (g_state == ST_REWARD || g_state == ST_ROULETTE) && g_settings.offer_pick == STS_OFFER_PICK_CHOOSE
        && slot_shown(STS_ACTION_PIN);
}

/* The offers side by side: all of them but the pinned one, which has its slot. */
static int offers_in_row(int offer_count) {
    return offer_count - (slots_shown() && sts_run_pinned_offer(&g_run) >= 0);
}

/* The action whose slot the cursor is on, or -1 on an offer in the row. */
static int slot_under_cursor() {
    if (!slots_shown())
        return -1;
    if (g_cursor >= SLOT_CURSOR(0))
        return g_cursor - SLOT_CURSOR(0);
    return g_cursor == sts_run_pinned_offer(&g_run) ? STS_ACTION_PIN : -1;
}

static void move_to_slot(int action) {
    int pinned = sts_run_pinned_offer(&g_run);

    g_cursor = action == STS_ACTION_PIN && pinned >= 0 ? pinned : SLOT_CURSOR(action);
    g_dirty = 1;
}

/* Back to the offer the cursor was last on. With only the pinned offer left, that is the one to take. */
static void move_to_row() {
    int count = offers_in_row(g_run.offer_count);

    g_cursor = g_row_cursor < count ? g_row_cursor : count > 0 ? count - 1 : 0;
    g_dirty = 1;
}

/* Whether the action can be used on the offers in the row, which are all alike to it. */
static int can_use_action(int action) {
    return sts_run_can_use_action(&g_run, &g_settings, (sts_reward_action)action, 0);
}

/* The card a slot holds, once its action is used: the banned one, or the pinned one with its copies. */
static int slot_card(int action, sts_offer *card) {
    int pinned = sts_run_pinned_offer(&g_run);

    memset(card, 0, sizeof *card);
    if (action == STS_ACTION_BAN && g_run.times_used[STS_ACTION_BAN]) {
        card->id = g_run.banned_id;
        card->copies = 1;
    } else if (action == STS_ACTION_PIN) {
        /* On offer it may give fewer copies than were pinned. */
        *card = pinned >= 0 ? g_run.offers[pinned] : g_run.pinned;
    }
    return card->copies > 0;
}

/* Does it, to the offer under the cursor for a ban or a pin, and goes back to the offers, or on from the
 * reward after a skip. */
static void use_action(int action) {
    static const char *const names[STS_ACTION_COUNT] = { "reroll", "pin", "ban", "skip" };
    int index = action_needs_offer(action) ? g_cursor : 0;
    sts_deck before = g_run.deck;
    unsigned card = g_run.offers[index].id;
    sts_run_status status = sts_run_use_action(&g_run, &g_db, &g_settings, (sts_reward_action)action, index);

    g_choosing_for = -1;
    g_action_armed = 0;
    g_dirty = 1;
    if (status != STS_RUN_OK) {
        set_error(tr("Reward"), sts_run_status_str(status));
        slog("%s refused: %s", names[action], sts_run_status_str(status));
        return;
    }
    g_error[0] = 0;
    if (!action_needs_offer(action)) {
        slog("%s used", names[action]);
    } else {
        slog("%s used on card %u", names[action], card);
        g_row_cursor = g_cursor;   /* stays where the offer was chosen */
    }
    if (action == STS_ACTION_SKIP) {
        after_reward_taken(&before, 0);
        return;
    }
    /* Saved before the new offers show, so a restart does not give the action back. */
    save_run();
    move_to_row();
    SokuLib::playSEWaveBuffer(SokuLib::SFX_MENU_CONFIRM);
}

/* The first press asks, with the sound of the mod's other warnings, and the second does it. */
static void press_action(int action) {
    if (g_action_armed) {
        use_action(action);
        return;
    }
    play_common_sound(48);
    g_action_armed = 1;
    g_dirty = 1;
}

/* The confirm button on a slot: takes the pinned offer, skips or rerolls, or goes to choose what to ban or pin. */
static void confirm_slot(int action) {
    if (g_cursor < g_run.offer_count) {
        take_reward_offer();
    } else if (!can_use_action(action)) {
        SokuLib::playSEWaveBuffer(SokuLib::SFX_MENU_CANCEL);
    } else if (!action_needs_offer(action)) {
        press_action(action);
    } else {
        g_choosing_for = action;
        move_to_row();
        SokuLib::playSEWaveBuffer(SokuLib::SFX_MENU_CONFIRM);
    }
}

/* Up and down go between the offers and the slots, to the column nearest the offer, and between the skip
 * and the reroll below it. */
static void move_between_rows(screen_event event) {
    int count = offers_in_row(g_run.offer_count);
    int slot = slot_under_cursor();

    if (!slots_shown() || g_choosing_for >= 0)
        return;
    if (slot < 0) {
        g_row_cursor = g_cursor;
        /* Up wraps round to the bottom. */
        move_to_slot(slot_in_column((2 * g_cursor + 1) * SLOT_COLUMNS / (2 * count), event == EV_UP));
    } else if (slot == STS_ACTION_SKIP && event == EV_DOWN) {
        move_to_slot(STS_ACTION_REROLL);
    } else if (slot == STS_ACTION_REROLL && event == EV_UP) {
        move_to_slot(STS_ACTION_SKIP);
    } else if (count > 0) {
        move_to_row();
    } else {
        return;
    }
    SokuLib::playSEWaveBuffer(SokuLib::SFX_MENU_MOVE);
}

static void move_along_slots(screen_event event) {
    int step = event == EV_RIGHT ? 1 : SLOT_COLUMNS - 1;
    int from = slot_column(slot_under_cursor());
    int column = (from + step) % SLOT_COLUMNS;

    /* Past any empty columns. */
    while (slot_column(slot_in_column(column, 0)) != column)
        column = (column + step) % SLOT_COLUMNS;
    if (column == from)
        return;
    move_to_slot(slot_in_column(column, 0));
    SokuLib::playSEWaveBuffer(SokuLib::SFX_MENU_MOVE);
}

/* Weak Shot goes back: from choosing what to ban or pin to its slot, and from a slot to the offers. */
static void back_to_offers() {
    if (g_choosing_for >= 0) {
        g_row_cursor = g_cursor;
        move_to_slot(g_choosing_for);
        g_choosing_for = -1;
    } else if (slot_under_cursor() >= 0 && offers_in_row(g_run.offer_count) > 0) {
        move_to_row();
    } else {
        return;
    }
    SokuLib::playSEWaveBuffer(SokuLib::SFX_MENU_CANCEL);
}

/* There is no way out of a reward except taking one or skipping it: it is saved, so a restart comes
 * back to the same offers. */
static void on_reward_event(screen_event event) {
    int slot = slot_under_cursor();

    /* Anything but the second press answers no. Weak Shot does only that. */
    if (g_action_armed && event != EV_CONFIRM) {
        g_action_armed = 0;
        g_dirty = 1;
        if (event == EV_CANCEL) {
            SokuLib::playSEWaveBuffer(SokuLib::SFX_MENU_CANCEL);
            return;
        }
    }
    switch (event) {
    case EV_LEFT:
    case EV_RIGHT:
        if (slot >= 0)
            move_along_slots(event);
        else
            move_offer_cursor(event);
        break;
    case EV_UP:
    case EV_DOWN:
        move_between_rows(event);
        break;
    case EV_CONFIRM:
        if (g_choosing_for >= 0)
            press_action(g_choosing_for);
        else if (slot >= 0)
            confirm_slot(slot);
        else
            take_reward_offer();
        break;
    case EV_CANCEL:
        back_to_offers();
        break;
    default:
        break;
    }
}

static void on_reward_type_event(screen_event event) {
    switch (event) {
    case EV_UP:
    case EV_LEFT:
        next_available_type(-1);
        SokuLib::playSEWaveBuffer(SokuLib::SFX_MENU_MOVE);
        g_dirty = 1;
        break;
    case EV_DOWN:
    case EV_RIGHT:
        next_available_type(1);
        SokuLib::playSEWaveBuffer(SokuLib::SFX_MENU_MOVE);
        g_dirty = 1;
        break;
    case EV_CONFIRM: {
        sts_replace_choice choice;
        choice.remove_ids = NULL;
        choice.remove_count = 0;
        choice.type = g_cursor;
        commit_reward(&choice);
        break;
    }
    case EV_CANCEL:
        SokuLib::playSEWaveBuffer(SokuLib::SFX_MENU_CANCEL);
        g_cursor = g_pending_offer;
        g_state = ST_REWARD;
        g_dirty = 1;
        break;
    default:
        break;
    }
}

/* Marks or unmarks the card under the cursor, and asks for confirmation once enough are marked. */
static void toggle_removal() {
    if (g_cursor >= MAX_DECK_ART)
        return;
    /* The card coming in cannot also be what leaves. */
    if (g_run.deck.ids[g_cursor] == g_run.offers[g_pending_offer].id) {
        SokuLib::playSEWaveBuffer(SokuLib::SFX_MENU_CANCEL);
        return;
    }
    g_selected[g_cursor] = !g_selected[g_cursor];
    g_selected_count += g_selected[g_cursor] ? 1 : -1;
    g_dirty = 1;
    SokuLib::playSEWaveBuffer(SokuLib::SFX_MENU_CONFIRM);
    if (g_selected_count >= g_run.offers[g_pending_offer].copies) {
        g_last_selected = g_cursor;
        preview_selected_swap();
        g_state = ST_REWARD_CONFIRM;
    }
}

static void on_reward_remove_event(screen_event event) {
    switch (event) {
    case EV_LEFT:
    case EV_RIGHT:
    case EV_UP:
    case EV_DOWN:
        move_grid_cursor(event);
        break;
    case EV_CONFIRM:
        toggle_removal();
        break;
    case EV_CANCEL:
        SokuLib::playSEWaveBuffer(SokuLib::SFX_MENU_CANCEL);
        g_selected_count = 0;
        g_cursor = g_pending_offer;
        g_state = ST_REWARD;
        g_dirty = 1;
        break;
    default:
        break;
    }
}

static void on_reward_confirm_event(screen_event event) {
    switch (event) {
    case EV_CONFIRM:
        commit_selected_removals();
        break;
    case EV_CANCEL:
        /* Undoes only the last pick, so the others need not be chosen again. */
        SokuLib::playSEWaveBuffer(SokuLib::SFX_MENU_CANCEL);
        g_selected[g_last_selected] = 0;
        g_selected_count--;
        clear_deck_change();
        g_state = ST_REWARD_REMOVE;
        g_dirty = 1;
        break;
    default:
        break;
    }
}

void show_deck_cards(const sts_deck *deck) {
    g_run.deck = *deck;
    g_deck_art_dirty = 1;
    memset(g_selected, 0, sizeof g_selected);
    g_selected_count = 0;
}

void mark_deck_card(int index) {
    if (index >= 0 && index < MAX_DECK_ART)
        g_selected[index] = 1;
}

void on_run_event(screen_event event) {
    /* Use Card plays the card under the cursor, the same on the offers and the deck screen. */
    if (event == EV_CARD && (g_state == ST_DRAFT || g_state == ST_REWARD || g_state == ST_DECK)) {
        card_sounds_play_under_cursor();
        return;
    }
    /* On the deck screen a card's sounds stop when the cursor leaves it. */
    if (g_state == ST_DECK)
        card_sounds_stop();
    switch (g_state) {
    case ST_DRAFT:          on_draft_event(event); break;
    case ST_DECK:           on_deck_event(event); break;
    case ST_REWARD:         on_reward_event(event); break;
    case ST_REWARD_TYPE:    on_reward_type_event(event); break;
    case ST_REWARD_REMOVE:  on_reward_remove_event(event); break;
    case ST_REWARD_CONFIRM: on_reward_confirm_event(event); break;
    case ST_ROULETTE:       on_roulette_event(event); break;
    case ST_SWEEP:          on_sweep_event(event); break;
    default:                break;
    }
}

/* ---------- drawing ---------- */

#define CARD_BLOCKED_TINT 0xFF505050u   /* a card that cannot be chosen */

static Sprite g_art[STS_OFFER_MAX];
static int g_has_art[STS_OFFER_MAX];
static Sprite g_deck_art[MAX_DECK_ART];
static int g_has_deck_art[MAX_DECK_ART];

/* A line about the reward in progress, its last row at last_y. Long card names can take it onto a
 * second row, which goes above the first so the key prompts stay clear. */
#define REWARD_NOTICE_Y 416
static void add_reward_notice(const char *text, int last_y, unsigned color) {
    int at_spaces = !game_is_japanese();
    int lines = count_wrapped_lines(text, HELP_COLUMNS, at_spaces);

    if (lines > 2)
        lines = 2;
    add_wrapped(text, small_font(), 20, last_y - (lines - 1) * 17, 600, 17, HELP_COLUMNS, at_spaces, lines, color);
}

static void load_art(int index, uint16_t id, int pos_x, int pos_y) {
    g_has_art[index] = load_card_sprite(&g_art[index], g_run.character, id, pos_x, pos_y, 2);
}

/* Reading card files takes a moment, so the deck images load once per deck rather than
 * on every cursor move. */
static void load_deck_art() {
    int wau;

    for (wau = 0; wau < MAX_DECK_ART; wau++)
        g_has_deck_art[wau] = wau < g_run.deck.count
            && load_card_sprite(&g_deck_art[wau], g_run.character, g_run.deck.ids[wau],
                                DECK_X + (wau % DECK_COLS) * DECK_PITCH_X,
                                DECK_Y + (wau / DECK_COLS) * DECK_PITCH_Y, 1);
    g_deck_art_dirty = 0;
}

#define OFFER_W 180
#define OFFER_GAP 16
#define OFFER_Y 70
#define OFFER_H 226

static int offer_x(int wau, int count) {
    int total = count * OFFER_W + (count - 1) * OFFER_GAP;
    return (SCREEN_W - total) / 2 + wau * (OFFER_W + OFFER_GAP);
}

/* The skip, reroll, pin and ban, under the offers beside the description: a button with its name, which grows
 * to hold a card at its own size. The last ends where a full row of offers does, and stays there when
 * the row is shorter, as after a pin. */
#define SLOT_W 80
#define SLOT_GAP 10
#define SLOT_EMPTY_H 26
#define SLOT_CARD_H 104
#define SLOT_Y 308
#define SLOT_CARD_Y (SLOT_Y + 27)
#define SLOT_CHOOSING_FILL 0x50FFE080u   /* CURSOR_FILL, a little fainter */

static int slot_x(int action) {
    int right = offer_x(OFFERS_ON_SCREEN - 1, OFFERS_ON_SCREEN) + OFFER_W;

    return right - (SLOT_COLUMNS - slot_column(action)) * (SLOT_W + SLOT_GAP) + SLOT_GAP;
}

static int slot_y(int action) {
    return action == STS_ACTION_REROLL ? SLOT_Y + SLOT_EMPTY_H + SLOT_GAP : SLOT_Y;
}

static Sprite g_slot_art[STS_ACTION_COUNT];
static int g_has_slot_art[STS_ACTION_COUNT];

/* The deck so far, beside the description on the draft screen, in small cards, with outlines of the
 * same size for the picks still to come. Larger decks show their most recent cards. */
#define DRAFT_DECK_X 296
#define DRAFT_DECK_Y 332

static int draft_deck_shown() {
    return g_state == ST_DRAFT && g_settings.draft_show_deck;
}

/* The offers on screen: the run's, or the ones the roulette runs through. */
static const sts_offer *shown_offers(int *count) {
    if (g_state == ST_ROULETTE)
        return roulette_offers(count);
    *count = g_run.offer_count;
    return g_run.offers;
}

/* The match whose offer is on screen (or the set, for a run that ends after sets), and how far the run
 * has come towards its end. */
static void add_run_progress(char *line, size_t size) {
    int match = g_run.matches_played - g_run.owed_count;
    int progress = sts_run_progress(&g_run, &g_settings);

    int sets = g_settings.run_ends == STS_RUN_ENDS_SETS;
    int number = sets ? g_run.sets_played + 1 : match;

    if (g_settings.run_ends == STS_RUN_ENDS_NEVER || g_run.endless)
        format_bounded(line, size, tr("Match %d"), match);
    else if (g_settings.run_ends_count == STS_RUN_COUNTS_ALL)
        format_bounded(line, size, sets ? tr("Set %d of %d") : tr("Match %d of %d"), number, g_settings.run_ends_after);
    else if (g_settings.run_ends_count == STS_RUN_COUNTS_WON)
        format_bounded(line, size, sets ? tr("Set %d   Won %d of %d") : tr("Match %d   Wins %d of %d"), number,
                       progress, g_settings.run_ends_after);
    else
        format_bounded(line, size, sets ? tr("Set %d   Lost %d of %d") : tr("Match %d   Losses %d of %d"), number,
                       progress, g_settings.run_ends_after);
}

/* What the offers are for, and where the run is: the match on the reward screen, the pick and the deck
 * on the draft. */
static void add_offers_heading() {
    char line[192];

    if (g_state == ST_REWARD || g_state == ST_ROULETTE) {
        const char *format = g_state == ST_ROULETTE ? tr("%s: a card is picked at random")
                           : g_choosing_for == STS_ACTION_BAN ? tr("%s: choose a card to ban")
                           : g_choosing_for == STS_ACTION_PIN ? tr("%s: choose a card to pin")
                           : g_settings.reward.mode == STS_REWARD_ADD ? tr("%s: choose a card to add")
                           : g_settings.reward.mode == STS_REWARD_REMOVE ? tr("%s: choose a card to remove")
                           : g_settings.offer_pick == STS_OFFER_PICK_RANDOM ? tr("%s: this card swaps in")
                           : tr("%s: choose a card to swap in");
        format_text(line, format, character_label(g_run.character));
        add_label(line, big_font(), 20, 16, 440, 30, COLOR_WHITE);
        /* Owed rewards come from the latest matches, so the offer on screen is from an earlier one. */
        add_run_progress(line, sizeof line);
        add_label(line, small_font(), 470, 22, 160, 20, COLOR_GREY);
    } else {
        format_text(line, tr("%s: pick %d of %d"), character_label(g_run.character),
                g_run.picks_done + 1, sts_settings_draft_length(&g_settings, g_run.character));
        add_label(line, big_font(), 20, 16, 400, 30, COLOR_WHITE);
        format_text(line, tr("Deck %d/%d"), g_run.deck.count, g_settings.rules.deck_min);
        add_label(line, small_font(), 500, 22, 130, 20, COLOR_GREY);
    }
}

/* One offer in its box: the card's image, name, type, and copies when there is more than one. */
static void add_offer_card(int index, const sts_offer *offer, int offer_count) {
    char copies[16];
    const card_text *entry = find_text(offer->id);
    const sts_card *card = sts_card_db_find(&g_db, g_run.character, offer->id);
    int pos_x = offer_x(index, offer_count);

    load_art(index, offer->id, pos_x + 8, OFFER_Y + 8);
    add_wrapped(entry ? entry->name : "?", small_font(), pos_x + 8, OFFER_Y + 146, OFFER_W - 16, 17, 22, 1, 3,
                COLOR_WHITE);
    if (card)
        add_card_kind(card, g_run.character, pos_x + 8, OFFER_Y + 202, OFFER_W - 16);
    if (offer->copies > 1) {
        format_text(copies, "x%d", offer->copies);
        add_label(copies, big_font(), pos_x + OFFER_W - 40, OFFER_Y + 8, 36, 28, COLOR_GOLD);
    }
}

/* A slot's name, and the card in it once used. Grey when there is nothing to do there. */
static void add_slot(int action) {
    sts_offer card;
    int has_card = slot_card(action, &card);
    int usable = can_use_action(action) || (action == STS_ACTION_PIN && sts_run_pinned_offer(&g_run) >= 0);
    const char *name = action == STS_ACTION_SKIP ? tr("Skip")
                     : action == STS_ACTION_REROLL ? tr("Reroll")
                     : action == STS_ACTION_BAN ? (has_card ? tr("Banned") : tr("Ban"))
                     : (has_card ? tr("Pinned") : tr("Pin"));

    add_label_centered(name, small_font(), slot_x(action) + SLOT_W / 2, slot_y(action) + 4, SLOT_W, 20,
                       usable ? COLOR_WHITE : COLOR_GREY);
    g_has_slot_art[action] = has_card
        && load_card_sprite(&g_slot_art[action], g_run.character, card.id, 0, SLOT_CARD_Y, 1);
    if (g_has_slot_art[action]) {
        int width = (int)g_slot_art[action].getSize().x;

        g_slot_art[action].setPosition({slot_x(action) + (SLOT_W - width) / 2, SLOT_CARD_Y});
        g_slot_art[action].tint = usable ? COLOR_WHITE : CARD_BLOCKED_TINT;
    }
    if (card.copies > 1) {
        char copies[16];

        format_text(copies, "x%d", card.copies);
        add_label_right(copies, small_font(), slot_x(action) + SLOT_W - 2, SLOT_CARD_Y, 24, 20, COLOR_GOLD);
    }
}

/* What an action does. */
static const char *slot_help(int action) {
    switch (action) {
    case STS_ACTION_SKIP:   return tr("Take none of these offers and keep your deck as it is.");
    case STS_ACTION_REROLL: return tr("Replace these offers with other cards of the same tier.");
    case STS_ACTION_BAN:    return tr("Replace one offer with another card, and never see it again in this run.");
    default:                return tr("Set one offer aside to take after a later match.");
    }
}

/* Why it cannot be used now. */
static const char *slot_blocked(int action) {
    return g_run.times_used[action] ? tr("Already used in this run.") : tr("Cannot be used on these offers.");
}

/* What the action under the cursor does and how often, or why it cannot be used, where a card's description
 * goes. */
static void add_slot_help(int action) {
    int usable = can_use_action(action);
    int at_spaces = !game_is_japanese();
    const char *text = usable ? slot_help(action) : slot_blocked(action);

    add_wrapped(text, small_font(), 24, OFFER_Y + 236, 270, 17, SLOT_HELP_COLUMNS, at_spaces, 5, COLOR_WHITE);
    if (usable)
        add_wrapped(tr("Once per run."), small_font(), 24,
                    OFFER_Y + 236 + 17 * count_wrapped_lines(text, SLOT_HELP_COLUMNS, at_spaces), 270, 17,
                    SLOT_HELP_COLUMNS, at_spaces, 1, COLOR_WHITE);
}

/* Below the offers on the left: the description of the card under the cursor, in a slot too, or what the
 * slot does. */
static void add_offer_text(const sts_offer *offers, int offer_count) {
    int slot = slot_under_cursor();
    sts_offer card;

    if (slot >= 0 && !slot_card(slot, &card)) {
        add_slot_help(slot);
        return;
    }
    if (slot < 0) {
        if (g_cursor >= offer_count)
            return;
        card = offers[g_cursor];
    }
    const card_text *entry = find_text(card.id);

    if (entry)
        add_wrapped(entry->desc, small_font(), 24, OFFER_Y + 236, 592, 17, description_row_bytes(), 0, 6,
                    COLOR_WHITE);
}

static void add_reward_prompts() {
    int slot = slot_under_cursor();
    const char *directions = slots_shown() ? tr("Arrows: choose") : g_run.offer_count > 1 ? tr("Left/Right: choose")
                                                                                          : NULL;
    const char *more = g_cursor < g_run.offer_count ? sound_prompt() : NULL;
    char line[192];

    if (g_choosing_for >= 0) {
        directions = tr("Left/Right: choose");
        format_text(line, g_choosing_for == STS_ACTION_BAN ? tr("%s: ban   %s: back") : tr("%s: pin   %s: back"),
                    BUTTON_A, BUTTON_B);
    } else if (slot < 0 || g_cursor < g_run.offer_count) {
        format_text(line, tr("%s: take"), BUTTON_A);
    } else if (can_use_action(slot)) {
        format_text(line, tr("%s: select   %s: back to the offers"), BUTTON_A, BUTTON_B);
    } else {
        format_text(line, tr("%s: back to the offers"), BUTTON_B);
        if (slot == STS_ACTION_PIN && g_run.pinned.copies > 0)
            more = tr("This card can be taken after a later match.");
    }
    if (g_action_armed) {
        const char *question = g_choosing_for == STS_ACTION_BAN
                                   ? tr("Press %s again to ban this card for the rest of the run.")
                             : g_choosing_for == STS_ACTION_PIN
                                   ? tr("Press %s again to pin this card for later rewards.")
                             : slot == STS_ACTION_SKIP
                                   ? tr("Press %s again to skip this reward.")
                                   : tr("Press %s again to reroll these offers.");

        format_text(line, question, BUTTON_A);
    }
    add_key_prompts(directions, line, g_action_armed ? COLOR_RED : COLOR_GREY, more, COLOR_GREY);
}

static void rebuild_draft() {
    char line[192];
    int wau;
    int offer_count;
    const sts_offer *offers = shown_offers(&offer_count);

    if (draft_deck_shown()) {
        if (g_deck_art_dirty)
            load_deck_art();
        add_label(tr("Your deck so far"), small_font(), DRAFT_DECK_X, DRAFT_DECK_Y - 24, 320, 20, COLOR_GREY);
    }
    add_offers_heading();
    for (wau = 0; wau < offers_in_row(offer_count) && wau < STS_OFFER_MAX; wau++)
        add_offer_card(wau, &offers[wau], offers_in_row(offer_count));
    if (slots_shown())
        for (wau = 0; wau < STS_ACTION_COUNT; wau++)
            if (slot_shown(wau))
                add_slot(wau);
    add_offer_text(offers, offer_count);
    if (g_state == ST_REWARD) {
        add_reward_prompts();
    } else if (g_state == ST_ROULETTE) {
        format_text(line, tr("%s: skip"), BUTTON_A);
        add_prompts(NULL, line);
    } else {
        format_text(line, tr("%s: take   %s: back (progress is saved)"), BUTTON_A, BUTTON_B);
        add_key_prompts(tr("Left/Right: choose"), line, COLOR_GREY, sound_prompt(), COLOR_GREY);
    }
}

/* One heading and its cards. Returns the y position after them. */
static int add_change_section(const char *heading, const deck_change *list, int count, int pos_y, unsigned color) {
    const int pos_x = 288;
    int wau;

    if (count == 0)
        return pos_y;
    add_label(heading, small_font(), pos_x, pos_y, 340, 20, color);
    pos_y += 18;
    for (wau = 0; wau < count; wau++) {
        const card_text *entry = find_text(list[wau].id);
        char text[NAME_SIZE + 32];

        /* Names only: the card details beside the list show the type, cost or skill input. */
        if (list[wau].copies > 1)
            format_text(text, "%s x%d", entry ? entry->name : "?", list[wau].copies);
        else
            format_text(text, "%s", entry ? entry->name : "?");
        add_label(text, small_font(), pos_x, pos_y, 340, 20, COLOR_WHITE);
        pos_y += 17;
    }
    return pos_y + 6;
}

/* What a reward changed, or is about to, in the space beside the card details. y is the top of
 * those details; the list starts below their first line, which a long card name fills. */
static void add_change_list(int pos_y, const char *removed_heading, const char *added_heading) {
    pos_y += 30;
    pos_y = add_change_section(removed_heading, g_changes_removed, g_changes_removed_count, pos_y, COLOR_RED);
    add_change_section(added_heading, g_changes_added, g_changes_added_count, pos_y, COLOR_GREEN);
}

static void rebuild_reward_remove() {
    char line[192];
    const sts_offer *offer = &g_run.offers[g_pending_offer];
    const card_text *entry = find_text(offer->id);
    int remaining = offer->copies - g_selected_count;

    if (g_deck_art_dirty)
        load_deck_art();
    if (g_state == ST_REWARD_CONFIRM) {
        add_label(tr("Choose what leaves your deck"), big_font(), 20, 16, 600, 30, COLOR_WHITE);
        add_label(tr("Confirm?"), big_font(), 455, 432, 175, 30, COLOR_GOLD);
        if (g_cursor < g_run.deck.count)
            add_card_details(g_run.character, g_run.deck.ids[g_cursor], DECK_Y + 2 * DECK_PITCH_Y + 8);
        add_change_list(DECK_Y + 2 * DECK_PITCH_Y + 8, tr("Removing"), tr("Adding"));
        format_text(line, tr("%s: confirm   %s: change the last pick"), BUTTON_A, BUTTON_B);
        add_prompts(NULL, line);
        return;
    }
    add_label(tr("Choose what leaves your deck"), big_font(), 20, 16, 600, 30, COLOR_WHITE);
    if (g_cursor < g_run.deck.count)
        add_card_details(g_run.character, g_run.deck.ids[g_cursor], DECK_Y + 2 * DECK_PITCH_Y + 8);
    if (g_cursor < g_run.deck.count && g_run.deck.ids[g_cursor] == offer->id) {
        add_reward_notice(tr("This is the card you are taking, so it cannot leave."), REWARD_NOTICE_Y, COLOR_RED);
    } else {
        format_text(line, tr("Replacing with %dx %.90s."), offer->copies, entry ? entry->name : "?");
        add_reward_notice(line, REWARD_NOTICE_Y - 17, COLOR_GOLD);
        format_text(line, tr("Choose %d more."), remaining);
        add_reward_notice(line, REWARD_NOTICE_Y, COLOR_GOLD);
    }
    format_text(line, tr("%s: select   %s: back to the offers"), BUTTON_A, BUTTON_B);
    add_prompts(tr("Arrows: choose"), line);
}

/* Cards leaving at random: the deck as it was, the cursor on it. */
static void rebuild_sweep() {
    char line[192];
    const card_text *entry = g_changes_added_count > 0 ? find_text(g_changes_added[0].id) : NULL;

    if (g_deck_art_dirty)
        load_deck_art();
    format_text(line, tr("%s: cards leave at random"), character_label(g_run.character));
    add_label(line, big_font(), 20, 16, 600, 30, COLOR_WHITE);
    if (g_cursor < g_run.deck.count)
        add_card_details(g_run.character, g_run.deck.ids[g_cursor], DECK_Y + 2 * DECK_PITCH_Y + 8);
    if (g_changes_added_count > 0) {
        format_text(line, tr("Replacing with %dx %.90s."), g_changes_added[0].copies, entry ? entry->name : "?");
        add_reward_notice(line, REWARD_NOTICE_Y, COLOR_GOLD);
    }
    format_text(line, tr("%s: skip"), BUTTON_A);
    add_prompts(NULL, line);
}

/* The type choices, below the two rows of the deck. */
#define REWARD_TYPE_Y (DECK_Y + 2 * DECK_PITCH_Y + 14)
#define REWARD_TYPE_PITCH 42

static void rebuild_reward_type() {
    char line[192];
    const sts_offer *offer = &g_run.offers[g_pending_offer];
    const card_text *entry = find_text(offer->id);
    unsigned mask = sts_replace_types_available(&g_db, g_run.character, &g_run.deck, offer->id, offer->copies);
    int type;

    if (g_deck_art_dirty)
        load_deck_art();
    add_label(tr("Choose what type leaves your deck"), big_font(), 20, 16, 600, 30, COLOR_WHITE);
    for (type = 0; type < 3; type++) {
        /* Copies of the incoming card are not counted, as they cannot leave. */
        int count = sts_replace_count_of_type(&g_db, g_run.character, &g_run.deck, offer->id, type);
        const char *name = type == STS_CARD_SYSTEM ? tr("System cards")
                         : type == STS_CARD_SKILL ? tr("Skill cards") : tr("Spell cards");

        format_text(line, tr("%s (%d can leave)"), name, count);
        add_label(line, big_font(), 56, REWARD_TYPE_Y + type * REWARD_TYPE_PITCH, 500, 28,
                  (mask & STS_TYPE_BIT(type)) ? COLOR_WHITE : COLOR_GREY);
    }
    format_text(line, tr("Replacing with %dx %.90s."), offer->copies, entry ? entry->name : "?");
    add_reward_notice(line, REWARD_NOTICE_Y - 17, COLOR_GOLD);
    add_reward_notice(tr("Random cards of that type leave."), REWARD_NOTICE_Y, COLOR_GOLD);
    format_text(line, tr("%s: confirm   %s: back to the offers"), BUTTON_A, BUTTON_B);
    add_prompts(tr("Up/Down: choose"), line);
}

static void rebuild_deck() {
    char line[192];
    int rows = (g_run.deck.count + DECK_COLS - 1) / DECK_COLS;
    int pos_y;
    int viewed = score_viewed_match();

    if (g_deck_art_dirty)
        load_deck_art();

    if (g_run.phase == STS_PHASE_FINISHED && viewed == -1)
        format_text(line, tr("%s: the deck after the draft"), character_label(g_run.character));
    else if (g_run.phase == STS_PHASE_FINISHED && viewed == g_run.history_count - 1)
        format_text(line, tr("%s: the final deck"), character_label(g_run.character));
    else if (g_run.phase == STS_PHASE_FINISHED && viewed >= 0)
        format_text(line, tr("%s: the deck after match %d"), character_label(g_run.character),
                g_run.history_forgotten + viewed + 1);
    else
        format_text(line, tr("%s: your deck"), character_label(g_run.character));
    add_label(line, big_font(), 20, 16, 500, 30, COLOR_WHITE);
    /* The card count, and under it the run's seed word, for playing the same draft again. A run saved
     * before the mod kept the word has none to show. */
    format_text(line, tr("%d cards"), g_run.deck.count);
    add_label_right(line, small_font(), 620, 12, 200, 20, COLOR_GREY);
    if (g_run.seed_word[0]) {
        format_text(line, tr("Seed: %s"), g_run.seed_word);
        add_label_right(line, small_font(), 620, 32, 300, 20, COLOR_GREY);
    }

    /* Details of the card under the cursor, below however many rows the deck needs. */
    if (rows > 2)
        rows = 2;
    pos_y = DECK_Y + rows * DECK_PITCH_Y + 8;
    if (g_cursor < g_run.deck.count)
        add_card_details(g_run.character, g_run.deck.ids[g_cursor], pos_y);
    add_change_list(pos_y, tr("Removed"), tr("Added"));
    if (g_run.phase == STS_PHASE_FINISHED) {
        add_label(tr("Finished: this deck is no longer used."), small_font(), 20, 396, 600, 20, COLOR_GREY);
        format_text(line, tr("%s: back to the score"), BUTTON_B);
        add_key_prompts(tr("Arrows: inspect"), line, COLOR_GREY, sound_prompt(), COLOR_GREY);
        return;
    }
    add_label(g_status, small_font(), 20, 396, 600, 20, run_deck_in_use() ? COLOR_GREEN : COLOR_GOLD);
    {
        /* With the other key prompts at the bottom, not the status line above. */
        char toggle[192];

        if (!run_opened_from_menu())
            format_text(toggle, "%s", sound_prompt());
        else if (card_sounds_on())
            format_text(toggle,
                        run_deck_in_use() ? tr("%s: stop using this deck   %s: play sound")
                                          : tr("%s: use this deck   %s: play sound"),
                        BUTTON_D, BUTTON_CARD);
        else
            format_text(toggle, run_deck_in_use() ? tr("%s: stop using this deck") : tr("%s: use this deck"), BUTTON_D);
        if (g_run.phase == STS_PHASE_REWARD)
            format_text(line, tr("%s: next offer"), BUTTON_A);
        else if (g_run.phase == STS_PHASE_ENDING)
            format_text(line, tr("%s: next"), BUTTON_A);
        else if (!run_opened_from_menu())
            format_text(line, tr("%s: back"), BUTTON_B);
        else if (g_alt_armed && sts_run_has_results(&g_run))
            format_text(line, tr("Press %s again to end this run and see its score."), BUTTON_C);
        else if (g_alt_armed)
            format_text(line, tr("Press %s again to discard this run and start over."), BUTTON_C);
        else if (sts_run_has_results(&g_run))
            format_text(line, tr("%s: back   %s twice: end run"), BUTTON_B, BUTTON_C);
        else
            format_text(line, tr("%s: back   %s twice: start over"), BUTTON_B, BUTTON_C);
        add_key_prompts(tr("Arrows: inspect"), line, g_alt_armed ? COLOR_RED : COLOR_GREY, toggle, COLOR_GREY);
    }
}

static void draw_card_box(int index, int pos_x, int pos_y, unsigned fill, unsigned border) {
    draw_box_around(&g_deck_art[index], g_has_deck_art[index], pos_x, pos_y, fill, border, 0);
}

static void draw_draft_deck() {
    int first = g_run.deck.count > SMALL_CARD_SLOTS ? g_run.deck.count - SMALL_CARD_SLOTS : 0;
    int slots = g_settings.rules.deck_min < SMALL_CARD_SLOTS ? g_settings.rules.deck_min : SMALL_CARD_SLOTS;
    int wau;

    for (wau = 0; wau < SMALL_CARD_SLOTS; wau++) {
        int index = first + wau;
        int pos_x = DRAFT_DECK_X + (wau % SMALL_CARD_COLS) * SMALL_CARD_PITCH_X;
        int pos_y = DRAFT_DECK_Y + (wau / SMALL_CARD_COLS) * SMALL_CARD_PITCH_Y;

        if (index < g_run.deck.count && index < MAX_DECK_ART && g_has_deck_art[index]) {
            g_deck_art[index].setSize({SMALL_CARD_IMAGE_W, SMALL_CARD_IMAGE_H});
            g_deck_art[index].tint = COLOR_WHITE;
            g_deck_art[index].setPosition({pos_x + SMALL_CARD_IMAGE_OFFSET_X, pos_y});
            g_deck_art[index].draw();
        } else if (wau < slots) {
            draw_box(pos_x, pos_y, SMALL_CARD_W, SMALL_CARD_H, 0x18FFFFFFu, 0x50FFFFFFu);
        }
    }
}

/* The offers on screen, to tell when new ones appear. */
static uint32_t offers_signature(const sts_offer *offers, int count) {
    uint32_t hash = 2166136261u ^ (uint32_t)count ^ ((uint32_t)g_run.picks_done << 8)
                    ^ ((uint32_t)g_run.matches_played << 16);
    int wau;

    for (wau = 0; wau < count; wau++)
        hash = (hash ^ offers[wau].id ^ ((uint32_t)offers[wau].copies << 12)) * 16777619u;
    return hash;
}

/* 1 when a new set of offers is on screen, or the offers come back after a while away. */
static int offers_are_new(const sts_offer *offers, int count) {
    static uint32_t last_signature = 0;
    static DWORD last_drawn = 0;
    uint32_t signature = offers_signature(offers, count);
    DWORD now = GetTickCount();
    int is_new = signature != last_signature || now - last_drawn > 250;

    last_signature = signature;
    last_drawn = now;
    return is_new;
}

/* The highest rarity tier among the offers, or -1 if none has a card. */
static int highest_tier(const sts_offer *offers, int count) {
    int highest = -1;

    for (int wau = 0; wau < count; wau++) {
        const sts_card *card = sts_card_db_find(&g_db, g_run.character, offers[wau].id);

        if (card && sts_card_tier(card) > highest)
            highest = sts_card_tier(card);
    }
    return highest;
}

/* One offer: its box, with a rarity's border and effect when rarity is on, and its art. shown counts
 * the frames since the effects started. */
static void draw_offer(const sts_offer *offer, int position, int offer_count, int rarity, unsigned shown) {
    const sts_card *card = sts_card_db_find(&g_db, g_run.character, offer->id);
    int selected = position == g_cursor;
    int pos_x = offer_x(position, offer_count);
    unsigned border = selected ? CURSOR_BORDER : 0x80FFFFFFu;

    if (rarity && card)
        border = rarity_border(sts_card_tier(card));
    if (selected && rarity && card)
        draw_thick_box(pos_x, OFFER_Y, OFFER_W, OFFER_H, CURSOR_FILL, border);
    else
        draw_box(pos_x, OFFER_Y, OFFER_W, OFFER_H, selected ? CURSOR_FILL : 0x40FFFFFFu, border);
    if (!g_has_art[position])
        return;
    /* The effect behind the card, in step on every offer, as a pick's offers share their rarity; each
     * turns its lightning its own way. */
    if (rarity && card) {
        SokuLib::Vector2i where = g_art[position].getPosition();
        SokuLib::Vector2u size = g_art[position].getSize();

        draw_offer_effect(sts_card_tier(card), where.x + (int)size.x / 2, where.y + (int)size.y / 2, shown,
                          (unsigned)position);
    }
    g_art[position].draw();
}

/* A skip, reroll, pin or ban: its box, and the card in it with its rarity's outline.
 * While an offer is being chosen for it, its box stays lit, a little dimmer than under the cursor. */
static void draw_slot(int action, int rarity) {
    sts_offer card;
    int has_card = slot_card(action, &card);
    const sts_card *entry = has_card ? sts_card_db_find(&g_db, g_run.character, card.id) : NULL;
    Sprite *sprite = &g_slot_art[action];
    int height = has_card ? SLOT_CARD_H : SLOT_EMPTY_H;

    if (action == slot_under_cursor())
        draw_cursor_box(slot_x(action), slot_y(action), SLOT_W, height);
    else if (action == g_choosing_for)
        draw_box(slot_x(action), slot_y(action), SLOT_W, height, SLOT_CHOOSING_FILL, CURSOR_BORDER);
    else
        draw_box(slot_x(action), slot_y(action), SLOT_W, height, 0x40FFFFFFu, 0x80FFFFFFu);
    if (g_has_slot_art[action]) {
        draw_box_around(sprite, 1, sprite->getPosition().x, SLOT_CARD_Y, 0,
                        rarity && entry ? rarity_border(sts_card_tier(entry)) : 0x80FFFFFFu, 0);
        sprite->draw();
    }
}

static void draw_offers() {
    static unsigned shown = 0;
    int offer_count;
    int rarity = g_run.phase == STS_PHASE_DRAFT ? g_settings.draft.rarity : g_settings.reward.rarity;
    const sts_offer *offers = shown_offers(&offer_count);
    int in_row = offers_in_row(offer_count);

    /* The effects start again with each new set of offers, as a spell's do when it is used, and when
     * the offers come back on screen after a while away. The highest rarity's spell sound plays. */
    if (offers_are_new(offers, in_row)) {
        shown = 0;
        offer_effect_sound(rarity ? highest_tier(offers, in_row) : -1);
    }
    for (int wau = 0; wau < in_row && wau < STS_OFFER_MAX; wau++)
        draw_offer(&offers[wau], wau, in_row, rarity, shown);
    if (slots_shown())
        for (int action = 0; action < STS_ACTION_COUNT; action++)
            if (slot_shown(action))
                draw_slot(action, rarity);
    shown++;
    if (draft_deck_shown())
        draw_draft_deck();
}

/* On the type screen, a soft outline on the cards of the type under the cursor that can leave, so it
 * does not compete with the cursor box. */
static void draw_type_outline(int index, int pos_x, int pos_y, int incoming) {
    if (g_run.deck.ids[index] == incoming)
        return;
    const sts_card *card = sts_card_db_find(&g_db, g_run.character, g_run.deck.ids[index]);

    if (card && (int)card->type == g_cursor)
        draw_card_box(index, pos_x, pos_y, 0x28FFE080u, 0x90FFE080u);
}

/* Cards that cannot leave are greyed out: copies of the incoming card, or on the sweep, the cards that
 * were never in the running. */
static int deck_card_blocked(int index, int removing, int incoming) {
    if (g_state == ST_SWEEP)
        return !sweep_card_could_leave(index);
    return (removing || g_state == ST_REWARD_TYPE) && g_run.deck.ids[index] == incoming;
}

/* The run deck as a grid, two rows at a time (the details of the card under the cursor go below), on
 * the deck screen and the screens that take cards out of it. */
static void draw_deck_grid() {
    /* The type screen's cursor is on the types, not the cards, so its grid does not scroll. */
    int on_cards = g_state != ST_REWARD_TYPE;
    int removing = g_state == ST_REWARD_REMOVE || g_state == ST_REWARD_CONFIRM || g_state == ST_SWEEP;
    int incoming = g_run.offers[g_pending_offer].id;
    int top = on_cards && g_cursor / DECK_COLS > 0 ? g_cursor / DECK_COLS - 1 : 0;
    int wau;

    for (wau = top * DECK_COLS; wau < g_run.deck.count && wau < MAX_DECK_ART && wau < (top + 2) * DECK_COLS; wau++) {
        int pos_x = DECK_X + (wau % DECK_COLS) * DECK_PITCH_X;
        int pos_y = DECK_Y + (wau / DECK_COLS - top) * DECK_PITCH_Y;

        /* The draft screen draws these same images smaller. */
        if (g_has_deck_art[wau])
            g_deck_art[wau].setSize(g_deck_art[wau].texture.getSize());
        if (!on_cards)
            draw_type_outline(wau, pos_x, pos_y, incoming);
        if (removing && g_selected[wau])
            draw_card_box(wau, pos_x, pos_y, 0x80FF6060u, WARNING_BORDER);
        else if (on_cards && wau == g_cursor)
            draw_card_box(wau, pos_x, pos_y, CURSOR_FILL, CURSOR_BORDER);
        if (g_has_deck_art[wau]) {
            g_deck_art[wau].tint = deck_card_blocked(wau, removing, incoming) ? CARD_BLOCKED_TINT : COLOR_WHITE;
            g_deck_art[wau].setPosition({pos_x, pos_y});
            g_deck_art[wau].draw();
        }
    }
}

void run_rebuild() {
    int wau;

    for (wau = 0; wau < STS_OFFER_MAX; wau++)
        g_has_art[wau] = 0;
    switch (g_state) {
    case ST_DRAFT:
    case ST_REWARD:
    case ST_ROULETTE:
        rebuild_draft();
        break;
    case ST_DECK:          rebuild_deck(); break;
    case ST_REWARD_REMOVE:
    case ST_REWARD_CONFIRM:
        rebuild_reward_remove();
        break;
    case ST_REWARD_TYPE:   rebuild_reward_type(); break;
    case ST_SWEEP:         rebuild_sweep(); break;
    default:               break;
    }
}

void run_draw() {
    switch (g_state) {
    case ST_DRAFT:
    case ST_REWARD:
    case ST_ROULETTE:
        draw_offers();
        break;
    case ST_REWARD_TYPE:
        draw_cursor_box(44, REWARD_TYPE_Y - 6 + g_cursor * REWARD_TYPE_PITCH, 552, 38);
        draw_deck_grid();
        break;
    default:   /* the deck, the cards to remove, and the sweep */
        draw_deck_grid();
        break;
    }
}

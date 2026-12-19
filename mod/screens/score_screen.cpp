/* The score screen: the results of a run being ended or started over (or one that finished before [run]
 * ends was removed), then the starting deck and each match, with what its reward changed. The deck at the
 * chosen point is drawn above the list, and the deck screen can show it whole. */
#include <string.h>
#include "internal.h"
#include "screen_draw.h"

/* The score screen: a small grid of the deck at the chosen point, and below it the starting deck and
 * each match, in two lines each, this many at a time. */
#define SCORE_DECK_X 40
#define SCORE_DECK_Y 112
#define SCORE_LIST_Y 226
#define SCORE_ENTRY_H 38
#define SCORE_VISIBLE 5

static int g_score_top = 0;   /* the first entry shown; g_cursor is the chosen one */
static results_then g_results_then = RESULTS_THEN_BACK;   /* where leaving the screen leads */
/* The point of the run the deck screen shows: a match's index in the history, -1 for the draft, or
 * SCORE_FINAL_DECK. */
#define SCORE_FINAL_DECK (-2)
static int g_viewed_match = SCORE_FINAL_DECK;
static int g_score_cursor = 0;           /* the entry to come back to from the deck screen */
static sts_deck g_final_deck;            /* the run's own deck, while g_run.deck shows an earlier one */

/* The entries: the starting deck (if no match was forgotten), then each match. */
static int score_entry_count() {
    return g_run.history_count + (g_run.history_forgotten == 0);
}

/* An entry's index in the history, or -1 for the draft. */
static int score_entry_match(int entry) {
    return g_run.history_forgotten == 0 ? entry - 1 : entry;
}

void open_score(results_then then) {
    g_results_then = then;
    g_state = ST_SCORE;
    g_cursor = 0;
    g_score_top = 0;
    g_score_cursor = 0;
}

int score_viewed_match() {
    return g_viewed_match;
}

/* Puts the run's own deck back after the deck screen showed an earlier one. Nothing saves the run
 * while it shows one, but going back to the chooser or the score always comes through here. */
void stop_viewing_past_deck() {
    if (g_viewed_match == SCORE_FINAL_DECK)
        return;
    show_deck_cards(&g_final_deck);
    g_viewed_match = SCORE_FINAL_DECK;
}

/* The deck screen, showing the deck as it was after a match (or the draft), with what that match
 * changed listed beside it. */
static void view_deck_at(int match) {
    sts_deck deck;
    sts_deck before;

    if (!sts_run_deck_after(&g_run, match, &deck))
        return;
    g_score_cursor = g_cursor;
    g_final_deck = g_run.deck;
    g_viewed_match = match;
    show_deck_cards(&deck);
    clear_deck_change();
    /* Both decks are worked out from the run's own deck, which the history fits. */
    if (match >= 0) {
        static sts_run final_run;

        final_run = g_run;
        final_run.deck = g_final_deck;
        if (sts_run_deck_after(&final_run, match - 1, &before))
            describe_deck_change(&before);
    }
    g_state = ST_DECK;
    g_cursor = 0;
    g_alt_armed = 0;
    g_dirty = 1;
}

/* A finished run's deck can only be looked at, and leads back to the score. */
void on_finished_deck_event(screen_event event) {
    switch (event) {
    case EV_LEFT:
    case EV_RIGHT:
    case EV_UP:
    case EV_DOWN:
        move_grid_cursor(event);
        break;
    case EV_CONFIRM:
    case EV_CANCEL:
        clear_deck_change();
        stop_viewing_past_deck();
        SokuLib::playSEWaveBuffer(SokuLib::SFX_MENU_CANCEL);
        g_state = ST_SCORE;
        g_cursor = g_score_cursor;
        g_dirty = 1;
        break;
    default:
        break;
    }
}

/* Up and down choose a point in the run, and the deck above shows the deck at that point. */
void on_score_event(screen_event event) {
    switch (event) {
    case EV_UP:
    case EV_DOWN: {
        int count = score_entry_count();

        if (count <= 0)
            break;
        /* Wraps round, from the top entry to the bottom one and back. */
        g_cursor = (g_cursor + (event == EV_UP ? count - 1 : 1)) % count;
        if (g_cursor < g_score_top)
            g_score_top = g_cursor;
        if (g_cursor >= g_score_top + SCORE_VISIBLE)
            g_score_top = g_cursor - SCORE_VISIBLE + 1;
        SokuLib::playSEWaveBuffer(SokuLib::SFX_MENU_MOVE);
        g_dirty = 1;
        break;
    }
    case EV_CONFIRM:
        SokuLib::playSEWaveBuffer(SokuLib::SFX_MENU_CONFIRM);
        view_deck_at(score_entry_match(g_cursor));
        break;
    case EV_CANCEL:
        if (g_results_then == RESULTS_THEN_BACK) {
            leave_deck_screen();
            break;
        }
        SokuLib::playSEWaveBuffer(SokuLib::SFX_MENU_CANCEL);
        if (g_results_then == RESULTS_THEN_MENU)
            go_to_chooser();
        else
            back_to_run_after_results();
        break;
    case EV_ALT:
        /* The run is already going away. */
        if (g_results_then == RESULTS_THEN_BACK)
            start_over_on_second_press();
        break;
    default:
        break;
    }
}

/* ---------- drawing ---------- */

/* The run's results, and for events the seed and rules it was played under and how often it was
 * started over, so a screenshot of this screen shows them. */
static void add_score_summary() {
    char line[192];

    format_text(line, tr("%s: the run is over"), character_label(g_run.character));
    add_label(line, big_font(), 20, 16, 600, 30, COLOR_WHITE);
    format_text(line, tr("Won %d of %d matches."), g_run.matches_won, g_run.matches_played);
    add_label(line, big_font(), 40, 52, 560, 28, COLOR_GOLD);
    format_text(line, tr("Used: Skip %d, Reroll %d, Pin %d, Ban %d"), g_run.times_used[STS_ACTION_SKIP],
                g_run.times_used[STS_ACTION_REROLL], g_run.times_used[STS_ACTION_PIN],
                g_run.times_used[STS_ACTION_BAN]);
    add_label_right(line, small_font(), 620, 60, 360, 20, COLOR_GREY);
    format_text(line, tr("Rounds won %d, lost %d."), g_run.rounds_won, g_run.rounds_lost);
    add_label(line, small_font(), 40, 82, 240, 20, COLOR_WHITE);
    if (g_run.has_rules && g_run.rules.seed[0])
        format_text(line, tr("Seed %s   Rules %08x   Started over: %d"), g_run.rules.seed,
                    (unsigned)g_run.settings_hash, g_run.restarts);
    else
        format_text(line, tr("Rules %08x   Started over: %d"), (unsigned)g_run.settings_hash, g_run.restarts);
    add_label(line, small_font(), 270, 82, 360, 20, COLOR_GREY);
}

/* The draft and each match, in two lines each, from the first one shown: the result, and what the
 * match's reward changed. */
static void add_score_entries() {
    char result[192];
    char change[640];
    int entry;
    int match;

    for (entry = g_score_top; entry < score_entry_count() && entry < g_score_top + SCORE_VISIBLE; entry++) {
        int pos_y = SCORE_LIST_Y + (entry - g_score_top) * SCORE_ENTRY_H;

        match = score_entry_match(entry);
        if (match < 0) {
            add_label(tr("The draft"), small_font(), 48, pos_y, 552, 20, COLOR_WHITE);
            continue;
        }
        describe_match(&g_run, match, result, sizeof result, change, sizeof change);
        add_label(result, small_font(), 48, pos_y, 552, 20, g_run.history[match].won ? COLOR_GREEN : COLOR_RED);
        if (change[0])
            add_label(change, small_font(), 68, pos_y + 17, 532, 20, COLOR_WHITE);
    }
}

void score_rebuild() {
    char line[192];
    int match;
    sts_deck deck;

    add_score_summary();
    /* What the deck beside it is. */
    match = score_entry_match(g_cursor);
    if (match < 0)
        format_text(line, "%s", tr("The draft"));
    else if (match == g_run.history_count - 1)
        format_text(line, "%s", tr("The final match"));
    else
        format_text(line, tr("After match %d"), g_run.history_forgotten + match + 1);
    add_label(line, big_font(), SCORE_DECK_X + 340, SCORE_DECK_Y, 240, 28, COLOR_WHITE);
    /* Above the cards that left, drawn below it. */
    if (sts_run_deck_after(&g_run, match, &deck) && match >= 0 && g_run.history[match].removed_count > 0)
        add_label(tr("Replaced"), small_font(), SCORE_DECK_X + 340, SCORE_DECK_Y + 30, 240, 20, COLOR_RED);
    add_score_entries();

    if (g_results_then == RESULTS_THEN_MENU)
        format_text(line, tr("%s: see this deck   %s: back to the menu"), BUTTON_A, BUTTON_B);
    else if (g_results_then == RESULTS_THEN_RUN)
        format_text(line, tr("%s: see this deck   %s: start over"), BUTTON_A, BUTTON_B);
    else if (!run_opened_from_menu())
        format_text(line, tr("%s: see this deck   %s: back"), BUTTON_A, BUTTON_B);
    else if (g_alt_armed)
        format_text(line, tr("Press %s again to discard this run and start over."), BUTTON_C);
    else
        format_text(line, tr("%s: see this deck   %s: back   %s twice: start over"), BUTTON_A, BUTTON_B, BUTTON_C);
    add_key_prompts(tr("Up/Down: choose"), line, g_alt_armed ? COLOR_RED : COLOR_GREY, NULL, COLOR_GREY);
}

/* The score screen's deck changes with the cursor, so its card images are kept by ID: the decks of
 * one run share most of their cards. */
#define SCORE_ART_MAX 64
static Sprite g_score_art[SCORE_ART_MAX];
static uint16_t g_score_art_id[SCORE_ART_MAX];
static int g_score_art_loaded[SCORE_ART_MAX];
static int g_score_art_count = 0;
static int g_score_art_character = -1;

static Sprite *score_art(uint16_t id) {
    int wau;

    if (g_score_art_character != g_run.character) {
        g_score_art_count = 0;
        g_score_art_character = g_run.character;
    }
    for (wau = 0; wau < g_score_art_count; wau++)
        if (g_score_art_id[wau] == id)
            return g_score_art_loaded[wau] ? &g_score_art[wau] : NULL;
    if (g_score_art_count == SCORE_ART_MAX)
        return NULL;
    g_score_art_id[g_score_art_count] = id;
    g_score_art_loaded[g_score_art_count] = load_card_sprite(&g_score_art[g_score_art_count], g_run.character, id,
                                                             0, 0, 1);
    g_score_art_count++;
    return g_score_art_loaded[g_score_art_count - 1] ? &g_score_art[g_score_art_count - 1] : NULL;
}

/* The deck after the chosen match, small, with the cards that match brought in outlined. */
static void draw_score_deck() {
    int match = score_entry_match(g_cursor);
    uint16_t brought_in[STS_RUN_CHANGE_MAX];
    int brought_in_count = 0;
    int wau;
    int card;
    sts_deck deck;

    if (!sts_run_deck_after(&g_run, match, &deck))
        return;
    if (match >= 0) {
        brought_in_count = g_run.history[match].added_count;
        memcpy(brought_in, g_run.history[match].added, sizeof brought_in);
    }
    for (wau = 0; wau < deck.count && wau < SMALL_CARD_SLOTS; wau++) {
        int pos_x = SCORE_DECK_X + (wau % SMALL_CARD_COLS) * SMALL_CARD_PITCH_X;
        int pos_y = SCORE_DECK_Y + (wau / SMALL_CARD_COLS) * SMALL_CARD_PITCH_Y;
        Sprite *sprite = score_art(deck.ids[wau]);

        /* Each copy brought in is outlined once. */
        for (card = 0; card < brought_in_count; card++) {
            if (brought_in[card] == deck.ids[wau]) {
                brought_in[card] = brought_in[--brought_in_count];
                draw_box(pos_x - 2, pos_y - 2, SMALL_CARD_W + 4, SMALL_CARD_H + 4, 0x6090FF90u, 0xFF90FF90u);
                break;
            }
        }
        if (sprite) {
            sprite->setSize({SMALL_CARD_IMAGE_W, SMALL_CARD_IMAGE_H});
            sprite->tint = COLOR_WHITE;
            sprite->setPosition({pos_x + SMALL_CARD_IMAGE_OFFSET_X, pos_y});
            sprite->draw();
        }
    }

    /* The cards that match took out are no longer in the deck, so they get a row of their own beside
     * it, under the key. */
    if (match < 0)
        return;
    for (card = 0; card < g_run.history[match].removed_count; card++) {
        int pos_x = SCORE_DECK_X + 340 + card * SMALL_CARD_PITCH_X;
        int pos_y = SCORE_DECK_Y + SMALL_CARD_PITCH_Y + 2;
        Sprite *sprite = score_art(g_run.history[match].removed[card]);

        draw_box(pos_x - 2, pos_y - 2, SMALL_CARD_W + 4, SMALL_CARD_H + 4, 0x60FF9090u, 0xFFFF9090u);
        if (sprite) {
            sprite->setSize({SMALL_CARD_IMAGE_W, SMALL_CARD_IMAGE_H});
            sprite->tint = COLOR_WHITE;
            sprite->setPosition({pos_x + SMALL_CARD_IMAGE_OFFSET_X, pos_y});
            sprite->draw();
        }
    }
}

void score_draw() {
    draw_cursor_box(36, SCORE_LIST_Y - 3 + (g_cursor - g_score_top) * SCORE_ENTRY_H, 568, SCORE_ENTRY_H - 2);
    draw_scrollbar(SCORE_LIST_Y, SCORE_VISIBLE * SCORE_ENTRY_H, SCORE_VISIBLE, score_entry_count(), g_score_top);
    draw_score_deck();
}

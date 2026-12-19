/* The screen that asks whether a run is over (ST_ASK_END), when its rules say it ends: at the match where it
 * ends, or on leaving its last set. Yes shows the score; no makes the run endless. */
#include "internal.h"
#include "screen_draw.h"

/* No first, where the cursor starts, as it can be undone by ending the run from the menu. */
enum { END_NO, END_YES, END_OPTION_COUNT };
#define END_ROW_Y 170
#define END_ROW_PITCH 88

void open_end_screen() {
    g_state = ST_ASK_END;
    g_cursor = END_NO;
    g_error[0] = 0;
    g_dirty = 1;
}

/* Back where the question came up: the deck screen from the menu, else the game. */
static void leave_end_screen() {
    if (run_opened_from_menu()) {
        SokuLib::playSEWaveBuffer(SokuLib::SFX_MENU_CONFIRM);
        enter_phase();
    } else {
        leave_deck_screen();
    }
}

static void go_on_with_run() {
    sts_deck before = g_run.deck;
    int owed = g_run.owed_count;

    sts_run_go_on(&g_run, &g_db, &g_settings);
    save_run();
    slog("the run for character %d goes on with no end, after %d matches", g_run.character, g_run.matches_played);
    if (owed > 0)
        show_owed_reward(&before);
    else
        leave_end_screen();
}

void on_end_event(screen_event event) {
    switch (event) {
    case EV_LEFT:
    case EV_RIGHT:
    case EV_UP:
    case EV_DOWN:
        g_cursor = (g_cursor + 1) % END_OPTION_COUNT;
        SokuLib::playSEWaveBuffer(SokuLib::SFX_MENU_MOVE);
        g_dirty = 1;
        break;
    case EV_CONFIRM:
        if (g_cursor == END_YES) {
            SokuLib::playSEWaveBuffer(SokuLib::SFX_MENU_CONFIRM);
            end_run_by_hand();
        } else {
            go_on_with_run();
        }
        break;
    default:
        break;
    }
}

/* ---------- drawing ---------- */

/* What the question is about: the match where the run ends, as its rules count them. */
static void add_match_reason() {
    char line[192];
    int count = sts_run_progress(&g_run, &g_settings);

    if (g_settings.run_ends_count == STS_RUN_COUNTS_WON)
        format_text(line, tr("That was win %d of %d."), count, g_settings.run_ends_after);
    else if (g_settings.run_ends_count == STS_RUN_COUNTS_LOST)
        format_text(line, tr("That was loss %d of %d."), count, g_settings.run_ends_after);
    else
        format_text(line, tr("That was match %d of %d."), count, g_settings.run_ends_after);
    add_label(line, small_font(), 40, 72, 580, 20, COLOR_GOLD);
    add_label(tr("Its rules end the run here."), small_font(), 40, 94, 580, 20, COLOR_WHITE);
}

/* Or the set left, the run's last. */
static void add_set_reason() {
    char line[192];
    const sts_set *set = &g_run.set;
    int lost = set->matches - set->won;

    if (set->against.name[0])
        format_text(line, tr("Your set against %s: %d-%d"), set->against.name, set->won, lost);
    else
        format_text(line, tr("Your set: %d-%d"), set->won, lost);
    add_label(line, small_font(), 40, 72, 580, 20, COLOR_GOLD);
    add_label(tr("That was the last set of this run."), small_font(), 40, 94, 580, 20, COLOR_WHITE);
}

void end_rebuild() {
    char line[192];
    int about_set = sts_run_asks_about_set(&g_run);
    int yes_y = END_ROW_Y + END_YES * END_ROW_PITCH;

    format_text(line, tr("%s: is this the end of the run?"), character_label(g_run.character));
    add_label(line, big_font(), 20, 16, 600, 30, COLOR_WHITE);
    if (about_set)
        add_set_reason();
    else
        add_match_reason();

    add_label(tr("No"), big_font(), 56, END_ROW_Y, 500, 28, COLOR_WHITE);
    add_label(tr("The run goes on with no end. You can end it later from the menu."), small_font(), 72,
              END_ROW_Y + 26, 520, 20, COLOR_GREY);
    if (!about_set)
        add_label(tr("This match's reward comes first."), small_font(), 72, END_ROW_Y + 44, 520, 20, COLOR_GREY);
    add_label(tr("Yes"), big_font(), 56, yes_y, 500, 28, COLOR_WHITE);
    add_label(tr("Shows the final score. This cannot be undone."), small_font(), 72, yes_y + 26, 520, 20, COLOR_GREY);

    format_text(line, tr("%s: select"), BUTTON_A);
    add_prompts(tr("Up/Down: choose"), line);
}

void end_draw() {
    draw_cursor_box(44, END_ROW_Y - 6 + g_cursor * END_ROW_PITCH, 552, 76);
}

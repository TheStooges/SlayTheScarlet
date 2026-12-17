/* The screen that asks whether the last set of a run is over (ST_SET_OVER). The players disconnecting looks
 * the same whether they were done or the connection dropped, so only the player can say. */
#include "internal.h"
#include "screen_draw.h"

/* Going on first, where the cursor starts, so an accidental press does not end the run. */
enum { SET_GOES_ON, SET_ENDS_RUN, SET_OPTION_COUNT };
#define SET_ROW_Y 170
#define SET_ROW_PITCH 88

void open_set_screen() {
    g_state = ST_SET_OVER;
    g_cursor = SET_GOES_ON;
    g_error[0] = 0;
    g_dirty = 1;
}

/* The deck stays in use, for more matches against the same opponent. */
static void go_on_with_set() {
    sts_run_keep_set(&g_run);
    save_run();
    slog("the set goes on, %d-%d so far", g_run.set.won, g_run.set.matches - g_run.set.won);
    if (run_opened_from_menu()) {
        SokuLib::playSEWaveBuffer(SokuLib::SFX_MENU_CONFIRM);
        enter_phase();
    } else {
        leave_deck_screen();
    }
}

static void end_run_at_set() {
    sts_run_end_at_set(&g_run);
    save_run();
    on_run_finished();
    SokuLib::playSEWaveBuffer(SokuLib::SFX_MENU_CONFIRM);
    enter_phase();
}

void on_set_event(screen_event event) {
    switch (event) {
    case EV_LEFT:
    case EV_RIGHT:
    case EV_UP:
    case EV_DOWN:
        g_cursor = (g_cursor + 1) % SET_OPTION_COUNT;
        SokuLib::playSEWaveBuffer(SokuLib::SFX_MENU_MOVE);
        g_dirty = 1;
        break;
    case EV_CONFIRM:
        if (g_cursor == SET_ENDS_RUN)
            end_run_at_set();
        else
            go_on_with_set();
        break;
    case EV_CANCEL:
        go_on_with_set();
        break;
    default:
        break;
    }
}

/* ---------- drawing ---------- */

void set_rebuild() {
    char line[192];
    const sts_set *set = &g_run.set;
    int lost = set->matches - set->won;
    int ends_y = SET_ROW_Y + SET_ENDS_RUN * SET_ROW_PITCH;

    format_text(line, tr("%s: is this run over?"), character_label(g_run.character));
    add_label(line, big_font(), 20, 16, 600, 30, COLOR_WHITE);
    if (set->against.name[0])
        format_text(line, tr("Your set against %s: %d-%d"), set->against.name, set->won, lost);
    else
        format_text(line, tr("Your set: %d-%d"), set->won, lost);
    add_label(line, small_font(), 40, 72, 580, 20, COLOR_GOLD);
    add_label(tr("If that set is over, it was the last one of this run."), small_font(), 40, 94, 580, 20, COLOR_WHITE);
    if (set->status == STS_SET_CUT_OFF)
        add_label(tr("Your last match was cut off, so it did not count."), small_font(), 40, 116, 580, 20, COLOR_RED);

    add_label(tr("The set is not over"), big_font(), 56, SET_ROW_Y, 500, 28, COLOR_WHITE);
    add_label(tr("Keeps your deck, to play on against the same opponent."), small_font(), 72, SET_ROW_Y + 26, 520, 20,
              COLOR_GREY);
    add_label(tr("A match against anyone else ends the run."), small_font(), 72, SET_ROW_Y + 44, 520, 20, COLOR_GREY);
    add_label(tr("End the run"), big_font(), 56, ends_y, 500, 28, COLOR_WHITE);
    add_label(tr("Shows the final score. This cannot be undone."), small_font(), 72, ends_y + 26, 520, 20, COLOR_GREY);

    format_text(line, tr("%s: select   %s: the set is not over"), BUTTON_A, BUTTON_B);
    add_prompts(tr("Up/Down: choose"), line);
}

void set_draw() {
    draw_cursor_box(44, SET_ROW_Y - 6 + g_cursor * SET_ROW_PITCH, 552, 76);
}

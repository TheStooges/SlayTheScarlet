/* The character menu: each character's run and what it is doing, the player switch, Settings, a random
 * character, and the gallery. */
#include <stdio.h>
#include "animations.h"
#include "internal.h"
#include "screen_draw.h"

/* The character the screen was last opened for, to come back to. */
static int g_character = 0;

/* What each of the selected player's saved runs is doing, as scan_saves last read it. */
typedef struct {
    int exists;
    sts_run_phase phase;
    int picks;
    uint32_t rules_hash;
    int rules_changed;   /* not finished, and made under other rules than the current ones */
    int has_results;     /* not finished, with a match played: the third button ends it rather than deletes it */
} saved_run;
static saved_run g_saved[STS_NUM_CHARACTERS];

typedef enum { TOGGLE_NONE, TOGGLE_USE, TOGGLE_STOP } choose_toggle;

void scan_saves() {
    int character;

    for (character = 0; character < STS_NUM_CHARACTERS; character++) {
        char path[MAX_PATH + 96];
        static sts_run tmp;
        saved_run *saved = &g_saved[character];

        run_path(path, sizeof path, character);
        saved->exists = sts_run_load(path, &tmp) == STS_RUN_OK;
        saved->phase = tmp.phase;
        saved->picks = tmp.picks_done;
        saved->rules_hash = tmp.settings_hash;
        /* A finished run is not played any more, so new rules do not matter to it. */
        saved->rules_changed = saved->exists && tmp.phase != STS_PHASE_FINISHED
            && tmp.settings_hash != sts_settings_hash(&g_settings);
        saved->has_results = saved->exists && sts_run_has_results(&tmp);
    }
}

int saved_run_follows(int character, uint32_t rules_hash) {
    return g_saved[character].exists && g_saved[character].phase != STS_PHASE_FINISHED
        && g_saved[character].rules_hash == rules_hash;
}

static void open_character(int character) {
    char path[MAX_PATH + 96];
    sts_run_status status;

    g_character = character;
    g_error[0] = 0;
    g_status[0] = 0;
    load_card_text(character);
    run_path(path, sizeof path, character);
    status = sts_run_load(path, &g_run);
    if (status == STS_RUN_IO) {
        start_new_run(character);
        return;
    }
    /* A finished run only shows its score, whatever the rules are now. */
    if (status == STS_RUN_OK && g_run.phase == STS_PHASE_FINISHED) {
        enter_phase();
        return;
    }
    if (status == STS_RUN_OK)
        status = sts_run_validate(&g_run, &g_db, &g_settings);
    if (status == STS_RUN_SETTINGS_CHANGED) {
        open_rules_screen();
        return;
    }
    if (status != STS_RUN_OK) {
        set_error(character_label(character), sts_run_status_str(status));
        return;
    }
    open_run();
}

void go_to_chooser_at(int cursor) {
    stop_viewing_past_deck();
    run_screens_from_menu();
    if (g_data_ok)
        scan_saves();
    g_state = ST_CHOOSE;
    g_cursor = cursor;
    g_alt_armed = 0;
    g_dirty = 1;
}

void go_to_chooser() {
    go_to_chooser_at(g_character);
}

/* What the toggle button does on the character screen for this character: stop using its run,
 * start using it, or nothing (no finished deck, rules changed, or runs are off). */
static choose_toggle choose_toggle_for(int character) {
    if (character < 0 || character >= STS_NUM_CHARACTERS || !g_data_ok || blocking_mod())
        return TOGGLE_NONE;
    if (run_deck_character() == character)
        return TOGGLE_STOP;
    if (g_saved[character].exists && !g_saved[character].rules_changed
        && (g_saved[character].phase == STS_PHASE_READY || g_saved[character].phase == STS_PHASE_REWARD)
        && rules_changed_character() != character)
        return TOGGLE_USE;
    return TOGGLE_NONE;
}

/* The same as the deck screen's toggle, without opening the run. Starting one stops any other. */
static void toggle_from_chooser(int character) {
    char path[MAX_PATH + 96];
    sts_run_status status;
    choose_toggle toggle = choose_toggle_for(character);

    if (toggle == TOGGLE_NONE)
        return;
    g_error[0] = 0;
    g_dirty = 1;
    if (toggle == TOGGLE_STOP) {
        deactivate_run_deck();
        SokuLib::playSEWaveBuffer(SokuLib::SFX_MENU_CANCEL);
        return;
    }
    run_path(path, sizeof path, character);
    status = sts_run_load(path, &g_run);
    if (status == STS_RUN_OK)
        status = sts_run_validate(&g_run, &g_db, &g_settings);
    if (status != STS_RUN_OK) {
        set_error(character_label(character), sts_run_status_str(status));
        return;
    }
    g_character = character;
    if (activate_run_deck())
        SokuLib::playSEWaveBuffer(SokuLib::SFX_MENU_CONFIRM);
}

/* The column the cursor had in the character grid, for coming back up from the last row. */
static int g_choose_column = 0;

static int on_last_choose_row() {
    return g_cursor == CHOOSE_SETTINGS || g_cursor == CHOOSE_RANDOM || g_cursor == CHOOSE_GALLERY;
}

/* The last row's entries from left to right, and the column each sits under. */
static const int g_last_row[] = {CHOOSE_SETTINGS, CHOOSE_RANDOM, CHOOSE_GALLERY};
static const int g_last_row_column[] = {0, COLS / 2, COLS - 1};
#define LAST_ROW_COUNT 3

static int last_row_index() {
    int wau;

    for (wau = 0; wau < LAST_ROW_COUNT; wau++)
        if (g_last_row[wau] == g_cursor)
            return wau;
    return 0;
}

/* ---------- a random character ----------
 * The character is picked first; with the roulette animation on, the cursor then jumps from character
 * to character at random, slowing down as the offer roulette does, and lands on it with its last step.
 * It never stops on the pick before then, nor twice on one character. The confirm button skips to it,
 * and cancel stops where it is. It is only for show (a local random state): the pick is made first. */

static sts_rng g_choose_rng;
static int g_choose_roulette = 0;
static int g_choose_target = 0;
static int g_choose_step = 0;
static int g_choose_wait = 0;

static int choose_roulette_running() {
    return g_choose_roulette;
}

static void open_character_from_menu(int character) {
    g_cursor = character;
    g_choose_column = character % COLS;
    SokuLib::playSEWaveBuffer(SokuLib::SFX_MENU_CONFIRM);
    open_character(character);
    g_dirty = 1;
}

/* A character for the cursor to jump to on the way: not the one it is on, nor the pick. */
static int random_other_character() {
    /* Before the first jump the cursor is on Random, not on a character, so only the pick is left out. */
    int on_grid = g_cursor >= 0 && g_cursor < STS_NUM_CHARACTERS && g_cursor != g_choose_target;
    int character = (int)sts_rng_below(&g_choose_rng, (uint32_t)(STS_NUM_CHARACTERS - 1 - on_grid));
    int low = on_grid && g_cursor < g_choose_target ? g_cursor : g_choose_target;
    int high = !on_grid ? -1 : g_cursor < g_choose_target ? g_choose_target : g_cursor;

    /* Counting past the ones left out, lowest first, every other character is as likely. */
    if (character >= low)
        character++;
    if (high >= 0 && character >= high)
        character++;
    return character;
}

static void choose_random_character() {
    LARGE_INTEGER ticks;

    QueryPerformanceCounter(&ticks);
    sts_rng_seed(&g_choose_rng, (uint64_t)ticks.QuadPart, 0x6368);
    g_choose_target = (int)sts_rng_below(&g_choose_rng, STS_NUM_CHARACTERS);
    slog("random character: %d", g_choose_target);
    g_choose_roulette = 1;
    /* Without the roulette, the cursor goes straight to the pick and rests there, as at the roulette's
     * end, so the pick shows before its screen opens. */
    if (!g_settings.reward_roulette) {
        g_choose_step = ROULETTE_STEPS;
        g_choose_wait = ROULETTE_HOLD;
        g_cursor = g_choose_target;
        SokuLib::playSEWaveBuffer(SokuLib::SFX_MENU_CONFIRM);
        g_error[0] = 0;
        g_dirty = 1;
        return;
    }
    g_choose_step = 0;
    g_choose_wait = roulette_gap(0);
    g_cursor = random_other_character();
    g_error[0] = 0;
    g_dirty = 1;
}

void choose_tick() {
    if (!g_choose_roulette || g_state != ST_CHOOSE) {
        g_choose_roulette = 0;
        return;
    }
    if (--g_choose_wait > 0)
        return;
    if (g_choose_step == ROULETTE_STEPS) {
        g_choose_roulette = 0;
        open_character_from_menu(g_choose_target);
        return;
    }
    g_choose_step++;
    g_cursor = g_choose_step == ROULETTE_STEPS ? g_choose_target : random_other_character();
    g_dirty = 1;
    if (g_choose_step == ROULETTE_STEPS) {
        SokuLib::playSEWaveBuffer(SokuLib::SFX_MENU_CONFIRM);
        g_choose_wait = ROULETTE_HOLD;
    } else {
        SokuLib::playSEWaveBuffer(SokuLib::SFX_MENU_MOVE);
        g_choose_wait = roulette_gap(g_choose_step);
    }
}

/* While it runs: confirm goes straight to the pick, cancel stops on the character under the cursor. */
static void on_choose_roulette_event(screen_event event) {
    if (event == EV_CONFIRM) {
        g_choose_roulette = 0;
        open_character_from_menu(g_choose_target);
    } else if (event == EV_CANCEL) {
        g_choose_roulette = 0;
        g_choose_column = g_cursor % COLS;
        SokuLib::playSEWaveBuffer(SokuLib::SFX_MENU_CANCEL);
        g_dirty = 1;
    }
}

/* The row the cursor is on: 0 for the player switch, then the character rows, then Settings and the
 * gallery. */
static int choose_row() {
    if (g_cursor == CHOOSE_PLAYER)
        return 0;
    if (on_last_choose_row())
        return CHOOSE_ROWS - 1;
    return 1 + g_cursor / COLS;
}

/* Up and down go through the rows, wrapping round. The last row has Settings under the first column,
 * a random character under the middle one and the gallery under the last: the nearest is chosen. */
static void move_choose_vertically(int direction) {
    int row = choose_row();

    if (row > 0 && row < CHOOSE_ROWS - 1)
        g_choose_column = g_cursor % COLS;
    row = (row + direction + CHOOSE_ROWS) % CHOOSE_ROWS;
    if (row == 0)
        g_cursor = CHOOSE_PLAYER;
    else if (row == CHOOSE_ROWS - 1)
        g_cursor = g_choose_column > COLS / 2 ? CHOOSE_GALLERY : g_choose_column == COLS / 2 ? CHOOSE_RANDOM
                 : CHOOSE_SETTINGS;
    else
        g_cursor = (row - 1) * COLS + g_choose_column;
}

/* The menu shows the other player's runs, if that player has a profile of their own. */
static void switch_player() {
    int other = 1 - g_player;

    if (!player_available(other)) {
        SokuLib::playSEWaveBuffer(SokuLib::SFX_MENU_CANCEL);
        set_error(tr("Player 2"), tr("on the same profile as player 1"));
        g_dirty = 1;
        return;
    }
    select_player(other);
    if (g_data_ok)
        scan_saves();
    SokuLib::playSEWaveBuffer(SokuLib::SFX_MENU_MOVE);
    g_error[0] = 0;
    g_dirty = 1;
}

/* 1 if the third button ends the run under the cursor, rather than deleting it. */
static int ends_run(int cursor) {
    return cursor >= 0 && cursor < STS_NUM_CHARACTERS && g_saved[cursor].has_results;
}

/* Ends a character's run from the character menu and shows its score, whatever its rules are now. */
static void end_run_from_menu(int character) {
    char path[MAX_PATH + 96];
    sts_run_status status;

    run_path(path, sizeof path, character);
    status = sts_run_load(path, &g_run);
    if (status != STS_RUN_OK) {
        set_error(character_label(character), sts_run_status_str(status));
        return;
    }
    g_character = character;
    load_card_text(character);
    forget_rules_changed(character);
    slog("the run for character %d was ended from the character menu", character);
    end_run_by_hand();
}

/* Deletes a character's run from the character menu. Opening the character afterwards starts a new
 * draft. A run in use stops first, which puts the player's own deck back. */
static void delete_run(int character) {
    char path[MAX_PATH + 96];

    discard_run(character);
    run_path(path, sizeof path, character);
    if (remove(path) != 0) {
        set_error(character_label(character), tr("the run could not be deleted"));
        return;
    }
    slog("deleted the run for character %d", character);
    g_error[0] = 0;
    g_character = character;
    scan_saves();
}

/* The player switch: left, right and confirm change player; the buttons for runs do nothing. Returns
 * 1 if the event was for it. */
static int on_player_switch_event(screen_event event) {
    if (g_cursor != CHOOSE_PLAYER)
        return 0;
    if (event == EV_LEFT || event == EV_RIGHT || event == EV_CONFIRM) {
        switch_player();
        return 1;
    }
    return event == EV_ALT || event == EV_TOGGLE;
}

/* The last row has Settings, a random character and the gallery: left and right go between them,
 * wrapping round, and the buttons for runs do nothing there. Going back up then lands on the column
 * above the entry. Returns 1 if the event was for it. */
static int on_last_row_event(screen_event event) {
    if (!on_last_choose_row())
        return 0;
    if (event == EV_ALT || event == EV_TOGGLE)
        return 1;
    if (event != EV_LEFT && event != EV_RIGHT)
        return 0;
    int index = (last_row_index() + (event == EV_RIGHT ? 1 : LAST_ROW_COUNT - 1)) % LAST_ROW_COUNT;

    g_cursor = g_last_row[index];
    g_choose_column = g_last_row_column[index];
    SokuLib::playSEWaveBuffer(SokuLib::SFX_MENU_MOVE);
    g_error[0] = 0;
    g_dirty = 1;
    return 1;
}

/* Confirm opens what the cursor is on: an entry of the last row, or a character. */
static void confirm_choice() {
    if (g_cursor == CHOOSE_SETTINGS) {
        open_settings();
        return;
    }
    if (g_cursor == CHOOSE_GALLERY) {
        open_gallery();
        return;
    }
    if (g_cursor == CHOOSE_RANDOM) {
        if (g_data_ok && !blocking_mod())
            choose_random_character();
        return;
    }
    if (g_data_ok && !blocking_mod()) {
        SokuLib::playSEWaveBuffer(SokuLib::SFX_MENU_CONFIRM);
        open_character(g_cursor);
    }
    g_dirty = 1;
}

void on_choose_event(screen_event event) {
    if (g_choose_roulette) {
        on_choose_roulette_event(event);
        return;
    }
    /* With a mod loaded that runs do not work with, the menu only shows why, and only closes. */
    if (blocking_mod()) {
        if (event == EV_CANCEL) {
            SokuLib::playSEWaveBuffer(SokuLib::SFX_MENU_CANCEL);
            g_state = ST_CLOSED;
        }
        return;
    }
    if (on_player_switch_event(event) || on_last_row_event(event))
        return;
    switch (event) {
    /* Left and right wrap around within a row, as up and down do within a column. */
    case EV_LEFT:  g_cursor = g_cursor - g_cursor % COLS + (g_cursor % COLS + COLS - 1) % COLS; break;
    case EV_RIGHT: g_cursor = g_cursor - g_cursor % COLS + (g_cursor % COLS + 1) % COLS; break;
    case EV_UP:    move_choose_vertically(-1); break;
    case EV_DOWN:  move_choose_vertically(1); break;
    case EV_CONFIRM:
        confirm_choice();
        return;
    case EV_CANCEL:
        SokuLib::playSEWaveBuffer(SokuLib::SFX_MENU_CANCEL);
        g_state = ST_CLOSED;
        return;
    case EV_ALT:
        /* Nothing to delete on a character with no run. A run with results ends, showing its score. */
        if (g_data_ok && !blocking_mod() && run_file_exists(g_cursor) && alt_twice()) {
            if (ends_run(g_cursor))
                end_run_from_menu(g_cursor);
            else
                delete_run(g_cursor);
        }
        g_dirty = 1;
        return;
    case EV_TOGGLE:
        toggle_from_chooser(g_cursor);
        return;
    case EV_CARD:   /* no card to show here */
        return;
    }
    SokuLib::playSEWaveBuffer(SokuLib::SFX_MENU_MOVE);
    g_error[0] = 0;
    g_dirty = 1;
}

/* ---------- drawing ---------- */

/* What a character's run is doing, under its name on the main menu, and the colour to show it in.
 * Empty for a character with no run. */
static void run_status(int character, char (&out)[128], unsigned *color) {
    out[0] = 0;
    *color = COLOR_WHITE;
    if (!g_saved[character].exists)
        return;
    if (g_saved[character].rules_changed) {
        format_text(out, tr("Rules changed"));
        *color = COLOR_RED;
    } else if (g_saved[character].phase == STS_PHASE_DRAFT) {
        format_text(out, tr("Draft %d/%d"), g_saved[character].picks,
                    sts_settings_draft_length(&g_settings, character));
        *color = COLOR_GOLD;
    } else if (g_saved[character].phase == STS_PHASE_REWARD) {
        format_text(out, tr("Reward waiting"));
        *color = COLOR_GOLD;
    } else if (g_saved[character].phase == STS_PHASE_FINISHED) {
        format_text(out, tr("Finished"));
        *color = COLOR_GREY;
    } else if (g_saved[character].phase == STS_PHASE_ENDING) {
        format_text(out, tr("Is it over?"));
        *color = COLOR_GOLD;
    } else if (run_deck_character() == character) {
        format_text(out, tr("In use"));
        *color = COLOR_GREEN;
    } else {
        format_text(out, tr("Deck ready"));
        *color = COLOR_GREY;
    }
}

void choose_rebuild() {
    int character;
    char line[128];

    /* With a mod loaded that runs do not work with, the menu only says so. */
    if (blocking_mod()) {
        add_label(tr("Slay the Scarlet"), big_font(), 20, 16, 600, 30, COLOR_WHITE);
        format_text(line, tr("Slay the Scarlet does not work alongside %s."), blocking_mod());
        add_label(line, small_font(), 20, 200, 600, 20, COLOR_RED);
        add_label(tr("Disable it, then restart the game."), small_font(), 20, 218,
                  600, 20, COLOR_RED);
        format_text(line, tr("%s: close"), BUTTON_B);
        add_prompts(NULL, line);
        return;
    }
    add_label(choose_roulette_running() ? tr("Slay the Scarlet: a choice overflowing with romance")
                                        : tr("Slay the Scarlet: choose a character"),
              big_font(), 20, 16, 600, 30, COLOR_WHITE);
    if (g_settings.seed[0]) {
        format_text(line, tr("Currently set seed: %s."), g_settings.seed);
        add_label(line, small_font(), 20, 396, 600, 20, COLOR_GOLD);
    }
    if (g_settings.starter_enabled)
        add_label(tr("Starting decks are on."),
                  small_font(), 20, 396, 600, 20, COLOR_GOLD);   /* above three lines of key prompts */
    /* Whose runs these are: the selected player in gold, and their profile. */
    add_label(tr("Player 1"), big_font(), CELL_X(0) + 6, CHOOSE_PLAYER_Y, 110, 26,
              g_player == 0 ? COLOR_GOLD : COLOR_GREY);
    add_label(tr("Player 2"), big_font(), CELL_X(1) + 6, CHOOSE_PLAYER_Y, 110, 26,
              g_player == 1 ? COLOR_GOLD : COLOR_GREY);
    format_text(line, tr("Profile: %s"), player_profile_name(g_player));
    add_label(line, small_font(), CELL_X(2) + 6, CHOOSE_PLAYER_Y + 6, 350, 20, COLOR_GREY);
    add_label(tr("Settings"), big_font(), CHOOSE_SETTINGS_X + 6, CHOOSE_SETTINGS_Y + 4, 200, 26, COLOR_WHITE);
    add_label(tr("Random"), big_font(), CHOOSE_RANDOM_X + 6, CHOOSE_RANDOM_Y + 4, 110, 26, COLOR_WHITE);
    add_label(tr("Gallery"), big_font(), CHOOSE_GALLERY_X + 6, CHOOSE_GALLERY_Y + 4, 110, 26, COLOR_WHITE);
    for (character = 0; character < STS_NUM_CHARACTERS; character++) {
        int pos_x = CELL_X(character);
        int pos_y = CELL_Y(character);
        unsigned color;

        add_label(character_label(character), big_font(), pos_x + 6, pos_y + 6, 110, 26, COLOR_WHITE);
        run_status(character, line, &color);
        add_label(line, small_font(), pos_x + 6, pos_y + 32, 110, 20, color);
    }
    {
        char toggle[192];

        toggle[0] = 0;
        if (choose_roulette_running()) {
            format_text(line, tr("%s: skip"), BUTTON_A);
            add_prompts(NULL, line);
            return;
        }
        switch (choose_toggle_for(g_cursor)) {
        case TOGGLE_USE:
            format_text(toggle, tr("%s: use %s's run"), BUTTON_D, character_label(g_cursor));
            break;
        case TOGGLE_STOP:
            format_text(toggle, tr("%s: stop using %s's run"), BUTTON_D, character_label(g_cursor));
            break;
        case TOGGLE_NONE:
            break;
        }
        if (g_alt_armed && ends_run(g_cursor))
            format_text(line, tr("Press %s again to end this character's run and see its score."), BUTTON_C);
        else if (g_alt_armed)
            format_text(line, tr("Press %s again to delete this character's run."), BUTTON_C);
        else if (g_cursor == CHOOSE_PLAYER)
            format_text(line, tr("%s: close"), BUTTON_B);
        else if (g_cursor == CHOOSE_SETTINGS || g_cursor == CHOOSE_RANDOM || g_cursor == CHOOSE_GALLERY
                 || !run_file_exists(g_cursor))
            format_text(line, tr("%s: open   %s: close"), BUTTON_A, BUTTON_B);
        else if (ends_run(g_cursor))
            format_text(line, tr("%s: open   %s: close   %s twice: end run"), BUTTON_A, BUTTON_B, BUTTON_C);
        else
            format_text(line, tr("%s: open   %s: close   %s twice: delete run"), BUTTON_A, BUTTON_B, BUTTON_C);
        add_key_prompts(g_cursor == CHOOSE_PLAYER ? tr("Up/Down: choose   Left/Right: switch player")
                                                  : tr("Arrows: choose"),
                        line, g_alt_armed ? COLOR_RED : COLOR_GREY, toggle, COLOR_GREY);
    }
}

void choose_draw() {
    if (blocking_mod())
        return;   /* only the warning: no cursor */
    if (g_cursor == CHOOSE_PLAYER)
        draw_cursor_box(CELL_X(0), CHOOSE_PLAYER_Y - 4, CELL_W * 2 + 4, 30);
    else if (g_cursor == CHOOSE_SETTINGS)
        draw_cursor_box(CHOOSE_SETTINGS_X, CHOOSE_SETTINGS_Y, 116, 32);
    else if (g_cursor == CHOOSE_GALLERY)
        draw_cursor_box(CHOOSE_GALLERY_X, CHOOSE_GALLERY_Y, 116, 32);
    else if (g_cursor == CHOOSE_RANDOM)
        draw_cursor_box(CHOOSE_RANDOM_X, CHOOSE_RANDOM_Y, 116, 32);
    else
        draw_cursor_box(CELL_X(g_cursor), CELL_Y(g_cursor), CELL_W, CELL_H);
}

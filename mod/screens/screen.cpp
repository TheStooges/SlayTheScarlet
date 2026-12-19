/* The mod's screens: the state they share, and what each input does. Input becomes events, which this
 * passes on to the screen on show; each screen handles its own (choose_screen.cpp, run_screen.cpp and
 * the others), so a spectator's screen can be driven by network events instead. */
#include "internal.h"

screen_state g_state = ST_CLOSED;
int g_cursor = 0;
int g_alt_armed = 0;
int g_dirty = 1;
char g_error[256];
char g_status[256];

void set_error(const char *what, const char *detail) {
    format_text(g_error, "%s: %s", what, detail);
    g_dirty = 1;
}

/* Left and right wrap around within a row, as on the character menu; a shorter last row wraps at
 * its own end. Up and down keep the column, wrapping between the top and bottom rows, and land on
 * the nearest card of a shorter last row when the column is past its end. The column is remembered
 * through that row, as the character menu does, so going down and back up returns to the same card. */
static int g_grid_column = 0;
/* Where the cursor was left. */
static int g_grid_last_cursor = -1;
static int g_grid_last_count = -1;

/* How many cards the grid's row starting at row_start holds. */
static int grid_row_length(int row_start, int count) {
    return count - row_start < DECK_COLS ? count - row_start : DECK_COLS;
}

int card_grid_column(int index, int count, int last_row_right) {
    int row_start = index / DECK_COLS * DECK_COLS;
    int row_length = grid_row_length(row_start, count);

    return index - row_start + (last_row_right ? DECK_COLS - row_length : 0);
}

void move_card_grid(screen_event event, int count, int last_row_right) {
    int rows;
    int row;
    int row_start;
    int row_length;
    int place;

    if (count <= 0)
        return;
    rows = (count + DECK_COLS - 1) / DECK_COLS;
    row = g_cursor / DECK_COLS;
    row_start = row * DECK_COLS;
    row_length = grid_row_length(row_start, count);
    if (row_length <= 0)
        return;   /* not expected: the cursor is on a card */
    place = g_cursor - row_start;
    /* Anything else that moved the cursor (a new screen, a new deck) sets the column afresh. */
    if (g_cursor != g_grid_last_cursor || count != g_grid_last_count)
        g_grid_column = card_grid_column(g_cursor, count, last_row_right);
    if (event == EV_RIGHT || event == EV_LEFT) {
        g_cursor = row_start + (place + (event == EV_RIGHT ? 1 : row_length - 1)) % row_length;
        g_grid_column = card_grid_column(g_cursor, count, last_row_right);
    } else {
        row = (row + (event == EV_DOWN ? 1 : rows - 1)) % rows;
        row_start = row * DECK_COLS;
        row_length = grid_row_length(row_start, count);
        place = g_grid_column - (last_row_right ? DECK_COLS - row_length : 0);
        if (place < 0)
            place = 0;
        if (place >= row_length)
            place = row_length - 1;
        g_cursor = row_start + place;
    }
    g_grid_last_cursor = g_cursor;
    g_grid_last_count = count;
    SokuLib::playSEWaveBuffer(SokuLib::SFX_MENU_MOVE);
    g_dirty = 1;
}

/* Pressing the third button twice gives up on a run, so one slip cannot lose it. Both presses make
 * a sound, as on the rule change screen, so the first one is noticed. */
int alt_twice() {
    /* The first press warns with a sound of its own (048), as what follows cannot be undone. */
    if (!g_alt_armed) {
        play_common_sound(48);
        g_alt_armed = 1;
        g_dirty = 1;
        return 0;
    }
    SokuLib::playSEWaveBuffer(SokuLib::SFX_MENU_CONFIRM);
    g_alt_armed = 0;
    return 1;
}

static void handle_event(screen_event event) {
    if (event != EV_ALT && g_alt_armed) {
        g_alt_armed = 0;
        g_dirty = 1;
    }
    switch (g_state) {
    case ST_CHOOSE:         on_choose_event(event); break;
    case ST_DRAFT:
    case ST_DECK:
    case ST_REWARD:
    case ST_REWARD_TYPE:
    case ST_REWARD_REMOVE:
    case ST_REWARD_CONFIRM:
    case ST_ROULETTE:
    case ST_SWEEP:
        on_run_event(event);
        break;
    case ST_RULES:          on_rules_event(event); break;
    case ST_RULES_RESTORE:  on_rules_restore_event(event); break;
    case ST_ASK_END:        on_end_event(event); break;
    case ST_SETTINGS:       on_settings_event(event); break;
    case ST_SETTINGS_CONFIRM: on_settings_confirm_event(event); break;
    case ST_SCORE:          on_score_event(event); break;
    case ST_GALLERY_KINDS:
    case ST_GALLERY_CHARACTERS:
    case ST_GALLERY_CARDS:
        on_gallery_event(event);
        break;
    case ST_OPPONENT:       on_opponent_event(event); break;
    case ST_WATCH:          break;   /* a spectator's: no input */
    case ST_CLOSED:         break;
    }
}

int screen_is_open() {
    return g_state != ST_CLOSED;
}

void screen_open() {
    g_error[0] = 0;
    g_status[0] = 0;
    load_data();
    go_to_chooser();
    SokuLib::playSEWaveBuffer(SokuLib::SFX_MENU_CONFIRM);
}

int repeats_while_held(int held) {
    if (held < 0)
        held = -held;
    return held == 1 || (held >= 30 && held % 6 == 0);
}

/* Esc goes back as the cancel button does, on the frame it goes down and only while the game's
 * window has focus. It is followed even while the seed's text box has it, so the press that closes
 * the box does not also leave the screen. */
static int g_escape_was_down = 0;

static int escape_pressed() {
    DWORD process = 0;
    int down;

    GetWindowThreadProcessId(GetForegroundWindow(), &process);
    down = process == GetCurrentProcessId() && (GetAsyncKeyState(VK_ESCAPE) & 0x8000) != 0;
    if (down && !g_escape_was_down) {
        g_escape_was_down = 1;
        return 1;
    }
    g_escape_was_down = down;
    return 0;
}

void screen_update(const SokuLib::KeyInput &input) {
    int escape;

    /* Only a spectator's loading screen draws ST_WATCH, and it takes no input: a scene that does has
     * left it behind (back to the title, say). */
    if (g_state == ST_WATCH) {
        g_state = ST_CLOSED;
        return;
    }

    run_tick();
    choose_tick();
    opponent_tick();
    card_sounds_tick();
    escape = escape_pressed();
    if (text_entry_key()) {
        text_entry_update();
        return;
    }
    screen_light_prompts(input, escape);
    if (input.horizontalAxis < 0 && repeats_while_held(input.horizontalAxis))
        handle_event(EV_LEFT);
    else if (input.horizontalAxis > 0 && repeats_while_held(input.horizontalAxis))
        handle_event(EV_RIGHT);
    if (input.verticalAxis < 0 && repeats_while_held(input.verticalAxis))
        handle_event(EV_UP);
    else if (input.verticalAxis > 0 && repeats_while_held(input.verticalAxis))
        handle_event(EV_DOWN);
    if (input.a == 1)
        handle_event(EV_CONFIRM);
    else if (input.b == 1 || escape)
        handle_event(EV_CANCEL);
    else if (input.c == 1)
        handle_event(EV_ALT);
    else if (input.d == 1)
        handle_event(EV_TOGGLE);
    else if (input.spellcard == 1)
        handle_event(EV_CARD);
    card_sounds_follow_offers();
}

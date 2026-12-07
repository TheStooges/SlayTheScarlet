/* The screens for a run made under other rules than settings.ini now has: continue under the current
 * rules, go back to the run's own (after showing what settings.ini would change), or start over. */
#include "internal.h"
#include "screen_draw.h"

/* The choices on the rule change screen. Carrying on, and going back to the run's own rules, are left
 * out when they are not possible. */
typedef enum { RULES_CARRY_ON, RULES_RESTORE, RULES_BACK, RULES_START_OVER, RULES_OPTION_COUNT } rules_option;
#define RULES_ROW_Y 150
#define RULES_ROW_PITCH 64

static rules_option g_rules_options[RULES_OPTION_COUNT];
static int g_rules_option_count = 0;
static int g_rules_start_over_armed = 0;
static int g_rules_restore_others = 0;   /* other runs that going back to this run's rules would affect */
static int g_rules_continue_ends = 0;    /* continuing would end the run: it is past the new Run ends */
static int g_rule_table_top = 0;         /* the first line of the rule change table in view */
static char g_rules_problem[128];

/* How many lines of the rule change table fit: fewer with the note on other runs under it. */
static int rule_table_rows_shown(void)
{
    return 16 - 2 * (g_rules_restore_others > 0);
}

/* Works out whether g_run, made under other rules, can continue under the current ones. */
void open_rules_screen(void)
{
    static sts_run trial;
    sts_run_status status;

    int can_continue;
    int can_restore;

    g_state = ST_RULES;
    g_cursor = 0;
    g_rules_start_over_armed = 0;
    g_rules_problem[0] = 0;
    g_dirty = 1;

    trial = g_run;
    status = sts_run_adopt_rules(&trial, &g_db, &g_settings);
    can_continue = g_settings.allow_rule_changes && status == STS_RUN_OK;
    /* A Run ends lowered below where the run is ends it as it continues; the screen warns first. */
    g_rules_continue_ends = can_continue && trial.phase == STS_PHASE_FINISHED;
    can_restore = sts_run_rules_restorable(&g_run);
    /* Back first, where the cursor starts, so an accidental press changes nothing. */
    g_rules_option_count = 0;
    g_rules_options[g_rules_option_count++] = RULES_BACK;
    if (can_continue)
        g_rules_options[g_rules_option_count++] = RULES_CARRY_ON;
    if (can_restore)
        g_rules_options[g_rules_option_count++] = RULES_RESTORE;
    g_rules_options[g_rules_option_count++] = RULES_START_OVER;
    if (!g_settings.allow_rule_changes) {
        format_text(g_rules_problem, tr("The current settings do not allow a run to continue under new rules."));
    } else if (status != STS_RUN_OK) {
        sts_deck_status deck = sts_deck_validate(&g_run.deck, &g_settings.rules, NULL);

        format_text(g_rules_problem, tr("It cannot continue under them: %s."),
                    deck != STS_DECK_OK ? sts_deck_status_str(deck) : sts_run_status_str(status));
    }
}

static void carry_on_under_new_rules(void)
{
    sts_run_status status = sts_run_adopt_rules(&g_run, &g_db, &g_settings);

    if (status != STS_RUN_OK) {
        set_error(tr("Could not continue"), sts_run_status_str(status));
        return;
    }
    slog("run for character %d now follows the current rules", g_run.character);
    SokuLib::playSEWaveBuffer(SokuLib::SFX_MENU_CONFIRM);
    save_run();
    /* The run may already have ended under the new rules. */
    if (g_run.phase == STS_PHASE_FINISHED) {
        forget_rules_changed(g_run.character);
        on_run_finished();
        enter_phase();
        return;
    }
    /* The run that was in use before the rules changed goes back into use. */
    if (rules_changed_character() == g_run.character && g_run.phase != STS_PHASE_DRAFT)
        activate_run_deck();
    enter_phase();
}

/* First shows what settings.ini would change, and which other runs it would affect. */
static void ask_to_go_back_to_run_rules(void)
{
    g_error[0] = 0;
    describe_rule_changes(&g_run.rules);
    g_rules_restore_others = runs_following_other_rules(&g_run.rules);
    g_rule_table_top = 0;
    g_state = ST_RULES_RESTORE;
    g_dirty = 1;
    SokuLib::playSEWaveBuffer(SokuLib::SFX_MENU_CONFIRM);
}

/* Puts the rules the run was made under back into settings.ini, so it continues as it was. */
static void go_back_to_run_rules(void)
{
    sts_run_status status;

    g_dirty = 1;
    if (!restore_rules(&g_run.rules)) {
        SokuLib::playSEWaveBuffer(SokuLib::SFX_MENU_CANCEL);
        return;
    }
    /* The restored file is loaded and checked like any other, so check the run fits it. */
    status = sts_run_validate(&g_run, &g_db, &g_settings);
    if (status != STS_RUN_OK) {
        set_error(tr("Could not continue"), sts_run_status_str(status));
        SokuLib::playSEWaveBuffer(SokuLib::SFX_MENU_CANCEL);
        return;
    }
    slog("run for character %d continues under its own rules again", g_run.character);
    SokuLib::playSEWaveBuffer(SokuLib::SFX_MENU_CONFIRM);
    enter_phase();
}

static void start_over_from_rules(void)
{
    /* A second press is needed, so one slip cannot lose the run. */
    if (!g_rules_start_over_armed) {
        g_rules_start_over_armed = 1;
        play_common_sound(48);   /* the warning, as in alt_twice */
        g_dirty = 1;
        return;
    }
    g_rules_start_over_armed = 0;
    g_error[0] = 0;
    g_status[0] = 0;
    SokuLib::playSEWaveBuffer(SokuLib::SFX_MENU_CONFIRM);
    start_new_run(g_run.character);
}

void on_rules_event(screen_event event)
{
    switch (event) {
    case EV_LEFT:
    case EV_RIGHT:
    case EV_UP:
    case EV_DOWN: {
        int count = g_rules_option_count;
        int step = (event == EV_DOWN || event == EV_RIGHT) ? 1 : count - 1;

        if (count <= 0)
            break;
        g_cursor = (g_cursor + step) % count;
        g_rules_start_over_armed = 0;
        SokuLib::playSEWaveBuffer(SokuLib::SFX_MENU_MOVE);
        g_dirty = 1;
        break;
    }
    case EV_CONFIRM:
        switch (g_rules_options[g_cursor]) {
        case RULES_CARRY_ON:
            carry_on_under_new_rules();
            break;
        case RULES_RESTORE:
            ask_to_go_back_to_run_rules();
            break;
        case RULES_OPTION_COUNT:
            break;
        case RULES_BACK:
            SokuLib::playSEWaveBuffer(SokuLib::SFX_MENU_CANCEL);
            go_to_chooser();
            break;
        case RULES_START_OVER:
            start_over_from_rules();
            break;
        }
        break;
    case EV_CANCEL:
        SokuLib::playSEWaveBuffer(SokuLib::SFX_MENU_CANCEL);
        if (g_rules_start_over_armed) {
            g_rules_start_over_armed = 0;
            g_dirty = 1;
        } else {
            go_to_chooser();
        }
        break;
    default:
        break;
    }
}

void on_rules_restore_event(screen_event event)
{
    int last_top = rule_table_line_count() - rule_table_rows_shown();

    switch (event) {
    /* Up and down scroll the table, when it is too long for the screen. */
    case EV_UP:
    case EV_DOWN:
        if ((event == EV_UP && g_rule_table_top > 0) || (event == EV_DOWN && g_rule_table_top < last_top)) {
            g_rule_table_top += event == EV_UP ? -1 : 1;
            SokuLib::playSEWaveBuffer(SokuLib::SFX_MENU_MOVE);
            g_dirty = 1;
        }
        break;
    case EV_CONFIRM:
        go_back_to_run_rules();
        break;
    case EV_CANCEL:
        SokuLib::playSEWaveBuffer(SokuLib::SFX_MENU_CANCEL);
        g_error[0] = 0;
        g_state = ST_RULES;
        g_dirty = 1;
        break;
    default:
        break;
    }
}

/* ---------- drawing ---------- */

/* What going back to the run's rules would change in settings.ini, before it does. */
static void rebuild_rules_restore(void)
{
    char line[256];
    int pos_y;
    int lines = rule_table_line_count();

    format_text(line, tr("%s: go back to this run's rules"), character_label(g_run.character));
    add_label(line, big_font(), 20, 16, 600, 30, COLOR_WHITE);
    add_label(tr("These settings in settings.ini would change:"), small_font(), 40, 58, 580, 20, COLOR_WHITE);

    add_rule_change_table(g_rule_table_top, rule_table_rows_shown());
    pos_y = RULE_TABLE_Y + (lines < rule_table_rows_shown() ? lines : rule_table_rows_shown()) * RULE_TABLE_ROW_H;
    if (g_rules_restore_others > 0) {
        format_text(line, tr("Then these runs would show Rules changed: %s"), settings_affected_runs());
        add_wrapped(line, small_font(), 40, pos_y + 6, 580, 17, HELP_COLUMNS, 1, 2, COLOR_RED);
    }
    format_text(line, tr("%s: change the rules   %s: back"), BUTTON_A, BUTTON_B);
    add_prompts(lines > rule_table_rows_shown() ? tr("Up/Down: scroll") : NULL, line);
}

static void rebuild_rules(void)
{
    char line[192];
    int wau;

    format_text(line, tr("%s: the rules have changed"), character_label(g_run.character));
    add_label(line, big_font(), 20, 16, 600, 30, COLOR_WHITE);
    add_label(tr("This run was made under different rules."),
              small_font(), 40, 72, 580, 20, COLOR_WHITE);
    add_label(g_rules_problem, small_font(), 40, 96, 580, 20, COLOR_RED);
    /* Where to allow it, when the setting is what stops the run continuing. */
    if (!g_settings.allow_rule_changes)
        add_label(tr("To allow it, turn on \"Continue after rule changes\" in Settings, Runs."),
                  small_font(), 40, 118, 580, 20, COLOR_WHITE);

    for (wau = 0; wau < g_rules_option_count; wau++) {
        int pos_y = RULES_ROW_Y + wau * RULES_ROW_PITCH;
        const char *note = NULL;
        unsigned note_color = COLOR_GREY;

        switch (g_rules_options[wau]) {
        case RULES_CARRY_ON:
            add_label(tr("Continue under the current rules"), big_font(), 56, pos_y, 500, 28, COLOR_WHITE);
            if (g_rules_continue_ends) {
                note = tr("Ends the run now: it has already reached the new end.");
                note_color = COLOR_RED;
            } else {
                note = tr("Your deck and progress stay as they are.");
            }
            break;
        case RULES_RESTORE:
            add_label(tr("Go back to this run's rules"), big_font(), 56, pos_y, 500, 28, COLOR_WHITE);
            note = tr("Changes settings.ini back to the rules this run was made under.");
            break;
        case RULES_OPTION_COUNT:
            break;
        case RULES_BACK:
            add_label(tr("Back"), big_font(), 56, pos_y, 500, 28, COLOR_WHITE);
            note = tr("Changes nothing for now.");
            break;
        case RULES_START_OVER:
            add_label(tr("Start over"), big_font(), 56, pos_y, 500, 28, g_rules_start_over_armed ? COLOR_RED : COLOR_WHITE);
            note = tr("Discards this deck and its progress.");
            break;
        }
        if (note)
            add_label(note, small_font(), 72, pos_y + 26, 540, 20, note_color);
    }
    if (g_rules_start_over_armed)
        format_text(line, tr("Press %s again to discard this run.   %s: cancel"), BUTTON_A, BUTTON_B);
    else
        format_text(line, tr("%s: select   %s: back"), BUTTON_A, BUTTON_B);
    add_key_prompts(tr("Up/Down: choose"), line, g_rules_start_over_armed ? COLOR_RED : COLOR_GREY, NULL, COLOR_GREY);
}

void rules_rebuild(void)
{
    if (g_state == ST_RULES)
        rebuild_rules();
    else
        rebuild_rules_restore();
}

void rules_draw(void)
{
    if (g_state == ST_RULES)
        draw_box(44, RULES_ROW_Y - 6 + g_cursor * RULES_ROW_PITCH, 552, 58,
                 g_rules_start_over_armed ? WARNING_FILL : CURSOR_FILL,
                 g_rules_start_over_armed ? WARNING_BORDER : CURSOR_BORDER);
    else
        draw_scrollbar(RULE_TABLE_Y, rule_table_rows_shown() * RULE_TABLE_ROW_H, rule_table_rows_shown(),
                       rule_table_line_count(), g_rule_table_top);
}

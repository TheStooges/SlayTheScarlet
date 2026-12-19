/* The settings screen: settings.ini as a list to change in game, opened from the character menu.
 * It edits a copy of the file's settings and writes back only the values that changed, so the
 * file's comments and layout survive and it can still be shared as a rules file. */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "internal.h"
#include "screen_draw.h"

/* One setting on the settings screen. Its help is a few lines: some always shown, and some about one
 * value (help_value, as the file writes it), shown only while that value is selected. */
#define SETTINGS_HELP_LINES 8
typedef struct {
    const char *section;
    const char *key;
    const char *label;
    const char *help[SETTINGS_HELP_LINES];
    const char *help_value[SETTINGS_HELP_LINES];   /* NULL: always shown */
    int help_count;
    int disabled;   /* needs another setting changed first: shown grey, and the cursor skips it */
} settings_row;
#define MAX_SETTINGS_ROWS 48
/* The settings are split into menus, listed in this order and followed by Save changes. */
enum { SETTINGS_MENU_DRAFT, SETTINGS_MENU_REWARD, SETTINGS_MENU_RUN, SETTINGS_MENU_NETPLAY,
       SETTINGS_MENU_DISPLAY, SETTINGS_MENU_COUNT };
#define SETTINGS_LIST_Y 56
#define SETTINGS_ROW_H 19
#define SETTINGS_VISIBLE_ROWS 14

static settings_row g_settings_rows[MAX_SETTINGS_ROWS];
static int g_settings_row_count = 0;
static int g_settings_top = 0;
static int g_settings_leave_armed = 0;
static int g_settings_menu = -1;   /* the open menu, or -1 on the list of menus */
static char g_settings_affected[192];
static sts_settings g_settings_edit;

/* The file as it was when the screen opened. Saving checks nobody changed it in the meantime. */
static sts_settings g_settings_file;

/* Rows are built into whichever list is being filled: the open menu's, or a scratch one. */
static settings_row *g_build_rows;
static int g_build_count;

/* Adds a setting with the first line of its help. Settings with a choice of values explain each
 * value on a line of its own, added with add_help_line. */
static settings_row *add_row(const char *section, const char *key, const char *label, const char *help) {
    settings_row *row;

    if (g_build_count >= MAX_SETTINGS_ROWS)
        return NULL;
    row = &g_build_rows[g_build_count++];
    memset(row, 0, sizeof *row);
    row->section = section;
    row->key = key;
    row->label = label;
    if (help)
        row->help[row->help_count++] = help;
    return row;
}

/* A help line shown whatever the value. */
static void add_help_line(settings_row *row, const char *line) {
    if (row && row->help_count < SETTINGS_HELP_LINES)
        row->help[row->help_count++] = line;
}

/* A help line about one value, shown only while it is selected. */
static void add_value_help(settings_row *row, const char *value, const char *line) {
    if (row && row->help_count < SETTINGS_HELP_LINES) {
        row->help_value[row->help_count] = value;
        row->help[row->help_count++] = line;
    }
}

static int settings_help_shown(const settings_row *row, int line) {
    char value[64];

    if (!row->help_value[line])
        return 1;
    sts_settings_get(&g_settings_edit, row->section, row->key, value, sizeof value);
    return strcmp(value, row->help_value[line]) == 0;
}

/* The draft and the reward have the same offer settings. How many cards an offer shows, how many
 * copies it gives, and the rarity odds are only set in code, by decision: items may change them later. */
static void add_offer_rows(const char *section) {
    settings_row *row;

    row = add_row(section, "card_types", tr("Card types"), NULL);
    add_value_help(row, "random", tr("Random: every individual card is equally likely."));
    add_value_help(row, "weighted", tr("Weighted: each card type appears roughly as often as the others."));
    add_value_help(row, "one_of_each",
                   tr("One of each: every offer shows a system card, a skill card, and a spell card."));
}

static const char *settings_menu_name(int menu) {
    switch (menu) {
    case SETTINGS_MENU_DRAFT:  return tr("Draft");
    case SETTINGS_MENU_REWARD: return tr("Rewards");
    case SETTINGS_MENU_RUN:    return tr("Runs");
    case SETTINGS_MENU_NETPLAY: return tr("Netplay");
    case SETTINGS_MENU_DISPLAY: return tr("Display");
    }
    return tr("Save changes");
}

static const char *settings_menu_help(int menu) {
    switch (menu) {
    case SETTINGS_MENU_DRAFT:  return tr("Building the deck.");
    case SETTINGS_MENU_REWARD: return tr("Card rewards and deck changes.");
    case SETTINGS_MENU_RUN:    return tr("General run settings.");
    case SETTINGS_MENU_NETPLAY: return tr("Online play and spectating.");
    case SETTINGS_MENU_DISPLAY: return tr("Display settings.");
    }
    return tr("Writes the changes from every menu to settings.ini.");
}

/* The settings of one menu, built into rows. Returns how many. Only settings.ini's settings are here
 * (sts_settings_in_file), each in the menu it belongs with; the ones that are not rules are in Display,
 * or in Netplay and Runs where they are about those. */
static int build_menu_rows(int menu, settings_row *rows) {
    settings_row *row;

    g_build_rows = rows;
    g_build_count = 0;
    switch (menu) {
    case SETTINGS_MENU_DRAFT:
        row = add_row("starter", "enabled", tr("Starting deck"), NULL);
        add_value_help(row, "true", tr("On: 8 set cards for the character to start, then 12 picks fill the rest."));
        add_value_help(row, "false", tr("Off: each draft starts from an empty deck and takes 20 picks."));
        add_offer_rows("draft");
        break;
    case SETTINGS_MENU_REWARD:
        row = add_row("reward", "mode", tr("Reward mode"), NULL);
        add_value_help(row, "replace", tr("Replace a card: the deck size stays a fixed 20, like the base game."));
        add_value_help(row, "skip", tr("No offers: the deck never changes after a match."));
        add_help_line(row, tr("Variable deck size coming soon, please wait warmly..."));
        row = add_row("reward", "who_picks", tr("When you get an offer"), NULL);
        add_value_help(row, "both", tr("After every match: you get an offer, win or lose."));
        add_value_help(row, "winner", tr("Only if you win: no offer after a loss."));
        add_value_help(row, "loser", tr("Only if you lose: no offer after a win."));
        row = add_row("reward", "offer_pick", tr("What comes into the deck"), NULL);
        add_value_help(row, "choose", tr("Choose an offer: pick one of the offers."));
        add_value_help(row, "random", tr("Random: one of the offers is picked for you."));
        add_help_line(row, tr("With \"What leaves the deck\" on Random too, the swap happens by itself."));
        add_value_help(row, "random", tr("Skip, Reroll, Pin, and Ban cannot be used."));
        row = add_row("reward", "replacement", tr("What leaves the deck"), NULL);
        add_value_help(row, "choose", tr("Choose cards: pick exactly which cards leave."));
        add_value_help(row, "by_type", tr("Choose a type: random cards of the chosen type leave."));
        add_value_help(row, "random", tr("Random: the cards that leave are chosen at random."));
        row = add_row("reward", "deck_manipulation", tr("Deck manipulation"), NULL);
        add_value_help(row, "once_per_run",
                       tr("Once per run: Skip, Reroll, Pin, and Ban can each be used once in a run."));
        add_value_help(row, "never", tr("Never: Skip, Reroll, Pin, and Ban cannot be used."));
        row = add_row("reward", "time_limit", tr("Time limit"), NULL);
        add_value_help(row, "true",
                       tr("On: 30 seconds to take an offer. When time runs out, what is left is chosen at random."));
        add_value_help(row, "false", tr("Off: take as long as you like."));
        add_offer_rows("reward");
        break;
    case SETTINGS_MENU_RUN:
        row = add_row("run", "seed", tr("Set seed"), NULL);
        add_value_help(row, "", tr("Off: each draft is random."));
        add_help_line(row, tr("A set seed fixes the draft and rewards."));
        add_help_line(row, tr("Accepts letters, digits, hyphens, and underscores."));
        row = add_row("run", "ends", tr("Run ends"), NULL);
        add_value_help(row, "endless", tr("Endless: the run goes on until you start over."));
        add_value_help(row, "matches", tr("After matches: the run ends after a chosen number of matches."));
        add_value_help(row, "matches", tr("At the last match, you are asked whether the run is over."));
        add_value_help(row, "sets", tr("After sets: the run ends after a chosen number of sets."));
        add_value_help(row, "sets", tr("A set is every match against one opponent until you disconnect."));
        add_value_help(row, "sets", tr("If the connection drops during a match, the set goes on."));
        add_value_help(row, "sets", tr("After the last set, you are asked whether the run is over."));
        if (g_settings_edit.run_ends != STS_RUN_ENDS_NEVER) {
            int sets = g_settings_edit.run_ends == STS_RUN_ENDS_SETS;

            row = add_row("run", "ends_count", sets ? tr("Which sets count") : tr("Which matches count"), NULL);
            add_value_help(row, "all", sets ? tr("All: every set counts, ties too.") : tr("All: every match counts."));
            add_value_help(row, "won", sets ? tr("Won: only sets where you won more matches than you lost.")
                                            : tr("Won: only matches you won."));
            add_value_help(row, "lost", sets ? tr("Lost: only sets where you lost more matches than you won.")
                                             : tr("Lost: only matches you lost."));
            row = add_row("run", "ends_after", sets ? tr("Number of sets") : tr("Number of matches"), NULL);
            add_help_line(row, sets ? tr("From 1 to 20.") : tr("From 1 to 20. Counts matches, not rounds."));
        }
        row = add_row("run", "deck", tr("Deck slot"),
                      tr("Which of the character's four decks the mod's deck replaces while in use."));
        add_help_line(row, tr("Your own deck stays safe in your profile and comes back afterwards."));
        row = add_row("run", "allow_rule_changes", tr("Continue after rule changes"), NULL);
        add_value_help(row, "true", tr("On: a run made under different rules continues if its deck is still legal."));
        add_value_help(row, "false", tr("Off: a run made under different rules can only start over."));
        break;
    case SETTINGS_MENU_NETPLAY:
        row = add_row("netplay", "share_changes", tr("Share deck changes with your opponent"), NULL);
        add_value_help(row, "true", tr("On: after a match, you and your opponent see each other's deck changes."));
        add_value_help(row, "false", tr("Off: neither of you sees the other's deck changes."));
        add_help_line(row, tr("Requires both players to have it enabled."));
        add_help_line(row, tr("This is not a rule."));
        row = add_row("netplay", "spectator_changes", tr("Show deck changes when spectating"), NULL);
        add_value_help(row, "true", tr("On: the cards each player's deck gained and lost show while you watch."));
        add_value_help(row, "false", tr("Off: deck changes are not shown."));
        add_help_line(row, tr("This is not a rule."));
        row = add_row("netplay", "rule_warnings", tr("Warn about different rules"), NULL);
        add_value_help(row, "true", tr("On: character select warns when your opponent's rules or seed differ."));
        add_value_help(row, "false", tr("Off: no warning about rules or seed."));
        add_help_line(row, tr("A different version of the mod always warns."));
        add_help_line(row, tr("This is not a rule."));
        break;
    case SETTINGS_MENU_DISPLAY:
        row = add_row("display", "rarity_effects", tr("Rarity effects"), NULL);
        add_value_help(row, "true", tr("On: uncommon and rare offers show their effects and play their sounds."));
        add_value_help(row, "false", tr("Off: no effects or sounds. The outlines still show the rarity."));
        add_help_line(row, tr("This is not a rule."));
        row = add_row("reward", "roulette", tr("Roulette animation"), NULL);
        add_value_help(row, "true", tr("On: the cursor runs over the choices."));
        add_value_help(row, "false", tr("Off: the result shows straight away."));
        add_help_line(row, tr("Only for random picks, or when time runs out."));
        add_help_line(row, tr("This is not a rule. The roulette is cosmetic; the pick is the same either way."));
        row = add_row("draft", "show_deck", tr("Show the deck while drafting"), NULL);
        add_value_help(row, "true", tr("On: the deck so far is shown beside the draft's offers."));
        add_value_help(row, "false", tr("Off: a blind draft."));
        add_help_line(row, tr("This is not a rule."));
        break;
    }
    return g_build_count;
}

static void build_rows() {
    g_settings_row_count = g_settings_menu >= 0 ? build_menu_rows(g_settings_menu, g_settings_rows) : 0;
}

static int settings_row_changed(const settings_row *row);

static int settings_menu_changed(int menu) {
    static settings_row rows[MAX_SETTINGS_ROWS];
    int count = build_menu_rows(menu, rows);
    int wau;

    for (wau = 0; wau < count; wau++)
        if (settings_row_changed(&rows[wau]))
            return 1;
    return 0;
}

/* The words for a choice, as the screen shows them. Card types stay English, as in the game. */
static const char *choice_text(const char *raw) {
    if (strcmp(raw, "true") == 0) return tr("On");
    if (strcmp(raw, "false") == 0) return tr("Off");
    if (strcmp(raw, "both") == 0) return tr("After every match");
    if (strcmp(raw, "winner") == 0) return tr("Only if you win");
    if (strcmp(raw, "loser") == 0) return tr("Only if you lose");
    if (strcmp(raw, "replace") == 0) return tr("Replace a card");
    if (strcmp(raw, "skip") == 0) return tr("No offers");
    if (strcmp(raw, "choose") == 0) return tr("Choose cards");
    if (strcmp(raw, "by_type") == 0) return tr("Choose a type");
    if (strcmp(raw, "random") == 0) return tr("Random");
    if (strcmp(raw, "weighted") == 0) return tr("Weighted");
    if (strcmp(raw, "one_of_each") == 0) return tr("One of each");
    if (strcmp(raw, "never") == 0) return tr("Never");
    if (strcmp(raw, "once_per_run") == 0) return tr("Once per run");
    if (strcmp(raw, "endless") == 0) return tr("Endless");
    if (strcmp(raw, "matches") == 0) return tr("After matches");
    if (strcmp(raw, "sets") == 0) return tr("After sets");
    if (strcmp(raw, "all") == 0) return tr("All");
    if (strcmp(raw, "won") == 0) return tr("Won");
    if (strcmp(raw, "lost") == 0) return tr("Lost");
    return NULL;
}

static void settings_value_text(const settings_row *row, char *out, size_t size) {
    char raw[256];
    const char *words;

    out[0] = 0;
    if (!row->key)
        return;
    sts_settings_get(&g_settings_edit, row->section, row->key, raw, sizeof raw);
    /* The other "choose" is about the cards that leave. */
    if (strcmp(row->key, "offer_pick") == 0 && strcmp(raw, "choose") == 0)
        words = tr("Choose an offer");
    else if (strcmp(row->key, "seed") == 0)
        words = raw[0] ? raw : tr("Off");
    else if (strcmp(row->section, "run") == 0 && strcmp(row->key, "deck") == 0)
        words = strcmp(raw, "2") == 0 ? tr("Deck 2") : strcmp(raw, "3") == 0 ? tr("Deck 3")
              : strcmp(raw, "4") == 0 ? tr("Deck 4") : tr("Deck 1");
    else
        words = choice_text(raw);
    format_bounded(out, size, "%s", words ? words : raw);
}

/* The deck slot the settings being edited name, 1 to 4. */
static int edited_run_deck() {
    return g_settings_edit.run_deck;
}

static int settings_row_changed(const settings_row *row) {
    char before[256];
    char now[256];

    if (!row->key)
        return 0;
    sts_settings_get(&g_settings_file, row->section, row->key, before, sizeof before);
    sts_settings_get(&g_settings_edit, row->section, row->key, now, sizeof now);
    return strcmp(before, now) != 0;
}

static int has_unsaved_changes() {
    return !sts_settings_equal(&g_settings_edit, &g_settings_file);
}

static void settings_path(char (&out)[MAX_PATH + 32]) {
    format_text(out, "%ssettings.ini", g_dir);
}

/* Reads settings.ini as it is now. A missing file is the defaults. Returns 0 if it does not parse. */
static int read_settings_file(sts_settings *out) {
    char path[MAX_PATH + 32];
    int line = 0;
    sts_settings_status status;

    settings_path(path);
    status = sts_settings_load(path, out, &line);
    if (status == STS_SETTINGS_OK || status == STS_SETTINGS_IO)
        return 1;
    {
        char where[64];
        format_text(where, tr("settings.ini line %d"), line);
        set_error(where, sts_settings_status_str(status));
    }
    return 0;
}

static void scroll_to_cursor() {
    if (g_cursor < g_settings_top)
        g_settings_top = g_cursor;
    if (g_cursor >= g_settings_top + SETTINGS_VISIBLE_ROWS)
        g_settings_top = g_cursor - SETTINGS_VISIBLE_ROWS + 1;
}

void open_settings() {
    g_error[0] = 0;
    g_status[0] = 0;
    if (!read_settings_file(&g_settings_file)) {
        SokuLib::playSEWaveBuffer(SokuLib::SFX_MENU_CANCEL);
        g_dirty = 1;
        return;
    }
    g_settings_edit = g_settings_file;
    g_settings_menu = -1;
    build_rows();
    g_state = ST_SETTINGS;
    g_cursor = 0;
    g_settings_top = 0;
    g_settings_leave_armed = 0;
    g_dirty = 1;
    SokuLib::playSEWaveBuffer(SokuLib::SFX_MENU_CONFIRM);
}

/* Rebuilds the list, which depends on the settings, keeping the cursor on the same setting. */
static void rebuild_rows_keeping_cursor() {
    const char *section = g_settings_rows[g_cursor].section;
    const char *key = g_settings_rows[g_cursor].key;
    int wau;

    build_rows();
    for (wau = 0; wau < g_settings_row_count; wau++) {
        if (g_settings_rows[wau].key && strcmp(g_settings_rows[wau].section, section) == 0
            && strcmp(g_settings_rows[wau].key, key) == 0) {
            g_cursor = wau;
            break;
        }
    }
    if (g_cursor >= g_settings_row_count)
        g_cursor = g_settings_row_count - 1;
    scroll_to_cursor();
}

static void move_settings_cursor(int direction) {
    /* The list of menus ends with Save changes. */
    int count = g_settings_menu < 0 ? SETTINGS_MENU_COUNT + 1 : g_settings_row_count;
    int steps;

    if (count <= 0)
        return;
    /* Greyed-out settings are passed over. */
    for (steps = 0; steps < count; steps++) {
        g_cursor = (g_cursor + direction + count) % count;
        if (g_settings_menu < 0 || !g_settings_rows[g_cursor].disabled)
            break;
    }
    scroll_to_cursor();
    SokuLib::playSEWaveBuffer(SokuLib::SFX_MENU_MOVE);
    g_dirty = 1;
}

/* Whether the screen steps onto the setting's current value. Without the mod on both sides, a reward
 * cannot change the deck size, so the reward only steps between replacing a card and no offers. Some
 * values are left off the screen by decision, kept for items to use: Mostly System, Skill, and Spell
 * card types, and an offer at random. The file takes the same values (sts_settings_value_offered). */
static int value_on_screen(const settings_row *row) {
    return sts_settings_value_offered(&g_settings_edit, row->section, row->key);
}

static void change_setting(int direction) {
    const settings_row *row = &g_settings_rows[g_cursor];
    int wau;

    if (g_settings_menu < 0)
        return;
    if (!row->key || row->disabled || !sts_settings_step(&g_settings_edit, row->section, row->key, direction)) {
        SokuLib::playSEWaveBuffer(SokuLib::SFX_MENU_CANCEL);
        return;
    }
    for (wau = 0; wau < 8 && !value_on_screen(row); wau++)
        sts_settings_step(&g_settings_edit, row->section, row->key, direction);
    /* No more offers than the screen fits. */
    if (g_settings_edit.draft.offer_count > OFFERS_ON_SCREEN)
        g_settings_edit.draft.offer_count = OFFERS_ON_SCREEN;
    if (g_settings_edit.reward.offer_count > OFFERS_ON_SCREEN)
        g_settings_edit.reward.offer_count = OFFERS_ON_SCREEN;
    rebuild_rows_keeping_cursor();
    g_error[0] = 0;
    g_status[0] = 0;
    g_settings_leave_armed = 0;
    SokuLib::playSEWaveBuffer(SokuLib::SFX_MENU_MOVE);
    g_dirty = 1;
}

static void reset_setting() {
    const settings_row *row = &g_settings_rows[g_cursor];
    sts_settings defaults;
    char value[256];

    if (g_settings_menu < 0)
        return;
    if (!row->key || row->disabled) {
        SokuLib::playSEWaveBuffer(SokuLib::SFX_MENU_CANCEL);
        return;
    }
    sts_settings_defaults(&defaults);
    sts_settings_get(&defaults, row->section, row->key, value, sizeof value);
    sts_settings_set(&g_settings_edit, row->section, row->key, value);
    rebuild_rows_keeping_cursor();
    g_error[0] = 0;
    g_status[0] = 0;
    SokuLib::playSEWaveBuffer(SokuLib::SFX_MENU_CONFIRM);
    g_dirty = 1;
}

const char *offers_off_screen(const sts_settings *settings) {
    static char message[160];

    if (settings->draft.offer_count <= OFFERS_ON_SCREEN
        && (settings->reward.mode == STS_REWARD_SKIP || settings->reward.offer_count <= OFFERS_ON_SCREEN))
        return NULL;
    format_text(message, tr("Cards per pick and cards per offer can be at most %d."), OFFERS_ON_SCREEN);
    return message;
}

/* Why the settings cannot be saved, in the words the screen uses for each setting. */
static void describe_problem(sts_settings_problem problem, const sts_settings_problem_info *info, char *out,
                             size_t size) {
    (void)info;
    out[0] = 0;
    switch (problem) {
    case STS_PROBLEM_NONE:
        return;
    case STS_PROBLEM_RUN_ENDS_AFTER:
        format_bounded(out, size, tr("The number of matches or sets must be from 1 to %d."),
                       STS_RUN_ENDS_AFTER_MAX);
        break;
    /* The rest are about settings only code sets (sts_settings_in_file): the player cannot cause them or
     * fix them, so they only ask for a report. The log names the problem (sts_settings_validate). */
    default:
        format_bounded(out, size, "%s", tr("The rules built into the mod do not work together. Please report this."));
        break;
    }
    out[size - 1] = 0;
}

/* After new rules: the run in use stops if they changed its rules, as it does at start-up, and
 * a run stopped that way comes back if they match its rules again. */
static void apply_rules_to_player_run() {
    char path[MAX_PATH + 96];
    static sts_run run;
    sts_run_status status;
    int in_use = run_deck_character();
    int character = in_use >= 0 ? in_use : rules_changed_character();

    if (character < 0 || !g_data_ok)
        return;
    run_path(path, sizeof path, character);
    status = sts_run_load(path, &run);
    if (status == STS_RUN_OK)
        status = sts_run_validate(&run, &g_db, &g_settings);
    if (in_use >= 0) {
        if (status == STS_RUN_SETTINGS_CHANGED)
            suspend_run_deck_for_rules();
        return;
    }
    if (status == STS_RUN_OK && run.phase != STS_PHASE_DRAFT && run.phase != STS_PHASE_FINISHED) {
        g_run = run;
        activate_run_deck();
    }
}

/* New rules reach the run each player has in use: it stops if it no longer follows them, and a run
 * stopped for its rules comes back if they are changed back. */
static void apply_rules_to_active_run() {
    int selected = g_player;
    int player;

    for (player = 0; player < RUN_PLAYERS; player++) {
        if (!player_available(player))
            continue;
        select_player(player);
        apply_rules_to_player_run();
    }
    select_player(selected);
}

/* The characters whose saved runs follow the current rules but would not follow the new ones, for both
 * players: player 2's are named as theirs. */
static int list_affected_runs(uint32_t new_hash) {
    uint32_t old_hash = sts_settings_hash(&g_settings);
    int character;
    int count = 0;
    int selected = g_player;
    int player;
    size_t used = 0;

    g_settings_affected[0] = 0;
    if (new_hash == old_hash)
        return 0;
    for (player = 0; player < RUN_PLAYERS; player++) {
        if (!player_available(player))
            continue;
        select_player(player);
        scan_saves();
        for (character = 0; character < STS_NUM_CHARACTERS; character++) {
            char name[96];

            /* A finished run is not played any more, so its rules do not matter. */
            if (!saved_run_follows(character, old_hash))
                continue;
            if (player == 1)
                format_text(name, tr("%s (player 2)"), character_label(character));
            else
                format_text(name, "%s", character_label(character));
            if (used + strlen(name) + 3 < sizeof g_settings_affected)
                used += (size_t)format_bounded(g_settings_affected + used, sizeof g_settings_affected - used, "%s%s",
                                              count ? ", " : "", name);
            count++;
        }
    }
    select_player(selected);
    scan_saves();
    return count;
}

static int write_settings_file() {
    char path[MAX_PATH + 32];
    char temporary[MAX_PATH + 40];
    size_t length = 0;
    size_t rewritten_length = 0;
    char *text;
    char *rewritten;
    sts_settings on_disk;
    FILE *file;
    int ok;

    settings_path(path);
    /* Someone may have edited the file since the screen opened; saving would undo their edit. */
    if (!read_settings_file(&on_disk))
        return 0;
    if (!sts_settings_equal(&on_disk, &g_settings_file)) {
        set_error(tr("Cannot save"), tr("Settings were changed outside the game. Leave and open Settings again."));
        return 0;
    }
    text = sts_read_file(path, &length);
    rewritten = sts_settings_rewrite(text, text ? length : 0, &g_settings_edit, &rewritten_length);
    free(text);
    if (!rewritten) {
        set_error(tr("Cannot save"), tr("Settings could not be read."));
        return 0;
    }
    /* A new file replaces the old one in one step, so a failed write cannot leave half a file. */
    format_text(temporary, "%s.new", path);
    file = fopen(temporary, "wb");
    ok = file && fwrite(rewritten, 1, rewritten_length, file) == rewritten_length;
    if (file)
        ok = fclose(file) == 0 && ok;
    free(rewritten);
    if (ok)
        ok = MoveFileExA(temporary, path, MOVEFILE_REPLACE_EXISTING | MOVEFILE_WRITE_THROUGH) != 0;
    if (!ok) {
        remove(temporary);
        set_error(tr("Cannot save"), tr("Settings could not be written."));
        return 0;
    }
    return 1;
}

/* Checks the new settings, asks first if they change the rules of saved runs, then saves. */
/* Why the settings being edited cannot be saved, or NULL: a rule out of bounds, more offers than fit on
 * screen, or a starting deck card a character cannot use. */
static const char *reason_not_to_save(const sts_settings *compatible) {
    static char reason[192];
    sts_settings_problem_info info;
    sts_settings_problem found = sts_settings_check(&g_settings_edit, &info);
    const char *problem;

    describe_problem(found, &info, reason, sizeof reason);
    problem = found != STS_PROBLEM_NONE ? reason : offers_off_screen(&g_settings_edit);
    /* Cards that do not belong to a character can only come from the file, so its words will do. */
    if (!problem && g_data_ok)
        problem = sts_run_check_starters(&g_db, compatible);
    return problem;
}

static void save_settings(int confirmed) {
    static sts_settings compatible;
    const char *problem;

    g_error[0] = 0;
    g_status[0] = 0;
    g_dirty = 1;
    if (!has_unsaved_changes()) {
        SokuLib::playSEWaveBuffer(SokuLib::SFX_MENU_CANCEL);
        format_text(g_status, "%s", tr("Nothing has changed."));
        return;
    }
    compatible = g_settings_edit;
    sts_settings_force_compatible(&compatible);
    problem = reason_not_to_save(&compatible);
    if (problem) {
        SokuLib::playSEWaveBuffer(SokuLib::SFX_MENU_CANCEL);
        set_error(tr("Cannot save"), problem);
        g_state = ST_SETTINGS;
        return;
    }
    if (!confirmed && list_affected_runs(sts_settings_hash(&compatible)) > 0) {
        SokuLib::playSEWaveBuffer(SokuLib::SFX_MENU_CONFIRM);
        g_state = ST_SETTINGS_CONFIRM;
        return;
    }
    g_state = ST_SETTINGS;
    if (!write_settings_file()) {
        SokuLib::playSEWaveBuffer(SokuLib::SFX_MENU_CANCEL);
        return;
    }
    slog("settings.ini saved from the settings screen");
    g_settings_file = g_settings_edit;

    /* The new rules apply straight away. */
    g_data_ok = 0;
    if (!load_data()) {
        SokuLib::playSEWaveBuffer(SokuLib::SFX_MENU_CANCEL);
        return;
    }
    apply_rules_to_active_run();
    move_run_decks_to_setting();
    format_text(g_status, "%s", tr("Saved."));
    SokuLib::playSEWaveBuffer(SokuLib::SFX_MENU_CONFIRM);
}

/* settings.ini as it is now, with these rules in place of its own. The settings that are not rules
 * keep the file's values. Returns 0, with g_error set, if the file cannot be read. */
static int file_with_rules(const sts_settings *rules, sts_settings *out) {
    char rule[64];
    int wau;

    if (!read_settings_file(out))
        return 0;
    for (wau = 0; wau < sts_settings_rule_count(); wau++)
        if (sts_settings_rule_text(rules, wau, rule, sizeof rule))
            sts_settings_set_rule(out, rule);
    return 1;
}

int runs_following_other_rules(const sts_settings *rules) {
    static sts_settings changed;

    g_settings_affected[0] = 0;
    if (!file_with_rules(rules, &changed))
        return 0;
    sts_settings_force_compatible(&changed);
    return list_affected_runs(sts_settings_hash(&changed));
}

const char *settings_affected_runs() {
    return g_settings_affected;
}

typedef struct {
    int menu;
    const char *label;
    char now[96];
    char restored[96];
} rule_change;
#define RULE_CHANGE_MAX (SETTINGS_MENU_COUNT * MAX_SETTINGS_ROWS)
static rule_change g_rule_changes[RULE_CHANGE_MAX];
static int g_rule_change_count = 0;

int rule_table_line_count() {
    int wau;
    int count = 0;
    int menu = -1;

    /* A line for each change, and one for each menu's name above its changes. */
    for (wau = 0; wau < g_rule_change_count; wau++) {
        count += 1 + (g_rule_changes[wau].menu != menu);
        menu = g_rule_changes[wau].menu;
    }
    return count;
}

/* The settings already looked at, by section and key, so a row that shows under both settings is listed
 * once. */
typedef struct {
    const char *section[SETTINGS_MENU_COUNT * MAX_SETTINGS_ROWS];
    const char *key[SETTINGS_MENU_COUNT * MAX_SETTINGS_ROWS];
    int count;
} seen_rows;

static int already_listed(const seen_rows *seen, const settings_row *row) {
    for (int wau = 0; wau < seen->count; wau++)
        if (strcmp(seen->section[wau], row->section) == 0 && strcmp(seen->key[wau], row->key) == 0)
            return 1;
    return 0;
}

static void add_rule_change(int menu, const settings_row *row, const char *now, const char *restored) {
    rule_change *change = &g_rule_changes[g_rule_change_count++];

    change->menu = menu;
    change->label = row->label;
    format_text(change->now, "%s", now);
    format_text(change->restored, "%s", restored);
}

/* The rule changes on one menu, with its rows as they show under `shown`: each value as the screen shows
 * it, under the settings in the file (current) and under the run's (changed). */
static void add_menu_changes(int menu, const sts_settings *shown, const sts_settings *current,
                             const sts_settings *changed, seen_rows *seen) {
    static settings_row rows[MAX_SETTINGS_ROWS];
    int count;

    g_settings_edit = *shown;
    count = build_menu_rows(menu, rows);
    for (int wau = 0; wau < count && g_rule_change_count < RULE_CHANGE_MAX; wau++) {
        char before[128];
        char after[128];

        if (!rows[wau].key || already_listed(seen, &rows[wau]))
            continue;
        seen->section[seen->count] = rows[wau].section;
        seen->key[seen->count++] = rows[wau].key;
        g_settings_edit = *current;
        settings_value_text(&rows[wau], before, sizeof before);
        g_settings_edit = *changed;
        settings_value_text(&rows[wau], after, sizeof after);
        g_settings_edit = *shown;
        if (strcmp(before, after) == 0)
            continue;
        add_rule_change(menu, &rows[wau], before, after);
    }
}

void describe_rule_changes(const sts_settings *rules) {
    static sts_settings current;
    static sts_settings changed;
    seen_rows seen;

    g_rule_change_count = 0;
    seen.count = 0;
    if (!read_settings_file(&current) || !file_with_rules(rules, &changed))
        return;
    /* Some rows only show for some values (the chance of an offer), so the rows under both settings. */
    for (int menu = 0; menu < SETTINGS_MENU_COUNT; menu++)
        for (int pass = 0; pass < 2; pass++)
            add_menu_changes(menu, pass == 0 ? &current : &changed, &current, &changed, &seen);
    g_settings_edit = current;
}

int restore_rules(const sts_settings *rules) {
    const char *problem;

    g_error[0] = 0;
    if (!file_with_rules(rules, &g_settings_edit))
        return 0;
    if (!read_settings_file(&g_settings_file))
        return 0;
    problem = sts_settings_validate(&g_settings_edit);
    if (!problem)
        problem = offers_off_screen(&g_settings_edit);
    if (problem) {
        set_error(tr("Cannot go back to these rules"), problem);
        return 0;
    }
    if (!write_settings_file())
        return 0;
    slog("settings.ini now holds the rules of the run for character %d", g_run.character);
    g_settings_file = g_settings_edit;
    g_data_ok = 0;
    if (!load_data())
        return 0;
    apply_rules_to_active_run();
    return 1;
}

static void leave_settings() {
    if (has_unsaved_changes() && !g_settings_leave_armed) {
        g_settings_leave_armed = 1;
        SokuLib::playSEWaveBuffer(SokuLib::SFX_MENU_CANCEL);
        g_dirty = 1;
        return;
    }
    g_settings_leave_armed = 0;
    g_error[0] = 0;
    g_status[0] = 0;
    SokuLib::playSEWaveBuffer(SokuLib::SFX_MENU_CANCEL);
    go_to_chooser_at(CHOOSE_SETTINGS);
}

static void open_menu(int menu) {
    g_settings_menu = menu;
    build_rows();
    g_cursor = 0;
    g_settings_top = 0;
    g_error[0] = 0;
    g_status[0] = 0;
    SokuLib::playSEWaveBuffer(SokuLib::SFX_MENU_CONFIRM);
    g_dirty = 1;
}

/* Back from a menu to the list of menus, keeping its changes until they are saved. */
static void close_menu() {
    g_cursor = g_settings_menu;
    g_settings_menu = -1;
    build_rows();
    g_settings_top = 0;
    g_error[0] = 0;
    g_status[0] = 0;
    SokuLib::playSEWaveBuffer(SokuLib::SFX_MENU_CANCEL);
    g_dirty = 1;
}

/* ---------- the text box, for the seed and for the number a run ends after ---------- */

/* The setting being typed, or NULL while the box is closed. */
static const char *g_text_entry_key = NULL;
static char g_text_entry[STS_SEED_SIZE];
static unsigned char g_key_was_down[256];
static int g_backspace_frames = 0;   /* how long Backspace has been held, for deleting while held */
static int g_backspace_waiting = 0;  /* held when the box opened, so not counted until let go */

const char *text_entry_key() {
    return g_text_entry_key;
}

static int key_down(int key) {
    return (GetAsyncKeyState(key) & 0x8000) != 0;
}

/* The keys held when the box opens (the confirm key, which may be a letter) only count once let go. */
static void open_text_entry(const char *key_name) {
    int key;

    sts_settings_get(&g_settings_edit, "run", key_name, g_text_entry, sizeof g_text_entry);
    for (key = 0; key < 256; key++)
        g_key_was_down[key] = (unsigned char)key_down(key);
    /* Held already, it waits to be let go, as the other keys do. */
    g_backspace_frames = 0;
    g_backspace_waiting = key_down(VK_BACK);
    g_text_entry_key = key_name;
    g_error[0] = 0;
    g_status[0] = 0;
    g_dirty = 1;
    SokuLib::playSEWaveBuffer(SokuLib::SFX_MENU_CONFIRM);
}

/* 1 on the frame a key goes down. */
static int key_pressed(int key) {
    int down = key_down(key);
    int pressed = down && !g_key_was_down[key];

    g_key_was_down[key] = (unsigned char)down;
    return pressed;
}

static int typing_number() {
    return g_text_entry_key && strcmp(g_text_entry_key, "ends_after") == 0;
}

/* A number takes digits only, from 1 up to STS_RUN_ENDS_AFTER_MAX, with no 0 in front. */
static void add_typed_letter(char letter) {
    size_t length = strlen(g_text_entry);
    int refused = length + 1 >= sizeof g_text_entry;

    if (!refused && typing_number())
        refused = letter < '0' || letter > '9' || (length == 0 && letter == '0')
               || atoi(g_text_entry) * 10 + (letter - '0') > STS_RUN_ENDS_AFTER_MAX;
    if (refused) {
        SokuLib::playSEWaveBuffer(SokuLib::SFX_MENU_CANCEL);
        return;
    }
    g_text_entry[length] = letter;
    g_text_entry[length + 1] = 0;
    SokuLib::playSEWaveBuffer(SokuLib::SFX_MENU_MOVE);
    g_dirty = 1;
}

/* Letters as typed (seeds tell capitals from small letters), digits, - and _; only digits for a
 * number. Enter keeps it, Esc leaves it as it was. A number cannot be left empty. */
void text_entry_update() {
    DWORD process = 0;
    int key;

    GetWindowThreadProcessId(GetForegroundWindow(), &process);
    if (process != GetCurrentProcessId())
        return;
    for (key = 'A'; key <= 'Z'; key++) {
        int capital = key_down(VK_SHIFT) != ((GetKeyState(VK_CAPITAL) & 1) != 0);

        if (key_pressed(key))
            add_typed_letter((char)(capital ? key : key - 'A' + 'a'));
    }
    for (key = '0'; key <= '9'; key++)
        if (key_pressed(key))
            add_typed_letter((char)key);
    for (key = VK_NUMPAD0; key <= VK_NUMPAD9; key++)
        if (key_pressed(key))
            add_typed_letter((char)('0' + key - VK_NUMPAD0));
    if (key_pressed(VK_OEM_MINUS))
        add_typed_letter(key_down(VK_SHIFT) ? '_' : '-');
    if (key_pressed(VK_SUBTRACT))
        add_typed_letter('-');
    /* Held, it goes on deleting at the pace a held direction moves through a menu. */
    if (!key_down(VK_BACK))
        g_backspace_waiting = 0;
    g_backspace_frames = key_down(VK_BACK) && !g_backspace_waiting ? g_backspace_frames + 1 : 0;
    if (g_backspace_frames > 0 && repeats_while_held(g_backspace_frames) && g_text_entry[0]) {
        g_text_entry[strlen(g_text_entry) - 1] = 0;
        SokuLib::playSEWaveBuffer(SokuLib::SFX_MENU_MOVE);
        g_dirty = 1;
    }
    if (key_pressed(VK_RETURN)) {
        if (typing_number() && !g_text_entry[0]) {
            SokuLib::playSEWaveBuffer(SokuLib::SFX_MENU_CANCEL);
            return;
        }
        sts_settings_set(&g_settings_edit, "run", g_text_entry_key, g_text_entry);
        g_text_entry_key = NULL;
        rebuild_rows_keeping_cursor();
        SokuLib::playSEWaveBuffer(SokuLib::SFX_MENU_CONFIRM);
        g_dirty = 1;
    } else if (key_pressed(VK_ESCAPE)) {
        g_text_entry_key = NULL;
        SokuLib::playSEWaveBuffer(SokuLib::SFX_MENU_CANCEL);
        g_dirty = 1;
    }
}

/* The key of the setting under the cursor if it is typed, or NULL. */
static const char *settings_typed_row() {
    const char *key;

    if (g_settings_menu < 0 || g_cursor >= g_settings_row_count || !g_settings_rows[g_cursor].key)
        return NULL;
    key = g_settings_rows[g_cursor].key;
    return strcmp(key, "seed") == 0 || strcmp(key, "ends_after") == 0 ? key : NULL;
}

void on_settings_event(screen_event event) {
    if (event != EV_CANCEL && g_settings_leave_armed) {
        g_settings_leave_armed = 0;
        g_dirty = 1;
    }
    if (g_settings_menu < 0) {
        switch (event) {
        case EV_UP:    move_settings_cursor(-1); break;
        case EV_DOWN:  move_settings_cursor(1); break;
        case EV_CONFIRM:
            if (g_cursor < SETTINGS_MENU_COUNT)
                open_menu(g_cursor);
            else
                save_settings(0);
            break;
        case EV_CANCEL: leave_settings(); break;
        default: break;
        }
        return;
    }
    switch (event) {
    case EV_UP:    move_settings_cursor(-1); break;
    case EV_DOWN:  move_settings_cursor(1); break;
    case EV_LEFT:  change_setting(-1); break;
    case EV_RIGHT: change_setting(1); break;
    case EV_CONFIRM:
        /* On the seed or a number, the confirm button types one instead of saving. */
        if (settings_typed_row())
            open_text_entry(settings_typed_row());
        else
            save_settings(0);
        break;
    case EV_CANCEL:  close_menu(); break;
    case EV_ALT:     reset_setting(); break;
    default: break;
    }
}

void on_settings_confirm_event(screen_event event) {
    switch (event) {
    case EV_CONFIRM:
        save_settings(1);
        break;
    case EV_CANCEL:
        SokuLib::playSEWaveBuffer(SokuLib::SFX_MENU_CANCEL);
        g_state = ST_SETTINGS;
        g_dirty = 1;
        break;
    default:
        break;
    }
}

/* ---------- drawing ---------- */

/* Where the rule change table's value columns start. */
#define RULE_TABLE_NOW_X 266
#define RULE_TABLE_RUN_X 446

void add_rule_change_table(int top, int rows) {
    int pos_y = RULE_TABLE_Y - 21;
    int wau;
    int menu = -1;
    int line_number = 0;

    /* A table: the setting, its value now, and its value under this run's rules, under each menu. */
    add_label(tr("Current settings"), small_font(), RULE_TABLE_NOW_X, pos_y, 170, 20, COLOR_GREY);
    add_label(tr("This run's rules"), small_font(), RULE_TABLE_RUN_X, pos_y, 190, 20, COLOR_GREY);
    /* Only the lines in view, when there are more than fit. */
    for (wau = 0; wau < g_rule_change_count; wau++) {
        const rule_change *change = &g_rule_changes[wau];
        int row;

        if (change->menu != menu) {
            menu = change->menu;
            row = line_number++ - top;
            if (row >= 0 && row < rows)
                add_label(settings_menu_name(menu), small_font(), 40, RULE_TABLE_Y + row * RULE_TABLE_ROW_H, 200, 20,
                          COLOR_GOLD);
        }
        row = line_number++ - top;
        if (row < 0 || row >= rows)
            continue;
        pos_y = RULE_TABLE_Y + row * RULE_TABLE_ROW_H;
        add_label(change->label, small_font(), 56, pos_y, RULE_TABLE_NOW_X - 64, 20, COLOR_WHITE);
        add_label(change->now, small_font(), RULE_TABLE_NOW_X, pos_y, RULE_TABLE_RUN_X - RULE_TABLE_NOW_X - 8, 20,
                  COLOR_WHITE);
        add_label(change->restored, small_font(), RULE_TABLE_RUN_X, pos_y, 610 - RULE_TABLE_RUN_X, 20, COLOR_GREEN);
    }
}

/* Where each entry of the list of menus sits. Save changes stands a little apart from the menus. */
static int settings_menu_y(int index) {
    return 70 + index * 44 + (index == SETTINGS_MENU_COUNT ? 16 : 0);
}

/* The seed's text box, over the help below the settings. */
#define SEED_BOX_Y 344

/* The help runs from SETTINGS_HELP_Y down to four lines below it, or fewer above a longer error. */
#define SETTINGS_HELP_Y 349

/* The deck slots' icons, from the game's character select: one image of five, the first four being
 * Deck 1 to 4 (green, red, blue, yellow). Shown beside the setting that picks the run's slot. */
#define DECK_ICONS_PATH "data/scene/select/character/kidoairaku.bmp"
#define DECK_ICON_SIZE 16

static int is_deck_slot_row(const settings_row *row) {
    return row->key && strcmp(row->section, "run") == 0 && strcmp(row->key, "deck") == 0;
}

/* The title, and the list of menus or the open menu's settings, with what changed marked in gold. */
static void add_settings_list() {
    char line[256];
    char value[128];
    int wau;
    int unsaved = 0;

    for (wau = 0; wau < SETTINGS_MENU_COUNT; wau++)
        if (settings_menu_changed(wau))
            unsaved = 1;
    if (unsaved)
        add_label(tr("Not saved yet"), small_font(), 470, 22, 160, 20, COLOR_GOLD);

    if (g_settings_menu < 0) {
        add_label(tr("Slay the Scarlet: settings"), big_font(), 20, 16, 440, 30, COLOR_WHITE);
        for (wau = 0; wau <= SETTINGS_MENU_COUNT; wau++) {
            int pos_y = settings_menu_y(wau);

            add_label(settings_menu_name(wau), big_font(), 56, pos_y, 400, 28, COLOR_WHITE);
            if (wau < SETTINGS_MENU_COUNT && settings_menu_changed(wau))
                add_label(tr("Changed"), small_font(), 470, pos_y + 6, 140, 20, COLOR_GOLD);
        }
        return;
    }
    format_text(line, tr("Settings: %s"), settings_menu_name(g_settings_menu));
    add_label(line, big_font(), 20, 16, 440, 30, COLOR_WHITE);
    for (wau = 0; wau < SETTINGS_VISIBLE_ROWS && g_settings_top + wau < g_settings_row_count; wau++) {
        const settings_row *row = &g_settings_rows[g_settings_top + wau];
        int pos_y = SETTINGS_LIST_Y + wau * SETTINGS_ROW_H;

        /* A greyed-out setting needs another changed first. */
        add_label(row->label, small_font(), 48, pos_y, 320, 20, row->disabled ? COLOR_GREY : COLOR_WHITE);
        settings_value_text(row, value, sizeof value);
        /* The deck slot's value leaves room for its icon, drawn by draw_deck_slot_icon. */
        add_label(value, small_font(), is_deck_slot_row(row) ? 380 + DECK_ICON_SIZE + 4 : 380, pos_y, 226, 20,
                  row->disabled ? COLOR_GREY : settings_row_changed(row) ? COLOR_GOLD : COLOR_WHITE);
    }
}

/* Saving would change the rules of saved runs: which ones, and the choice. */
static void add_settings_confirm() {
    char line[256];

    format_text(line, tr("Saving would change the rules of: %s."), g_settings_affected);
    add_help(line, 348, 2, COLOR_GOLD);
    add_help(tr("Those runs will need to start over, or continue if that is allowed."), 383, 2, COLOR_WHITE);
    format_text(line, tr("%s: save anyway   %s: keep editing"), BUTTON_A, BUTTON_B);
    add_prompts(NULL, line);
}

/* The error (in red, up to two lines, ending above the key prompts) or the status line. Returns where
 * the help must end: an error of two lines takes a line from it. */
static int add_settings_error(int help_bottom) {
    int error_lines;

    if (!g_error[0]) {
        add_label(g_status, small_font(), 28, 416, 590, 20, COLOR_GREEN);
        return help_bottom;
    }
    error_lines = count_wrapped_lines(g_error, HELP_COLUMNS, !game_is_japanese());
    if (error_lines > 2)
        error_lines = 2;
    add_wrapped(g_error, small_font(), 28, 416 - (error_lines - 1) * 17, 590, 17, HELP_COLUMNS, !game_is_japanese(), 2,
                COLOR_RED);
    return help_bottom - (error_lines - 1) * 17;
}

/* The text box for the seed or a number, in place of the help while it is open. */
static void add_text_entry() {
    int number = strcmp(text_entry_key(), "ends_after") == 0;
    char line[256];

    format_text(line, "%s_", g_text_entry);
    add_label(number ? tr("Type a number:") : tr("Type a seed:"), small_font(), 36, SEED_BOX_Y + 8, 140, 20,
              COLOR_WHITE);
    add_label(line, big_font(), 176, SEED_BOX_Y + 4, 420, 28, COLOR_GOLD);
    add_label(number ? tr("From 1 to 20.")
                     : tr("Up to 24 case-sensitive letters, digits, - and _. Empty turns the seed off."),
              small_font(), 36, SEED_BOX_Y + 38, 580, 20, COLOR_GREY);
    add_prompts(NULL, tr("Enter: done   Esc: cancel   Backspace: delete"));
}

/* The setting under the cursor: where it is in settings.ini, its help (each value's line starting on
 * a line of its own), and the keys. */
static void add_setting_help(int help_bottom) {
    char line[256];
    const char *typed;
    int help_y = SETTINGS_HELP_Y;
    int wau;

    if (g_cursor < g_settings_row_count) {
        const settings_row *current = &g_settings_rows[g_cursor];

        format_text(line, "settings.ini: [%s] %s", current->section, current->key);
        add_label(line, small_font(), 28, 331, 590, 20, COLOR_GREY);
        for (wau = 0; wau < current->help_count; wau++)
            if (settings_help_shown(current, wau))
                help_y = add_help(current->help[wau], help_y, (help_bottom - help_y) / 17, COLOR_WHITE);
    }
    typed = settings_typed_row();
    if (typed && strcmp(typed, "seed") == 0)
        format_text(line, tr("%s: type a seed   %s: back   %s: default value"), BUTTON_A, BUTTON_B, BUTTON_C);
    else if (typed)
        format_text(line, tr("%s: type a number   %s: back   %s: default value"), BUTTON_A, BUTTON_B, BUTTON_C);
    else
        format_text(line, tr("%s: save   %s: back   %s: default value"), BUTTON_A, BUTTON_B, BUTTON_C);
    /* A seed is only typed; a number also steps. */
    add_prompts(typed && strcmp(typed, "seed") == 0 ? tr("Up/Down: choose")
                                                    : tr("Up/Down: choose   Left/Right: change"),
                line);
}

void settings_rebuild() {
    char line[256];
    int help_bottom = SETTINGS_HELP_Y + 4 * 17;

    add_settings_list();
    if (g_state == ST_SETTINGS_CONFIRM) {
        add_settings_confirm();
        return;
    }
    help_bottom = add_settings_error(help_bottom);
    if (g_settings_menu < 0) {
        add_help(settings_menu_help(g_cursor), 366, (help_bottom - 366) / 17, COLOR_WHITE);
        if (g_settings_leave_armed)
            format_text(line, tr("Press %s again to leave without saving."), BUTTON_B);
        else
            format_text(line, tr("%s: open   %s: back"), BUTTON_A, BUTTON_B);
        add_key_prompts(tr("Up/Down: choose"), line, g_settings_leave_armed ? COLOR_RED : COLOR_GREY, NULL, COLOR_GREY);
        return;
    }
    if (text_entry_key())
        add_text_entry();
    else
        add_setting_help(help_bottom);
}

/* The icon of the slot the deck setting names, on its row if it is in view. The five icons sit side by
 * side or one above another; the image's shape says which. */
static void draw_deck_slot_icon() {
    static Sprite icons;
    static int loaded = -1;
    static int across = 1;
    static int icon_w = 0;
    static int icon_h = 0;
    int wau;
    int slot;

    if (g_settings_menu < 0)
        return;
    if (loaded < 0) {
        SokuLib::Vector2u size;

        loaded = icons.texture.loadFromGame(DECK_ICONS_PATH);
        if (!loaded) {
            slog("could not load %s", DECK_ICONS_PATH);
            return;
        }
        size = icons.texture.getSize();
        across = size.x >= size.y;
        icon_w = across ? (int)size.x / 5 : (int)size.x;
        icon_h = across ? (int)size.y : (int)size.y / 5;
        slog("deck icons: %ux%u, %s", size.x, size.y, across ? "side by side" : "one above another");
    }
    if (!loaded)
        return;
    for (wau = 0; wau < SETTINGS_VISIBLE_ROWS && g_settings_top + wau < g_settings_row_count; wau++) {
        const settings_row *row = &g_settings_rows[g_settings_top + wau];

        if (!is_deck_slot_row(row))
            continue;
        slot = edited_run_deck() - 1;
        if (slot < 0 || slot > 3)
            slot = 0;
        icons.rect.left = across ? slot * icon_w : 0;
        icons.rect.top = across ? 0 : slot * icon_h;
        icons.rect.width = icon_w;
        icons.rect.height = icon_h;
        icons.setSize({DECK_ICON_SIZE, DECK_ICON_SIZE});
        icons.setPosition({380, SETTINGS_LIST_Y + wau * SETTINGS_ROW_H + 1});
        icons.tint = COLOR_WHITE;
        icons.draw();
    }
}

static void draw_settings_cursor() {
    int row = g_cursor - g_settings_top;

    if (g_settings_menu < 0) {
        draw_cursor_box(44, settings_menu_y(g_cursor) - 6, 552, 38);
        return;
    }
    if (row >= 0 && row < SETTINGS_VISIBLE_ROWS)
        draw_cursor_box(40, SETTINGS_LIST_Y + row * SETTINGS_ROW_H - 1, 568, SETTINGS_ROW_H + 1);
    draw_scrollbar(SETTINGS_LIST_Y, SETTINGS_VISIBLE_ROWS * SETTINGS_ROW_H, SETTINGS_VISIBLE_ROWS,
                   g_settings_row_count, g_settings_top);
}

void settings_draw() {
    draw_settings_cursor();
    draw_deck_slot_icon();
    if (g_state == ST_SETTINGS && text_entry_key())
        draw_box(24, SEED_BOX_Y, 592, 64, 0xC0101010u, CURSOR_BORDER);
}

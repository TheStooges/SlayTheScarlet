#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "settings.h"
#include "util.h"

#define MAX_LINE 128
#define VALUE_SIZE 64

typedef struct {
    const char *name;
    int value;
} named_value;

static const named_value g_modes[] = {
    {"add", STS_REWARD_ADD}, {"replace", STS_REWARD_REPLACE},
    {"remove", STS_REWARD_REMOVE}, {"skip", STS_REWARD_SKIP}, {NULL, 0}
};
static const named_value g_who[] = {
    {"both", STS_WHO_BOTH}, {"winner", STS_WHO_WINNER},
    {"loser", STS_WHO_LOSER}, {"random", STS_WHO_RANDOM}, {NULL, 0}
};
static const named_value g_offer_picks[] = {
    {"choose", STS_OFFER_PICK_CHOOSE}, {"random", STS_OFFER_PICK_RANDOM}, {NULL, 0}
};
static const named_value g_action_uses[] = {
    {"never", STS_USE_NEVER}, {"once_per_run", STS_USE_ONCE}, {NULL, 0}
};
static const named_value g_sound_modes[] = {
    {"off", STS_CARD_SOUNDS_OFF}, {"use_card", STS_CARD_SOUNDS_USE_CARD}, {"automatic", STS_CARD_SOUNDS_AUTOMATIC},
    {NULL, 0}
};
static const named_value g_replace[] = {
    {"choose", STS_REPLACE_CHOOSE}, {"by_type", STS_REPLACE_BY_TYPE},
    {"random", STS_REPLACE_RANDOM}, {NULL, 0}
};
/* The card_types setting: which type each offer is. Each value sets the offer generator's style and
 * weights (see apply_card_types). Weighted is the default. */
enum {
    CARD_TYPES_RANDOM, CARD_TYPES_WEIGHTED, CARD_TYPES_MOSTLY_SYSTEM, CARD_TYPES_MOSTLY_SKILL,
    CARD_TYPES_MOSTLY_SPELL, CARD_TYPES_ONE_OF_EACH
};
static const named_value g_card_types[] = {
    {"random", CARD_TYPES_RANDOM}, {"weighted", CARD_TYPES_WEIGHTED},
    {"mostly_system", CARD_TYPES_MOSTLY_SYSTEM}, {"mostly_skill", CARD_TYPES_MOSTLY_SKILL},
    {"mostly_spell", CARD_TYPES_MOSTLY_SPELL}, {"one_of_each", CARD_TYPES_ONE_OF_EACH}, {NULL, 0}
};

/* A "mostly" type weighs this against 1 for each of the others: two offers in three. */
#define MOSTLY_WEIGHT 4

static void apply_card_types(sts_offer_settings *offer_settings, int card_types) {
    offer_settings->type_mask = STS_TYPE_ALL;
    if (card_types == CARD_TYPES_RANDOM)
        offer_settings->style = STS_OFFER_BY_CARD;
    else if (card_types == CARD_TYPES_ONE_OF_EACH)
        offer_settings->style = STS_OFFER_ONE_OF_EACH;
    else
        offer_settings->style = STS_OFFER_WEIGHTED;
    for (int type = 0; type < 3; type++)
        offer_settings->weights[type] = 1;
    if (card_types >= CARD_TYPES_MOSTLY_SYSTEM && card_types <= CARD_TYPES_MOSTLY_SPELL)
        offer_settings->weights[card_types - CARD_TYPES_MOSTLY_SYSTEM] = MOSTLY_WEIGHT;
}

/* Which card_types value gives these offer settings, or -1 for ones only code can make. */
static int card_types_of(const sts_offer_settings *offer_settings) {
    for (int value = CARD_TYPES_RANDOM; value <= CARD_TYPES_ONE_OF_EACH; value++) {
        sts_offer_settings preset = *offer_settings;

        apply_card_types(&preset, value);
        if (preset.type_mask == offer_settings->type_mask && preset.style == offer_settings->style
            && memcmp(preset.weights, offer_settings->weights, sizeof preset.weights) == 0)
            return value;
    }
    return -1;
}
static const named_value g_copy_odds[] = {
    {"even", STS_COPY_ODDS_EVEN}, {"falling", STS_COPY_ODDS_FALLING}, {"tapering", STS_COPY_ODDS_TAPERING}, {NULL, 0}
};
/* The time limit is off or on, and on is STS_TIME_LIMIT_ON seconds. */
static const named_value g_time_limits[] = {
    {"false", 0}, {"true", STS_TIME_LIMIT_ON}, {NULL, 0}
};
static const named_value g_run_ends[] = {
    {"endless", STS_RUN_ENDS_NEVER}, {"matches", STS_RUN_ENDS_MATCHES}, {"sets", STS_RUN_ENDS_SETS}, {NULL, 0}
};
static const named_value g_run_counts[] = {
    {"all", STS_RUN_COUNTS_ALL}, {"won", STS_RUN_COUNTS_WON}, {"lost", STS_RUN_COUNTS_LOST}, {NULL, 0}
};
/* Values [run] ends had up to v0.9.2, which still load: ends=matches, with this ends_count. */
static const named_value g_old_run_ends[] = {
    {"wins", STS_RUN_COUNTS_WON}, {"losses", STS_RUN_COUNTS_LOST}, {NULL, 0}
};
static const named_value g_bool[] = {
    {"false", 0}, {"true", 1}, {NULL, 0}
};

static void default_offer_style(sts_offer_settings *offer_settings) {
    apply_card_types(offer_settings, CARD_TYPES_WEIGHTED);
}

/* The starter's defaults: two defensive system cards for everyone, then for each character 
 * a default skill and a cheap, useful spell that is worth swapping out later. */
static const uint16_t g_starter_common[] = {0, 0, 13, 13};

typedef struct {
    uint16_t skill;
    uint16_t spell;
} starter_cards;

static const starter_cards g_starter_cards[STS_NUM_CHARACTERS] = {
    {100, 200},    /* Reimu:     d236 Hakurei Amulet                  Spirit Sign "Fantasy Orb"               */
    {102, 212},    /* Marisa:    d22  Grand Stardust                  Light Sign "Earthlight Ray"             */
    {102, 206},    /* Sakuya:    d236 Magic Star Sword                Silver Sign "Silver Bound"              */
    {100, 206},    /* Alice:     d236 Doll Placement                  Spy Sign "Seeker Dolls"                 */
    {103, 212},    /* Patchouli: d214 Autumn Edge                     Earth Metal Sign "Emerald Megalopolis"  */
    {102, 200},    /* Youmu:     d214 Slash of Life and Death         Human Sign "Slash of Present"           */
    {100, 201},    /* Remilia:   d236 Demon Lord Walk                 Critical "Heart Break"                  */
    {101, 200},    /* Yuyuko:    d236 Light of the Undead             Death Sign "Ghastly Dream"              */
    {100, 204},    /* Yukari:    d236 Open, Lamented Box of Urashima  Shikigami "Chen"                        */
    {101, 201},    /* Suika:     d623 Gnome -Dense-                   Drunk Sign "Art of Oni Binding"         */
    {101, 203},    /* Reisen:    d214 Illusionary Blast               Fascination "Crown Vision"              */
    {103, 212},    /* Aya:       d421 Pelting in the Night            Squall "Sarutahiko's Guidance"          */
    {101, 200},    /* Komachi:   d623 Bound Spirits of the Earth      Nautical Sign "Flow of the River"       */
    {101, 206},    /* Iku:       d623 Veils like Water                Lightning Fish "Swimming Thunder Shot"  */
    {100, 209},    /* Tenshi:    d214 Sword of the Earth              Weather "Scarlet Weather Pressure"      */
    {100, 206},    /* Sanae:     d236 Wind-Call                       Miracle "Mid-Day Supernova"             */
    {102, 205},    /* Cirno:     d22  Little Iceberg                  Ice Sign "Fairy Spin"                   */
    {101, 202},    /* Meiling:   d623 Red Cannon                      Chi Sign "Star Bullets"                 */
    {102, 208},    /* Utsuho:    d22  Break Sun                       Light Energy "High-Tension Blade"       */
    {100, 203},    /* Suwako:    d214 Ancient Geyser                  Native God "Froggy Braves the Elements" */
};

static void default_starter(sts_settings *settings) {
    settings->starter_enabled = 0;
    settings->starter_common.count = 0;
    for (int wau = 0; wau < (int)(sizeof g_starter_common / sizeof g_starter_common[0]); wau++)
        settings->starter_common.ids[settings->starter_common.count++] = g_starter_common[wau];
    for (int character = 0; character < STS_NUM_CHARACTERS; character++) {
        sts_starter_list *list = &settings->starter[character];

        list->ids[0] = g_starter_cards[character].skill;
        list->ids[1] = g_starter_cards[character].skill;
        list->ids[2] = g_starter_cards[character].spell;
        list->ids[3] = g_starter_cards[character].spell;
        list->count = 4;
    }
}

void sts_settings_defaults(sts_settings *settings) {
    memset(settings, 0, sizeof *settings);
    settings->rules = sts_rules_vanilla();
    default_offer_style(&settings->draft);
    default_offer_style(&settings->reward);

    settings->draft.mode = STS_REWARD_ADD;
    settings->draft.offer_count = 3;
    settings->draft.copies_min = 1;
    settings->draft.copies_max = 1;
    settings->draft.type_mask = STS_TYPE_ALL;
    settings->draft.replace = STS_REPLACE_RANDOM;
    /* Rare seldom in the draft, and at most once (draft_rare_max), by decision. 14:5:1 is 70/25/5,
     * written as a ratio like the rewards' since 2026-12-14. */
    settings->draft.rarity = 1;
    settings->draft.rarity_weights[STS_RARITY_COMMON] = 14;
    settings->draft.rarity_weights[STS_RARITY_UNCOMMON] = 5;
    settings->draft.rarity_weights[STS_RARITY_RARE] = 1;
    settings->draft_rare_max = 1;

    settings->reward.mode = STS_REWARD_REPLACE;
    settings->reward.offer_count = 3;
    settings->reward.copies_min = 1;
    settings->reward.copies_max = 4;
    settings->reward.type_mask = STS_TYPE_ALL;
    settings->reward.replace = STS_REPLACE_CHOOSE;
    settings->reward.rarity = 1;
    /* 8:3:1 (60/30/10 until 2026-12-14), so that with data/rarity.csv no card comes up more often than
     * one of its own type a tier lower (test_rarity_file checks it). */
    settings->reward.rarity_weights[STS_RARITY_COMMON] = 8;
    settings->reward.rarity_weights[STS_RARITY_UNCOMMON] = 3;
    settings->reward.rarity_weights[STS_RARITY_RARE] = 1;
    settings->reward.copy_odds = STS_COPY_ODDS_TAPERING;

    settings->who_picks = STS_WHO_BOTH;
    settings->action_use = STS_USE_ONCE;
    settings->random_chance = 50;
    settings->time_limit = STS_TIME_LIMIT_DEFAULT;
    settings->allow_rule_changes = 0;
    settings->run_deck = 1;
    /* For events: a run is a tournament, over after two sets lost (double elimination). */
    settings->run_ends = STS_RUN_ENDS_SETS;
    settings->run_ends_count = STS_RUN_COUNTS_LOST;
    settings->run_ends_after = STS_RUN_ENDS_AFTER_DEFAULT;
    settings->draft_show_deck = 1;
    settings->reward_roulette = 1;
    settings->rarity_effects = 1;
    settings->card_sounds = STS_CARD_SOUNDS_USE_CARD;
    settings->share_changes = 1;
    settings->spectator_changes = 1;
    settings->rule_warnings = 0;
    default_starter(settings);
}

/* The largest number a setting's text may hold; each setting checks its own range afterwards. */
#define VALUE_MAX 1000

static int set_int(const char *value, int min, int max, int *out) {
    int number;

    if (!sts_parse_digits(value, value + strlen(value), max, &number) || number < min)
        return 0;
    *out = number;
    return 1;
}

static int find_named(const char *value, const named_value *table, int *out) {
    for (; table->name; table++) {
        if (strcmp(value, table->name) == 0) {
            *out = table->value;
            return 1;
        }
    }
    return 0;
}

/* What kind of value a setting holds. */
typedef enum { KIND_INT, KIND_BOOL, KIND_NAMED, KIND_CARD_TYPES, KIND_SEED } value_kind;

/* Who a setting is for. Code-only settings keep their defaults unless code sets them, and
 * settings.ini refuses them (see sts_settings_in_file). The file and the screen have the others:
 * rules, which change how a run plays, so a run saves them; and preferences, which do not. */
typedef enum { USE_CODE_ONLY, USE_PREFERENCE, USE_RULE } setting_use;

#define FIELD(member) offsetof(sts_settings, member)
#define NO_FIELD ((size_t)-1)

/* One setting: its section and key, who it is for, its kind, where it lives in sts_settings (for
 * card_types, the whole sts_offer_settings), its names, and the range the settings screen steps an
 * int through. A step range can narrow to another setting's value: no lower than min_from's, no
 * higher than max_from's. */
typedef struct {
    const char *section;
    const char *key;
    setting_use use;
    value_kind kind;
    size_t field;
    const named_value *names;   /* KIND_BOOL, KIND_NAMED, and KIND_CARD_TYPES */
    int step_min;
    int step_max;
    int step_size;
    size_t min_from;
    size_t max_from;
} setting_def;

#define INT_SETTING(section, key, use, member, low, high) \
    {section, key, use, KIND_INT, FIELD(member), NULL, low, high, 1, NO_FIELD, NO_FIELD}
#define BOOL_SETTING(section, key, use, member) \
    {section, key, use, KIND_BOOL, FIELD(member), g_bool, 0, 0, 1, NO_FIELD, NO_FIELD}
#define NAMED_SETTING(section, key, use, member, names) \
    {section, key, use, KIND_NAMED, FIELD(member), names, 0, 0, 1, NO_FIELD, NO_FIELD}
#define CARD_TYPES_SETTING(section, use, offers) \
    {section, "card_types", use, KIND_CARD_TYPES, FIELD(offers), g_card_types, 0, 0, 1, NO_FIELD, NO_FIELD}

/* Every setting. Parsing, the settings screen, the rules a run saves, and rewriting settings.ini
 * all go through this table, so they agree; its order is the order a new section lists them in. */
static const setting_def g_setting_defs[] = {
    INT_SETTING("deck", "size_min", USE_CODE_ONLY, rules.deck_min, 1, STS_MAX_DECK),
    INT_SETTING("deck", "size_max", USE_CODE_ONLY, rules.deck_max, 1, STS_MAX_DECK),
    INT_SETTING("deck", "copy_limit", USE_CODE_ONLY, rules.copy_limit, 1, STS_GAME_COPY_LIMIT),
    /* The draft's copies are always 1, so it has no copies or copy odds. */
    INT_SETTING("draft", "offers", USE_CODE_ONLY, draft.offer_count, 1, STS_OFFER_MAX),
    BOOL_SETTING("draft", "show_deck", USE_PREFERENCE, draft_show_deck),
    CARD_TYPES_SETTING("draft", USE_RULE, draft),
    BOOL_SETTING("draft", "rarity", USE_CODE_ONLY, draft.rarity),
    INT_SETTING("draft", "common_weight", USE_CODE_ONLY, draft.rarity_weights[STS_RARITY_COMMON], 0, 100),
    INT_SETTING("draft", "uncommon_weight", USE_CODE_ONLY, draft.rarity_weights[STS_RARITY_UNCOMMON], 0, 100),
    INT_SETTING("draft", "rare_weight", USE_CODE_ONLY, draft.rarity_weights[STS_RARITY_RARE], 0, 100),
    BOOL_SETTING("starter", "enabled", USE_RULE, starter_enabled),
    NAMED_SETTING("reward", "mode", USE_RULE, reward.mode, g_modes),
    NAMED_SETTING("reward", "who_picks", USE_RULE, who_picks, g_who),
    {"reward", "random_chance", USE_CODE_ONLY, KIND_INT, FIELD(random_chance), NULL, 0, 100, 25, NO_FIELD, NO_FIELD},
    INT_SETTING("reward", "offers", USE_CODE_ONLY, reward.offer_count, 1, STS_OFFER_MAX),
    /* Fewest and most copies step only as far as each other, so the screen cannot offer a range that
     * is upside down, and most copies no further than the copy limit. */
    {"reward", "copies_min", USE_CODE_ONLY, KIND_INT, FIELD(reward.copies_min), NULL, 1, VALUE_MAX, 1,
     NO_FIELD, FIELD(reward.copies_max)},
    {"reward", "copies_max", USE_CODE_ONLY, KIND_INT, FIELD(reward.copies_max), NULL, 0, STS_GAME_COPY_LIMIT, 1,
     FIELD(reward.copies_min), FIELD(rules.copy_limit)},
    NAMED_SETTING("reward", "copy_odds", USE_CODE_ONLY, reward.copy_odds, g_copy_odds),
    CARD_TYPES_SETTING("reward", USE_RULE, reward),
    BOOL_SETTING("reward", "rarity", USE_CODE_ONLY, reward.rarity),
    INT_SETTING("reward", "common_weight", USE_CODE_ONLY, reward.rarity_weights[STS_RARITY_COMMON], 0, 100),
    INT_SETTING("reward", "uncommon_weight", USE_CODE_ONLY, reward.rarity_weights[STS_RARITY_UNCOMMON], 0, 100),
    INT_SETTING("reward", "rare_weight", USE_CODE_ONLY, reward.rarity_weights[STS_RARITY_RARE], 0, 100),
    NAMED_SETTING("reward", "offer_pick", USE_RULE, offer_pick, g_offer_picks),
    NAMED_SETTING("reward", "replacement", USE_RULE, reward.replace, g_replace),
    NAMED_SETTING("reward", "deck_manipulation", USE_RULE, action_use, g_action_uses),
    NAMED_SETTING("reward", "time_limit", USE_RULE, time_limit, g_time_limits),
    BOOL_SETTING("reward", "roulette", USE_PREFERENCE, reward_roulette),
    BOOL_SETTING("netplay", "share_changes", USE_PREFERENCE, share_changes),
    BOOL_SETTING("netplay", "spectator_changes", USE_PREFERENCE, spectator_changes),
    BOOL_SETTING("netplay", "rule_warnings", USE_PREFERENCE, rule_warnings),
    NAMED_SETTING("run", "ends", USE_RULE, run_ends, g_run_ends),
    NAMED_SETTING("run", "ends_count", USE_RULE, run_ends_count, g_run_counts),
    INT_SETTING("run", "ends_after", USE_RULE, run_ends_after, 1, STS_RUN_ENDS_AFTER_MAX),
    {"run", "seed", USE_RULE, KIND_SEED, FIELD(seed), NULL, 0, 0, 1, NO_FIELD, NO_FIELD},
    BOOL_SETTING("run", "allow_rule_changes", USE_PREFERENCE, allow_rule_changes),
    INT_SETTING("run", "deck", USE_PREFERENCE, run_deck, 1, 4),
    BOOL_SETTING("display", "rarity_effects", USE_PREFERENCE, rarity_effects),
    NAMED_SETTING("sound", "card_sounds", USE_CODE_ONLY, card_sounds, g_sound_modes),
};
#define SETTING_COUNT ((int)(sizeof g_setting_defs / sizeof g_setting_defs[0]))
#define KEY_NAME_SIZE 24

/* The sections, in the order the file has them. */
static const char *const g_sections[] = {"deck", "draft", "starter", "reward", "netplay", "run", "display", "sound"};
#define SECTION_COUNT ((int)(sizeof g_sections / sizeof g_sections[0]))

static int section_index(const char *name) {
    for (int wau = 0; wau < SECTION_COUNT; wau++)
        if (strcmp(g_sections[wau], name) == 0)
            return wau;
    return -1;
}

/* The table's index of a setting, or -1 for an unknown one. */
static int setting_index(const char *section, const char *key) {
    for (int wau = 0; wau < SETTING_COUNT; wau++)
        if (strcmp(g_setting_defs[wau].section, section) == 0 && strcmp(g_setting_defs[wau].key, key) == 0)
            return wau;
    return -1;
}

int sts_settings_in_file(const char *section, const char *key) {
    int index = setting_index(section, key);

    return index >= 0 && g_setting_defs[index].use != USE_CODE_ONLY;
}

/* A setting found in one sts_settings: where its value is, and the range the screen steps it
 * through there. The value is an int (or an enum, which is int-sized), an sts_offer_settings, or a
 * seed. */
typedef struct {
    value_kind kind;
    const void *value;          /* to read it */
    void *field;                /* to change it; NULL when the settings were found only to read */
    const named_value *names;
    int step_min;
    int step_max;
    int step_size;
} setting_ref;

/* Enum fields are read and written as int. */
typedef char enum_is_int_sized[sizeof(sts_who_picks) == sizeof(int) && sizeof(sts_reward_mode) == sizeof(int) ? 1 : -1];

static int int_at(const sts_settings *settings, size_t field) {
    int number;

    memcpy(&number, (const char *)settings + field, sizeof number);
    return number;
}

/* Finds a setting by its section and key, to read. Returns 0 for an unknown one. */
static int find_setting(const sts_settings *settings, const char *section, const char *key, setting_ref *ref) {
    int index = setting_index(section, key);

    if (index < 0)
        return 0;
    const setting_def *def = &g_setting_defs[index];
    ref->kind = def->kind;
    ref->value = (const char *)settings + def->field;
    ref->field = NULL;
    ref->names = def->names;
    ref->step_min = def->step_min;
    ref->step_max = def->step_max;
    ref->step_size = def->step_size;
    if (def->min_from != NO_FIELD && int_at(settings, def->min_from) > ref->step_min)
        ref->step_min = int_at(settings, def->min_from);
    if (def->max_from != NO_FIELD && int_at(settings, def->max_from) < ref->step_max)
        ref->step_max = int_at(settings, def->max_from);
    return 1;
}

/* As find_setting, and the setting can be changed through ref. */
static int find_setting_to_change(sts_settings *settings, const char *section, const char *key, setting_ref *ref) {
    if (!find_setting(settings, section, key, ref))
        return 0;
    size_t offset = (size_t)((const char *)ref->value - (const char *)settings);
    ref->field = (char *)settings + offset;
    return 1;
}

static int read_number(const setting_ref *ref) {
    int number;

    memcpy(&number, ref->value, sizeof number);
    return number;
}

static void write_number(const setting_ref *ref, int number) {
    memcpy(ref->field, &number, sizeof number);
}

/* Sets a setting from its text in the file. Returns 1, or 0 for a bad value. */
static int set_from_text(const setting_ref *ref, const char *value) {
    int number;

    switch (ref->kind) {
    case KIND_INT:
        if (!set_int(value, 0, VALUE_MAX, &number))
            return 0;
        write_number(ref, number);
        return 1;
    case KIND_BOOL:
    case KIND_NAMED:
        if (!find_named(value, ref->names, &number))
            return 0;
        write_number(ref, number);
        return 1;
    case KIND_CARD_TYPES:
        if (!find_named(value, ref->names, &number))
            return 0;
        apply_card_types(ref->field, number);
        return 1;
    case KIND_SEED: {
        /* Plain characters only, so it reads the same anywhere and fits in a run's save as one word.
         * Capitals and small letters differ, as in most seeds. */
        size_t length = strlen(value);

        if (length >= STS_SEED_SIZE)
            return 0;
        for (size_t wau = 0; wau < length; wau++) {
            char letter = value[wau];

            if (!((letter >= 'a' && letter <= 'z') || (letter >= 'A' && letter <= 'Z')
                  || (letter >= '0' && letter <= '9') || letter == '-' || letter == '_'))
                return 0;
        }
        memcpy(ref->field, value, length + 1);
        return 1;
    }
    }
    return 0;
}

/* A setting's value as the file writes it. */
static void format_value(const setting_ref *ref, char *out, size_t size) {
    char text[VALUE_SIZE];

    text[0] = 0;
    switch (ref->kind) {
    case KIND_INT:
        snprintf(text, sizeof text, "%d", read_number(ref));
        break;
    case KIND_BOOL:
    case KIND_NAMED: {
        int number = read_number(ref);

        snprintf(text, sizeof text, "%d", number);
        for (const named_value *entry = ref->names; entry->name; entry++) {
            if (entry->value == number) {
                snprintf(text, sizeof text, "%s", entry->name);
                break;
            }
        }
        break;
    }
    case KIND_CARD_TYPES: {
        int value = card_types_of(ref->value);

        snprintf(text, sizeof text, "%s", value >= 0 ? g_card_types[value].name : "custom");
        break;
    }
    case KIND_SEED:
        snprintf(text, sizeof text, "%s", (const char *)ref->value);
        break;
    }
    if (size > 0)
        snprintf(out, size, "%s", text);
}

static int is_run_ends(const char *section, const char *key) {
    return strcmp(section, "run") == 0 && strcmp(key, "ends") == 0;
}

/* Returns -1 for an unknown key, else success (1) or a bad value (0). */
static int set_key(sts_settings *settings, const char *section, const char *key, const char *value) {
    setting_ref ref;
    int count;

    if (!find_setting_to_change(settings, section, key, &ref))
        return -1;
    if (is_run_ends(section, key) && find_named(value, g_old_run_ends, &count)) {
        settings->run_ends = STS_RUN_ENDS_MATCHES;
        settings->run_ends_count = (sts_run_counts)count;
        return 1;
    }
    return set_from_text(&ref, value);
}

static char *trim(char *text) {
    while (*text == ' ' || *text == '\t')
        text++;
    char *end = text + strlen(text);
    while (end > text && (end[-1] == ' ' || end[-1] == '\t' || end[-1] == '\r'))
        *--end = 0;
    return text;
}

static sts_settings_status parse_line(char *line, char *section, size_t section_size, sts_settings *out, int all) {
    line = trim(line);
    if (!*line || *line == '#' || *line == ';')
        return STS_SETTINGS_OK;
    if (*line == '[') {
        size_t count = strlen(line);
        if (line[count - 1] != ']')
            return STS_SETTINGS_BAD_LINE;
        line[count - 1] = 0;
        line++;
        if (section_index(line) < 0 || strlen(line) >= section_size)
            return STS_SETTINGS_UNKNOWN_SECTION;
        snprintf(section, section_size, "%s", line);
        return STS_SETTINGS_OK;
    }
    char *equals = strchr(line, '=');
    if (!equals)
        return STS_SETTINGS_BAD_LINE;
    *equals = 0;
    const char *key = trim(line);
    const char *value = trim(equals + 1);
    if (!*section)
        return STS_SETTINGS_UNKNOWN_KEY;   /* a key before any section */
    /* The file has only what the screen has: any other setting is unknown to it. */
    if (!all && !sts_settings_in_file(section, key))
        return STS_SETTINGS_UNKNOWN_KEY;
    int result = set_key(out, section, key, value);
    if (result < 0)
        return STS_SETTINGS_UNKNOWN_KEY;
    if (!result)
        return STS_SETTINGS_BAD_VALUE;
    /* Likewise only the values the screen offers. */
    if (!all && !sts_settings_value_offered(out, section, key))
        return STS_SETTINGS_BAD_VALUE;
    return STS_SETTINGS_OK;
}

static sts_settings_status parse_text(const char *text, size_t len, sts_settings *out, int *err_line, int all) {
    char section[16] = "";
    size_t pos = 0;
    int line_no = 0;

    sts_settings_defaults(out);
    if (err_line)
        *err_line = 0;

    while (pos < len) {
        char line[MAX_LINE];
        size_t length;
        size_t start = sts_next_line(text, len, &pos, &length);

        line_no++;
        if (length >= MAX_LINE) {
            /* A long comment is harmless; a long setting would be truncated into nonsense. */
            size_t first = start;
            while (first < start + length && (text[first] == ' ' || text[first] == '\t'))
                first++;
            if (text[first] == '#' || text[first] == ';')
                continue;
            if (err_line)
                *err_line = line_no;
            return STS_SETTINGS_BAD_LINE;
        }
        memcpy(line, text + start, length);
        line[length] = 0;
        sts_settings_status status = parse_line(line, section, sizeof section, out, all);
        if (status != STS_SETTINGS_OK) {
            if (err_line)
                *err_line = line_no;
            return status;
        }
    }
    return STS_SETTINGS_OK;
}

sts_settings_status sts_settings_parse(const char *text, size_t len, sts_settings *out, int *err_line) {
    return parse_text(text, len, out, err_line, 0);
}

sts_settings_status sts_settings_parse_all(const char *text, size_t len, sts_settings *out, int *err_line) {
    return parse_text(text, len, out, err_line, 1);
}

sts_settings_status sts_settings_load(const char *path, sts_settings *out, int *err_line) {
    size_t len = 0;
    char *buf = sts_read_file(path, &len);

    if (err_line)
        *err_line = 0;
    if (!buf) {
        sts_settings_defaults(out);
        return STS_SETTINGS_IO;
    }
    sts_settings_status status = sts_settings_parse(buf, len, out, err_line);
    free(buf);
    return status;
}

const char *sts_settings_status_str(sts_settings_status status) {
    switch (status) {
    case STS_SETTINGS_OK:              return "ok";
    case STS_SETTINGS_IO:              return "file could not be read";
    case STS_SETTINGS_BAD_LINE:        return "bad line";
    case STS_SETTINGS_UNKNOWN_SECTION: return "unknown section";
    case STS_SETTINGS_UNKNOWN_KEY:     return "unknown setting";
    case STS_SETTINGS_BAD_VALUE:       return "bad value";
    }
    return "unknown";
}

/* Problems with the offer settings, as offsets from STS_PROBLEM_DRAFT_OFFERS or
 * STS_PROBLEM_REWARD_OFFERS, which list them in the same order. */
static int check_offer(const sts_offer_settings *offer_settings, const sts_rules *rules) {
    if (offer_settings->offer_count < 1 || offer_settings->offer_count > STS_OFFER_MAX)
        return 0;
    if (offer_settings->copies_min < 1 || offer_settings->copies_max < offer_settings->copies_min)
        return 1;
    if (offer_settings->copies_max > rules->copy_limit)
        return 2;
    if (offer_settings->rarity && offer_settings->rarity_weights[STS_RARITY_COMMON] <= 0
        && offer_settings->rarity_weights[STS_RARITY_UNCOMMON] <= 0
        && offer_settings->rarity_weights[STS_RARITY_RARE] <= 0)
        return 3;
    return -1;
}

void sts_settings_starter(const sts_settings *settings, int character, sts_deck *out) {
    sts_deck_clear(out);
    if (!settings->starter_enabled || character < 0 || character >= STS_NUM_CHARACTERS)
        return;
    for (int wau = 0; wau < settings->starter_common.count; wau++)
        sts_deck_add(out, settings->starter_common.ids[wau]);
    for (int wau = 0; wau < settings->starter[character].count; wau++)
        sts_deck_add(out, settings->starter[character].ids[wau]);
}

int sts_settings_draft_length(const sts_settings *settings, int character) {
    sts_deck starter;
    int room = 0;

    sts_settings_starter(settings, character, &starter);
    if (starter.count < settings->rules.deck_min)
        room = settings->rules.deck_min - starter.count;
    return room;
}

/* The draft must be able to finish at a legal size from this character's starter. It adds one
 * copy per pick until the deck reaches size_min, so it does whenever the starter itself fits. */
static sts_settings_problem check_draft_size(const sts_settings *settings, int character,
                                             sts_settings_problem_info *info) {
    const sts_rules *rules = &settings->rules;
    sts_deck starter;

    sts_settings_starter(settings, character, &starter);
    info->character = character;
    if (starter.count > rules->deck_max)
        return STS_PROBLEM_STARTER_TOO_BIG;
    for (int wau = 0; wau < starter.count; wau++) {
        if (sts_deck_count_of(&starter, starter.ids[wau]) > rules->copy_limit) {
            info->number = starter.ids[wau];
            return STS_PROBLEM_STARTER_COPIES;
        }
    }
    info->character = -1;
    return STS_PROBLEM_NONE;
}

sts_settings_problem sts_settings_check(const sts_settings *settings, sts_settings_problem_info *info) {
    const sts_rules *rules = &settings->rules;
    sts_settings_problem_info ignored;

    if (!info)
        info = &ignored;
    info->character = -1;
    info->number = 0;
    if (rules->deck_min < 1 || rules->deck_min > rules->deck_max)
        return STS_PROBLEM_DECK_SIZE;
    if (rules->deck_max > STS_MAX_DECK)
        return STS_PROBLEM_DECK_TOO_BIG;
    if (rules->copy_limit < 1 || rules->copy_limit > STS_GAME_COPY_LIMIT)
        return STS_PROBLEM_COPY_LIMIT;

    int offer = check_offer(&settings->draft, rules);
    if (offer >= 0)
        return (sts_settings_problem)(STS_PROBLEM_DRAFT_OFFERS + offer);
    for (int character = 0; character < STS_NUM_CHARACTERS; character++) {
        sts_settings_problem problem = check_draft_size(settings, character, info);
        if (problem != STS_PROBLEM_NONE)
            return problem;
    }

    if (settings->random_chance > 100)
        return STS_PROBLEM_RANDOM_CHANCE;
    if (settings->run_ends != STS_RUN_ENDS_NEVER
        && (settings->run_ends_after < 1 || settings->run_ends_after > STS_RUN_ENDS_AFTER_MAX))
        return STS_PROBLEM_RUN_ENDS_AFTER;
    if (settings->time_limit > STS_TIME_LIMIT_MAX)
        return STS_PROBLEM_TIME_LIMIT;
    if (settings->run_deck < 1 || settings->run_deck > 4)
        return STS_PROBLEM_RUN_DECK;

    if (settings->reward.mode != STS_REWARD_SKIP) {
        offer = check_offer(&settings->reward, rules);
        if (offer >= 0)
            return (sts_settings_problem)(STS_PROBLEM_REWARD_OFFERS + offer);
        if (settings->reward.mode != STS_REWARD_REPLACE && rules->deck_min == rules->deck_max)
            return STS_PROBLEM_REWARD_SIZE;
    }
    return STS_PROBLEM_NONE;
}

const char *sts_settings_validate(const sts_settings *settings) {
    static char message[128];
    sts_settings_problem_info info;
    const char *name;

    switch (sts_settings_check(settings, &info)) {
    case STS_PROBLEM_NONE:              return NULL;
    case STS_PROBLEM_DECK_SIZE:         return "size_min must be at least 1 and not above size_max";
    case STS_PROBLEM_DECK_TOO_BIG:      return "size_max cannot be above 255";
    case STS_PROBLEM_COPY_LIMIT:        return "copy_limit must be between 1 and 4";
    case STS_PROBLEM_DRAFT_OFFERS:
    case STS_PROBLEM_REWARD_OFFERS:     return "offers must be between 1 and 8";
    case STS_PROBLEM_DRAFT_COPIES:
    case STS_PROBLEM_REWARD_COPIES:     return "copies_min must be at least 1 and not above copies_max";
    case STS_PROBLEM_DRAFT_COPY_LIMIT:
    case STS_PROBLEM_REWARD_COPY_LIMIT: return "copies_max cannot be above copy_limit";
    case STS_PROBLEM_DRAFT_RARITY:
    case STS_PROBLEM_REWARD_RARITY:
        return "with rarity on, common_weight, uncommon_weight and rare_weight cannot all be 0";
    case STS_PROBLEM_REWARD_SIZE:       return "reward mode add or remove needs size_min below size_max";
    case STS_PROBLEM_RANDOM_CHANCE:     return "random_chance cannot be above 100";
    case STS_PROBLEM_RUN_ENDS_AFTER:    return "ends_after must be from 1 to 20";
    case STS_PROBLEM_TIME_LIMIT:        return "time_limit cannot be above 90";
    case STS_PROBLEM_RUN_DECK:          return "deck must be from 1 to 4";
    case STS_PROBLEM_STARTER_TOO_BIG:
        name = sts_character_name(info.character);
        snprintf(message, sizeof message, "%s's starter has more cards than size_max", name);
        return message;
    case STS_PROBLEM_STARTER_COPIES:
        name = sts_character_name(info.character);
        snprintf(message, sizeof message, "%s's starter has more than copy_limit copies of card %d", name, info.number);
        return message;
    }
    return "unknown problem";
}

void sts_settings_force_compatible(sts_settings *settings) {
    sts_settings defaults;

    sts_settings_defaults(&defaults);
    settings->rules = defaults.rules;

    /* Add and remove change the deck size, which a vanilla opponent cannot accept. */
    if (settings->reward.mode == STS_REWARD_ADD || settings->reward.mode == STS_REWARD_REMOVE)
        settings->reward.mode = STS_REWARD_REPLACE;

    /* Whatever the player configured for other sizes may not fit; fall back to defaults. */
    if (sts_settings_validate(settings)) {
        settings->draft = defaults.draft;
        settings->reward = defaults.reward;
    }
    /* A starter made for another deck size may not fit either. */
    if (sts_settings_validate(settings))
        settings->starter_enabled = 0;
}

static uint32_t hash_int(uint32_t hash, int number) {
    unsigned char bytes[4];

    /* Explicit byte order: the fingerprint must match across machines. */
    bytes[0] = (unsigned char)((unsigned)number & 0xFF);
    bytes[1] = (unsigned char)(((unsigned)number >> 8) & 0xFF);
    bytes[2] = (unsigned char)(((unsigned)number >> 16) & 0xFF);
    bytes[3] = (unsigned char)(((unsigned)number >> 24) & 0xFF);
    return sts_fnv1a(hash, bytes, 4);
}

static uint32_t hash_offer(uint32_t hash, const sts_offer_settings *offer_settings) {
    hash = hash_int(hash, (int)offer_settings->mode);
    hash = hash_int(hash, offer_settings->offer_count);
    hash = hash_int(hash, offer_settings->copies_min);
    hash = hash_int(hash, offer_settings->copies_max);
    hash = hash_int(hash, (int)offer_settings->type_mask);
    hash = hash_int(hash, (int)offer_settings->replace);
    hash = hash_int(hash, (int)offer_settings->style);
    hash = hash_int(hash, offer_settings->weights[STS_CARD_SYSTEM]);
    hash = hash_int(hash, offer_settings->weights[STS_CARD_SKILL]);
    hash = hash_int(hash, offer_settings->weights[STS_CARD_SPELL]);
    hash = hash_int(hash, offer_settings->rarity);
    hash = hash_int(hash, offer_settings->rarity_weights[STS_RARITY_COMMON]);
    hash = hash_int(hash, offer_settings->rarity_weights[STS_RARITY_UNCOMMON]);
    hash = hash_int(hash, offer_settings->rarity_weights[STS_RARITY_RARE]);
    return hash_int(hash, (int)offer_settings->copy_odds);
}

static uint32_t hash_starter_list(uint32_t hash, const sts_starter_list *list) {
    hash = hash_int(hash, list->count);
    for (int wau = 0; wau < list->count; wau++)
        hash = hash_int(hash, list->ids[wau]);
    return hash;
}

/* When a run ends and what counts, as one number: 0 for never, then matches (all, won, lost) and sets
 * (the same). The first four are what v0.9.2 hashed, so runs from then keep their fingerprint. */
static int hashed_run_ends(const sts_settings *settings) {
    switch (settings->run_ends) {
    case STS_RUN_ENDS_MATCHES: return 1 + (int)settings->run_ends_count;
    case STS_RUN_ENDS_SETS:    return 4 + (int)settings->run_ends_count;
    default:                   return 0;
    }
}

uint32_t sts_settings_hash(const sts_settings *settings) {
    uint32_t hash = STS_FNV_START;

    hash = hash_int(hash, settings->rules.deck_min);
    hash = hash_int(hash, settings->rules.deck_max);
    hash = hash_int(hash, settings->rules.copy_limit);
    hash = hash_offer(hash, &settings->draft);
    hash = hash_offer(hash, &settings->reward);
    hash = hash_int(hash, settings->draft_rare_max);
    hash = hash_int(hash, (int)settings->who_picks);
    hash = hash_int(hash, settings->starter_enabled);
    hash = hash_starter_list(hash, &settings->starter_common);
    for (int character = 0; character < STS_NUM_CHARACTERS; character++)
        hash = hash_starter_list(hash, &settings->starter[character]);
    hash = hash_int(hash, settings->random_chance);
    hash = hash_int(hash, (int)settings->offer_pick);
    hash = hash_int(hash, hashed_run_ends(settings));
    if (settings->run_ends != STS_RUN_ENDS_NEVER)
        hash = hash_int(hash, settings->run_ends_after);
    hash = hash_int(hash, settings->time_limit);
    hash = hash_int(hash, (int)strlen(settings->seed));
    hash = sts_fnv1a(hash, settings->seed, strlen(settings->seed));
    /* Left out at its default, so that runs from before the setting (v0.9.2) keep their fingerprint. */
    if (settings->action_use != STS_USE_ONCE)
        hash = hash_int(hash, (int)settings->action_use);
    return hash;
}

int sts_settings_get(const sts_settings *settings, const char *section, const char *key, char *out, size_t size) {
    setting_ref ref;

    if (size > 0)
        out[0] = 0;
    /* Only read through ref. */
    if (!find_setting(settings, section, key, &ref))
        return 0;
    format_value(&ref, out, size);
    return 1;
}

sts_settings_status sts_settings_set(sts_settings *settings, const char *section, const char *key, const char *value) {
    if (strlen(value) >= MAX_LINE)
        return STS_SETTINGS_BAD_VALUE;
    /* A bad value leaves the settings as they were, even one that failed part way. */
    sts_settings trial = *settings;
    int result = set_key(&trial, section, key, value);
    if (result < 0)
        return STS_SETTINGS_UNKNOWN_KEY;
    if (!result)
        return STS_SETTINGS_BAD_VALUE;
    *settings = trial;
    return STS_SETTINGS_OK;
}

int sts_settings_value_offered(const sts_settings *settings, const char *section, const char *key) {
    char value[VALUE_SIZE];

    if (strcmp(section, "reward") == 0 && strcmp(key, "mode") == 0)
        return settings->reward.mode == STS_REWARD_REPLACE || settings->reward.mode == STS_REWARD_SKIP;
    if (strcmp(section, "reward") == 0 && strcmp(key, "who_picks") == 0)
        return settings->who_picks != STS_WHO_RANDOM;
    if (strcmp(key, "card_types") == 0) {
        sts_settings_get(settings, section, key, value, sizeof value);
        return strcmp(value, "weighted") == 0 || strcmp(value, "one_of_each") == 0 || strcmp(value, "random") == 0;
    }
    return 1;
}

/* A number moves one step, going round past either end. */
static void step_number(const setting_ref *ref, int direction) {
    int size = ref->step_size > 0 ? ref->step_size : 1;
    int before = read_number(ref);
    int number = before;

    /* A value between steps, from the file, moves onto the next step in that direction. */
    if (number % size != 0)
        number = number - number % size + (direction > 0 ? size : 0);
    else
        number += direction * size;
    /* Past either end the value goes round to the other, as choices do. A value that was not
     * yet at the end stops there first. */
    if (number > ref->step_max)
        number = before >= ref->step_max ? ref->step_min : ref->step_max;
    if (number < ref->step_min)
        number = before <= ref->step_min ? ref->step_max : ref->step_min;
    write_number(ref, number);
}

static int name_count(const named_value *names) {
    int count = 0;

    while (names[count].name)
        count++;
    return count;
}

/* A choice moves to the next one, going round. Returns 0 if there are none. */
static int step_named(const setting_ref *ref, int direction) {
    int number = read_number(ref);
    int count = name_count(ref->names);
    int current = 0;

    for (int wau = 0; wau < count; wau++)
        if (ref->names[wau].value == number)
            current = wau;
    if (count == 0)
        return 0;
    write_number(ref, ref->names[(current + direction + count) % count].value);
    return 1;
}

/* The card types move to the next choice, going round; custom weights go to the next after weighted.
 * Returns 0 if there are no choices. */
static int step_card_types(const setting_ref *ref, int direction) {
    sts_offer_settings *offer_settings = ref->field;
    int current = card_types_of(offer_settings);
    int count = name_count(ref->names);

    if (current < 0)
        current = CARD_TYPES_WEIGHTED;
    if (count == 0)
        return 0;
    apply_card_types(offer_settings, (current + direction + count) % count);
    return 1;
}

int sts_settings_step(sts_settings *settings, const char *section, const char *key, int direction) {
    setting_ref ref;

    if (!find_setting_to_change(settings, section, key, &ref))
        return 0;
    direction = direction < 0 ? -1 : 1;
    switch (ref.kind) {
    case KIND_INT:
        step_number(&ref, direction);
        return 1;
    case KIND_BOOL:
    case KIND_NAMED:
        return step_named(&ref, direction);
    case KIND_CARD_TYPES:
        return step_card_types(&ref, direction);
    case KIND_SEED:
        return 0;   /* a word, typed in the file */
    }
    return 0;
}

int sts_settings_equal(const sts_settings *first, const sts_settings *second) {
    char first_value[VALUE_SIZE];
    char second_value[VALUE_SIZE];

    for (int wau = 0; wau < SETTING_COUNT; wau++) {
        const setting_def *def = &g_setting_defs[wau];

        sts_settings_get(first, def->section, def->key, first_value, sizeof first_value);
        sts_settings_get(second, def->section, def->key, second_value, sizeof second_value);
        if (strcmp(first_value, second_value) != 0)
            return 0;
    }
    return 1;
}

/* The table's index of the index-th rule, or -1. */
static int rule_key_index(int index) {
    for (int wau = 0; wau < SETTING_COUNT; wau++) {
        if (g_setting_defs[wau].use != USE_RULE)
            continue;
        if (index == 0)
            return wau;
        index--;
    }
    return -1;
}

int sts_settings_rule_count(void) {
    int count = 0;

    for (int wau = 0; wau < SETTING_COUNT; wau++)
        count += g_setting_defs[wau].use == USE_RULE;
    return count;
}

int sts_settings_rule_text(const sts_settings *settings, int index, char *out, size_t size) {
    char value[VALUE_SIZE];
    int key = rule_key_index(index);

    if (key < 0
        || !sts_settings_get(settings, g_setting_defs[key].section, g_setting_defs[key].key, value, sizeof value))
        return 0;
    int written = snprintf(out, size, "%s.%s=%s", g_setting_defs[key].section, g_setting_defs[key].key, value);
    return written > 0 && (size_t)written < size;
}

sts_settings_status sts_settings_set_rule(sts_settings *settings, const char *text) {
    const char *dot = strchr(text, '.');
    const char *equals = dot ? strchr(dot, '=') : NULL;
    char section[KEY_NAME_SIZE];
    char key[KEY_NAME_SIZE];

    if (!dot || !equals || (size_t)(dot - text) >= sizeof section || (size_t)(equals - dot - 1) >= sizeof key)
        return STS_SETTINGS_UNKNOWN_KEY;
    memcpy(section, text, (size_t)(dot - text));
    section[dot - text] = 0;
    memcpy(key, dot + 1, (size_t)(equals - dot - 1));
    key[equals - dot - 1] = 0;
    int index = setting_index(section, key);
    if (index < 0 || g_setting_defs[index].use != USE_RULE)
        return STS_SETTINGS_UNKNOWN_KEY;
    return sts_settings_set(settings, section, key, equals + 1);
}

/* One line of the text being rewritten: [start, end) without the newline, next is where the
 * following line starts. */
typedef struct {
    size_t start;
    size_t end;
    size_t next;
} text_line;

static void line_at(const char *text, size_t len, size_t pos, text_line *line) {
    line->start = pos;
    while (pos < len && text[pos] != '\n')
        pos++;
    line->end = pos;
    line->next = pos < len ? pos + 1 : len;
}

/* Reads a line as the parser does. Returns 1 for a section header (its index in *section, -1 if
 * unknown), 2 for a key line (its key in key), 0 for anything else. */
/* What a line of settings.ini is, for rewriting it. */
typedef enum { LINE_OTHER, LINE_SECTION, LINE_SETTING } line_kind;

/* A section heading sets *section; a setting's key goes into key. */
static line_kind classify_line(const char *text, const text_line *line, int *section, char *key) {
    char copy[MAX_LINE];
    size_t length = line->end - line->start;

    if (length >= MAX_LINE)
        return LINE_OTHER;   /* only comments may be this long, or the text would not have parsed */
    memcpy(copy, text + line->start, length);
    copy[length] = 0;
    char *trimmed = trim(copy);
    if (!*trimmed || *trimmed == '#' || *trimmed == ';')
        return LINE_OTHER;
    if (*trimmed == '[') {
        size_t count = strlen(trimmed);

        trimmed[count - 1] = 0;
        *section = section_index(trimmed + 1);
        return LINE_SECTION;
    }
    char *equals = strchr(trimmed, '=');
    if (!equals)
        return LINE_OTHER;
    *equals = 0;
    snprintf(key, KEY_NAME_SIZE, "%s", trim(trimmed));
    return LINE_SETTING;
}

/* The table's index of a key line's setting, or -1 if it is not a setting of the file: its line is
 * then copied as it is. */
static int key_index_of(const char *section, const char *key) {
    int index = setting_index(section, key);

    return index >= 0 && g_setting_defs[index].use != USE_CODE_ONLY ? index : -1;
}

typedef struct {
    char *text;
    size_t used;
} output_text;

static void put_bytes(output_text *out, const char *bytes, size_t count) {
    memcpy(out->text + out->used, bytes, count);
    out->used += count;
}

static void put_text(output_text *out, const char *text) {
    put_bytes(out, text, strlen(text));
}

/* What rewriting a settings file needs: the settings as the file has them and as they are to be, and
 * what the first pass found in the file. */
typedef struct {
    const sts_settings *original;
    const sts_settings *settings;
    const char *newline;                 /* the file's own */
    int present[SETTING_COUNT];          /* the settings the file lists */
    int section_seen[SECTION_COUNT];
    size_t section_end[SECTION_COUNT];   /* where each section's last setting ends */
    int old_run_ends;                    /* [run] ends has a value from before ends_count */
    output_text out;
} rewrite_state;

/* 1 if a setting's value is not the file's, with its new value in new_value. An old [run] ends line also
 * stood for ends_count, so both are written afresh. */
static int value_changed(const rewrite_state *state, int index, char *new_value) {
    const setting_def *def = &g_setting_defs[index];
    char old_value[VALUE_SIZE];

    sts_settings_get(state->original, def->section, def->key, old_value, VALUE_SIZE);
    sts_settings_get(state->settings, def->section, def->key, new_value, VALUE_SIZE);
    if (state->old_run_ends
        && (is_run_ends(def->section, def->key) || def->field == FIELD(run_ends_count)))
        return 1;
    return strcmp(old_value, new_value) != 0;
}

/* A setting of this section that the file does not list but that has changed, so it must be added.
 * Writes its new value into new_value. */
static int missing_and_changed(const rewrite_state *state, int index, int section, char *new_value) {
    const setting_def *def = &g_setting_defs[index];

    if (state->present[index] || strcmp(def->section, g_sections[section]) != 0 || def->use == USE_CODE_ONLY)
        return 0;
    return value_changed(state, index, new_value);
}

/* Adds the settings of one section that the file does not list and that differ from it. */
static void put_missing_keys(rewrite_state *state, int section) {
    char new_value[VALUE_SIZE];

    for (int wau = 0; wau < SETTING_COUNT; wau++) {
        if (!missing_and_changed(state, wau, section, new_value))
            continue;
        put_text(&state->out, g_setting_defs[wau].key);
        put_text(&state->out, "=");
        put_text(&state->out, new_value);
        put_text(&state->out, state->newline);
    }
}

static int section_has_missing(const rewrite_state *state, int section) {
    char new_value[VALUE_SIZE];

    for (int wau = 0; wau < SETTING_COUNT; wau++)
        if (missing_and_changed(state, wau, section, new_value))
            return 1;
    return 0;
}

/* A setting's line with only its value replaced: indentation, the key as written, the spaces after
 * '=' and the line ending all stay. */
static void put_line_with_value(output_text *out, const char *text, const text_line *line, const char *value) {
    size_t value_start = line->start;

    while (text[value_start] != '=')
        value_start++;
    value_start++;
    while (value_start < line->end && (text[value_start] == ' ' || text[value_start] == '\t'))
        value_start++;
    put_bytes(out, text + line->start, value_start - line->start);
    put_text(out, value);
    if (line->end > line->start && text[line->end - 1] == '\r')
        put_text(out, "\r");
    put_bytes(out, text + line->end, line->next - line->end);
}

/* 1 if this [run] ends line holds one of g_old_run_ends. */
static int holds_old_run_ends(const char *text, const text_line *line) {
    char copy[MAX_LINE];
    size_t length = line->end - line->start;
    int count;

    if (length >= MAX_LINE)
        return 0;
    memcpy(copy, text + line->start, length);
    copy[length] = 0;
    char *equals = strchr(copy, '=');
    return equals && find_named(trim(equals + 1), g_old_run_ends, &count);
}

/* First pass: which settings the file lists, and where each section's last setting ends. */
static void find_present_settings(rewrite_state *state, const char *text, size_t len) {
    int section = -1;

    for (size_t pos = 0; pos < len;) {
        text_line line;
        char key[KEY_NAME_SIZE];

        line_at(text, len, pos, &line);
        line_kind kind = classify_line(text, &line, &section, key);
        if (kind == LINE_SECTION && section >= 0 && !state->section_seen[section]) {
            state->section_seen[section] = 1;
            state->section_end[section] = line.next;
        } else if (kind == LINE_SETTING && section >= 0) {
            int index = key_index_of(g_sections[section], key);

            if (index >= 0)
                state->present[index] = 1;
            if (is_run_ends(g_sections[section], key))
                state->old_run_ends = holds_old_run_ends(text, &line);
            state->section_end[section] = line.next;
        }
        pos = line.next;
    }
}

/* Copies a line of the file, with a new value if its setting has changed. *section follows the
 * section headings. */
static void copy_line(rewrite_state *state, const char *text, const text_line *line, int *section) {
    char key[KEY_NAME_SIZE];
    char new_value[VALUE_SIZE];
    int index = -1;

    if (classify_line(text, line, section, key) == LINE_SETTING && *section >= 0)
        index = key_index_of(g_sections[*section], key);
    if (index >= 0 && value_changed(state, index, new_value))
        put_line_with_value(&state->out, text, line, new_value);
    else
        put_bytes(&state->out, text + line->start, line->next - line->start);
}

/* After the last setting of a section, the changed settings it does not list. */
static void put_missing_after(rewrite_state *state, const text_line *line) {
    for (int wau = 0; wau < SECTION_COUNT; wau++) {
        if (!state->section_seen[wau] || state->section_end[wau] != line->next || !section_has_missing(state, wau))
            continue;
        if (line->next == line->end)
            put_text(&state->out, state->newline);   /* the last line had no newline */
        put_missing_keys(state, wau);
    }
}

/* Sections the file does not have at all go at the end. */
static void put_missing_sections(rewrite_state *state) {
    output_text *out = &state->out;

    for (int wau = 0; wau < SECTION_COUNT; wau++) {
        if (state->section_seen[wau] || !section_has_missing(state, wau))
            continue;
        if (out->used > 0 && out->text[out->used - 1] != '\n')
            put_text(out, state->newline);
        if (out->used > 0)
            put_text(out, state->newline);
        put_text(out, "[");
        put_text(out, g_sections[wau]);
        put_text(out, "]");
        put_text(out, state->newline);
        put_missing_keys(state, wau);
    }
}

char *sts_settings_rewrite(const char *text, size_t len, const sts_settings *settings, size_t *out_len) {
    static sts_settings original;
    rewrite_state state;
    int section = -1;

    if (!text)
        len = 0;
    if (sts_settings_parse(text ? text : "", len, &original, NULL) != STS_SETTINGS_OK)
        return NULL;
    memset(&state, 0, sizeof state);
    state.original = &original;
    state.settings = settings;
    state.newline = len > 0 && memchr(text, '\r', len) ? "\r\n" : "\n";
    find_present_settings(&state, text, len);

    state.out.text = malloc(len + (size_t)SETTING_COUNT * (MAX_LINE + 8) + (size_t)SECTION_COUNT * 32 + 16);
    if (!state.out.text)
        return NULL;

    /* Second pass: copy the file, changing only values that differ, and add missing settings
     * after the last setting of their section. */
    for (size_t pos = 0; pos < len;) {
        text_line line;

        line_at(text, len, pos, &line);
        copy_line(&state, text, &line, &section);
        put_missing_after(&state, &line);
        pos = line.next;
    }
    put_missing_sections(&state);
    state.out.text[state.out.used] = 0;
    if (out_len)
        *out_len = state.out.used;
    return state.out.text;
}

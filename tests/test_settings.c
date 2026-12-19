/* Tests: Settings parsing, validation and fingerprint. */
#include "test_util.h"

static char g_text[512];

/* Adds copies of a card to a starter list. */
static void add_to_list(sts_starter_list *list, uint16_t id, int copies) {
    while (copies-- > 0 && list->count < STS_STARTER_MAX)
        list->ids[list->count++] = id;
}

/* Fills a starter list up to count cards, 4 copies of each new card, so no card goes over the copy
 * limit. */
static void fill_list(sts_starter_list *list, int count) {
    int wau;

    for (wau = list->count; wau < count && wau < STS_STARTER_MAX; wau++)
        list->ids[wau] = (uint16_t)(1 + wau / 4);
    list->count = wau;
}

static void test_settings_defaults(void) {
    sts_settings settings;
    sts_settings defaults;
    int line = 0;

    /* The defaults are legal, and the shipped file states exactly the defaults. */
    sts_settings_defaults(&defaults);
    CHECK(sts_settings_validate(&defaults) == NULL);
    CHECK(defaults.rules.deck_min == 20 && defaults.rules.deck_max == 20 && defaults.rules.copy_limit == 4);
    CHECK(defaults.draft.offer_count == 3 && defaults.draft.mode == STS_REWARD_ADD);
    CHECK(defaults.draft.copies_min == 1 && defaults.draft.copies_max == 1);
    CHECK(sts_settings_draft_length(&defaults, 0) == 20);
    CHECK(sts_settings_load(STS_SETTINGS_PATH, &settings, &line) == STS_SETTINGS_OK);
    CHECK(sts_settings_hash(&settings) == sts_settings_hash(&defaults));

    /* An empty file gives the defaults; a file only needs what it changes. */
    CHECK(parse_ini("", &settings, &line) == STS_SETTINGS_OK);
    CHECK(sts_settings_hash(&settings) == sts_settings_hash(&defaults));
    CHECK(parse_ini("# c\n; c\n\n  [deck]  \r\n  size_max = 30  \r\n", &settings, &line) == STS_SETTINGS_OK);
    CHECK(settings.rules.deck_max == 30 && settings.rules.deck_min == 20);
}

static void test_settings_every_key(void) {
    sts_settings settings;
    int line = 0;

    /* The draft's picks and copies are fixed: they are not settings. */
    CHECK(parse_ini("[draft]\npicks=15\n", &settings, &line) == STS_SETTINGS_UNKNOWN_KEY);
    CHECK(parse_ini("[draft]\ncopies_min=2\n", &settings, &line) == STS_SETTINGS_UNKNOWN_KEY);
    CHECK(sts_settings_set(&settings, "draft", "picks", "15") == STS_SETTINGS_UNKNOWN_KEY);
    CHECK(sts_settings_set(&settings, "draft", "copies_max", "2") == STS_SETTINGS_UNKNOWN_KEY);
    CHECK(sts_settings_set(&settings, "reward", "picks", "15") == STS_SETTINGS_UNKNOWN_KEY);
    CHECK(parse_ini("[reward]\npicks=15\n", &settings, &line) == STS_SETTINGS_UNKNOWN_KEY);
    CHECK(parse_ini("[draft]\nsize_min=15\ncopies_min=2\ncopies_max=3\n", &settings, &line)
          == STS_SETTINGS_UNKNOWN_KEY);

    /* Every other setting is reachable. */
    CHECK(parse_ini("[deck]\nsize_min=15\nsize_max=25\ncopy_limit=3\n"
                    "[draft]\noffers=4\ncard_types=mostly_spell\n"
                    "[reward]\nmode=add\nwho_picks=loser\noffers=5\ncopies_min=2\ncopies_max=3\n"
                    "card_types=one_of_each\nreplacement=by_type\n"
                    "[netplay]\nshare_changes=true\n", &settings, &line) == STS_SETTINGS_OK);
    CHECK(settings.rules.deck_min == 15 && settings.rules.deck_max == 25 && settings.rules.copy_limit == 3);
    CHECK(settings.draft.offer_count == 4);
    CHECK(settings.draft.style == STS_OFFER_WEIGHTED && settings.draft.weights[STS_CARD_SPELL] == 4
          && settings.draft.weights[STS_CARD_SYSTEM] == 1 && settings.draft.type_mask == STS_TYPE_ALL);
    CHECK(settings.reward.mode == STS_REWARD_ADD && settings.who_picks == STS_WHO_LOSER
          && settings.reward.offer_count == 5);
    CHECK(settings.reward.copies_min == 2 && settings.reward.copies_max == 3);
    CHECK(settings.reward.style == STS_OFFER_ONE_OF_EACH && settings.reward.replace == STS_REPLACE_BY_TYPE);
    CHECK(settings.share_changes == 1);
    CHECK(sts_settings_validate(&settings) == NULL);
}

static void test_settings_long_lines(void) {
    sts_settings settings;
    int line = 0;

    /* A long comment is fine; a long setting is refused rather than truncated. */
    memset(g_text, 'x', 300);
    g_text[0] = ' ';
    g_text[1] = '#';
    g_text[300] = '\n';
    g_text[301] = 0;
    CHECK(parse_ini(g_text, &settings, &line) == STS_SETTINGS_OK);
    g_text[1] = 'x';
    CHECK(parse_ini(g_text, &settings, &line) == STS_SETTINGS_BAD_LINE && line == 1);
}

static void test_settings_offer_style(void) {
    sts_settings settings;
    sts_settings defaults;
    int line = 0;

    sts_settings_defaults(&defaults);

    /* card_types, separately for the draft and rewards. Weighted is the default: each type 1. */
    CHECK(defaults.draft.style == STS_OFFER_WEIGHTED && defaults.reward.style == STS_OFFER_WEIGHTED);
    CHECK(defaults.reward.weights[STS_CARD_SYSTEM] == 1 && defaults.reward.weights[STS_CARD_SKILL] == 1
          && defaults.reward.weights[STS_CARD_SPELL] == 1 && defaults.reward.type_mask == STS_TYPE_ALL);
    CHECK(parse_ini("[draft]\ncard_types=one_of_each\n[reward]\ncard_types=mostly_skill\n",
                    &settings, &line) == STS_SETTINGS_OK);
    CHECK(settings.draft.style == STS_OFFER_ONE_OF_EACH && settings.reward.style == STS_OFFER_WEIGHTED);
    CHECK(settings.reward.weights[STS_CARD_SYSTEM] == 1 && settings.reward.weights[STS_CARD_SKILL] == 4
          && settings.reward.weights[STS_CARD_SPELL] == 1);
    CHECK(sts_settings_validate(&settings) == NULL);
    CHECK(parse_ini("[draft]\ncard_types=random\n", &settings, &line) == STS_SETTINGS_OK
          && settings.draft.style == STS_OFFER_BY_CARD);
    CHECK(parse_ini("[reward]\ncard_types=mostly_system\n", &settings, &line) == STS_SETTINGS_OK
          && settings.reward.weights[STS_CARD_SYSTEM] == 4 && settings.reward.weights[STS_CARD_SPELL] == 1);
    CHECK(parse_ini("[reward]\ncard_types=gamble\n", &settings, &line) == STS_SETTINGS_BAD_VALUE);
    CHECK(parse_ini("[reward]\ncard_types=\n", &settings, &line) == STS_SETTINGS_BAD_VALUE);

    /* Every value is a different rule. */
    {
        static const char *const values[] = {"random", "weighted", "mostly_system", "mostly_skill", "mostly_spell",
                                             "one_of_each"};
        uint32_t hashes[6];

        for (int wau = 0; wau < 6; wau++) {
            sts_settings_defaults(&settings);
            CHECK(sts_settings_set(&settings, "reward", "card_types", values[wau]) == STS_SETTINGS_OK);
            hashes[wau] = sts_settings_hash(&settings);
            for (int j = 0; j < wau; j++)
                CHECK(hashes[j] != hashes[wau]);
        }
        CHECK(hashes[1] == sts_settings_hash(&defaults));
    }

    /* The type settings it replaced are gone. */
    CHECK(parse_ini("[draft]\ntypes=spell\n", &settings, &line) == STS_SETTINGS_UNKNOWN_KEY);
    CHECK(parse_ini("[reward]\nskill_weight=9\n", &settings, &line) == STS_SETTINGS_UNKNOWN_KEY);
    CHECK(sts_settings_set(&settings, "draft", "types", "spell") == STS_SETTINGS_UNKNOWN_KEY);
}

static void test_settings_errors(void) {
    sts_settings settings;
    sts_settings defaults;
    int line = 0;

    sts_settings_defaults(&defaults);

    /* Damage is reported with the right kind and line. */
    CHECK(parse_ini("[deck]\nnonsense\n", &settings, &line) == STS_SETTINGS_BAD_LINE && line == 2);
    CHECK(parse_ini("[deck\n", &settings, &line) == STS_SETTINGS_BAD_LINE && line == 1);
    CHECK(parse_ini("[nope]\n", &settings, &line) == STS_SETTINGS_UNKNOWN_SECTION);
    CHECK(parse_ini("size_min=1\n", &settings, &line) == STS_SETTINGS_UNKNOWN_KEY && line == 1);
    CHECK(parse_ini("[deck]\n\n\nsizemin=1\n", &settings, &line) == STS_SETTINGS_UNKNOWN_KEY && line == 4);
    CHECK(parse_ini("[draft]\nmode=add\n", &settings, &line) == STS_SETTINGS_UNKNOWN_KEY);
    CHECK(parse_ini("[deck]\nsize_min=12x\n", &settings, &line) == STS_SETTINGS_BAD_VALUE);
    CHECK(parse_ini("[deck]\nsize_min=\n", &settings, &line) == STS_SETTINGS_BAD_VALUE);
    CHECK(parse_ini("[deck]\nsize_min=-1\n", &settings, &line) == STS_SETTINGS_BAD_VALUE);
    CHECK(parse_ini("[deck]\nsize_min=99999\n", &settings, &line) == STS_SETTINGS_BAD_VALUE);
    CHECK(parse_ini("[reward]\nmode=gamble\n", &settings, &line) == STS_SETTINGS_BAD_VALUE);
    CHECK(parse_ini("[reward]\ncard_types=trap\n", &settings, &line) == STS_SETTINGS_BAD_VALUE);
    CHECK(parse_ini("[netplay]\nshare_changes=1\n", &settings, &line) == STS_SETTINGS_BAD_VALUE);
    /* Settings that are not built yet are unknown, as is their section. */
    CHECK(parse_ini("[netplay]\nopponent_deck=full\n", &settings, &line) == STS_SETTINGS_UNKNOWN_KEY);
    CHECK(parse_ini("[items]\nenabled=true\n", &settings, &line) == STS_SETTINGS_UNKNOWN_SECTION);
    CHECK(sts_settings_load("no/such/file.ini", &settings, &line) == STS_SETTINGS_IO);
    CHECK(sts_settings_hash(&settings) == sts_settings_hash(&defaults));    /* defaults even so */
    CHECK(strcmp(sts_settings_status_str(STS_SETTINGS_BAD_VALUE), "bad value") == 0);
}

static void test_settings_validation(void) {
    sts_settings settings;
    int line = 0;

    /* Combinations that could never work are refused. */
#define BAD_INI(text) do { \
        CHECK(parse_ini(text, &settings, &line) == STS_SETTINGS_OK); \
        CHECK(sts_settings_validate(&settings) != NULL); \
    } while (0)
    BAD_INI("[deck]\nsize_min=30\nsize_max=20\n");
    BAD_INI("[deck]\nsize_min=0\n");
    BAD_INI("[deck]\nsize_max=300\n");
    BAD_INI("[deck]\ncopy_limit=5\n");
    BAD_INI("[deck]\ncopy_limit=0\n");
    BAD_INI("[draft]\noffers=0\n");
    BAD_INI("[draft]\noffers=9\n");
    BAD_INI("[reward]\nmode=add\n");
    BAD_INI("[reward]\nmode=remove\n");
    BAD_INI("[reward]\noffers=0\n");
    BAD_INI("[reward]\ncopies_min=3\ncopies_max=2\n");
    BAD_INI("[reward]\ncopies_max=5\n");
#undef BAD_INI

    /* The problem is named, for the settings screen to word it. */
    {
        sts_settings_problem_info info;
#define PROBLEM(text, expected) do { \
        CHECK(parse_ini(text, &settings, &line) == STS_SETTINGS_OK); \
        CHECK(sts_settings_check(&settings, &info) == (expected)); \
        CHECK(sts_settings_validate(&settings) != NULL); \
    } while (0)
        PROBLEM("[deck]\nsize_min=30\nsize_max=20\n", STS_PROBLEM_DECK_SIZE);
        PROBLEM("[deck]\ncopy_limit=5\n", STS_PROBLEM_COPY_LIMIT);
        PROBLEM("[draft]\noffers=9\n", STS_PROBLEM_DRAFT_OFFERS);
        PROBLEM("[reward]\ncopies_min=3\ncopies_max=2\n", STS_PROBLEM_REWARD_COPIES);
        PROBLEM("[reward]\ncopies_max=5\n", STS_PROBLEM_REWARD_COPY_LIMIT);
        PROBLEM("[reward]\nmode=add\n", STS_PROBLEM_REWARD_SIZE);
#undef PROBLEM
        /* Starter problems can only come from the built-in lists, so they are made by hand. */
        sts_settings_defaults(&settings);
        settings.starter_enabled = 1;
        add_to_list(&settings.starter_common, 0, 3);   /* 5 Talismans */
        CHECK(sts_settings_check(&settings, &info) == STS_PROBLEM_STARTER_COPIES);
        CHECK(info.number == 0 && info.character == 0);
        sts_settings_defaults(&settings);
        settings.starter_enabled = 1;
        settings.rules.deck_max = 21;
        add_to_list(&settings.starter[0], 1, 14);   /* 22 cards in all */
        CHECK(sts_settings_check(&settings, &info) == STS_PROBLEM_STARTER_TOO_BIG && info.character == 0);
        sts_settings_defaults(&settings);
        CHECK(sts_settings_check(&settings, NULL) == STS_PROBLEM_NONE);
    }

    /* Workable variations are accepted, including a skip with otherwise odd offers. */
    CHECK(parse_ini("[reward]\ncopies_min=1\ncopies_max=4\n", &settings, &line) == STS_SETTINGS_OK);
    CHECK(sts_settings_validate(&settings) == NULL);
    CHECK(parse_ini("[reward]\nmode=skip\noffers=0\n", &settings, &line) == STS_SETTINGS_OK);
    CHECK(sts_settings_validate(&settings) == NULL);
    CHECK(parse_ini("[deck]\nsize_min=15\nsize_max=25\n[reward]\nmode=remove\n", &settings, &line) == STS_SETTINGS_OK);
    CHECK(sts_settings_validate(&settings) == NULL);
}

static void test_settings_fingerprint(void) {
    sts_settings settings;
    sts_settings defaults;

    sts_settings_defaults(&defaults);
    uint32_t base = sts_settings_hash(&defaults);

    /* The fingerprint notices a change to any rule. */
#define HASH_DIFFERS(field, value) do { \
        settings = defaults; settings.field = value; \
        CHECK(sts_settings_hash(&settings) != base); \
    } while (0)
    HASH_DIFFERS(rules.deck_min, 19);
    HASH_DIFFERS(rules.deck_max, 21);
    HASH_DIFFERS(rules.copy_limit, 3);
    HASH_DIFFERS(draft.offer_count, 4);
    HASH_DIFFERS(draft.copies_max, 2);
    HASH_DIFFERS(draft.type_mask, 1u);
    HASH_DIFFERS(reward.mode, STS_REWARD_SKIP);
    HASH_DIFFERS(reward.offer_count, 4);
    HASH_DIFFERS(reward.copies_min, 2);
    HASH_DIFFERS(reward.copies_max, 2);
    HASH_DIFFERS(reward.type_mask, 1u);
    HASH_DIFFERS(reward.replace, STS_REPLACE_RANDOM);
    HASH_DIFFERS(reward.style, STS_OFFER_ONE_OF_EACH);
    HASH_DIFFERS(reward.weights[STS_CARD_SYSTEM], 2);
    HASH_DIFFERS(reward.weights[STS_CARD_SKILL], 2);
    HASH_DIFFERS(reward.weights[STS_CARD_SPELL], 2);
    HASH_DIFFERS(draft.style, STS_OFFER_ONE_OF_EACH);
    HASH_DIFFERS(draft.weights[STS_CARD_SPELL], 2);
    HASH_DIFFERS(who_picks, STS_WHO_WINNER);
    HASH_DIFFERS(action_use, STS_USE_NEVER);
#undef HASH_DIFFERS
}

/* Compatible mode always ends up legal, 20 cards, 4 copies, no items. */
static void test_settings_compatible(void) {
    sts_settings settings;
    sts_settings defaults;
    int line = 0;
    static const char *const inis[] = {
        "",
        "[deck]\nsize_min=15\nsize_max=30\n[reward]\nmode=add\n",
        "[deck]\nsize_min=10\nsize_max=10\n",
        "[deck]\nsize_max=40\n[reward]\ncopies_min=2\ncopies_max=2\n",
        "[deck]\ncopy_limit=2\n[reward]\nmode=remove\ncopies_max=2\n",
        "[deck]\nsize_min=15\nsize_max=30\n[reward]\nmode=skip\n",
    };

    sts_settings_defaults(&defaults);
    for (size_t wau = 0; wau < sizeof inis / sizeof inis[0]; wau++) {
        CHECK(parse_ini(inis[wau], &settings, &line) == STS_SETTINGS_OK);
        sts_settings_force_compatible(&settings);
        CHECK(sts_settings_validate(&settings) == NULL);
        CHECK(settings.rules.deck_min == 20 && settings.rules.deck_max == 20 && settings.rules.copy_limit == 4);
        CHECK(settings.reward.mode == STS_REWARD_REPLACE || settings.reward.mode == STS_REWARD_SKIP);
    }
    CHECK(parse_ini("[reward]\nwho_picks=nobody\n", &settings, &line) == STS_SETTINGS_BAD_VALUE);
    /* Random needs nothing from the other player. */
    CHECK(parse_ini("[reward]\nwho_picks=random\n", &settings, &line) == STS_SETTINGS_OK);
    sts_settings_force_compatible(&settings);
    CHECK(settings.who_picks == STS_WHO_RANDOM);

    /* Rules that are already compatible stay exactly as they were, so a run saved under the
     * defaults is not treated as made under different rules. */
    sts_settings_defaults(&settings);
    sts_settings_force_compatible(&settings);
    CHECK(sts_settings_hash(&settings) == sts_settings_hash(&defaults));

    /* It only changes what it must: other reward and draft choices survive. */
    CHECK(parse_ini("[deck]\nsize_min=15\nsize_max=30\n[draft]\noffers=5\n"
                    "[reward]\nmode=add\noffers=4\nwho_picks=winner\n", &settings, &line) == STS_SETTINGS_OK);
    sts_settings_force_compatible(&settings);
    CHECK(settings.reward.mode == STS_REWARD_REPLACE && settings.reward.offer_count == 4);
    CHECK(settings.draft.offer_count == 5 && settings.who_picks == STS_WHO_WINNER);
}

/* Showing the deck during a draft is on by default, and changing it does not end a run. */
static void test_settings_show_deck(void) {
    sts_settings settings;
    sts_settings defaults;
    int line = 0;

    sts_settings_defaults(&defaults);
    CHECK(defaults.draft_show_deck == 1);
    CHECK(parse_ini("[draft]\nshow_deck=false\n", &settings, &line) == STS_SETTINGS_OK);
    CHECK(settings.draft_show_deck == 0);
    CHECK(sts_settings_validate(&settings) == NULL);
    CHECK(sts_settings_hash(&settings) == sts_settings_hash(&defaults));
    CHECK(parse_ini("[draft]\nshow_deck=1\n", &settings, &line) == STS_SETTINGS_BAD_VALUE);
    CHECK(parse_ini("[reward]\nshow_deck=true\n", &settings, &line) == STS_SETTINGS_UNKNOWN_KEY);
    sts_settings_force_compatible(&defaults);
    CHECK(defaults.draft_show_deck == 1);
}

/* The starter: off by default, with the lists left out of the fingerprint until it is on. */
static void test_settings_starter(void) {
    sts_settings settings;
    sts_settings defaults;
    sts_deck starter;
    int line = 0;

    sts_settings_defaults(&defaults);
    CHECK(defaults.starter_enabled == 0 && defaults.starter_common.count == 4);
    for (int character = 0; character < STS_NUM_CHARACTERS; character++)
        CHECK(defaults.starter[character].count == 4);
    CHECK(defaults.starter[1].ids[0] == 102 && defaults.starter[1].ids[2] == 212);
    CHECK(defaults.starter[18].ids[1] == 102 && defaults.starter[18].ids[3] == 208);
    sts_settings_starter(&defaults, 0, &starter);
    CHECK(starter.count == 0);

    /* The lists are built in, and the fingerprint only sees them when the starter is on. */
    CHECK(sts_settings_load(STS_SETTINGS_PATH, &settings, &line) == STS_SETTINGS_OK);
    settings.starter_enabled = 1;
    defaults.starter_enabled = 1;
    CHECK(sts_settings_hash(&settings) == sts_settings_hash(&defaults));
    defaults.starter_enabled = 0;
    CHECK(sts_settings_draft_length(&defaults, 0) == 20);

    /* The lists are built in, not settings. */
    CHECK(parse_ini("[starter]\nreimu=101\n", &settings, &line) == STS_SETTINGS_UNKNOWN_KEY);
    CHECK(parse_ini("[starter]\ncommon=1\n", &settings, &line) == STS_SETTINGS_UNKNOWN_KEY);

    /* On, it is part of the rules, and so is every list. Patchouli's default skill on 214 is 103,
     * and A Penny Saved (12) is not in it. */
    CHECK(parse_ini("[starter]\nenabled=true\n", &settings, &line) == STS_SETTINGS_OK);
    CHECK(sts_settings_validate(&settings) == NULL);
    CHECK(sts_settings_hash(&settings) != sts_settings_hash(&defaults));
    sts_settings_starter(&settings, 4, &starter);
    CHECK(starter.count == 8 && sts_deck_count_of(&starter, 0) == 2 && sts_deck_count_of(&starter, 12) == 0
          && sts_deck_count_of(&starter, 13) == 2 && sts_deck_count_of(&starter, 103) == 2
          && sts_deck_count_of(&starter, 212) == 2);
    CHECK(sts_settings_draft_length(&settings, 4) == 12);
    {
        uint32_t enabled_hash = sts_settings_hash(&settings);
        settings.starter[19].count = 1;
        CHECK(sts_settings_hash(&settings) != enabled_hash);
    }

    /* The starter must leave a legal deck in reach. */
    sts_settings_defaults(&settings);
    settings.starter_enabled = 1;
    add_to_list(&settings.starter_common, 0, 3);
    CHECK(sts_settings_validate(&settings) != NULL);
    sts_settings_defaults(&settings);
    settings.starter_enabled = 1;
    fill_list(&settings.starter_common, 20);   /* 24 cards with Reimu's own */
    CHECK(sts_settings_validate(&settings) != NULL);
    CHECK(parse_ini("[starter]\nenabled=true\n", &settings, &line) == STS_SETTINGS_OK);
    CHECK(sts_settings_validate(&settings) == NULL);
    CHECK(sts_settings_draft_length(&settings, 0) == 12);
    settings.starter[0].count = 0;
    CHECK(sts_settings_draft_length(&settings, 0) == 16 && sts_settings_draft_length(&settings, 1) == 12);

    /* Compatible mode keeps a starter that fits, and turns off one that cannot. */
    CHECK(parse_ini("[starter]\nenabled=true\n", &settings, &line) == STS_SETTINGS_OK);
    sts_settings_force_compatible(&settings);
    CHECK(settings.starter_enabled == 1);
    CHECK(parse_ini("[deck]\nsize_min=30\nsize_max=30\n[starter]\nenabled=true\n", &settings, &line)
          == STS_SETTINGS_OK);
    fill_list(&settings.starter_common, 22);
    CHECK(sts_settings_validate(&settings) == NULL);
    sts_settings_force_compatible(&settings);
    CHECK(settings.starter_enabled == 0 && sts_settings_validate(&settings) == NULL);
}

/* Reading, setting and stepping one setting, as the settings screen does. */
static void test_settings_one_value(void) {
    sts_settings settings;
    sts_settings before;
    char value[256];

    sts_settings_defaults(&settings);
    CHECK(sts_settings_get(&settings, "draft", "offers", value, sizeof value) && strcmp(value, "3") == 0);
    CHECK(!sts_settings_get(&settings, "draft", "picks", value, sizeof value));
    CHECK(sts_settings_get(&settings, "reward", "copies_max", value, sizeof value) && strcmp(value, "4") == 0);
    CHECK(sts_settings_get(&settings, "draft", "show_deck", value, sizeof value) && strcmp(value, "true") == 0);
    CHECK(sts_settings_get(&settings, "draft", "card_types", value, sizeof value) && strcmp(value, "weighted") == 0);
    CHECK(sts_settings_get(&settings, "reward", "who_picks", value, sizeof value) && strcmp(value, "both") == 0);
    CHECK(sts_settings_get(&settings, "reward", "replacement", value, sizeof value) && strcmp(value, "choose") == 0);
    CHECK(!sts_settings_get(&settings, "netplay", "pick_visibility", value, sizeof value));
    CHECK(sts_settings_get(&settings, "starter", "enabled", value, sizeof value) && strcmp(value, "false") == 0);
    CHECK(!sts_settings_get(&settings, "starter", "common", value, sizeof value));
    CHECK(!sts_settings_get(&settings, "starter", "reimu", value, sizeof value));
    CHECK(!sts_settings_get(&settings, "draft", "nonsense", value, sizeof value) && value[0] == 0);
    CHECK(!sts_settings_get(&settings, "nonsense", "picks", value, sizeof value));

    /* Set takes the file's text; a bad value or unknown key changes nothing. */
    CHECK(sts_settings_set(&settings, "reward", "who_picks", "loser") == STS_SETTINGS_OK
          && settings.who_picks == STS_WHO_LOSER);
    CHECK(sts_settings_set(&settings, "draft", "card_types", "mostly_spell") == STS_SETTINGS_OK
          && settings.draft.weights[STS_CARD_SPELL] == 4);
    CHECK(sts_settings_get(&settings, "draft", "card_types", value, sizeof value)
          && strcmp(value, "mostly_spell") == 0);
    before = settings;
    CHECK(sts_settings_set(&settings, "reward", "who_picks", "everyone") == STS_SETTINGS_BAD_VALUE);
    CHECK(sts_settings_set(&settings, "draft", "card_types", "dragon") == STS_SETTINGS_BAD_VALUE);
    CHECK(sts_settings_set(&settings, "starter", "common", "1,2") == STS_SETTINGS_UNKNOWN_KEY);
    CHECK(sts_settings_set(&settings, "draft", "colour", "red") == STS_SETTINGS_UNKNOWN_KEY);
    CHECK(sts_settings_equal(&settings, &before));

    /* Numbers step within the screen's range, and go round past either end. */
    sts_settings_defaults(&settings);
    CHECK(sts_settings_step(&settings, "draft", "offers", 1) && settings.draft.offer_count == 4);
    while (settings.draft.offer_count < STS_OFFER_MAX)
        CHECK(sts_settings_step(&settings, "draft", "offers", 1));
    CHECK(sts_settings_step(&settings, "draft", "offers", 1) && settings.draft.offer_count == 1);
    CHECK(sts_settings_step(&settings, "draft", "offers", -1) && settings.draft.offer_count == STS_OFFER_MAX);
    CHECK(sts_settings_step(&settings, "reward", "time_limit", -1) && settings.time_limit == STS_TIME_LIMIT_ON);
    CHECK(sts_settings_step(&settings, "reward", "time_limit", 1) && settings.time_limit == 0);
    sts_settings_defaults(&settings);

    /* Choices go round in order, both ways. */
    CHECK(sts_settings_step(&settings, "reward", "who_picks", -1) && settings.who_picks == STS_WHO_RANDOM);
    CHECK(sts_settings_step(&settings, "reward", "who_picks", 1) && settings.who_picks == STS_WHO_BOTH);
    CHECK(sts_settings_step(&settings, "draft", "show_deck", 1) && settings.draft_show_deck == 0);
    CHECK(sts_settings_step(&settings, "draft", "show_deck", 1) && settings.draft_show_deck == 1);
    CHECK(sts_settings_step(&settings, "reward", "card_types", -1) && settings.reward.style == STS_OFFER_BY_CARD);
    CHECK(sts_settings_step(&settings, "reward", "card_types", 1) && settings.reward.style == STS_OFFER_WEIGHTED
          && settings.reward.weights[STS_CARD_SYSTEM] == 1);
    for (int wau = 0; wau < 6; wau++) {
        CHECK(sts_settings_step(&settings, "reward", "card_types", 1));
        CHECK(settings.reward.type_mask == STS_TYPE_ALL);
    }
    CHECK(sts_settings_get(&settings, "reward", "card_types", value, sizeof value) && strcmp(value, "weighted") == 0);

    /* The card lists are not settings. */
    before = settings;
    CHECK(!sts_settings_step(&settings, "starter", "common", 1));
    CHECK(!sts_settings_step(&settings, "draft", "nonsense", 1));
    CHECK(sts_settings_equal(&settings, &before));

    /* The chance of a random offer steps by 25 within 0 to 100, going round past either end, and a
     * value between steps moves onto the next one. */
    sts_settings_defaults(&settings);
    CHECK(settings.random_chance == 50);
    CHECK(sts_settings_step(&settings, "reward", "random_chance", 1) && settings.random_chance == 75);
    CHECK(sts_settings_step(&settings, "reward", "random_chance", 1) && settings.random_chance == 100);
    CHECK(sts_settings_step(&settings, "reward", "random_chance", 1) && settings.random_chance == 0);
    settings.random_chance = 25;
    CHECK(sts_settings_step(&settings, "reward", "random_chance", -1) && settings.random_chance == 0);
    CHECK(sts_settings_step(&settings, "reward", "random_chance", -1) && settings.random_chance == 100);
    settings.random_chance = 60;
    CHECK(sts_settings_step(&settings, "reward", "random_chance", 1) && settings.random_chance == 75);
    settings.random_chance = 60;
    CHECK(sts_settings_step(&settings, "reward", "random_chance", -1) && settings.random_chance == 50);
    CHECK(parse_ini("[reward]\nrandom_chance=33\n", &settings, NULL) == STS_SETTINGS_OK
          && settings.random_chance == 33);
    CHECK(sts_settings_validate(&settings) == NULL);
    CHECK(parse_ini("[reward]\nrandom_chance=101\n", &settings, NULL) == STS_SETTINGS_OK);
    CHECK(sts_settings_check(&settings, NULL) == STS_PROBLEM_RANDOM_CHANCE && sts_settings_validate(&settings) != NULL);

    /* Which card comes in is a setting of its own, and only counts when it is not the default. */
    sts_settings_defaults(&settings);
    before = settings;
    CHECK(sts_settings_step(&settings, "reward", "offer_pick", 1) && settings.offer_pick == STS_OFFER_PICK_RANDOM);
    CHECK(sts_settings_hash(&settings) != sts_settings_hash(&before));
    CHECK(sts_settings_get(&settings, "reward", "offer_pick", value, sizeof value) && strcmp(value, "random") == 0);

    /* It counts towards the fingerprint, as every rule does. */
    sts_settings_defaults(&settings);
    before = settings;
    settings.random_chance = 75;
    CHECK(sts_settings_hash(&settings) != sts_settings_hash(&before));

    /* Fewest and most copies cannot pass each other: each goes round within the other's bound. The
     * draft's copies are not settings. */
    sts_settings_defaults(&settings);
    CHECK(!sts_settings_step(&settings, "draft", "copies_max", 1) && settings.draft.copies_max == 1);
    settings.reward.copies_max = 2;
    CHECK(sts_settings_step(&settings, "reward", "copies_min", 1) && settings.reward.copies_min == 2);
    CHECK(sts_settings_step(&settings, "reward", "copies_min", 1) && settings.reward.copies_min == 1);
    settings.reward.copies_min = 2;
    CHECK(sts_settings_step(&settings, "reward", "copies_max", -1)
          && settings.reward.copies_max == STS_GAME_COPY_LIMIT);
    CHECK(sts_settings_step(&settings, "reward", "copies_max", 1) && settings.reward.copies_max == 2);
    settings.reward.copies_min = 3;   /* upside down, from the file */
    settings.reward.copies_max = 2;
    CHECK(sts_settings_step(&settings, "reward", "copies_min", -1) && settings.reward.copies_min == 2);

    /* Equal covers settings outside the fingerprint too. */
    sts_settings_defaults(&settings);
    before = settings;
    settings.allow_rule_changes = !settings.allow_rule_changes;
    CHECK(!sts_settings_equal(&settings, &before));
    CHECK(sts_settings_hash(&settings) == sts_settings_hash(&before));
}

/* The shipped settings.ini with LF line endings, whatever the checkout gave it: git on Windows usually
 * writes text files with CRLF, and these tests look for whole lines by "\n". The mod itself reads and
 * rewrites either, which test_settings_defaults and test_settings_rewrite check on their own CRLF text. */
static char *read_shipped_settings(void) {
    size_t length = 0;
    char *text = sts_read_file(STS_SETTINGS_PATH, &length);
    size_t kept = 0;

    if (!text)
        return NULL;
    for (size_t wau = 0; wau < length; wau++)
        if (text[wau] != '\r')
            text[kept++] = text[wau];
    text[kept] = 0;
    return text;
}

/* Rewrites text with changed settings, checking the result parses back to them. */
static char *rewrite_checked(const char *text, const sts_settings *settings) {
    sts_settings parsed;
    size_t length = 0;
    char *result = sts_settings_rewrite(text, text ? strlen(text) : 0, settings, &length);

    CHECK(result != NULL);
    if (!result)
        return NULL;
    CHECK(length == strlen(result));
    CHECK(sts_settings_parse(result, length, &parsed, NULL) == STS_SETTINGS_OK);
    CHECK(sts_settings_equal(&parsed, settings));
    return result;
}

static void test_settings_rewrite(void) {
    sts_settings settings;
    char *shipped = read_shipped_settings();

    /* Unchanged settings give back the file exactly. */
    CHECK(shipped != NULL);
    if (!shipped)
        return;
    sts_settings_defaults(&settings);
    char *result = rewrite_checked(shipped, &settings);
    CHECK(result && strcmp(result, shipped) == 0);
    free(result);

    /* Changes rewrite only their own lines; every comment stays. */
    CHECK(sts_settings_set(&settings, "run", "ends", "endless") == STS_SETTINGS_OK);
    CHECK(sts_settings_set(&settings, "starter", "enabled", "true") == STS_SETTINGS_OK);
    CHECK(sts_settings_set(&settings, "reward", "who_picks", "winner") == STS_SETTINGS_OK);
    result = rewrite_checked(shipped, &settings);
    if (result) {
        CHECK(strstr(result, "\nends=endless\n") && strstr(result, "\nenabled=true\n")
              && strstr(result, "\nwho_picks=winner\n"));
        CHECK(strstr(result, "\nwho_picks=both\n") == NULL);
        /* sets to endless is three longer, false to true one shorter, both to winner two longer. */
        CHECK(strlen(result) == strlen(shipped) + 3 - 1 + 2);
        CHECK(strstr(result, "2 sets lost.\nends=endless\nends_count=lost\nends_after=2\n") != NULL);
        free(result);
    }

    /* Missing settings go after the last setting of their section, or into a new section at the end. */
    sts_settings_defaults(&settings);
    settings.draft_show_deck = 0;
    settings.reward.replace = STS_REPLACE_RANDOM;
    settings.starter_enabled = 1;
    result = rewrite_checked("[draft]\ncard_types=weighted\n\n# rewards\n[reward]\nmode=replace\n", &settings);
    if (result) {
        CHECK(strcmp(result, "[draft]\ncard_types=weighted\nshow_deck=false\n\n# rewards\n[reward]\nmode=replace\n"
                             "replacement=random\n\n[starter]\nenabled=true\n") == 0);
        free(result);
    }

    /* Windows line endings are kept, for changed and added lines alike. */
    result = rewrite_checked("[draft]\r\ncard_types = weighted\r\n[reward]\r\nreplacement=choose\r\n", &settings);
    if (result) {
        CHECK(strcmp(result, "[draft]\r\ncard_types = weighted\r\nshow_deck=false\r\n[reward]\r\nreplacement=random\r\n"
                             "\r\n[starter]\r\nenabled=true\r\n") == 0);
        free(result);
    }

    /* A last line without a newline, and spacing around the value. */
    sts_settings_defaults(&settings);
    settings.run_ends_after = 4;
    result = rewrite_checked("[run]\n  ends_after =  6\n[draft]\nshow_deck=true", &settings);
    if (result) {
        CHECK(strcmp(result, "[run]\n  ends_after =  4\n[draft]\nshow_deck=true") == 0);
        free(result);
    }
    /* A file listing a setting it does not have is not rewritten. */
    CHECK(sts_settings_rewrite("[deck]\nsize_max=30\n", strlen("[deck]\nsize_max=30\n"), &settings, NULL) == NULL);

    /* New settings go after the section's last setting. */
    sts_settings_defaults(&settings);
    settings.starter_enabled = 1;
    settings.draft_show_deck = 0;
    result = rewrite_checked("[draft]\ncard_types=weighted\n[starter]\n", &settings);
    if (result) {
        CHECK(strcmp(result, "[draft]\ncard_types=weighted\nshow_deck=false\n[starter]\nenabled=true\n") == 0);
        free(result);
    }

    /* No file at all: only what differs from the defaults is written. */
    sts_settings_defaults(&settings);
    result = rewrite_checked(NULL, &settings);
    if (result) {
        CHECK(result[0] == 0);
        free(result);
    }
    settings.allow_rule_changes = 1;
    result = rewrite_checked("", &settings);
    if (result) {
        CHECK(strcmp(result, "[run]\nallow_rule_changes=true\n") == 0);
        free(result);
    }

    /* Text that does not parse is not rewritten. */
    CHECK(sts_settings_rewrite("[reward]\nmode=many\n", strlen("[reward]\nmode=many\n"), &settings, NULL) == NULL);
    CHECK(sts_settings_rewrite("[nowhere]\n", strlen("[nowhere]\n"), &settings, NULL) == NULL);

    /* Every steppable setting, changed at once, survives a rewrite of the shipped file. */
    sts_settings_defaults(&settings);
    for (int wau = 0; wau < 2; wau++) {
        static const char *const keys[][2] = {
            {"draft", "show_deck"}, {"draft", "card_types"}, {"starter", "enabled"}, {"reward", "mode"},
            {"reward", "who_picks"}, {"reward", "offer_pick"}, {"reward", "card_types"}, {"reward", "replacement"},
            {"reward", "deck_manipulation"},
            {"reward", "time_limit"}, {"reward", "roulette"}, {"netplay", "share_changes"},
            {"netplay", "spectator_changes"}, {"netplay", "rule_warnings"}, {"run", "allow_rule_changes"},
            {"run", "ends"}, {"run", "ends_count"}, {"run", "ends_after"},
            {"run", "deck"}, {"display", "rarity_effects"},
        };

        /* Each onto a value the screen offers, as the screen steps. */
        for (int key = 0; key < (int)(sizeof keys / sizeof keys[0]); key++) {
            CHECK(sts_settings_step(&settings, keys[key][0], keys[key][1], wau == 0 ? -1 : 1));
            while (!sts_settings_value_offered(&settings, keys[key][0], keys[key][1]))
                sts_settings_step(&settings, keys[key][0], keys[key][1], wau == 0 ? -1 : 1);
        }
        result = rewrite_checked(shipped, &settings);
        free(result);
    }
    free(shipped);
}

/* The rules a run saves: each written as section.key=value and read back, the settings that are
 * not rules left out, and the fingerprint the same afterwards. */
static void test_settings_rules_text(void) {
    sts_settings settings;
    sts_settings copy;
    char text[64];
    int line = 0;
    int count = sts_settings_rule_count();

    CHECK(count >= 8);
    CHECK(parse_ini("[draft]\nshow_deck=false\ncard_types=one_of_each\n[reward]\nwho_picks=winner\n"
                    "replacement=by_type\noffer_pick=random\n[starter]\nenabled=true\n"
                    "[run]\nallow_rule_changes=true\nends=sets\nends_count=lost\nends_after=7\n", &settings, &line)
          == STS_SETTINGS_OK);
    sts_settings_defaults(&copy);
    for (int wau = 0; wau < count; wau++) {
        CHECK(sts_settings_rule_text(&settings, wau, text, sizeof text));
        CHECK(strchr(text, '.') != NULL && strchr(text, '=') != NULL);
        CHECK(strncmp(text, "draft.show_deck=", 16) != 0 && strncmp(text, "run.allow_rule_changes=", 23) != 0);
        CHECK(sts_settings_set_rule(&copy, text) == STS_SETTINGS_OK);
    }
    CHECK(sts_settings_hash(&copy) == sts_settings_hash(&settings));
    CHECK(copy.draft_show_deck == 1 && copy.allow_rule_changes == 0);   /* left as they were */

    CHECK(!sts_settings_rule_text(&settings, count, text, sizeof text));
    CHECK(!sts_settings_rule_text(&settings, 0, text, 4));
    CHECK(sts_settings_set_rule(&copy, "draft.show_deck=true") == STS_SETTINGS_UNKNOWN_KEY);
    CHECK(sts_settings_set_rule(&copy, "run.allow_rule_changes=true") == STS_SETTINGS_UNKNOWN_KEY);
    CHECK(sts_settings_set_rule(&copy, "deck.no_such_key=1") == STS_SETTINGS_UNKNOWN_KEY);
    CHECK(sts_settings_set_rule(&copy, "no dot or equals") == STS_SETTINGS_UNKNOWN_KEY);
    CHECK(sts_settings_set_rule(&copy, "reward.who_picks=often") == STS_SETTINGS_BAD_VALUE);
    CHECK(copy.who_picks == STS_WHO_WINNER);
    /* Settings only code sets are not saved with a run. */
    CHECK(sts_settings_set_rule(&copy, "reward.random_chance=75") == STS_SETTINGS_UNKNOWN_KEY);
    CHECK(copy.run_ends == STS_RUN_ENDS_SETS && copy.run_ends_count == STS_RUN_COUNTS_LOST);
    /* As runs saved up to v0.9.2 have it. */
    CHECK(sts_settings_set_rule(&copy, "run.ends=wins") == STS_SETTINGS_OK
          && copy.run_ends == STS_RUN_ENDS_MATCHES && copy.run_ends_count == STS_RUN_COUNTS_WON);
    CHECK(sts_settings_set_rule(&copy, "run.ends_after=12") == STS_SETTINGS_OK && copy.run_ends_after == 12);
}

/* The ways to end from before ends_count: they load as the matches won or lost, keep the fingerprint they
 * had, and are written the new way when the file is. */
static void test_settings_old_run_ends(void) {
    sts_settings settings;
    sts_settings now;
    char *result;
    int line = 0;

    CHECK(parse_ini("[run]\nends=losses\nends_after=7\n", &settings, &line) == STS_SETTINGS_OK);
    CHECK(settings.run_ends == STS_RUN_ENDS_MATCHES && settings.run_ends_count == STS_RUN_COUNTS_LOST);
    CHECK(sts_settings_parse("[run]\nends=wins\n", strlen("[run]\nends=wins\n"), &now, &line) == STS_SETTINGS_OK
          && now.run_ends_count == STS_RUN_COUNTS_WON);

    settings.run_deck = 2;
    result = rewrite_checked("[run]\r\nends = losses\r\nends_after=7\r\n", &settings);
    if (result) {
        CHECK(strcmp(result, "[run]\r\nends = matches\r\nends_after=7\r\nends_count=lost\r\ndeck=2\r\n") == 0);
        free(result);
    }
    /* Changing what it stood for leaves nothing of it behind. */
    settings.run_ends = STS_RUN_ENDS_SETS;
    free(rewrite_checked("[run]\nends=losses\nends_after=7\n", &settings));
    settings.run_ends = STS_RUN_ENDS_NEVER;
    free(rewrite_checked("[run]\nends=losses\nends_after=7\n", &settings));
    settings.run_ends_count = STS_RUN_COUNTS_ALL;
    free(rewrite_checked("[run]\nends=losses\nends_after=7\n", &settings));
}

/* When a run ends: after 2 sets lost by default; what counts and its number only in the fingerprint, and the
 * number only checked, while the run ends; the number from 1 to 20. */
static void test_settings_run_ends(void) {
    static const char *const ends[] = {"endless", "matches", "sets"};
    static const char *const counts[] = {"all", "won", "lost"};
    sts_settings settings;
    sts_settings before;
    uint32_t hashes[7];
    int hash_count = 0;
    char value[16];
    int line = 0;

    sts_settings_defaults(&settings);
    CHECK(settings.run_ends == STS_RUN_ENDS_SETS && settings.run_ends_count == STS_RUN_COUNTS_LOST
          && settings.run_ends_after == 2 && settings.run_ends_after == STS_RUN_ENDS_AFTER_DEFAULT);
    CHECK(parse_ini("[run]\nends=endless\n", &settings, &line) == STS_SETTINGS_OK);
    before = settings;
    CHECK(parse_ini("[run]\nends=endless\nends_count=all\nends_after=15\n", &settings, &line) == STS_SETTINGS_OK);
    CHECK(sts_settings_hash(&settings) == sts_settings_hash(&before));
    /* Each way to end is a different rule, and so is each number. */
    for (int wau = 0; wau < 3; wau++) {
        CHECK(sts_settings_set(&settings, "run", "ends", ends[wau]) == STS_SETTINGS_OK
              && (int)settings.run_ends == wau);
        CHECK(sts_settings_get(&settings, "run", "ends", value, sizeof value) && strcmp(value, ends[wau]) == 0);
        for (int count = 0; count < (wau == 0 ? 1 : 3); count++) {
            CHECK(sts_settings_set(&settings, "run", "ends_count", counts[count]) == STS_SETTINGS_OK
                  && (int)settings.run_ends_count == count);
            hashes[hash_count] = sts_settings_hash(&settings);
            for (int earlier = 0; earlier < hash_count; earlier++)
                CHECK(hashes[earlier] != hashes[hash_count]);
            hash_count++;
        }
    }
    CHECK(parse_ini("[run]\nends=matches\nends_count=won\nends_after=16\n", &settings, &line) == STS_SETTINGS_OK);
    CHECK(settings.run_ends_count == STS_RUN_COUNTS_WON && settings.run_ends_after == 16
          && sts_settings_hash(&settings) != hashes[2]);
    CHECK(sts_settings_validate(&settings) == NULL);
    CHECK(parse_ini("[run]\nends=sets\nends_after=20\n", &settings, &line) == STS_SETTINGS_OK
          && sts_settings_validate(&settings) == NULL);
    CHECK(parse_ini("[run]\nends=matches\nends_after=21\n", &settings, &line) == STS_SETTINGS_OK);
    CHECK(sts_settings_check(&settings, NULL) == STS_PROBLEM_RUN_ENDS_AFTER
          && sts_settings_validate(&settings) != NULL);
    CHECK(parse_ini("[run]\nends=matches\nends_after=0\n", &settings, &line) == STS_SETTINGS_OK);
    CHECK(sts_settings_check(&settings, NULL) == STS_PROBLEM_RUN_ENDS_AFTER);
    /* An endless run does not use the number, so it is not checked. */
    CHECK(parse_ini("[run]\nends=endless\nends_after=0\n", &settings, &line) == STS_SETTINGS_OK
          && sts_settings_validate(&settings) == NULL);
    CHECK(parse_ini("[run]\nends_after=-1\n", &settings, &line) == STS_SETTINGS_BAD_VALUE);
    CHECK(parse_ini("[run]\nends=rounds\n", &settings, &line) == STS_SETTINGS_BAD_VALUE);
    /* The old setting is gone. */
    CHECK(parse_ini("[run]\nmatches=5\n", &settings, &line) == STS_SETTINGS_UNKNOWN_KEY);

    /* Stepping goes round both ways, within 1 to 20. */
    sts_settings_defaults(&settings);
    CHECK(sts_settings_step(&settings, "run", "ends", 1) && settings.run_ends == STS_RUN_ENDS_NEVER);
    CHECK(sts_settings_step(&settings, "run", "ends", -1) && settings.run_ends == STS_RUN_ENDS_SETS);
    settings.run_ends_after = 1;
    CHECK(sts_settings_step(&settings, "run", "ends_after", -1) && settings.run_ends_after == STS_RUN_ENDS_AFTER_MAX);
    CHECK(sts_settings_step(&settings, "run", "ends_after", 1) && settings.run_ends_after == 1);
    CHECK(sts_settings_step(&settings, "run", "ends_after", 1) && settings.run_ends_after == 2);
}

/* The set seed: blank by default, a word of plain characters, part of the fingerprint only when set,
 * only changed in the file, and saved with a run's rules. */
static void test_settings_seed(void) {
    sts_settings settings;
    sts_settings before;
    sts_settings copy;
    char text[64];
    int line = 0;

    sts_settings_defaults(&settings);
    before = settings;
    CHECK(settings.seed[0] == 0);
    CHECK(parse_ini("[run]\nseed=\n", &settings, &line) == STS_SETTINGS_OK && settings.seed[0] == 0);
    CHECK(sts_settings_hash(&settings) == sts_settings_hash(&before));
    CHECK(parse_ini("[run]\nseed=OCE-2026_a\n", &settings, &line) == STS_SETTINGS_OK);
    CHECK(strcmp(settings.seed, "OCE-2026_a") == 0 && sts_settings_validate(&settings) == NULL);
    CHECK(sts_settings_hash(&settings) != sts_settings_hash(&before));
    copy = settings;
    CHECK(parse_ini("[run]\nseed=OCE-2026_b\n", &copy, &line) == STS_SETTINGS_OK);
    CHECK(sts_settings_hash(&copy) != sts_settings_hash(&settings));
    /* Capitals and small letters differ. */
    CHECK(parse_ini("[run]\nseed=oce-2026_a\n", &copy, &line) == STS_SETTINGS_OK);
    CHECK(strcmp(copy.seed, "oce-2026_a") == 0 && sts_settings_hash(&copy) != sts_settings_hash(&settings));

    /* Spaces, other characters, and words too long are refused. */
    CHECK(parse_ini("[run]\nseed=two words\n", &copy, &line) == STS_SETTINGS_BAD_VALUE);
    CHECK(parse_ini("[run]\nseed=a.b\n", &copy, &line) == STS_SETTINGS_BAD_VALUE);
    CHECK(parse_ini("[run]\nseed=abcdefghijklmnopqrstuvwxy\n", &copy, &line) == STS_SETTINGS_BAD_VALUE);
    CHECK(parse_ini("[run]\nseed=abcdefghijklmnopqrstuvwx\n", &copy, &line) == STS_SETTINGS_OK);

    /* Left and right do not change it. */
    CHECK(!sts_settings_step(&settings, "run", "seed", 1) && strcmp(settings.seed, "OCE-2026_a") == 0);
    CHECK(sts_settings_get(&settings, "run", "seed", text, sizeof text) && strcmp(text, "OCE-2026_a") == 0);

    /* A run saves it with its rules, including no seed at all. */
    sts_settings_defaults(&copy);
    for (int wau = 0; wau < sts_settings_rule_count(); wau++) {
        CHECK(sts_settings_rule_text(&settings, wau, text, sizeof text));
        CHECK(sts_settings_set_rule(&copy, text) == STS_SETTINGS_OK);
    }
    CHECK(strcmp(copy.seed, "OCE-2026_a") == 0 && sts_settings_hash(&copy) == sts_settings_hash(&settings));
    CHECK(sts_settings_set_rule(&copy, "run.seed=") == STS_SETTINGS_OK && copy.seed[0] == 0);
}

/* The reward's time limit: off by default, in the fingerprint only when on. The setting is off or on (30
 * seconds); code may set other lengths, up to 90. */
static void test_settings_time_limit(void) {
    sts_settings settings;
    sts_settings before;
    int line = 0;

    sts_settings_defaults(&settings);
    before = settings;
    CHECK(settings.time_limit == STS_TIME_LIMIT_DEFAULT && STS_TIME_LIMIT_DEFAULT == 0);
    CHECK(parse_ini("[reward]\ntime_limit=false\n", &settings, &line) == STS_SETTINGS_OK);
    CHECK(sts_settings_hash(&settings) == sts_settings_hash(&before));
    CHECK(parse_ini("[reward]\ntime_limit=true\n", &settings, &line) == STS_SETTINGS_OK
          && settings.time_limit == STS_TIME_LIMIT_ON && STS_TIME_LIMIT_ON == 30);
    CHECK(sts_settings_hash(&settings) != sts_settings_hash(&before) && sts_settings_validate(&settings) == NULL);
    CHECK(parse_ini("[reward]\ntime_limit=30\n", &settings, &line) == STS_SETTINGS_BAD_VALUE);
    /* Code may set other lengths, up to 90. */
    settings.time_limit = 90;
    CHECK(sts_settings_validate(&settings) == NULL);
    settings.time_limit = 91;
    CHECK(sts_settings_check(&settings, NULL) == STS_PROBLEM_TIME_LIMIT && sts_settings_validate(&settings) != NULL);

    /* The screen goes between off and on, both ways. */
    sts_settings_defaults(&settings);
    CHECK(sts_settings_step(&settings, "reward", "time_limit", 1) && settings.time_limit == STS_TIME_LIMIT_ON);
    CHECK(sts_settings_step(&settings, "reward", "time_limit", 1) && settings.time_limit == 0);
    CHECK(sts_settings_step(&settings, "reward", "time_limit", -1) && settings.time_limit == STS_TIME_LIMIT_ON);
}

/* The roulette is only for show: on by default, and neither in the fingerprint nor in a run's rules. */
static void test_settings_roulette(void) {
    sts_settings settings;
    sts_settings before;
    char text[64];
    int line = 0;

    sts_settings_defaults(&settings);
    before = settings;
    CHECK(settings.reward_roulette == 1);
    CHECK(parse_ini("[reward]\nroulette=false\n", &settings, &line) == STS_SETTINGS_OK
          && settings.reward_roulette == 0);
    CHECK(sts_settings_hash(&settings) == sts_settings_hash(&before) && !sts_settings_equal(&settings, &before));
    for (int wau = 0; wau < sts_settings_rule_count(); wau++) {
        CHECK(sts_settings_rule_text(&settings, wau, text, sizeof text));
        CHECK(strncmp(text, "reward.roulette=", 16) != 0);
    }
    CHECK(sts_settings_set_rule(&settings, "reward.roulette=true") == STS_SETTINGS_UNKNOWN_KEY);
}

/* The rarity effects are only for show too: on by default, and neither in the fingerprint nor in a
 * run's rules. */
static void test_settings_rarity_effects(void) {
    sts_settings settings;
    sts_settings before;
    char text[64];
    int line = 0;

    sts_settings_defaults(&settings);
    before = settings;
    CHECK(settings.rarity_effects == 1);
    CHECK(parse_ini("[display]\nrarity_effects=false\n", &settings, &line) == STS_SETTINGS_OK
          && settings.rarity_effects == 0);
    CHECK(sts_settings_hash(&settings) == sts_settings_hash(&before) && !sts_settings_equal(&settings, &before));
    for (int wau = 0; wau < sts_settings_rule_count(); wau++) {
        CHECK(sts_settings_rule_text(&settings, wau, text, sizeof text));
        CHECK(strncmp(text, "display.", 8) != 0);
    }
    CHECK(sts_settings_set_rule(&settings, "display.rarity_effects=true") == STS_SETTINGS_UNKNOWN_KEY);
}

/* Card sounds are only for show too: on by default, and neither in the fingerprint nor in a run's rules. */
static void test_settings_card_sounds(void) {
    sts_settings settings;
    sts_settings before;
    char text[64];
    int line = 0;

    sts_settings_defaults(&settings);
    before = settings;
    CHECK(settings.card_sounds == STS_CARD_SOUNDS_USE_CARD);
    CHECK(parse_ini("[sound]\ncard_sounds=automatic\n", &settings, &line) == STS_SETTINGS_OK
          && settings.card_sounds == STS_CARD_SOUNDS_AUTOMATIC);
    CHECK(parse_ini("[sound]\ncard_sounds=off\n", &settings, &line) == STS_SETTINGS_OK
          && settings.card_sounds == STS_CARD_SOUNDS_OFF);
    CHECK(sts_settings_hash(&settings) == sts_settings_hash(&before) && !sts_settings_equal(&settings, &before));
    for (int wau = 0; wau < sts_settings_rule_count(); wau++) {
        CHECK_EACH(sts_settings_rule_text(&settings, wau, text, sizeof text));
        CHECK_EACH(strncmp(text, "sound.", 6) != 0);
    }
    CHECK_EACH_DONE();
    CHECK(sts_settings_set_rule(&settings, "sound.card_sounds=automatic") == STS_SETTINGS_UNKNOWN_KEY);
    CHECK(parse_ini("[sound]\ncard_sounds=loud\n", &settings, &line) != STS_SETTINGS_OK);

    /* So is the deck slot a run deck takes over: 1 to 4. */
    sts_settings_defaults(&settings);
    CHECK(settings.run_deck == 1);
    CHECK(parse_ini("[run]\ndeck=3\n", &settings, &line) == STS_SETTINGS_OK && settings.run_deck == 3);
    CHECK(sts_settings_hash(&settings) == sts_settings_hash(&before));
    CHECK(sts_settings_set_rule(&settings, "run.deck=2") == STS_SETTINGS_UNKNOWN_KEY);
    /* Out of range is read, then refused when checked, as other numbers are. */
    CHECK(parse_ini("[run]\ndeck=5\n", &settings, &line) == STS_SETTINGS_OK
          && sts_settings_check(&settings, NULL) == STS_PROBLEM_RUN_DECK && sts_settings_validate(&settings) != NULL);
    CHECK(parse_ini("[run]\ndeck=0\n", &settings, &line) == STS_SETTINGS_OK
          && sts_settings_check(&settings, NULL) == STS_PROBLEM_RUN_DECK);

}

/* The netplay switches only say what is shown, so none is a rule. */
static void test_settings_share_changes(void) {
    sts_settings settings;
    sts_settings before;
    char text[64];
    int line = 0;

    sts_settings_defaults(&settings);
    before = settings;
    CHECK(settings.share_changes == 1 && settings.spectator_changes == 1 && settings.rule_warnings == 0);
    CHECK(parse_ini("[netplay]\nshare_changes=false\nspectator_changes=false\nrule_warnings=true\n", &settings, &line)
          == STS_SETTINGS_OK
          && settings.share_changes == 0 && settings.spectator_changes == 0 && settings.rule_warnings == 1);
    CHECK(sts_settings_hash(&settings) == sts_settings_hash(&before) && !sts_settings_equal(&settings, &before));
    for (int wau = 0; wau < sts_settings_rule_count(); wau++) {
        CHECK_EACH(sts_settings_rule_text(&settings, wau, text, sizeof text));
        CHECK_EACH(strstr(text, "share_changes") == NULL && strstr(text, "spectator_changes") == NULL
                   && strstr(text, "rule_warnings") == NULL);
    }
    CHECK_EACH_DONE();
    CHECK(sts_settings_set_rule(&settings, "netplay.share_changes=true") == STS_SETTINGS_UNKNOWN_KEY);
    CHECK(parse_ini("[netplay]\nshare_changes=maybe\n", &settings, &line) != STS_SETTINGS_OK);
}

/* settings.ini has what the settings screen has, no more: any other setting, or a value the screen does not
 * offer, is refused. */
static void test_settings_file_matches_screen(void) {
    static const char *const screen[][2] = {
        {"draft", "show_deck"}, {"draft", "card_types"}, {"starter", "enabled"}, {"reward", "mode"},
        {"reward", "who_picks"}, {"reward", "card_types"}, {"reward", "offer_pick"}, {"reward", "replacement"},
        {"reward", "deck_manipulation"},
        {"reward", "time_limit"}, {"reward", "roulette"}, {"netplay", "share_changes"},
        {"netplay", "spectator_changes"}, {"netplay", "rule_warnings"}, {"run", "ends"},
        {"run", "ends_count"}, {"run", "ends_after"}, {"run", "seed"},
        {"run", "allow_rule_changes"}, {"run", "deck"}, {"display", "rarity_effects"},
    };
    static const char *const old_file =
        "[deck]\nsize_min=15\nsize_max=25\ncopy_limit=2\n[draft]\noffers=2\nrare_weight=50\n"
        "[reward]\nmode=add\nwho_picks=random\nrandom_chance=10\noffers=2\ncopies_min=2\ncopies_max=3\n"
        "copy_odds=even\ncard_types=mostly_spell\nrarity=false\n"
        "[sound]\ncard_sounds=off\n";
    sts_settings defaults;
    sts_settings settings;
    char *shipped = read_shipped_settings();
    int line = 0;
    int settings_in_file = 0;

    sts_settings_defaults(&defaults);
    /* The file refuses them, as it does a typo, and values the screen does not offer. */
    CHECK(sts_settings_parse(old_file, strlen(old_file), &settings, &line) == STS_SETTINGS_UNKNOWN_KEY && line == 2);
    CHECK(sts_settings_parse("[reward]\nmode=add\n", strlen("[reward]\nmode=add\n"), &settings, &line)
          == STS_SETTINGS_BAD_VALUE);
    CHECK(sts_settings_parse("[draft]\ncard_types=mostly_spell\n", strlen("[draft]\ncard_types=mostly_spell\n"),
                             &settings, &line) == STS_SETTINGS_BAD_VALUE);
    /* Other values are still checked, and typos still refused. */
    CHECK(sts_settings_parse("[reward]\nmode=often\n", strlen("[reward]\nmode=often\n"), &settings, &line)
          == STS_SETTINGS_BAD_VALUE);
    CHECK(sts_settings_parse("[reward]\ncopies=2\n", strlen("[reward]\ncopies=2\n"), &settings, &line)
          == STS_SETTINGS_UNKNOWN_KEY);
    /* Code can still set them all. */
    CHECK(parse_ini(old_file, &settings, &line) == STS_SETTINGS_OK);
    CHECK(settings.rules.copy_limit == 2 && settings.reward.mode == STS_REWARD_ADD
          && settings.card_sounds == STS_CARD_SOUNDS_OFF);

    for (int wau = 0; wau < (int)(sizeof screen / sizeof screen[0]); wau++)
        CHECK_EACH(sts_settings_in_file(screen[wau][0], screen[wau][1]));
    CHECK_EACH_DONE();
    CHECK(!sts_settings_in_file("deck", "size_min") && !sts_settings_in_file("reward", "copy_odds")
          && !sts_settings_in_file("sound", "card_sounds") && !sts_settings_in_file("reward", "random_chance"));

    /* The shipped file lists each of them once, and nothing else. */
    CHECK(shipped != NULL);
    if (!shipped)
        return;
    {
        char section[16] = "";
        char *cursor = shipped;

        while (*cursor) {
            char *end = strchr(cursor, '\n');

            if (end)
                *end = 0;
            if (cursor[0] == '[') {
                size_t count = strlen(cursor);
                if (count >= 2 && count - 2 < sizeof section) {
                    memcpy(section, cursor + 1, count - 2);
                    section[count - 2] = 0;
                }
            } else if (cursor[0] != '#') {
                char *equals = strchr(cursor, '=');

                if (equals) {
                    *equals = 0;
                    CHECK_EACH(sts_settings_in_file(section, cursor));
                    settings_in_file++;
                }
            }
            if (!end)
                break;
            cursor = end + 1;
        }
    }
    CHECK_EACH_DONE();
    CHECK(settings_in_file == (int)(sizeof screen / sizeof screen[0]));
    free(shipped);
}

static void test_settings_rarity(void) {
    sts_settings defaults;
    sts_settings settings;
    sts_settings_problem_info info;
    char text[64];
    int line = 0;

    /* Defaults: rarity on for both, with at most one rare card in the draft; each extra copy less likely in rewards. */
    sts_settings_defaults(&defaults);
    CHECK(defaults.draft.rarity == 1 && defaults.reward.rarity == 1);
    CHECK(defaults.draft.rarity_weights[STS_RARITY_COMMON] == 14
          && defaults.draft.rarity_weights[STS_RARITY_UNCOMMON] == 5
          && defaults.draft.rarity_weights[STS_RARITY_RARE] == 1 && defaults.draft_rare_max == 1);
    CHECK(defaults.reward.rarity_weights[STS_RARITY_COMMON] == 8
          && defaults.reward.rarity_weights[STS_RARITY_UNCOMMON] == 3
          && defaults.reward.rarity_weights[STS_RARITY_RARE] == 1);
    CHECK(defaults.reward.copy_odds == STS_COPY_ODDS_TAPERING);

    /* The file sets each of them; the draft has no copy odds, its copies being always 1. */
    CHECK(parse_ini("[draft]\nrarity=false\nrare_weight=5\n[reward]\ncopy_odds=falling\ncommon_weight=1\n"
                    "uncommon_weight=2\nrare_weight=3\n", &settings, &line) == STS_SETTINGS_OK);
    CHECK(settings.draft.rarity == 0 && settings.draft.rarity_weights[STS_RARITY_RARE] == 5);
    CHECK(settings.reward.copy_odds == STS_COPY_ODDS_FALLING && settings.reward.rarity_weights[STS_RARITY_COMMON] == 1
          && settings.reward.rarity_weights[STS_RARITY_UNCOMMON] == 2
          && settings.reward.rarity_weights[STS_RARITY_RARE] == 3);
    CHECK(parse_ini("[reward]\ncopy_odds=even\n", &settings, &line) == STS_SETTINGS_OK
          && settings.reward.copy_odds == STS_COPY_ODDS_EVEN);
    CHECK(parse_ini("[reward]\ncopy_odds=steep\n", &settings, &line) == STS_SETTINGS_BAD_VALUE);
    CHECK(parse_ini("[reward]\nrare_weight=-1\n", &settings, &line) == STS_SETTINGS_BAD_VALUE);
    CHECK(parse_ini("[draft]\ncopy_odds=even\n", &settings, &line) == STS_SETTINGS_UNKNOWN_KEY);
    CHECK(sts_settings_get(&defaults, "reward", "copy_odds", text, sizeof text) && strcmp(text, "tapering") == 0);
    CHECK(sts_settings_get(&defaults, "draft", "uncommon_weight", text, sizeof text) && strcmp(text, "5") == 0);

    /* With rarity on, some tier needs a weight; with it off the weights do not matter. */
    settings = defaults;
    settings.reward.rarity_weights[0] = 0;
    settings.reward.rarity_weights[1] = 0;
    settings.reward.rarity_weights[2] = 0;
    CHECK(sts_settings_check(&settings, &info) == STS_PROBLEM_REWARD_RARITY);
    CHECK(sts_settings_validate(&settings) != NULL);
    settings.reward.rarity = 0;
    CHECK(sts_settings_check(&settings, &info) == STS_PROBLEM_NONE);
    settings = defaults;
    settings.draft.rarity_weights[0] = 0;
    settings.draft.rarity_weights[1] = 0;
    settings.draft.rarity_weights[2] = 0;
    CHECK(sts_settings_check(&settings, &info) == STS_PROBLEM_DRAFT_RARITY);

    /* Each one is a rule: it changes the fingerprint, and runs save it. */
    settings = defaults;
    settings.reward.rarity_weights[STS_RARITY_RARE] = 11;
    CHECK(sts_settings_hash(&settings) != sts_settings_hash(&defaults));
    settings = defaults;
    settings.draft.rarity = 0;
    CHECK(sts_settings_hash(&settings) != sts_settings_hash(&defaults));
    settings = defaults;
    settings.reward.copy_odds = STS_COPY_ODDS_EVEN;
    CHECK(sts_settings_hash(&settings) != sts_settings_hash(&defaults));
    settings = defaults;
    settings.draft_rare_max = -1;
    CHECK(sts_settings_hash(&settings) != sts_settings_hash(&defaults));
    /* Only code sets them, so runs do not save them either. */
    int found = 0;
    for (int wau = 0; wau < sts_settings_rule_count(); wau++)
        if (sts_settings_rule_text(&defaults, wau, text, sizeof text)
            && (strstr(text, "copy_odds") || strstr(text, "_weight=") || strstr(text, ".rarity=")))
            found++;
    CHECK(found == 0);
}

void test_settings(void) {
    test_settings_defaults();
    test_settings_show_deck();
    test_settings_every_key();
    test_settings_long_lines();
    test_settings_offer_style();
    test_settings_errors();
    test_settings_validation();
    test_settings_fingerprint();
    test_settings_compatible();
    test_settings_starter();
    test_settings_one_value();
    test_settings_rewrite();
    test_settings_rules_text();
    test_settings_run_ends();
    test_settings_old_run_ends();
    test_settings_seed();
    test_settings_time_limit();
    test_settings_roulette();
    test_settings_rarity_effects();
    test_settings_card_sounds();
    test_settings_share_changes();
    test_settings_rarity();
    test_settings_file_matches_screen();
}

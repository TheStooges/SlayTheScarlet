/* Tests: Runs: draft, rewards, the save format, rule changes. */
#include "test_util.h"

/* A match ends, 2 rounds to 0 for the winner, against Marisa. */
static sts_run_status begin_reward(sts_run *run, const sts_card_db *db, const sts_settings *settings, int won,
                                   sts_reward_outcome *outcome) {
    sts_match_result result;

    memset(&result, 0, sizeof result);
    result.won = won;
    result.rounds_won = won ? 2 : 0;
    result.rounds_lost = won ? 0 : 2;
    result.opponent = 1;
    /* Different for each match, and the same for the same run, as restarts expect. */
    result.tier_roll = (uint32_t)run->matches_played * 2654435761u + (uint32_t)run->character;
    return sts_run_begin_reward(run, db, settings, &result, outcome);
}

static sts_run_status finish_draft(sts_run *run, const sts_settings *settings);
static void ready_run(sts_run *run, const sts_settings *settings, int character, uint64_t seed);
static int save_and_load(const sts_run *run, sts_run *loaded);

/* The deck's cards that count as rare in offers. */
static int rare_cards(const sts_run *run) {
    int count = 0;

    for (int wau = 0; wau < run->deck.count; wau++)
        count += sts_card_tier(sts_card_db_find(&g_db, run->character, run->deck.ids[wau])) == STS_RARITY_RARE;
    return count;
}

/* A draft brings in at most draft_rare_max rare cards. */
static void test_draft_rare_limit(void) {
    static sts_run run;
    sts_settings settings;
    int line = 0;

    /* Rare nearly always, so the limit is what stops it. Uncommon is left once it does. */
    CHECK(parse_ini("[draft]\ncommon_weight=0\nuncommon_weight=1\nrare_weight=1000\n", &settings, &line)
          == STS_SETTINGS_OK);
    for (int character = 0; character < STS_NUM_CHARACTERS; character++) {
        CHECK_EACH(sts_run_start(&run, &g_db, &settings, character, 3) == STS_RUN_OK);
        CHECK_EACH(finish_draft(&run, &settings) == STS_RUN_OK && run.phase == STS_PHASE_READY);
        CHECK_EACH(rare_cards(&run) == 1);
    }
    CHECK_EACH_DONE();

    /* The starter has no rare cards (its Spiritual Strike Talismans and Divine Raiments count as
     * uncommon), so the draft with it still brings in one. */
    settings.starter_enabled = 1;
    CHECK(sts_run_start(&run, &g_db, &settings, 6, 3) == STS_RUN_OK);
    CHECK(rare_cards(&run) == 0);
    CHECK(finish_draft(&run, &settings) == STS_RUN_OK && rare_cards(&run) == 1);

    /* Without a limit, every pick can be rare. */
    settings.starter_enabled = 0;
    settings.draft_rare_max = -1;
    CHECK(sts_run_start(&run, &g_db, &settings, 6, 3) == STS_RUN_OK);
    CHECK(finish_draft(&run, &settings) == STS_RUN_OK && rare_cards(&run) > 10);
}

/* The sum of the reward's tier weights, which a tier roll is taken modulo. */
static uint32_t weights_total(const sts_offer_settings *offer_settings) {
    uint32_t total = 0;

    for (int wau = 0; wau < STS_TIER_COUNT; wau++)
        total += (uint32_t)offer_settings->rarity_weights[wau];
    return total;
}

/* The tier a roll below weights_total gives: each tier takes as many rolls as its weight, in order. */
static int expected_tier(const sts_offer_settings *offer_settings, uint32_t roll) {
    for (int wau = 0; wau < STS_TIER_COUNT; wau++) {
        if (roll < (uint32_t)offer_settings->rarity_weights[wau])
            return wau;
        roll -= (uint32_t)offer_settings->rarity_weights[wau];
    }
    return -1;
}

/* A match's tier roll decides the rarity of the reward, for the players of that match alike, and an
 * owed reward keeps its own. */
static void test_reward_tier_roll(void) {
    static sts_run first;
    static sts_run second;
    static sts_run loaded;
    sts_settings settings;
    sts_match_result result;
    sts_reward_outcome out;

    sts_settings_defaults(&settings);
    uint32_t total = weights_total(&settings.reward);
    memset(&result, 0, sizeof result);
    result.won = 1;
    result.rounds_won = 2;
    for (uint32_t roll = 0; roll < total; roll++) {
        int expected = expected_tier(&settings.reward, roll);

        ready_run(&first, &settings, 0, 11);
        ready_run(&second, &settings, 16, 12);
        result.tier_roll = roll + total * 1000;   /* only the remainder counts */
        CHECK_EACH(sts_run_begin_reward(&first, &g_db, &settings, &result, &out) == STS_RUN_OK);
        CHECK_EACH(sts_run_begin_reward(&second, &g_db, &settings, &result, &out) == STS_RUN_OK);
        for (int wau = 0; wau < first.offer_count; wau++)
            CHECK_EACH(sts_card_tier(sts_card_db_find(&g_db, 0, first.offers[wau].id)) == expected);
        for (int wau = 0; wau < second.offer_count; wau++)
            CHECK_EACH(sts_card_tier(sts_card_db_find(&g_db, 16, second.offers[wau].id)) == expected);
    }
    CHECK_EACH_DONE();

    /* A match played while offers wait keeps its roll, through a save, for when its reward comes. */
    ready_run(&first, &settings, 0, 11);
    result.tier_roll = 0;   /* common */
    CHECK(sts_run_begin_reward(&first, &g_db, &settings, &result, &out) == STS_RUN_OK && out == STS_REWARD_OFFERS);
    result.tier_roll = total - 1;   /* rare */
    CHECK(sts_run_begin_reward(&first, &g_db, &settings, &result, &out) == STS_RUN_OK && first.owed_count == 1);
    CHECK(save_and_load(&first, &loaded) && loaded.owed_roll[0] == total - 1);
    {
        uint16_t leaving[4];
        sts_replace_choice choice;

        choice.remove_count = 0;
        for (int wau = 0; wau < loaded.deck.count && choice.remove_count < loaded.offers[0].copies; wau++)
            if (loaded.deck.ids[wau] != loaded.offers[0].id)
                leaving[choice.remove_count++] = loaded.deck.ids[wau];
        choice.remove_ids = leaving;
        choice.type = 0;
        CHECK(sts_run_reward_pick(&loaded, &g_db, &settings, 0, &choice) == STS_RUN_OK);
    }
    CHECK(loaded.phase == STS_PHASE_REWARD && loaded.offer_count > 0);
    for (int wau = 0; wau < loaded.offer_count; wau++)
        CHECK(sts_card_tier(sts_card_db_find(&g_db, 0, loaded.offers[wau].id)) == STS_RARITY_RARE);

    /* The roll from a match's seed is fixed, and differs between seeds. */
    CHECK(sts_match_tier_roll(1234) == sts_match_tier_roll(1234));
    CHECK(sts_match_tier_roll(1234) != sts_match_tier_roll(1235));
}

/* Finishes a draft by always taking the first offer. */
static sts_run_status finish_draft(sts_run *run, const sts_settings *settings) {
    sts_run_status status = STS_RUN_OK;
    while (status == STS_RUN_OK && run->phase == STS_PHASE_DRAFT)
        status = sts_run_draft_pick(run, &g_db, settings, 0);
    return status;
}

/* A draft with the starter on begins from the starter cards, and the picks fill the rest. */
static void test_run_starter(void) {
    static sts_run run;
    sts_settings settings;
    int line = 0;

    CHECK(parse_ini("[starter]\nenabled=true\n", &settings, &line) == STS_SETTINGS_OK);
    CHECK(sts_run_check_starters(&g_db, &settings) == NULL);
    for (int seed = 0; seed < 10; seed++) {
        for (int character = 0; character < STS_NUM_CHARACTERS; character++) {
            sts_deck starter;

            sts_settings_starter(&settings, character, &starter);
            CHECK_EACH(sts_run_start(&run, &g_db, &settings, character, (uint64_t)seed) == STS_RUN_OK);
            CHECK_EACH(run.phase == STS_PHASE_DRAFT && decks_equal(&run.deck, &starter) && run.offer_count == 3);
            CHECK_EACH(sts_run_validate(&run, &g_db, &settings) == STS_RUN_OK);
            CHECK_EACH(finish_draft(&run, &settings) == STS_RUN_OK);
            CHECK_EACH(run.phase == STS_PHASE_READY && run.picks_done == 12);
            CHECK_EACH(run.picks_done == sts_settings_draft_length(&settings, character));
            CHECK_EACH(sts_deck_validate(&run.deck, &settings.rules, NULL) == STS_DECK_OK);
            for (int wau = 0; wau < starter.count; wau++)
                CHECK_EACH(sts_deck_count_of(&run.deck, starter.ids[wau])
                           >= sts_deck_count_of(&starter, starter.ids[wau]));
        }
    }
    CHECK_EACH_DONE();

    /* A card the character cannot use (no one has a card 299) is caught before any run starts,
     * and only that character's run is refused. */
    sts_settings_defaults(&settings);
    settings.starter_enabled = 1;
    settings.starter[1].ids[0] = 299;
    CHECK(sts_settings_validate(&settings) == NULL);
    CHECK(sts_run_check_starters(&g_db, &settings) != NULL);
    CHECK(sts_run_start(&run, &g_db, &settings, 1, 1) == STS_RUN_BAD_STARTER);
    CHECK(sts_run_start(&run, &g_db, &settings, 0, 1) == STS_RUN_OK);
}

void test_run_draft(void) {
    static sts_run run;
    static sts_run run2;
    sts_settings settings;
    int line = 0;

    sts_settings_defaults(&settings);

    CHECK(sts_run_start(&run, &g_db, &settings, -1, 1) == STS_RUN_BAD_ARGUMENT);
    CHECK(sts_run_start(&run, &g_db, &settings, STS_NUM_CHARACTERS, 1) == STS_RUN_BAD_ARGUMENT);

    /* A default draft: 20 picks of 3 offers, ending legal and READY, for everyone. */
    for (int seed = 0; seed < 20; seed++) {
        for (int character = 0; character < STS_NUM_CHARACTERS; character++) {
            int pick = 0;
            CHECK_EACH(sts_run_start(&run, &g_db, &settings, character, (uint64_t)seed) == STS_RUN_OK);
            CHECK_EACH(run.phase == STS_PHASE_DRAFT && run.deck.count == 0);
            while (run.phase == STS_PHASE_DRAFT) {
                CHECK_EACH(run.offer_count == 3);
                CHECK_EACH(run.deck.count == pick);
                CHECK_EACH(sts_run_draft_pick(&run, &g_db, &settings, pick % 3) == STS_RUN_OK);
                pick++;
            }
            CHECK_EACH(pick == 20 && run.phase == STS_PHASE_READY && run.offer_count == 0);
            CHECK_EACH(run.picks_done == 20);
            CHECK_EACH(sts_deck_validate(&run.deck, &settings.rules, NULL) == STS_DECK_OK);
            CHECK_EACH(sts_deck_cards_legal(&g_db, character, &run.deck, NULL));
        }
    }
    CHECK_EACH_DONE();

    /* Refused actions change nothing. */
    CHECK(sts_run_start(&run, &g_db, &settings, 0, 1) == STS_RUN_OK);
    run2 = run;
    CHECK(sts_run_draft_pick(&run, &g_db, &settings, 3) == STS_RUN_BAD_INDEX);
    CHECK(sts_run_draft_pick(&run, &g_db, &settings, -1) == STS_RUN_BAD_INDEX);
    CHECK(run.picks_done == run2.picks_done && decks_equal(&run.deck, &run2.deck));
    CHECK(finish_draft(&run, &settings) == STS_RUN_OK);
    CHECK(sts_run_draft_pick(&run, &g_db, &settings, 0) == STS_RUN_WRONG_PHASE);

    /* The same seed gives the same draft. */
    CHECK(sts_run_start(&run, &g_db, &settings, 5, 1234) == STS_RUN_OK);
    CHECK(sts_run_start(&run2, &g_db, &settings, 5, 1234) == STS_RUN_OK);
    CHECK(finish_draft(&run, &settings) == STS_RUN_OK && finish_draft(&run2, &settings) == STS_RUN_OK);
    CHECK(decks_equal(&run.deck, &run2.deck));

    /* Other legal draft rules also always land on a legal deck, ending early when full. */
    {
        static const char *const inis[] = {
            "[draft]\noffers=8\n",
            "[draft]\noffers=1\n",
            "[draft]\ncard_types=mostly_spell\n",
            "[draft]\ncard_types=random\n",
            "[draft]\ncard_types=one_of_each\n",
            "[deck]\nsize_min=10\nsize_max=40\n",
            "[deck]\nsize_min=30\nsize_max=30\n",
            "[deck]\ncopy_limit=1\n[draft]\ncard_types=mostly_skill\n[reward]\ncopies_max=1\n",
        };
        for (size_t wau = 0; wau < sizeof inis / sizeof inis[0]; wau++) {
            CHECK(parse_ini(inis[wau], &settings, &line) == STS_SETTINGS_OK);
            CHECK(sts_settings_validate(&settings) == NULL);
            for (int character = 0; character < STS_NUM_CHARACTERS; character++) {
                for (int seed = 0; seed < 5; seed++) {
                    CHECK_EACH(sts_run_start(&run, &g_db, &settings, character, (uint64_t)seed) == STS_RUN_OK);
                    sts_run_status status = finish_draft(&run, &settings);
                    CHECK_EACH(status == STS_RUN_OK);
                    CHECK_EACH(sts_deck_validate(&run.deck, &settings.rules, NULL) == STS_DECK_OK);
                }
            }
            CHECK_EACH_DONE();
        }
    }

    /* A pool too small for the deck reports stuck instead of faking a legal deck:
     * 1 copy each of Komachi's 9 spells cannot reach 20 cards. Rarity off, so rare ones count too. */
    CHECK(parse_ini("[deck]\ncopy_limit=1\n[draft]\nrarity=false\n", &settings, &line) == STS_SETTINGS_OK);
    settings.draft.type_mask = STS_TYPE_BIT(STS_CARD_SPELL);   /* not a setting; only code can do this */
    CHECK(sts_run_start(&run, &g_db, &settings, 12, 1) == STS_RUN_OK);
    CHECK(finish_draft(&run, &settings) == STS_RUN_STUCK);
    CHECK(run.phase == STS_PHASE_DRAFT && run.offer_count == 0 && run.deck.count == 9);

    test_run_starter();
    test_draft_rare_limit();
}

/* Starts a finished draft under the given rules. */
static void ready_run(sts_run *run, const sts_settings *settings, int character, uint64_t seed) {
    CHECK(sts_run_start(run, &g_db, settings, character, seed) == STS_RUN_OK);
    CHECK(finish_draft(run, settings) == STS_RUN_OK);
    CHECK(run->phase == STS_PHASE_READY);
}

/* replace + choose: the default. Refused choices keep the offers on screen. */
static void test_rewards_replace_choose(void) {
    static sts_run run;
    static sts_run before;
    sts_settings settings;
    sts_reward_outcome out;
    sts_replace_choice choice;
    uint16_t remove[4];

    sts_settings_defaults(&settings);
    ready_run(&run, &settings, 0, 7);
    CHECK(sts_run_reward_pick(&run, &g_db, &settings, 0, NULL) == STS_RUN_WRONG_PHASE);
    CHECK(begin_reward(&run, &g_db, &settings, 1, &out) == STS_RUN_OK);
    CHECK(out == STS_REWARD_OFFERS && run.phase == STS_PHASE_REWARD && run.offer_count == 3);
    CHECK(run.matches_played == 1);
    CHECK(sts_run_draft_pick(&run, &g_db, &settings, 0) == STS_RUN_WRONG_PHASE);

    before = run;
    CHECK(sts_run_reward_pick(&run, &g_db, &settings, 3, NULL) == STS_RUN_BAD_INDEX);
    CHECK(sts_run_reward_pick(&run, &g_db, &settings, 0, NULL) == STS_RUN_BAD_CHOICE);
    choice.remove_ids = remove;
    choice.remove_count = 1;
    choice.type = 0;
    remove[0] = 999;
    CHECK(sts_run_reward_pick(&run, &g_db, &settings, 0, &choice) == STS_RUN_BAD_CHOICE);
    CHECK(run.phase == STS_PHASE_REWARD && run.offer_count == 3 && decks_equal(&run.deck, &before.deck));

    {
        uint16_t taken = run.offers[1].id;
        int had = sts_deck_count_of(&run.deck, taken);

        /* Any cards but the one coming in, as many as its copies. */
        choice.remove_count = 0;
        for (int wau = 0; wau < run.deck.count && choice.remove_count < run.offers[1].copies; wau++)
            if (run.deck.ids[wau] != taken)
                remove[choice.remove_count++] = run.deck.ids[wau];
        CHECK(sts_run_reward_pick(&run, &g_db, &settings, 1, &choice) == STS_RUN_OK);
        CHECK(run.phase == STS_PHASE_READY && run.offer_count == 0 && run.deck.count == 20);
        CHECK(sts_deck_count_of(&run.deck, taken) >= had);
    }
    CHECK(sts_deck_validate(&run.deck, &settings.rules, NULL) == STS_DECK_OK);
}

/* who_picks: a left-out player keeps the deck and stays READY; the count still rises. */
static void test_rewards_who_picks(void) {
    static sts_run run;
    static sts_run before;
    sts_settings settings;
    sts_reward_outcome out;
    static const struct { sts_who_picks who; int won; int offers; } cases[] = {
        {STS_WHO_BOTH, 1, 1}, {STS_WHO_BOTH, 0, 1},
        {STS_WHO_WINNER, 1, 1}, {STS_WHO_WINNER, 0, 0},
        {STS_WHO_LOSER, 1, 0}, {STS_WHO_LOSER, 0, 1},
    };
    for (size_t k = 0; k < sizeof cases / sizeof cases[0]; k++) {
        sts_settings_defaults(&settings);
        settings.who_picks = cases[k].who;
        ready_run(&run, &settings, 3, 11);
        before = run;
        CHECK(begin_reward(&run, &g_db, &settings, cases[k].won, &out) == STS_RUN_OK);
        CHECK(out == (cases[k].offers ? STS_REWARD_OFFERS : STS_REWARD_NONE));
        CHECK(run.phase == (cases[k].offers ? STS_PHASE_REWARD : STS_PHASE_READY));
        CHECK(decks_equal(&run.deck, &before.deck));
        CHECK(run.matches_played == 1);
    }
}

/* offer_pick and replacement both random: the deck changes by itself, win or lose. */
static void test_rewards_automatic(void) {
    static sts_run run;
    static sts_run before;
    sts_settings settings;
    sts_reward_outcome out;

    sts_settings_defaults(&settings);
    settings.offer_pick = STS_OFFER_PICK_RANDOM;
    settings.reward.replace = STS_REPLACE_RANDOM;
    for (int wau = 0; wau < 2; wau++) {
        int changed = 0;
        ready_run(&run, &settings, 9, 21);
        for (int j = 0; j < 100; j++) {
            before = run;
            CHECK_EACH(begin_reward(&run, &g_db, &settings, wau, &out) == STS_RUN_OK);
            CHECK_EACH(out == STS_REWARD_AUTO && run.phase == STS_PHASE_READY && run.offer_count == 0);
            CHECK_EACH(sts_deck_validate(&run.deck, &settings.rules, NULL) == STS_DECK_OK);
            if (!decks_equal(&run.deck, &before.deck)) changed++;
        }
        CHECK_EACH(changed > 50);
    }
    CHECK_EACH_DONE();
}

/* Random removal has no by_type limit on copies: no type here has 3 cards, but the deck can still
 * give up 3. */
static void test_rewards_automatic_ignores_types(void) {
    static sts_run run;
    sts_settings settings;
    sts_reward_outcome out;

    sts_settings_defaults(&settings);
    settings.rules.deck_min = 6;
    settings.rules.deck_max = 6;
    settings.offer_pick = STS_OFFER_PICK_RANDOM;
    settings.reward.replace = STS_REPLACE_RANDOM;
    settings.reward.copies_min = 3;
    settings.reward.copies_max = 3;
    memset(&run, 0, sizeof run);
    run.phase = STS_PHASE_READY;
    sts_rng_seed(&run.rng, 1, 1);
    sts_deck_clear(&run.deck);
    add_copies(&run.deck, 0, 2);
    add_copies(&run.deck, 100, 2);
    add_copies(&run.deck, 200, 2);
    CHECK(begin_reward(&run, &g_db, &settings, 1, &out) == STS_RUN_OK && out == STS_REWARD_AUTO);
    CHECK(run.deck.count == 6);
}

/* offer_pick random with the player choosing what leaves: one card waits, saved, so a restart
 * cannot change it, and the player still decides what goes. */
static void test_rewards_offer_pick(void) {
    static sts_run run;
    static sts_run loaded;
    static char text[8192];
    sts_settings settings;
    sts_reward_outcome out;
    sts_replace_choice choice;
    uint16_t leaving[4];

    sts_settings_defaults(&settings);
    settings.offer_pick = STS_OFFER_PICK_RANDOM;
    ready_run(&run, &settings, 5, 95);
    CHECK(begin_reward(&run, &g_db, &settings, 1, &out) == STS_RUN_OK && out == STS_REWARD_OFFERS);
    CHECK(run.phase == STS_PHASE_REWARD && run.offer_count == 1);
    size_t count = sts_run_serialize(&run, text, sizeof text);
    CHECK(count > 0 && sts_run_parse(text, count, &loaded) == STS_RUN_OK);
    CHECK(loaded.offer_count == 1 && loaded.offers[0].id == run.offers[0].id);

    /* Any cards but the one coming in, as many as its copies. */
    choice.remove_count = 0;
    for (int wau = 0; wau < run.deck.count && choice.remove_count < run.offers[0].copies; wau++)
        if (run.deck.ids[wau] != run.offers[0].id)
            leaving[choice.remove_count++] = run.deck.ids[wau];
    choice.remove_ids = leaving;
    choice.type = 0;
    CHECK(sts_run_reward_pick(&run, &g_db, &settings, 0, &choice) == STS_RUN_OK);
    CHECK(run.phase == STS_PHASE_READY && run.deck.count == 20);
    CHECK(sts_deck_count_of(&run.deck, loaded.offers[0].id) > sts_deck_count_of(&loaded.deck, loaded.offers[0].id));

    /* It goes with when an offer comes: no offer after a win under loser. */
    settings.who_picks = STS_WHO_LOSER;
    ready_run(&run, &settings, 5, 96);
    CHECK(begin_reward(&run, &g_db, &settings, 1, &out) == STS_RUN_OK && out == STS_REWARD_NONE);
    CHECK(begin_reward(&run, &g_db, &settings, 0, &out) == STS_RUN_OK && out == STS_REWARD_OFFERS);
    CHECK(run.offer_count == 1);

    /* The default still shows them all. */
    sts_settings_defaults(&settings);
    ready_run(&run, &settings, 5, 97);
    CHECK(begin_reward(&run, &g_db, &settings, 1, &out) == STS_RUN_OK && run.offer_count == 3);
}

/* skip: no offers for anyone, with or without a picker. */
static void test_rewards_skip(void) {
    static sts_run run;
    static sts_run before;
    sts_settings settings;
    sts_reward_outcome out;

    sts_settings_defaults(&settings);
    settings.reward.mode = STS_REWARD_SKIP;
    settings.offer_pick = STS_OFFER_PICK_RANDOM;
    ready_run(&run, &settings, 0, 3);
    before = run;
    CHECK(begin_reward(&run, &g_db, &settings, 1, &out) == STS_RUN_OK && out == STS_REWARD_NONE);
    CHECK(decks_equal(&run.deck, &before.deck));

    sts_settings_defaults(&settings);
    settings.reward.mode = STS_REWARD_SKIP;
    ready_run(&run, &settings, 0, 3);
    before = run;
    CHECK(begin_reward(&run, &g_db, &settings, 1, &out) == STS_RUN_OK && out == STS_REWARD_NONE);
    CHECK(decks_equal(&run.deck, &before.deck) && run.phase == STS_PHASE_READY);
}

/* replace + by_type: the player's type is honoured; an unavailable one is refused. */
static void test_rewards_by_type(void) {
    static sts_run run;
    sts_settings settings;
    sts_reward_outcome out;
    sts_replace_choice choice;

    sts_settings_defaults(&settings);
    settings.reward.copies_max = 1;   /* one card in and one out per reward */
    settings.reward.replace = STS_REPLACE_BY_TYPE;
    ready_run(&run, &settings, 2, 31);
    for (int j = 0; j < 50; j++) {
        int types_before[3];
        CHECK_EACH(begin_reward(&run, &g_db, &settings, 1, &out) == STS_RUN_OK && out == STS_REWARD_OFFERS);
        for (int type = 0; type < 3; type++)
            types_before[type] = count_type_in_deck(&run.deck, run.character, type);
        choice.remove_ids = NULL;
        choice.remove_count = 0;
        choice.type = 99;
        CHECK_EACH(sts_run_reward_pick(&run, &g_db, &settings, 0, &choice) == STS_RUN_BAD_CHOICE);
        /* The biggest type always has a card to give up. */
        choice.type = 0;
        for (int type = 1; type < 3; type++)
            if (types_before[type] > types_before[choice.type]) choice.type = type;
        {
            int types_after[3];
            int offered_type = run.offers[0].type;
            CHECK_EACH(sts_run_reward_pick(&run, &g_db, &settings, 0, &choice) == STS_RUN_OK);
            for (int type = 0; type < 3; type++)
                types_after[type] = count_type_in_deck(&run.deck, run.character, type);
            CHECK_EACH(types_after[offered_type] >= types_before[offered_type] - (offered_type == choice.type ? 1 : 0));
            if (offered_type != choice.type)
                CHECK_EACH(types_after[choice.type] == types_before[choice.type] - 1);
            else
                CHECK_EACH(types_after[choice.type] == types_before[choice.type]);
        }
        CHECK_EACH(run.deck.count == 20);
    }
    CHECK_EACH_DONE();
}

/* replace + random needs no choice from the player. */
static void test_rewards_random(void) {
    static sts_run run;
    sts_settings settings;
    sts_reward_outcome out;

    sts_settings_defaults(&settings);
    settings.reward.replace = STS_REPLACE_RANDOM;
    ready_run(&run, &settings, 2, 32);
    for (int j = 0; j < 50; j++) {
        CHECK_EACH(begin_reward(&run, &g_db, &settings, 0, &out) == STS_RUN_OK && out == STS_REWARD_OFFERS);
        CHECK_EACH(sts_run_reward_pick(&run, &g_db, &settings, j % 3, NULL) == STS_RUN_OK);
        CHECK_EACH(run.deck.count == 20 && sts_deck_validate(&run.deck, &settings.rules, NULL) == STS_DECK_OK);
    }
    CHECK_EACH_DONE();
}

/* A match finished while offers wait (a reconnect after a disconnect during an offer) is owed:
 * the offers on screen stay, and taking one starts the owed reward. */
static void test_rewards_owed(void) {
    static sts_run run;
    static sts_run before;
    static sts_run drafting;
    sts_settings settings;
    sts_reward_outcome out;

    sts_settings_defaults(&settings);
    settings.reward.replace = STS_REPLACE_RANDOM;
    ready_run(&run, &settings, 5, 77);
    CHECK(begin_reward(&run, &g_db, &settings, 1, &out) == STS_RUN_OK && out == STS_REWARD_OFFERS);
    before = run;
    CHECK(begin_reward(&run, &g_db, &settings, 0, &out) == STS_RUN_OK && out == STS_REWARD_OFFERS);
    CHECK(run.owed_count == 1 && run.owed_won[0] == 0 && run.matches_played == 2);
    CHECK(run.offer_count == before.offer_count && run.offers[0].id == before.offers[0].id);
    CHECK(sts_run_validate(&run, &g_db, &settings) == STS_RUN_OK);

    /* Taking an offer brings up the owed match's offers at once. */
    CHECK(sts_run_reward_pick(&run, &g_db, &settings, 0, NULL) == STS_RUN_OK);
    CHECK(run.phase == STS_PHASE_REWARD && run.offer_count == 3 && run.owed_count == 0);
    CHECK(sts_run_reward_pick(&run, &g_db, &settings, 0, NULL) == STS_RUN_OK);
    CHECK(run.phase == STS_PHASE_READY && run.owed_count == 0 && run.matches_played == 2);

    /* Owed matches that give no offer (a loss under winner) are passed over. */
    settings.who_picks = STS_WHO_WINNER;
    ready_run(&run, &settings, 5, 78);
    CHECK(begin_reward(&run, &g_db, &settings, 1, &out) == STS_RUN_OK && out == STS_REWARD_OFFERS);
    CHECK(begin_reward(&run, &g_db, &settings, 0, &out) == STS_RUN_OK && out == STS_REWARD_OFFERS);
    CHECK(begin_reward(&run, &g_db, &settings, 1, &out) == STS_RUN_OK && out == STS_REWARD_OFFERS);
    CHECK(run.owed_count == 2 && run.matches_played == 3);
    CHECK(sts_run_reward_pick(&run, &g_db, &settings, 1, NULL) == STS_RUN_OK);
    CHECK(run.phase == STS_PHASE_REWARD && run.owed_count == 0);
    CHECK(sts_run_reward_pick(&run, &g_db, &settings, 1, NULL) == STS_RUN_OK);
    CHECK(run.phase == STS_PHASE_READY);
    settings.who_picks = STS_WHO_LOSER;
    ready_run(&run, &settings, 5, 79);
    CHECK(begin_reward(&run, &g_db, &settings, 0, &out) == STS_RUN_OK && out == STS_REWARD_OFFERS);
    CHECK(begin_reward(&run, &g_db, &settings, 1, &out) == STS_RUN_OK && out == STS_REWARD_OFFERS);
    CHECK(sts_run_reward_pick(&run, &g_db, &settings, 0, NULL) == STS_RUN_OK);
    CHECK(run.phase == STS_PHASE_READY && run.owed_count == 0 && run.offer_count == 0);

    /* The queue has a limit, and a full one refuses without changing anything. */
    settings.who_picks = STS_WHO_BOTH;
    ready_run(&run, &settings, 5, 80);
    CHECK(begin_reward(&run, &g_db, &settings, 1, &out) == STS_RUN_OK);
    for (int wau = 0; wau < STS_RUN_OWED_MAX; wau++)
        CHECK(begin_reward(&run, &g_db, &settings, wau % 2, &out) == STS_RUN_OK);
    before = run;
    CHECK(begin_reward(&run, &g_db, &settings, 1, &out) == STS_RUN_WRONG_PHASE && out == STS_REWARD_NONE);
    CHECK(run.owed_count == STS_RUN_OWED_MAX && run.matches_played == before.matches_played);
    for (int wau = 0; wau <= STS_RUN_OWED_MAX; wau++)
        CHECK(sts_run_reward_pick(&run, &g_db, &settings, 2, NULL) == STS_RUN_OK);
    CHECK(run.phase == STS_PHASE_READY && run.owed_count == 0);
    CHECK(run.deck.count == 20 && sts_deck_validate(&run.deck, &settings.rules, NULL) == STS_DECK_OK);

    /* Nothing is owed during a draft. */
    CHECK(sts_run_start(&drafting, &g_db, &settings, 5, 81) == STS_RUN_OK);
    CHECK(begin_reward(&drafting, &g_db, &settings, 1, &out) == STS_RUN_WRONG_PHASE && drafting.owed_count == 0);
}

/* who_picks random: about half of all matches give an offer, whatever the result, and with none the
 * deck stays as it was. The same seed gives the same outcomes, as the coin is the run's saved RNG. */
static void test_rewards_at_random(void) {
    static sts_run run;
    static sts_run again;
    sts_settings settings;
    sts_reward_outcome out;
    sts_reward_outcome out_again;
    int offers[2] = {0, 0};
    int none[2] = {0, 0};

    sts_settings_defaults(&settings);
    settings.who_picks = STS_WHO_RANDOM;
    settings.reward.replace = STS_REPLACE_RANDOM;
    ready_run(&run, &settings, 5, 90);
    ready_run(&again, &settings, 5, 90);
    for (int wau = 0; wau < 400; wau++) {
        int won = wau % 2;
        sts_deck before = run.deck;

        CHECK_EACH(begin_reward(&run, &g_db, &settings, won, &out) == STS_RUN_OK);
        CHECK_EACH(begin_reward(&again, &g_db, &settings, won, &out_again) == STS_RUN_OK);
        CHECK_EACH(out == out_again);
        if (out == STS_REWARD_OFFERS) {
            offers[won]++;
            CHECK_EACH(run.phase == STS_PHASE_REWARD);
            CHECK_EACH(sts_run_reward_pick(&run, &g_db, &settings, 0, NULL) == STS_RUN_OK);
            CHECK_EACH(sts_run_reward_pick(&again, &g_db, &settings, 0, NULL) == STS_RUN_OK);
        } else {
            none[won]++;
            CHECK_EACH(out == STS_REWARD_NONE && run.phase == STS_PHASE_READY && decks_equal(&run.deck, &before));
        }
        CHECK_EACH(decks_equal(&run.deck, &again.deck));
    }
    CHECK_EACH_DONE();
    CHECK(run.matches_played == 400);
    for (int wau = 0; wau < 2; wau++)
        CHECK(offers[wau] > 60 && none[wau] > 60);

    /* The chance is a setting: never at 0, always at 100, and about a quarter of the time at 25. */
    settings.random_chance = 0;
    ready_run(&run, &settings, 5, 91);
    for (int wau = 0; wau < 50; wau++) {
        CHECK_EACH(begin_reward(&run, &g_db, &settings, wau % 2, &out) == STS_RUN_OK && out == STS_REWARD_NONE);
    }
    CHECK_EACH_DONE();
    settings.random_chance = 100;
    ready_run(&run, &settings, 5, 92);
    for (int wau = 0; wau < 50; wau++) {
        CHECK_EACH(begin_reward(&run, &g_db, &settings, wau % 2, &out) == STS_RUN_OK && out == STS_REWARD_OFFERS);
        CHECK_EACH(sts_run_reward_pick(&run, &g_db, &settings, 0, NULL) == STS_RUN_OK);
    }
    CHECK_EACH_DONE();
    settings.random_chance = 25;
    ready_run(&run, &settings, 5, 93);
    offers[0] = 0;
    for (int wau = 0; wau < 400; wau++) {
        CHECK_EACH(begin_reward(&run, &g_db, &settings, wau % 2, &out) == STS_RUN_OK);
        if (out == STS_REWARD_OFFERS) {
            offers[0]++;
            CHECK_EACH(sts_run_reward_pick(&run, &g_db, &settings, 0, NULL) == STS_RUN_OK);
        }
    }
    CHECK_EACH_DONE();
    CHECK(offers[0] > 60 && offers[0] < 140);
}

/* add and remove walk the deck to its bounds and then stop offering. */
static void test_rewards_add_and_remove(void) {
    static sts_run run;
    sts_settings settings;
    sts_reward_outcome out;
    int line = 0;

    CHECK(parse_ini("[deck]\nsize_min=20\nsize_max=23\n[reward]\nmode=add\ncopies_max=1\n", &settings, &line)
          == STS_SETTINGS_OK);
    CHECK(sts_settings_validate(&settings) == NULL);
    ready_run(&run, &settings, 4, 41);
    for (int j = 0; j < 3; j++) {
        CHECK(begin_reward(&run, &g_db, &settings, 1, &out) == STS_RUN_OK && out == STS_REWARD_OFFERS);
        CHECK(sts_run_reward_pick(&run, &g_db, &settings, 0, NULL) == STS_RUN_OK);
        CHECK(run.deck.count == 21 + j);
    }
    CHECK(begin_reward(&run, &g_db, &settings, 1, &out) == STS_RUN_OK && out == STS_REWARD_NONE);
    CHECK(run.phase == STS_PHASE_READY && run.deck.count == 23);

    /* The draft stops at the smallest deck, so add grows it to the largest first. */
    CHECK(parse_ini("[deck]\nsize_min=18\nsize_max=20\n[reward]\nmode=add\ncopies_max=1\n", &settings, &line)
          == STS_SETTINGS_OK);
    CHECK(sts_settings_validate(&settings) == NULL);
    ready_run(&run, &settings, 4, 42);
    CHECK(run.deck.count == 18);
    for (int j = 0; j < 2; j++) {
        CHECK(begin_reward(&run, &g_db, &settings, 1, &out) == STS_RUN_OK && out == STS_REWARD_OFFERS);
        CHECK(sts_run_reward_pick(&run, &g_db, &settings, 0, NULL) == STS_RUN_OK);
    }
    CHECK(run.deck.count == 20);
    settings.reward.mode = STS_REWARD_REMOVE;
    CHECK(sts_settings_validate(&settings) == NULL);
    for (int j = 0; j < 2; j++) {
        CHECK(begin_reward(&run, &g_db, &settings, 1, &out) == STS_RUN_OK && out == STS_REWARD_OFFERS);
        CHECK(sts_deck_count_of(&run.deck, run.offers[0].id) > 0);
        CHECK(sts_run_reward_pick(&run, &g_db, &settings, 0, NULL) == STS_RUN_OK);
        CHECK(run.deck.count == 19 - j);
    }
    CHECK(begin_reward(&run, &g_db, &settings, 1, &out) == STS_RUN_OK && out == STS_REWARD_NONE);
    CHECK(run.deck.count == 18);
}

void test_run_rewards(void) {
    test_rewards_replace_choose();
    test_rewards_who_picks();
    test_rewards_automatic();
    test_rewards_automatic_ignores_types();
    test_rewards_offer_pick();
    test_rewards_skip();
    test_rewards_by_type();
    test_rewards_random();
    test_rewards_add_and_remove();
    test_rewards_owed();
    test_rewards_at_random();
    test_reward_tier_roll();
}

/* Only the settings a run saves. */
static int rules_equal(const sts_settings *first, const sts_settings *second) {
    char first_text[64];
    char second_text[64];

    for (int wau = 0; wau < sts_settings_rule_count(); wau++) {
        if (!sts_settings_rule_text(first, wau, first_text, sizeof first_text)
            || !sts_settings_rule_text(second, wau, second_text, sizeof second_text)
            || strcmp(first_text, second_text) != 0)
            return 0;
    }
    return 1;
}

static int runs_equal(const sts_run *first, const sts_run *second) {
    if (first->settings_hash != second->settings_hash || first->character != second->character
        || first->phase != second->phase
        || first->picks_done != second->picks_done || first->matches_played != second->matches_played
        || first->matches_won != second->matches_won || first->rounds_won != second->rounds_won
        || first->rounds_lost != second->rounds_lost
        || first->sets_played != second->sets_played || first->sets_won != second->sets_won
        || first->sets_lost != second->sets_lost || first->set.matches != second->set.matches
        || first->set.won != second->set.won || first->set.status != second->set.status
        || first->set.against.online != second->set.against.online
        || strcmp(first->set.against.name, second->set.against.name) != 0
        || first->rng.state != second->rng.state || first->rng.inc != second->rng.inc
        || !decks_equal(&first->deck, &second->deck) || first->offer_count != second->offer_count)
        return 0;
    for (int wau = 0; wau < first->offer_count; wau++)
        if (first->offers[wau].id != second->offers[wau].id || first->offers[wau].type != second->offers[wau].type
            || first->offers[wau].copies != second->offers[wau].copies)
            return 0;
    if (first->owed_count != second->owed_count
        || memcmp(first->owed_won, second->owed_won, (size_t)first->owed_count) != 0
        || memcmp(first->owed_roll, second->owed_roll, (size_t)first->owed_count * sizeof first->owed_roll[0]) != 0)
        return 0;
    if (first->seed != second->seed || strcmp(first->seed_word, second->seed_word) != 0
        || first->restarts != second->restarts
        || first->offer_frames != second->offer_frames || first->has_rules != second->has_rules
        || (first->has_rules && !rules_equal(&first->rules, &second->rules))
        || memcmp(first->times_used, second->times_used, sizeof first->times_used) != 0
        || first->banned_id != second->banned_id
        || first->pinned.id != second->pinned.id || first->pinned.type != second->pinned.type
        || first->pinned.copies != second->pinned.copies
        || first->history_count != second->history_count || first->history_forgotten != second->history_forgotten)
        return 0;
    for (int wau = 0; wau < first->history_count; wau++) {
        const sts_match_record *one = &first->history[wau];
        const sts_match_record *other = &second->history[wau];

        if (one->won != other->won || one->rounds_won != other->rounds_won || one->rounds_lost != other->rounds_lost
            || one->opponent != other->opponent || one->pending != other->pending
            || one->added_count != other->added_count || one->removed_count != other->removed_count
            || memcmp(one->added, other->added, one->added_count * sizeof one->added[0]) != 0
            || memcmp(one->removed, other->removed, one->removed_count * sizeof one->removed[0]) != 0)
            return 0;
    }
    return 1;
}

static int write_file(const char *path, const char *data, size_t count) {
    FILE *file = fopen(path, "wb");
    if (!file) return 0;
    int ok = fwrite(data, 1, count, file) == count;
    return fclose(file) == 0 && ok;
}

/* Round trip in all three phases. Leaves the run waiting on a reward, for the tests after it. */
static void test_save_round_trip(sts_run *run) {
    static sts_run loaded;
    static char text[STS_RUN_TEXT_MAX];
    sts_settings settings;
    sts_reward_outcome out;

    sts_settings_defaults(&settings);
    CHECK(sts_run_start(run, &g_db, &settings, 7, 555) == STS_RUN_OK);
    for (int pick = 0; pick < 5; pick++)
        CHECK(sts_run_draft_pick(run, &g_db, &settings, 0) == STS_RUN_OK);
    size_t count = sts_run_serialize(run, text, sizeof text);
    CHECK(count > 0 && sts_run_parse(text, count, &loaded) == STS_RUN_OK && runs_equal(run, &loaded));
    CHECK(sts_run_validate(&loaded, &g_db, &settings) == STS_RUN_OK);

    /* Resuming mid-draft gives exactly the run that was never interrupted: a reload
     * shows the same offers, so it cannot reroll them. */
    CHECK(finish_draft(run, &settings) == STS_RUN_OK);
    CHECK(finish_draft(&loaded, &settings) == STS_RUN_OK);
    CHECK(runs_equal(run, &loaded));

    count = sts_run_serialize(run, text, sizeof text);
    CHECK(count > 0 && sts_run_parse(text, count, &loaded) == STS_RUN_OK && runs_equal(run, &loaded));
    CHECK(loaded.phase == STS_PHASE_READY && sts_run_validate(&loaded, &g_db, &settings) == STS_RUN_OK);

    CHECK(begin_reward(run, &g_db, &settings, 1, &out) == STS_RUN_OK && out == STS_REWARD_OFFERS);
    count = sts_run_serialize(run, text, sizeof text);
    CHECK(count > 0 && sts_run_parse(text, count, &loaded) == STS_RUN_OK && runs_equal(run, &loaded));
    CHECK(loaded.phase == STS_PHASE_REWARD && sts_run_validate(&loaded, &g_db, &settings) == STS_RUN_OK);

    loaded = *run;
    CHECK(begin_reward(&loaded, &g_db, &settings, 0, &out) == STS_RUN_OK);
    CHECK(begin_reward(&loaded, &g_db, &settings, 1, &out) == STS_RUN_OK);
    {
        static sts_run owed;
        count = sts_run_serialize(&loaded, text, sizeof text);
        CHECK(count > 0 && sts_run_parse(text, count, &owed) == STS_RUN_OK && runs_equal(&loaded, &owed));
        CHECK(owed.owed_count == 2 && owed.owed_won[0] == 0 && owed.owed_won[1] == 1);
        CHECK(sts_run_validate(&owed, &g_db, &settings) == STS_RUN_OK);
    }
}

/* The largest deck still fits; a small buffer is reported. */
static void test_save_limits(const sts_run *run) {
    static sts_run loaded;
    static sts_run other;
    static char text[STS_RUN_TEXT_MAX];

    other = *run;
    other.deck.count = STS_MAX_DECK;
    for (int pick = 0; pick < STS_MAX_DECK; pick++)
        other.deck.ids[pick] = 0xFFFF;
    other.offer_count = STS_OFFER_MAX;
    other.matches_played = 1000000000;
    other.matches_won = 1000000000;
    other.rounds_won = 1000000000;
    other.rounds_lost = 1000000000;
    other.owed_count = STS_RUN_OWED_MAX;
    memset(other.owed_won, 1, sizeof other.owed_won);
    for (int pick = 0; pick < STS_OFFER_MAX; pick++) {
        other.offers[pick].id = 0xFFFF;
        other.offers[pick].type = STS_CARD_SPELL;
        other.offers[pick].copies = STS_MAX_DECK;
    }
    other.seed = 0xFFFFFFFFFFFFFFFFuLL;
    other.restarts = 1000000000;
    other.offer_frames = 1000000000;
    other.has_rules = 1;
    sts_settings_defaults(&other.rules);
    other.rules.reward.replace = STS_REPLACE_BY_TYPE;   /* the longest value */
    other.history_count = STS_RUN_HISTORY_MAX;
    other.history_forgotten = 1000000000;
    for (int pick = 0; pick < STS_RUN_HISTORY_MAX; pick++) {
        sts_match_record *record = &other.history[pick];

        record->won = 1;
        record->rounds_won = 255;
        record->rounds_lost = 255;
        record->opponent = STS_NUM_CHARACTERS - 1;
        record->pending = 1;
        record->added_count = STS_RUN_CHANGE_MAX;
        record->removed_count = STS_RUN_CHANGE_MAX;
        for (int card = 0; card < STS_RUN_CHANGE_MAX; card++) {
            record->added[card] = 0xFFFF;
            record->removed[card] = 0xFFFF;
        }
    }
    size_t count = sts_run_serialize(&other, text, sizeof text);
    CHECK(count > 0 && sts_run_parse(text, count, &loaded) == STS_RUN_OK && runs_equal(&other, &loaded));
    CHECK(sts_run_serialize(run, text, 10) == 0);
    CHECK(sts_run_serialize(run, text, 0) == 0);
}

/* Takes the line starting with this word out of a save's text. Returns the new length. */
static size_t drop_line(char *text, size_t length, const char *word) {
    char *line;

    text[length] = 0;
    line = strstr(text, word);
    CHECK(line != NULL);
    if (!line)
        return length;
    size_t line_length = (size_t)(strchr(line, '\n') + 1 - line);
    memmove(line, line + line_length, length - (size_t)(line - text) - line_length);
    return length - line_length;
}

/* Marks a save's text, without its checksum line, as this format and adds the checksum. */
static size_t sign_as_format(char *text, size_t length, size_t size, char version) {
    text[8] = version;
    return length + (size_t)snprintf(text + length, size - length, "check %08x\n",
                                     (unsigned)sts_fnv1a(STS_FNV_START, text, length));
}

static void test_save_text(const sts_run *run) {
    static sts_run loaded;
    static char text[STS_RUN_TEXT_MAX];
    static char broken[STS_RUN_TEXT_MAX];

    /* The output is plain ASCII. */
    size_t count = sts_run_serialize(run, text, sizeof text);
    int bad = 0;
    for (size_t wau = 0; wau < count; wau++)
        if ((unsigned char)text[wau] > 127) bad++;
    CHECK(bad == 0);

    /* Flipping any single byte, or cutting the file anywhere, is detected. */
    bad = 0;
    for (size_t wau = 0; wau < count; wau++) {
        memcpy(broken, text, count);
        broken[wau] ^= 0x01;
        if (sts_run_parse(broken, count, &loaded) != STS_RUN_DAMAGED) bad++;
    }
    CHECK(bad == 0);
    bad = 0;
    for (size_t wau = 0; wau < count; wau++)
        if (sts_run_parse(text, wau, &loaded) != STS_RUN_DAMAGED) bad++;
    CHECK(bad == 0);

    /* An intact file from another format version is identified as such. */
    {
        size_t body = count - 15;
        memcpy(broken, text, body);
        broken[8] = '9';
        uint32_t check = sts_fnv1a(STS_FNV_START, broken, body);
        size_t written_length = body + (size_t)snprintf(broken + body, sizeof broken - body, "check %08x\n",
                                                        (unsigned)check);
        CHECK(sts_run_parse(broken, written_length, &loaded) == STS_RUN_BAD_VERSION);
    }

    /* Format 6, from before the reward actions and the sets, still loads with none used and no sets, and
     * format 5, from before the seed word, without a word. */
    {
        size_t length = count - 15;

        memcpy(broken, text, length);
        length = drop_line(broken, length, "actions ");
        length = drop_line(broken, length, "sets ");
        length = drop_line(broken, length, "set ");
        length = drop_line(broken, length, "endless ");
        length = sign_as_format(broken, length, sizeof broken, '6');
        CHECK(sts_run_parse(broken, length, &loaded) == STS_RUN_OK);
        CHECK(loaded.seed_word[0] != 0 && loaded.deck.count > 0 && loaded.pinned.copies == 0);
        for (int action = 0; action < STS_ACTION_COUNT; action++)
            CHECK(!loaded.times_used[action]);

        length = drop_line(broken, length - 15, "seed_word ");
        length = sign_as_format(broken, length, sizeof broken, '5');
        CHECK(sts_run_parse(broken, length, &loaded) == STS_RUN_OK);
        CHECK(loaded.seed_word[0] == 0 && loaded.deck.count > 0);
    }

    /* An older format is refused: saves load only from format 5 on, as runs may reset between beta
     * versions. */
    {
        size_t body = count - 15;

        memcpy(broken, text, body);
        broken[8] = '3';
        uint32_t check = sts_fnv1a(STS_FNV_START, broken, body);
        size_t written_length = body + (size_t)snprintf(broken + body, sizeof broken - body, "check %08x\n",
                                                        (unsigned)check);
        CHECK(sts_run_parse(broken, written_length, &loaded) == STS_RUN_BAD_VERSION);
    }
}

/* Validation catches what a checksum cannot: changed rules and illegal contents. */
static void test_save_validation(const sts_run *run) {
    static sts_run loaded;
    static sts_run other;
    static char text[STS_RUN_TEXT_MAX];
    sts_settings settings;

    sts_settings_defaults(&settings);
    sts_settings changed = settings;
    size_t count = sts_run_serialize(run, text, sizeof text);
    CHECK(sts_run_parse(text, count, &loaded) == STS_RUN_OK);
    changed.rules.copy_limit = 3;
    CHECK(sts_run_validate(&loaded, &g_db, &changed) == STS_RUN_SETTINGS_CHANGED);

    other = loaded;
    other.character = 20;
    CHECK(sts_run_validate(&other, &g_db, &settings) == STS_RUN_ILLEGAL);
    other = loaded;
    other.deck.ids[0] = 999;      /* not a real card */
    CHECK(sts_run_validate(&other, &g_db, &settings) == STS_RUN_ILLEGAL);
    other = loaded;
    other.deck.count = 19;        /* below size_min outside the draft */
    CHECK(sts_run_validate(&other, &g_db, &settings) == STS_RUN_ILLEGAL);
    other = loaded;
    other.offer_count = 0;        /* REWARD with nothing to pick */
    CHECK(sts_run_validate(&other, &g_db, &settings) == STS_RUN_ILLEGAL);
    other = loaded;
    other.offers[0].id = 999;
    CHECK(sts_run_validate(&other, &g_db, &settings) == STS_RUN_ILLEGAL);
    other = loaded;
    other.offers[0].type = (uint8_t)(other.offers[0].type == STS_CARD_SPELL ? STS_CARD_SKILL : STS_CARD_SPELL);
    CHECK(sts_run_validate(&other, &g_db, &settings) == STS_RUN_ILLEGAL);
    other = loaded;
    other.offers[0].copies = 0;
    CHECK(sts_run_validate(&other, &g_db, &settings) == STS_RUN_ILLEGAL);
    other = loaded;
    other.picks_done = 21;
    CHECK(sts_run_validate(&other, &g_db, &settings) == STS_RUN_ILLEGAL);
    other = loaded;
    other.phase = STS_PHASE_READY;  /* READY must not carry offers */
    CHECK(sts_run_validate(&other, &g_db, &settings) == STS_RUN_ILLEGAL);
    other = loaded;
    other.phase = STS_PHASE_READY;  /* nor owe rewards */
    other.offer_count = 0;
    other.owed_count = 1;
    CHECK(sts_run_validate(&other, &g_db, &settings) == STS_RUN_ILLEGAL);
    /* A match owed behind the offer is one more played: here a loss, after only wins. */
    other = loaded;
    other.owed_count = 1;
    other.owed_won[0] = 0;
    other.matches_won = other.matches_played;
    CHECK(sts_run_validate(&other, &g_db, &settings) == STS_RUN_ILLEGAL);
    other.matches_played++;
    CHECK(sts_run_validate(&other, &g_db, &settings) == STS_RUN_OK);
}

static void test_save_files(const sts_run *run) {
    static const char *const path = "sts_test_run.sav";
    static const char *const tmp = "sts_test_run.sav.tmp";
    static sts_run loaded;
    static sts_run other;
    static char text[STS_RUN_TEXT_MAX];

    remove(path);
    remove(tmp);

    /* Files: no save yet, then a normal save and overwrite, leaving no temp file. */
    CHECK(sts_run_load(path, &loaded) == STS_RUN_IO);
    CHECK(sts_run_save(path, run) == STS_RUN_OK);
    CHECK(sts_run_load(path, &loaded) == STS_RUN_OK && runs_equal(run, &loaded));
    other = *run;
    other.matches_played = run->matches_played + 1;
    CHECK(sts_run_save(path, &other) == STS_RUN_OK);
    CHECK(sts_run_load(path, &loaded) == STS_RUN_OK && runs_equal(&other, &loaded));
    {
        FILE *file = fopen(tmp, "rb");
        CHECK(file == NULL);
        if (file) fclose(file);
    }

    /* A crash during the temp write: the partial file is ignored, the old save loads. */
    size_t count = sts_run_serialize(run, text, sizeof text);
    CHECK(write_file(tmp, text, count / 2));
    CHECK(sts_run_load(path, &loaded) == STS_RUN_OK && runs_equal(&other, &loaded));

    /* A crash just before the rename: the complete temp file is the newer one. */
    CHECK(write_file(tmp, text, count));
    CHECK(sts_run_load(path, &loaded) == STS_RUN_OK && runs_equal(run, &loaded));

    /* Even with the main file gone, as after a remove with the rename not done. */
    remove(path);
    CHECK(sts_run_load(path, &loaded) == STS_RUN_OK && runs_equal(run, &loaded));

    /* A later save clears the leftover and wins. */
    CHECK(sts_run_save(path, &other) == STS_RUN_OK);
    CHECK(sts_run_load(path, &loaded) == STS_RUN_OK && runs_equal(&other, &loaded));

    /* A damaged main file with no temp file is reported, not silently replaced. */
    remove(tmp);
    CHECK(write_file(path, text, count / 2));
    CHECK(sts_run_load(path, &loaded) == STS_RUN_DAMAGED);

    remove(path);
    remove(tmp);
    CHECK(strcmp(sts_run_status_str(STS_RUN_DAMAGED), "save file is damaged") == 0);
}

/* 1 if the record holds `copies` copies of id, and nothing else, among the cards that came in. */
static int added_only(const sts_match_record *record, uint16_t id, int copies) {
    if (record->added_count != copies)
        return 0;
    for (int wau = 0; wau < record->added_count; wau++)
        if (record->added[wau] != id)
            return 0;
    return 1;
}

static int save_and_load(const sts_run *run, sts_run *loaded) {
    static char text[STS_RUN_TEXT_MAX];
    size_t count = sts_run_serialize(run, text, sizeof text);

    return count > 0 && sts_run_parse(text, count, loaded) == STS_RUN_OK && runs_equal(run, loaded);
}

/* Each match joins the history, and what its reward changed is filled in once it is settled,
 * oldest first. */
static void test_history(void) {
    static sts_run run;
    static sts_run loaded;
    static sts_run other;
    sts_settings settings;
    sts_reward_outcome out;
    sts_match_result result;

    sts_settings_defaults(&settings);
    settings.reward.replace = STS_REPLACE_RANDOM;
    ready_run(&run, &settings, 3, 91);
    CHECK(run.history_count == 0 && run.history_forgotten == 0 && run.seed_word[0] && run.restarts == 0);
    CHECK(run.has_rules && sts_settings_hash(&run.rules) == run.settings_hash && sts_run_rules_restorable(&run));

    /* A match with offers waits, pending, and so does a match owed behind it. */
    result.won = 1;
    result.rounds_won = 2;
    result.rounds_lost = 1;
    result.opponent = 14;
    result.tier_roll = 0;
    CHECK(sts_run_begin_reward(&run, &g_db, &settings, &result, &out) == STS_RUN_OK && out == STS_REWARD_OFFERS);
    CHECK(run.history_count == 1 && run.history[0].pending && run.history[0].won == 1);
    CHECK(run.history[0].rounds_won == 2 && run.history[0].rounds_lost == 1 && run.history[0].opponent == 14);
    result.won = 0;
    result.rounds_won = 0;
    result.rounds_lost = 2;
    result.opponent = 99;   /* not a character, so not known */
    CHECK(sts_run_begin_reward(&run, &g_db, &settings, &result, &out) == STS_RUN_OK);
    CHECK(run.history_count == 2 && run.history[1].pending && run.history[1].opponent == -1 && run.history[1].won == 0);
    CHECK(sts_run_begin_reward(&run, &g_db, &settings, NULL, &out) == STS_RUN_BAD_ARGUMENT && run.history_count == 2);
    CHECK(save_and_load(&run, &loaded) && sts_run_validate(&loaded, &g_db, &settings) == STS_RUN_OK);

    /* Taking the offer settles the first match with its swap; the owed one is still to come. */
    sts_deck before = run.deck;
    sts_offer offer = run.offers[0];
    CHECK(sts_run_reward_pick(&run, &g_db, &settings, 0, NULL) == STS_RUN_OK && run.phase == STS_PHASE_REWARD);
    CHECK(!run.history[0].pending && run.history[1].pending);
    CHECK(added_only(&run.history[0], offer.id, offer.copies) && run.history[0].removed_count == offer.copies);
    for (int wau = 0; wau < run.history[0].removed_count; wau++)
        CHECK(sts_deck_count_of(&before, run.history[0].removed[wau]) > 0 && run.history[0].removed[wau] != offer.id);
    CHECK(run.deck.count == before.count);
    offer = run.offers[1];
    CHECK(sts_run_reward_pick(&run, &g_db, &settings, 1, NULL) == STS_RUN_OK && run.phase == STS_PHASE_READY);
    CHECK(!run.history[1].pending && added_only(&run.history[1], offer.id, offer.copies));
    CHECK(save_and_load(&run, &loaded) && sts_run_validate(&loaded, &g_db, &settings) == STS_RUN_OK);

    /* A match with no offer is settled at once, with no change. An endless run remembers its
     * last STS_RUN_HISTORY_MAX matches. */
    sts_settings winner = settings;
    winner.who_picks = STS_WHO_WINNER;
    ready_run(&run, &winner, 3, 92);
    for (int wau = 0; wau < STS_RUN_HISTORY_MAX + 5; wau++) {
        result.won = 0;
        result.rounds_won = wau % 2;
        result.rounds_lost = wau;   /* not a real score: tells the records apart */
        result.opponent = wau % STS_NUM_CHARACTERS;
        CHECK_EACH(sts_run_begin_reward(&run, &g_db, &winner, &result, &out) == STS_RUN_OK && out == STS_REWARD_NONE);
    }
    CHECK_EACH_DONE();
    CHECK(run.history_count == STS_RUN_HISTORY_MAX && run.history_forgotten == 5 && run.matches_played == 105);
    /* The totals still count the forgotten matches: 0 + 1 + 2 + ... + 104 rounds lost. */
    CHECK(run.matches_won == 0 && run.rounds_won == 52 && run.rounds_lost == 104 * 105 / 2);
    CHECK(run.history[0].rounds_lost == 5 && run.history[STS_RUN_HISTORY_MAX - 1].rounds_lost == 104);
    CHECK(!run.history[0].pending && run.history[0].added_count == 0 && run.history[0].removed_count == 0);
    CHECK(save_and_load(&run, &loaded) && sts_run_validate(&loaded, &g_db, &winner) == STS_RUN_OK);

    /* A change with nothing to choose is settled at once too. */
    sts_settings automatic = settings;
    automatic.offer_pick = STS_OFFER_PICK_RANDOM;
    ready_run(&run, &automatic, 3, 93);
    CHECK(begin_reward(&run, &g_db, &automatic, 1, &out) == STS_RUN_OK && out == STS_REWARD_AUTO);
    CHECK(run.history_count == 1 && !run.history[0].pending && run.history[0].added_count > 0
          && run.history[0].added_count == run.history[0].removed_count && run.history[0].opponent == 1);

    /* A finished run keeps its history, carries no offers and takes no more matches. */
    other = run;
    other.phase = STS_PHASE_FINISHED;
    CHECK(sts_run_validate(&other, &g_db, &automatic) == STS_RUN_OK);
    CHECK(save_and_load(&other, &loaded) && loaded.phase == STS_PHASE_FINISHED);
    CHECK(begin_reward(&other, &g_db, &automatic, 1, &out) == STS_RUN_WRONG_PHASE && other.history_count == 1);
    other.offer_count = 1;
    CHECK(sts_run_validate(&other, &g_db, &automatic) == STS_RUN_ILLEGAL);

    /* A draft has played no matches. */
    CHECK(sts_run_start(&other, &g_db, &settings, 3, 94) == STS_RUN_OK);
    other.history_count = 1;
    CHECK(sts_run_validate(&other, &g_db, &settings) == STS_RUN_ILLEGAL);
    other.history_count = 0;
    other.history_forgotten = 1;
    CHECK(sts_run_validate(&other, &g_db, &settings) == STS_RUN_ILLEGAL);
}

/* A run saves the rules it was made under, so they can be put back; adopting new rules replaces them. */
static void test_saved_rules(void) {
    static sts_run run;
    static sts_run loaded;
    sts_settings settings;
    int line = 0;

    CHECK(parse_ini("[reward]\nwho_picks=winner\nreplacement=random\n", &settings, &line) == STS_SETTINGS_OK);
    ready_run(&run, &settings, 9, 95);
    CHECK(save_and_load(&run, &loaded) && loaded.has_rules && sts_run_rules_restorable(&loaded));
    CHECK(loaded.rules.who_picks == STS_WHO_WINNER && loaded.rules.reward.replace == STS_REPLACE_RANDOM);
    CHECK(sts_settings_hash(&loaded.rules) == sts_settings_hash(&settings));

    sts_settings changed = settings;
    changed.who_picks = STS_WHO_LOSER;
    CHECK(sts_run_validate(&loaded, &g_db, &changed) == STS_RUN_SETTINGS_CHANGED);
    CHECK(sts_run_adopt_rules(&loaded, &g_db, &changed) == STS_RUN_OK);
    CHECK(loaded.rules.who_picks == STS_WHO_LOSER && sts_run_rules_restorable(&loaded));

    /* Rules that no longer give the run's fingerprint, as when the built-in starter changes. */
    loaded.settings_hash ^= 1;
    CHECK(!sts_run_rules_restorable(&loaded));
    loaded.settings_hash ^= 1;
    loaded.has_rules = 0;
    CHECK(!sts_run_rules_restorable(&loaded));
    CHECK(save_and_load(&loaded, &run) && !run.has_rules);
}

/* At the match where a run ends after a number of matches, the player is asked, with its reward owed. Yes
 * finishes the run with no offer; no makes it endless and gives the offer. */
static void test_run_ends_after_matches(void) {
    static sts_run run;
    static sts_run other;
    static sts_run loaded;
    sts_settings settings;
    sts_reward_outcome out;
    int line = 0;

    CHECK(parse_ini("[run]\nends=matches\nends_count=all\nends_after=3\n[reward]\nreplacement=random\n", &settings,
                    &line) == STS_SETTINGS_OK);
    CHECK(settings.run_ends == STS_RUN_ENDS_MATCHES && settings.run_ends_count == STS_RUN_COUNTS_ALL
          && settings.run_ends_after == 3);
    CHECK(sts_settings_validate(&settings) == NULL);
    ready_run(&run, &settings, 6, 101);
    for (int wau = 0; wau < 2; wau++) {
        CHECK(begin_reward(&run, &g_db, &settings, wau, &out) == STS_RUN_OK && out == STS_REWARD_OFFERS);
        CHECK(sts_run_reward_pick(&run, &g_db, &settings, 0, NULL) == STS_RUN_OK && run.phase == STS_PHASE_READY);
    }
    other = run;
    CHECK(begin_reward(&run, &g_db, &settings, 1, &out) == STS_RUN_OK && out == STS_REWARD_ASK_END);
    CHECK(run.phase == STS_PHASE_ENDING && run.offer_count == 0 && run.matches_played == 3 && run.owed_count == 1);
    CHECK(sts_run_progress(&run, &settings) == 3 && !sts_run_asks_about_set(&run) && sts_run_asks_end(&run, &settings));
    CHECK(sts_run_validate(&run, &g_db, &settings) == STS_RUN_OK && save_and_load(&run, &other)
          && runs_equal(&run, &other) && other.phase == STS_PHASE_ENDING);
    CHECK(begin_reward(&run, &g_db, &settings, 1, &out) == STS_RUN_WRONG_PHASE && run.history_count == 3);
    /* No: the match's offer comes up, and the run goes on with no end. */
    sts_run_go_on(&other, &g_db, &settings);
    CHECK(other.endless && other.phase == STS_PHASE_REWARD && other.owed_count == 0 && other.offer_count > 0);
    CHECK(sts_run_reward_pick(&other, &g_db, &settings, 0, NULL) == STS_RUN_OK && other.history[2].added_count > 0);
    for (int wau = 0; wau < 3; wau++) {
        CHECK(begin_reward(&other, &g_db, &settings, 0, &out) == STS_RUN_OK && out == STS_REWARD_OFFERS);
        CHECK(sts_run_reward_pick(&other, &g_db, &settings, 0, NULL) == STS_RUN_OK);
    }
    CHECK(other.matches_played == 6 && sts_run_validate(&other, &g_db, &settings) == STS_RUN_OK);
    CHECK(save_and_load(&other, &loaded) && loaded.endless);
    /* It can still be ended by hand, which gives up the offers on screen. */
    CHECK(begin_reward(&other, &g_db, &settings, 0, &out) == STS_RUN_OK && other.phase == STS_PHASE_REWARD);
    CHECK(sts_run_has_results(&other));
    sts_run_end(&other, &settings);
    CHECK(other.phase == STS_PHASE_FINISHED && other.offer_count == 0 && !other.history[6].pending);
    CHECK(!sts_run_has_results(&other));
    /* Yes: the run is over with no offer, and the deck as it was. */
    other = run;
    sts_run_end(&run, &settings);
    CHECK(run.phase == STS_PHASE_FINISHED && run.offer_count == 0 && run.owed_count == 0);
    CHECK(decks_equal(&run.deck, &other.deck) && run.history_count == 3 && !run.history[2].pending);
    CHECK(run.history[2].won == 1 && run.history[2].added_count == 0 && run.history[2].removed_count == 0);
    CHECK(sts_run_validate(&run, &g_db, &settings) == STS_RUN_OK && save_and_load(&run, &other));
    CHECK(begin_reward(&run, &g_db, &settings, 1, &out) == STS_RUN_WRONG_PHASE && run.history_count == 3);

    /* Ending after 1: the first match ends the run. */
    settings.run_ends_after = 1;
    ready_run(&run, &settings, 6, 102);
    CHECK(begin_reward(&run, &g_db, &settings, 0, &out) == STS_RUN_OK && out == STS_REWARD_ASK_END);
    CHECK(sts_run_start(&other, &g_db, &settings, 6, 102) == STS_RUN_OK && !sts_run_has_results(&other));

    /* The last match owed behind an offer asks once that offer is taken, and no match after it is taken
     * in. The matches owed after it come up if the run goes on. */
    settings.run_ends_after = 2;
    ready_run(&run, &settings, 6, 103);
    CHECK(begin_reward(&run, &g_db, &settings, 1, &out) == STS_RUN_OK && out == STS_REWARD_OFFERS);
    CHECK(begin_reward(&run, &g_db, &settings, 0, &out) == STS_RUN_OK && run.owed_count == 1);
    CHECK(sts_run_progress(&run, &settings) == 1);
    CHECK(begin_reward(&run, &g_db, &settings, 0, &out) == STS_RUN_WRONG_PHASE && run.history_count == 2);
    CHECK(sts_run_reward_pick(&run, &g_db, &settings, 0, NULL) == STS_RUN_OK);
    CHECK(run.phase == STS_PHASE_ENDING && run.owed_count == 1 && run.offer_count == 0);
    CHECK(sts_run_progress(&run, &settings) == 2);
    /* Rules that end it later let it go on, with the offer; rules that end it there still ask. */
    sts_settings later = settings;
    later.run_ends_after = 3;
    other = run;
    CHECK(sts_run_adopt_rules(&other, &g_db, &later) == STS_RUN_OK && other.phase == STS_PHASE_REWARD
          && !other.endless);
    other = run;
    CHECK(sts_run_adopt_rules(&other, &g_db, &settings) == STS_RUN_OK && other.phase == STS_PHASE_ENDING);
    sts_run_end(&run, &settings);
    CHECK(run.phase == STS_PHASE_FINISHED && run.owed_count == 0 && run.offer_count == 0);
    CHECK(run.history[0].added_count > 0 && !run.history[1].pending && run.history[1].added_count == 0);

    /* An endless run goes on. */
    settings.run_ends = STS_RUN_ENDS_NEVER;
    ready_run(&run, &settings, 6, 104);
    for (int wau = 0; wau < 5; wau++) {
        CHECK(begin_reward(&run, &g_db, &settings, 1, &out) == STS_RUN_OK && out == STS_REWARD_OFFERS);
        CHECK(sts_run_reward_pick(&run, &g_db, &settings, 0, NULL) == STS_RUN_OK);
    }
    CHECK(run.phase == STS_PHASE_READY && sts_run_progress(&run, &settings) == 5);

    /* Ending after what has been played ends the run when it takes on the new rules; so does ending
     * at the match whose offers are on screen. */
    sts_settings changed = settings;
    changed.run_ends = STS_RUN_ENDS_MATCHES;
    changed.run_ends_after = 5;
    other = run;
    CHECK(sts_run_adopt_rules(&other, &g_db, &changed) == STS_RUN_OK && other.phase == STS_PHASE_FINISHED);
    CHECK(begin_reward(&run, &g_db, &settings, 1, &out) == STS_RUN_OK && out == STS_REWARD_OFFERS);
    changed.run_ends_after = 6;
    other = run;
    CHECK(sts_run_adopt_rules(&other, &g_db, &changed) == STS_RUN_OK && other.phase == STS_PHASE_FINISHED);
    CHECK(other.offer_count == 0 && !other.history[5].pending && other.history[5].added_count == 0);
    changed.run_ends_after = 7;
    other = run;
    CHECK(sts_run_adopt_rules(&other, &g_db, &changed) == STS_RUN_OK && other.phase == STS_PHASE_REWARD);
    /* A finished run stays finished under any rules. */
    CHECK(sts_run_adopt_rules(&other, &g_db, &settings) == STS_RUN_OK);
    changed.run_ends_after = 5;
    CHECK(sts_run_adopt_rules(&other, &g_db, &changed) == STS_RUN_OK && other.phase == STS_PHASE_FINISHED);
    CHECK(sts_run_adopt_rules(&other, &g_db, &settings) == STS_RUN_OK && other.phase == STS_PHASE_FINISHED);
}

/* A run that ends after wins or losses counts only those, so it lasts as many matches as it takes. A
 * match owed behind the offer on screen does not count until its own reward comes up. */
static void test_run_ends_after_wins_or_losses(void) {
    static sts_run run;
    static sts_run other;
    sts_settings settings;
    sts_reward_outcome out;
    int line = 0;

    CHECK(parse_ini("[run]\nends=matches\nends_count=won\nends_after=2\n[reward]\nreplacement=random\n", &settings,
                    &line) == STS_SETTINGS_OK);
    ready_run(&run, &settings, 6, 105);
    /* Three losses and a win, each with its offer: one win so far. */
    for (int wau = 0; wau < 4; wau++) {
        CHECK(begin_reward(&run, &g_db, &settings, wau == 3, &out) == STS_RUN_OK && out == STS_REWARD_OFFERS);
        CHECK(sts_run_reward_pick(&run, &g_db, &settings, 0, NULL) == STS_RUN_OK && run.phase == STS_PHASE_READY);
    }
    CHECK(sts_run_progress(&run, &settings) == 1 && run.matches_played == 4 && run.matches_won == 1);
    CHECK(run.rounds_won == 2 && run.rounds_lost == 6);
    /* Another loss still gives an offer, and the second win ends the run. */
    CHECK(begin_reward(&run, &g_db, &settings, 0, &out) == STS_RUN_OK && out == STS_REWARD_OFFERS);
    CHECK(sts_run_reward_pick(&run, &g_db, &settings, 0, NULL) == STS_RUN_OK);
    CHECK(begin_reward(&run, &g_db, &settings, 1, &out) == STS_RUN_OK && out == STS_REWARD_ASK_END);
    sts_run_end(&run, &settings);
    CHECK(run.phase == STS_PHASE_FINISHED && run.matches_played == 6 && run.matches_won == 2);
    CHECK(save_and_load(&run, &other) && runs_equal(&run, &other));
    CHECK(sts_run_validate(&other, &g_db, &settings) == STS_RUN_OK);
    CHECK(begin_reward(&run, &g_db, &settings, 0, &out) == STS_RUN_WRONG_PHASE && run.matches_played == 6);

    /* Ending after 1 loss, with a win's offer on screen and a loss owed behind it: the win's count is on
     * screen, no match comes after the loss, and the loss ends the run once the offer is taken. */
    settings.run_ends_count = STS_RUN_COUNTS_LOST;
    settings.run_ends_after = 1;
    ready_run(&run, &settings, 6, 106);
    CHECK(begin_reward(&run, &g_db, &settings, 1, &out) == STS_RUN_OK && out == STS_REWARD_OFFERS);
    CHECK(begin_reward(&run, &g_db, &settings, 0, &out) == STS_RUN_OK && run.owed_count == 1);
    CHECK(sts_run_progress(&run, &settings) == 0);
    CHECK(begin_reward(&run, &g_db, &settings, 1, &out) == STS_RUN_WRONG_PHASE && run.matches_played == 2);
    CHECK(sts_run_reward_pick(&run, &g_db, &settings, 0, NULL) == STS_RUN_OK && run.phase == STS_PHASE_ENDING);
    CHECK(sts_run_progress(&run, &settings) == 1);
    sts_run_end(&run, &settings);
    CHECK(sts_run_progress(&run, &settings) == 1 && run.history[0].added_count > 0 && run.history[1].added_count == 0);

    /* New rules count the wins or losses already played: two of each here. */
    settings.run_ends = STS_RUN_ENDS_NEVER;
    ready_run(&run, &settings, 6, 107);
    for (int wau = 0; wau < 4; wau++) {
        CHECK(begin_reward(&run, &g_db, &settings, wau % 2, &out) == STS_RUN_OK);
        CHECK(sts_run_reward_pick(&run, &g_db, &settings, 0, NULL) == STS_RUN_OK);
    }
    sts_settings changed = settings;
    changed.run_ends = STS_RUN_ENDS_MATCHES;
    changed.run_ends_count = STS_RUN_COUNTS_WON;
    changed.run_ends_after = 3;
    other = run;
    CHECK(sts_run_adopt_rules(&other, &g_db, &changed) == STS_RUN_OK && other.phase == STS_PHASE_READY);
    changed.run_ends_after = 2;
    other = run;
    CHECK(sts_run_adopt_rules(&other, &g_db, &changed) == STS_RUN_OK && other.phase == STS_PHASE_FINISHED);
    changed.run_ends_count = STS_RUN_COUNTS_LOST;
    other = run;
    CHECK(sts_run_adopt_rules(&other, &g_db, &changed) == STS_RUN_OK && other.phase == STS_PHASE_FINISHED);

    /* Totals that do not add up make a save illegal. */
    other = run;
    other.matches_won = other.matches_played + 1;
    CHECK(sts_run_validate(&other, &g_db, &settings) == STS_RUN_ILLEGAL);
    other = run;
    other.rounds_lost = -1;
    CHECK(sts_run_validate(&other, &g_db, &settings) == STS_RUN_ILLEGAL);
}

/* A match against this opponent, begun at this time, whose offer (if any) is then taken. */
static sts_reward_outcome play_set_match(sts_run *run, const sts_settings *settings, int won, int online,
                                         const char *name) {
    sts_match_result result;
    sts_reward_outcome out;

    memset(&result, 0, sizeof result);
    result.won = won;
    result.rounds_won = won ? 2 : 0;
    result.rounds_lost = won ? 0 : 2;
    result.against.online = online;
    snprintf(result.against.name, sizeof result.against.name, "%s", name);
    CHECK(sts_run_begin_reward(run, &g_db, settings, &result, &out) == STS_RUN_OK);
    if (out == STS_REWARD_OFFERS)
        CHECK(sts_run_reward_pick(run, &g_db, settings, 0, NULL) == STS_RUN_OK);
    return out;
}

static int sets_are(const sts_run *run, int played, int won, int lost, int set_matches, int set_won) {
    return run->sets_played == played && run->sets_won == won && run->sets_lost == lost
        && run->set.matches == set_matches && run->set.won == set_won;
}

/* One set ends and the next begins as the players part and meet. */
static void test_sets(void) {
    static sts_run run;
    static sts_run other;
    static sts_run loaded;
    sts_settings settings;
    sts_match_result cut_off;
    int line = 0;

    CHECK(parse_ini("[reward]\nreplacement=random\n[run]\nends=endless\n", &settings, &line) == STS_SETTINGS_OK);
    ready_run(&run, &settings, 6, 201);
    CHECK(!sts_run_leave_set(&run, NULL, 0) && sets_are(&run, 0, 0, 0, 0, 0));
    CHECK(play_set_match(&run, &settings, 1, 1, "Aya") == STS_REWARD_OFFERS);
    CHECK(play_set_match(&run, &settings, 0, 1, "Aya") == STS_REWARD_OFFERS);
    CHECK(play_set_match(&run, &settings, 1, 1, "Aya") == STS_REWARD_OFFERS);
    CHECK(sets_are(&run, 0, 0, 0, 3, 2) && run.set.status == STS_SET_PLAYING);

    /* Parting between matches ends the set: the same opponent at once is a new set. Parting once counts,
     * not every frame on the title. */
    other = run;
    CHECK(sts_run_leave_set(&other, NULL, 0) && other.set.status == STS_SET_LEFT);
    CHECK(!sts_run_leave_set(&other, NULL, 0) && other.set.status == STS_SET_LEFT);
    CHECK(save_and_load(&other, &loaded) && runs_equal(&other, &loaded));
    CHECK(sts_run_validate(&loaded, &g_db, &settings) == STS_RUN_OK);
    play_set_match(&other, &settings, 0, 1, "Aya");
    CHECK(sets_are(&other, 1, 1, 0, 1, 0));
    /* Without parting, anyone else is a new set at once, as is the same name offline. */
    other = run;
    play_set_match(&other, &settings, 1, 1, "Momiji");
    CHECK(sets_are(&other, 1, 1, 0, 1, 1) && strcmp(other.set.against.name, "Momiji") == 0);
    other = run;
    play_set_match(&other, &settings, 1, 0, "Aya");
    CHECK(sets_are(&other, 1, 1, 0, 1, 1));

    /* A match cut off by the connection: its set goes on, however much later. One against someone else is
     * a set over. */
    memset(&cut_off, 0, sizeof cut_off);
    cut_off.against.online = 1;
    snprintf(cut_off.against.name, sizeof cut_off.against.name, "Momiji");
    other = run;
    CHECK(sts_run_leave_set(&other, &cut_off, 0) && other.set.status == STS_SET_LEFT);
    snprintf(cut_off.against.name, sizeof cut_off.against.name, "Aya");
    /* Quit by a player, the set is over. */
    other = run;
    CHECK(sts_run_leave_set(&other, &cut_off, 1) && other.set.status == STS_SET_LEFT);
    CHECK(sts_run_leave_set(&run, &cut_off, 0) && run.set.status == STS_SET_CUT_OFF);
    CHECK(!sts_run_leave_set(&run, NULL, 0) && run.set.status == STS_SET_CUT_OFF);
    CHECK(save_and_load(&run, &other) && runs_equal(&run, &other));
    play_set_match(&run, &settings, 0, 1, "Aya");
    CHECK(sets_are(&run, 0, 0, 0, 4, 2) && run.set.status == STS_SET_PLAYING);

    /* 2-2 is a tie. */
    CHECK(sts_run_leave_set(&run, NULL, 0));
    play_set_match(&run, &settings, 0, 1, "Aya");
    CHECK(sets_are(&run, 1, 0, 0, 1, 0));

    /* Offline too: the next match starts another, even against the same player. */
    play_set_match(&run, &settings, 0, 0, "");
    play_set_match(&run, &settings, 0, 0, "");
    CHECK(sets_are(&run, 2, 0, 1, 2, 0));
    CHECK(sts_run_leave_set(&run, NULL, 0));
    play_set_match(&run, &settings, 1, 0, "");
    CHECK(sets_are(&run, 3, 0, 2, 1, 1));

    /* The longest name, with bytes above 127 as Japanese names have, and spaces. */
    sts_run_leave_set(&run, NULL, 0);
    play_set_match(&run, &settings, 1, 1, "\x8E\xCB\x96\xBD \xFF 12345678901234567890123\n");
    CHECK(strlen(run.set.against.name) == STS_OPPONENT_NAME_SIZE - 1);
    CHECK(save_and_load(&run, &other) && runs_equal(&run, &other));

    /* Counts that do not add up make a save illegal. */
    other = run;
    other.sets_won = other.sets_played + 1;
    CHECK(sts_run_validate(&other, &g_db, &settings) == STS_RUN_ILLEGAL);
    other = run;
    other.set.won = other.set.matches + 1;
    CHECK(sts_run_validate(&other, &g_db, &settings) == STS_RUN_ILLEGAL);
    other = run;
    other.sets_played = other.matches_played;
    CHECK(sts_run_validate(&other, &g_db, &settings) == STS_RUN_ILLEGAL);
}

/* Whether leaving the set being played now would ask if the run is over. */
static int asks_on_leaving(const sts_run *run, const sts_settings *settings) {
    static sts_run copy;

    copy = *run;
    sts_run_leave_set(&copy, NULL, 0);
    return sts_run_asks_end(&copy, settings);
}

/* A run that ends after sets asks whether the run is over when its last set is left, or, if the connection
 * dropped during a match, at the first match of the next set. */
static void test_run_ends_after_sets(void) {
    static sts_run run;
    static sts_run other;
    sts_settings settings;
    sts_match_result result;
    sts_reward_outcome out;
    int line = 0;

    CHECK(parse_ini("[run]\nends=sets\nends_count=all\nends_after=1\n[reward]\nreplacement=random\n", &settings, &line)
          == STS_SETTINGS_OK);
    ready_run(&run, &settings, 6, 202);
    CHECK(!asks_on_leaving(&run, &settings));
    /* Every match gives its offer, as no one can tell which is the last. */
    for (int wau = 0; wau < 12; wau++)
        CHECK(play_set_match(&run, &settings, wau % 3 == 0, 1, "Aya") == STS_REWARD_OFFERS);
    /* Not while the set is being played. */
    CHECK(!sts_run_asks_end(&run, &settings) && run.phase == STS_PHASE_READY);
    CHECK(sts_run_progress(&run, &settings) == 0);
    /* A connection dropped during a match asks nothing: the set goes on when they meet again. */
    static sts_run dropped;
    memset(&result, 0, sizeof result);
    result.against = run.set.against;
    dropped = run;
    CHECK(sts_run_leave_set(&dropped, &result, 0) && !sts_run_asks_end(&dropped, &settings));
    CHECK(dropped.phase == STS_PHASE_READY && dropped.set.status == STS_SET_CUT_OFF);
    /* Quit during it, it is over. */
    other = run;
    CHECK(sts_run_leave_set(&other, &result, 1) && sts_run_asks_end(&other, &settings));

    CHECK(sts_run_leave_set(&run, NULL, 0) && sts_run_asks_end(&run, &settings));
    CHECK(run.phase == STS_PHASE_ENDING && sts_run_asks_about_set(&run) && run.owed_count == 0);
    CHECK(sts_run_validate(&run, &g_db, &settings) == STS_RUN_OK);
    CHECK(save_and_load(&run, &other) && runs_equal(&run, &other));
    /* Yes. */
    sts_run_end(&other, &settings);
    CHECK(other.phase == STS_PHASE_FINISHED && sets_are(&other, 1, 0, 1, 0, 0) && other.matches_played == 12);
    CHECK(other.history[11].added_count > 0 && decks_equal(&other.deck, &run.deck));
    CHECK(sts_run_progress(&other, &settings) == 1 && !sts_run_asks_end(&other, &settings));
    CHECK(sts_run_validate(&other, &g_db, &settings) == STS_RUN_OK && !sts_run_leave_set(&other, NULL, 0));
    /* No: endless, and never asked again. */
    other = run;
    sts_run_go_on(&other, &g_db, &settings);
    CHECK(other.phase == STS_PHASE_READY && other.endless && !sts_run_asks_end(&other, &settings));
    CHECK(play_set_match(&other, &settings, 1, 1, "Momiji") == STS_REWARD_OFFERS);
    CHECK(sets_are(&other, 1, 0, 1, 1, 1) && !asks_on_leaving(&other, &settings));

    /* Dropped: it goes on with the same opponent. Cut off again, it still does not ask. */
    run = dropped;
    CHECK(play_set_match(&run, &settings, 1, 1, "Aya") == STS_REWARD_OFFERS);
    CHECK(sets_are(&run, 0, 0, 0, 13, 5) && sts_run_leave_set(&run, &result, 0));
    CHECK(!sts_run_asks_end(&run, &settings) && !asks_on_leaving(&run, &settings));
    /* Someone else: the set was over, so the run is asked about at this match, with its reward owed. */
    CHECK(play_set_match(&run, &settings, 1, 1, "Momiji") == STS_REWARD_ASK_END);
    CHECK(run.phase == STS_PHASE_ENDING && run.owed_count == 1 && !sts_run_asks_about_set(&run));
    CHECK(run.matches_played == 14 && sets_are(&run, 1, 0, 1, 1, 1));
    other = run;
    sts_run_go_on(&other, &g_db, &settings);
    CHECK(other.phase == STS_PHASE_REWARD && other.offer_count > 0 && other.endless);
    sts_run_end(&run, &settings);
    CHECK(run.phase == STS_PHASE_FINISHED && run.history_count == 14 && !run.history[13].pending);
    CHECK(run.history[13].added_count == 0 && sets_are(&run, 1, 0, 1, 0, 0));

    /* An offer still on screen when the next set begins: the question waits until it is taken. */
    ready_run(&run, &settings, 6, 203);
    CHECK(begin_reward(&run, &g_db, &settings, 1, &out) == STS_RUN_OK && out == STS_REWARD_OFFERS);
    CHECK(sts_run_leave_set(&run, NULL, 0) && !sts_run_asks_end(&run, &settings));
    memset(&result, 0, sizeof result);
    result.won = 1;
    result.rounds_won = 2;
    result.against.online = 1;
    CHECK(sts_run_begin_reward(&run, &g_db, &settings, &result, &out) == STS_RUN_OK && out == STS_REWARD_OFFERS);
    CHECK(sts_run_reward_pick(&run, &g_db, &settings, 0, NULL) == STS_RUN_OK && run.phase == STS_PHASE_ENDING);
    CHECK(run.matches_played == 2 && run.owed_count == 1 && sts_run_validate(&run, &g_db, &settings) == STS_RUN_OK);

    /* Two sets lost: sets won and tied do not count, and the set being played does only while behind. */
    settings.run_ends_count = STS_RUN_COUNTS_LOST;
    settings.run_ends_after = 2;
    ready_run(&run, &settings, 6, 204);
    play_set_match(&run, &settings, 0, 1, "A");
    CHECK(!asks_on_leaving(&run, &settings));
    play_set_match(&run, &settings, 1, 1, "B");
    play_set_match(&run, &settings, 1, 1, "C");
    play_set_match(&run, &settings, 0, 1, "C");
    play_set_match(&run, &settings, 1, 1, "D");
    CHECK(sets_are(&run, 3, 1, 1, 1, 1) && !asks_on_leaving(&run, &settings));
    play_set_match(&run, &settings, 0, 1, "D");
    CHECK(!asks_on_leaving(&run, &settings));
    play_set_match(&run, &settings, 0, 1, "D");
    CHECK(asks_on_leaving(&run, &settings) && sts_run_progress(&run, &settings) == 1);
    settings.run_ends_count = STS_RUN_COUNTS_WON;
    CHECK(!asks_on_leaving(&run, &settings));

    /* New rules count the sets already over, and end a run past its number. A run asked about its last set
     * goes on under rules where it is not. */
    settings.run_ends = STS_RUN_ENDS_NEVER;
    ready_run(&run, &settings, 6, 205);
    play_set_match(&run, &settings, 1, 1, "A");
    play_set_match(&run, &settings, 1, 1, "B");
    play_set_match(&run, &settings, 1, 1, "C");
    settings.run_ends = STS_RUN_ENDS_SETS;
    settings.run_ends_count = STS_RUN_COUNTS_ALL;
    settings.run_ends_after = 3;
    other = run;
    CHECK(sts_run_adopt_rules(&other, &g_db, &settings) == STS_RUN_OK && other.phase == STS_PHASE_READY);
    CHECK(asks_on_leaving(&other, &settings));
    sts_run_leave_set(&other, NULL, 0);
    CHECK(sts_run_asks_end(&other, &settings));
    settings.run_ends_after = 4;
    CHECK(sts_run_adopt_rules(&other, &g_db, &settings) == STS_RUN_OK && other.phase == STS_PHASE_READY);
    settings.run_ends_after = 2;
    CHECK(sts_run_adopt_rules(&run, &g_db, &settings) == STS_RUN_OK && run.phase == STS_PHASE_FINISHED);
}

static int same_cards(const sts_deck *first, const sts_deck *second) {
    sts_deck one = *first;
    sts_deck other = *second;

    sts_deck_sort(&one);
    sts_deck_sort(&other);
    return decks_equal(&one, &other);
}

/* The deck after each match, and before the first, is worked out backwards from the deck now. */
static void test_deck_after(void) {
    static sts_run run;
    static sts_deck seen[5];
    static sts_deck worked_out;
    sts_settings settings;
    sts_reward_outcome out;

    sts_settings_defaults(&settings);
    settings.reward.replace = STS_REPLACE_RANDOM;
    settings.reward.copies_max = 3;
    ready_run(&run, &settings, 11, 120);
    seen[0] = run.deck;
    CHECK(sts_run_deck_after(&run, -1, &worked_out) && same_cards(&worked_out, &seen[0]));
    for (int wau = 0; wau < 4; wau++) {
        CHECK(begin_reward(&run, &g_db, &settings, wau % 2, &out) == STS_RUN_OK && out == STS_REWARD_OFFERS);
        CHECK(sts_run_reward_pick(&run, &g_db, &settings, wau % 3, NULL) == STS_RUN_OK);
        seen[wau + 1] = run.deck;
    }
    for (int wau = -1; wau < 4; wau++)
        CHECK(sts_run_deck_after(&run, wau, &worked_out) && same_cards(&worked_out, &seen[wau + 1]));
    CHECK(!sts_run_deck_after(&run, 4, &worked_out) && !sts_run_deck_after(&run, -2, &worked_out));

    /* A reward still pending has not changed the deck. */
    CHECK(begin_reward(&run, &g_db, &settings, 1, &out) == STS_RUN_OK && out == STS_REWARD_OFFERS);
    CHECK(sts_run_deck_after(&run, 4, &worked_out) && same_cards(&worked_out, &seen[4]));
    CHECK(sts_run_deck_after(&run, -1, &worked_out) && same_cards(&worked_out, &seen[0]));

    /* A history that does not fit the deck is refused. */
    run.history[0].added[0] = 0xFFFF;
    CHECK(!sts_run_deck_after(&run, -1, &worked_out));
}

/* With a set seed, a character's draft is the same every time, whatever the local random bits; other
 * characters and other seeds get other drafts. Without one, the random bits decide. */
static void test_set_seed(void) {
    static sts_run first;
    static sts_run again;
    static sts_run other;
    sts_settings settings;
    sts_settings random_seed;
    int line = 0;

    CHECK(parse_ini("[run]\nseed=OCE2026\n", &settings, &line) == STS_SETTINGS_OK);
    sts_settings_defaults(&random_seed);

    ready_run(&first, &settings, 4, 111);
    ready_run(&again, &settings, 4, 222);
    CHECK(decks_equal(&first.deck, &again.deck) && first.seed == again.seed);
    CHECK(strcmp(first.seed_word, "OCE2026") == 0);
    ready_run(&other, &settings, 5, 111);
    CHECK(!decks_equal(&first.deck, &other.deck));
    CHECK(parse_ini("[run]\nseed=OCE2027\n", &settings, &line) == STS_SETTINGS_OK);
    ready_run(&other, &settings, 4, 111);
    CHECK(!decks_equal(&first.deck, &other.deck));
    ready_run(&first, &random_seed, 4, 111);
    ready_run(&again, &random_seed, 4, 222);
    CHECK(!decks_equal(&first.deck, &again.deck) && strcmp(first.seed_word, again.seed_word) != 0);
}

/* A random run's seed word is easy to read, and typed in as the set seed it gives the same draft
 * back. */
static void test_seed_word(void) {
    static sts_run random_run;
    static sts_run replayed;
    sts_settings settings;
    char rule[64];
    int bad = 0;

    sts_settings_defaults(&settings);
    for (uint64_t bits = 0; bits < 200; bits++) {
        CHECK_EACH(sts_run_start(&random_run, &g_db, &settings, 2, bits * 7919u) == STS_RUN_OK);
        CHECK_EACH(strlen(random_run.seed_word) == 9 && random_run.seed_word[4] == '-');
        bad += strpbrk(random_run.seed_word, "01OI") != NULL;
    }
    CHECK_EACH_DONE();
    CHECK(bad == 0);

    ready_run(&random_run, &settings, 2, 4242);
    snprintf(rule, sizeof rule, "run.seed=%s", random_run.seed_word);
    CHECK(sts_settings_set_rule(&settings, rule) == STS_SETTINGS_OK);
    ready_run(&replayed, &settings, 2, 9999);
    CHECK(decks_equal(&random_run.deck, &replayed.deck) && random_run.seed == replayed.seed
          && strcmp(random_run.seed_word, replayed.seed_word) == 0);
}

/* Copies of id the deck lost between before and after. */
static int lost_copies(const sts_deck *before, const sts_deck *after, uint16_t id) {
    return sts_deck_count_of(before, id) - sts_deck_count_of(after, id);
}

/* When time runs out, what is left to choose is chosen at random, the same way on every restart. */
static void test_reward_time_out(void) {
    static sts_run run;
    static sts_run again;
    sts_settings settings;
    sts_reward_outcome out;
    uint16_t chosen[2];
    int wau;
    int line = 0;

    /* Nothing chosen and the swap is random: an offer is taken at random, as on restart. */
    CHECK(parse_ini("[reward]\nreplacement=random\n", &settings, &line) == STS_SETTINGS_OK);
    ready_run(&run, &settings, 2, 130);
    CHECK(begin_reward(&run, &g_db, &settings, 1, &out) == STS_RUN_OK && out == STS_REWARD_OFFERS);
    again = run;
    CHECK(sts_run_reward_time_out(&run, &g_db, &settings, -1, NULL, 0, -1) == STS_RUN_OK
          && run.phase == STS_PHASE_READY);
    CHECK(sts_run_reward_time_out(&again, &g_db, &settings, -1, NULL, 0, -1) == STS_RUN_OK);
    CHECK(decks_equal(&run.deck, &again.deck) && run.history[0].added_count >= 1);
    CHECK(sts_run_reward_time_out(&run, &g_db, &settings, -1, NULL, 0, -1) == STS_RUN_WRONG_PHASE);

    /* By choice, two copies: one card chosen before time ran out leaves, and a random one with it. */
    CHECK(parse_ini("[reward]\nreplacement=choose\ncopies_min=2\ncopies_max=2\n", &settings, &line) == STS_SETTINGS_OK);
    ready_run(&run, &settings, 2, 131);
    CHECK(begin_reward(&run, &g_db, &settings, 1, &out) == STS_RUN_OK && out == STS_REWARD_OFFERS);
    sts_offer offer = run.offers[1];
    wau = 0;
    while (wau < run.deck.count && run.deck.ids[wau] == offer.id)
        wau++;
    chosen[0] = run.deck.ids[wau];
    sts_deck before = run.deck;
    again = run;
    /* The card coming in cannot be one of those chosen, and nothing changes. */
    chosen[1] = offer.id;
    CHECK(sts_run_reward_time_out(&again, &g_db, &settings, 1, chosen + 1, 1, -1) == STS_RUN_BAD_CHOICE);
    CHECK(again.phase == STS_PHASE_REWARD && decks_equal(&again.deck, &before));
    CHECK(sts_run_reward_time_out(&run, &g_db, &settings, 1, chosen, 1, -1) == STS_RUN_OK
          && run.phase == STS_PHASE_READY);
    CHECK(run.deck.count == before.count && lost_copies(&before, &run.deck, chosen[0]) >= 1);
    CHECK(sts_deck_count_of(&run.deck, offer.id) == sts_deck_count_of(&before, offer.id) + 2);
    int lost = 0;
    for (wau = 0; wau < run.history[0].removed_count; wau++)
        lost += run.history[0].removed[wau] != offer.id;
    CHECK(lost == 2 && run.history[0].removed_count == 2);

    /* Nothing chosen: two random cards leave, never the one coming in. */
    for (wau = 0; wau < 20; wau++) {
        ready_run(&run, &settings, 2, (uint64_t)(140 + wau));
        CHECK_EACH(begin_reward(&run, &g_db, &settings, 1, &out) == STS_RUN_OK);
        offer = run.offers[0];
        before = run.deck;
        CHECK_EACH(sts_run_reward_time_out(&run, &g_db, &settings, 0, NULL, 0, -1) == STS_RUN_OK);
        CHECK_EACH(sts_deck_count_of(&run.deck, offer.id) == sts_deck_count_of(&before, offer.id) + 2);
        CHECK_EACH(sts_deck_validate(&run.deck, &settings.rules, NULL) == STS_DECK_OK);
    }
    CHECK_EACH_DONE();

    /* By type: the type chosen leaves, or a random type that can. */
    CHECK(parse_ini("[reward]\nreplacement=by_type\ncopies_max=1\n", &settings, &line) == STS_SETTINGS_OK);
    for (wau = 0; wau < 20; wau++) {
        int type = (wau % 2) ? -1 : STS_CARD_SYSTEM;

        ready_run(&run, &settings, 2, (uint64_t)(160 + wau));
        CHECK_EACH(begin_reward(&run, &g_db, &settings, 1, &out) == STS_RUN_OK);
        CHECK_EACH(sts_run_reward_time_out(&run, &g_db, &settings, -1, NULL, 0, type) == STS_RUN_OK);
        CHECK_EACH(run.phase == STS_PHASE_READY && run.history[0].removed_count == 1);
        if (type >= 0) {
            const sts_card *card = sts_card_db_find(&g_db, 2, run.history[0].removed[0]);
            CHECK_EACH(card && (int)card->type == type);
        }
    }
    CHECK_EACH_DONE();
}

/* A pick made at random keeps the offers it was made from, for the screen to show, but only until the
 * run is saved; and drawing the time-out's offer first picks the one the time-out would. */
static void test_roulette_picks(void) {
    static sts_run run;
    static sts_run again;
    static sts_run loaded;
    sts_settings settings;
    sts_reward_outcome out;
    int line = 0;

    CHECK(parse_ini("[reward]\noffer_pick=random\n", &settings, &line) == STS_SETTINGS_OK);
    ready_run(&run, &settings, 8, 180);
    CHECK(run.rolled_count == 0);
    CHECK(begin_reward(&run, &g_db, &settings, 1, &out) == STS_RUN_OK && out == STS_REWARD_OFFERS);
    CHECK(run.offer_count == 1 && run.rolled_count == 3 && run.rolled_pick >= 0 && run.rolled_pick < 3
          && run.rolled[run.rolled_pick].id == run.offers[0].id
          && run.rolled[run.rolled_pick].copies == run.offers[0].copies);
    CHECK(save_and_load(&run, &loaded) && loaded.rolled_count == 0);

    /* The swap that makes itself keeps them too, and the next match starts afresh. */
    CHECK(parse_ini("[reward]\noffer_pick=random\nreplacement=random\n", &settings, &line) == STS_SETTINGS_OK);
    ready_run(&run, &settings, 8, 181);
    CHECK(begin_reward(&run, &g_db, &settings, 1, &out) == STS_RUN_OK && out == STS_REWARD_AUTO);
    CHECK(run.offer_count == 0 && run.rolled_count == 3 && run.rolled_pick >= 0 && run.rolled_pick < 3
          && run.history[0].added[0] == run.rolled[run.rolled_pick].id);
    settings.who_picks = STS_WHO_WINNER;
    CHECK(begin_reward(&run, &g_db, &settings, 0, &out) == STS_RUN_OK && out == STS_REWARD_NONE
          && run.rolled_count == 0);

    /* With a choice to make there is nothing rolled. */
    sts_settings_defaults(&settings);
    ready_run(&run, &settings, 8, 182);
    CHECK(begin_reward(&run, &g_db, &settings, 1, &out) == STS_RUN_OK && run.offer_count == 3 && run.rolled_count == 0);

    /* The time-out's offer, drawn first, is the one it would draw itself. */
    settings.reward.replace = STS_REPLACE_RANDOM;
    ready_run(&run, &settings, 8, 183);
    CHECK(begin_reward(&run, &g_db, &settings, 1, &out) == STS_RUN_OK);
    again = run;
    int index = sts_run_random_offer(&run);
    CHECK(index >= 0 && index < 3);
    CHECK(sts_run_reward_time_out(&run, &g_db, &settings, index, NULL, 0, -1) == STS_RUN_OK);
    CHECK(sts_run_reward_time_out(&again, &g_db, &settings, -1, NULL, 0, -1) == STS_RUN_OK);
    CHECK(decks_equal(&run.deck, &again.deck) && run.rng.state == again.rng.state);
}

void test_run_save(void) {
    static sts_run run;

    test_reward_time_out();
    test_roulette_picks();

    test_set_seed();
    test_seed_word();

    test_run_ends_after_matches();
    test_run_ends_after_wins_or_losses();
    test_sets();
    test_run_ends_after_sets();
    test_deck_after();

    test_history();
    test_saved_rules();

    test_save_round_trip(&run);
    test_save_limits(&run);
    test_save_text(&run);
    test_save_validation(&run);
    test_save_files(&run);
}

/* ---------- reroll, pin, ban and skip ---------- */

#define RANDOM_REMOVAL "[reward]\nreplacement=random\n"

static int tier_of_offer(const sts_run *run, int index) {
    return sts_card_tier(sts_card_db_find(&g_db, run->character, run->offers[index].id));
}

static int offered(const sts_run *run, uint16_t id) {
    for (int wau = 0; wau < run->offer_count; wau++)
        if (run->offers[wau].id == id)
            return 1;
    return 0;
}

static int copies_offered(const sts_run *run) {
    int total = 0;

    for (int wau = 0; wau < run->offer_count; wau++)
        total += run->offers[wau].copies;
    return total;
}

/* 1 if the deck cannot hold any more copies of the card than this offer gives. */
static int gives_all_that_fit(const sts_run *run, int index, const sts_settings *settings) {
    return sts_deck_count_of(&run->deck, run->offers[index].id) + run->offers[index].copies
        == settings->rules.copy_limit;
}

/* A run whose first reward is on screen. */
static void run_with_offers(sts_run *run, const sts_settings *settings, int character, uint64_t seed) {
    sts_reward_outcome out;

    ready_run(run, settings, character, seed);
    CHECK_EACH(begin_reward(run, &g_db, settings, 1, &out) == STS_RUN_OK && out == STS_REWARD_OFFERS);
}

static void next_reward(sts_run *run, const sts_settings *settings) {
    sts_reward_outcome out;

    CHECK_EACH(begin_reward(run, &g_db, settings, 1, &out) == STS_RUN_OK && out == STS_REWARD_OFFERS);
}

/* Only for a reward the player chooses from. */
static void test_actions_allowed(void) {
    static sts_run run;
    static sts_run before;
    sts_settings settings;
    int line = 0;

    sts_settings_defaults(&settings);
    run_with_offers(&run, &settings, 3, 5);
    CHECK(sts_run_can_use_action(&run, &settings, STS_ACTION_REROLL, -1)
          && sts_run_can_use_action(&run, &settings, STS_ACTION_SKIP, -1));
    for (int action = STS_ACTION_PIN; action <= STS_ACTION_BAN; action++) {
        CHECK(sts_run_can_use_action(&run, &settings, (sts_reward_action)action, 0));
        CHECK(!sts_run_can_use_action(&run, &settings, (sts_reward_action)action, -1)
              && !sts_run_can_use_action(&run, &settings, (sts_reward_action)action, run.offer_count));
    }

    /* Not while drafting, nor with no offers. */
    CHECK(sts_run_start(&run, &g_db, &settings, 3, 5) == STS_RUN_OK);
    CHECK(sts_run_use_action(&run, &g_db, &settings, STS_ACTION_REROLL, 0) == STS_RUN_WRONG_PHASE);
    ready_run(&run, &settings, 3, 5);
    CHECK(sts_run_use_action(&run, &g_db, &settings, STS_ACTION_PIN, 0) == STS_RUN_WRONG_PHASE);

    /* Random offers turn them all off. */
    CHECK(parse_ini("[reward]\noffer_pick=random\n", &settings, &line) == STS_SETTINGS_OK);
    run_with_offers(&run, &settings, 3, 5);
    before = run;
    for (int action = 0; action < STS_ACTION_COUNT; action++) {
        CHECK(!sts_run_can_use_action(&run, &settings, (sts_reward_action)action, 0));
        CHECK(sts_run_use_action(&run, &g_db, &settings, (sts_reward_action)action, 0) == STS_RUN_BAD_ARGUMENT);
    }
    CHECK(runs_equal(&run, &before));
}

/* Each once per run, on one reward or spread over several. */
static void test_actions_once(void) {
    static sts_run run;
    static sts_run loaded;
    sts_settings settings;
    int line = 0;

    CHECK(parse_ini(RANDOM_REMOVAL, &settings, &line) == STS_SETTINGS_OK);
    run_with_offers(&run, &settings, 6, 11);
    for (int used = 0; used < STS_ACTION_COUNT; used++) {
        CHECK(sts_run_use_action(&run, &g_db, &settings, (sts_reward_action)used, 0) == STS_RUN_OK);
        CHECK(sts_run_validate(&run, &g_db, &settings) == STS_RUN_OK);
        /* A restart does not give it back. */
        CHECK(save_and_load(&run, &loaded) && runs_equal(&run, &loaded));
        run = loaded;
        /* Taking the pinned card does not allow another pin. Skipping has ended the reward by itself. */
        if (used != STS_ACTION_SKIP) {
            int pinned = sts_run_pinned_offer(&run);
            CHECK(sts_run_reward_pick(&run, &g_db, &settings, pinned >= 0 ? pinned : 0, NULL) == STS_RUN_OK);
        }
        next_reward(&run, &settings);
        for (int action = 0; action < STS_ACTION_COUNT; action++)
            CHECK(sts_run_can_use_action(&run, &settings, (sts_reward_action)action, 0) == (action > used));
    }
    CHECK(run.pinned.copies == 0);

    /* A new run has them all again. */
    run_with_offers(&run, &settings, 6, 12);
    for (int action = 0; action < STS_ACTION_COUNT; action++)
        CHECK(sts_run_can_use_action(&run, &settings, (sts_reward_action)action, 0));
}

/* A skip ends the reward with the deck as it was, and goes on as taking one does. */
static void test_skip(void) {
    static sts_run run;
    static sts_run before;
    sts_settings settings;
    sts_reward_outcome out;
    int line = 0;

    CHECK(parse_ini(RANDOM_REMOVAL, &settings, &line) == STS_SETTINGS_OK);
    run_with_offers(&run, &settings, 4, 21);
    CHECK(sts_run_use_action(&run, &g_db, &settings, STS_ACTION_PIN, 0) == STS_RUN_OK);
    before = run;
    CHECK(sts_run_use_action(&run, &g_db, &settings, STS_ACTION_SKIP, -1) == STS_RUN_OK);
    CHECK(run.phase == STS_PHASE_READY && run.offer_count == 0 && run.offer_frames == 0);
    CHECK(decks_equal(&run.deck, &before.deck) && run.times_used[STS_ACTION_SKIP] == 1);
    CHECK(run.history_count == 1 && !run.history[0].pending && run.history[0].added_count == 0
          && run.history[0].removed_count == 0);
    CHECK(sts_run_validate(&run, &g_db, &settings) == STS_RUN_OK);
    /* The pinned card waits for the next reward. */
    next_reward(&run, &settings);
    CHECK(sts_run_pinned_offer(&run) == 3 && run.pinned.id == before.pinned.id);

    /* An owed reward comes up after it. */
    run_with_offers(&run, &settings, 4, 22);
    CHECK(begin_reward(&run, &g_db, &settings, 0, &out) == STS_RUN_OK && run.owed_count == 1);
    CHECK(sts_run_use_action(&run, &g_db, &settings, STS_ACTION_SKIP, 0) == STS_RUN_OK);
    CHECK(run.phase == STS_PHASE_REWARD && run.owed_count == 0 && run.offer_count == 3);
    CHECK(!run.history[0].pending && run.history[1].pending);
    CHECK(!sts_run_can_use_action(&run, &settings, STS_ACTION_SKIP, 0));

    /* So does the question at the end of the run. */
    CHECK(parse_ini(RANDOM_REMOVAL "[run]\nends=matches\nends_count=all\nends_after=2\n", &settings, &line)
          == STS_SETTINGS_OK);
    run_with_offers(&run, &settings, 4, 23);
    CHECK(begin_reward(&run, &g_db, &settings, 1, &out) == STS_RUN_OK && run.owed_count == 1);
    CHECK(sts_run_use_action(&run, &g_db, &settings, STS_ACTION_SKIP, 0) == STS_RUN_OK);
    CHECK(run.phase == STS_PHASE_ENDING && sts_run_validate(&run, &g_db, &settings) == STS_RUN_OK);
}

/* Deck manipulation is a setting: once per run by default, or never. */
static void test_action_use_setting(void) {
    static sts_run run;
    static sts_run before;
    sts_settings never;
    sts_settings once;
    int line = 0;

    CHECK(parse_ini(RANDOM_REMOVAL, &once, &line) == STS_SETTINGS_OK && once.action_use == STS_USE_ONCE);
    CHECK(parse_ini(RANDOM_REMOVAL "deck_manipulation=always\n", &never, &line) == STS_SETTINGS_BAD_VALUE);
    CHECK(parse_ini(RANDOM_REMOVAL "deck_manipulation=never\n", &never, &line) == STS_SETTINGS_OK);

    run_with_offers(&run, &never, 4, 21);
    before = run;
    for (int action = 0; action < STS_ACTION_COUNT; action++) {
        CHECK(!sts_run_can_use_action(&run, &never, (sts_reward_action)action, 0));
        CHECK(sts_run_use_action(&run, &g_db, &never, (sts_reward_action)action, 0) == STS_RUN_BAD_ARGUMENT);
    }
    CHECK(runs_equal(&run, &before));

    /* A card pinned before the rules turn them off can still be taken. */
    CHECK(sts_run_use_action(&run, &g_db, &once, STS_ACTION_PIN, 0) == STS_RUN_OK);
    CHECK(sts_run_adopt_rules(&run, &g_db, &never) == STS_RUN_OK);
    CHECK(sts_run_reward_pick(&run, &g_db, &never, 0, NULL) == STS_RUN_OK);
    next_reward(&run, &never);
    int index = sts_run_pinned_offer(&run);
    CHECK(index > 0 && sts_run_reward_pick(&run, &g_db, &never, index, NULL) == STS_RUN_OK);
    CHECK(run.pinned.copies == 0);
}

/* All but the skip on one reward, in every order: the banned card and the one set aside stay off it, and the
 * pinned one comes back with the next. */
static void test_actions_together(void) {
    static const sts_reward_action orders[6][3] = {
        { STS_ACTION_REROLL, STS_ACTION_BAN, STS_ACTION_PIN }, { STS_ACTION_REROLL, STS_ACTION_PIN, STS_ACTION_BAN },
        { STS_ACTION_BAN, STS_ACTION_REROLL, STS_ACTION_PIN }, { STS_ACTION_BAN, STS_ACTION_PIN, STS_ACTION_REROLL },
        { STS_ACTION_PIN, STS_ACTION_REROLL, STS_ACTION_BAN }, { STS_ACTION_PIN, STS_ACTION_BAN, STS_ACTION_REROLL }
    };
    static sts_run run;
    static sts_run loaded;
    sts_settings settings;
    int line = 0;

    CHECK(parse_ini(RANDOM_REMOVAL, &settings, &line) == STS_SETTINGS_OK);
    for (int seed = 0; seed < 120; seed++) {
        run_with_offers(&run, &settings, seed % STS_NUM_CHARACTERS, (uint64_t)seed);
        int tier = tier_of_offer(&run, 0);

        for (int step = 0; step < 3; step++) {
            CHECK_EACH(sts_run_use_action(&run, &g_db, &settings, orders[seed % 6][step], 1) == STS_RUN_OK);
            CHECK_EACH(sts_run_validate(&run, &g_db, &settings) == STS_RUN_OK);
            CHECK_EACH(run.offer_count == (run.pinned.copies > 0 ? 2 : 3));
            for (int wau = 0; wau < run.offer_count; wau++) {
                CHECK_EACH(tier_of_offer(&run, wau) == tier);
                CHECK_EACH(run.pinned.copies == 0 || run.offers[wau].id != run.pinned.id);
            }
        }
        CHECK_EACH(!offered(&run, run.banned_id) && run.pinned.id != run.banned_id);
        CHECK_EACH(save_and_load(&run, &loaded) && runs_equal(&run, &loaded));
        CHECK_EACH(sts_run_reward_pick(&run, &g_db, &settings, 0, NULL) == STS_RUN_OK);
        next_reward(&run, &settings);
        CHECK_EACH(run.offer_count == 4 && sts_run_pinned_offer(&run) == 3);
    }
    CHECK_EACH_DONE();
}

/* A reroll gives other cards of the same tier, with the same total of copies. */
static void test_reroll(void) {
    static sts_run run;
    static sts_run before;
    sts_settings settings;
    int line = 0;
    int tiers_seen[STS_TIER_COUNT] = {0};

    CHECK(parse_ini(RANDOM_REMOVAL, &settings, &line) == STS_SETTINGS_OK);
    for (int seed = 0; seed < 400; seed++) {
        run_with_offers(&run, &settings, seed % STS_NUM_CHARACTERS, (uint64_t)seed);
        /* The tier comes from the match, so vary that too. */
        for (int match = 0; match < seed % 7; match++) {
            CHECK_EACH(sts_run_reward_pick(&run, &g_db, &settings, 0, NULL) == STS_RUN_OK);
            next_reward(&run, &settings);
        }
        run.offer_frames = 600;
        before = run;
        CHECK_EACH(sts_run_use_action(&run, &g_db, &settings, STS_ACTION_REROLL, -1) == STS_RUN_OK);
        CHECK_EACH(run.offer_count == before.offer_count && run.offer_frames == 600);
        CHECK_EACH(decks_equal(&run.deck, &before.deck) && run.phase == STS_PHASE_REWARD);
        /* The same total, or less only when no offer can give more. */
        int fewer = copies_offered(&before) - copies_offered(&run);
        CHECK_EACH(fewer >= 0);
        for (int wau = 0; wau < run.offer_count; wau++) {
            CHECK_EACH(fewer == 0 || gives_all_that_fit(&run, wau, &settings));
            CHECK_EACH(!offered(&before, run.offers[wau].id));
            CHECK_EACH(tier_of_offer(&run, wau) == tier_of_offer(&before, 0));
        }
        tiers_seen[tier_of_offer(&run, 0)]++;
    }
    CHECK_EACH_DONE();
    CHECK(tiers_seen[0] > 0 && tiers_seen[1] > 0 && tiers_seen[2] > 0);

    /* One of each stays one of each. */
    CHECK(parse_ini(RANDOM_REMOVAL "card_types=one_of_each\n", &settings, &line) == STS_SETTINGS_OK);
    for (int character = 0; character < STS_NUM_CHARACTERS; character++) {
        run_with_offers(&run, &settings, character, 4);
        before = run;
        CHECK_EACH(sts_run_use_action(&run, &g_db, &settings, STS_ACTION_REROLL, 0) == STS_RUN_OK);
        for (int wau = 0; wau < run.offer_count; wau++)
            CHECK_EACH(run.offers[wau].type == before.offers[wau].type);
    }
    CHECK_EACH_DONE();
}

/* A ban puts another card of the same tier and copies in the card's place, and it never comes back. */
static void test_ban(void) {
    static sts_run run;
    static sts_run before;
    sts_settings settings;
    int line = 0;

    CHECK(parse_ini(RANDOM_REMOVAL, &settings, &line) == STS_SETTINGS_OK);
    for (int seed = 0; seed < 60; seed++) {
        int index = seed % 3;

        run_with_offers(&run, &settings, seed % STS_NUM_CHARACTERS, (uint64_t)seed);
        before = run;
        CHECK_EACH(sts_run_use_action(&run, &g_db, &settings, STS_ACTION_BAN, index) == STS_RUN_OK);
        CHECK_EACH(run.banned_id == before.offers[index].id && run.offer_count == before.offer_count);
        CHECK_EACH(decks_equal(&run.deck, &before.deck));
        for (int wau = 0; wau < run.offer_count; wau++)
            if (wau != index)
                CHECK_EACH(run.offers[wau].id == before.offers[wau].id
                           && run.offers[wau].copies == before.offers[wau].copies);
        CHECK_EACH(!offered(&before, run.offers[index].id));
        CHECK_EACH(tier_of_offer(&run, index) == tier_of_offer(&before, index));
        CHECK_EACH(run.offers[index].copies == before.offers[index].copies
                   || (run.offers[index].copies < before.offers[index].copies
                       && gives_all_that_fit(&run, index, &settings)));
        for (int match = 0; match < 40; match++) {
            CHECK_EACH(!offered(&run, run.banned_id));
            CHECK_EACH(sts_run_reward_pick(&run, &g_db, &settings, match % run.offer_count, NULL) == STS_RUN_OK);
            next_reward(&run, &settings);
        }
    }
    CHECK_EACH_DONE();

    /* A save that offers the banned card is refused. */
    run.offers[0].id = run.banned_id;
    run.offers[0].type = sts_card_db_find(&g_db, run.character, run.banned_id)->type;
    CHECK(sts_run_validate(&run, &g_db, &settings) == STS_RUN_ILLEGAL);
}

/* A pinned offer leaves the screen, then comes last in each later reward, until taken. */
static void test_pin(void) {
    static sts_run run;
    static sts_run loaded;
    static sts_run before;
    sts_settings settings;
    int line = 0;

    CHECK(parse_ini(RANDOM_REMOVAL, &settings, &line) == STS_SETTINGS_OK);
    for (int seed = 0; seed < 60; seed++) {
        int shown = 0;

        run_with_offers(&run, &settings, seed % STS_NUM_CHARACTERS, (uint64_t)seed);
        sts_offer pinned = run.offers[1];
        CHECK_EACH(sts_run_use_action(&run, &g_db, &settings, STS_ACTION_PIN, 1) == STS_RUN_OK);
        CHECK_EACH(run.offer_count == 2 && !offered(&run, pinned.id) && sts_run_pinned_offer(&run) == -1);
        CHECK_EACH(run.pinned.id == pinned.id && run.pinned.copies == pinned.copies);
        for (int match = 0; match < 10; match++) {
            CHECK_EACH(sts_run_reward_pick(&run, &g_db, &settings, 0, NULL) == STS_RUN_OK);
            next_reward(&run, &settings);
            CHECK_EACH(sts_run_validate(&run, &g_db, &settings) == STS_RUN_OK);
            CHECK_EACH(save_and_load(&run, &loaded) && runs_equal(&run, &loaded));
            /* The deck has not gained any of it, so all its copies always fit. */
            int index = sts_run_pinned_offer(&run);
            CHECK_EACH(index == 3 && run.offer_count == 4 && run.offers[3].copies == pinned.copies);
            shown += index == 3;
            CHECK_EACH(!sts_run_can_use_action(&run, &settings, STS_ACTION_BAN, index));
        }
        CHECK_EACH(shown == 10);

        /* A reroll or a ban leaves it there. */
        before = run;
        sts_reward_action other = seed % 2 ? STS_ACTION_REROLL : STS_ACTION_BAN;
        CHECK_EACH(sts_run_use_action(&run, &g_db, &settings, other, 0) == STS_RUN_OK);
        CHECK_EACH(run.offer_count == 4 && sts_run_pinned_offer(&run) == 3);
        CHECK_EACH(run.offers[0].id != before.offers[0].id);

        /* Taking it uses up the reward and the pin. */
        int had = sts_deck_count_of(&run.deck, pinned.id);
        CHECK_EACH(sts_run_reward_pick(&run, &g_db, &settings, 3, NULL) == STS_RUN_OK);
        CHECK_EACH(sts_deck_count_of(&run.deck, pinned.id) == had + pinned.copies);
        CHECK_EACH(run.pinned.copies == 0 && run.phase == STS_PHASE_READY);
        next_reward(&run, &settings);
        CHECK_EACH(run.offer_count == 3 && sts_run_pinned_offer(&run) == -1);
    }
    CHECK_EACH_DONE();

    /* Copies that no longer fit are left out, and with none that fit, the pin waits. */
    run_with_offers(&run, &settings, 2, 9);
    uint16_t id = run.offers[0].id;
    run.offers[0].copies = 3;
    CHECK(sts_run_use_action(&run, &g_db, &settings, STS_ACTION_PIN, 0) == STS_RUN_OK);
    CHECK(sts_run_reward_pick(&run, &g_db, &settings, 0, NULL) == STS_RUN_OK);
    for (int copies = 2; copies <= 4; copies += 2) {
        for (int wau = 0; wau < run.deck.count && sts_deck_count_of(&run.deck, id) < copies; wau++)
            run.deck.ids[wau] = id;
        next_reward(&run, &settings);
        int index = sts_run_pinned_offer(&run);
        CHECK(copies == 2 ? index == 3 && run.offers[index].copies == 2 : index == -1 && run.offer_count == 3);
        CHECK(run.pinned.copies == 3);
        CHECK(sts_run_reward_pick(&run, &g_db, &settings, 0, NULL) == STS_RUN_OK);
    }

    /* The only offer cannot be pinned, as one must be left to take. */
    settings.reward.offer_count = 1;
    run_with_offers(&run, &settings, 2, 9);
    CHECK(run.offer_count == 1 && !sts_run_can_use_action(&run, &settings, STS_ACTION_PIN, 0));
    CHECK(sts_run_can_use_action(&run, &settings, STS_ACTION_BAN, 0));
}

void test_run_actions(void) {
    test_actions_allowed();
    test_actions_once();
    test_skip();
    test_action_use_setting();
    test_actions_together();
    test_reroll();
    test_ban();
    test_pin();
}

/* The first card type in mask (system, then skill), or spell if it has neither. */
static int first_type_in(unsigned mask) {
    if (mask & STS_TYPE_BIT(STS_CARD_SYSTEM))
        return STS_CARD_SYSTEM;
    if (mask & STS_TYPE_BIT(STS_CARD_SKILL))
        return STS_CARD_SKILL;
    return STS_CARD_SPELL;
}

/* A whole run, saved and reloaded after every step, stays legal in every mode. */
void test_run_endurance(void) {
    static const char *const inis[] = {
        "",
        "[reward]\nreplacement=by_type\n",
        "[reward]\nreplacement=random\ncopies_max=4\n",
        "[reward]\noffer_pick=random\nreplacement=random\ncopies_max=4\n",
        "[reward]\nwho_picks=loser\nreplacement=random\n",
        "[deck]\nsize_min=15\nsize_max=30\n[reward]\nmode=add\ncopies_max=4\n",
        "[deck]\nsize_min=15\nsize_max=30\n[reward]\nmode=remove\ncopies_max=3\n",
        "[reward]\nreplacement=random\ncard_types=mostly_spell\ncopies_min=2\ncopies_max=2\n",
    };
    static sts_run run;
    static char text[STS_RUN_TEXT_MAX];
    sts_settings settings;
    sts_rng dice;
    int line = 0;
    int violations = 0;
    int stuck = 0;

    sts_rng_seed(&dice, 77, 77);
    for (size_t wau = 0; wau < sizeof inis / sizeof inis[0]; wau++) {
        CHECK(parse_ini(inis[wau], &settings, &line) == STS_SETTINGS_OK);
        CHECK(sts_settings_validate(&settings) == NULL);
        for (int character = 0; character < STS_NUM_CHARACTERS; character++) {
            uint64_t seed = (uint64_t)(wau * 100 + (size_t)character);
            if (sts_run_start(&run, &g_db, &settings, character, seed) != STS_RUN_OK)
                stuck++;
            if (finish_draft(&run, &settings) != STS_RUN_OK) stuck++;
            for (int match = 0; match < 60; match++) {
                sts_reward_outcome out;
                sts_replace_choice choice;
                uint16_t remove_ids[4];

                if (begin_reward(&run, &g_db, &settings, match & 1, &out) != STS_RUN_OK)
                    violations++;

                /* Quit and reload with offers on screen. */
                size_t count = sts_run_serialize(&run, text, sizeof text);
                if (!count || sts_run_parse(text, count, &run) != STS_RUN_OK
                    || sts_run_validate(&run, &g_db, &settings) != STS_RUN_OK)
                    violations++;

                if (out == STS_REWARD_OFFERS) {
                    int idx = (int)sts_rng_below(&dice, (uint32_t)run.offer_count);
                    memset(&choice, 0, sizeof choice);
                    if (settings.reward.replace == STS_REPLACE_CHOOSE) {
                        choice.remove_ids = remove_ids;
                        choice.remove_count = run.offers[idx].copies;
                        for (int k = 0, deck_position = 0; k < choice.remove_count; deck_position++)
                            if (run.deck.ids[deck_position] != run.offers[idx].id)
                                remove_ids[k++] = run.deck.ids[deck_position];
                    } else if (settings.reward.replace == STS_REPLACE_BY_TYPE) {
                        unsigned mask = sts_replace_types_available(&g_db, character, &run.deck, run.offers[idx].id,
                                                                run.offers[idx].copies);
                        choice.type = first_type_in(mask);
                    }
                    if (sts_run_reward_pick(&run, &g_db, &settings, idx, &choice) != STS_RUN_OK)
                        violations++;
                }
                if (sts_deck_validate(&run.deck, &settings.rules, NULL) != STS_DECK_OK
                    || !sts_deck_cards_legal(&g_db, character, &run.deck, NULL))
                    violations++;
            }
        }
    }
    CHECK(stuck == 0);
    CHECK(violations == 0);
}

/* A run moved onto new rules: kept when it can be, refused when its deck cannot follow. */
void test_run_adopt_rules(void) {
    static sts_run run;
    static sts_run before;
    sts_settings settings;
    sts_settings changed;
    sts_reward_outcome out;
    int line = 0;

    sts_settings_defaults(&settings);
    CHECK(settings.allow_rule_changes == 0);

    /* The setting parses, and how a rule change is treated is not itself a rule. */
    CHECK(parse_ini("[run]\nallow_rule_changes=true\n", &changed, &line) == STS_SETTINGS_OK);
    CHECK(changed.allow_rule_changes == 1);
    CHECK(sts_settings_hash(&changed) == sts_settings_hash(&settings));
    CHECK(parse_ini("[run]\nallow_rule_changes=1\n", &changed, &line) == STS_SETTINGS_BAD_VALUE);
    CHECK(parse_ini("[run]\nnope=true\n", &changed, &line) == STS_SETTINGS_UNKNOWN_KEY);

    /* A ready run continues under compatible rules and then validates. */
    ready_run(&run, &settings, 0, 51);
    before = run;
    changed = settings;
    changed.reward.replace = STS_REPLACE_RANDOM;
    CHECK(sts_run_validate(&run, &g_db, &changed) == STS_RUN_SETTINGS_CHANGED);
    CHECK(sts_run_adopt_rules(&run, &g_db, &changed) == STS_RUN_OK);
    CHECK(sts_run_validate(&run, &g_db, &changed) == STS_RUN_OK);
    CHECK(decks_equal(&run.deck, &before.deck) && run.phase == STS_PHASE_READY);

    /* A deck that breaks the new rules is refused, and nothing changes. */
    run = before;
    changed = settings;
    changed.rules.deck_min = 25;
    changed.rules.deck_max = 25;
    CHECK(sts_run_adopt_rules(&run, &g_db, &changed) == STS_RUN_ILLEGAL);
    CHECK(run.settings_hash == before.settings_hash);

    /* Offers that are still possible stay, whatever else changed: no free reroll. */
    run = before;
    CHECK(begin_reward(&run, &g_db, &settings, 1, &out) == STS_RUN_OK && out == STS_REWARD_OFFERS);
    before = run;
    changed = settings;
    changed.reward.replace = STS_REPLACE_RANDOM;
    CHECK(sts_run_adopt_rules(&run, &g_db, &changed) == STS_RUN_OK);
    CHECK(run.phase == STS_PHASE_REWARD && run.offer_count == before.offer_count);
    for (int wau = 0; wau < run.offer_count; wau++)
        CHECK(run.offers[wau].id == before.offers[wau].id && run.offers[wau].copies == before.offers[wau].copies);
    CHECK(run.rng.state == before.rng.state);

    /* Offers that are no longer possible are rolled again under the new rules. */
    run = before;
    changed = settings;
    changed.reward.copies_min = 2;
    changed.reward.copies_max = 2;
    CHECK(sts_run_adopt_rules(&run, &g_db, &changed) == STS_RUN_OK);
    CHECK(run.phase == STS_PHASE_REWARD && run.offer_count == 3);
    for (int wau = 0; wau < run.offer_count; wau++)
        CHECK(run.offers[wau].copies == 2);

    /* A type no longer allowed also rolls again. */
    run = before;
    changed = settings;
    changed.reward.type_mask = STS_TYPE_BIT(STS_CARD_SPELL);
    CHECK(sts_run_adopt_rules(&run, &g_db, &changed) == STS_RUN_OK);
    for (int wau = 0; wau < run.offer_count; wau++)
        CHECK(run.offers[wau].type == STS_CARD_SPELL);

    /* A waiting reward under rules with no rewards at all simply ends. */
    run = before;
    changed = settings;
    changed.reward.mode = STS_REWARD_SKIP;
    CHECK(sts_run_adopt_rules(&run, &g_db, &changed) == STS_RUN_OK);
    CHECK(run.phase == STS_PHASE_READY && run.offer_count == 0);
    CHECK(sts_run_validate(&run, &g_db, &changed) == STS_RUN_OK);

    /* A draft in progress follows the new draft rules. */
    CHECK(sts_run_start(&run, &g_db, &settings, 3, 61) == STS_RUN_OK);
    for (int wau = 0; wau < 5; wau++)
        CHECK(sts_run_draft_pick(&run, &g_db, &settings, 0) == STS_RUN_OK);
    changed = settings;
    changed.draft.offer_count = 3;
    changed.draft.type_mask = STS_TYPE_BIT(STS_CARD_SKILL);
    CHECK(sts_run_adopt_rules(&run, &g_db, &changed) == STS_RUN_OK);
    CHECK(run.phase == STS_PHASE_DRAFT && run.picks_done == 5);
    for (int wau = 0; wau < run.offer_count; wau++)
        CHECK(run.offers[wau].type == STS_CARD_SKILL);
    CHECK(finish_draft(&run, &changed) == STS_RUN_OK);
    CHECK(sts_deck_validate(&run.deck, &changed.rules, NULL) == STS_DECK_OK);
}

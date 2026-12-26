/* Tests: Offer generation, and applying a taken offer. */
#include "test_util.h"

/* sts_offer_generate with the shared card table. */
static int generate_offers(int character, const sts_deck *deck, const sts_rules *rules,
                           const sts_offer_settings *offer_settings, sts_rng *rng, sts_offer *out, int max_out) {
    sts_offer_context context = { .db = &g_db, .character = character, .deck = deck, .rules = rules,
                                  .settings = offer_settings };
    return sts_offer_generate(&context, rng, out, max_out);
}

/* sts_offer_is_valid with the shared card table. */
static int offer_is_valid(int character, const sts_deck *deck, const sts_rules *rules,
                          const sts_offer_settings *offer_settings, const sts_offer *offer) {
    sts_offer_context context = { .db = &g_db, .character = character, .deck = deck, .rules = rules,
                                  .settings = offer_settings };
    return sts_offer_is_valid(&context, offer);
}

void test_offer_basics(void) {
    sts_rules rules = sts_rules_vanilla();
    sts_offer_settings offer_settings = add_settings();
    sts_offer offer[8];
    sts_offer second_offers[8];
    sts_deck deck;
    sts_rng rng;
    sts_rng rng2;

    /* Three distinct offers the character can actually use. */
    sts_deck_clear(&deck);
    sts_rng_seed(&rng, 1, 1);
    int count = generate_offers(0, &deck, &rules, &offer_settings, &rng, offer, 8);
    CHECK(count == 3);
    for (int wau = 0; wau < count; wau++) {
        const sts_card *card = sts_card_db_find(&g_db, 0, offer[wau].id);
        CHECK(card != NULL && card->type == offer[wau].type && offer[wau].copies == 1);
        for (int j = 0; j < wau; j++)
            CHECK(offer[wau].id != offer[j].id);
    }

    /* The same seed gives the same offers. */
    sts_rng_seed(&rng, 99, 3);
    sts_rng_seed(&rng2, 99, 3);
    CHECK(generate_offers(7, &deck, &rules, &offer_settings, &rng, offer, 8) == 3);
    CHECK(generate_offers(7, &deck, &rules, &offer_settings, &rng2, second_offers, 8) == 3);
    for (int wau = 0; wau < 3; wau++)
        CHECK(offer[wau].id == second_offers[wau].id && offer[wau].copies == second_offers[wau].copies);

    /* The output buffer limit is respected. */
    sts_rng_seed(&rng, 1, 1);
    CHECK(generate_offers(0, &deck, &rules, &offer_settings, &rng, offer, 2) == 2);

    /* offer_count 0 is allowed, invalid settings are not. */
    offer_settings.offer_count = 0;
    CHECK(generate_offers(0, &deck, &rules, &offer_settings, &rng, offer, 8) == 0);
    offer_settings = add_settings();
    CHECK(generate_offers(-1, &deck, &rules, &offer_settings, &rng, offer, 8) == -1);
    CHECK(generate_offers(STS_NUM_CHARACTERS, &deck, &rules, &offer_settings, &rng, offer, 8) == -1);
    CHECK(generate_offers(0, &deck, &rules, &offer_settings, &rng, offer, -1) == -1);
    offer_settings.copies_min = 0;
    CHECK(generate_offers(0, &deck, &rules, &offer_settings, &rng, offer, 8) == -1);
    offer_settings.copies_min = 3; offer_settings.copies_max = 2;
    CHECK(generate_offers(0, &deck, &rules, &offer_settings, &rng, offer, 8) == -1);
    offer_settings = add_settings();
    offer_settings.offer_count = -1;
    CHECK(generate_offers(0, &deck, &rules, &offer_settings, &rng, offer, 8) == -1);

    /* SKIP never offers anything. */
    offer_settings = add_settings();
    offer_settings.mode = STS_REWARD_SKIP;
    CHECK(generate_offers(0, &deck, &rules, &offer_settings, &rng, offer, 8) == 0);

    /* The type mask limits offers, across enough rolls to catch a leak. */
    offer_settings = add_settings();
    offer_settings.type_mask = STS_TYPE_BIT(STS_CARD_SPELL);
    for (int j = 0; j < 200; j++) {
        count = generate_offers(0, &deck, &rules, &offer_settings, &rng, offer, 8);
        CHECK_EACH(count == 3);
        for (int wau = 0; wau < count; wau++)
            CHECK_EACH(offer[wau].type == STS_CARD_SPELL);
    }
    CHECK_EACH_DONE();
    offer_settings.type_mask = 0;
    CHECK(generate_offers(0, &deck, &rules, &offer_settings, &rng, offer, 8) == 0);

    /* Fewer eligible cards than requested: return what exists rather than failing.
     * Reimu has 10 spells; with 8 of them at the limit only 2 can still be offered. */
    {
        const sts_card_list *list = &g_db.characters[0];
        int spells = 0;
        sts_rules open = open_rules();
        sts_deck_clear(&deck);
        for (int wau = 0; wau < list->count && spells < 8; wau++) {
            if (list->cards[wau].type == STS_CARD_SPELL) {
                add_copies(&deck, list->cards[wau].id, open.copy_limit);
                spells++;
            }
        }
        offer_settings = add_settings();
        offer_settings.type_mask = STS_TYPE_BIT(STS_CARD_SPELL);
        CHECK(generate_offers(0, &deck, &open, &offer_settings, &rng, offer, 8) == 2);
        for (int wau = 0; wau < 2; wau++)
            CHECK(sts_deck_count_of(&deck, offer[wau].id) == 0);
    }
}

/* The core rule: limits are applied before the roll. */
void test_offer_limits(void) {
    sts_rules rules = open_rules();
    sts_offer_settings offer_settings = add_settings();
    sts_offer offer[8];
    sts_deck deck;
    sts_rng rng;

    sts_rng_seed(&rng, 5, 5);

    /* A card at the copy limit is never offered. A full deck offers nothing. */
    sts_deck_clear(&deck);
    add_copies(&deck, 100, rules.copy_limit);
    for (int j = 0; j < 500; j++) {
        int count = generate_offers(0, &deck, &rules, &offer_settings, &rng, offer, 8);
        for (int wau = 0; wau < count; wau++)
            CHECK_EACH(offer[wau].id != 100);
    }
    CHECK_EACH_DONE();
    rules.deck_max = deck.count;
    CHECK(generate_offers(0, &deck, &rules, &offer_settings, &rng, offer, 8) == 0);

    /* Copies shrink to fit: only 1 slot is left in the deck, though 4 were allowed. */
    rules = open_rules();
    rules.deck_max = 21;
    sts_deck_clear(&deck);
    for (int wau = 0; wau < 20; wau++) sts_deck_add(&deck, 0);    /* deliberately over the copy limit */
    offer_settings.copies_min = 1;
    offer_settings.copies_max = 4;
    for (int j = 0; j < 200; j++) {
        int count = generate_offers(0, &deck, &rules, &offer_settings, &rng, offer, 8);
        CHECK_EACH(count == 3);
        for (int wau = 0; wau < count; wau++) {
            CHECK_EACH(offer[wau].copies == 1);
            CHECK_EACH(offer[wau].id != 0);
        }
    }
    CHECK_EACH_DONE();

    /* copies_min that no longer fits filters every card out; it is not clamped below min. */
    offer_settings.copies_min = 2;
    CHECK(generate_offers(0, &deck, &rules, &offer_settings, &rng, offer, 8) == 0);

    /* With 3 of a card and a limit of 4, a 2-copy minimum excludes that card. */
    rules = open_rules();
    sts_deck_clear(&deck);
    add_copies(&deck, 100, 3);
    offer_settings.copies_min = 2;
    offer_settings.copies_max = 2;
    for (int j = 0; j < 500; j++) {
        int count = generate_offers(0, &deck, &rules, &offer_settings, &rng, offer, 8);
        for (int wau = 0; wau < count; wau++) {
            CHECK_EACH(offer[wau].id != 100);
            CHECK_EACH(offer[wau].copies == 2);
        }
    }
    CHECK_EACH_DONE();

    /* Random copy counts reach every value in the range (2x A / 4x B / 1x C). */
    {
        int seen[5] = {0, 0, 0, 0, 0};
        sts_deck_clear(&deck);
        offer_settings.copies_min = 1;
        offer_settings.copies_max = 4;
        for (int j = 0; j < 200; j++) {
            int count = generate_offers(0, &deck, &rules, &offer_settings, &rng, offer, 8);
            for (int wau = 0; wau < count; wau++) {
                CHECK_EACH(offer[wau].copies >= 1 && offer[wau].copies <= 4);
                if (offer[wau].copies >= 1 && offer[wau].copies <= 4) seen[offer[wau].copies] = 1;
            }
        }
        CHECK_EACH_DONE();
        CHECK(seen[1] && seen[2] && seen[3] && seen[4]);
    }

    /* REPLACE: never more copies than the deck can give up; an empty deck gets nothing. */
    offer_settings = add_settings();
    offer_settings.mode = STS_REWARD_REPLACE;
    offer_settings.copies_max = 4;
    sts_deck_clear(&deck);
    CHECK(generate_offers(0, &deck, &rules, &offer_settings, &rng, offer, 8) == 0);
    sts_deck_add(&deck, 100);
    sts_deck_add(&deck, 101);
    for (int j = 0; j < 200; j++) {
        int count = generate_offers(0, &deck, &rules, &offer_settings, &rng, offer, 8);
        CHECK_EACH(count == 3);
        for (int wau = 0; wau < count; wau++)
            CHECK_EACH(offer[wau].copies <= 2);
    }
    CHECK_EACH_DONE();

    /* REMOVE: only cards in the deck, and never below deck_min. */
    offer_settings = add_settings();
    offer_settings.mode = STS_REWARD_REMOVE;
    offer_settings.copies_max = 4;
    rules = open_rules();
    rules.deck_min = 3;
    sts_deck_clear(&deck);
    add_copies(&deck, 100, 2);
    add_copies(&deck, 200, 2);
    for (int j = 0; j < 200; j++) {
        int count = generate_offers(0, &deck, &rules, &offer_settings, &rng, offer, 8);
        CHECK_EACH(count == 2);
        for (int wau = 0; wau < count; wau++) {
            CHECK_EACH(offer[wau].id == 100 || offer[wau].id == 200);
            CHECK_EACH(offer[wau].copies == 1);     /* 4 cards, deck_min 3: only 1 may go */
        }
    }
    CHECK_EACH_DONE();
    rules.deck_min = 4;
    CHECK(generate_offers(0, &deck, &rules, &offer_settings, &rng, offer, 8) == 0);
}

/* Every eligible card turns up, at a roughly fair rate. */
void test_offer_fairness(void) {
    enum { ROLLS = 20000 };
    sts_rules rules = open_rules();
    sts_offer_settings offer_settings = add_settings();
    sts_offer offer[8];
    sts_deck deck;
    sts_rng rng;
    int hits[300];
    int type_hits[3];
    int type_cards[3];
    int character = 12;                  /* Komachi: 21 system, 12 skill, 9 spell */
    const sts_card_list *list = &g_db.characters[character];

    memset(hits, 0, sizeof hits);
    memset(type_hits, 0, sizeof type_hits);
    sts_deck_clear(&deck);
    sts_rng_seed(&rng, 2024, 11);
    for (int j = 0; j < ROLLS; j++) {
        int count = generate_offers(character, &deck, &rules, &offer_settings, &rng, offer, 8);
        for (int wau = 0; wau < count; wau++) {
            hits[offer[wau].id]++;
            type_hits[offer[wau].type]++;
        }
    }

    /* Equal weights: each type gets a third of the offers, however many cards it has. */
    for (int type = 0; type < 3; type++)
        CHECK(type_hits[type] > ROLLS * 9 / 10 && type_hits[type] < ROLLS * 11 / 10);

    /* Within a type, every card is equally likely. */
    type_cards[STS_CARD_SYSTEM] = g_db.system.count;
    type_cards[STS_CARD_SKILL] = 12;
    type_cards[STS_CARD_SPELL] = 9;
    for (int wau = 0; wau < g_db.system.count; wau++) {
        int card_hits = hits[g_db.system.cards[wau].id];
        int expected = type_hits[STS_CARD_SYSTEM] / type_cards[STS_CARD_SYSTEM];
        CHECK(card_hits > expected * 8 / 10 && card_hits < expected * 12 / 10);
    }
    for (int wau = 0; wau < list->count; wau++) {
        int card_hits = hits[list->cards[wau].id];
        int expected = type_hits[list->cards[wau].type] / type_cards[list->cards[wau].type];
        CHECK(card_hits > expected * 8 / 10 && card_hits < expected * 12 / 10);
    }

    /* Weights shift the shares: 2/1/1 gives system cards half of them. */
    offer_settings.weights[STS_CARD_SYSTEM] = 2;
    memset(type_hits, 0, sizeof type_hits);
    for (int j = 0; j < ROLLS; j++) {
        int count = generate_offers(character, &deck, &rules, &offer_settings, &rng, offer, 8);
        for (int wau = 0; wau < count; wau++)
            type_hits[offer[wau].type]++;
    }
    CHECK(type_hits[STS_CARD_SYSTEM] > ROLLS * 3 / 2 * 9 / 10 && type_hits[STS_CARD_SYSTEM] < ROLLS * 3 / 2 * 11 / 10);
    CHECK(type_hits[STS_CARD_SKILL] > ROLLS * 3 / 4 * 9 / 10 && type_hits[STS_CARD_SKILL] < ROLLS * 3 / 4 * 11 / 10);

    /* By card, every card is as likely as any other, so each type comes up in proportion to its cards:
     * for Komachi 21 system, 12 skill and 9 spell cards out of 42. The first offer of each set is the
     * only one with the full pool to choose from, so only it is counted. */
    offer_settings.weights[STS_CARD_SYSTEM] = 1;
    offer_settings.style = STS_OFFER_BY_CARD;
    memset(type_hits, 0, sizeof type_hits);
    for (int j = 0; j < ROLLS; j++) {
        int count = generate_offers(character, &deck, &rules, &offer_settings, &rng, offer, 8);
        CHECK_EACH(count == 3);
        type_hits[offer[0].type]++;
    }
    CHECK_EACH_DONE();
    CHECK(type_hits[STS_CARD_SYSTEM] > ROLLS * 21 / 42 * 9 / 10
          && type_hits[STS_CARD_SYSTEM] < ROLLS * 21 / 42 * 11 / 10);
    CHECK(type_hits[STS_CARD_SKILL] > ROLLS * 12 / 42 * 9 / 10
          && type_hits[STS_CARD_SKILL] < ROLLS * 12 / 42 * 11 / 10);
    CHECK(type_hits[STS_CARD_SPELL] > ROLLS * 9 / 42 * 9 / 10 && type_hits[STS_CARD_SPELL] < ROLLS * 9 / 42 * 11 / 10);
    offer_settings.style = STS_OFFER_WEIGHTED;

    /* A weight of 0 turns a type off, and a type with no cards left hands over to the others. */
    offer_settings.weights[STS_CARD_SYSTEM] = 0;
    for (int j = 0; j < 500; j++) {
        int count = generate_offers(character, &deck, &rules, &offer_settings, &rng, offer, 8);
        CHECK_EACH(count == 3);
        for (int wau = 0; wau < count; wau++)
            CHECK_EACH(offer[wau].type != STS_CARD_SYSTEM);
    }
    CHECK_EACH_DONE();
    offer_settings.weights[STS_CARD_SKILL] = 0;
    offer_settings.weights[STS_CARD_SPELL] = 0;
    CHECK(generate_offers(character, &deck, &rules, &offer_settings, &rng, offer, 8) == 0);
    offer_settings.weights[STS_CARD_SKILL] = 1;
    offer_settings.type_mask = STS_TYPE_BIT(STS_CARD_SPELL) | STS_TYPE_BIT(STS_CARD_SYSTEM);
    CHECK(generate_offers(character, &deck, &rules, &offer_settings, &rng, offer, 8) == 0);
}

static sts_offer make_offer(uint16_t id, int copies);

/* Swapping a card for itself would waste the reward, in every replacement mode. */
void test_offer_no_self_replace(void) {
    sts_rules rules = open_rules();
    sts_offer_settings offer_settings = add_settings();
    sts_offer out[8];
    sts_offer offer;
    sts_deck deck;
    sts_deck before;
    sts_rng rng;
    uint16_t ids[2];

    sts_rng_seed(&rng, 13, 13);
    sts_deck_clear(&deck);
    add_copies(&deck, 100, 2);
    sts_deck_add(&deck, 101);
    sts_deck_sort(&deck);
    before = deck;
    offer = make_offer(100, 1);

    /* Chosen: naming a copy of the incoming card is refused, and changes nothing. */
    ids[0] = 100;
    CHECK(sts_offer_replace_chosen(&deck, &offer, &rules, ids, 1) == STS_APPLY_BAD_REMOVAL);
    CHECK(decks_equal(&deck, &before));
    ids[0] = 101;
    CHECK(sts_offer_replace_chosen(&deck, &offer, &rules, ids, 1) == STS_APPLY_OK);
    CHECK(sts_deck_count_of(&deck, 100) == 3 && sts_deck_count_of(&deck, 101) == 0);

    /* Random: only the other card can ever leave, on every roll. */
    for (int j = 0; j < 100; j++) {
        deck = before;
        CHECK_EACH(sts_offer_replace_random(&deck, &offer, &rules, &rng) == STS_APPLY_OK);
        CHECK_EACH(sts_deck_count_of(&deck, 100) == 3 && sts_deck_count_of(&deck, 101) == 0);
    }
    CHECK_EACH_DONE();
    deck = before;
    offer.copies = 2;      /* only one other card exists to give up */
    CHECK(sts_offer_replace_random(&deck, &offer, &rules, &rng) == STS_APPLY_BAD_REMOVAL);
    CHECK(decks_equal(&deck, &before));

    /* By type: the same, within the type. */
    offer.copies = 1;
    for (int j = 0; j < 100; j++) {
        deck = before;
        CHECK_EACH(sts_offer_replace_by_type(&deck, &offer, &rules, &g_db, 0, STS_CARD_SKILL, &rng) == STS_APPLY_OK);
        CHECK_EACH(sts_deck_count_of(&deck, 100) == 3 && sts_deck_count_of(&deck, 101) == 0);
    }
    CHECK_EACH_DONE();
    deck = before;
    offer.copies = 2;
    CHECK(sts_offer_replace_by_type(&deck, &offer, &rules, &g_db, 0, STS_CARD_SKILL, &rng) == STS_APPLY_BAD_REMOVAL);
    CHECK(decks_equal(&deck, &before));

    /* What a by-type screen shows leaves those copies out. */
    CHECK(sts_replace_count_of_type(&g_db, 0, &before, 100, STS_CARD_SKILL) == 1);
    CHECK(sts_replace_count_of_type(&g_db, 0, &before, 101, STS_CARD_SKILL) == 2);
    CHECK(sts_replace_count_of_type(&g_db, 0, &before, 200, STS_CARD_SKILL) == 3);
    CHECK(sts_replace_types_available(&g_db, 0, &before, 100, 1) == STS_TYPE_BIT(STS_CARD_SKILL));
    CHECK(sts_replace_types_available(&g_db, 0, &before, 100, 2) == 0);
    CHECK(sts_replace_types_available(&g_db, 0, &before, 101, 2) == STS_TYPE_BIT(STS_CARD_SKILL));

    /* The generator never offers a swap that cannot be completed. */
    offer_settings.mode = STS_REWARD_REPLACE;
    offer_settings.replace = STS_REPLACE_CHOOSE;
    offer_settings.type_mask = STS_TYPE_BIT(STS_CARD_SKILL);
    sts_deck_clear(&deck);
    add_copies(&deck, 100, 2);
    for (int j = 0; j < 500; j++) {
        int count = generate_offers(0, &deck, &rules, &offer_settings, &rng, out, 8);
        CHECK_EACH(count == 3);
        for (int wau = 0; wau < count; wau++)
            CHECK_EACH(out[wau].id != 100);
    }
    CHECK_EACH_DONE();

    /* Copies shrink to what can really leave: 100 has only one other card to swap for, and
     * under by-type no card of another type. */
    offer_settings.copies_max = 4;
    offer_settings.replace = STS_REPLACE_RANDOM;
    sts_deck_add(&deck, 101);
    offer_settings.type_mask = STS_TYPE_ALL;
    for (int j = 0; j < 500; j++) {
        int count = generate_offers(0, &deck, &rules, &offer_settings, &rng, out, 8);
        for (int wau = 0; wau < count; wau++) {
            if (out[wau].id == 100)
                CHECK_EACH(out[wau].copies == 1);
            else if (out[wau].id == 101)
                CHECK_EACH(out[wau].copies <= 2);
            else
                CHECK_EACH(out[wau].copies <= 3);
        }
    }
    CHECK_EACH_DONE();

    offer_settings.replace = STS_REPLACE_BY_TYPE;
    offer_settings.copies_min = 2;
    offer_settings.copies_max = 2;
    for (int j = 0; j < 500; j++) {
        int count = generate_offers(0, &deck, &rules, &offer_settings, &rng, out, 8);
        for (int wau = 0; wau < count; wau++)
            CHECK_EACH(out[wau].id != 100);
    }
    CHECK_EACH_DONE();

    /* A saved offer is judged by the same rule. */
    offer_settings = add_settings();
    offer_settings.mode = STS_REWARD_REPLACE;
    sts_deck_clear(&deck);
    add_copies(&deck, 100, 2);
    offer = make_offer(100, 1);
    CHECK(offer_is_valid(0, &deck, &rules, &offer_settings, &offer) == 0);
    sts_deck_add(&deck, 101);
    CHECK(offer_is_valid(0, &deck, &rules, &offer_settings, &offer) == 1);
}

void test_offer_one_of_each(void) {
    sts_rules rules = open_rules();
    sts_offer_settings offer_settings = add_settings();
    sts_offer offer[8];
    sts_deck deck;
    sts_rng rng;

    offer_settings.style = STS_OFFER_ONE_OF_EACH;
    /* The weights play no part in this style. */
    offer_settings.weights[STS_CARD_SYSTEM] = 0;
    offer_settings.weights[STS_CARD_SKILL] = 0;
    offer_settings.weights[STS_CARD_SPELL] = 0;
    sts_deck_clear(&deck);
    sts_rng_seed(&rng, 8, 8);

    /* Three offers are one of each, in a fixed order, for everyone. */
    for (int character = 0; character < STS_NUM_CHARACTERS; character++) {
        for (int j = 0; j < 50; j++) {
            int count = generate_offers(character, &deck, &rules, &offer_settings, &rng, offer, 8);
            CHECK_EACH(count == 3);
            CHECK_EACH(offer[0].type == STS_CARD_SYSTEM && offer[1].type == STS_CARD_SKILL
                       && offer[2].type == STS_CARD_SPELL);
        }
    }
    CHECK_EACH_DONE();

    /* More offers repeat the cycle, never repeating a card. */
    offer_settings.offer_count = 6;
    for (int j = 0; j < 100; j++) {
        int count = generate_offers(0, &deck, &rules, &offer_settings, &rng, offer, 8);
        CHECK_EACH(count == 6);
        for (int wau = 0; wau < 6; wau++)
            CHECK_EACH(offer[wau].type == wau % 3);
        for (int first = 0; first < count; first++)
            for (int second = 0; second < first; second++)
                CHECK_EACH(offer[first].id != offer[second].id);
    }
    CHECK_EACH_DONE();

    /* Fewer offers take the first types in the order. */
    offer_settings.offer_count = 2;
    int count = generate_offers(0, &deck, &rules, &offer_settings, &rng, offer, 8);
    CHECK(count == 2 && offer[0].type == STS_CARD_SYSTEM && offer[1].type == STS_CARD_SKILL);

    /* A type that cannot be offered hands its place to the next. */
    offer_settings.offer_count = 3;
    offer_settings.type_mask = STS_TYPE_BIT(STS_CARD_SKILL) | STS_TYPE_BIT(STS_CARD_SPELL);
    count = generate_offers(0, &deck, &rules, &offer_settings, &rng, offer, 8);
    CHECK(count == 3);
    for (int wau = 0; wau < count; wau++)
        CHECK(offer[wau].type != STS_CARD_SYSTEM);

    /* So does one with nothing eligible: Reimu's 10 spells, all at the copy limit, and a
     * size limit with room left for other cards. */
    rules.deck_max = 60;
    offer_settings.type_mask = STS_TYPE_ALL;
    sts_deck_clear(&deck);
    for (int wau = 0; wau < g_db.characters[0].count; wau++)
        if (g_db.characters[0].cards[wau].type == STS_CARD_SPELL)
            add_copies(&deck, g_db.characters[0].cards[wau].id, rules.copy_limit);
    count = generate_offers(0, &deck, &rules, &offer_settings, &rng, offer, 8);
    CHECK(count == 3);
    CHECK(offer[0].type == STS_CARD_SYSTEM && offer[1].type == STS_CARD_SKILL && offer[2].type == STS_CARD_SYSTEM);
}

static void apply_offer(sts_deck *deck, const sts_offer *offer, sts_reward_mode mode) {
    if (mode == STS_REWARD_REMOVE || mode == STS_REWARD_REPLACE) {
        /* REMOVE takes the offered card; REPLACE stands in for a player's choice by
         * dropping from the front of the deck. */
        for (int wau = 0; wau < offer->copies; wau++) {
            int position = 0;
            if (mode == STS_REWARD_REMOVE)
                while (position < deck->count && deck->ids[position] != offer->id)
                    position++;
            for (int j = position; j + 1 < deck->count; j++)
                deck->ids[j] = deck->ids[j + 1];
            deck->count--;
        }
    }
    if (mode == STS_REWARD_ADD || mode == STS_REWARD_REPLACE)
        for (int wau = 0; wau < offer->copies; wau++)
            sts_deck_add(deck, offer->id);
}

/* Whole runs: a 20-pick draft followed by rewards, for every character and mode,
 * must stay legal at every step without ever needing a retry. */
void test_offer_runs(void) {
    static const sts_reward_mode modes[3] = { STS_REWARD_ADD, STS_REWARD_REPLACE, STS_REWARD_REMOVE };
    sts_rules vanilla = sts_rules_vanilla();
    sts_rules bounds;
    sts_offer_settings draft = add_settings();
    sts_offer offer[8];
    sts_deck deck;
    sts_rng rng;
    int violations = 0;
    int short_draft = 0;

    bounds.deck_min = 15;
    bounds.deck_max = 30;
    bounds.copy_limit = vanilla.copy_limit;

    for (int seed = 0; seed < 50; seed++) {
        for (int character = 0; character < STS_NUM_CHARACTERS; character++) {
            sts_rng_seed(&rng, (uint64_t)seed, (uint64_t)character);
            sts_deck_clear(&deck);
            for (int pick = 0; pick < 20; pick++) {
                int count = generate_offers(character, &deck, &vanilla, &draft, &rng, offer, 8);
                if (count != 3)
                    short_draft++;
                if (count > 0)
                    apply_offer(&deck, &offer[sts_rng_below(&rng, (uint32_t)count)], STS_REWARD_ADD);
            }
            if (sts_deck_validate(&deck, &vanilla, NULL) != STS_DECK_OK
                || !sts_deck_cards_legal(&g_db, character, &deck, NULL))
                violations++;

            for (int mode_index = 0; mode_index < 3; mode_index++) {
                sts_offer_settings offer_settings = add_settings();
                offer_settings.mode = modes[mode_index];
                offer_settings.copies_max = 4;
                for (int pick = 0; pick < 40; pick++) {
                    int count = generate_offers(character, &deck, &bounds, &offer_settings, &rng, offer, 8);
                    if (count > 0)
                        apply_offer(&deck, &offer[sts_rng_below(&rng, (uint32_t)count)], modes[mode_index]);
                    if (sts_deck_validate(&deck, &bounds, NULL) != STS_DECK_OK)
                        violations++;
                }
            }
        }
    }
    CHECK(short_draft == 0);
    CHECK(violations == 0);
}

static sts_offer make_offer(uint16_t id, int copies) {
    sts_offer offer;
    offer.id = id;
    offer.type = STS_CARD_SKILL;
    offer.copies = copies;
    return offer;
}

void test_offer_apply(void) {
    sts_rules rules = open_rules();
    sts_rules fixed = sts_rules_vanilla();
    sts_offer offer;
    sts_deck deck;
    sts_deck before;
    sts_rng rng;
    uint16_t ids[4];

    sts_rng_seed(&rng, 3, 3);

    /* ADD: allowed below deck_min, sorted afterwards, atomic when refused. */
    fixed.deck_min = 20;
    sts_deck_clear(&deck);
    sts_deck_add(&deck, 200);
    offer = make_offer(100, 2);
    CHECK(sts_offer_apply_add(&deck, &offer, &fixed) == STS_APPLY_OK);
    CHECK(deck.count == 3 && deck.ids[0] == 100 && deck.ids[1] == 100 && deck.ids[2] == 200);
    add_copies(&deck, 100, 2);
    before = deck;
    offer = make_offer(100, 1);    /* a 5th copy */
    CHECK(sts_offer_apply_add(&deck, &offer, &fixed) == STS_APPLY_ILLEGAL);
    CHECK(decks_equal(&deck, &before));
    offer = make_offer(101, 0);
    CHECK(sts_offer_apply_add(&deck, &offer, &fixed) == STS_APPLY_ILLEGAL);
    rules.deck_max = deck.count;
    offer = make_offer(101, 1);    /* over deck_max */
    CHECK(sts_offer_apply_add(&deck, &offer, &rules) == STS_APPLY_ILLEGAL);
    CHECK(decks_equal(&deck, &before));

    /* REMOVE: takes only cards that exist, and respects deck_min. */
    rules = open_rules();
    sts_deck_clear(&deck);
    add_copies(&deck, 100, 2);
    add_copies(&deck, 101, 2);
    before = deck;
    offer = make_offer(200, 1);
    CHECK(sts_offer_apply_remove(&deck, &offer, &rules) == STS_APPLY_BAD_REMOVAL);
    offer = make_offer(100, 3);
    CHECK(sts_offer_apply_remove(&deck, &offer, &rules) == STS_APPLY_BAD_REMOVAL);
    CHECK(decks_equal(&deck, &before));
    rules.deck_min = 4;
    offer = make_offer(100, 1);
    CHECK(sts_offer_apply_remove(&deck, &offer, &rules) == STS_APPLY_ILLEGAL);
    CHECK(decks_equal(&deck, &before));
    rules.deck_min = 3;
    CHECK(sts_offer_apply_remove(&deck, &offer, &rules) == STS_APPLY_OK);
    CHECK(deck.count == 3 && sts_deck_count_of(&deck, 100) == 1);

    /* REPLACE chosen: exact count, cards must exist, duplicates need real copies. */
    rules = open_rules();
    sts_deck_clear(&deck);
    add_copies(&deck, 100, 2);
    add_copies(&deck, 101, 2);
    before = deck;
    offer = make_offer(200, 2);
    ids[0] = 100; ids[1] = 300;
    CHECK(sts_offer_replace_chosen(&deck, &offer, &rules, ids, 2) == STS_APPLY_BAD_REMOVAL);
    CHECK(sts_offer_replace_chosen(&deck, &offer, &rules, ids, 1) == STS_APPLY_BAD_REMOVAL);
    offer = make_offer(200, 3);
    ids[0] = 100; ids[1] = 100; ids[2] = 100;   /* only 2 copies exist */
    CHECK(sts_offer_replace_chosen(&deck, &offer, &rules, ids, 3) == STS_APPLY_BAD_REMOVAL);
    CHECK(decks_equal(&deck, &before));
    offer = make_offer(200, 2);
    ids[0] = 100; ids[1] = 100;
    CHECK(sts_offer_replace_chosen(&deck, &offer, &rules, ids, 2) == STS_APPLY_OK);
    CHECK(deck.count == 4 && sts_deck_count_of(&deck, 100) == 0 && sts_deck_count_of(&deck, 200) == 2);

    /* Replacing into the copy limit is refused and changes nothing. */
    sts_deck_clear(&deck);
    add_copies(&deck, 100, 4);
    add_copies(&deck, 101, 1);
    before = deck;
    offer = make_offer(100, 1);
    ids[0] = 101;
    CHECK(sts_offer_replace_chosen(&deck, &offer, &rules, ids, 1) == STS_APPLY_ILLEGAL);
    CHECK(decks_equal(&deck, &before));

    /* REPLACE by type removes only that type, whichever copies the roll lands on. */
    sts_deck_clear(&deck);
    add_copies(&deck, 0, 3);       /* system */
    add_copies(&deck, 100, 2);     /* skill */
    add_copies(&deck, 200, 1);     /* spell */
    before = deck;
    offer = make_offer(1, 2);
    CHECK(sts_offer_replace_by_type(&deck, &offer, &rules, &g_db, 0, STS_CARD_SPELL, &rng) == STS_APPLY_BAD_REMOVAL);
    CHECK(decks_equal(&deck, &before));
    CHECK(sts_offer_replace_by_type(&deck, &offer, &rules, &g_db, 0, 99, &rng) == STS_APPLY_BAD_REMOVAL);
    CHECK(sts_offer_replace_by_type(&deck, &offer, &rules, &g_db, 0, STS_CARD_SKILL, &rng) == STS_APPLY_OK);
    CHECK(deck.count == 6 && sts_deck_count_of(&deck, 100) == 0 && sts_deck_count_of(&deck, 1) == 2);
    CHECK(sts_deck_count_of(&deck, 0) == 3 && sts_deck_count_of(&deck, 200) == 1);

    /* The types a BY_TYPE screen can offer. */
    CHECK(sts_replace_types_available(&g_db, 0, &before, 1, 1) == STS_TYPE_ALL);
    CHECK(sts_replace_types_available(&g_db, 0, &before, 1, 2)
          == (STS_TYPE_BIT(STS_CARD_SYSTEM) | STS_TYPE_BIT(STS_CARD_SKILL)));
    CHECK(sts_replace_types_available(&g_db, 0, &before, 1, 4) == 0);

    /* REPLACE random can land on any card, and never needs more than the deck has. */
    {
        int removed_a = 0;
        int removed_b = 0;
        for (int wau = 0; wau < 200; wau++) {
            sts_deck_clear(&deck);
            sts_deck_add(&deck, 100);
            sts_deck_add(&deck, 101);
            offer = make_offer(200, 1);
            CHECK_EACH(sts_offer_replace_random(&deck, &offer, &rules, &rng) == STS_APPLY_OK);
            CHECK_EACH(deck.count == 2 && sts_deck_count_of(&deck, 200) == 1);
            if (!sts_deck_count_of(&deck, 100)) removed_a++;
            if (!sts_deck_count_of(&deck, 101)) removed_b++;
        }
        CHECK_EACH_DONE();
        CHECK(removed_a > 50 && removed_b > 50 && removed_a + removed_b == 200);
        offer = make_offer(200, 3);
        CHECK(sts_offer_replace_random(&deck, &offer, &rules, &rng) == STS_APPLY_BAD_REMOVAL);
    }

    /* BY_TYPE offers fit what one type can give up: every type below 3 means no 3-copy
     * offers, though the deck as a whole has 6 cards. */
    {
        sts_offer_settings offer_settings = add_settings();
        sts_offer out[8];
        offer_settings.mode = STS_REWARD_REPLACE;
        offer_settings.replace = STS_REPLACE_BY_TYPE;
        offer_settings.copies_min = 3;
        offer_settings.copies_max = 3;
        sts_deck_clear(&deck);
        add_copies(&deck, 0, 2);
        add_copies(&deck, 100, 2);
        add_copies(&deck, 200, 2);
        CHECK(generate_offers(0, &deck, &rules, &offer_settings, &rng, out, 8) == 0);
        offer_settings.replace = STS_REPLACE_RANDOM;
        CHECK(generate_offers(0, &deck, &rules, &offer_settings, &rng, out, 8) == 3);
        /* Clamped copies stay within the largest type too. */
        offer_settings.replace = STS_REPLACE_BY_TYPE;
        offer_settings.copies_min = 1;
        offer_settings.copies_max = 4;
        for (int j = 0; j < 100; j++) {
            int count = generate_offers(0, &deck, &rules, &offer_settings, &rng, out, 8);
            CHECK_EACH(count == 3);
            for (int wau = 0; wau < count; wau++)
                CHECK_EACH(out[wau].copies <= 2);
        }
        CHECK_EACH_DONE();
    }
}

/* The tier a card counts in for offers, for this character. */
static int tier_of(int character, uint16_t id) {
    return sts_card_tier(sts_card_db_find(&g_db, character, id));
}

void test_offer_rarity(void) {
    enum { ROLLS = 20000 };
    sts_rules rules = open_rules();
    sts_offer_settings offer_settings = add_settings();
    sts_offer offer[8];
    sts_deck deck;
    sts_rng rng;
    int character = 12;    /* Komachi */
    int tier_picks[STS_TIER_COUNT];

    sts_deck_clear(&deck);
    sts_rng_seed(&rng, 77, 5);
    offer_settings.rarity = 1;

    /* One tier on its own: every offer is of it. */
    for (int tier = 0; tier < STS_TIER_COUNT; tier++) {
        offer_settings.rarity_weights[0] = 0;
        offer_settings.rarity_weights[1] = 0;
        offer_settings.rarity_weights[2] = 0;
        offer_settings.rarity_weights[tier] = 1;
        for (int j = 0; j < 300; j++) {
            int count = generate_offers(character, &deck, &rules, &offer_settings, &rng, offer, 8);
            CHECK_EACH(count == 3);
            for (int wau = 0; wau < count; wau++)
                CHECK_EACH(tier_of(character, offer[wau].id) == tier);
        }
        CHECK_EACH_DONE();
    }

    /* Every offer of a pick shares its tier, and the weights give each tier's share of the picks. */
    offer_settings.rarity_weights[STS_RARITY_COMMON] = 60;
    offer_settings.rarity_weights[STS_RARITY_UNCOMMON] = 30;
    offer_settings.rarity_weights[STS_RARITY_RARE] = 10;
    memset(tier_picks, 0, sizeof tier_picks);
    for (int j = 0; j < ROLLS; j++) {
        int count = generate_offers(character, &deck, &rules, &offer_settings, &rng, offer, 8);
        CHECK_EACH(count == 3);
        int tier = tier_of(character, offer[0].id);
        for (int wau = 1; wau < count; wau++)
            CHECK_EACH(tier_of(character, offer[wau].id) == tier);
        tier_picks[tier]++;
    }
    CHECK_EACH_DONE();
    CHECK(tier_picks[STS_RARITY_COMMON] > ROLLS * 6 / 10 * 95 / 100
          && tier_picks[STS_RARITY_COMMON] < ROLLS * 6 / 10 * 105 / 100);
    CHECK(tier_picks[STS_RARITY_UNCOMMON] > ROLLS * 3 / 10 * 9 / 10
          && tier_picks[STS_RARITY_UNCOMMON] < ROLLS * 3 / 10 * 11 / 10);
    CHECK(tier_picks[STS_RARITY_RARE] > ROLLS / 10 * 85 / 100 && tier_picks[STS_RARITY_RARE] < ROLLS / 10 * 115 / 100);

    /* A tier with weight 0 is never offered, and the generator would not have made an offer of it. */
    offer_settings.rarity_weights[STS_RARITY_RARE] = 0;
    for (int j = 0; j < 500; j++) {
        int count = generate_offers(character, &deck, &rules, &offer_settings, &rng, offer, 8);
        for (int wau = 0; wau < count; wau++)
            CHECK_EACH(tier_of(character, offer[wau].id) != STS_RARITY_RARE);
    }
    CHECK_EACH_DONE();
    {
        sts_offer coin;

        coin.id = 12;   /* A Penny Saved, rare */
        coin.type = STS_CARD_SYSTEM;
        coin.copies = 1;
        CHECK(!offer_is_valid(character, &deck, &rules, &offer_settings, &coin));
        offer_settings.rarity = 0;
        CHECK(offer_is_valid(character, &deck, &rules, &offer_settings, &coin));
        offer_settings.rarity = 1;
        offer_settings.rarity_weights[STS_RARITY_RARE] = 10;
        CHECK(offer_is_valid(character, &deck, &rules, &offer_settings, &coin));
    }

    /* A tier that runs short hands over to the nearest one with a weight, the lower first: with all
     * but one rare card at the copy limit, a rare pick holds that card and then uncommon ones. */
    {
        const sts_card_list *lists[2];
        uint16_t last_rare = 0;
        int rare_picks = 0;
        int found = 0;

        lists[0] = &g_db.system;
        lists[1] = &g_db.characters[character];
        for (int list_index = 0; list_index < 2; list_index++) {
            for (int wau = 0; wau < lists[list_index]->count; wau++) {
                const sts_card *card = &lists[list_index]->cards[wau];

                if (sts_card_tier(card) != STS_RARITY_RARE)
                    continue;
                if (found++)   /* the first is Spiritual Strike Talisman, card 0 */
                    add_copies(&deck, last_rare, rules.copy_limit);
                last_rare = card->id;
            }
        }
        offer_settings.rarity_weights[STS_RARITY_COMMON] = 1;
        offer_settings.rarity_weights[STS_RARITY_UNCOMMON] = 1;
        offer_settings.rarity_weights[STS_RARITY_RARE] = 1;
        for (int j = 0; j < 600; j++) {
            int count = generate_offers(character, &deck, &rules, &offer_settings, &rng, offer, 8);
            CHECK_EACH(count == 3);
            if (offer[0].id != last_rare)
                continue;
            rare_picks++;
            for (int wau = 1; wau < count; wau++)
                CHECK_EACH(tier_of(character, offer[wau].id) == STS_RARITY_UNCOMMON);
        }
        CHECK_EACH_DONE();
        CHECK(rare_picks > 100);

        /* With uncommon off, rare falls back to common instead. */
        offer_settings.rarity_weights[STS_RARITY_UNCOMMON] = 0;
        for (int j = 0; j < 600; j++) {
            int count = generate_offers(character, &deck, &rules, &offer_settings, &rng, offer, 8);
            CHECK_EACH(count == 3);
            for (int wau = 0; wau < count; wau++)
                CHECK_EACH(offer[wau].id == last_rare || tier_of(character, offer[wau].id) == STS_RARITY_COMMON);
        }
        CHECK_EACH_DONE();

        /* With only rare on, a pick holds what is left of it. */
        offer_settings.rarity_weights[STS_RARITY_COMMON] = 0;
        int count = generate_offers(character, &deck, &rules, &offer_settings, &rng, offer, 8);
        CHECK(count == 1 && offer[0].id == last_rare);
        add_copies(&deck, last_rare, rules.copy_limit);
        CHECK(generate_offers(character, &deck, &rules, &offer_settings, &rng, offer, 8) == 0);
    }

    /* With rarity off, the weights do nothing. */
    sts_deck_clear(&deck);
    offer_settings.rarity = 0;
    offer_settings.rarity_weights[0] = 0;
    offer_settings.rarity_weights[1] = 0;
    offer_settings.rarity_weights[2] = 0;
    CHECK(generate_offers(character, &deck, &rules, &offer_settings, &rng, offer, 8) == 3);
}

/* A full deck of 4 copies each of 5 rare cards, under the default rules and rewards, for every character
 * and data/rarity.csv as it stands. Intended: a rare roll offers the rare cards still below the copy
 * limit, first, and fills the rest from uncommon; it always makes 3 offers, each a legal swap. */
void test_offer_rare_deck(void) {
    enum { RARE_CARDS = 5, ROLLS = 200 };
    sts_settings settings;

    sts_settings_defaults(&settings);
    const sts_offer_settings *reward = &settings.reward;
    /* The tier roll's remainder past common and uncommon's weights lands on rare. */
    uint32_t rare_roll = (uint32_t)(reward->rarity_weights[STS_RARITY_COMMON]
                                    + reward->rarity_weights[STS_RARITY_UNCOMMON]);
    uint32_t total = rare_roll + (uint32_t)reward->rarity_weights[STS_RARITY_RARE];

    CHECK(reward->rarity && reward->mode == STS_REWARD_REPLACE);
    CHECK(settings.rules.deck_max == RARE_CARDS * settings.rules.copy_limit);
    for (int character = 0; character < STS_NUM_CHARACTERS; character++) {
        const sts_card_list *lists[2];
        sts_offer offer[8];
        sts_deck deck;
        sts_rng rng;
        int rare_total = 0;

        /* The character's own rare cards first, then the system ones, until the deck is full. */
        lists[0] = &g_db.characters[character];
        lists[1] = &g_db.system;
        sts_deck_clear(&deck);
        for (int list_index = 0; list_index < 2; list_index++) {
            for (int wau = 0; wau < lists[list_index]->count; wau++) {
                const sts_card *card = &lists[list_index]->cards[wau];

                if (sts_card_tier(card) != STS_RARITY_RARE)
                    continue;
                if (rare_total++ < RARE_CARDS)
                    add_copies(&deck, card->id, settings.rules.copy_limit);
            }
        }
        CHECK_EACH(deck.count == settings.rules.deck_max);
        int rare_left = rare_total - RARE_CARDS;
        CHECK_EACH(rare_left >= 1);   /* data/rarity.csv gives each character at least 6 */

        sts_offer_context context = { .db = &g_db, .character = character, .deck = &deck, .rules = &settings.rules,
                                      .settings = reward };
        sts_rng_seed(&rng, 41, (uint64_t)character);
        for (uint32_t roll = 0; roll < ROLLS; roll++) {
            int count = sts_offer_generate_rolled(&context, rare_roll + roll * total, &rng, offer, 8);

            CHECK_EACH(count == 3);
            for (int wau = 0; wau < count; wau++) {
                int tier = tier_of(character, offer[wau].id);

                CHECK_EACH(tier == (wau < rare_left ? STS_RARITY_RARE : STS_RARITY_UNCOMMON));
                CHECK_EACH(sts_deck_count_of(&deck, offer[wau].id) == 0);
                CHECK_EACH(offer[wau].copies >= 1 && offer[wau].copies <= settings.rules.copy_limit);
                CHECK_EACH(sts_offer_is_valid(&context, &offer[wau]));
            }
        }
    }
    CHECK_EACH_DONE();
}

/* Counts how often each number of copies comes up, over many offers. */
static void count_copies(const sts_rules *rules, const sts_offer_settings *offer_settings, int rolls, int *counts) {
    sts_offer offer[8];
    sts_deck deck;
    sts_rng rng;

    memset(counts, 0, sizeof(int) * 5);
    sts_deck_clear(&deck);
    sts_rng_seed(&rng, 31, 7);
    for (int j = 0; j < rolls; j++) {
        int count = generate_offers(3, &deck, rules, offer_settings, &rng, offer, 8);
        for (int wau = 0; wau < count; wau++) {
            int copies = offer[wau].copies;

            CHECK_EACH(copies >= 1 && copies <= 4);
            if (copies >= 1 && copies <= 4)
                counts[copies]++;
        }
    }
    CHECK_EACH_DONE();
}

/* 1 if count is within 7% of total * share / parts. */
static int near_share(int count, int total, int share, int parts) {
    long expected = (long)total * share / parts;
    return count > expected * 93 / 100 && count < expected * 107 / 100;
}

void test_offer_copy_odds(void) {
    enum { ROLLS = 20000, OFFERS = ROLLS * 3 };
    sts_rules rules = open_rules();
    sts_offer_settings offer_settings = add_settings();
    int counts[5];

    offer_settings.copies_max = 4;
    /* Alice's spells only: none comes with more than copies_min (sts_offer_copies_min), so the odds show alone. */
    offer_settings.type_mask = STS_TYPE_BIT(STS_CARD_SPELL);

    /* Even: each number a quarter of the offers. */
    count_copies(&rules, &offer_settings, ROLLS, counts);
    CHECK(near_share(counts[1], OFFERS, 1, 4) && near_share(counts[4], OFFERS, 1, 4));

    /* Falling: 4:3:2:1. */
    offer_settings.copy_odds = STS_COPY_ODDS_FALLING;
    count_copies(&rules, &offer_settings, ROLLS, counts);
    CHECK(near_share(counts[1], OFFERS, 4, 10) && near_share(counts[2], OFFERS, 3, 10));
    CHECK(near_share(counts[3], OFFERS, 2, 10) && near_share(counts[4], OFFERS, 1, 10));

    /* Tapering: 6:3:2:1. */
    offer_settings.copy_odds = STS_COPY_ODDS_TAPERING;
    count_copies(&rules, &offer_settings, ROLLS, counts);
    CHECK(near_share(counts[1], OFFERS, 6, 12) && near_share(counts[2], OFFERS, 3, 12));
    CHECK(near_share(counts[3], OFFERS, 2, 12) && near_share(counts[4], OFFERS, 1, 12));

    /* A card that can take only some of the range keeps the proportions: at most 2 copies fit with a
     * copy limit of 2, so tapering gives 1 or 2 copies 2:1, and falling 4:3. */
    rules.copy_limit = 2;
    count_copies(&rules, &offer_settings, ROLLS, counts);
    CHECK(counts[3] == 0 && counts[4] == 0);
    CHECK(near_share(counts[1], OFFERS, 2, 3) && near_share(counts[2], OFFERS, 1, 3));
    offer_settings.copy_odds = STS_COPY_ODDS_FALLING;
    count_copies(&rules, &offer_settings, ROLLS, counts);
    CHECK(near_share(counts[1], OFFERS, 4, 7) && near_share(counts[2], OFFERS, 3, 7));

    /* A fixed count stays fixed, and a range that starts above 1 is weighed from its start. */
    rules.copy_limit = 4;
    offer_settings.copy_odds = STS_COPY_ODDS_TAPERING;
    offer_settings.copies_min = 2;
    offer_settings.copies_max = 2;
    count_copies(&rules, &offer_settings, ROLLS, counts);
    CHECK(counts[2] == OFFERS);
    offer_settings.copies_max = 3;
    count_copies(&rules, &offer_settings, ROLLS, counts);
    CHECK(counts[1] == 0 && counts[4] == 0 && near_share(counts[2], OFFERS, 2, 3));
}

/* The copies of all the offers, added up. */
static int copies_total(const sts_offer *offer, int count) {
    int total = 0;

    for (int wau = 0; wau < count; wau++)
        total += offer[wau].copies;
    return total;
}

/* The two players of a match get the same total of copies from the same roll, spread their own way. */
void test_offer_shared_copies(void) {
    enum { ROLLS = 20000, OFFERS = ROLLS * 3 };
    sts_rules rules = open_rules();
    sts_rules capped_rules = open_rules();
    sts_offer_settings offer_settings = add_settings();
    sts_offer first[8];
    sts_offer second[8];
    sts_offer capped[8];
    sts_deck deck;
    sts_rng first_rng;
    sts_rng second_rng;
    sts_rng capped_rng;
    int counts[5];
    int spreads_differ = 0;

    sts_deck_clear(&deck);
    sts_rng_seed(&first_rng, 11, 1);
    sts_rng_seed(&second_rng, 22, 2);
    sts_rng_seed(&capped_rng, 33, 3);
    offer_settings.copies_max = 4;
    offer_settings.copy_odds = STS_COPY_ODDS_TAPERING;
    /* Alice's spells only: none comes with more than copies_min (sts_offer_copies_min), which could keep a
     * player from the shared total. */
    offer_settings.type_mask = STS_TYPE_BIT(STS_CARD_SPELL);
    capped_rules.copy_limit = 2;   /* this player's offers take 1 or 2 copies, 3 to 6 in all */
    memset(counts, 0, sizeof counts);

    sts_offer_context context = { .db = &g_db, .character = 3, .deck = &deck, .rules = &rules,
                                  .settings = &offer_settings };
    sts_offer_context capped_context = context;
    capped_context.rules = &capped_rules;

    for (int roll = 0; roll < ROLLS; roll++) {
        int first_count = sts_offer_generate_rolled(&context, (uint32_t)roll * 2654435761u, &first_rng, first, 8);
        int second_count = sts_offer_generate_rolled(&context, (uint32_t)roll * 2654435761u, &second_rng, second, 8);
        int capped_count = sts_offer_generate_rolled(&capped_context, (uint32_t)roll * 2654435761u, &capped_rng,
                                                     capped, 8);
        CHECK_EACH(first_count == 3 && second_count == 3 && capped_count == 3);
        int target = copies_total(first, first_count);
        CHECK_EACH(target >= 4 && target <= 12);   /* never 1 + 1 + 1 */
        CHECK_EACH(copies_total(second, second_count) == target);
        /* Too many for the capped player: the nearest total they can take. */
        CHECK_EACH(copies_total(capped, capped_count) == (target < 6 ? target : 6));
        for (int wau = 0; wau < first_count; wau++) {
            CHECK_EACH(first[wau].copies >= 1 && first[wau].copies <= 4);
            CHECK_EACH(capped[wau].copies >= 1 && capped[wau].copies <= 2);
            if (first[wau].copies != second[wau].copies)
                spreads_differ = 1;
            if (first[wau].copies >= 1 && first[wau].copies <= 4)
                counts[first[wau].copies]++;
        }
    }
    CHECK_EACH_DONE();
    CHECK(spreads_differ);
    /* A shared total, then a spread weighted by the odds, gives each offer the copy odds, less the rolls where
     * all three offers have 1 copy (1/8 of them): 1 copy then has (1/2 * 3/4) / (7/8) = 3/7, the others their
     * own odds over 7/8, so 9:6:4:2. */
    CHECK(near_share(counts[1], OFFERS, 9, 21) && near_share(counts[2], OFFERS, 6, 21));
    CHECK(near_share(counts[3], OFFERS, 4, 21) && near_share(counts[4], OFFERS, 2, 21));

    /* A fixed count of copies has nothing to spread. */
    offer_settings.copies_max = 1;
    int first_count = sts_offer_generate_rolled(&context, 99, &first_rng, first, 8);
    CHECK(first_count == 3 && copies_total(first, first_count) == 3);
}

/* Cards that must come with 2 copies or more do not keep the two players of a match from the same total of
 * copies: each pick leaves room for the offers after it. Every character, every type, the default rules. */
void test_offer_shared_copies_raised(void) {
    enum { ROLLS = 3000 };
    sts_settings settings;
    sts_offer first[8];
    sts_offer second[8];
    sts_deck deck;
    sts_rng first_rng;
    sts_rng second_rng;
    int raised_seen = 0;

    sts_settings_defaults(&settings);
    uint32_t rarity_total = (uint32_t)(settings.reward.rarity_weights[STS_RARITY_COMMON]
                                       + settings.reward.rarity_weights[STS_RARITY_UNCOMMON]
                                       + settings.reward.rarity_weights[STS_RARITY_RARE]);
    sts_deck_clear(&deck);
    add_copies(&deck, 1, 4);   /* Magic Potion: one card, so REPLACE has something to take out */
    for (int character = 0; character < STS_NUM_CHARACTERS; character++) {
        sts_offer_context context = { .db = &g_db, .character = character, .deck = &deck, .rules = &settings.rules,
                                      .settings = &settings.reward };

        sts_rng_seed(&first_rng, 71, (uint64_t)character);
        sts_rng_seed(&second_rng, 72, (uint64_t)character);
        for (uint32_t roll = 0; roll < ROLLS; roll++) {
            int first_count = sts_offer_generate_rolled(&context, roll * 2654435761u, &first_rng, first, 8);
            int second_count = sts_offer_generate_rolled(&context, roll * 2654435761u, &second_rng, second, 8);

            CHECK_EACH(first_count == 3 && second_count == 3);
            CHECK_EACH(copies_total(first, first_count) == copies_total(second, second_count));
            for (int wau = 0; wau < first_count; wau++) {
                const sts_card *card = sts_card_db_find(&g_db, character, first[wau].id);
                raised_seen += sts_offer_copies_min(&context, card) == STS_NEW_CARD_COPIES_MIN;
            }

            /* A reroll keeps the total too, given cards enough: in the small rare tier it may only reach it
             * with the cards it replaces, which it puts off until the tier has no others. */
            int rerolled = sts_offer_generate_instead(&context, first, first_count, &second_rng, second, 8);
            CHECK_EACH(rerolled == 3);
            if (roll * 2654435761u % rarity_total < (uint32_t)settings.reward.rarity_weights[STS_RARITY_COMMON])
                CHECK_EACH(copies_total(second, rerolled) == copies_total(first, first_count));
        }
    }
    CHECK_EACH_DONE();
    CHECK(raised_seen > 0);
}

/* Whether a reward offer of this card, which the deck has none of, comes with at least 2 copies: written out
 * here apart from offer.c, so a slip in its table shows. */
static int expect_raised(int character, const sts_card *card) {
    static const uint16_t system_ids[] = { 4, 5, 10, 14, 15, 18, 19 };

    if (card->type == STS_CARD_SKILL)
        return 1;
    if (card->type == STS_CARD_SYSTEM) {
        for (size_t wau = 0; wau < sizeof system_ids / sizeof system_ids[0]; wau++)
            if (system_ids[wau] == card->id)
                return 1;
        return 0;
    }
    return (character == 7 && card->id == 219) || (character == 10 && card->id == 209);
}

/* In rewards, a card that works better with more than one copy (every skill, some system cards and the spells
 * that level up) comes with at least 2 copies if the deck has none of it, whether rarity is on or not. Other
 * cards, and those the deck already has, can still come alone. The draft, whose copies are always 1, is
 * unchanged. */
void test_offer_new_card_copies(void) {
    enum { ROLLS = 400 };
    /* System cards none of which is raised: 2 copies each make a deck of 20. */
    static const uint16_t filler_ids[] = { 1, 2, 3, 6, 7, 8, 9, 16, 17, 20 };
    sts_settings settings;
    int single_seen = 0;
    int raised_seen = 0;

    sts_settings_defaults(&settings);
    const sts_offer_settings *reward = &settings.reward;
    const sts_card *penny = sts_card_db_find(&g_db, 0, STS_CARD_A_PENNY_SAVED);

    CHECK(penny != NULL && penny->type == STS_CARD_SYSTEM && sts_card_tier(penny) == STS_RARITY_RARE);
    for (int character = 0; character < STS_NUM_CHARACTERS; character++) {
        const sts_card_list *lists[2] = { &g_db.system, &g_db.characters[character] };
        sts_offer_settings rarity_off = *reward;
        sts_offer offer[8];
        sts_deck deck;
        sts_rng rng;

        rarity_off.rarity = 0;
        sts_deck_clear(&deck);
        for (size_t wau = 0; wau < sizeof filler_ids / sizeof filler_ids[0]; wau++)
            add_copies(&deck, filler_ids[wau], 2);
        sts_offer_context context = { .db = &g_db, .character = character, .deck = &deck, .rules = &settings.rules,
                                      .settings = reward };
        sts_offer_context draft = context;
        sts_offer_context plain = context;
        draft.settings = &settings.draft;
        plain.settings = &rarity_off;

        for (int list_index = 0; list_index < 2; list_index++)
            for (int wau = 0; wau < lists[list_index]->count; wau++) {
                const sts_card *card = &lists[list_index]->cards[wau];
                int expected = sts_deck_count_of(&deck, card->id) == 0 && expect_raised(character, card)
                    ? STS_NEW_CARD_COPIES_MIN : 1;

                CHECK_EACH(sts_offer_copies_min(&context, card) == expected);
                CHECK_EACH(sts_offer_copies_min(&plain, card) == expected);
                CHECK_EACH(sts_offer_copies_min(&draft, card) == 1);
            }

        sts_rng_seed(&rng, 53, (uint64_t)character);
        for (uint32_t roll = 0; roll < ROLLS; roll++) {
            int count = sts_offer_generate_rolled(&context, roll, &rng, offer, 8);

            CHECK_EACH(count == 3);
            for (int wau = 0; wau < count; wau++) {
                const sts_card *card = sts_card_db_find(&g_db, character, offer[wau].id);
                int fewest = sts_offer_copies_min(&context, card);

                CHECK_EACH(offer[wau].copies >= fewest && sts_offer_is_valid(&context, &offer[wau]));
                single_seen += offer[wau].copies == 1;
                raised_seen += fewest == STS_NEW_CARD_COPIES_MIN;
            }
        }

        /* An offer below the fewest is not one the generator makes; a pinned one is raised to it. Once the
         * deck has a copy, the card can come alone. */
        for (int wau = 0; wau < g_db.characters[character].count; wau++) {
            const sts_card *card = &g_db.characters[character].cards[wau];
            sts_offer single = { card->id, card->type, 1 };
            sts_deck holding = deck;
            sts_offer_context held = context;

            if (card->type != STS_CARD_SKILL)
                continue;
            CHECK_EACH(!sts_offer_is_valid(&context, &single));
            CHECK_EACH(sts_offer_fit(&context, &single) && single.copies == STS_NEW_CARD_COPIES_MIN);
            single.copies = 1;
            sts_deck_remove_one(&holding, filler_ids[0]);
            add_copies(&holding, card->id, 1);
            held.deck = &holding;
            CHECK_EACH(sts_offer_copies_min(&held, card) == 1 && sts_offer_is_valid(&held, &single));
        }
    }
    CHECK_EACH_DONE();
    CHECK(single_seen > 0 && raised_seen > 0);
}

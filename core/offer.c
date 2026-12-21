#include <string.h>
#include "offer.h"

typedef struct {
    const sts_card *card;
    int min_copies;
    int max_copies;
} candidate;

/* The eligible cards of one type. */
typedef struct {
    candidate items[STS_POOL_MAX_CARDS * 2];
    int count;
} candidate_list;

/* The eligible cards of one tier, by type. With rarity off, every card is in the first tier. */
typedef struct {
    candidate_list by_type[3];
} tier_candidates;

static int min_int(int first, int second) {
    return first < second ? first : second;
}

static int max_int(int first, int second) {
    return first > second ? first : second;
}

static int distance(int first, int second) {
    return first > second ? first - second : second - first;
}

static int count_of_type(const sts_card_db *db, int character, const sts_deck *deck, int type) {
    int count = 0;

    for (int wau = 0; wau < deck->count; wau++) {
        const sts_card *card = sts_card_db_find(db, character, deck->ids[wau]);
        if (card && card->type == type)
            count++;
    }
    return count;
}

/* How many cards a REPLACE adding this card can take out of the deck. Its own copies do not
 * count: swapping a card for itself would waste the reward. */
static int replace_capacity(const sts_offer_context *context, const sts_card *card) {
    const sts_deck *deck = context->deck;
    int have = sts_deck_count_of(deck, card->id);
    int best = 0;

    if (context->settings->replace != STS_REPLACE_BY_TYPE)
        return deck->count - have;
    for (int type = STS_CARD_SYSTEM; type <= STS_CARD_SPELL; type++) {
        int count = count_of_type(context->db, context->character, deck, type);
        if (type == card->type)
            count -= have;
        if (count > best)
            best = count;
    }
    return best;
}

int sts_offer_copies_min(const sts_offer_settings *settings, const sts_card *card) {
    int raised = settings->rarity && sts_card_tier(card) == STS_RARITY_RARE && card->type != STS_CARD_SPELL
                 && !(card->type == STS_CARD_SYSTEM && card->id == STS_CARD_A_PENNY_SAVED);

    if (!raised)
        return settings->copies_min;
    return max_int(settings->copies_min, min_int(STS_RARE_COPIES_MIN, settings->copies_max));
}

/* The most copies of this card that the mode allows, ignoring the fewest. */
static int max_copies_for(const sts_offer_context *context, const sts_card *card) {
    const sts_deck *deck = context->deck;
    const sts_rules *rules = context->rules;
    const sts_offer_settings *offer_settings = context->settings;
    int have = sts_deck_count_of(deck, card->id);
    int deck_limit = min_int(rules->deck_max, STS_MAX_DECK);
    int limit = offer_settings->copies_max;

    switch (offer_settings->mode) {
    case STS_REWARD_ADD:
        limit = min_int(limit, rules->copy_limit - have);
        return min_int(limit, deck_limit - deck->count);
    case STS_REWARD_REPLACE:
        limit = min_int(limit, rules->copy_limit - have);
        return min_int(limit, replace_capacity(context, card));
    case STS_REWARD_REMOVE:
        limit = min_int(limit, have);
        return min_int(limit, deck->count - rules->deck_min);
    case STS_REWARD_SKIP:
        break;
    }
    return 0;
}

static int is_excluded(const sts_offer_context *context, uint16_t id) {
    for (int wau = 0; wau < context->excluded_count; wau++)
        if (context->excluded_ids[wau] == id)
            return 1;
    return 0;
}

static int is_among(const sts_offer *offers, int count, uint16_t id) {
    for (int wau = 0; wau < count; wau++)
        if (offers[wau].id == id)
            return 1;
    return 0;
}

/* Offers to roll again: what they leave to the new ones. NULL in generate for new offers. */
typedef struct {
    const sts_offer *offers;
    int count;
} replaced_offers;

/* Sorts the eligible cards into tiers. Cards being replaced go into reserve instead, to be used only
 * once their tier has no others. */
static void collect_candidates(const sts_offer_context *context, const sts_card_list *list,
                               const replaced_offers *replaced, tier_candidates *tiers, tier_candidates *reserve) {
    const sts_offer_settings *offer_settings = context->settings;

    for (int wau = 0; wau < list->count; wau++) {
        const sts_card *card = &list->cards[wau];
        int tier = offer_settings->rarity ? sts_card_tier(card) : 0;
        int held_back = replaced && is_among(replaced->offers, replaced->count, card->id);
        candidate_list *out = held_back ? &reserve[tier].by_type[card->type] : &tiers[tier].by_type[card->type];

        if (is_excluded(context, card->id))
            continue;
        if (!(offer_settings->type_mask & STS_TYPE_BIT(card->type)))
            continue;
        if (offer_settings->rarity && offer_settings->rarity_weights[tier] <= 0)
            continue;
        int min_copies = sts_offer_copies_min(offer_settings, card);
        int max_copies = max_copies_for(context, card);
        if (max_copies < min_copies)
            continue;
        out->items[out->count].card = card;
        out->items[out->count].min_copies = min_copies;
        out->items[out->count].max_copies = max_copies;
        out->count++;
    }
}

static int type_weight(const sts_offer_settings *offer_settings, const candidate_list *by_type, int type) {
    return offer_settings->style == STS_OFFER_BY_CARD ? by_type[type].count : offer_settings->weights[type];
}

/* The type for the offer at this position, or -1 if nothing more can be offered. */
static int choose_type(const sts_offer_settings *offer_settings, const candidate_list *by_type, int position,
                       sts_rng *rng) {
    int total = 0;

    if (offer_settings->style == STS_OFFER_ONE_OF_EACH) {
        for (int wau = 0; wau < 3; wau++) {
            int type = (position + wau) % 3;
            if (by_type[type].count > 0)
                return type;
        }
        return -1;
    }

    /* Only types that still have a card take part, so no roll is ever wasted. By card, a type weighs
     * as many as the cards it has left. */
    for (int type = 0; type < 3; type++)
        if (by_type[type].count > 0)
            total += type_weight(offer_settings, by_type, type);
    if (total > 0) {
        int roll = (int)sts_rng_below(rng, (uint32_t)total);

        for (int type = 0; type < 3; type++) {
            if (by_type[type].count == 0)
                continue;
            if (roll < type_weight(offer_settings, by_type, type))
                return type;
            roll -= type_weight(offer_settings, by_type, type);
        }
    }
    return -1;
}

static int tier_card_count(const tier_candidates *tier) {
    return tier->by_type[0].count + tier->by_type[1].count + tier->by_type[2].count;
}

/* The tier for a pick's offers, from the weights alone, so two players with the same roll and weights
 * get the same tier whatever cards each has left; a tier with none falls back (fallback_tier). The
 * roll is tier_roll if given, else from rng. Returns -1 if no tier has a weight. */
static int roll_tier(const sts_offer_settings *offer_settings, const uint32_t *tier_roll, sts_rng *rng) {
    int total = 0;

    if (!offer_settings->rarity)
        return 0;
    for (int tier = 0; tier < STS_TIER_COUNT; tier++)
        if (offer_settings->rarity_weights[tier] > 0)
            total += offer_settings->rarity_weights[tier];
    if (total <= 0)
        return -1;
    int roll = tier_roll ? (int)(*tier_roll % (uint32_t)total) : (int)sts_rng_below(rng, (uint32_t)total);
    for (int tier = 0; tier < STS_TIER_COUNT; tier++) {
        if (offer_settings->rarity_weights[tier] <= 0)
            continue;
        if (roll < offer_settings->rarity_weights[tier])
            return tier;
        roll -= offer_settings->rarity_weights[tier];
    }
    return -1;
}

/* The tier to continue from once this one has no cards left: the nearest with any, the lower one
 * first. Tiers with weight 0 were never filled, so they are never used. Returns -1 if none has. */
static int fallback_tier(const tier_candidates *tiers, int tier) {
    static const int steps[] = {-1, 1, -2, 2};

    for (int wau = 0; wau < 4; wau++) {
        int other = tier + steps[wau];

        if (other >= 0 && other < STS_TIER_COUNT && tier_card_count(&tiers[other]) > 0)
            return other;
    }
    return -1;
}

/* The weight of copies_min + extra copies. */
static int copies_weight(const sts_offer_settings *offer_settings, int extra) {
    static const int tapering[] = {6, 3, 2, 1};

    if (offer_settings->copy_odds == STS_COPY_ODDS_FALLING)
        return offer_settings->copies_max - offer_settings->copies_min + 1 - extra;
    if (offer_settings->copy_odds == STS_COPY_ODDS_TAPERING)
        return extra < (int)(sizeof tapering / sizeof tapering[0]) ? tapering[extra] : 1;
    return 1;
}

/* The weight of an offer of this many copies. */
static int weight_of_copies(const sts_offer_settings *offer_settings, int copies) {
    return copies_weight(offer_settings, copies - offer_settings->copies_min);
}

/* How many copies an offer gives, from min_copies up to max_copies. Each number weighs what it
 * would over the whole range, so the numbers that fit keep their proportions. */
static int roll_copies(const sts_offer_settings *offer_settings, int min_copies, int max_copies, sts_rng *rng) {
    int total = 0;
    int copies;

    for (copies = min_copies; copies <= max_copies; copies++)
        total += weight_of_copies(offer_settings, copies);
    int roll = (int)sts_rng_below(rng, (uint32_t)total);
    for (copies = min_copies; copies < max_copies; copies++) {
        int weight = weight_of_copies(offer_settings, copies);

        if (roll < weight)
            break;
        roll -= weight;
    }
    return copies;
}

/* ---------- the same total of copies for both players of a match ---------- */

/* The most copies one offer is counted with when spreading a total; the game's copy limit, which the
 * rules never exceed. */
#define SPREAD_OFFER_MAX 4
#define SPREAD_TOTAL_MAX (STS_OFFER_MAX * SPREAD_OFFER_MAX)

/* The total of copies a match's offers give, the same on both machines: offer_count offers' copies,
 * rolled over the whole range from the match's roll. */
static int shared_copies_total(const sts_offer_settings *offer_settings, uint32_t match_roll) {
    sts_rng rng;
    int total = 0;

    /* Its own stream, so the total says nothing about the tier the roll's remainder picked. */
    sts_rng_seed(&rng, match_roll, 0x636F70696573uLL);
    for (int wau = 0; wau < offer_settings->offer_count && wau < STS_OFFER_MAX; wau++)
        total += roll_copies(offer_settings, offer_settings->copies_min, offer_settings->copies_max, &rng);
    return total;
}

/* Gives count offers copies that add up to target, or the nearest total their limits allow (the
 * lower one if two are as near). Each way to spread it is as likely as rolling it offer by offer
 * with the copy odds would make it. ways[offer][total] is the weight of all the ways the offers from
 * that one on can give that total. */
static void spread_copies(const sts_offer_settings *offer_settings, int target, const int *min_copies,
                          const int *max_copies, int count, sts_rng *rng, sts_offer *out) {
    static uint64_t ways[STS_OFFER_MAX + 1][SPREAD_TOTAL_MAX + 1];
    int highest[STS_OFFER_MAX];
    int best = -1;

    memset(ways, 0, sizeof ways);
    ways[count][0] = 1;
    for (int wau = count - 1; wau >= 0; wau--) {
        highest[wau] = min_int(max_copies[wau], SPREAD_OFFER_MAX);
        for (int total = 0; total <= SPREAD_TOTAL_MAX; total++)
            for (int copies = min_copies[wau]; copies <= highest[wau] && copies <= total; copies++)
                ways[wau][total] += (uint64_t)weight_of_copies(offer_settings, copies) * ways[wau + 1][total - copies];
    }
    for (int total = 0; total <= SPREAD_TOTAL_MAX; total++)
        if (ways[0][total] > 0 && (best < 0 || distance(total, target) < distance(best, target)))
            best = total;
    if (best < 0)
        return;   /* not expected: each offer's own roll already fits its limits */
    for (int wau = 0; wau < count; wau++) {
        uint64_t roll = sts_rng_below64(rng, ways[wau][best]);
        int copies;

        for (copies = min_copies[wau]; copies < highest[wau]; copies++) {
            uint64_t weight = copies > best ? 0
                : (uint64_t)weight_of_copies(offer_settings, copies) * ways[wau + 1][best - copies];

            if (roll < weight)
                break;
            roll -= weight;
        }
        out[wau].copies = copies;
        best -= copies;
    }
}

/* The tier of an offer already made; with rarity off, every card is in the first. */
static int offer_tier(const sts_offer_context *context, const sts_offer *offer) {
    const sts_card *card = sts_card_db_find(context->db, context->character, offer->id);

    return card && context->settings->rarity ? sts_card_tier(card) : 0;
}

static int offers_total(const sts_offer *offers, int count) {
    int total = 0;

    for (int wau = 0; wau < count; wau++)
        total += offers[wau].copies;
    return total;
}

static int generate(const sts_offer_context *context, const uint32_t *tier_roll, const replaced_offers *replaced,
                    sts_rng *rng, sts_offer *out, int max_out) {
    const sts_card_db *db = context->db;
    int character = context->character;
    const sts_offer_settings *settings = context->settings;
    tier_candidates tiers[STS_TIER_COUNT];
    tier_candidates reserve[STS_TIER_COUNT];
    int min_copies[STS_OFFER_MAX];
    int max_copies[STS_OFFER_MAX];
    int wau;
    int tier;

    if (character < 0 || character >= STS_NUM_CHARACTERS)
        return -1;
    if (settings->offer_count < 0 || max_out < 0)
        return -1;
    if (settings->copies_min < 1 || settings->copies_max < settings->copies_min)
        return -1;

    for (tier = 0; tier < STS_TIER_COUNT; tier++)
        for (wau = 0; wau < 3; wau++) {
            tiers[tier].by_type[wau].count = 0;
            reserve[tier].by_type[wau].count = 0;
        }
    collect_candidates(context, &db->system, replaced, tiers, reserve);
    collect_candidates(context, &db->characters[character], replaced, tiers, reserve);

    int want = min_int(replaced ? replaced->count : settings->offer_count, max_out);
    tier = want <= 0 ? -1 : replaced ? offer_tier(context, &replaced->offers[0]) : roll_tier(settings, tier_roll, rng);
    for (wau = 0; wau < want; wau++) {
        if (tier >= 0 && tier_card_count(&tiers[tier]) == 0) {
            tiers[tier] = reserve[tier];
            memset(&reserve[tier], 0, sizeof reserve[tier]);
        }
        if (tier >= 0 && tier_card_count(&tiers[tier]) == 0)
            tier = fallback_tier(tiers, tier);
        /* No tier with a card left, or no type: nothing more can be offered. */
        int position = replaced ? replaced->offers[wau].type : wau;   /* one of each: the type it had */
        int type = tier < 0 ? -1 : choose_type(settings, tiers[tier].by_type, position, rng);
        if (type < 0 || tiers[tier].by_type[type].count <= 0)   /* a chosen type always has a card */
            break;
        /* Taken out of its list, so one set of offers never repeats a card. */
        candidate_list *list = &tiers[tier].by_type[type];
        int j = (int)sts_rng_below(rng, (uint32_t)list->count);
        candidate picked = list->items[j];
        list->items[j] = list->items[--list->count];

        out[wau].id = picked.card->id;
        out[wau].type = picked.card->type;
        out[wau].copies = roll_copies(settings, picked.min_copies, picked.max_copies, rng);
        if (wau < STS_OFFER_MAX) {
            min_copies[wau] = picked.min_copies;
            max_copies[wau] = picked.max_copies;
        }
    }
    if ((tier_roll || replaced) && wau > 0 && wau <= STS_OFFER_MAX) {
        int total = replaced ? offers_total(replaced->offers, replaced->count)
                             : shared_copies_total(settings, *tier_roll);

        spread_copies(settings, total, min_copies, max_copies, wau, rng, out);
    }
    return wau;
}

int sts_offer_generate(const sts_offer_context *context, sts_rng *rng, sts_offer *out, int max_out) {
    return generate(context, NULL, NULL, rng, out, max_out);
}

int sts_offer_generate_rolled(const sts_offer_context *context, uint32_t tier_roll, sts_rng *rng, sts_offer *out,
                              int max_out) {
    return generate(context, &tier_roll, NULL, rng, out, max_out);
}

int sts_offer_generate_instead(const sts_offer_context *context, const sts_offer *replaced, int count, sts_rng *rng,
                               sts_offer *out, int max_out) {
    replaced_offers request = { .offers = replaced, .count = count };

    if (count < 1)
        return -1;
    return generate(context, NULL, &request, rng, out, max_out);
}

int sts_offer_fit(const sts_offer_context *context, sts_offer *offer) {
    const sts_card *card = sts_card_db_find(context->db, context->character, offer->id);
    sts_offer fitted = *offer;

    if (!card)
        return 0;
    fitted.copies = max_int(min_int(offer->copies, max_copies_for(context, card)),
                            sts_offer_copies_min(context->settings, card));
    if (!sts_offer_is_valid(context, &fitted))
        return 0;
    *offer = fitted;
    return 1;
}

int sts_offer_is_valid(const sts_offer_context *context, const sts_offer *offer) {
    const sts_offer_settings *settings = context->settings;
    const sts_card *card = sts_card_db_find(context->db, context->character, offer->id);

    if (!card || !(settings->type_mask & STS_TYPE_BIT(card->type)))
        return 0;
    if (settings->rarity && settings->rarity_weights[sts_card_tier(card)] <= 0)
        return 0;
    return offer->copies >= sts_offer_copies_min(settings, card)
        && offer->copies <= max_copies_for(context, card);
}

/* ---------- applying a taken offer ---------- */

static int add_copies(sts_deck *deck, uint16_t id, int copies) {
    for (int wau = 0; wau < copies; wau++)
        if (sts_deck_add(deck, id) != 0)
            return 0;
    return 1;
}

/* Removes `count` cards at random from the listed deck positions. */
static void remove_random_of(sts_deck *deck, int *positions, int available, int count, sts_rng *rng) {
    uint16_t ids[STS_MAX_DECK];

    for (int wau = 0; wau < count; wau++) {
        int j = wau + (int)sts_rng_below(rng, (uint32_t)(available - wau));
        ids[wau] = deck->ids[positions[j]];
        positions[j] = positions[wau];
    }
    for (int wau = 0; wau < count; wau++)
        sts_deck_remove_one(deck, ids[wau]);
}

static sts_apply_status commit_full(sts_deck *deck, sts_deck *result, const sts_rules *rules) {
    if (sts_deck_validate(result, rules, NULL) != STS_DECK_OK)
        return STS_APPLY_ILLEGAL;
    sts_deck_sort(result);
    *deck = *result;
    return STS_APPLY_OK;
}

sts_apply_status sts_offer_apply_add(sts_deck *deck, const sts_offer *offer, const sts_rules *rules) {
    sts_deck result = *deck;
    sts_rules partial = *rules;

    partial.deck_min = 0;       /* a draft is below the minimum until it finishes */
    if (offer->copies < 1 || !add_copies(&result, offer->id, offer->copies))
        return STS_APPLY_ILLEGAL;
    return commit_full(deck, &result, &partial);
}

sts_apply_status sts_offer_apply_remove(sts_deck *deck, const sts_offer *offer, const sts_rules *rules) {
    sts_deck result = *deck;

    if (offer->copies < 1)
        return STS_APPLY_ILLEGAL;
    for (int wau = 0; wau < offer->copies; wau++)
        if (!sts_deck_remove_one(&result, offer->id))
            return STS_APPLY_BAD_REMOVAL;
    return commit_full(deck, &result, rules);
}

sts_apply_status sts_offer_replace_chosen(sts_deck *deck, const sts_offer *offer, const sts_rules *rules,
                                          const uint16_t *remove_ids, int remove_count) {
    sts_deck result = *deck;

    if (offer->copies < 1 || remove_count != offer->copies)
        return STS_APPLY_BAD_REMOVAL;
    for (int wau = 0; wau < remove_count; wau++)
        if (remove_ids[wau] == offer->id || !sts_deck_remove_one(&result, remove_ids[wau]))
            return STS_APPLY_BAD_REMOVAL;
    if (!add_copies(&result, offer->id, offer->copies))
        return STS_APPLY_ILLEGAL;
    return commit_full(deck, &result, rules);
}

/* Replaces random cards of the deck with the offer's copies: cards of this type, or any card with
 * type -1 (db unused then). Never copies of the card coming in. */
static sts_apply_status replace_random_of_type(sts_deck *deck, const sts_offer *offer, const sts_rules *rules,
                                               const sts_card_db *db, int character, int type, sts_rng *rng) {
    sts_deck result = *deck;
    int positions[STS_MAX_DECK];
    int count = 0;

    if (offer->copies < 1)
        return STS_APPLY_BAD_REMOVAL;
    for (int wau = 0; wau < result.count; wau++) {
        const sts_card *card = type < 0 ? NULL : sts_card_db_find(db, character, result.ids[wau]);

        if (result.ids[wau] != offer->id && (type < 0 || (card && card->type == type)))
            positions[count++] = wau;
    }
    if (count < offer->copies)
        return STS_APPLY_BAD_REMOVAL;
    remove_random_of(&result, positions, count, offer->copies, rng);
    if (!add_copies(&result, offer->id, offer->copies))
        return STS_APPLY_ILLEGAL;
    return commit_full(deck, &result, rules);
}

sts_apply_status sts_offer_replace_by_type(sts_deck *deck, const sts_offer *offer, const sts_rules *rules,
                                           const sts_card_db *db, int character, int type, sts_rng *rng) {
    if (type < 0)
        return STS_APPLY_BAD_REMOVAL;
    return replace_random_of_type(deck, offer, rules, db, character, type, rng);
}

sts_apply_status sts_offer_replace_random(sts_deck *deck, const sts_offer *offer, const sts_rules *rules,
                                          sts_rng *rng) {
    return replace_random_of_type(deck, offer, rules, NULL, 0, -1, rng);
}

int sts_replace_count_of_type(const sts_card_db *db, int character, const sts_deck *deck,
                              uint16_t offer_id, int type) {
    const sts_card *card = sts_card_db_find(db, character, offer_id);
    int count = count_of_type(db, character, deck, type);

    if (card && card->type == type)
        count -= sts_deck_count_of(deck, offer_id);
    return count;
}

unsigned sts_replace_types_available(const sts_card_db *db, int character, const sts_deck *deck,
                                     uint16_t offer_id, int copies) {
    unsigned mask = 0;

    for (int type = STS_CARD_SYSTEM; type <= STS_CARD_SPELL; type++)
        if (sts_replace_count_of_type(db, character, deck, offer_id, type) >= copies)
            mask |= STS_TYPE_BIT(type);
    return mask;
}

/* Card offers: what a player may pick during the draft or after a match.
 *
 * The pool is filtered BEFORE rolling, so an offer can never break the copy limit or
 * the deck size bounds and there is never a reroll. Offers may use a local RNG because
 * only the local player sees them; the chosen deck is what reaches the match.
 */
#ifndef STS_OFFER_H
#define STS_OFFER_H

#include <stdint.h>
#include "deck.h"
#include "pool.h"
#include "rng.h"
#include "rules.h"

/* What taking an offer does to the deck. */
typedef enum {
    STS_REWARD_ADD,      /* adds the copies; the deck grows */
    STS_REWARD_REPLACE,  /* adds the copies and removes as many others; the size is unchanged */
    STS_REWARD_REMOVE,   /* removes the copies; offers come from the deck, not the pool */
    STS_REWARD_SKIP      /* no offers */
} sts_reward_mode;

/* How REPLACE decides which cards leave the deck. */
typedef enum {
    STS_REPLACE_CHOOSE,   /* the player names the exact cards */
    STS_REPLACE_BY_TYPE,  /* the player names a type; random cards of that type leave */
    STS_REPLACE_RANDOM    /* random cards leave */
} sts_replace_control;

/* How an offer's card type is decided. The type comes first and the card second, or system
 * cards would dominate just by being the most numerous. */
typedef enum {
    STS_OFFER_WEIGHTED,     /* each offer rolls a type, using the weights */
    STS_OFFER_ONE_OF_EACH,  /* system, skill, spell in turn, moving on if a type has nothing */
    STS_OFFER_BY_CARD       /* every card as likely as any other, so a type with more cards comes up more */
} sts_offer_style;

/* How likely each number of copies is, from copies_min up to copies_max. */
typedef enum {
    STS_COPY_ODDS_EVEN,     /* every number as likely */
    STS_COPY_ODDS_FALLING,  /* 4:3:2:1 for 1 to 4 copies */
    STS_COPY_ODDS_TAPERING  /* 6:3:2:1: one copy half the time, each more copies less likely */
} sts_copy_odds;

/* Most offers one pick can show. */
#define STS_OFFER_MAX 8

/* Bits for sts_offer_settings.type_mask. */
#define STS_TYPE_BIT(card_type) (1u << (card_type))
#define STS_TYPE_ALL (STS_TYPE_BIT(STS_CARD_SYSTEM) | STS_TYPE_BIT(STS_CARD_SKILL) | STS_TYPE_BIT(STS_CARD_SPELL))

typedef struct {
    sts_reward_mode mode;
    int offer_count;      /* offers per pick */
    int copies_min;       /* copies per offer; equal min and max give a fixed count */
    int copies_max;
    unsigned type_mask;   /* which card types may be offered */
    sts_replace_control replace;  /* REPLACE only */
    sts_offer_style style;
    int weights[3];       /* STS_OFFER_WEIGHTED only; indexed by sts_card_type */
    /* With rarity on, each pick rolls one tier for all its offers, using rarity_weights (indexed by
     * sts_rarity: common, uncommon, rare), and offers only cards of that tier (see sts_card_tier).
     * A tier with weight 0 is never offered. */
    int rarity;
    int rarity_weights[STS_TIER_COUNT];
    sts_copy_odds copy_odds;
} sts_offer_settings;

typedef struct {
    uint16_t id;
    uint8_t type;         /* sts_card_type */
    int copies;
} sts_offer;

/* Whose offers and under which rules: what making or checking an offer needs. */
typedef struct {
    const sts_card_db *db;
    int character;
    const sts_deck *deck;                 /* the deck as it stands, before the offer is taken */
    const sts_rules *rules;
    const sts_offer_settings *settings;
    /* Cards never to offer, such as one the player banned. NULL and 0 for none. sts_offer_is_valid
     * ignores them, as they say what not to roll, not what is legal. */
    const uint16_t *excluded_ids;
    int excluded_count;
} sts_offer_context;

/* The fewest copies an offer of this card gives: copies_min, or STS_NEW_CARD_COPIES_MIN (as far as copies_max
 * allows, so one-card draft picks are unchanged) for a card the deck has none of that works better with more
 * than one copy: every skill card; the system cards Sacrificial Doll, Grimoire, Tengu Fan, Control Rod, Three
 * Heavenly Drops and the rare ones other than A Penny Saved; and the spells that level up, Yuyuko's
 * "Resurrection Butterflies" and Reisen's "Grand Patriot's Elixir". By decision (2026-12-23), in place of
 * the rule of 2026-12-21 that raised only rare skill and system cards, whatever the deck held. */
#define STS_NEW_CARD_COPIES_MIN 2
int sts_offer_copies_min(const sts_offer_context *context, const sts_card *card);

/* Fills out with up to min(offer_count, max_out) offers for distinct cards. A card is
 * only eligible if at least its fewest copies (sts_offer_copies_min) fit; copies are then rolled
 * between those and the most that fit, so a card close to a limit gets fewer copies. The
 * copy odds weigh each number as they would over the whole range: with falling odds, a card
 * that can only take 1 or 2 copies gets them 4:3, and one that needs 2 to 4 gets them 3:2:1.
 *
 * With rarity on, the tier is rolled from the weights. If it has no eligible card, or runs out
 * part way, the rest come from the nearest tier with a weight and a card left, the lower one
 * first: rare falls back to uncommon, then common.
 *
 * REPLACE counts the copy limit against the deck as it stands, before anything is
 * removed, so it stays legal whichever cards end up being replaced. With BY_TYPE, copies
 * are also limited to the largest type in the deck, so some type can always supply them.
 *
 * Returns the number of offers, which is less than requested when too few cards are
 * eligible and 0 when none are. Returns -1 for invalid arguments. */
int sts_offer_generate(const sts_offer_context *context, sts_rng *rng, sts_offer *out, int max_out);

/* As sts_offer_generate, for the reward after a match: the tier, and the total of copies over all
 * the offers, come from tier_roll (any number) instead of rng, so the two players of a match get the
 * same. Its remainder by the total weight picks the tier: two players with the same weights get the
 * same tier, even when one of them then falls back for lack of cards. The total is offer_count
 * offers' copies rolled from tier_roll with the copy odds, except that with 2 offers or more it never
 * leaves every offer at copies_min; each player's own rng then spreads it over their offers, weighted by
 * the copy odds, so 4/1/1 for one player can be 2/2/2 for the other. Each card
 * is picked only if its fewest copies leave the offers after it room within the total, so cards that come
 * with 2 or more (sts_offer_copies_min) are passed over when the total is low. If a player's cards cannot
 * take that total even so (near the copy limit, or with fewer offers), theirs is the nearest total they can
 * take, the lower one if two are as near. Cards still come from rng. */
int sts_offer_generate_rolled(const sts_offer_context *context, uint32_t tier_roll, sts_rng *rng, sts_offer *out,
                              int max_out);

/* Rolls stand-ins for `count` offers already made: as many again, of the first one's tier (a tier with
 * too few cards falls back as usual), with the same total of copies, picking cards as the rolled version
 * does, or the nearest total they can take. With
 * one offer of each type, each keeps its own type. The cards replaced come back only if their tier has
 * no other card left; context's excluded cards never do. Returns as sts_offer_generate. */
int sts_offer_generate_instead(const sts_offer_context *context, const sts_offer *replaced, int count, sts_rng *rng,
                               sts_offer *out, int max_out);

/* Lowers the offer's copies to the most that fit now, for one kept from an earlier reward, or raises
 * them to the card's fewest (one pinned before that rule). Returns 0, changing nothing, if the card
 * can no longer be offered at all. */
int sts_offer_fit(const sts_offer_context *context, sts_offer *offer);

/* Returns 1 if the generator could have made this exact offer: used to check an offer made
 * earlier, such as one from a save, against the rules now. With rarity on, that includes the
 * card's tier having a weight. */
int sts_offer_is_valid(const sts_offer_context *context, const sts_offer *offer);

/* ---------- applying a taken offer ----------
 *
 * Each function works on a copy and only changes the deck if the result is legal, so a
 * refused pick leaves it untouched. On success the deck is sorted, as the game stores it.
 * ADD and the draft allow a deck still below deck_min; the others require a legal deck. */
typedef enum {
    STS_APPLY_OK = 0,
    STS_APPLY_ILLEGAL,       /* the result would break the rules */
    STS_APPLY_BAD_REMOVAL    /* the deck cannot give up the requested cards */
} sts_apply_status;

sts_apply_status sts_offer_apply_add(sts_deck *deck, const sts_offer *offer, const sts_rules *rules);

sts_apply_status sts_offer_apply_remove(sts_deck *deck, const sts_offer *offer, const sts_rules *rules);

/* A replacement never removes copies of the card being added: that would waste the reward. */

/* CHOOSE: remove_ids lists remove_count cards, which must equal offer->copies. */
sts_apply_status sts_offer_replace_chosen(sts_deck *deck, const sts_offer *offer, const sts_rules *rules,
                                          const uint16_t *remove_ids, int remove_count);

/* BY_TYPE: removes offer->copies random cards of the given type. */
sts_apply_status sts_offer_replace_by_type(sts_deck *deck, const sts_offer *offer, const sts_rules *rules,
                                           const sts_card_db *db, int character, int type, sts_rng *rng);

/* RANDOM: removes offer->copies random cards. */
sts_apply_status sts_offer_replace_random(sts_deck *deck, const sts_offer *offer, const sts_rules *rules,
                                          sts_rng *rng);

/* How many cards of a type could leave the deck to make way for this offer. */
int sts_replace_count_of_type(const sts_card_db *db, int character, const sts_deck *deck,
                              uint16_t offer_id, int type);

/* Mask of the types that can give up `copies` cards for this offer: what a BY_TYPE
 * screen can let the player choose from. */
unsigned sts_replace_types_available(const sts_card_db *db, int character, const sts_deck *deck,
                                     uint16_t offer_id, int copies);

#endif

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "run.h"
#include "util.h"

/* 2 added the owed line; 3 the seed, restarts, offer time, rules and history; 5 the totals; 6 the seed
 * word; 7 the reward actions and the sets. Version 5 still loads, without a seed word, and 5 and 6 with no
 * action used and no sets; older versions are refused. */
#define RUN_FORMAT_VERSION 7
#define RUN_FORMAT_OLDEST 5
#define SEED_WORD_GROUP 4    /* a random seed word is two groups of this many characters */
#define CHECK_LINE_SIZE 15   /* "check " + 8 hex digits + newline */
#define MAX_TOKEN 64         /* the longest is an opponent's name, as two hex digits for each byte */

const char *sts_run_status_str(sts_run_status status) {
    switch (status) {
    case STS_RUN_OK:               return "ok";
    case STS_RUN_WRONG_PHASE:      return "not available in this phase";
    case STS_RUN_BAD_INDEX:        return "no such offer";
    case STS_RUN_BAD_CHOICE:       return "those cards cannot be removed";
    case STS_RUN_STUCK:            return "no eligible cards and the deck is too small";
    case STS_RUN_BAD_ARGUMENT:     return "bad argument";
    case STS_RUN_IO:               return "save file could not be read or written";
    case STS_RUN_DAMAGED:          return "save file is damaged";
    case STS_RUN_BAD_VERSION:      return "save file is from a different version";
    case STS_RUN_SETTINGS_CHANGED: return "save file was made under different rules";
    case STS_RUN_ILLEGAL:          return "save file breaks the rules";
    case STS_RUN_BAD_STARTER:      return "the starter has a card this character cannot use";
    }
    return "unknown";
}

/* The cards a roll may not offer: the banned one, the pinned one, which has an offer of its own, and
 * room for the offers beside one being replaced. */
typedef struct {
    uint16_t ids[STS_OFFER_MAX + 2];
    int count;
} excluded_cards;

static void exclude(excluded_cards *excluded, uint16_t id) {
    excluded->ids[excluded->count++] = id;
}

static excluded_cards cards_not_offered(const sts_run *run) {
    excluded_cards excluded = {{0}, 0};

    if (run->times_used[STS_ACTION_BAN])
        exclude(&excluded, run->banned_id);
    if (run->pinned.copies > 0)
        exclude(&excluded, run->pinned.id);
    return excluded;
}

/* Rolls the offers on screen. With tier_roll, the tier comes from it rather than the run's random state,
 * so the players of one match get the same tier. */
static void roll_offers(sts_run *run, const sts_card_db *db, const sts_rules *rules, const sts_offer_settings *cfg,
                        const uint32_t *tier_roll) {
    excluded_cards excluded = cards_not_offered(run);
    sts_offer_context context = { .db = db, .character = run->character, .deck = &run->deck, .rules = rules,
                                  .settings = cfg, .excluded_ids = excluded.ids, .excluded_count = excluded.count };
    int count = tier_roll
        ? sts_offer_generate_rolled(&context, *tier_roll, &run->rng, run->offers, STS_OFFER_MAX)
        : sts_offer_generate(&context, &run->rng, run->offers, STS_OFFER_MAX);

    run->offer_count = count > 0 ? count : 0;
    run->offer_frames = 0;
}

/* Puts the pinned offer after the others, if the deck can take it now. If not, it waits for a later reward. */
static void add_pinned_offer(sts_run *run, const sts_card_db *db, const sts_settings *settings) {
    sts_offer_context context = { .db = db, .character = run->character, .deck = &run->deck,
                                  .rules = &settings->rules, .settings = &settings->reward };
    sts_offer offer = run->pinned;

    if (offer.copies > 0 && settings->offer_pick == STS_OFFER_PICK_CHOOSE && run->offer_count < STS_OFFER_MAX
        && sts_offer_fit(&context, &offer))
        run->offers[run->offer_count++] = offer;
}

/* Rolls a reward's offers (see roll_offers), with the pinned one beside them. */
static void roll_reward(sts_run *run, const sts_card_db *db, const sts_settings *settings, const uint32_t *tier_roll) {
    roll_offers(run, db, &settings->rules, &settings->reward, tier_roll);
    add_pinned_offer(run, db, settings);
}

/* ---------- history ---------- */

static int copies_in(const sts_deck *deck, uint16_t id) {
    int count = 0;

    for (int wau = 0; wau < deck->count; wau++)
        count += deck->ids[wau] == id;
    return count;
}

/* Lists, in out, each card with more copies in the deck `more` than in `fewer`, once per extra copy. */
static int cards_gained(const sts_deck *more, const sts_deck *fewer, uint16_t *out) {
    int count = 0;

    for (int wau = 0; wau < more->count; wau++) {
        uint16_t id = more->ids[wau];
        int earlier;

        for (earlier = 0; earlier < wau; earlier++)
            if (more->ids[earlier] == id)
                break;
        if (earlier < wau)
            continue;   /* counted already */
        int extra = copies_in(more, id) - copies_in(fewer, id);
        if (extra > STS_RUN_CHANGE_MAX - count)
            extra = STS_RUN_CHANGE_MAX - count;   /* the record holds no more */
        for (int copy = 0; copy < extra; copy++)
            out[count++] = id;
    }
    return count;
}

static int clamp_rounds(int rounds) {
    if (rounds < 0)
        return 0;
    return rounds > 255 ? 255 : rounds;
}

/* ---------- sets ---------- */

/* Whether a match against this opponent goes on with the set being played. */
static int set_goes_on(const sts_set *set, const sts_opponent *against) {
    return set->matches > 0 && set->status != STS_SET_LEFT && !set->against.online == !against->online
           && strncmp(set->against.name, against->name, STS_OPPONENT_NAME_SIZE) == 0;
}

/* The set is over: whoever won more of its matches won it. */
static void close_set(sts_run *run) {
    int lost = run->set.matches - run->set.won;

    if (run->set.matches > 0) {
        run->sets_played++;
        run->sets_won += run->set.won > lost;
        run->sets_lost += run->set.won < lost;
    }
    memset(&run->set, 0, sizeof run->set);
}

int sts_run_leave_set(sts_run *run, const sts_match_result *cut_off, int quit) {
    if (run->set.matches == 0 || run->phase == STS_PHASE_FINISHED)
        return 0;
    if (cut_off && !quit && set_goes_on(&run->set, &cut_off->against))
        run->set.status = STS_SET_CUT_OFF;
    else if (run->set.status == STS_SET_PLAYING)
        run->set.status = STS_SET_LEFT;
    else
        return 0;   /* they had parted already */
    return 1;
}

/* A match is played: it joins the set, the totals and the history. */
static void record_match(sts_run *run, const sts_match_result *result) {
    if (run->set.matches == 0)
        run->set.against = result->against;
    run->set.matches++;
    run->set.won += result->won != 0;
    run->set.status = STS_SET_PLAYING;

    run->matches_played++;
    run->matches_won += result->won != 0;
    run->rounds_won += clamp_rounds(result->rounds_won);
    run->rounds_lost += clamp_rounds(result->rounds_lost);

    if (run->history_count == STS_RUN_HISTORY_MAX) {
        memmove(run->history, run->history + 1, sizeof run->history[0] * (STS_RUN_HISTORY_MAX - 1));
        run->history_count--;
        run->history_forgotten++;
    }
    sts_match_record *record = &run->history[run->history_count++];
    memset(record, 0, sizeof *record);
    record->won = (uint8_t)(result->won != 0);
    record->rounds_won = (uint8_t)clamp_rounds(result->rounds_won);
    record->rounds_lost = (uint8_t)clamp_rounds(result->rounds_lost);
    record->opponent = (int8_t)(result->opponent >= 0 && result->opponent < STS_NUM_CHARACTERS ? result->opponent : -1);
    record->pending = 1;
}

/* A match's reward is settled: records what it changed, from the deck as it was before. Rewards are
 * settled oldest first, so it belongs to the oldest match still pending. */
static void settle_reward(sts_run *run, const sts_deck *before) {
    for (int wau = 0; wau < run->history_count; wau++) {
        sts_match_record *record = &run->history[wau];

        if (record->pending) {
            record->pending = 0;
            record->added_count = (uint8_t)cards_gained(&run->deck, before, record->added);
            record->removed_count = (uint8_t)cards_gained(before, &run->deck, record->removed);
            return;
        }
    }
}

/* How many rare cards the draft has brought in: all the deck's rare ones, as starter cards are never
 * rare (sts_card_tier). */
static int drafted_rares(const sts_run *run, const sts_card_db *db) {
    int count = 0;

    for (int wau = 0; wau < run->deck.count; wau++) {
        const sts_card *card = sts_card_db_find(db, run->character, run->deck.ids[wau]);

        if (card && sts_card_tier(card) == STS_RARITY_RARE)
            count++;
    }
    return count;
}

/* The draft's offer settings as this run stands: no more rare once it has brought in draft_rare_max. */
static sts_offer_settings draft_offers(const sts_run *run, const sts_card_db *db, const sts_settings *settings) {
    sts_offer_settings cfg = settings->draft;

    if (cfg.rarity && settings->draft_rare_max >= 0 && drafted_rares(run, db) >= settings->draft_rare_max)
        cfg.rarity_weights[STS_RARITY_RARE] = 0;
    return cfg;
}

/* Rolls the next draft offers or finishes the draft, which ends when the deck reaches size_min. */
static sts_run_status advance_draft(sts_run *run, const sts_card_db *db, const sts_settings *settings) {
    if (run->deck.count < settings->rules.deck_min) {
        sts_offer_settings cfg = draft_offers(run, db, settings);

        roll_offers(run, db, &settings->rules, &cfg, NULL);
        if (run->offer_count > 0)
            return STS_RUN_OK;
    }
    run->offer_count = 0;
    run->offer_frames = 0;
    if (sts_deck_validate(&run->deck, &settings->rules, NULL) != STS_DECK_OK)
        return STS_RUN_STUCK;
    run->phase = STS_PHASE_READY;
    return STS_RUN_OK;
}

/* A random seed word, such as K7Q2-MX9P: capitals and digits that cannot be taken for one another (no 0,
 * O, 1 or I), in two groups, so it is easy to read out and type into [run] seed. */
static void random_seed_word(uint64_t random_bits, char word[STS_SEED_SIZE]) {
    static const char letters[] = "23456789ABCDEFGHJKLMNPQRSTUVWXYZ";
    sts_rng rng;
    int length = 0;

    sts_rng_seed(&rng, random_bits, 0x776F7264uLL);
    for (int wau = 0; wau < 2 * SEED_WORD_GROUP; wau++) {
        if (wau == SEED_WORD_GROUP)
            word[length++] = '-';
        word[length++] = letters[sts_rng_below(&rng, (uint32_t)(sizeof letters - 1))];
    }
    word[length] = 0;
}

/* The run's seed from its word: two different hashes of the word make the 64 bits. */
static uint64_t seed_from_word(const char *word) {
    size_t length = strlen(word);

    return ((uint64_t)sts_fnv1a(STS_FNV_START, word, length) << 32)
        | sts_fnv1a(STS_FNV_START ^ 0x5EED5EEDu, word, length);
}

sts_run_status sts_run_start(sts_run *run, const sts_card_db *db, const sts_settings *settings,
                             int character, uint64_t random_bits) {
    if (character < 0 || character >= STS_NUM_CHARACTERS)
        return STS_RUN_BAD_ARGUMENT;
    memset(run, 0, sizeof *run);
    run->settings_hash = sts_settings_hash(settings);
    run->character = character;
    run->phase = STS_PHASE_DRAFT;
    if (settings->seed[0])
        memcpy(run->seed_word, settings->seed, sizeof run->seed_word);
    else
        random_seed_word(random_bits, run->seed_word);
    run->seed = seed_from_word(run->seed_word);
    run->has_rules = 1;
    run->rules = *settings;
    sts_rng_seed(&run->rng, run->seed, (uint64_t)character);
    sts_settings_starter(settings, character, &run->deck);
    if (!sts_deck_cards_legal(db, character, &run->deck, NULL))
        return STS_RUN_BAD_STARTER;
    return advance_draft(run, db, settings);
}

const char *sts_run_check_starters(const sts_card_db *db, const sts_settings *settings) {
    static char message[96];

    for (int character = 0; character < STS_NUM_CHARACTERS; character++) {
        sts_deck starter;
        uint16_t bad_id;

        sts_settings_starter(settings, character, &starter);
        if (!sts_deck_cards_legal(db, character, &starter, &bad_id)) {
            snprintf(message, sizeof message, "%s's starter has card %d, which %s cannot use",
                     sts_character_name(character), bad_id, sts_character_name(character));
            return message;
        }
    }
    return NULL;
}

sts_run_status sts_run_draft_pick(sts_run *run, const sts_card_db *db, const sts_settings *settings, int index) {
    if (run->phase != STS_PHASE_DRAFT)
        return STS_RUN_WRONG_PHASE;
    if (index < 0 || index >= run->offer_count)
        return STS_RUN_BAD_INDEX;
    if (sts_offer_apply_add(&run->deck, &run->offers[index], &settings->rules) != STS_APPLY_OK)
        return STS_RUN_BAD_CHOICE;
    run->picks_done++;
    return advance_draft(run, db, settings);
}

static sts_apply_status apply_reward(sts_run *run, const sts_card_db *db, const sts_settings *settings,
                                     const sts_offer *offer, sts_replace_control replace,
                                     const sts_replace_choice *choice) {
    switch (settings->reward.mode) {
    case STS_REWARD_ADD:
        return sts_offer_apply_add(&run->deck, offer, &settings->rules);
    case STS_REWARD_REMOVE:
        return sts_offer_apply_remove(&run->deck, offer, &settings->rules);
    case STS_REWARD_REPLACE:
        switch (replace) {
        case STS_REPLACE_CHOOSE:
            if (!choice || !choice->remove_ids)
                return STS_APPLY_BAD_REMOVAL;
            return sts_offer_replace_chosen(&run->deck, offer, &settings->rules, choice->remove_ids,
                                            choice->remove_count);
        case STS_REPLACE_BY_TYPE:
            if (!choice)
                return STS_APPLY_BAD_REMOVAL;
            return sts_offer_replace_by_type(&run->deck, offer, &settings->rules, db, run->character, choice->type,
                                             &run->rng);
        case STS_REPLACE_RANDOM:
            return sts_offer_replace_random(&run->deck, offer, &settings->rules, &run->rng);
        }
        break;
    case STS_REWARD_SKIP:
        break;
    }
    return STS_APPLY_ILLEGAL;
}

/* The offers roll as usual, so their types follow the settings, and then one is kept. It stays saved
 * as the only offer, so a restart cannot change which card it was. */
static void keep_one_offer_at_random(sts_run *run) {
    int pick = (int)sts_rng_below(&run->rng, (uint32_t)run->offer_count);

    memcpy(run->rolled, run->offers, sizeof run->offers[0] * (size_t)run->offer_count);
    run->rolled_count = run->offer_count;
    run->rolled_pick = pick;
    run->offers[0] = run->offers[pick];
    run->offer_count = 1;
}

int sts_run_random_offer(sts_run *run) {
    return run->offer_count > 0 ? (int)sts_rng_below(&run->rng, (uint32_t)run->offer_count) : -1;
}

/* The reward for one match, from READY, before it is recorded. */
static void decide_reward(sts_run *run, const sts_card_db *db, const sts_settings *settings,
                          int won, uint32_t tier_roll, sts_reward_outcome *outcome) {
    int gets_offer;

    *outcome = STS_REWARD_NONE;
    run->rolled_count = 0;
    switch (settings->who_picks) {
    case STS_WHO_BOTH:   gets_offer = 1; break;
    case STS_WHO_WINNER: gets_offer = won != 0; break;
    case STS_WHO_LOSER:  gets_offer = won == 0; break;
    /* From the run's saved random state, so restarting the game cannot reroll it. */
    case STS_WHO_RANDOM: gets_offer = (int)sts_rng_below(&run->rng, 100) < settings->random_chance; break;
    default:             gets_offer = 0; break;
    }
    if (!gets_offer)
        return;

    roll_reward(run, db, settings, &tier_roll);
    if (run->offer_count == 0)
        return;
    if (settings->offer_pick == STS_OFFER_PICK_RANDOM) {
        keep_one_offer_at_random(run);

        /* With nothing left to choose, the change makes itself. */
        if (settings->reward.mode != STS_REWARD_REPLACE || settings->reward.replace == STS_REPLACE_RANDOM) {
            sts_offer offer = run->offers[0];

            run->offer_count = 0;
            if (apply_reward(run, db, settings, &offer, STS_REPLACE_RANDOM, NULL) == STS_APPLY_OK)
                *outcome = STS_REWARD_AUTO;
            return;
        }
    }
    run->phase = STS_PHASE_REWARD;
    *outcome = STS_REWARD_OFFERS;
}

/* What counts towards the end of the run, out of these matches and the sets that are over. */
static int count_towards_end(const sts_run *run, const sts_settings *settings, int matches, int won) {
    int sets = settings->run_ends == STS_RUN_ENDS_SETS;

    if (settings->run_ends == STS_RUN_ENDS_NEVER)
        return matches;
    switch (settings->run_ends_count) {
    case STS_RUN_COUNTS_WON:  return sets ? run->sets_won : won;
    case STS_RUN_COUNTS_LOST: return sets ? run->sets_lost : matches - won;
    default:                  return sets ? run->sets_played : matches;
    }
}

static int run_has_ended(const sts_run *run, const sts_settings *settings, int count) {
    return !run->endless && settings->run_ends != STS_RUN_ENDS_NEVER && count >= settings->run_ends_after;
}

/* The matches owed come after the one whose reward is next, so leaving them out counts up to it. ENDING
 * asks about the first one owed, so it counts. */
int sts_run_progress(const sts_run *run, const sts_settings *settings) {
    int first_left_out = run->phase == STS_PHASE_ENDING && run->owed_count > 0;
    int owed_won = 0;

    for (int wau = first_left_out; wau < run->owed_count; wau++)
        owed_won += run->owed_won[wau] != 0;
    return count_towards_end(run, settings, run->matches_played - (run->owed_count - first_left_out),
                             run->matches_won - owed_won);
}

/* The run is over, and its set with it: no reward still to come changes the deck. A set begun after the
 * last one of a run that ends after sets does not count, but its matches were played. */
static void finish_run(sts_run *run, const sts_settings *settings) {
    if (settings->run_ends == STS_RUN_ENDS_SETS
        && run_has_ended(run, settings, count_towards_end(run, settings, run->matches_played, run->matches_won)))
        memset(&run->set, 0, sizeof run->set);
    else
        close_set(run);
    while (run->history_count > 0 && run->history[run->history_count - 1].pending)
        settle_reward(run, &run->deck);
    run->offer_count = 0;
    run->offer_frames = 0;
    run->owed_count = 0;
    run->phase = STS_PHASE_FINISHED;
}

/* 1 if the set being played would be the run's last, once over: the run ends after sets, and this one
 * makes up the number. */
static int in_last_set(const sts_run *run, const sts_settings *settings) {
    int lost = run->set.matches - run->set.won;
    int counts = settings->run_ends_count == STS_RUN_COUNTS_WON ? run->set.won > lost
               : settings->run_ends_count == STS_RUN_COUNTS_LOST ? run->set.won < lost : 1;

    return settings->run_ends == STS_RUN_ENDS_SETS && run->set.matches > 0 && counts
        && run_has_ended(run, settings, sts_run_progress(run, settings) + 1);
}

int sts_run_asks_end(sts_run *run, const sts_settings *settings) {
    if (run->phase == STS_PHASE_READY && run->set.status == STS_SET_LEFT && in_last_set(run, settings))
        run->phase = STS_PHASE_ENDING;
    return run->phase == STS_PHASE_ENDING;
}

/* A match where the run ends is asked about with its reward owed; a set, with none. */
int sts_run_asks_about_set(const sts_run *run) {
    return run->phase == STS_PHASE_ENDING && run->owed_count == 0;
}

void sts_run_end(sts_run *run, const sts_settings *settings) {
    if (run->phase != STS_PHASE_DRAFT)
        finish_run(run, settings);
}

int sts_run_has_results(const sts_run *run) {
    return run->phase != STS_PHASE_DRAFT && run->phase != STS_PHASE_FINISHED && run->matches_played > 0;
}

/* The reward is owed first, before any owed after it, as it was before it came up. */
static void owe_first(sts_run *run, int won, uint32_t tier_roll) {
    memmove(run->owed_won + 1, run->owed_won, (size_t)run->owed_count);
    memmove(run->owed_roll + 1, run->owed_roll, (size_t)run->owed_count * sizeof run->owed_roll[0]);
    run->owed_won[0] = (uint8_t)(won != 0);
    run->owed_roll[0] = tier_roll;
    run->owed_count++;
}

/* The reward for one match, from READY. Unless offers wait, it is settled at once. At the match where the
 * run ends, the player is asked first: its card may never be played. */
static void reward_for_match(sts_run *run, const sts_card_db *db, const sts_settings *settings,
                             int won, uint32_t tier_roll, sts_reward_outcome *outcome) {
    sts_deck before = run->deck;

    if (run_has_ended(run, settings, sts_run_progress(run, settings))) {
        owe_first(run, won, tier_roll);
        run->phase = STS_PHASE_ENDING;
        *outcome = STS_REWARD_ASK_END;
        return;
    }
    decide_reward(run, db, settings, won, tier_roll, outcome);
    if (*outcome != STS_REWARD_OFFERS)
        settle_reward(run, &before);
}

/* From READY: starts owed rewards, oldest first, until one gives offers or none are left. */
static void start_owed_rewards(sts_run *run, const sts_card_db *db, const sts_settings *settings) {
    while (run->phase == STS_PHASE_READY && run->owed_count > 0) {
        int won = run->owed_won[0];
        uint32_t tier_roll = run->owed_roll[0];
        sts_reward_outcome outcome;

        run->owed_count--;
        memmove(run->owed_won, run->owed_won + 1, (size_t)run->owed_count);
        memmove(run->owed_roll, run->owed_roll + 1, (size_t)run->owed_count * sizeof run->owed_roll[0]);
        reward_for_match(run, db, settings, won, tier_roll, &outcome);
    }
}

/* The reward on screen is over, taken or not, its change made to the deck `before` it: READY, or on to
 * the owed ones. */
static void end_reward(sts_run *run, const sts_card_db *db, const sts_settings *settings, const sts_deck *before) {
    settle_reward(run, before);
    run->offer_count = 0;
    run->offer_frames = 0;
    run->phase = STS_PHASE_READY;
    start_owed_rewards(run, db, settings);
}

void sts_run_go_on(sts_run *run, const sts_card_db *db, const sts_settings *settings) {
    if (run->phase != STS_PHASE_ENDING)
        return;
    run->endless = 1;
    run->phase = STS_PHASE_READY;
    start_owed_rewards(run, db, settings);
}

sts_run_status sts_run_begin_reward(sts_run *run, const sts_card_db *db, const sts_settings *settings,
                                    const sts_match_result *result, sts_reward_outcome *outcome) {
    *outcome = STS_REWARD_NONE;
    if (!result)
        return STS_RUN_BAD_ARGUMENT;
    /* No match comes after the one that ends the run, even while its reward waits to come up. */
    if (run_has_ended(run, settings, count_towards_end(run, settings, run->matches_played, run->matches_won)))
        return STS_RUN_WRONG_PHASE;
    if ((run->phase != STS_PHASE_READY && run->phase != STS_PHASE_REWARD)
        || (run->phase == STS_PHASE_REWARD && run->owed_count >= STS_RUN_OWED_MAX))
        return STS_RUN_WRONG_PHASE;
    if (!set_goes_on(&run->set, &result->against))
        close_set(run);
    if (run->phase == STS_PHASE_REWARD) {
        record_match(run, result);
        run->owed_roll[run->owed_count] = result->tier_roll;
        run->owed_won[run->owed_count++] = (uint8_t)(result->won != 0);
        *outcome = STS_REWARD_OFFERS;
        return STS_RUN_OK;
    }
    record_match(run, result);
    reward_for_match(run, db, settings, result->won, result->tier_roll, outcome);
    return STS_RUN_OK;
}

/* ---------- reroll, pin, ban and skip ---------- */

/* No roll ever offers the pinned card, so the offer with its ID is the pinned one. */
int sts_run_pinned_offer(const sts_run *run) {
    if (run->pinned.copies > 0)
        for (int wau = 0; wau < run->offer_count; wau++)
            if (run->offers[wau].id == run->pinned.id)
                return wau;
    return -1;
}

int sts_run_can_use_action(const sts_run *run, const sts_settings *settings, sts_reward_action action, int index) {
    int pinned = sts_run_pinned_offer(run);

    if (run->phase != STS_PHASE_REWARD || settings->offer_pick != STS_OFFER_PICK_CHOOSE
        || settings->action_use == STS_USE_NEVER || run->times_used[action])
        return 0;
    if (action == STS_ACTION_SKIP)
        return 1;
    if (action == STS_ACTION_REROLL)
        return run->offer_count > (pinned >= 0);
    if (index < 0 || index >= run->offer_count || index == pinned)
        return 0;
    return action == STS_ACTION_BAN || run->offer_count > 1;
}

/* Rolls new offers in place of `count` from `first` on. The offers beside them are not offered twice. If
 * fewer cards can be offered, the ones after move up. Returns 0, changing only the random state, if
 * that would leave nothing to take. */
static int replace_offers(sts_run *run, const sts_card_db *db, const sts_settings *settings, int first, int count) {
    excluded_cards excluded = cards_not_offered(run);
    sts_offer rolled[STS_OFFER_MAX];
    int after = run->offer_count - first - count;

    for (int wau = 0; wau < run->offer_count; wau++)
        if ((wau < first || wau >= first + count) && wau != sts_run_pinned_offer(run))
            exclude(&excluded, run->offers[wau].id);
    sts_offer_context context = { .db = db, .character = run->character, .deck = &run->deck,
                                  .rules = &settings->rules, .settings = &settings->reward,
                                  .excluded_ids = excluded.ids, .excluded_count = excluded.count };
    int made = sts_offer_generate_instead(&context, &run->offers[first], count, &run->rng, rolled, STS_OFFER_MAX);

    if (made < 0 || first + made + after <= 0)
        return 0;
    memmove(&run->offers[first + made], &run->offers[first + count], (size_t)after * sizeof run->offers[0]);
    memcpy(&run->offers[first], rolled, (size_t)made * sizeof rolled[0]);
    run->offer_count = first + made + after;
    return 1;
}

/* Takes an offer off the screen without it changing the deck. */
static void set_offer_aside(sts_run *run, int index) {
    run->pinned = run->offers[index];
    run->offer_count--;
    memmove(&run->offers[index], &run->offers[index + 1], (size_t)(run->offer_count - index) * sizeof run->offers[0]);
}

sts_run_status sts_run_use_action(sts_run *run, const sts_card_db *db, const sts_settings *settings,
                                  sts_reward_action action, int index) {
    sts_run updated = *run;
    int done = 1;

    if (run->phase != STS_PHASE_REWARD)
        return STS_RUN_WRONG_PHASE;
    if (!sts_run_can_use_action(run, settings, action, index))
        return STS_RUN_BAD_ARGUMENT;
    updated.times_used[action]++;
    switch (action) {
    case STS_ACTION_REROLL:
        /* The pinned offer, always the last, stays. */
        done = replace_offers(&updated, db, settings, 0, run->offer_count - (sts_run_pinned_offer(run) >= 0));
        break;
    case STS_ACTION_BAN:
        updated.banned_id = run->offers[index].id;
        done = replace_offers(&updated, db, settings, index, 1);
        break;
    case STS_ACTION_PIN:
        set_offer_aside(&updated, index);
        break;
    case STS_ACTION_SKIP:
        end_reward(&updated, db, settings, &run->deck);
        break;
    case STS_ACTION_COUNT:
        break;
    }
    if (!done)
        return STS_RUN_BAD_CHOICE;
    *run = updated;
    return STS_RUN_OK;
}

sts_run_status sts_run_reward_pick(sts_run *run, const sts_card_db *db, const sts_settings *settings,
                                   int index, const sts_replace_choice *choice) {
    sts_deck before = run->deck;

    if (run->phase != STS_PHASE_REWARD)
        return STS_RUN_WRONG_PHASE;
    if (index < 0 || index >= run->offer_count)
        return STS_RUN_BAD_INDEX;
    if (apply_reward(run, db, settings, &run->offers[index], settings->reward.replace, choice) != STS_APPLY_OK)
        return STS_RUN_BAD_CHOICE;
    if (index == sts_run_pinned_offer(run))
        memset(&run->pinned, 0, sizeof run->pinned);
    end_reward(run, db, settings, &before);
    return STS_RUN_OK;
}

/* A random type of those in mask, or -1 if it has none. */
static int random_type_of(sts_rng *rng, unsigned mask) {
    int types[3];
    int type_count = 0;

    for (int wau = 0; wau < 3; wau++)
        if (mask & STS_TYPE_BIT(wau))
            types[type_count++] = wau;
    if (type_count == 0)
        return -1;
    return types[sts_rng_below(rng, (uint32_t)type_count)];
}

/* For REPLACE by choice, the offer's copies of cards that leave, into remove_ids: the cards chosen, then
 * random others that can leave (not the card coming in, and not a copy already chosen). Returns 0 if a
 * chosen card cannot leave or too few others can. */
static int removals_on_time_out(const sts_deck *deck, const sts_offer *offer, const uint16_t *chosen_ids,
                                int chosen_count, sts_rng *rng, uint16_t *remove_ids) {
    int candidates[STS_MAX_DECK];
    int candidate_count = 0;

    if (chosen_count < 0 || chosen_count > offer->copies)
        return 0;
    for (int wau = 0; wau < deck->count; wau++)
        if (deck->ids[wau] != offer->id)
            candidates[candidate_count++] = wau;
    for (int wau = 0; wau < chosen_count; wau++) {
        int j = 0;
        while (j < candidate_count && deck->ids[candidates[j]] != chosen_ids[wau])
            j++;
        if (j == candidate_count)
            return 0;
        remove_ids[wau] = chosen_ids[wau];
        candidates[j] = candidates[--candidate_count];
    }
    for (int wau = chosen_count; wau < offer->copies; wau++) {
        if (candidate_count == 0)
            return 0;
        int j = (int)sts_rng_below(rng, (uint32_t)candidate_count);
        remove_ids[wau] = deck->ids[candidates[j]];
        candidates[j] = candidates[--candidate_count];
    }
    return 1;
}

sts_run_status sts_run_reward_time_out(sts_run *run, const sts_card_db *db, const sts_settings *settings,
                                       int index, const uint16_t *chosen_ids, int chosen_count, int type) {
    if (run->phase != STS_PHASE_REWARD || run->offer_count <= 0)
        return STS_RUN_WRONG_PHASE;
    if (index < 0)
        index = (int)sts_rng_below(&run->rng, (uint32_t)run->offer_count);
    if (index >= run->offer_count)
        return STS_RUN_BAD_INDEX;
    const sts_offer *offer = &run->offers[index];
    if (settings->reward.mode != STS_REWARD_REPLACE || settings->reward.replace == STS_REPLACE_RANDOM)
        return sts_run_reward_pick(run, db, settings, index, NULL);

    sts_replace_choice choice;
    memset(&choice, 0, sizeof choice);
    if (settings->reward.replace == STS_REPLACE_BY_TYPE) {
        unsigned mask = sts_replace_types_available(db, run->character, &run->deck, offer->id, offer->copies);

        if (type < 0 || !(mask & STS_TYPE_BIT(type)))
            type = random_type_of(&run->rng, mask);
        if (type < 0)
            return STS_RUN_BAD_CHOICE;
        choice.type = type;
        return sts_run_reward_pick(run, db, settings, index, &choice);
    }

    uint16_t remove_ids[STS_MAX_DECK];
    if (!removals_on_time_out(&run->deck, offer, chosen_ids, chosen_count, &run->rng, remove_ids))
        return STS_RUN_BAD_CHOICE;
    choice.remove_ids = remove_ids;
    choice.remove_count = offer->copies;
    return sts_run_reward_pick(run, db, settings, index, &choice);
}

/* ---------- save format ---------- */

static const char *phase_name(sts_run_phase phase) {
    switch (phase) {
    case STS_PHASE_DRAFT:  return "draft";
    case STS_PHASE_READY:  return "ready";
    case STS_PHASE_REWARD: return "reward";
    case STS_PHASE_FINISHED: return "finished";
    case STS_PHASE_ENDING: return "ending";
    }
    return "?";
}

size_t sts_run_serialize(const sts_run *run, char *buf, size_t cap) {
    size_t offset = 0;

#define PUT(...) do { if (!sts_append(buf, cap, &offset, __VA_ARGS__)) return 0; } while (0)

    if (cap == 0)
        return 0;
    PUT("sts_run %d\n", RUN_FORMAT_VERSION);
    PUT("settings %08x\n", (unsigned)run->settings_hash);
    PUT("character %d\n", run->character);
    PUT("phase %s\n", phase_name(run->phase));
    PUT("picks %d\n", run->picks_done);
    PUT("matches %d %d %d %d\n", run->matches_played, run->matches_won, run->rounds_won, run->rounds_lost);
    PUT("rng %08x %08x %08x %08x\n",
        (unsigned)(run->rng.state >> 32), (unsigned)(run->rng.state & 0xFFFFFFFFu),
        (unsigned)(run->rng.inc >> 32), (unsigned)(run->rng.inc & 0xFFFFFFFFu));
    PUT("deck %d", run->deck.count);
    for (int wau = 0; wau < run->deck.count; wau++)
        PUT(" %u", (unsigned)run->deck.ids[wau]);
    PUT("\n");
    PUT("offers %d", run->offer_count);
    for (int wau = 0; wau < run->offer_count; wau++)
        PUT(" %u %u %d", (unsigned)run->offers[wau].id, (unsigned)run->offers[wau].type, run->offers[wau].copies);
    PUT("\n");
    PUT("owed %d", run->owed_count);
    for (int wau = 0; wau < run->owed_count; wau++)
        PUT(" %d %08x", (int)run->owed_won[wau], (unsigned)run->owed_roll[wau]);
    PUT("\n");
    PUT("seed %08x %08x\n", (unsigned)(run->seed >> 32), (unsigned)(run->seed & 0xFFFFFFFFu));
    /* A count first, as a run loaded from format 5 has no word. */
    if (run->seed_word[0])
        PUT("seed_word 1 %s\n", run->seed_word);
    else
        PUT("seed_word 0\n");
    PUT("restarts %d\n", run->restarts);
    PUT("offer_frames %d\n", run->offer_frames);
    /* How often each action was used, then the banned card and the pinned offer, each after a count. */
    PUT("actions %d %d %d %d", run->times_used[STS_ACTION_REROLL], run->times_used[STS_ACTION_PIN],
        run->times_used[STS_ACTION_BAN], run->times_used[STS_ACTION_SKIP]);
    if (run->times_used[STS_ACTION_BAN])
        PUT(" 1 %u", (unsigned)run->banned_id);
    else
        PUT(" 0");
    if (run->pinned.copies > 0)
        PUT(" 1 %u %u %d\n", (unsigned)run->pinned.id, (unsigned)run->pinned.type, run->pinned.copies);
    else
        PUT(" 0\n");
    PUT("sets %d %d %d\n", run->sets_played, run->sets_won, run->sets_lost);
    /* The set being played: its matches, those won, how it stands, and the opponent: online or not, and
     * the name in hex (it may hold any bytes), or "-" for none. */
    PUT("set %d %d %d %d ", run->set.matches, run->set.won, (int)run->set.status, run->set.against.online != 0);
    if (!run->set.against.name[0])
        PUT("-");
    for (int wau = 0; wau < STS_OPPONENT_NAME_SIZE - 1 && run->set.against.name[wau]; wau++)
        PUT("%02x", (unsigned)(unsigned char)run->set.against.name[wau]);
    PUT("\n");
    PUT("endless %d\n", run->endless != 0);
    if (run->has_rules) {
        int count = sts_settings_rule_count();

        PUT("rules %d", count);
        for (int wau = 0; wau < count; wau++) {
            char rule[MAX_TOKEN];

            if (!sts_settings_rule_text(&run->rules, wau, rule, sizeof rule))
                return 0;
            PUT(" %s", rule);
        }
        PUT("\n");
    } else {
        PUT("rules 0\n");
    }
    /* One line per match: won, rounds won and lost, opponent + 1 (0 if not known), pending, then
     * the cards that came in and the cards that left, each as a count and the IDs. */
    PUT("history %d %d\n", run->history_count, run->history_forgotten);
    for (int wau = 0; wau < run->history_count; wau++) {
        const sts_match_record *record = &run->history[wau];

        PUT("match %d %d %d %d %d %d", (int)record->won, (int)record->rounds_won, (int)record->rounds_lost,
            record->opponent + 1, (int)record->pending, (int)record->added_count);
        for (int card = 0; card < record->added_count; card++)
            PUT(" %u", (unsigned)record->added[card]);
        PUT(" %d", (int)record->removed_count);
        for (int card = 0; card < record->removed_count; card++)
            PUT(" %u", (unsigned)record->removed[card]);
        PUT("\n");
    }
    uint32_t check = sts_fnv1a(STS_FNV_START, buf, offset);
    PUT("check %08x\n", (unsigned)check);
#undef PUT
    return offset;
}

/* A cursor over whitespace-separated tokens. */
typedef struct {
    const char *cursor;
    const char *end;
} reader;

static int next_token(reader *stream, char *out) {
    size_t length = 0;

    while (stream->cursor < stream->end && (*stream->cursor == ' ' || *stream->cursor == '\n'))
        stream->cursor++;
    while (stream->cursor < stream->end && *stream->cursor != ' ' && *stream->cursor != '\n') {
        if (length + 1 >= MAX_TOKEN)
            return 0;
        out[length++] = *stream->cursor++;
    }
    out[length] = 0;
    return length > 0;
}

static int expect(reader *stream, const char *word) {
    char token[MAX_TOKEN];
    return next_token(stream, token) && strcmp(token, word) == 0;
}

static int read_int(reader *stream, int max, int *out) {
    char token[MAX_TOKEN];
    char *stop;

    if (!next_token(stream, token) || token[0] < '0' || token[0] > '9')
        return 0;
    unsigned long value = strtoul(token, &stop, 10);
    if (*stop || value > (unsigned long)max)
        return 0;
    *out = (int)value;
    return 1;
}

static int read_hex32(reader *stream, uint32_t *out) {
    char token[MAX_TOKEN];
    char *stop;

    if (!next_token(stream, token) || strlen(token) != 8)
        return 0;
    *out = (uint32_t)strtoul(token, &stop, 16);
    return *stop == 0;
}

static int read_phase(reader *stream, sts_run_phase *out) {
    char token[MAX_TOKEN];

    if (!next_token(stream, token))
        return 0;
    if (strcmp(token, "draft") == 0)
        *out = STS_PHASE_DRAFT;
    else if (strcmp(token, "ready") == 0)
        *out = STS_PHASE_READY;
    else if (strcmp(token, "reward") == 0)
        *out = STS_PHASE_REWARD;
    else if (strcmp(token, "finished") == 0)
        *out = STS_PHASE_FINISHED;
    else if (strcmp(token, "ending") == 0)
        *out = STS_PHASE_ENDING;
    else
        return 0;
    return 1;
}

/* A count and that many card IDs. */
static int read_cards(reader *stream, uint16_t *ids, uint8_t *count) {
    int number;

    if (!read_int(stream, STS_RUN_CHANGE_MAX, &number))
        return 0;
    for (int wau = 0; wau < number; wau++) {
        int value;
        if (!read_int(stream, 0xFFFF, &value))
            return 0;
        ids[wau] = (uint16_t)value;
    }
    *count = (uint8_t)number;
    return 1;
}

/* The seed word line of format 6: a count, and the word if there is one. */
static int read_seed_word(reader *stream, char word[STS_SEED_SIZE]) {
    char token[MAX_TOKEN];
    int count;

    if (!expect(stream, "seed_word") || !read_int(stream, 1, &count))
        return 0;
    if (count == 0)
        return 1;
    if (!next_token(stream, token) || strlen(token) >= STS_SEED_SIZE)
        return 0;
    memcpy(word, token, strlen(token) + 1);
    return 1;
}

static int read_offer(reader *stream, sts_offer *out) {
    int id;
    int type;

    if (!read_int(stream, 0xFFFF, &id) || !read_int(stream, STS_CARD_SPELL, &type)
        || !read_int(stream, STS_MAX_DECK, &out->copies))
        return 0;
    out->id = (uint16_t)id;
    out->type = (uint8_t)type;
    return 1;
}

/* The actions line of format 7. */
static int read_actions(reader *stream, sts_run *out) {
    int count;
    int value;

    if (!expect(stream, "actions"))
        return 0;
    for (int action = 0; action < STS_ACTION_COUNT; action++)
        if (!read_int(stream, 1000000000, &out->times_used[action]))
            return 0;
    if (!read_int(stream, 1, &count) || count != out->times_used[STS_ACTION_BAN])
        return 0;
    if (count) {
        if (!read_int(stream, 0xFFFF, &value))
            return 0;
        out->banned_id = (uint16_t)value;
    }
    return read_int(stream, 1, &count) && (count == 0 || read_offer(stream, &out->pinned));
}

static int hex_digit(char letter) {
    if (letter >= '0' && letter <= '9')
        return letter - '0';
    return letter >= 'a' && letter <= 'f' ? letter - 'a' + 10 : -1;
}

/* The sets of format 7: those over, and the one being played; and whether the player chose to go on. */
static int read_sets(reader *stream, sts_run *out) {
    char token[MAX_TOKEN];
    sts_set *set = &out->set;
    int status;

    if (!expect(stream, "sets") || !read_int(stream, 1000000000, &out->sets_played)
        || !read_int(stream, 1000000000, &out->sets_won) || !read_int(stream, 1000000000, &out->sets_lost)
        || !expect(stream, "set") || !read_int(stream, 1000000000, &set->matches)
        || !read_int(stream, 1000000000, &set->won) || !read_int(stream, STS_SET_CUT_OFF, &status)
        || !read_int(stream, 1, &set->against.online)
        || !next_token(stream, token) || !expect(stream, "endless") || !read_int(stream, 1, &out->endless))
        return 0;
    set->status = (sts_set_status)status;
    if (strcmp(token, "-") == 0)
        return 1;
    size_t length = strlen(token);
    if (length % 2 != 0 || length / 2 >= STS_OPPONENT_NAME_SIZE)
        return 0;
    for (size_t wau = 0; wau < length / 2; wau++) {
        int high = hex_digit(token[wau * 2]);
        int low = hex_digit(token[wau * 2 + 1]);

        if (high < 0 || low < 0)
            return 0;
        set->against.name[wau] = (char)(high * 16 + low);
    }
    return 1;
}

/* The lines after the owed rewards. Rules this build does not know (or values it refuses) are not
 * damage: the run just cannot put its rules back. */
static int parse_run_details(reader *stream, int version, sts_run *out) {
    uint32_t seed_high;
    uint32_t seed_low;
    int count;
    int value;

    if (!expect(stream, "seed") || !read_hex32(stream, &seed_high) || !read_hex32(stream, &seed_low)
        || (version >= 6 && !read_seed_word(stream, out->seed_word))
        || !expect(stream, "restarts") || !read_int(stream, 1000000000, &out->restarts)
        || !expect(stream, "offer_frames") || !read_int(stream, 1000000000, &out->offer_frames)
        || (version >= 7 && !read_actions(stream, out))
        || (version >= 7 && !read_sets(stream, out))
        || !expect(stream, "rules") || !read_int(stream, 1000, &count))
        return 0;
    out->seed = ((uint64_t)seed_high << 32) | seed_low;

    sts_settings_defaults(&out->rules);
    out->has_rules = count > 0;
    for (int wau = 0; wau < count; wau++) {
        char rule[MAX_TOKEN];

        if (!next_token(stream, rule))
            return 0;
        if (sts_settings_set_rule(&out->rules, rule) != STS_SETTINGS_OK)
            out->has_rules = 0;
    }
    if (!out->has_rules)
        memset(&out->rules, 0, sizeof out->rules);

    if (!expect(stream, "history") || !read_int(stream, STS_RUN_HISTORY_MAX, &out->history_count)
        || !read_int(stream, 1000000000, &out->history_forgotten))
        return 0;
    for (int wau = 0; wau < out->history_count; wau++) {
        sts_match_record *record = &out->history[wau];

        if (!expect(stream, "match") || !read_int(stream, 1, &value))
            return 0;
        record->won = (uint8_t)value;
        if (!read_int(stream, 255, &value))
            return 0;
        record->rounds_won = (uint8_t)value;
        if (!read_int(stream, 255, &value))
            return 0;
        record->rounds_lost = (uint8_t)value;
        if (!read_int(stream, STS_NUM_CHARACTERS, &value))
            return 0;
        record->opponent = (int8_t)(value - 1);
        if (!read_int(stream, 1, &value))
            return 0;
        record->pending = (uint8_t)value;
        if (!read_cards(stream, record->added, &record->added_count)
            || !read_cards(stream, record->removed, &record->removed_count))
            return 0;
    }
    return 1;
}

/* 1 if the save ends in its checksum line and the checksum matches the text before it, whose length
 * goes into *body. */
static int checksum_matches(const char *text, size_t len, size_t *body) {
    char line[CHECK_LINE_SIZE + 1];
    reader stream;
    uint32_t stored;

    if (len < CHECK_LINE_SIZE)
        return 0;
    *body = len - CHECK_LINE_SIZE;
    memcpy(line, text + *body, CHECK_LINE_SIZE);
    line[CHECK_LINE_SIZE] = 0;
    stream.cursor = line;
    stream.end = line + CHECK_LINE_SIZE;
    if (line[CHECK_LINE_SIZE - 1] != '\n' || !expect(&stream, "check") || !read_hex32(&stream, &stored))
        return 0;
    return stored == sts_fnv1a(STS_FNV_START, text, *body);
}

/* The deck, the offers on screen and the rewards owed. */
static int parse_run_cards(reader *stream, sts_run *out) {
    int count;
    int value;

    if (!expect(stream, "deck") || !read_int(stream, STS_MAX_DECK, &count))
        return 0;
    for (int wau = 0; wau < count; wau++) {
        if (!read_int(stream, 0xFFFF, &value))
            return 0;
        out->deck.ids[wau] = (uint16_t)value;
    }
    out->deck.count = count;

    if (!expect(stream, "offers") || !read_int(stream, STS_OFFER_MAX, &count))
        return 0;
    for (int wau = 0; wau < count; wau++)
        if (!read_offer(stream, &out->offers[wau]))
            return 0;
    out->offer_count = count;

    if (!expect(stream, "owed") || !read_int(stream, STS_RUN_OWED_MAX, &count))
        return 0;
    for (int wau = 0; wau < count; wau++) {
        if (!read_int(stream, 1, &value) || !read_hex32(stream, &out->owed_roll[wau]))
            return 0;
        out->owed_won[wau] = (uint8_t)value;
    }
    out->owed_count = count;
    return 1;
}

sts_run_status sts_run_parse(const char *text, size_t len, sts_run *out) {
    reader stream;
    size_t body;
    uint32_t state_high;
    uint32_t state_low;
    uint32_t inc_high;
    uint32_t inc_low;
    int version;

    /* The checksum goes first: nothing below can then be trusted to be merely damaged. */
    if (!checksum_matches(text, len, &body))
        return STS_RUN_DAMAGED;

    memset(out, 0, sizeof *out);
    stream.cursor = text;
    stream.end = text + body;
    if (!expect(&stream, "sts_run") || !read_int(&stream, 1000000, &version))
        return STS_RUN_DAMAGED;
    if (version < RUN_FORMAT_OLDEST || version > RUN_FORMAT_VERSION)
        return STS_RUN_BAD_VERSION;

    if (!expect(&stream, "settings") || !read_hex32(&stream, &out->settings_hash)
        || !expect(&stream, "character") || !read_int(&stream, 1000, &out->character)
        || !expect(&stream, "phase") || !read_phase(&stream, &out->phase)
        || !expect(&stream, "picks") || !read_int(&stream, 1000000, &out->picks_done)
        || !expect(&stream, "matches") || !read_int(&stream, 1000000000, &out->matches_played)
        || !read_int(&stream, 1000000000, &out->matches_won) || !read_int(&stream, 1000000000, &out->rounds_won)
        || !read_int(&stream, 1000000000, &out->rounds_lost)
        || !expect(&stream, "rng") || !read_hex32(&stream, &state_high) || !read_hex32(&stream, &state_low)
        || !read_hex32(&stream, &inc_high) || !read_hex32(&stream, &inc_low))
        return STS_RUN_DAMAGED;
    out->rng.state = ((uint64_t)state_high << 32) | state_low;
    out->rng.inc = ((uint64_t)inc_high << 32) | inc_low;

    if (!parse_run_cards(&stream, out) || !parse_run_details(&stream, version, out))
        return STS_RUN_DAMAGED;
    return STS_RUN_OK;
}

sts_run_status sts_run_save(const char *path, const sts_run *run) {
    char text[STS_RUN_TEXT_MAX];
    char tmp[1024];
    size_t count = sts_run_serialize(run, text, sizeof text);

    if (count == 0 || strlen(path) + 5 > sizeof tmp)
        return STS_RUN_IO;
    snprintf(tmp, sizeof tmp, "%s.tmp", path);
    FILE *file = fopen(tmp, "wb");
    if (!file)
        return STS_RUN_IO;
    int ok = fwrite(text, 1, count, file) == count;
    ok = fflush(file) == 0 && ok;
    ok = fclose(file) == 0 && ok;
    if (!ok) {
        remove(tmp);
        return STS_RUN_IO;
    }
    /* On Windows rename will not replace an existing file. If the remove lands and the
     * rename does not, path.tmp is still complete and sts_run_load will use it. */
    if (rename(tmp, path) != 0) {
        remove(path);
        if (rename(tmp, path) != 0)
            return STS_RUN_IO;
    }
    return STS_RUN_OK;
}

static sts_run_status load_one(const char *path, sts_run *out) {
    size_t len = 0;
    char *text = sts_read_file(path, &len);

    if (!text)
        return STS_RUN_IO;
    sts_run_status status = sts_run_parse(text, len, out);
    free(text);
    return status;
}

sts_run_status sts_run_load(const char *path, sts_run *out) {
    char tmp[1024];

    if (strlen(path) + 5 > sizeof tmp)
        return STS_RUN_IO;
    snprintf(tmp, sizeof tmp, "%s.tmp", path);
    if (load_one(tmp, out) == STS_RUN_OK)
        return STS_RUN_OK;
    return load_one(path, out);
}

/* 1 if the offer is some copies of a card the run's character has, of the type it says. */
static int offer_names_card(const sts_run *run, const sts_card_db *db, const sts_offer *offer) {
    const sts_card *card = sts_card_db_find(db, run->character, offer->id);

    return card && card->type == offer->type && offer->copies >= 1;
}

sts_run_status sts_run_validate(const sts_run *run, const sts_card_db *db, const sts_settings *settings) {
    const sts_rules *rules = &settings->rules;
    sts_rules partial = *rules;

    if (run->settings_hash != sts_settings_hash(settings))
        return STS_RUN_SETTINGS_CHANGED;
    if (run->character < 0 || run->character >= STS_NUM_CHARACTERS)
        return STS_RUN_ILLEGAL;
    if (run->picks_done > settings->rules.deck_min)
        return STS_RUN_ILLEGAL;
    if (!sts_deck_cards_legal(db, run->character, &run->deck, NULL))
        return STS_RUN_ILLEGAL;

    /* A draft in progress is the only time the deck may be below size_min. */
    if (run->phase == STS_PHASE_DRAFT)
        partial.deck_min = 0;
    if (sts_deck_validate(&run->deck, &partial, NULL) != STS_DECK_OK)
        return STS_RUN_ILLEGAL;

    /* Offers wait in the draft and after a match, and at no other time. */
    if ((run->phase == STS_PHASE_DRAFT || run->phase == STS_PHASE_REWARD) != (run->offer_count != 0))
        return STS_RUN_ILLEGAL;
    if (run->history_count < 0 || run->history_count > STS_RUN_HISTORY_MAX || run->history_forgotten < 0)
        return STS_RUN_ILLEGAL;
    if (run->phase == STS_PHASE_DRAFT && run->history_count + run->history_forgotten > 0)
        return STS_RUN_ILLEGAL;
    if (run->owed_count < 0 || run->owed_count > STS_RUN_OWED_MAX
        || (run->owed_count > 0 && run->phase != STS_PHASE_REWARD && run->phase != STS_PHASE_ENDING)
        || (run->phase == STS_PHASE_ENDING && run->matches_played == 0))
        return STS_RUN_ILLEGAL;
    /* The owed matches are among those played, with their wins and losses. */
    int owed_won = 0;
    for (int wau = 0; wau < run->owed_count; wau++)
        owed_won += run->owed_won[wau] != 0;
    if (run->matches_won < owed_won || run->matches_played - run->matches_won < run->owed_count - owed_won
        || run->rounds_won < 0 || run->rounds_lost < 0)
        return STS_RUN_ILLEGAL;
    /* The sets are made up of matches played: at least one for each that is over, and the one going on. */
    if (run->sets_won < 0 || run->sets_lost < 0 || run->sets_played < 0 || run->set.matches < 0
        || run->set.won < 0 || run->sets_won > run->sets_played - run->sets_lost || run->set.won > run->set.matches
        || run->sets_played > run->matches_played - run->set.matches)
        return STS_RUN_ILLEGAL;
    for (int wau = 0; wau < run->offer_count; wau++)
        if (!offer_names_card(run, db, &run->offers[wau])
            || (run->times_used[STS_ACTION_BAN] && run->offers[wau].id == run->banned_id))
            return STS_RUN_ILLEGAL;
    if (run->pinned.copies != 0
        && (!run->times_used[STS_ACTION_PIN] || !offer_names_card(run, db, &run->pinned)))
        return STS_RUN_ILLEGAL;
    return STS_RUN_OK;
}

sts_run_status sts_run_adopt_rules(sts_run *run, const sts_card_db *db, const sts_settings *settings) {
    sts_offer_settings draft_cfg = draft_offers(run, db, settings);
    const sts_offer_settings *cfg = run->phase == STS_PHASE_DRAFT ? &draft_cfg : &settings->reward;
    sts_run updated = *run;

    updated.settings_hash = sts_settings_hash(settings);
    updated.has_rules = 1;
    updated.rules = *settings;
    sts_run_status status = sts_run_validate(&updated, db, settings);
    if (status != STS_RUN_OK)
        return status;

    sts_offer_context context = { .db = db, .character = updated.character, .deck = &updated.deck,
                                  .rules = &settings->rules, .settings = cfg };
    int offers_valid = 1;
    for (int wau = 0; wau < updated.offer_count; wau++)
        if (!sts_offer_is_valid(&context, &updated.offers[wau]))
            offers_valid = 0;

    /* Rules under which the run has already ended, at the match on screen or the last one, end it now. */
    int ended = run_has_ended(&updated, settings, sts_run_progress(&updated, settings));
    if ((updated.phase == STS_PHASE_READY || updated.phase == STS_PHASE_REWARD) && ended) {
        finish_run(&updated, settings);
        *run = updated;
        return STS_RUN_OK;
    }
    /* Asked about an end these rules do not have: it goes on, but the player made no choice. A match where
     * the run ends has its reward owed; a set has none. */
    if (updated.phase == STS_PHASE_ENDING && !(updated.owed_count > 0 ? ended : in_last_set(&updated, settings))) {
        updated.phase = STS_PHASE_READY;
        start_owed_rewards(&updated, db, settings);
        *run = updated;
        return STS_RUN_OK;
    }
    if (!offers_valid) {
        if (updated.phase == STS_PHASE_DRAFT) {
            status = advance_draft(&updated, db, settings);
            if (status != STS_RUN_OK)
                return status;
        } else {
            /* Not the match's own tier roll, which is not kept once its offers are on screen. */
            roll_reward(&updated, db, settings, NULL);
            if (updated.offer_count == 0) {
                /* Nothing can be offered under the new rules, so this reward ends with no change. */
                end_reward(&updated, db, settings, &run->deck);
            } else if (settings->offer_pick == STS_OFFER_PICK_RANDOM) {
                keep_one_offer_at_random(&updated);
            }
        }
    }
    *run = updated;
    return STS_RUN_OK;
}

int sts_run_rules_restorable(const sts_run *run) {
    return run->has_rules && sts_settings_hash(&run->rules) == run->settings_hash;
}

int sts_run_deck_after(const sts_run *run, int index, sts_deck *out) {
    *out = run->deck;
    if (index < -1 || index >= run->history_count)
        return 0;
    for (int match = run->history_count - 1; match > index; match--) {
        const sts_match_record *record = &run->history[match];

        for (int card = 0; card < record->added_count; card++)
            if (!sts_deck_remove_one(out, record->added[card]))
                return 0;
        for (int card = 0; card < record->removed_count; card++)
            if (sts_deck_add(out, record->removed[card]) != 0)
                return 0;
    }
    sts_deck_sort(out);
    return 1;
}

uint32_t sts_match_tier_roll(uint32_t match_seed) {
    sts_rng rng;

    /* Its own stream, so the roll says nothing about the match's other uses of the seed. */
    sts_rng_seed(&rng, match_seed, 0x7469657255uLL);
    return sts_rng_next(&rng);
}

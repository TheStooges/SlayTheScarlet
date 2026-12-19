/* A run: the starting draft, then a card offer after each match.
 *
 * All state, including the random state and any offers on screen, lives in sts_run and
 * is saved with it, so reloading shows the same offers and cannot reroll a pick. Run
 * state stays in the mod's own files; score123.dat and profiles are never touched here.
 */
#ifndef STS_RUN_H
#define STS_RUN_H

#include <stddef.h>
#include <stdint.h>
#include "deck.h"
#include "offer.h"
#include "pool.h"
#include "rng.h"
#include "settings.h"

typedef enum {
    STS_PHASE_DRAFT,    /* building the starting deck; offers are waiting */
    STS_PHASE_READY,    /* the deck is legal and can be played */
    STS_PHASE_REWARD,   /* a match ended and offers are waiting */
    STS_PHASE_FINISHED, /* the run is over: its deck can be viewed but not played */
    /* Its rules say it is over (run_ends): the player is asked whether it is, before anything else. Its last
     * match's reward is owed, for if it goes on. */
    STS_PHASE_ENDING
} sts_run_phase;

/* Matches whose reward waits behind an offer still on screen, as after a disconnect during an
 * offer and a reconnect without taking it. */
#define STS_RUN_OWED_MAX 32

/* Who a match was against, to tell one set from the next. */
#define STS_OPPONENT_NAME_SIZE 32

typedef struct {
    int online;                          /* only online can a set be picked up again after the players part */
    char name[STS_OPPONENT_NAME_SIZE];   /* their profile's name, taken on trust; empty for the computer */
} sts_opponent;

/* How a match went, from this player's side. */
typedef struct {
    int won;
    int rounds_won;
    int rounds_lost;
    int opponent;   /* the opponent's character, or -1 if not known */
    /* Picks the rarity of the reward's offers. The mod makes one per match, the same for both its
     * players: online from the match's seed (sts_match_tier_roll), so both machines agree. */
    uint32_t tier_roll;
    sts_opponent against;
} sts_match_result;

/* A match's tier roll from the seed its GAME_MATCH carries, which both machines have. */
uint32_t sts_match_tier_roll(uint32_t match_seed);

/* Deck manipulation: what a player may do to a reward's offers instead of just taking one. Each once per run
 * (or never, as settings action_use says), several on the same reward if they like. A save lists them in
 * this order. */
typedef enum {
    STS_ACTION_REROLL,  /* other offers come in place of these */
    STS_ACTION_PIN,     /* an offer is set aside, and comes back beside later rewards' until taken */
    STS_ACTION_BAN,     /* a card is never offered again in this run; another takes its place */
    STS_ACTION_SKIP,    /* the reward ends with nothing taken and the deck as it was */
    STS_ACTION_COUNT
} sts_reward_action;

/* The most cards one reward can bring in or take out. */
#define STS_RUN_CHANGE_MAX 8

/* The most matches a run remembers, at least the most a run can end after. A longer run forgets its
 * oldest; its totals (matches_won, rounds_won, rounds_lost) still count every match. */
#define STS_RUN_HISTORY_MAX 100

/* One match of a run and what its reward changed. */
typedef struct {
    uint8_t won;
    uint8_t rounds_won;
    uint8_t rounds_lost;
    int8_t opponent;        /* -1 if not known */
    uint8_t pending;        /* its reward is still on screen or owed, so the change is not known yet */
    uint8_t added_count;
    uint8_t removed_count;
    uint16_t added[STS_RUN_CHANGE_MAX];
    uint16_t removed[STS_RUN_CHANGE_MAX];
} sts_match_record;

/* How the set being played stands. */
typedef enum {
    STS_SET_PLAYING,   /* the players are still connected, as far as is known (or there is no set) */
    STS_SET_LEFT,      /* they parted between matches, or a player quit during one: it is over */
    STS_SET_CUT_OFF    /* the connection dropped during a match: it goes on when they meet again */
} sts_set_status;

/* The set being played: the matches against one opponent until the players disconnect, at least one. */
typedef struct {
    int matches;   /* 0 for no set */
    int won;
    sts_opponent against;
    sts_set_status status;
} sts_set;

typedef struct {
    uint32_t settings_hash;
    int character;
    sts_run_phase phase;
    int picks_done;
    int matches_played;
    int matches_won;        /* of matches_played */
    int rounds_won;         /* over every match played, for the score */
    int rounds_lost;
    /* The player chose to go on when asked whether the run was over: its rules no longer end it. Not part of
     * its rules, so it still follows them in every other way. */
    int endless;
    /* Sets that are over. A tied one is neither won nor lost. Kept whatever the settings, so a run can
     * take on rules that count them. */
    int sets_played;
    int sets_won;
    int sets_lost;
    sts_set set;            /* the one being played */
    sts_rng rng;
    sts_deck deck;
    sts_offer offers[STS_OFFER_MAX];
    int offer_count;
    /* Oldest first: whether each owed match was won. Only non-empty in REWARD and ENDING. */
    uint8_t owed_won[STS_RUN_OWED_MAX];
    uint32_t owed_roll[STS_RUN_OWED_MAX];   /* and each one's tier roll */
    int owed_count;
    uint64_t seed;          /* what the run was started with: made from seed_word */
    /* The word the seed was made from: the set seed, or a random one. Typed into [run] seed, it gives the
     * same draft again. Empty for a run saved before format 6. */
    char seed_word[STS_SEED_SIZE];
    int restarts;           /* how many times this character's run was started over before this one */
    int offer_frames;       /* frames spent on the offers on screen; the mod counts, the core resets */
    int times_used[STS_ACTION_COUNT];   /* by sts_reward_action: how often in this run */
    uint16_t banned_id;     /* only once BAN is used */
    /* The offer set aside: copies is 0 without one. Later rewards have it as their last offer, with
     * fewer copies if not all fit; here it keeps its own count. */
    sts_offer pinned;
    int has_rules;
    sts_settings rules;     /* the rules the run was made under (only the rule settings are saved) */
    sts_match_record history[STS_RUN_HISTORY_MAX];   /* oldest first */
    int history_count;
    int history_forgotten;  /* matches dropped from the front, so history[0] is match history_forgotten + 1 */
    /* The offers rolled before one was kept at random (offer_pick random), and which one was kept,
     * for the screen to show the pick being made. Set by the call that made the pick and not saved:
     * after a restart only the pick is left. */
    sts_offer rolled[STS_OFFER_MAX];
    int rolled_count;
    int rolled_pick;
} sts_run;

typedef enum {
    STS_RUN_OK = 0,
    STS_RUN_WRONG_PHASE,       /* that action is not available right now */
    STS_RUN_BAD_INDEX,         /* no such offer */
    STS_RUN_BAD_CHOICE,        /* the chosen removals are not possible; nothing changed */
    STS_RUN_STUCK,             /* no eligible card remains and the deck is below size_min */
    STS_RUN_BAD_ARGUMENT,
    STS_RUN_IO,                /* no save file, or it could not be read or written */
    STS_RUN_DAMAGED,           /* failed the checksum or could not be parsed */
    STS_RUN_BAD_VERSION,       /* written by a different save format version */
    STS_RUN_SETTINGS_CHANGED,  /* the save was made under different rules */
    STS_RUN_ILLEGAL,           /* intact, but its deck or offers break the rules */
    STS_RUN_BAD_STARTER        /* the starter has a card this character cannot use */
} sts_run_status;

const char *sts_run_status_str(sts_run_status status);

/* ---------- draft ---------- */

/* Starts a run in the draft phase with the first offers ready, the deck holding the starter
 * if it is enabled. Its seed word is the settings' set seed, or a random word made from random_bits;
 * the seed is made from the word, and each character gets its own sequence from it. Offers only reach
 * the local player, so random_bits may be local. */
sts_run_status sts_run_start(sts_run *run, const sts_card_db *db, const sts_settings *settings,
                             int character, uint64_t random_bits);

/* Returns NULL if every character can use every card of their starter, or a message naming the
 * first one who cannot. sts_settings_validate checks the starter's size and copies. */
const char *sts_run_check_starters(const sts_card_db *db, const sts_settings *settings);

/* Takes offer `index`. Rolls the next offers, or moves to READY when the picks are used
 * up or the deck is full. */
sts_run_status sts_run_draft_pick(sts_run *run, const sts_card_db *db, const sts_settings *settings, int index);

/* ---------- after a match ---------- */

typedef enum {
    STS_REWARD_NONE,    /* no change to the deck; still READY */
    STS_REWARD_AUTO,    /* nothing to choose (offer_pick and replacement random): the deck has changed; still READY */
    STS_REWARD_OFFERS,  /* offers are waiting; call sts_run_reward_pick */
    STS_REWARD_ASK_END  /* that match is where the run ends (settings run_ends): the run is ENDING */
} sts_reward_outcome;

/* Call once when a match ends, from READY or REWARD. The match joins the history and the totals, and goes
 * on with the set being played or, if that set is over, starts a new one. From REWARD the offers on screen
 * stay, the match's reward is owed until they are taken, and *outcome is OFFERS. When the reward of the
 * match where the run ends comes up (at once, or once the offers before it are taken), the run is ENDING
 * instead, with that reward owed: the player is asked (sts_run_end, sts_run_go_on). For a run that ends
 * after sets that is the first match after the last set, when that set's connection dropped during a match
 * and the next match was against someone else.
 * Returns STS_RUN_WRONG_PHASE from DRAFT, ENDING or FINISHED, after the match where the run ends, or when
 * STS_RUN_OWED_MAX rewards are already owed, leaving *outcome as NONE and the run as it was. */
sts_run_status sts_run_begin_reward(sts_run *run, const sts_card_db *db, const sts_settings *settings,
                                    const sts_match_result *result, sts_reward_outcome *outcome);

/* How far the run has come towards its end: the matches or sets that count (as settings run_ends and
 * run_ends_count say; every match for an endless run). Matches count up to and including the one whose
 * reward is on screen or came last, and not those owed after it; sets count once they are over. */
int sts_run_progress(const sts_run *run, const sts_settings *settings);

/* 1 if the action can be used now, on offer `index` (REROLL and SKIP are about them all and ignore it):
 * offers wait after a match for the player to choose from (not offer_pick random), the rules allow it
 * (action_use), and it was not used in this run. The pinned offer cannot be banned, and the only offer
 * cannot be pinned, as one must be left to take. */
int sts_run_can_use_action(const sts_run *run, const sts_settings *settings, sts_reward_action action, int index);

/* Uses it. New offers keep the tier and the total of copies of the ones they replace, so what the
 * match gave its two players stays the same, and come from the run's random state. A reroll leaves
 * the pinned offer alone. SKIP ends the reward as sts_run_reward_pick does, so the run may be READY, in
 * REWARD with an owed reward's offers, or ENDING; a pinned card stays pinned. On an error nothing
 * changes. */
sts_run_status sts_run_use_action(sts_run *run, const sts_card_db *db, const sts_settings *settings,
                                  sts_reward_action action, int index);

/* Which offer on screen is the one pinned in an earlier reward, or -1. */
int sts_run_pinned_offer(const sts_run *run);

/* ---------- sets ---------- */

/* The player is back where no match can follow straight on (the title screen): they and their opponent
 * have parted. Between matches the set is over, though counted only at the next match or the end of the
 * run. cut_off, if not NULL, is an online match that never finished, with only who it was against; if it
 * belonged to the set being played, that set goes on, unless quit says a player chose to leave it (closed
 * the game, or pressed Esc). Returns 1 if the set changed, so the run needs saving. */
int sts_run_leave_set(sts_run *run, const sts_match_result *cut_off, int quit);

/* ---------- the end of a run ---------- */

/* 1 if the player is to be asked whether the run is over: it is ENDING, or it is READY, the set being played
 * is over (LEFT), and that set is the run's last (the run ends after sets, and this one makes up the
 * number), so the run becomes ENDING. */
int sts_run_asks_end(sts_run *run, const sts_settings *settings);

/* 1 if the question is about the set left, rather than a match where the run ends. */
int sts_run_asks_about_set(const sts_run *run);

/* The answers. Yes: the run is FINISHED, its set counted, giving up any offers still waiting or owed. No:
 * the run is endless from now on, and the owed rewards come up, its last match's first. */
void sts_run_end(sts_run *run, const sts_settings *settings);
void sts_run_go_on(sts_run *run, const sts_card_db *db, const sts_settings *settings);

/* 1 if the player can end the run by hand, which shows its score: it is not finished, and at least one
 * match was played. Ending it is sts_run_end. */
int sts_run_has_results(const sts_run *run);

/* What a REPLACE removes. Only the field matching settings.reward.replace is read. */
typedef struct {
    const uint16_t *remove_ids;  /* CHOOSE: exactly offer.copies card IDs */
    int remove_count;
    int type;                    /* BY_TYPE: an sts_card_type */
} sts_replace_choice;

/* Takes offer `index` and returns to READY, or starts the oldest owed reward, which may leave the run in
 * REWARD with new offers, or ENDING if its match is where the run ends. Owed rewards that give no offer are used
 * up on the way (an automatic change, with nothing to choose, is made then). On any error nothing
 * changes and the offers stay, so the screen can simply ask again. choice may be NULL unless the mode
 * needs it. */
sts_run_status sts_run_reward_pick(sts_run *run, const sts_card_db *db, const sts_settings *settings,
                                   int index, const sts_replace_choice *choice);

/* Draws which offer a time-out takes, from the run's random state, as sts_run_reward_time_out does
 * for index -1: so the screen can show the pick before passing it on. */
int sts_run_random_offer(sts_run *run);

/* The time limit ran out: takes offer `index`, or one at random for -1, and chooses what is left of
 * the reward at random from the run's random state (so a restart cannot change it). For REPLACE by
 * choice, the cards already chosen (chosen_ids, at most the offer's copies) leave, with random others
 * to make up the number; by type, `type` leaves, or a random type that can for -1. Otherwise as
 * sts_run_reward_pick. */
sts_run_status sts_run_reward_time_out(sts_run *run, const sts_card_db *db, const sts_settings *settings,
                                       int index, const uint16_t *chosen_ids, int chosen_count, int type);

/* ---------- save format ---------- */

/* Big enough for the largest deck, all offers, the rules and a full history. */
#define STS_RUN_TEXT_MAX 16384

/* Writes the run as ASCII text ending in a checksum. Returns bytes written, 0 if cap is
 * too small. */
size_t sts_run_serialize(const sts_run *run, char *buf, size_t cap);

/* Checks the file itself only. Use sts_run_validate before trusting the contents. */
sts_run_status sts_run_parse(const char *text, size_t len, sts_run *out);

/* Writes path.tmp first and then renames it over path, so a crash during a save leaves
 * the previous save or a complete new one, never a partial file. */
sts_run_status sts_run_save(const char *path, const sts_run *run);

/* Prefers a valid path.tmp, which is a save that crashed before its rename and so is
 * newer than path. A partial path.tmp fails its checksum and path is used instead. */
sts_run_status sts_run_load(const char *path, sts_run *out);

/* Checks a loaded run against the current rules: settings fingerprint, character, phase,
 * deck, offers and history. Returns STS_RUN_OK if it can be continued. */
sts_run_status sts_run_validate(const sts_run *run, const sts_card_db *db, const sts_settings *settings);

/* Moves a run made under other rules onto these. Returns STS_RUN_ILLEGAL, changing nothing, if
 * its deck breaks them. Offers on screen are kept if still possible, so editing the settings is
 * not a free reroll; otherwise they are rolled again, which may end a reward or a draft. Rules under
 * which the run has already ended (run_ends) finish it, unless the player chose to go on. An ENDING run
 * stays ENDING if the run ends under them too, or else goes on with its owed rewards. A finished run stays
 * finished. */
sts_run_status sts_run_adopt_rules(sts_run *run, const sts_card_db *db, const sts_settings *settings);

/* 1 if the run knows the rules it was made under and they still give its fingerprint, so putting
 * them back would let it continue. A run whose saved rules did not all read, or whose built-in
 * starter cards have changed since, cannot. */
int sts_run_rules_restorable(const sts_run *run);

/* The deck as it was after history[index], or before history[0] for index -1 (the starting deck,
 * if no match has been forgotten), worked out backwards from the deck now. Rewards still pending
 * have not changed it yet. Returns 0 if the history does not fit the deck. */
int sts_run_deck_after(const sts_run *run, int index, sts_deck *out);

#endif

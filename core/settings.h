/* Every rule of a run, loaded from the mod's .ini. The community has not settled the
 * rules, so nothing here is hardcoded elsewhere; these defaults are provisional until
 * playtesting. See data/settings.ini for the file format. */
#ifndef STS_SETTINGS_H
#define STS_SETTINGS_H

#include <stddef.h>
#include <stdint.h>
#include "deck.h"
#include "offer.h"
#include "pf.h"
#include "rules.h"

/* The game drops a 5th copy and then silently starts with no deck, and raising the
 * limit would need its own patch, so settings may not go above this for now. */
#define STS_GAME_COPY_LIMIT 4

/* A set seed: up to this many letters, digits, '-' and '_', and a NUL. */
#define STS_SEED_SIZE 25

/* The reward's time limit, in seconds: the longest code may set, the default, and the length when the
 * setting is on. By decision (2026-11-28), the setting is only off or on. */
#define STS_TIME_LIMIT_MAX 90
#define STS_TIME_LIMIT_DEFAULT 0   /* no limit */
#define STS_TIME_LIMIT_ON 30

/* When a run ends: never, or after a number of matches or sets. Matches count, not rounds, and the match
 * that ends the run gives no offer, as its card would never be played. A set is the matches against one
 * opponent until the players disconnect, so its last match is only known afterwards: that one does give
 * an offer, and the player says whether the set was over before the run ends (see run.h). */
typedef enum {
    STS_RUN_ENDS_NEVER,
    STS_RUN_ENDS_MATCHES,
    STS_RUN_ENDS_SETS
} sts_run_ends;

/* Which of those matches or sets count. A run that counts every match keeps them all in its history
 * (STS_RUN_HISTORY_MAX); any other may play more and keep only the latest. A tied set is neither won nor
 * lost. */
typedef enum {
    STS_RUN_COUNTS_ALL,
    STS_RUN_COUNTS_WON,
    STS_RUN_COUNTS_LOST
} sts_run_counts;

/* How many matches or sets a run can end after, and the default. */
#define STS_RUN_ENDS_AFTER_MAX 20
#define STS_RUN_ENDS_AFTER_DEFAULT 10

/* When this player gets a card offer, from their own result alone. Each player's mod applies it
 * by itself, so nothing is exchanged with the opponent. With no offer the deck stays unchanged. */
typedef enum {
    STS_WHO_BOTH,
    STS_WHO_WINNER,
    STS_WHO_LOSER,
    STS_WHO_RANDOM      /* a random_chance in 100 chance of an offer after each match, win or lose */
} sts_who_picks;

/* Which of the cards offered comes in. */
typedef enum {
    STS_OFFER_PICK_CHOOSE,   /* the player chooses */
    STS_OFFER_PICK_RANDOM    /* one is taken at random; with replacement random too, the swap makes itself */
} sts_offer_pick;

/* Whether the deck manipulation actions under a reward's offers (skip, reroll, pin and ban: sts_reward_action
 * in run.h) can be used. */
typedef enum {
    STS_USE_NEVER,
    STS_USE_ONCE       /* each once per run */
} sts_action_use;

/* Cards a draft starts from, before the first pick. A card listed twice is two copies. */
#define STS_STARTER_MAX 32

typedef struct {
    uint16_t ids[STS_STARTER_MAX];
    int count;
} sts_starter_list;

typedef struct {
    sts_rules rules;
    /* The draft adds one copy per pick until the deck holds size_min cards (rewards may grow it towards
     * size_max later): mode is always ADD and copies always 1. Only the offers, card types and their
     * weights can be set. */
    sts_offer_settings draft;
    sts_offer_settings reward;
    /* The most rare cards a draft may bring in, -1 for no limit: once the deck holds this many (the
     * starter has none), no more draft picks are rare. Only code sets it. */
    int draft_rare_max;
    sts_who_picks who_picks;
    int random_chance;   /* out of 100, for STS_WHO_RANDOM */
    /* Seconds to take a reward, 0 for no limit. When it runs out, what is left to choose is chosen at
     * random, so an opponent never waits long. */
    int time_limit;
    sts_offer_pick offer_pick;
    /* Part of the fingerprint only when it is not the default, once per run, so that runs from before the
     * setting keep theirs. */
    sts_action_use action_use;
    /* The starting deck: every character gets starter_common, plus their own list. A draft
     * starts from these cards and the picks fill the rest. Only starter_enabled is a setting; the
     * lists are built in. */
    int starter_enabled;
    sts_starter_list starter_common;
    sts_starter_list starter[STS_NUM_CHARACTERS];
    /* May a run made under other rules continue under these? This says how to treat a
     * rule change rather than being a rule, so it is not part of the fingerprint. */
    int allow_rule_changes;
    int run_deck;   /* the deck slot a run deck takes over while in use: 1 to 4 (green, red, blue, yellow) */
    /* When a run ends, which matches or sets count towards it, and after how many (1 to
     * STS_RUN_ENDS_AFTER_MAX). The last two are not used, and not part of the fingerprint, while the run
     * never ends. */
    sts_run_ends run_ends;
    sts_run_counts run_ends_count;
    int run_ends_after;
    /* A set seed for events, or empty for a random one. With one, every run of a character starts from
     * the same random state, so the draft is the same for everyone, and on starting over. Capitals
     * and small letters differ. */
    char seed[STS_SEED_SIZE];
    /* Is the deck so far shown while drafting? It changes nothing about the deck or what is
     * offered, so a run can continue when it changes: not part of the fingerprint. */
    int draft_show_deck;
    /* Does a random pick spin through the offers before it lands? Only for show: not a rule. */
    int reward_roulette;
    /* Do uncommon and rare offers show their effects and play their sounds? The outlines show the
     * rarity either way. Only for show: not a rule. */
    int rarity_effects;
    int card_sounds;      /* sts_card_sounds: when cards play the sounds they make in a match */
    /* Online, with both players' mods: does each see the other's deck changes after a match? Only when
     * both players have it on. Not a rule. */
    int share_changes;
    /* Does a spectator show each player's deck changes? Not a rule. */
    int spectator_changes;
    /* Does character select warn when the opponent's rules or set seed differ from ours? A different
     * version always warns. Not a rule. */
    int rule_warnings;
} sts_settings;

/* [sound] card_sounds. Off: cards make no sounds. Use card: a card plays its sounds when Use Card is
 * pressed on it. Automatic: also once the cursor has rested on it. */
typedef enum {
    STS_CARD_SOUNDS_OFF,
    STS_CARD_SOUNDS_USE_CARD,
    STS_CARD_SOUNDS_AUTOMATIC
} sts_card_sounds;

typedef enum {
    STS_SETTINGS_OK = 0,
    STS_SETTINGS_IO,               /* file could not be read */
    STS_SETTINGS_BAD_LINE,         /* neither [section], key=value, comment nor blank */
    STS_SETTINGS_UNKNOWN_SECTION,
    STS_SETTINGS_UNKNOWN_KEY,      /* rejected so that a typo cannot silently do nothing */
    STS_SETTINGS_BAD_VALUE
} sts_settings_status;

void sts_settings_defaults(sts_settings *settings);

/* Starts from the defaults, so a file only has to list what it changes. Stops at the
 * first error and sets *err_line (if non-NULL) to its 1-based line number. '#' and ';'
 * start comment lines. Does not check that the values make sense together; use
 * sts_settings_validate for that. */
sts_settings_status sts_settings_parse(const char *text, size_t len, sts_settings *out, int *err_line);

/* As sts_settings_parse, but also takes the settings and values only code sets (see
 * sts_settings_in_file): for tests, and for rules that code writes. */
sts_settings_status sts_settings_parse_all(const char *text, size_t len, sts_settings *out, int *err_line);

/* 1 if settings.ini has this setting. By decision (2026-11-26) the file has exactly what the
 * settings screen has. The others (deck size and copy limit, cards per pick and per offer, copies
 * and copy odds, rarity, random_chance, card_sounds) keep their defaults unless code sets them,
 * and the code behind them stays, for later use such as items. A file that lists one is refused, as
 * with a typo. Runs do not save them. */
int sts_settings_in_file(const char *section, const char *key);

/* 1 if the setting's value is one the settings screen offers. The file takes only those, and refuses
 * any other as a bad value: reward mode replace or skip, who_picks anything but random, card_types
 * weighted, one_of_each or random. */
int sts_settings_value_offered(const sts_settings *settings, const char *section, const char *key);

sts_settings_status sts_settings_load(const char *path, sts_settings *out, int *err_line);

const char *sts_settings_status_str(sts_settings_status status);

/* Why settings cannot work. The offer problems are listed in the same order for the draft and the
 * reward. */
typedef enum {
    STS_PROBLEM_NONE = 0,
    STS_PROBLEM_DECK_SIZE,          /* size_min below 1 or above size_max */
    STS_PROBLEM_DECK_TOO_BIG,       /* size_max above STS_MAX_DECK */
    STS_PROBLEM_COPY_LIMIT,         /* copy_limit outside 1 to STS_GAME_COPY_LIMIT */
    STS_PROBLEM_DRAFT_OFFERS,       /* offers outside 1 to STS_OFFER_MAX */
    STS_PROBLEM_DRAFT_COPIES,       /* copies_min below 1 or above copies_max (not settable for the draft) */
    STS_PROBLEM_DRAFT_COPY_LIMIT,   /* copies_max above copy_limit (not settable for the draft) */
    STS_PROBLEM_DRAFT_RARITY,       /* rarity on, with every tier's weight 0 */
    STS_PROBLEM_STARTER_TOO_BIG,    /* the character's starter is above size_max */
    STS_PROBLEM_STARTER_COPIES,     /* number: the card with more than copy_limit copies */
    STS_PROBLEM_REWARD_OFFERS,
    STS_PROBLEM_REWARD_COPIES,
    STS_PROBLEM_REWARD_COPY_LIMIT,
    STS_PROBLEM_REWARD_RARITY,
    STS_PROBLEM_REWARD_SIZE,        /* add or remove with a fixed deck size */
    STS_PROBLEM_RANDOM_CHANCE,      /* random_chance above 100 */
    STS_PROBLEM_RUN_ENDS_AFTER,     /* ends_after outside 1 to STS_RUN_ENDS_AFTER_MAX, for a run that ends */
    STS_PROBLEM_TIME_LIMIT,         /* time_limit above STS_TIME_LIMIT_MAX */
    STS_PROBLEM_RUN_DECK            /* deck not from 1 to 4 */
} sts_settings_problem;

typedef struct {
    int character;   /* the character a problem is about, or -1 */
    int number;      /* see the problem */
} sts_settings_problem_info;

/* The first reason the settings cannot work, or STS_PROBLEM_NONE. info may be NULL. Starter cards
 * are only counted here; sts_run_check_starters checks each character can use them. */
sts_settings_problem sts_settings_check(const sts_settings *settings, sts_settings_problem_info *info);

/* Returns NULL if the settings can work, or a message saying why they cannot, for the log and for
 * errors in settings.ini. The settings screen words them for players from sts_settings_check. */
const char *sts_settings_validate(const sts_settings *settings);

/* The cards this character's draft starts from: none unless the starter is enabled. */
void sts_settings_starter(const sts_settings *settings, int character, sts_deck *out);

/* How many picks this character's draft takes: one per card from its starter up to size_min. */
int sts_settings_draft_length(const sts_settings *settings, int character);

/* Compatible mode (opponent is vanilla): 20 cards, 4 copies, no items, no rule that needs another
 * deck size. The result always passes sts_settings_validate. Visibility settings are
 * left alone: they need messages this mode never sends, so they have no effect here, and
 * rules already compatible keep their fingerprint. */
void sts_settings_force_compatible(sts_settings *settings);

/* Fingerprint of every rule, stable across machines. Differs if any setting differs. */
uint32_t sts_settings_hash(const sts_settings *settings);

/* One setting, by its section and key as in the file, for the settings screen. */

/* Writes the setting's value as the file would hold it ("true", "system,spell", "3").
 * Returns 0 for an unknown setting. */
int sts_settings_get(const sts_settings *settings, const char *section, const char *key, char *out, size_t size);

/* Sets a setting from text as the file would hold it. A bad value changes nothing. */
sts_settings_status sts_settings_set(sts_settings *settings, const char *section, const char *key, const char *value);

/* Moves a setting to its next value (direction 1) or previous one (-1): numbers by one within the range
 * the screen offers (fewest copies up to most copies, and most copies from fewest copies up to
 * copy_limit; random_chance by 25, onto the next multiple of 25), choices in order and wrapping round.
 * Returns 0 for an unknown setting. Does not validate. */
int sts_settings_step(sts_settings *settings, const char *section, const char *key, int direction);

/* The rule settings one by one, for a run to save the rules it was made under: every setting except
 * the ones that say how to play rather than being rules (show_deck, roulette, rarity_effects, the [sound] and
 * [netplay] settings, allow_rule_changes, run_deck). */
int sts_settings_rule_count(void);

/* Writes the index-th rule as "section.key=value". Returns 0 past the end or if it does not fit. */
int sts_settings_rule_text(const sts_settings *settings, int index, char *out, size_t size);

/* Sets one rule from text written by sts_settings_rule_text. Any other setting is refused as
 * STS_SETTINGS_UNKNOWN_KEY, and a bad value changes nothing. */
sts_settings_status sts_settings_set_rule(sts_settings *settings, const char *text);

/* 1 if every setting is the same, including ones outside the fingerprint. */
int sts_settings_equal(const sts_settings *first, const sts_settings *second);

/* Rewrites the text of a settings file so it holds these settings. Only values that change are
 * rewritten, so comments and layout stay; a setting the file does not list is added after the last
 * setting of its section, or in a new section at the end. Returns text to free(), with its length in
 * *out_len, or NULL if the original text does not parse (or memory runs out). */
char *sts_settings_rewrite(const char *text, size_t len, const sts_settings *settings, size_t *out_len);

#endif

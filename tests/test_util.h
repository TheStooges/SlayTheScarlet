/* Shared by the test files. No framework: CHECK() counts failures, main() returns non-zero on any. */
#ifndef STS_TEST_UTIL_H
#define STS_TEST_UTIL_H

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "deck.h"
#include "offer.h"
#include "pf.h"
#include "pool.h"
#include "rng.h"
#include "run.h"
#include "settings.h"
#include "util.h"

/* CMake sets absolute paths for these. The fallbacks work when run from the repo root,
 * and keep editors that do not know the CMake definitions from flagging them. */
#ifndef STS_CARDS_PATH
#define STS_CARDS_PATH "data/cards.csv"
#endif
#ifndef STS_RARITY_PATH
#define STS_RARITY_PATH "data/rarity.csv"
#endif
#ifndef STS_SETTINGS_PATH
#define STS_SETTINGS_PATH "data/settings.ini"
#endif

extern int g_run;
extern int g_fail;

#define CHECK(cond) do { \
    g_run++; \
    if (!(cond)) { g_fail++; printf("FAIL %s:%d: %s\n", __FILE__, __LINE__, #cond); } \
} while (0)

/* For a check made on every round of a loop (every roll of the offers, every pick of a draft):
 * CHECK_EACH inside the loop only counts failures, and CHECK_EACH_DONE after it counts the whole loop
 * as one check, naming how many rounds failed and where the first one was. */
extern int g_each_failures;
extern int g_each_first_line;
extern const char *g_each_first_cond;

#define CHECK_EACH(cond) do { \
    if (!(cond) && g_each_failures++ == 0) { g_each_first_line = __LINE__; g_each_first_cond = #cond; } \
} while (0)

#define CHECK_EACH_DONE() do { \
    g_run++; \
    if (g_each_failures) { \
        g_fail++; \
        printf("FAIL %s:%d: %s (failed %d times in a loop)\n", __FILE__, g_each_first_line, g_each_first_cond, \
               g_each_failures); \
    } \
    g_each_failures = 0; \
} while (0)

/* The real card table, with its rarities. test_card_db_file and test_rarity_file load it, so they
 * must run before anything using this. */
extern sts_card_db g_db;

void fill_legal_deck(sts_deck *deck, int base);
void add_copies(sts_deck *deck, uint16_t id, int count);
int decks_equal(const sts_deck *first, const sts_deck *second);
int count_type_in_deck(const sts_deck *deck, int character, int type);
/* Parses settings text with sts_settings_parse_all, so tests can set what only code sets. */
sts_settings_status parse_ini(const char *text, sts_settings *settings, int *line);
sts_offer_settings add_settings(void);
sts_rules open_rules(void);

/* The tests, one list per file, in the order test_main.c runs them. */
void test_rules_and_validation(void);
void test_deck_helpers(void);
void test_deck_changes(void);
void test_pf_synthetic_roundtrip(void);
void test_real_profile(void);
void test_randomizer_output(void);
void test_rng(void);
void test_card_db_parse(void);
void test_card_db_file(void);
void test_rarity_parse(void);
void test_rarity_file(void);
void test_offer_basics(void);
void test_offer_limits(void);
void test_offer_fairness(void);
void test_offer_one_of_each(void);
void test_offer_rarity(void);
void test_offer_rare_deck(void);
void test_offer_copy_odds(void);
void test_offer_shared_copies(void);
void test_offer_new_card_copies(void);
void test_offer_shared_copies_raised(void);
void test_offer_no_self_replace(void);
void test_offer_runs(void);
void test_offer_apply(void);
void test_settings(void);
void test_lang(void);
void test_run_draft(void);
void test_run_rewards(void);
void test_run_save(void);
void test_run_actions(void);
void test_run_endurance(void);
void test_run_adopt_rules(void);
void test_real_profile_cards(void);
void test_state(void);
void test_sounds_parse(void);
void test_sounds_file(void);
void test_util(void);

#endif

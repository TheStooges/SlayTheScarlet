/* Helpers shared by the test files, and the tests of core/util.c. */
#include "test_util.h"

int g_run;
int g_fail;
int g_each_failures;
int g_each_first_line;
const char *g_each_first_cond;
sts_card_db g_db;

void fill_legal_deck(sts_deck *deck, int base) {
    sts_deck_clear(deck);
    for (int wau = 0; wau < 20; wau++)        /* 20 distinct cards, 1 copy each */
        sts_deck_add(deck, (uint16_t)(base + wau));
}

void add_copies(sts_deck *deck, uint16_t id, int count) {
    for (int wau = 0; wau < count; wau++)
        sts_deck_add(deck, id);
}

int decks_equal(const sts_deck *first, const sts_deck *second) {
    return first->count == second->count && memcmp(first->ids, second->ids, (size_t)first->count * 2) == 0;
}

int count_type_in_deck(const sts_deck *deck, int character, int type) {
    int count = 0;
    for (int wau = 0; wau < deck->count; wau++) {
        const sts_card *card = sts_card_db_find(&g_db, character, deck->ids[wau]);
        if (card && card->type == type) count++;
    }
    return count;
}

sts_settings_status parse_ini(const char *text, sts_settings *settings, int *line) {
    return sts_settings_parse_all(text, strlen(text), settings, line);
}

sts_offer_settings add_settings(void) {
    sts_offer_settings offer_settings;
    offer_settings.mode = STS_REWARD_ADD;
    offer_settings.offer_count = 3;
    offer_settings.copies_min = 1;
    offer_settings.copies_max = 1;
    offer_settings.type_mask = STS_TYPE_ALL;
    offer_settings.replace = STS_REPLACE_CHOOSE;
    offer_settings.style = STS_OFFER_WEIGHTED;
    offer_settings.weights[STS_CARD_SYSTEM] = 1;
    offer_settings.weights[STS_CARD_SKILL] = 1;
    offer_settings.weights[STS_CARD_SPELL] = 1;
    offer_settings.rarity = 0;
    offer_settings.rarity_weights[STS_RARITY_COMMON] = 1;
    offer_settings.rarity_weights[STS_RARITY_UNCOMMON] = 1;
    offer_settings.rarity_weights[STS_RARITY_RARE] = 1;
    offer_settings.copy_odds = STS_COPY_ODDS_EVEN;
    return offer_settings;
}

sts_rules open_rules(void) {
    sts_rules rules;
    rules.deck_min = 0;
    rules.deck_max = 40;
    rules.copy_limit = 4;
    return rules;
}

/* core/util.c: digits, lines, and appending text. */
void test_util(void) {
    static const char lines[] = "first\r\n\nthird\nlast";
    static const char digits[] = "123";
    static const char zero[] = "0";
    static const char bad[] = "12x";
    static const char negative[] = "-1";
    static const char large[] = "1000";
    static const char pair[] = "42,7";
    char buf[8];
    size_t pos = 0;
    size_t length;
    size_t offset = 0;
    int value = -1;

    CHECK(sts_parse_digits(digits, digits + 3, 999, &value) && value == 123);
    CHECK(sts_parse_digits(zero, zero + 1, 0, &value) && value == 0);
    CHECK(!sts_parse_digits(bad, bad + 3, 999, &value) && value == 0);
    CHECK(!sts_parse_digits(digits, digits, 999, &value));
    CHECK(!sts_parse_digits(negative, negative + 2, 999, &value));
    CHECK(!sts_parse_digits(large, large + 4, 999, &value));
    /* Only up to the end given. */
    CHECK(sts_parse_digits(pair, pair + 2, 99, &value) && value == 42);

    /* Each line without its newline or carriage return, the last one without a newline. */
    size_t start = sts_next_line(lines, sizeof lines - 1, &pos, &length);
    CHECK(start == 0 && length == 5 && pos == 7);
    start = sts_next_line(lines, sizeof lines - 1, &pos, &length);
    CHECK(start == 7 && length == 0 && pos == 8);
    start = sts_next_line(lines, sizeof lines - 1, &pos, &length);
    CHECK(start == 8 && length == 5 && memcmp(lines + start, "third", 5) == 0);
    start = sts_next_line(lines, sizeof lines - 1, &pos, &length);
    CHECK(start == 14 && length == 4 && pos == sizeof lines - 1);

    /* The data files' parsers skip blank lines and the header row, and nothing else. */
    CHECK(sts_csv_line_skipped("", 0) && sts_csv_line_skipped("owner,id,type", 13));
    CHECK(!sts_csv_line_skipped("owner", 5) && !sts_csv_line_skipped("# owner,id", 10));
    CHECK(!sts_csv_line_skipped("system,0,system,1", 17));

    /* Appending stops, adding nothing, at what does not fit. */
    CHECK(sts_append(buf, sizeof buf, &offset, "%d", 12) && offset == 2 && strcmp(buf, "12") == 0);
    CHECK(sts_append(buf, sizeof buf, &offset, "%s", "abcd") && offset == 6 && strcmp(buf, "12abcd") == 0);
    CHECK(!sts_append(buf, sizeof buf, &offset, "%s", "xy") && offset == 6 && strcmp(buf, "12abcd") == 0);
    CHECK(sts_append(buf, sizeof buf, &offset, "%s", "x") && offset == 7 && strcmp(buf, "12abcdx") == 0);
    CHECK(sts_append(buf, sizeof buf, &offset, "%s", "") && !sts_append(buf, sizeof buf, &offset, "%s", "y")
          && offset == 7);
}

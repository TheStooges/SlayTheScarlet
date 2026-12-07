#include "deck.h"

void sts_deck_clear(sts_deck *deck)
{
    deck->count = 0;
}

int sts_deck_add(sts_deck *deck, uint16_t id)
{
    if (deck->count >= STS_MAX_DECK)
        return -1;
    deck->ids[deck->count++] = id;
    return 0;
}

int sts_deck_count_of(const sts_deck *deck, uint16_t id)
{
    int count = 0;
    for (int wau = 0; wau < deck->count; wau++)
        if (deck->ids[wau] == id)
            count++;
    return count;
}

int sts_deck_remove_one(sts_deck *deck, uint16_t id)
{
    for (int wau = 0; wau < deck->count; wau++) {
        if (deck->ids[wau] == id) {
            deck->ids[wau] = deck->ids[--deck->count];
            return 1;
        }
    }
    return 0;
}

void sts_deck_sort(sts_deck *deck)
{
    for (int wau = 1; wau < deck->count; wau++) {
        uint16_t key = deck->ids[wau];
        int j;
        for (j = wau - 1; j >= 0 && deck->ids[j] > key; j--)
            deck->ids[j + 1] = deck->ids[j];
        deck->ids[j + 1] = key;
    }
}

sts_deck_status sts_deck_validate(const sts_deck *deck, const sts_rules *rules, uint16_t *bad_id)
{
    if (deck->count < rules->deck_min)
        return STS_DECK_TOO_FEW;
    if (deck->count > rules->deck_max)
        return STS_DECK_TOO_MANY;
    for (int wau = 0; wau < deck->count; wau++) {
        if (sts_deck_count_of(deck, deck->ids[wau]) > rules->copy_limit) {
            if (bad_id)
                *bad_id = deck->ids[wau];
            return STS_DECK_COPY_LIMIT;
        }
    }
    return STS_DECK_OK;
}

const char *sts_deck_status_str(sts_deck_status status)
{
    switch (status) {
    case STS_DECK_OK:         return "ok";
    case STS_DECK_TOO_FEW:    return "too few cards";
    case STS_DECK_TOO_MANY:   return "too many cards";
    case STS_DECK_COPY_LIMIT: return "too many copies of one card";
    }
    return "unknown";
}

void sts_deck_changes(const sts_deck *before, const sts_deck *after, sts_deck *added, sts_deck *removed)
{
    sts_deck old_cards = *before;
    sts_deck new_cards = *after;
    int old_index = 0;
    int new_index = 0;

    sts_deck_clear(added);
    sts_deck_clear(removed);
    sts_deck_sort(&old_cards);
    sts_deck_sort(&new_cards);
    /* Both sorted, so walking them side by side pairs off the copies they share. */
    while (old_index < old_cards.count || new_index < new_cards.count) {
        if (new_index >= new_cards.count
            || (old_index < old_cards.count && old_cards.ids[old_index] < new_cards.ids[new_index])) {
            sts_deck_add(removed, old_cards.ids[old_index++]);
        } else if (old_index >= old_cards.count || new_cards.ids[new_index] < old_cards.ids[old_index]) {
            sts_deck_add(added, new_cards.ids[new_index++]);
        } else {
            old_index++;
            new_index++;
        }
    }
}

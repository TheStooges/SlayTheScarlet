/* A run's record as the score screen shows it: each match and what its reward changed. */
#include <stdio.h>
#include "internal.h"

/* Card names, each once with its copies: "Silver Bound x2, Killing Doll". The IDs of one card are
 * together, as the run lists them. */
static void card_list(const uint16_t *ids, int count, char *out, size_t size) {
    size_t used = 0;
    int wau = 0;

    out[0] = 0;
    while (wau < count) {
        const card_text *entry = find_text(ids[wau]);
        int copies = 1;
        int written;

        while (wau + copies < count && ids[wau + copies] == ids[wau])
            copies++;
        if (copies > 1)
            written = format_bounded(out + used, size - used, "%s%s x%d", used ? ", " : "",
                                     entry ? entry->name : "?", copies);
        else
            written = format_bounded(out + used, size - used, "%s%s", used ? ", " : "", entry ? entry->name : "?");
        used += (size_t)written;
        if (used + 1 >= size)
            break;
        wau += copies;
    }
}

void describe_match(const sts_run *run, int index, char *result, size_t result_size, char *change, size_t change_size) {
    const sts_match_record *record = &run->history[index];
    int number = run->history_forgotten + index + 1;
    int final_match = run->phase == STS_PHASE_FINISHED && index == run->history_count - 1;
    char added[256];
    char removed[256];

    if (final_match && record->opponent >= 0)
        format_bounded(result, result_size,
                       record->won ? tr("Final match: won %d-%d against %s") : tr("Final match: lost %d-%d against %s"),
                       record->rounds_won, record->rounds_lost, character_label(record->opponent));
    else if (final_match)
        format_bounded(result, result_size, record->won ? tr("Final match: won %d-%d") : tr("Final match: lost %d-%d"),
                       record->rounds_won, record->rounds_lost);
    else if (record->opponent >= 0)
        format_bounded(result, result_size,
                       record->won ? tr("Match %d: won %d-%d against %s") : tr("Match %d: lost %d-%d against %s"),
                       number, record->rounds_won, record->rounds_lost, character_label(record->opponent));
    else
        format_bounded(result, result_size, record->won ? tr("Match %d: won %d-%d") : tr("Match %d: lost %d-%d"),
                       number, record->rounds_won, record->rounds_lost);

    card_list(record->added, record->added_count, added, sizeof added);
    card_list(record->removed, record->removed_count, removed, sizeof removed);
    if (record->pending)
        format_bounded(change, change_size, "%s", tr("Reward still to come"));
    /* The last match of a run that ends after sets had its offer. Of any other, none, which goes without
     * saying. */
    else if (final_match && !record->added_count && !record->removed_count)
        change[0] = 0;
    /* What left is shown as cards on the score screen, so the line only names what came in. */
    else if (record->added_count)
        format_bounded(change, change_size, tr("In: %s"), added);
    else if (record->removed_count)
        format_bounded(change, change_size, tr("Out: %s"), removed);
    else
        format_bounded(change, change_size, "%s", tr("No change"));
}

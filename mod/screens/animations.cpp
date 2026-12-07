/* The roulette and the sweep: see animations.h. */
#include <string.h>
#include "animations.h"

/* ---------- the roulette ----------
 * A pick made at random is shown, not made, here: the result is known first, and the cursor runs
 * through the offers, slowing down, to land on it. The confirm button skips to the end. */

/* Frames between steps: fast, then slowing down, 144 frames, and a pause on the pick: 3 seconds. */
static const int g_roulette_gaps[] = {3, 3, 3, 3, 3, 4, 4, 4, 5, 5, 6, 6, 7, 8, 9, 10, 12, 14, 16, 19};
static_assert(sizeof g_roulette_gaps / sizeof g_roulette_gaps[0] == ROULETTE_STEPS, "a gap for each step");

static sts_offer g_roulette_offers[STS_OFFER_MAX];
static int g_roulette_count = 0;
static int g_roulette_target = 0;
static int g_roulette_step = 0;
static int g_roulette_wait = 0;

int roulette_gap(int step) {
    return g_roulette_gaps[step < 0 ? 0 : step >= ROULETTE_STEPS ? ROULETTE_STEPS - 1 : step];
}

int roulette_start(const sts_offer *offers, int count, int target) {
    if (!g_settings.reward_roulette || count < 2 || count > STS_OFFER_MAX || target < 0 || target >= count)
        return 0;
    memcpy(g_roulette_offers, offers, sizeof offers[0] * (size_t)count);
    g_roulette_count = count;
    g_roulette_target = target;
    g_roulette_step = 0;
    g_roulette_wait = g_roulette_gaps[0];
    /* Starting this far back, the last step lands on the pick. */
    g_cursor = ((target - ROULETTE_STEPS) % count + count) % count;
    g_alt_armed = 0;
    g_state = ST_ROULETTE;
    g_dirty = 1;
    return 1;
}

int roulette_tick() {
    if (--g_roulette_wait > 0)
        return 0;
    if (g_roulette_step == ROULETTE_STEPS)
        return 1;
    g_cursor = (g_cursor + 1) % g_roulette_count;
    g_roulette_step++;
    g_dirty = 1;
    if (g_roulette_step == ROULETTE_STEPS) {
        SokuLib::playSEWaveBuffer(SokuLib::SFX_MENU_CONFIRM);
        g_roulette_wait = ROULETTE_HOLD;
    } else {
        SokuLib::playSEWaveBuffer(SokuLib::SFX_MENU_MOVE);
        g_roulette_wait = g_roulette_gaps[g_roulette_step];
    }
    return 0;
}

int roulette_skip(screen_event event) {
    if (event != EV_CONFIRM)
        return 0;
    g_cursor = g_roulette_target;
    SokuLib::playSEWaveBuffer(SokuLib::SFX_MENU_CONFIRM);
    return 1;
}

int roulette_target() {
    return g_roulette_target;
}

const sts_offer *roulette_offers(int *count) {
    *count = g_roulette_count;
    return g_roulette_offers;
}

/* ---------- the sweep ----------
 * Cards that left the deck at random are shown the same way: the deck as it was, the cursor running
 * over the cards that could leave and slowing onto each that did, marking it. About 3 seconds
 * whatever the number of cards. */

#define SWEEP_FRAMES 150        /* moving, shared between the cards that leave */
#define SWEEP_LANDING_HOLD 18   /* the pause on each card but the last */
#define SWEEP_FINAL_HOLD 36

static int g_sweep_waiting = 0;
static int g_sweep_candidate[MAX_DECK_ART];
static sts_deck g_sweep_before;
static sts_deck g_sweep_after;
static int g_sweep_list[MAX_DECK_ART];      /* the cards that could leave, as grid positions in order */
static int g_sweep_list_count = 0;
static int g_sweep_targets[MAX_DECK_ART];   /* places in g_sweep_list of the cards that left, in order */
static int g_sweep_target_count = 0;
static int g_sweep_next = 0;                /* the next target */
static int g_sweep_place = 0;               /* where the cursor is in g_sweep_list */
static int g_sweep_steps = 0;
static int g_sweep_step = 0;
static int g_sweep_wait = 0;
static int g_sweep_weights = 0;

/* Steps get longer towards the landing: their weights are d*d + 4*i*i, shared out over the frames. */
static int sweep_gap(int step) {
    int gap = (SWEEP_FRAMES / g_sweep_target_count) * (g_sweep_steps * g_sweep_steps + 4 * step * step)
              / g_sweep_weights;

    return gap < 2 ? 2 : gap;
}

static void begin_sweep_segment() {
    int minimum = g_sweep_next == 0 ? 10 : 4;
    int wau;

    g_sweep_steps = (g_sweep_targets[g_sweep_next] - g_sweep_place + g_sweep_list_count) % g_sweep_list_count;
    while (g_sweep_steps < minimum)
        g_sweep_steps += g_sweep_list_count;
    g_sweep_weights = 0;
    for (wau = 0; wau < g_sweep_steps; wau++)
        g_sweep_weights += g_sweep_steps * g_sweep_steps + 4 * wau * wau;
    g_sweep_step = 0;
    g_sweep_wait = sweep_gap(0);
}

/* The cards that could leave, as grid positions in order: not copies of the incoming card, and by type,
 * only cards of the type that left. */
static void list_sweep_candidates(const sts_deck *before, const deck_change *removed, uint16_t incoming) {
    int by_type = g_settings.reward.replace == STS_REPLACE_BY_TYPE;
    int leaving_type = -1;

    if (by_type) {
        const sts_card *card = sts_card_db_find(&g_db, g_run.character, removed[0].id);
        leaving_type = card ? (int)card->type : -1;
    }
    g_sweep_list_count = 0;
    for (int wau = 0; wau < before->count; wau++) {
        const sts_card *card = sts_card_db_find(&g_db, g_run.character, before->ids[wau]);

        g_sweep_candidate[wau] = before->ids[wau] != incoming
                                 && (!by_type || (card && (int)card->type == leaving_type));
        if (g_sweep_candidate[wau])
            g_sweep_list[g_sweep_list_count++] = wau;
    }
}

/* Each copy that left, at a place of its own, in deck order. */
static void find_sweep_targets(const sts_deck *before, const deck_change *removed, int removed_count) {
    int used[MAX_DECK_ART] = {};

    g_sweep_target_count = 0;
    for (int wau = 0; wau < g_sweep_list_count; wau++) {
        uint16_t id = before->ids[g_sweep_list[wau]];

        for (int change = 0; change < removed_count; change++) {
            int taken = 0;

            if (removed[change].id != id)
                continue;
            for (int copy = 0; copy < wau; copy++)
                taken += used[copy] && before->ids[g_sweep_list[copy]] == id;
            if (taken < removed[change].copies) {
                used[wau] = 1;
                g_sweep_targets[g_sweep_target_count++] = wau;
            }
        }
    }
}

int sweep_prepare(const sts_deck *before, const deck_change *removed, int removed_count, uint16_t incoming) {
    g_sweep_waiting = 0;
    if (!g_settings.reward_roulette || removed_count == 0 || before->count > MAX_DECK_ART)
        return 0;
    list_sweep_candidates(before, removed, incoming);
    find_sweep_targets(before, removed, removed_count);
    if (g_sweep_list_count < 2 || g_sweep_target_count == 0)
        return 0;
    g_sweep_before = *before;
    g_sweep_after = g_run.deck;
    g_sweep_waiting = 1;
    return 1;
}

int sweep_waiting() {
    return g_sweep_waiting;
}

void sweep_forget() {
    g_sweep_waiting = 0;
}

/* The deck screen draws the run's deck, so it shows the old deck while the sweep runs. */
void sweep_start() {
    g_sweep_waiting = 0;
    show_deck_cards(&g_sweep_before);
    g_sweep_next = 0;
    g_sweep_place = (g_sweep_targets[0] - 10 + 10 * g_sweep_list_count) % g_sweep_list_count;
    begin_sweep_segment();
    g_cursor = g_sweep_list[g_sweep_place];
    g_alt_armed = 0;
    g_state = ST_SWEEP;
    g_dirty = 1;
}

/* The new deck goes back in place, with nothing marked. */
static void end_sweep() {
    show_deck_cards(&g_sweep_after);
}

int sweep_tick() {
    if (--g_sweep_wait > 0)
        return 0;
    if (g_sweep_step == g_sweep_steps) {
        /* The pause after a landing is over. */
        if (g_sweep_next < g_sweep_target_count) {
            begin_sweep_segment();
            return 0;
        }
        end_sweep();
        return 1;
    }
    g_sweep_place = (g_sweep_place + 1) % g_sweep_list_count;
    g_cursor = g_sweep_list[g_sweep_place];
    g_sweep_step++;
    g_dirty = 1;
    if (g_sweep_step < g_sweep_steps) {
        SokuLib::playSEWaveBuffer(SokuLib::SFX_MENU_MOVE);
        g_sweep_wait = sweep_gap(g_sweep_step);
        return 0;
    }
    mark_deck_card(g_cursor);
    g_sweep_next++;
    SokuLib::playSEWaveBuffer(SokuLib::SFX_MENU_CONFIRM);
    g_sweep_wait = g_sweep_next < g_sweep_target_count ? SWEEP_LANDING_HOLD : SWEEP_FINAL_HOLD;
    return 0;
}

int sweep_skip(screen_event event) {
    if (event != EV_CONFIRM)
        return 0;
    SokuLib::playSEWaveBuffer(SokuLib::SFX_MENU_CONFIRM);
    end_sweep();
    return 1;
}

int sweep_card_could_leave(int index) {
    return index >= 0 && index < MAX_DECK_ART && g_sweep_candidate[index];
}

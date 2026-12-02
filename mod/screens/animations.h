/* The two animations that show a random result after it is made: the roulette, which runs the cursor
 * through the offers to land on a pick, and the sweep, which runs it over the deck to land on each
 * card that left. They only show what is already decided and saved. Each takes over the screen
 * (ST_ROULETTE, ST_SWEEP) while it runs, and says when it is over; what comes next is the caller's. */
#ifndef STS_ANIMATIONS_H
#define STS_ANIMATIONS_H

#include "internal.h"

/* The roulette's timing, which the random character on the character menu shares: ROULETTE_STEPS
 * steps, roulette_gap(step) frames before each (fast, then slowing down), then ROULETTE_HOLD frames
 * on the pick. */
#define ROULETTE_STEPS 20
#define ROULETTE_HOLD 36
int roulette_gap(int step);

/* Starts the roulette over these offers, to land on target. Returns 0, showing nothing, if the
 * roulette is off in the settings or there is nothing to choose between. */
int roulette_start(const sts_offer *offers, int count, int target);
/* Once a frame while it runs. Returns 1 once it has landed and paused on the pick. */
int roulette_tick(void);
/* Confirm skips to the pick: returns 1 if the event ended it. */
int roulette_skip(screen_event event);
/* The offer it lands on, and the offers it runs through (which may be ones no longer on offer). */
int roulette_target(void);
const sts_offer *roulette_offers(int *count);

/* After a reward that took cards out at random: before is the deck as it was, the run's deck the new
 * one, and removed the cards that left. Sets up the sweep, to start with sweep_start (perhaps after
 * the roulette). Returns 0 if there is nothing to show, or the roulette setting is off. */
int sweep_prepare(const sts_deck *before, const deck_change *removed, int removed_count, uint16_t incoming);
/* 1 while a sweep is set up and has not started. */
int sweep_waiting(void);
void sweep_forget(void);
void sweep_start(void);
/* Once a frame while it runs. Returns 1 once it is over, with the run's new deck back in place. */
int sweep_tick(void);
/* Confirm skips to the end: returns 1 if the event ended it. */
int sweep_skip(screen_event event);
/* Whether the card at this place of the deck could have left: the others are drawn dimmed. */
int sweep_card_could_leave(int index);

#endif

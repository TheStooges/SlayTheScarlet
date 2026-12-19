/* What the scene hooks in main.cpp call each frame, to keep the run deck in place and to notice
 * finished matches. */
#ifndef STS_MATCH_H
#define STS_MATCH_H

/* The title frame only records changes to the slot: the deck editor must keep seeing the player's
 * real deck. The result, title and select frames also open the reward screen after a finished
 * match, whichever comes first; normally that is the result menu. */
void deck_on_title_frame();
void deck_on_select_frame();
void deck_on_net_select_frame();
void deck_on_battle_frame();
void deck_on_result_frame();

/* From the first title frame, when the window exists: the window's messages are watched, so closing the
 * game (its X, Alt+F4) counts as the player quitting a match online, which ends its set. */
void watch_for_quitting();

/* True once after a run match that earned no offer: the game's list of card unlocks should
 * not be shown during a run, so the result menu should close without appearing. */
int deck_take_result_skip();

/* Records what the Result menu returned while being told to close. */
void deck_log_result_close(int result);

/* An online battle went straight on to character select: a match whose screen after it was skipped
 * is counted now. */
void deck_on_skipped_result();
/* Online, on each battle frame before the game's: when the win quote begins, a run match's reward starts
 * at once (saved, so closing the game there keeps it). Esc on the win quote would skip the screen it is
 * shown on, so with a reward waiting it is hidden from the game and 1 is returned: the caller presses
 * confirm for the player until that screen opens. */
int deck_on_win_quote_frame();

#endif

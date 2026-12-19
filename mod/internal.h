/* What the mod's own source files share. Not for anything outside mod/. */
#ifndef STS_INTERNAL_H
#define STS_INTERNAL_H

#include <SokuLib.hpp>
#include <windows.h>
#include "format.h"
#include "log.h"
#include "match.h"
#include "run_deck.h"
#include "screen.h"

extern "C" {
#include "offer.h"
#include "pf.h"
#include "pool.h"
#include "run.h"
#include "settings.h"
#include "sounds.h"
#include "state.h"
#include "util.h"
}

using SokuLib::DrawUtils::RectangleShape;
using SokuLib::DrawUtils::Sprite;

/* The deck slot a run deck replaces, in memory only: [run] deck, a local choice and not a rule. 0 to 3
 * here, for Deck 1 to 4 (green, red, blue, yellow). */
int run_deck_slot();
/* After the settings change: each player's run deck in use moves to the slot they now name, and the
 * real deck goes back in the old one. */
void move_run_decks_to_setting();

/* Saves and state.txt live here, inside the DLL's folder: each profile's in a folder of its own, and
 * the gallery's state.txt at the top. */
#define RUNS_FOLDER "runs\\"

/* Player 1 (the left side, profile1) and player 2 (the right side, profile2, in local VS only). */
#define RUN_PLAYERS 2

#define SCREEN_W 640
#define SCREEN_H 480
#define COLS 5
#define ROWS 4
/* The character menu's last row, after the characters: the settings screen on the left, a random
 * character in the middle, and the gallery on the right. */
#define CHOOSE_SETTINGS STS_NUM_CHARACTERS
#define CHOOSE_SETTINGS_X 24
#define CHOOSE_SETTINGS_Y 356
#define CHOOSE_GALLERY (STS_NUM_CHARACTERS + 1)
#define CHOOSE_GALLERY_X (24 + (COLS - 1) * 120)
#define CHOOSE_GALLERY_Y CHOOSE_SETTINGS_Y
/* The row above the characters: whose runs the menu shows, player 1's or player 2's. */
#define CHOOSE_PLAYER (STS_NUM_CHARACTERS + 2)
#define CHOOSE_PLAYER_Y 48
#define CHOOSE_RANDOM (STS_NUM_CHARACTERS + 3)
#define CHOOSE_RANDOM_X (24 + (COLS / 2) * 120)
#define CHOOSE_RANDOM_Y CHOOSE_SETTINGS_Y
/* Rows of the character menu: the player switch, the characters, and Settings and the gallery. */
#define CHOOSE_ROWS (STS_NUM_CHARACTERS / COLS + 2)
/* How many cards the draft and reward screens fit side by side. */
#define OFFERS_ON_SCREEN 3
#define COLOR_WHITE  0xFFFFFFFFu
#define COLOR_GREY   0xFFB0B0B0u
#define COLOR_GOLD   0xFFFFE080u
#define COLOR_GREEN  0xFF90FF90u
#define COLOR_RED    0xFFFF9090u

#define MAX_TEXTS 96
#define NAME_SIZE 96
#define DESC_SIZE 512
#define MAX_CARD_TEXT (STS_POOL_MAX_CARDS * 2)

typedef enum {
    ST_CLOSED, ST_CHOOSE, ST_DRAFT, ST_DECK,
    ST_REWARD,          /* offers after a match */
    ST_REWARD_TYPE,     /* REPLACE by type: which type leaves */
    ST_REWARD_REMOVE,   /* REPLACE by choice: which cards leave */
    ST_REWARD_CONFIRM,  /* REPLACE by choice: last check before the swap */
    ST_ROULETTE,        /* a pick made at random, shown by the cursor running through the offers */
    ST_SWEEP,           /* cards that left at random, shown by the cursor running over the deck */
    ST_RULES,           /* the run was made under other rules: continue or start over? */
    ST_RULES_RESTORE,   /* going back to the run's own rules: what settings.ini would change */
    ST_ASK_END,         /* the run's rules end it here: is it over, or does it go on with no end? */
    ST_SETTINGS,        /* settings.ini as a list to change */
    ST_SETTINGS_CONFIRM,/* saving would change the rules of saved runs: save anyway? */
    ST_SCORE,           /* a finished run: its results and each match */
    ST_GALLERY_KINDS,      /* the gallery: system, skill, or spell cards */
    ST_GALLERY_CHARACTERS, /* the gallery: whose skill or spell cards */
    ST_GALLERY_CARDS,      /* the gallery: the cards, with their sounds */
    ST_OPPONENT,           /* after a match online: waiting for the opponent, then their deck change */
    ST_WATCH               /* a spectator's loading screen: both players' deck changes, as they come */
} screen_state;
/* What the buttons do on the mod's screens: confirm is Melee, cancel Weak Shot, alt Strong Shot,
 * toggle Dash, and card Use Card. */
typedef enum { EV_LEFT, EV_RIGHT, EV_UP, EV_DOWN, EV_CONFIRM, EV_CANCEL, EV_ALT, EV_TOGGLE, EV_CARD } screen_event;

typedef struct {
    uint16_t id;
    char name[NAME_SIZE];
    char desc[DESC_SIZE];
} card_text;

/* The deck screen's grid. Larger decks show their first MAX_DECK_ART cards. */
#define MAX_DECK_ART 40
#define DECK_COLS 10
#define DECK_X 28
#define DECK_Y 58
#define DECK_PITCH_X 59
#define DECK_PITCH_Y 76

/* Offers add one card, and copies cannot exceed the copy limit, so few lines are ever needed. */
#define MAX_CHANGE_LINES 8
typedef struct {
    uint16_t id;
    int copies;
} deck_change;

/* embedded.cpp: a data file built into the DLL, by its resource name (CARDS_CSV, LANG_JA). The
 * bytes are not NUL-terminated and stay valid while the DLL is loaded. NULL if missing. */
const char *embedded_data(const char *name, size_t *length);

/* history.cpp: a run's record, for the score screen. Card names come from load_card_text, so it
 * must have loaded the run's character. The change is empty for the last match of a finished run. */
void describe_match(const sts_run *run, int index, char *result, size_t result_size, char *change, size_t change_size);

/* card_sounds.cpp: a card's sounds in a match, played on the mod's screens. Owner is STS_SOUND_SYSTEM
 * for a system card. card_sounds_start begins after delay frames, so moving quickly over cards plays
 * nothing, and the card's first sound plays then, wherever it falls in the move; card_sounds_tick, once
 * a frame, plays what is due. A card with no row plays its type's card-use sound, and a card whose
 * sounds vary plays its outcomes in turn. That suits the gallery, where a card is played over and over;
 * the offer screens should play only the first. card_sounds_release frees the files loaded. */
void card_sounds_start(int owner, uint16_t id, int type, int delay, int outcomes_in_turn);
/* The wait before a card's sounds, on every screen that plays them: 74 frames, about 1.23 seconds. */
#define CARD_SOUNDS_SETTLE_FRAMES 74
/* Once a frame: on the draft and reward screens, plays the offer under the cursor once it has rested
 * there (first outcome only), and stops it on leaving them, unless card sounds are off in the
 * settings (which silence the gallery too). No other run screen plays sounds. */
void card_sounds_follow_offers();
/* One of the game's shared sounds (data/se/NNN.wav), at once, loaded as the card sounds are; nothing
 * with the mod's sounds off. */
void play_common_sound(int number);
/* Card sounds play only with the mod's sounds on as well. */
int card_sounds_on();
/* Cards also play once the cursor rests on them, not only on Use Card. */
int card_sounds_automatic();
/* Use Card on the draft, a reward, or the deck screen: the card under the cursor plays its sounds at once. */
void card_sounds_play_under_cursor();
/* Called for each press of Use Card on a card: returns 1 if its sounds may play. A Penny Saved pressed
 * more than five times in quick succession plays the guard crush sound instead and returns 0, and
 * then stays quiet a while, or until the cursor leaves it and comes back. */
int card_sounds_use_card(int owner, uint16_t id);
void card_sounds_stop();
void card_sounds_tick();
void card_sounds_release();

/* gallery.cpp: every card, by type and then by character, each playing its sounds. Only cards found in
 * a run are shown; the others are face down and silent. It rebuilds and draws its own screens. */
void open_gallery();
void on_gallery_event(screen_event event);
void gallery_rebuild();
void gallery_draw();
/* The character whose cards are shown, or -1 for the system cards. */
int gallery_character();

/* run_data.cpp */
void run_path(char *out, size_t size, int character);
int run_file_exists(int character);
int load_data();
void save_run();
extern char g_dir[MAX_PATH];
extern int g_data_ok;
extern sts_card_db g_db;
extern sts_settings g_settings;
extern sts_run g_run;

/* text.cpp: the mod's own text in the game's language. tr takes the English text as written in
 * the source and returns its translation, or the English if there is none. Use it with a string
 * literal as its argument, so the tests can check every one has a translation. */
const char *tr(const char *english);
const char *character_label(int character);
/* 1 if the game runs in Japanese, 0 under the English translation (th123e). */
int game_is_japanese();

/* screen_draw.cpp: a card's image, at its own size times scale. The character is whose card it is: the
 * same ID is a different card for each. Returns 0 if it could not be loaded. */
int load_card_sprite(Sprite *sprite, int character, uint16_t id, int pos_x, int pos_y, unsigned scale);
/* The effect behind an offer's card for its tier (an sts_rarity), centred on the card: Remilia's flames
 * for uncommon, Tenshi's burst for rare, nothing for common or with the rarity effects setting off.
 * shown counts the frames since the offers appeared, the same for every offer so they stay in step;
 * offer is its place, so each can take its own random way round. */
void draw_offer_effect(int tier, int center_x, int center_y, unsigned shown, unsigned offer);
/* Called as offers appear: plays the sound of the spell the effect comes from (nothing for common, or
 * with the rarity effects setting off), and
 * picks new random turns for the rare lightning. */
void offer_effect_sound(int tier);

/* card_text.cpp */
void load_card_text(int character);
const card_text *find_text(uint16_t id);

/* run_deck.cpp */
void ids_text(char *out, size_t size, SokuLib::Dequeue<unsigned short> &deque);
const char *blocking_mod();
/* Cards that have been offered in a run (at the draft or after a match, taken or not), or were in a
 * starting deck, kept in
 * state.txt, for the gallery. note_found_offers records a run's offers (each save does);
 * note_found_from_saves goes through every saved run's offers, so runs made before cards were
 * recorded count too. card_found takes -1 as the character for a system card. */
void note_found_offers(const sts_run *run);
/* A starting deck, when a run begins: its cards are never offered, so they are recorded this way. */
void note_found_deck(int character, const sts_deck *deck);
void note_found_from_saves();
int card_found(int character, uint16_t id);
/* Unlock the gallery shows every card in it, found or not, from then on; the counts of cards found
 * stay as they are. */
int gallery_unlocked();
void unlock_gallery();
/* How many runs of this character were started over under these rules, and counting one more. */
int restart_count(int character, uint32_t rules_hash);
void count_restart(int character, uint32_t rules_hash);
void deactivate_run_deck();
int activate_run_deck();
/* Whether g_run's deck is the one in use. */
int run_deck_in_use();
/* The character whose run deck is in use, or -1. */
int run_deck_character();
/* Copies the run deck in use into out. Returns 0 if none is in use. */
int run_deck_cards(sts_deck *out);
/* The players (run_deck.cpp). The run in use and its state belong to the selected player, g_player;
 * select_player swaps them in. Player 2 is not available on the same profile as player 1. */
extern int g_player;
void select_player(int player);
int player_available(int player);
SokuLib::Profile &player_profile(int player);
const char *player_profile_name(int player);
/* The selected player's runs folder, ending in a backslash. */
void player_runs_folder(char *out, size_t size);
/* Each title frame: notices a profile changed at the profile menu, and resumes each player's run. */
void players_on_title_frame();
/* Notes whether the game has replaced the selected player's run deck in its slot. */
void note_slot_change(const char *where);
/* Puts the selected player's run deck back in its slot if the game replaced it (with the player's deck,
 * possibly edited in the deck editor). */
void keep_run_deck_in_place(const char *where);
void suspend_run_deck_for_rules();
/* The run that was in use when its rules changed (at start-up or by new settings), or -1. Its deck is
 * not used until the player decides what to do about it. forget_rules_changed stops that, if it is
 * this character's run. */
int rules_changed_character();
void forget_rules_changed(int character);

/* match.cpp. A player's reward is due after a new match, or to show an offer that was already waiting
 * when the game started. The rest is about the selected player. */
int match_reward_due(int player);
int match_reward_is_new();
/* The last finished match, from the run deck's side. */
const sts_match_result *match_result();
/* Takes the reward that was due. Returns 1 if it is for a new match. */
int match_take_reward();
/* The new match's reward is begun early (on the win quote): it stays due for the screen to show. */
void match_reward_begun();
void match_owe_waiting_reward(int player);
/* The match earned no offer: the result menu closes without appearing. */
void match_earned_no_offer();
/* A player's run came back into use as the game started: the set it was left in is looked at, as on each
 * return to the title. */
void match_check_set(int player);

/* screen.cpp: what every screen shares. */
extern screen_state g_state;
extern int g_cursor;
extern int g_alt_armed;
extern int g_dirty;
extern char g_error[256];
extern char g_status[256];
void set_error(const char *what, const char *detail);
/* True on the first frame a button is held, then again every few frames while it stays held, as
 * menus move while a direction is held. held counts frames, negative for left and up. */
int repeats_while_held(int held);
/* Moves g_cursor through a grid of count cards, DECK_COLS wide, as on the deck screen. With
 * last_row_right, a shorter last row sits at the right end of its row rather than the left. */
void move_card_grid(screen_event event, int count, int last_row_right);
/* The column a card of that grid is drawn in. */
int card_grid_column(int index, int count, int last_row_right);
/* Pressing the third button twice gives up on a run: returns 1 on the second press. */
int alt_twice();

/* run_screen.cpp: the run's screens (ST_DRAFT, ST_DECK, the ST_REWARD ones, ST_ROULETTE, ST_SWEEP),
 * and the reward flow after a match. */
/* Shows g_run as its phase calls for: the draft, the deck or offers, whether it is over, or a finished run's
 * score. */
void enter_phase();
/* As enter_phase, for a run being opened: first asks whether it is over, if its last set may be. */
void open_run();
/* Starts a new run for this character, in place of any it has, and shows it. */
void start_new_run(int character);
/* The run just ended: its deck stops being used. */
void on_run_finished();
/* Ends g_run, which has results (sts_run_has_results), and shows its score: the player said it is over, or
 * ended it from the menu. */
void end_run_by_hand();
/* The run goes on after the question whether it is over: the reward of the match it was asked at comes up,
 * with the deck `before` it to show what an automatic one changed. */
void show_owed_reward(const sts_deck *before);
/* A character's run is going away (started over or deleted): one more started over under the rules
 * it was made under; its run deck stops being used, which puts the player's own deck back, and it no
 * longer waits on a rule change. */
void discard_run(int character);
/* The mod menu is showing, so the run's screens open from it from now on, not after a match. */
void run_screens_from_menu();
/* 1 if the run's screens were opened from the mod menu, the only place a run may be started over or
 * its deck stop or start being used. Between the games of a set (the screens after a match) the deck
 * stays as it is but for the reward: a new draft or the player's own deck would change it far more. */
int run_opened_from_menu();
/* The third button on the deck or score screen: the second press ends a run with results, showing its
 * score, or else starts it over, where allowed. */
void start_over_on_second_press();
/* Leaving the deck or score screen: it closes if it opened after a match, else the characters show. */
void leave_deck_screen();
/* Moves the cursor through the deck screen's grid. */
void move_grid_cursor(screen_event event);
/* Puts this deck in g_run for the deck screen to show, with no card marked; mark_deck_card marks one,
 * as the sweep does each card that left. */
void show_deck_cards(const sts_deck *deck);
void mark_deck_card(int index);
/* What a reward changed, listed on the deck screen: worked out from the deck before it, or cleared. */
void describe_deck_change(const sts_deck *before);
void clear_deck_change();
/* Runs on the first title or character select frame after a finished match, and when the game
 * starts with an offer still waiting: each player whose run deck played gets their reward. */
void maybe_start_reward();
/* A match whose screen after it was skipped: its reward starts without a screen and is saved, so its
 * offers come up after the next match, as an owed reward's do. Player 1 only (online). */
void record_skipped_reward();
/* Back on the title: the selected player's run in use has left its set (cut_off: in the middle of this
 * match, or NULL; quit: either player chose to go, as sts_run_leave_set). If that was the run's last set,
 * or a match where the run ends was not asked about, the player is asked whether the run is over. */
void leave_set(const sts_match_result *cut_off, int quit);
/* On the win quote: the reward starts at once, and waits for the screen after the match to show it. */
void begin_reward_early();
int reward_waits_for_screen();
/* Seconds left to take the reward on screen, or -1 if there is no limit or no reward. */
int reward_seconds_left();
/* Seconds before the deck screen after a reward moves on by itself, or -1. */
int deck_seconds_left();
/* Each frame: the animations, the reward's clock, and the deck screen's. */
void run_tick();
void on_run_event(screen_event event);
void run_rebuild();
void run_draw();

/* settings_screen.cpp */
const char *offers_off_screen(const sts_settings *settings);
/* How many saved runs follow the current rules but would not follow settings.ini with these rules in
 * it, named by settings_affected_runs. */
int runs_following_other_rules(const sts_settings *rules);
/* The runs the last runs_following_other_rules (or saving) found, as a list to show. */
const char *settings_affected_runs();
/* Writes these rules into settings.ini (the settings that are not rules stay as they are) and loads
 * it. Returns 0, with g_error set, if that fails. */
int restore_rules(const sts_settings *rules);
/* Works out each setting that putting these rules into settings.ini would change, as the settings
 * screen names it and its values, in menu order. Settings the screen does not show are only counted. */
void describe_rule_changes(const sts_settings *rules);
/* The table of those changes: a heading for each menu, then its settings, with their values now and
 * under the run's rules. It scrolls when its lines are more than its rows: top is the first line in
 * view. */
int rule_table_line_count();
void add_rule_change_table(int top, int rows);
#define RULE_TABLE_Y 107
#define RULE_TABLE_ROW_H 19
void open_settings();
/* The text box for the seed and for the number a run ends after, typed into with the keyboard.
 * text_entry_key is the setting being typed, or NULL while the box is closed. While it is open, the
 * screen's buttons do nothing: text_entry_update reads the keys instead. */
const char *text_entry_key();
void text_entry_update();
void on_settings_event(screen_event event);
void on_settings_confirm_event(screen_event event);
/* The settings screen rebuilds and draws itself. */
void settings_rebuild();
void settings_draw();

/* choose_screen.cpp: the character menu (ST_CHOOSE). */
/* Reads what each of the selected player's saved runs is doing, for the character menu. */
void scan_saves();
/* Whether the character's saved run, as scan_saves last read it, is still played and was made under
 * these rules. */
int saved_run_follows(int character, uint32_t rules_hash);
/* Back to the character menu: on this entry, or on the character the screen was last opened for. */
void go_to_chooser_at(int cursor);
void go_to_chooser();
/* Each frame: moves the cursor of a random character's roulette on. */
void choose_tick();
void on_choose_event(screen_event event);
void choose_rebuild();
void choose_draw();

/* score_screen.cpp: a finished run (ST_SCORE), and its deck at each point on the deck screen. */
void open_score();
/* The point of the run the deck screen shows for a finished run: a match's index in the history, -1
 * for the draft, or another value for the run's own deck. */
int score_viewed_match();
/* Puts the run's own deck back, if the deck screen was showing an earlier one. */
void stop_viewing_past_deck();
void on_finished_deck_event(screen_event event);
void on_score_event(screen_event event);
void score_rebuild();
void score_draw();

/* rules_screen.cpp: a run made under other rules (ST_RULES, ST_RULES_RESTORE). */
void open_rules_screen();
void on_rules_event(screen_event event);
void on_rules_restore_event(screen_event event);
void rules_rebuild();
void rules_draw();

/* end_screen.cpp: whether g_run is over (ST_ASK_END), for a run that is ENDING. */
void open_end_screen();
void on_end_event(screen_event event);
void end_rebuild();
void end_draw();

/* changes_screen.cpp: the Deck changes screens (ST_OPPONENT, ST_WATCH). opponent_tick runs each frame:
 * it waits for the opponent, and closes the screen when its time is up. */
void opponent_tick();
/* Seconds before the opponent's deck change closes by itself (only with a time limit), or -1. */
int opponent_seconds_left();
void on_opponent_event(screen_event event);
void changes_rebuild();
void changes_draw();

#endif

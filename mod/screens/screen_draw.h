/* What every screen draws with, from screen_draw.cpp: the fonts, labels and key prompts that a screen's
 * rebuild adds, and the boxes its drawing puts around cards and the cursor. Each screen's file rebuilds
 * and draws that screen with these; screen_draw.cpp calls it for its states and draws the rest. */
#ifndef STS_SCREEN_DRAW_H
#define STS_SCREEN_DRAW_H

#include "internal.h"

/* The box under the cursor, and under a warning. */
#define CURSOR_FILL     0x60FFE080u
#define CURSOR_BORDER   0xFFFFE080u
#define WARNING_FILL    0x60FF6060u
#define WARNING_BORDER  0xFFFF6060u

/* The character grid, on the main menu and the gallery: a cell of 116 by 60 for each character. */
#define CELL_X(index) (24 + ((index) % COLS) * 120)
#define CELL_Y(index) (80 + ((index) / COLS) * 70)
#define CELL_W 116
#define CELL_H 60

/* Small cards, as the draft and score screens show a deck: two rows of 10. */
#define SMALL_CARD_COLS 10
#define SMALL_CARD_SLOTS 20
#define SMALL_CARD_PITCH_X 32
#define SMALL_CARD_PITCH_Y 49
#define SMALL_CARD_W 28
#define SMALL_CARD_H 46
/* The game's card images have an empty margin, so the image is drawn larger than the box for the
 * visible card to fill it. */
#define SMALL_CARD_IMAGE_W 31
#define SMALL_CARD_IMAGE_H 47
#define SMALL_CARD_IMAGE_OFFSET_X (-1)

/* The game's font for titles and for the rest. */
SokuLib::SWRFont &big_font();
SokuLib::SWRFont &small_font();

/* A line of text on the screen being rebuilt, cut to width by height. */
void add_label(const char *text, SokuLib::SWRFont &font, int pos_x, int pos_y, int width, int height, unsigned color);
/* As add_label, but with the text's right edge at right_x, however long it turns out. */
void add_label_right(const char *text, SokuLib::SWRFont &font, int right_x, int pos_y, int width, int height,
                     unsigned color);
/* As add_label, but with the text's middle at center_x. */
void add_label_centered(const char *text, SokuLib::SWRFont &font, int center_x, int pos_y, int width, int height,
                        unsigned color);
/* Use Card's prompt for screens showing a card, for more_buttons: empty with card sounds off. */
const char *sound_prompt();
/* Directions and one line of buttons at the bottom, both grey, lighting up while their keys are held. */
void add_prompts(const char *directions, const char *buttons);
/* The key prompts at the bottom of a screen: the directions on a line of their own, then the buttons,
 * on one line or two, the last line at the bottom of the screen. NULL or empty leaves a line out. Every
 * screen splits them the same way: buttons holds Melee, Weak Shot and Strong Shot (or the warning that
 * replaces them), and more_buttons holds Dash and Use Card. */
void add_key_prompts(const char *directions, const char *buttons, unsigned buttons_color, const char *more_buttons,
                     unsigned more_color);
/* Text over several lines of line_h, cols bytes wide (broken at spaces if at_spaces), up to max_lines. */
void add_wrapped(const char *text, SokuLib::SWRFont &font, int pos_x, int pos_y, int width, int line_h, int cols,
                 int at_spaces, int max_lines, unsigned color);
/* Help text wraps at this many bytes: 40 full-width characters in Japanese, which has no spaces
 * to break at, or about 84 letters in English, broken at spaces. */
#define HELP_COLUMNS (game_is_japanese() ? 80 : 78)
/* How many lines add_wrapped takes for this text. */
int count_wrapped_lines(const char *text, int cols, int at_spaces);
/* A paragraph of help across the screen, from pos_y. Returns the y after it. */
int add_help(const char *text, int pos_y, int max_lines, unsigned color);
/* Name, type and description of one of the character's cards, starting at y. */
void add_card_details(int character, uint16_t id, int pos_y);
/* The card's type line. Skills also show their input and button, as the game's deck screen does. */
void add_card_kind(const sts_card *card, int character, int pos_x, int pos_y, int width);
/* How many bytes a row of a card's description takes. */
int description_row_bytes();

/* A button by what it does in a match, and the key or pad button it is on for the selected player
 * (player 2 works their own screens): "Melee (Z)". Keeps a few buffers, so one line of text can name
 * several buttons. */
const char *button_name(int SokuLib::KeyBindings::*field, const char *action);
#define BUTTON_A button_name(&SokuLib::KeyBindings::a, tr("Melee"))
#define BUTTON_B button_name(&SokuLib::KeyBindings::b, tr("Weak Shot"))
#define BUTTON_C button_name(&SokuLib::KeyBindings::c, tr("Strong Shot"))
#define BUTTON_D button_name(&SokuLib::KeyBindings::d, tr("Dash"))
#define BUTTON_CARD button_name(&SokuLib::KeyBindings::spellcard, tr("Use Card"))

/* The outline colour of a card's rarity (an sts_rarity, starter included). */
unsigned rarity_border(int rarity);
/* A box around a card in the deck grid, with an even margin around the part of the card that can be
 * seen. The image must be at its full size. thick doubles the outline, for the selected card. */
void draw_box_around(Sprite *sprite, int has_art, int pos_x, int pos_y, unsigned fill, unsigned border, int thick);
/* A box, filled and outlined; draw_thick_box with an outline twice as thick. */
void draw_box(int pos_x, int pos_y, int width, int height, unsigned fill, unsigned border);
void draw_thick_box(int pos_x, int pos_y, int width, int height, unsigned fill, unsigned border);
/* The cursor's box. */
void draw_cursor_box(int pos_x, int pos_y, int width, int height);
/* A thin bar beside a list that shows `shown` of its `total` entries from `top`: the track, and the
 * part of it the visible entries cover. Nothing when everything fits. */
void draw_scrollbar(int pos_y, int height, int shown, int total, int top);

#endif

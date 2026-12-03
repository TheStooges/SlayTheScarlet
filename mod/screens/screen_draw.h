/* What every screen draws with, from screen_draw.cpp: the fonts, labels and key prompts that a screen's
 * rebuild adds, and the boxes its drawing puts around cards and the cursor. A screen with its own file
 * (gallery.cpp) rebuilds and draws itself with these; screen_draw.cpp calls it for its states. */
#ifndef STS_SCREEN_DRAW_H
#define STS_SCREEN_DRAW_H

#include "internal.h"

/* The box under the cursor. */
#define CURSOR_FILL     0x60FFE080u
#define CURSOR_BORDER   0xFFFFE080u

/* The character grid, on the main menu and the gallery: a cell of 116 by 60 for each character. */
#define CELL_X(index) (24 + ((index) % COLS) * 120)
#define CELL_Y(index) (80 + ((index) / COLS) * 70)
#define CELL_W 116
#define CELL_H 60

/* The game's font for titles and for the rest. */
SokuLib::SWRFont &big_font(void);
SokuLib::SWRFont &small_font(void);

/* A line of text on the screen being rebuilt, cut to width by height. */
void add_label(const char *text, SokuLib::SWRFont &font, int pos_x, int pos_y, int width, int height, unsigned color);
/* As add_label, but with the text's right edge at right_x, however long it turns out. */
void add_label_right(const char *text, SokuLib::SWRFont &font, int right_x, int pos_y, int width, int height,
                     unsigned color);
/* Directions and one line of buttons at the bottom, both grey, lighting up while their keys are held. */
void add_prompts(const char *directions, const char *buttons);
/* Name, type and description of one of the character's cards, starting at y. */
void add_card_details(int character, uint16_t id, int pos_y);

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
/* The cursor's box. */
void draw_cursor_box(int pos_x, int pos_y, int width, int height);

#endif

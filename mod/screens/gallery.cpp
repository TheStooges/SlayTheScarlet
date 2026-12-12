/* The gallery: every card in the game, chosen by type and then by character, laid out as on the
 * deck screen. The card under the cursor plays the sounds it makes in a match (card_sounds.cpp), so
 * the sound table can be heard and checked card by card. Only cards that have been offered in a run are
 * shown (card_found); the rest are face down and play nothing, unless the player chose Unlock the
 * gallery (a second press confirms it, and the screens say so afterwards). It only shows cards: runs
 * are untouched.
 *
 * Kinds (system, skill, spell) -> characters (skill and spell cards only) -> cards. B goes back one
 * step, and from the kinds to the main menu. */
#include <stdlib.h>
#include "internal.h"
#include "screen_draw.h"

/* How long the cursor rests on a card before its sounds play, so moving across the grid does not
 * start a sound on every card passed: the same as on the offer screens. */
#define SOUND_SETTLE_FRAMES CARD_SOUNDS_SETTLE_FRAMES

/* The kinds of card listed first, in this order, then Unlock the gallery until it is used. */
#define GALLERY_KINDS 3
#define GALLERY_UNLOCK_ROW GALLERY_KINDS

static int g_gallery_kind = STS_CARD_SYSTEM;   /* an sts_card_type */
/* The character whose cards are shown, or -1 for the system cards. */
static int g_gallery_character = -1;
static sts_card g_gallery_cards[STS_POOL_MAX_CARDS];
static int g_gallery_count = 0;
static int g_gallery_art_dirty = 1;
/* Unlock the gallery was chosen once, and waits for a second press. */
static int g_gallery_unlock_armed = 0;

/* Where the cursor was on the kinds and the characters, for coming back to them. */
static int g_kind_cursor = 0;
static int g_character_cursor = 0;

static const sts_card *card_under_cursor() {
    return g_cursor >= 0 && g_cursor < g_gallery_count ? &g_gallery_cards[g_cursor] : NULL;
}

/* Every card in the game has been offered in a run. */
static int gallery_all_found() {
    int character;
    int wau;

    for (wau = 0; wau < g_db.system.count; wau++)
        if (!card_found(-1, g_db.system.cards[wau].id))
            return 0;
    for (character = 0; character < STS_NUM_CHARACTERS; character++)
        for (wau = 0; wau < g_db.characters[character].count; wau++)
            if (!card_found(character, g_db.characters[character].cards[wau].id))
                return 0;
    return 1;
}

/* Unlock the gallery can still be chosen. */
static int gallery_unlock_offered() {
    return !gallery_unlocked() && !gallery_all_found();
}

/* The list fits on screen without scrolling when its third row is short enough to sit at the right,
 * beside the card details, which take the left (as the 21 system cards do). */
#define GALLERY_BESIDE_MAX 3
static int gallery_third_row_beside() {
    int third_row = g_gallery_count - 2 * DECK_COLS;

    return third_row > 0 && third_row <= GALLERY_BESIDE_MAX;
}

/* A card of the list on screen was found in a run. */
static int gallery_card_found(int index) {
    return index >= 0 && index < g_gallery_count && card_found(g_gallery_character, g_gallery_cards[index].id);
}

/* A card of the list on screen shows face up: found, or the gallery is unlocked. */
static int gallery_card_shown(int index) {
    return index >= 0 && index < g_gallery_count && (gallery_unlocked() || gallery_card_found(index));
}

/* delay 0 is a press of Use Card. */
static void play_card_under_cursor(int delay) {
    const sts_card *card = card_under_cursor();
    int owner = g_gallery_kind == STS_CARD_SYSTEM ? STS_SOUND_SYSTEM : g_gallery_character;

    if (card && gallery_card_shown(g_cursor) && card_sounds_on()) {
        if (delay == 0 && !card_sounds_use_card(owner, card->id))
            return;
        card_sounds_start(owner, card->id, card->type, delay, 1);
    } else {
        card_sounds_stop();
    }
}

/* Skills in the order players name their inputs: 236, 623, 214, 421, then 22. A skill's
 * cost_or_slot is its input, 0 to 4 as 236, 214, 623, 421, 22. */
static int input_order(int slot) {
    static const int order[5] = { 0, 2, 1, 3, 4 };

    return slot >= 0 && slot < 5 ? order[slot] : slot;
}

/* Skills by input, then the default before its alternates; spells by cost; system cards as the card
 * table lists them. Card ID settles the rest. */
static int compare_gallery_cards(const void *first_card, const void *second_card) {
    const sts_card *first = (const sts_card *)first_card;
    const sts_card *second = (const sts_card *)second_card;
    int first_key = 0;
    int second_key = 0;

    if (first->type == STS_CARD_SKILL) {
        first_key = input_order(first->cost_or_slot);
        second_key = input_order(second->cost_or_slot);
    } else if (first->type == STS_CARD_SPELL) {
        first_key = first->cost_or_slot;
        second_key = second->cost_or_slot;
    }
    if (first_key != second_key)
        return first_key - second_key;
    return (int)first->id - (int)second->id;
}

/* The cards of the chosen kind, in the gallery's order. */
static void open_cards(int character) {
    const sts_card_list *list = character < 0 ? &g_db.system : &g_db.characters[character];
    int wau;

    /* Only one list's sounds stay loaded at a time: going through every list in turn would load each of
     * the game's sounds. */
    card_sounds_release();
    g_gallery_character = character;
    g_gallery_count = 0;
    for (wau = 0; wau < list->count; wau++)
        if (list->cards[wau].type == g_gallery_kind)
            g_gallery_cards[g_gallery_count++] = list->cards[wau];
    qsort(g_gallery_cards, (size_t)g_gallery_count, sizeof g_gallery_cards[0], compare_gallery_cards);
    /* Card names come from the game's files for one character at a time, the system cards always
     * among them. */
    load_card_text(character < 0 ? 0 : character);
    g_state = ST_GALLERY_CARDS;
    g_cursor = 0;
    g_gallery_art_dirty = 1;
    g_dirty = 1;
    /* Only card sounds set to automatic play a card the cursor rests on. */
    if (card_sounds_automatic())
        play_card_under_cursor(SOUND_SETTLE_FRAMES);
}

static void open_kinds() {
    card_sounds_release();
    g_state = ST_GALLERY_KINDS;
    g_cursor = g_kind_cursor;
    g_gallery_unlock_armed = 0;
    g_dirty = 1;
}

void open_gallery() {
    /* Only the card table is needed, so a problem in settings.ini does not keep it shut. Without the
     * table, load_data has already put the reason on screen. */
    if (g_db.system.count == 0) {
        g_dirty = 1;
        return;
    }
    SokuLib::playSEWaveBuffer(SokuLib::SFX_MENU_CONFIRM);
    g_error[0] = 0;
    /* Runs saved before cards were recorded count as well. */
    note_found_from_saves();
    open_kinds();
}

static void on_kinds_event(screen_event event) {
    /* Unlock the gallery is a row of its own until it has been used, or every card has been found. */
    int rows = GALLERY_KINDS + (gallery_unlock_offered() ? 1 : 0);

    switch (event) {
    case EV_UP:
    case EV_DOWN:
        g_cursor = (g_cursor + (event == EV_UP ? rows - 1 : 1)) % rows;
        g_gallery_unlock_armed = 0;
        SokuLib::playSEWaveBuffer(SokuLib::SFX_MENU_MOVE);
        g_dirty = 1;
        break;
    case EV_CONFIRM:
        if (g_cursor == GALLERY_UNLOCK_ROW) {
            /* The first press only asks, with a sound of its own (048), as it cannot be undone. */
            if (!g_gallery_unlock_armed) {
                play_common_sound(48);
                g_gallery_unlock_armed = 1;
            } else {
                SokuLib::playSEWaveBuffer(SokuLib::SFX_MENU_CONFIRM);
                unlock_gallery();
                g_gallery_unlock_armed = 0;
                g_cursor = 0;
            }
            g_dirty = 1;
            break;
        }
        SokuLib::playSEWaveBuffer(SokuLib::SFX_MENU_CONFIRM);
        g_kind_cursor = g_cursor;
        /* The cursor's rows are in type order: system, skill, spell. */
        g_gallery_kind = g_cursor;
        if (g_gallery_kind == STS_CARD_SYSTEM) {
            open_cards(-1);
        } else {
            g_state = ST_GALLERY_CHARACTERS;
            g_cursor = g_character_cursor;
            g_dirty = 1;
        }
        break;
    case EV_CANCEL:
        SokuLib::playSEWaveBuffer(SokuLib::SFX_MENU_CANCEL);
        card_sounds_release();
        go_to_chooser_at(CHOOSE_GALLERY);
        break;
    default:
        break;
    }
}

/* The characters, in the same grid as the main menu. Every direction wraps round. */
static void on_characters_event(screen_event event) {
    int rows = STS_NUM_CHARACTERS / COLS;
    int column = g_cursor % COLS;
    int row = g_cursor / COLS;

    switch (event) {
    case EV_LEFT:  column = (column + COLS - 1) % COLS; break;
    case EV_RIGHT: column = (column + 1) % COLS; break;
    case EV_UP:    row = (row + rows - 1) % rows; break;
    case EV_DOWN:  row = (row + 1) % rows; break;
    case EV_CONFIRM:
        SokuLib::playSEWaveBuffer(SokuLib::SFX_MENU_CONFIRM);
        g_character_cursor = g_cursor;
        open_cards(g_cursor);
        return;
    case EV_CANCEL:
        SokuLib::playSEWaveBuffer(SokuLib::SFX_MENU_CANCEL);
        g_character_cursor = g_cursor;
        open_kinds();
        return;
    default:
        return;
    }
    g_cursor = row * COLS + column;
    SokuLib::playSEWaveBuffer(SokuLib::SFX_MENU_MOVE);
    g_dirty = 1;
}

static void on_cards_event(screen_event event) {
    switch (event) {
    case EV_LEFT:
    case EV_RIGHT:
    case EV_UP:
    case EV_DOWN:
        move_card_grid(event, g_gallery_count, gallery_third_row_beside());
        /* The last card's sounds stop; this one waits for Use Card unless automatic. */
        if (card_sounds_automatic())
            play_card_under_cursor(SOUND_SETTLE_FRAMES);
        else
            card_sounds_stop();
        break;
    case EV_CARD:
        /* At once, with Use Card: a card whose sounds vary comes out the next way each time. */
        play_card_under_cursor(0);
        g_dirty = 1;
        break;
    case EV_CANCEL:
        SokuLib::playSEWaveBuffer(SokuLib::SFX_MENU_CANCEL);
        card_sounds_stop();
        if (g_gallery_kind == STS_CARD_SYSTEM) {
            open_kinds();
        } else {
            g_state = ST_GALLERY_CHARACTERS;
            g_cursor = g_character_cursor;
            g_dirty = 1;
        }
        break;
    default:
        break;
    }
}

void on_gallery_event(screen_event event) {
    switch (g_state) {
    case ST_GALLERY_KINDS:      on_kinds_event(event); break;
    case ST_GALLERY_CHARACTERS: on_characters_event(event); break;
    case ST_GALLERY_CARDS:      on_cards_event(event); break;
    default: break;
    }
}

int gallery_character() {
    return g_gallery_character;
}

/* ---------- drawing ---------- */

/* The gallery's card images, loaded once for each list of cards. A card not found in a run yet shows
 * the game's face-down card, at the size of the others. */
#define CARD_FACE_DOWN_PATH "data/infoEffect/cardFaceDown.bmp"
static Sprite g_gallery_art[STS_POOL_MAX_CARDS];
static int g_has_gallery_art[STS_POOL_MAX_CARDS];

static void load_gallery_art() {
    int character = g_gallery_character < 0 ? 0 : g_gallery_character;
    int wau;
    SokuLib::Vector2u card_size = {0, 0};

    for (wau = 0; wau < STS_POOL_MAX_CARDS; wau++) {
        g_has_gallery_art[wau] = 0;
        if (wau >= g_gallery_count)
            continue;
        if (gallery_card_shown(wau)) {
            g_has_gallery_art[wau] = load_card_sprite(&g_gallery_art[wau], character, g_gallery_cards[wau].id, 0, 0, 1);
            if (g_has_gallery_art[wau] && card_size.x == 0)
                card_size = g_gallery_art[wau].getSize();
        } else if (g_gallery_art[wau].texture.loadFromGame(CARD_FACE_DOWN_PATH)) {
            SokuLib::Vector2u size = g_gallery_art[wau].texture.getSize();

            g_gallery_art[wau].setSize(size);
            g_gallery_art[wau].rect.left = 0;
            g_gallery_art[wau].rect.top = 0;
            g_gallery_art[wau].rect.width = (int)size.x;
            g_gallery_art[wau].rect.height = (int)size.y;
            g_has_gallery_art[wau] = 1;
        } else {
            slog("could not load %s", CARD_FACE_DOWN_PATH);
        }
    }
    /* Face-down cards take the size of the cards beside them, or a card image's usual size. */
    if (card_size.x == 0) {
        Sprite probe;

        if (load_card_sprite(&probe, character, g_gallery_count > 0 ? g_gallery_cards[0].id : 0, 0, 0, 1))
            card_size = probe.getSize();
    }
    for (wau = 0; wau < g_gallery_count && card_size.x > 0; wau++)
        if (g_has_gallery_art[wau] && !gallery_card_shown(wau))
            g_gallery_art[wau].setSize(card_size);
    g_gallery_art_dirty = 0;
}

/* How many cards of a kind a character has found, or the system cards for -1. */
static int found_of_kind(int character, int kind) {
    const sts_card_list *list = character < 0 ? &g_db.system : &g_db.characters[character];
    int count = 0;
    int wau;

    for (wau = 0; wau < list->count; wau++)
        count += list->cards[wau].type == kind && card_found(character, list->cards[wau].id);
    return count;
}

static const char *gallery_kind_name(int kind) {
    switch (kind) {
    case STS_CARD_SYSTEM: return tr("System cards");
    case STS_CARD_SKILL:  return tr("Skill cards");
    default:              return tr("Spell cards");
    }
}

/* How many cards of a kind a character has, or the system cards for -1. */
static int count_of_kind(int character, int kind) {
    const sts_card_list *list = character < 0 ? &g_db.system : &g_db.characters[character];
    int count = 0;
    int wau;

    for (wau = 0; wau < list->count; wau++)
        count += list->cards[wau].type == kind;
    return count;
}

/* The rows of the gallery's first screen. Unlock the gallery sits apart from the kinds of card. */
#define GALLERY_KIND_Y(index) (70 + (index) * 44 + ((index) == GALLERY_UNLOCK_ROW ? 16 : 0))

static void rebuild_gallery_kinds() {
    char line[128];
    int kind;
    int character;

    add_label(tr("Slay the Scarlet: gallery"), big_font(), 20, 16, 600, 30, COLOR_WHITE);
    for (kind = 0; kind < GALLERY_KINDS; kind++) {
        int count = kind == STS_CARD_SYSTEM ? count_of_kind(-1, kind) : 0;
        int found = kind == STS_CARD_SYSTEM ? found_of_kind(-1, kind) : 0;

        for (character = 0; kind != STS_CARD_SYSTEM && character < STS_NUM_CHARACTERS; character++) {
            count += count_of_kind(character, kind);
            found += found_of_kind(character, kind);
        }
        add_label(gallery_kind_name(kind), big_font(), 56, GALLERY_KIND_Y(kind), 400, 28, COLOR_WHITE);
        format_text(line, tr("%d of %d found"), found, count);
        /* Right-aligned in the row's box (44 to 596), so counts of any length line up. */
        add_label_right(line, small_font(), 588, GALLERY_KIND_Y(kind) + 6, 200, 20, COLOR_GREY);
    }
    /* Once every card shows, the row says why, greyed out: found in runs, or unlocked. */
    if (gallery_all_found()) {
        add_label(tr("All cards obtained. Thank you for playing!"), big_font(), 56, GALLERY_KIND_Y(GALLERY_UNLOCK_ROW),
                  560, 28, COLOR_GREY);
    } else if (gallery_unlocked()) {
        add_label(tr("Gallery unlocked"), big_font(), 56, GALLERY_KIND_Y(GALLERY_UNLOCK_ROW), 560, 28, COLOR_GREY);
    } else {
        add_label(tr("Unlock the gallery"), big_font(), 56, GALLERY_KIND_Y(GALLERY_UNLOCK_ROW), 400, 28, COLOR_WHITE);
        if (g_cursor == GALLERY_UNLOCK_ROW && g_gallery_unlock_armed) {
            format_text(line, tr("Press %s again to show every card. This cannot be undone."), BUTTON_A);
            add_label(line, small_font(), 20, 396, 600, 20, COLOR_RED);
        } else if (g_cursor == GALLERY_UNLOCK_ROW) {
            add_label(tr("Shows every card, as if each had been found."), small_font(), 20, 396, 600, 20,
                      COLOR_GREY);
        }
    }
    format_text(line, tr("%s: open   %s: back"), BUTTON_A, BUTTON_B);
    add_prompts(tr("Up/Down: choose"), line);
}

static void rebuild_gallery_characters() {
    char line[128];
    int character;

    add_label(g_gallery_kind == STS_CARD_SKILL ? tr("Gallery: skill cards") : tr("Gallery: spell cards"),
              big_font(), 20, 16, 600, 30, COLOR_WHITE);
    for (character = 0; character < STS_NUM_CHARACTERS; character++) {
        int pos_x = CELL_X(character);
        int pos_y = CELL_Y(character);

        add_label(character_label(character), big_font(), pos_x + 6, pos_y + 6, 110, 26, COLOR_WHITE);
        format_text(line, tr("%d of %d found"), found_of_kind(character, g_gallery_kind),
                count_of_kind(character, g_gallery_kind));
        add_label(line, small_font(), pos_x + 6, pos_y + 32, 110, 20, COLOR_GREY);
    }
    format_text(line, tr("%s: open   %s: back"), BUTTON_A, BUTTON_B);
    add_prompts(tr("Arrows: choose"), line);
}

/* The card under the cursor, as on the deck screen. */
static void rebuild_gallery_cards() {
    char line[192];
    int character = g_gallery_character < 0 ? 0 : g_gallery_character;
    int rows = (g_gallery_count + DECK_COLS - 1) / DECK_COLS;

    if (g_gallery_art_dirty)
        load_gallery_art();
    if (g_gallery_kind == STS_CARD_SYSTEM)
        format_text(line, "%s", tr("System cards"));
    else
        format_text(line, g_gallery_kind == STS_CARD_SKILL ? tr("%s: skill cards") : tr("%s: spell cards"),
                character_label(g_gallery_character));
    add_label(line, big_font(), 20, 16, 500, 30, COLOR_WHITE);
    format_text(line, tr("%d of %d found"), found_of_kind(g_gallery_character, g_gallery_kind), g_gallery_count);
    add_label(line, small_font(), 500, 22, 130, 20, COLOR_GREY);

    if (rows > 2)
        rows = 2;
    if (g_cursor < g_gallery_count && !gallery_card_shown(g_cursor)) {
        add_label(tr("Not found yet."), small_font(), 24,
                  DECK_Y + rows * DECK_PITCH_Y + 8, 592, 20, COLOR_GREY);
    } else if (g_cursor < g_gallery_count) {
        add_card_details(character, g_gallery_cards[g_cursor].id, DECK_Y + rows * DECK_PITCH_Y + 8);
    }
    format_text(line, tr("%s: back"), BUTTON_B);
    /* Nothing to play again on a face-down card. */
    add_key_prompts(tr("Arrows: inspect"), line, COLOR_GREY,
                    g_cursor < g_gallery_count && !gallery_card_shown(g_cursor) ? NULL : sound_prompt(), COLOR_GREY);
}

void gallery_rebuild() {
    switch (g_state) {
    case ST_GALLERY_KINDS:      rebuild_gallery_kinds(); break;
    case ST_GALLERY_CHARACTERS: rebuild_gallery_characters(); break;
    case ST_GALLERY_CARDS:      rebuild_gallery_cards(); break;
    default: break;
    }
}

/* The gallery's cards, two rows at a time as on the deck screen, scrolling with the cursor, or all of
 * them when the third row sits beside the details. A card found in a run is outlined in its rarity's
 * colour, twice as thick under the cursor. Any other card, face down or shown by Unlock the gallery, has
 * no outline, which tells it apart from the cards found and does not give a face-down one's rarity away.
 * Under the cursor it gets a thin box in the starter grey, not the cursor's pale yellow, which is too close
 * to rare's gold. */
static void draw_gallery_cards() {
    int beside = gallery_third_row_beside();
    int top = !beside && g_cursor / DECK_COLS > 0 ? g_cursor / DECK_COLS - 1 : 0;
    int shown_rows = beside ? 3 : 2;
    int wau;

    for (wau = top * DECK_COLS; wau < g_gallery_count && wau < (top + shown_rows) * DECK_COLS; wau++) {
        int pos_x = DECK_X + card_grid_column(wau, g_gallery_count, beside) * DECK_PITCH_X;
        int pos_y = DECK_Y + (wau / DECK_COLS - top) * DECK_PITCH_Y;
        int selected = wau == g_cursor;

        if (gallery_card_found(wau))
            draw_box_around(&g_gallery_art[wau], g_has_gallery_art[wau], pos_x, pos_y, selected ? CURSOR_FILL : 0,
                            rarity_border(g_gallery_cards[wau].rarity), selected);
        else if (selected)
            draw_box_around(&g_gallery_art[wau], g_has_gallery_art[wau], pos_x, pos_y, CURSOR_FILL,
                            rarity_border(STS_RARITY_STARTER), 0);
        if (g_has_gallery_art[wau]) {
            g_gallery_art[wau].tint = COLOR_WHITE;
            g_gallery_art[wau].setPosition({pos_x, pos_y});
            g_gallery_art[wau].draw();
        }
    }
}

void gallery_draw() {
    switch (g_state) {
    case ST_GALLERY_KINDS:      draw_cursor_box(44, GALLERY_KIND_Y(g_cursor) - 6, 552, 38); break;
    case ST_GALLERY_CHARACTERS: draw_cursor_box(CELL_X(g_cursor), CELL_Y(g_cursor), CELL_W, CELL_H); break;
    case ST_GALLERY_CARDS:      draw_gallery_cards(); break;
    default: break;
    }
}

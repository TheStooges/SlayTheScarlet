/* Drawing the mod's screens. Text comes from the game's own card files and is passed through
 * untouched, in the font mod_font_name chooses. */
#include <stdio.h>
#include <string.h>
#include "internal.h"
#include "screen_draw.h"
#include "peers.h"

/* The box under a warning, and the bar beside a list that scrolls. */
#define SCROLL_TRACK    0x30FFFFFFu
#define SCROLL_THUMB    0xC0FFE080u
#define SCROLLBAR_X     616

static SokuLib::SWRFont g_font_big;
static SokuLib::SWRFont g_font_small;
static int g_fonts_ready = 0;
static Sprite g_labels[MAX_TEXTS];
static int g_label_count = 0;
static RectangleShape g_box;

/* Called for each font Windows finds under the name asked for; one is enough. */
static int CALLBACK note_font_found(const LOGFONTA *, const TEXTMETRICA *, DWORD, LPARAM found) {
    *(int *)found = 1;
    return 0;
}

static int font_installed(const char *name) {
    LOGFONTA wanted;
    int found = 0;
    HDC screen = GetDC(NULL);

    if (!screen)
        return 0;
    memset(&wanted, 0, sizeof wanted);
    wanted.lfCharSet = DEFAULT_CHARSET;
    format_text(wanted.lfFaceName, "%s", name);
    EnumFontFamiliesExA(screen, &wanted, note_font_found, (LPARAM)&found, 0);
    ReleaseDC(NULL, screen);
    return found;
}

/* The game's font is MS Gothic, but its name is stored in Japanese, which Windows reads as another name
 * on a system that is not set to Japanese, and Windows 10 and 11 have MS Gothic only with their Japanese
 * Supplemental Fonts. A missing font becomes Courier New, so the mod asks for the first of these that is
 * installed: MS Gothic by its English name, Yu Gothic (on every Windows 10 and 11, with Japanese), Lucida
 * Console (on every Windows, English only). If none is, as under Wine, the game's own name is kept. */
static const char *mod_font_name() {
    static const char *const choices[] = {"MS Gothic", "Yu Gothic", "Lucida Console"};
    static const char *chosen = NULL;

    if (chosen)
        return chosen;
    chosen = SokuLib::defaultFontName;
    for (int wau = 0; wau < (int)(sizeof choices / sizeof choices[0]); wau++)
        if (font_installed(choices[wau])) {
            chosen = choices[wau];
            break;
        }
    if (chosen == SokuLib::defaultFontName)
        slog("Font: none of MS Gothic, Yu Gothic or Lucida Console is installed; using the game's font name");
    else
        slog("Font: %s", chosen);
    return chosen;
}

static void init_font(SokuLib::SWRFont &font, int height, int weight) {
    SokuLib::FontDescription desc;

    memset(&desc, 0, sizeof desc);
    desc.r1 = desc.g1 = desc.b1 = 255;
    desc.r2 = desc.g2 = desc.b2 = 255;
    desc.height = height;
    desc.weight = weight;
    desc.italic = 0;
    desc.shadow = 2;
    desc.bufferSize = 1000000;
    desc.useOffset = 0;
    format_text(desc.faceName, "%s", mod_font_name());
    font.create();
    font.setIndirect(desc);
}

static void ensure_fonts() {
    if (g_fonts_ready)
        return;
    init_font(g_font_big, 20, FW_BOLD);
    init_font(g_font_small, 14, FW_NORMAL);
    g_fonts_ready = 1;
}

/* One line of the main menu's hint, with its right edge at HINT_RIGHT. */
#define HINT_RIGHT 626
static void make_hint_line(Sprite *sprite, const char *text, int pos_y, unsigned color) {
    SokuLib::Vector2i real;

    if (!sprite->texture.createFromText(text, g_font_small, {300, 20}, &real))
        return;
    sprite->setSize(real.to<unsigned>());
    sprite->rect.left = 0;
    sprite->rect.top = 0;
    sprite->rect.width = real.x;
    sprite->rect.height = real.y;
    sprite->setPosition({HINT_RIGHT - real.x, pos_y});
    sprite->tint = color;
}

/* What the selected player's run is doing, for the main menu's hint: a number that changes when the
 * text must, and the colour to show it in. */
static int hint_state(unsigned *color) {
    int in_use = run_deck_character();

    if (in_use < 0 && rules_changed_character() >= 0) {
        *color = COLOR_RED;
        return 100 + rules_changed_character();
    }
    *color = in_use >= 0 ? COLOR_GREEN : COLOR_GREY;
    return in_use;
}

void screen_render_title_hint() {
    static Sprite lines[3];
    static int shown_for = -2;
    static int line_count = 2;
    static char shown_open[80];
    char open_text[80];
    const char *mod_in_the_way = blocking_mod();
    int selected = g_player;
    int first;
    int second = -1;
    int now;
    int wau;
    unsigned first_color;
    unsigned second_color = COLOR_GREY;

    select_player(0);
    first = hint_state(&first_color);
    /* Player 2's run, only when they have one in use or stopped for its rules. */
    if (player_available(1)) {
        select_player(1);
        second = hint_state(&second_color);
    }
    select_player(0);
    now = mod_in_the_way ? 200 * 1000 : first * 1000 + second;
    format_text(open_text, tr("%s or F7: Slay the Scarlet"), BUTTON_CARD);

    /* The text only needs making again when a run in use or the Use Card binding changes. With player 2's
     * line, the lines start one higher, so the last still ends above the game's copyright notice. */
    if (now != shown_for || strcmp(open_text, shown_open) != 0) {
        char text[64];
        int top = !mod_in_the_way && second >= 0 ? 406 : 422;

        ensure_fonts();
        make_hint_line(&lines[0], open_text, top, COLOR_WHITE);
        format_text(shown_open, "%s", open_text);
        if (mod_in_the_way)
            format_text(text, tr("Disable %s to use this mod"), mod_in_the_way);
        else if (first >= 100)
            format_text(text, tr("%s: rules changed"), character_label(first - 100));
        else if (first >= 0)
            format_text(text, tr("In use: %s"), character_label(first));
        else
            format_text(text, tr("No run in use"));
        make_hint_line(&lines[1], text, top + 16, mod_in_the_way ? COLOR_RED : first_color);
        line_count = 2;
        if (!mod_in_the_way && second >= 0) {
            if (second >= 100)
                format_text(text, tr("Player 2, %s: rules changed"), character_label(second - 100));
            else
                format_text(text, tr("Player 2 in use: %s"), character_label(second));
            make_hint_line(&lines[2], text, top + 32, second_color);
            line_count = 3;
        }
        shown_for = now;
    }
    select_player(selected);
    for (wau = 0; wau < line_count; wau++)
        lines[wau].draw();
}

SokuLib::SWRFont &big_font() {
    return g_font_big;
}

SokuLib::SWRFont &small_font() {
    return g_font_small;
}

void add_label(const char *text, SokuLib::SWRFont &font, int pos_x, int pos_y, int width, int height, unsigned color) {
    Sprite *sprite;
    SokuLib::Vector2i real;

    if (!text || !*text || g_label_count >= MAX_TEXTS)
        return;
    sprite = &g_labels[g_label_count];
    if (!sprite->texture.createFromText(text, font, {(unsigned)width, (unsigned)height}, &real))
        return;
    sprite->setSize(real.to<unsigned>());
    sprite->rect.left = 0;
    sprite->rect.top = 0;
    sprite->rect.width = real.x;
    sprite->rect.height = real.y;
    sprite->setRotation(0.0f);
    sprite->setPosition({pos_x, pos_y});
    sprite->tint = color;
    g_label_count++;
}

/* A label from left_x, moved right by this many halves of the width left over once its text is made: 1
 * centres it, 2 puts it at the right. */
static void add_label_moved(const char *text, SokuLib::SWRFont &font, int left_x, int pos_y, int width, int height,
                            unsigned color, int halves) {
    int before = g_label_count;

    add_label(text, font, left_x, pos_y, width, height, color);
    if (g_label_count > before) {
        Sprite *sprite = &g_labels[g_label_count - 1];

        sprite->setPosition({left_x + (width - (int)sprite->getSize().x) * halves / 2, pos_y});
    }
}

void add_label_right(const char *text, SokuLib::SWRFont &font, int right_x, int pos_y, int width, int height,
                     unsigned color) {
    add_label_moved(text, font, right_x - width, pos_y, width, height, color, 2);
}

void add_label_centered(const char *text, SokuLib::SWRFont &font, int center_x, int pos_y, int width, int height,
                        unsigned color) {
    add_label_moved(text, font, center_x - width / 2, pos_y, width, height, color, 1);
}

/* ---------- key prompts that light up ----------
 * A prompt turns white while its key is held, and for a moment after a quick press, so the press can
 * be seen. The font is monospaced, so the lit part is drawn over the grey line as a copy of the line
 * with everything else blanked out: it sits exactly on its words, and each line is still translated
 * whole. Buttons are found by their names in the line ("Melee (Z)"). On the directions line, a prompt
 * that starts with "Up/Down" or "Left/Right" (as translated) lights for its own arrows, and any other
 * ("Arrows") for all four. Only grey lines light up, not warnings. */
enum { PROMPT_VERTICAL, PROMPT_HORIZONTAL, PROMPT_A, PROMPT_B, PROMPT_C, PROMPT_D, PROMPT_CARD, PROMPT_KEYS };
#define PROMPT_LIT_FRAMES 10
#define COLOR_PROMPT_LIT COLOR_WHITE
static int g_prompt_lit[PROMPT_KEYS];

void screen_light_prompts(const SokuLib::KeyInput &input, int escape) {
    int held[PROMPT_KEYS];
    int wau;
    int changed = 0;

    held[PROMPT_VERTICAL] = input.verticalAxis != 0;
    held[PROMPT_HORIZONTAL] = input.horizontalAxis != 0;
    held[PROMPT_A] = input.a > 0;
    held[PROMPT_B] = input.b > 0 || escape;
    held[PROMPT_C] = input.c > 0;
    held[PROMPT_D] = input.d > 0;
    held[PROMPT_CARD] = input.spellcard > 0;
    for (wau = 0; wau < PROMPT_KEYS; wau++) {
        int was_lit = g_prompt_lit[wau] > 0;

        if (held[wau])
            g_prompt_lit[wau] = PROMPT_LIT_FRAMES;
        else if (g_prompt_lit[wau] > 0)
            g_prompt_lit[wau]--;
        changed |= was_lit != (g_prompt_lit[wau] > 0);
    }
    if (changed)
        g_dirty = 1;
}

/* The name a lit button has in the prompts, or NULL. */
static const char *lit_button(int key) {
    if (g_prompt_lit[key] <= 0)
        return NULL;
    switch (key) {
    case PROMPT_A:    return button_name(&SokuLib::KeyBindings::a, tr("Melee"));
    case PROMPT_B:    return button_name(&SokuLib::KeyBindings::b, tr("Weak Shot"));
    case PROMPT_C:    return button_name(&SokuLib::KeyBindings::c, tr("Strong Shot"));
    case PROMPT_D:    return button_name(&SokuLib::KeyBindings::d, tr("Dash"));
    case PROMPT_CARD: return button_name(&SokuLib::KeyBindings::spellcard, tr("Use Card"));
    }
    return NULL;
}

static int starts_with(const char *text, const char *start) {
    return strncmp(text, start, strlen(start)) == 0;
}

/* Whether a prompt of the directions line is lit: by the arrows it names. */
static int direction_lit(const char *part) {
    int vertical = g_prompt_lit[PROMPT_VERTICAL] > 0;
    int horizontal = g_prompt_lit[PROMPT_HORIZONTAL] > 0;

    if (starts_with(part, tr("Up/Down")))
        return vertical;
    if (starts_with(part, tr("Left/Right")))
        return horizontal;
    return vertical || horizontal;
}

/* Draws the lit prompts of one line over it. Prompts are separated by three spaces. */
static void add_lit_prompts(const char *text, int is_directions, int pos_y) {
    char lit[256];
    char names[PROMPT_KEYS][64];
    size_t length = strlen(text);
    size_t start = 0;
    int wau;
    int name_count = 0;
    int any = 0;

    if (length >= sizeof lit)
        return;
    if (!is_directions) {
        /* Copied, since button_name only keeps its last few. */
        for (wau = PROMPT_A; wau < PROMPT_KEYS; wau++) {
            const char *name = lit_button(wau);

            if (name)
                format_text(names[name_count++], "%s", name);
        }
        if (name_count == 0)
            return;
    }
    memset(lit, ' ', length);
    lit[length] = 0;
    while (start < length) {
        const char *gap = strstr(text + start, "   ");
        size_t end = gap ? (size_t)(gap - text) : length;
        char part[256];

        memcpy(part, text + start, end - start);
        part[end - start] = 0;
        /* With no names (the directions line), this finds none. */
        for (wau = 0; wau < name_count; wau++)
            if (strstr(part, names[wau]))
                break;
        if (is_directions ? direction_lit(part) : wau < name_count) {
            memcpy(lit + start, text + start, end - start);
            any = 1;
        }
        start = end;
        while (start < length && text[start] == ' ')
            start++;
    }
    if (any)
        add_label(lit, g_font_small, 20, pos_y, 600, 20, COLOR_PROMPT_LIT);
}

void add_key_prompts(const char *directions, const char *buttons, unsigned buttons_color, const char *more_buttons,
                     unsigned more_color) {
    const char *texts[3];
    unsigned colors[3];
    int count = 0;
    int wau;

    if (directions && *directions) {
        texts[count] = directions;
        colors[count++] = COLOR_GREY;
    }
    if (buttons && *buttons) {
        texts[count] = buttons;
        colors[count++] = buttons_color;
    }
    if (more_buttons && *more_buttons) {
        texts[count] = more_buttons;
        colors[count++] = more_color;
    }
    for (wau = 0; wau < count; wau++) {
        int pos_y = 458 - 18 * (count - 1 - wau);

        add_label(texts[wau], g_font_small, 20, pos_y, 600, 20, colors[wau]);
        if (colors[wau] == COLOR_GREY)
            add_lit_prompts(texts[wau], directions && *directions && wau == 0, pos_y);
    }
}

const char *sound_prompt() {
    static char line[96];

    line[0] = 0;
    if (card_sounds_on())
        format_text(line, tr("%s: play sound"), BUTTON_CARD);
    return line;
}

void add_prompts(const char *directions, const char *buttons) {
    add_key_prompts(directions, buttons, COLOR_GREY, NULL, COLOR_GREY);
}

/* A button by what it does in a match, and the key or pad button it is on for the selected player
 * (player 2 works their own screens): "Melee (Z)". Only the device the profile is set to counts, as the
 * profile's own settings name it: the keyboard, or a pad. Keeps a few buffers, so one line of text can
 * name several buttons. */
const char *button_name(int SokuLib::KeyBindings::*field, const char *action) {
    static char buffers[6][64];
    static int next = 0;
    char *out = buffers[next];
    char key[32] = "";
    SokuLib::Profile &profile = player_profile(g_player);

    next = (next + 1) % 6;
    if (profile.controllerIndex < 0) {
        int dik = profile.keyboardBindings.*field;
        /* The scan code goes in bits 16-23, with bit 24 marking DirectInput's extended keys. */
        LONG param = (LONG)((dik & 0x7F) << 16) | ((dik & 0x80) ? (1L << 24) : 0);

        if (!GetKeyNameTextA(param, key, sizeof key))
            format_text(key, "Key%d", dik);
    } else {
        /* The key config screen counts pad buttons from 1. */
        format_text(key, tr("Pad%d"), profile.controllerBindings.*field + 1);
    }
    format_bounded(out, sizeof buffers[0], tr("%s (%s)"), action, key);
    return out;
}

/* Skill inputs use the game's own deck screen images, one per input, in the skill's
 * cost_or_slot order. Each has "Skill Card" on its top half and the arrows and button name
 * on its bottom half; only the arrows are drawn. The positions were measured from the images:
 * three arrows for most inputs, two for 22. */
#define SKILL_INPUT_IMAGES 5
#define SKILL_INPUT_TOP 16
#define SKILL_INPUT_H 14
static const int g_input_left[SKILL_INPUT_IMAGES] = { 5, 5, 5, 5, 6 };
static const int g_input_width[SKILL_INPUT_IMAGES] = { 31, 31, 31, 31, 18 };

typedef struct {
    int image;
    int pos_x;
    int pos_y;
} input_draw;

static Sprite g_input_sprites[SKILL_INPUT_IMAGES];
static int g_input_loaded[SKILL_INPUT_IMAGES];
static int g_inputs_ready = 0;
static input_draw g_input_draws[STS_OFFER_MAX + 1];
static int g_input_draw_count = 0;

static void load_skill_input_images() {
    int wau;

    if (g_inputs_ready)
        return;
    g_inputs_ready = 1;
    for (wau = 0; wau < SKILL_INPUT_IMAGES; wau++) {
        char path[64];
        Sprite *sprite = &g_input_sprites[wau];

        format_text(path, "data/profile/deck2/022_SkillCard%03dCost.bmp", wau);
        g_input_loaded[wau] = sprite->texture.loadFromGame(path);
        if (!g_input_loaded[wau]) {
            slog("could not load %s", path);
            continue;
        }
        sprite->setSize({(unsigned)g_input_width[wau], SKILL_INPUT_H});
        sprite->rect.left = g_input_left[wau];
        sprite->rect.top = SKILL_INPUT_TOP;
        sprite->rect.width = g_input_width[wau];
        sprite->rect.height = SKILL_INPUT_H;
        sprite->tint = COLOR_GOLD;
    }
}

/* Queues a skill's input image for drawing. */
static void add_skill_input(int slot, int pos_x, int pos_y) {
    load_skill_input_images();
    if (slot >= 0 && slot < SKILL_INPUT_IMAGES && g_input_loaded[slot]
        && g_input_draw_count < (int)(sizeof g_input_draws / sizeof g_input_draws[0])) {
        input_draw *draw = &g_input_draws[g_input_draw_count++];
        draw->image = slot;
        draw->pos_x = pos_x;
        draw->pos_y = pos_y;
    }
}

/* Copies up to cols bytes of s into out, never splitting a two-byte Shift-JIS character.
 * With at_spaces set, a line that does not reach the end of s breaks at its last space.
 * Returns how many bytes of s were used. */
static size_t take_line(const char *text, int cols, int at_spaces, char *out) {
    size_t length = 0;
    size_t space = 0;
    size_t len;

    while (text[length] && length < (size_t)cols) {
        size_t step = IsDBCSLeadByteEx(932, (BYTE)text[length]) && text[length + 1] ? 2 : 1;
        if (length + step > (size_t)cols)
            break;
        if (text[length] == ' ')
            space = length;
        length += step;
    }
    if (at_spaces && text[length] && text[length] != ' ' && space > 0)
        length = space;
    memcpy(out, text, length);
    len = length;
    while (len > 0 && out[len - 1] == ' ')
        len--;
    out[len] = 0;
    return length;
}

/* The game stores card descriptions in rows of a fixed number of bytes, padded with spaces where a
 * sentence ends early: 36 in the English translation, 30 (15 full-width characters) in Japanese.
 * Splitting at the same width puts each sentence where the game's deck editor shows it. */
int description_row_bytes() {
    return game_is_japanese() ? 30 : 36;
}

void add_wrapped(const char *text, SokuLib::SWRFont &font, int pos_x, int pos_y, int width, int line_h, int cols,
                 int at_spaces, int max_lines, unsigned color) {
    char line[DESC_SIZE];
    int row;

    if (!text)
        return;
    for (row = 0; row < max_lines && *text; row++) {
        text += take_line(text, cols, at_spaces, line);
        while (at_spaces && *text == ' ')
            text++;
        add_label(line, font, pos_x, pos_y + row * line_h, width, line_h + 4, color);
    }
}

int count_wrapped_lines(const char *text, int cols, int at_spaces) {
    char line[DESC_SIZE];
    int lines = 0;

    while (*text) {
        size_t used = take_line(text, cols, at_spaces, line);

        if (used == 0)
            break;
        text += used;
        while (at_spaces && *text == ' ')
            text++;
        lines++;
    }
    return lines;
}

int add_help(const char *text, int pos_y, int max_lines, unsigned color) {
    int at_spaces = !game_is_japanese();
    int lines;

    if (!text || !*text || max_lines <= 0)
        return pos_y;
    lines = count_wrapped_lines(text, HELP_COLUMNS, at_spaces);
    if (lines > max_lines)
        lines = max_lines;
    add_wrapped(text, g_font_small, 28, pos_y, 590, 17, HELP_COLUMNS, at_spaces, lines, color);
    return pos_y + lines * 17;
}

/* A card's image. The character is whose card it is: the same ID is a different card for each. */
int load_card_sprite(Sprite *sprite, int character, uint16_t id, int pos_x, int pos_y, unsigned scale) {
    char path[128];
    SokuLib::Vector2u size;

    if (id < 100)
        format_text(path, "data/card/common/card%03u.bmp", (unsigned)id);
    else
        format_text(path, "data/card/%.64s/card%03u.bmp", SokuLib::getCharName((unsigned)character), (unsigned)id);
    if (!sprite->texture.loadFromGame(path))
        return 0;
    size = sprite->texture.getSize();
    sprite->setSize({size.x * scale, size.y * scale});
    sprite->rect.left = 0;
    sprite->rect.top = 0;
    sprite->rect.width = (int)size.x;
    sprite->rect.height = (int)size.y;
    sprite->setPosition({pos_x, pos_y});
    return 1;
}

/* The card's type line. Skills also show their input and button, as the game's deck screen does. */
void add_card_kind(const sts_card *card, int character, int pos_x, int pos_y, int width) {
    char text[48];
    char skill[STS_SKILL_LABEL_SIZE];

    switch (card->type) {
    case STS_CARD_SYSTEM:
        format_text(text, "System, Cost %d", card->cost_or_slot);
        break;
    case STS_CARD_SPELL:
        format_text(text, "Spell, Cost %d", card->cost_or_slot);
        break;
    case STS_CARD_SKILL:
        if (sts_skill_label(&g_db, character, card->id, skill)) {
            int start = pos_x;
            int before = g_label_count;
            int number_w = 0;
            int slot = card->cost_or_slot;

            /* "Skill, a" and "214" are separate so the arrows can centre over the digits. */
            format_text(text, "Skill, %c", skill[0]);
            add_label(text, g_font_small, pos_x, pos_y, width, 20, COLOR_GOLD);
            if (g_label_count > before)
                pos_x += (int)g_labels[before].getSize().x;
            before = g_label_count;
            add_label(skill + 1, g_font_small, pos_x, pos_y, 40, 20, COLOR_GOLD);
            if (g_label_count > before)
                number_w = (int)g_labels[before].getSize().x;
            if (slot < SKILL_INPUT_IMAGES) {
                int arrows_x = pos_x + (number_w - g_input_width[slot]) / 2;
                add_skill_input(slot, arrows_x > start ? arrows_x : start, pos_y - SKILL_INPUT_H);
            }
            return;
        }
        format_text(text, "Skill");
        break;
    default:
        text[0] = 0;
        break;
    }
    add_label(text, g_font_small, pos_x, pos_y, width, 20, COLOR_GOLD);
}

void add_card_details(int character, uint16_t id, int pos_y) {
    const card_text *entry = find_text(id);
    const sts_card *card = sts_card_db_find(&g_db, character, id);

    /* A skill's arrows sit above its type line, so they need room under the name. Every type gets
     * that room, so the type line and description sit at the same height for any card. Six rows of
     * description still end above the status line at y 396. */
    int kind_y = pos_y + 46;

    add_label(entry ? entry->name : "?", g_font_big, 24, pos_y, 592, 28, COLOR_WHITE);
    if (card)
        add_card_kind(card, character, 24, kind_y, 592);
    if (entry)
        add_wrapped(entry->desc, g_font_small, 24, kind_y + 20, 592, 17, description_row_bytes(), 0, 6,
                    COLOR_WHITE);
}

static void rebuild() {
    ensure_fonts();
    g_label_count = 0;
    g_input_draw_count = 0;

    switch (g_state) {
    case ST_CHOOSE: choose_rebuild(); break;
    case ST_DRAFT:
    case ST_DECK:
    case ST_REWARD:
    case ST_REWARD_TYPE:
    case ST_REWARD_REMOVE:
    case ST_REWARD_CONFIRM:
    case ST_ROULETTE:
    case ST_SWEEP:
        run_rebuild();
        break;
    case ST_RULES:
    case ST_RULES_RESTORE:
        rules_rebuild();
        break;
    case ST_SET_OVER:      set_rebuild(); break;
    case ST_SCORE:         score_rebuild(); break;
    case ST_SETTINGS:
    case ST_SETTINGS_CONFIRM:
        settings_rebuild();
        break;
    case ST_GALLERY_KINDS:
    case ST_GALLERY_CHARACTERS:
    case ST_GALLERY_CARDS:
        gallery_rebuild();
        break;
    case ST_OPPONENT:
    case ST_WATCH:
        changes_rebuild();
        break;
    case ST_CLOSED:        break;
    }
    /* The clocks, under the match number or the card count. */
    {
        char text[64];
        int seconds = reward_seconds_left();

        if (seconds >= 0) {
            format_text(text, tr("Time left: %d"), seconds);
            add_label(text, g_font_small, 500, 40, 130, 20, seconds <= 10 ? COLOR_RED : COLOR_GOLD);
        } else if ((seconds = opponent_seconds_left()) >= 0) {
            format_text(text, tr("Closes in %d"), seconds);
            add_label(text, g_font_small, 500, 40, 130, 20, COLOR_GREY);
        } else if ((seconds = deck_seconds_left()) >= 0) {
            format_text(text, g_run.phase == STS_PHASE_REWARD ? tr("Next offer in %d") : tr("Closes in %d"), seconds);
            add_label(text, g_font_small, 500, 40, 130, 20, COLOR_GREY);
        }
    }
    /* The settings screen draws its own errors, which can be long. */
    if (g_state != ST_SETTINGS && g_state != ST_SETTINGS_CONFIRM)
        add_label(g_error, g_font_small, 20, 416, 600, 20, COLOR_RED);
    g_dirty = 0;
}

void draw_box(int pos_x, int pos_y, int width, int height, unsigned fill, unsigned border) {
    g_box.setPosition({pos_x, pos_y});
    g_box.setSize({(unsigned)width, (unsigned)height});
    g_box.setFillColor(fill);
    g_box.setBorderColor(border);
    g_box.draw();
}

/* A box with an outline twice as thick: the selected one, where the outline's colour tells the rarity
 * rather than the cursor. */
void draw_thick_box(int pos_x, int pos_y, int width, int height, unsigned fill, unsigned border) {
    draw_box(pos_x, pos_y, width, height, fill, border);
    draw_box(pos_x + 1, pos_y + 1, width - 2, height - 2, 0, border);
}

unsigned rarity_border(int rarity) {
    static const unsigned borders[STS_RARITY_STARTER + 1] = {
        0xFFD0D0D0u,   /* common: light grey */
        0xFF30D8FFu,   /* uncommon: cyan */
        0xFFFFC830u,   /* rare: bright gold, deeper than the cursor's pale yellow */
        0xFF909090u    /* starter: mid grey, plainer than common */
    };

    return rarity >= 0 && rarity <= STS_RARITY_STARTER ? borders[rarity] : borders[STS_RARITY_COMMON];
}

/* Behind every screen: the game's deck editor background (the dark gears of character select), the
 * run character's portrait faded into it, and a shade over both so text stays easy to read. Without
 * them, the screens would show the title menu through their text, or plain black after a match. */
#define BACKGROUND_PATH "data/scene/select/bg.bmp"
#define PORTRAIT_TINT 0x48FFFFFFu      /* the portrait at about a quarter strength, a backdrop */
#define BACKGROUND_SHADE 0x60000000u

static Sprite g_background;
static Sprite g_portrait;
static int g_background_loaded = -1;   /* -1 not tried yet, then 0 or 1 */
static int g_portrait_character = -1;
static int g_has_portrait = 0;

static int load_full_screen(Sprite *sprite, const char *path) {
    SokuLib::Vector2u size;

    if (!sprite->texture.loadFromGame(path))
        return 0;
    size = sprite->texture.getSize();
    sprite->setSize({SCREEN_W, SCREEN_H});
    sprite->rect.left = 0;
    sprite->rect.top = 0;
    sprite->rect.width = (int)size.x;
    sprite->rect.height = (int)size.y;
    sprite->setPosition({0, 0});
    return 1;
}

static void draw_background(int opaque) {
    if (g_background_loaded < 0) {
        g_background_loaded = load_full_screen(&g_background, BACKGROUND_PATH);
        if (!g_background_loaded)
            slog("could not load %s, using a plain background", BACKGROUND_PATH);
    }
    if (!g_background_loaded) {
        draw_box(0, 0, SCREEN_W, SCREEN_H, opaque ? 0xFF000000u : 0xE0000000u, opaque ? 0xFF000000u : 0xE0000000u);
        return;
    }
    g_background.draw();

    /* The character menu and the settings are not about one character, so they have no portrait,
     * and nor does most of the gallery: only a character's own cards. */
    if (g_state != ST_CHOOSE && g_state != ST_SETTINGS && g_state != ST_SETTINGS_CONFIRM
        && g_state != ST_GALLERY_KINDS && g_state != ST_GALLERY_CHARACTERS
        && (g_state != ST_GALLERY_CARDS || gallery_character() >= 0) && g_state != ST_OPPONENT
        && g_state != ST_WATCH) {
        int character = g_state == ST_GALLERY_CARDS ? gallery_character() : g_run.character;

        if (g_portrait_character != character) {
            char path[96];

            format_text(path, "data/stand/%.64s.bmp", SokuLib::getCharName((unsigned)character));
            g_has_portrait = load_full_screen(&g_portrait, path);
            g_portrait.tint = PORTRAIT_TINT;
            g_portrait_character = character;
        }
        if (g_has_portrait)
            g_portrait.draw();
    }
    draw_box(0, 0, SCREEN_W, SCREEN_H, BACKGROUND_SHADE, BACKGROUND_SHADE);
}

/* The game's card images have an empty edge: measured in game, 1 pixel on the left, 2 on the right, 1
 * at the bottom and none at the top. */
#define CARD_ART_EDGE_LEFT 1
#define CARD_ART_EDGE_RIGHT 2
#define CARD_ART_EDGE_BOTTOM 1
#define CARD_BOX_MARGIN 3

void draw_box_around(Sprite *sprite, int has_art, int pos_x, int pos_y, unsigned fill, unsigned border, int thick) {
    int width = DECK_PITCH_X - 8 - 2 * CARD_BOX_MARGIN;
    int height = DECK_PITCH_Y - 8 - 2 * CARD_BOX_MARGIN;

    if (has_art) {
        SokuLib::Vector2u size = sprite->getSize();

        pos_x += CARD_ART_EDGE_LEFT;
        width = (int)size.x - CARD_ART_EDGE_LEFT - CARD_ART_EDGE_RIGHT;
        height = (int)size.y - CARD_ART_EDGE_BOTTOM;
    }
    pos_x -= CARD_BOX_MARGIN;
    pos_y -= CARD_BOX_MARGIN;
    width += 2 * CARD_BOX_MARGIN;
    height += 2 * CARD_BOX_MARGIN;
    if (thick)
        draw_thick_box(pos_x, pos_y, width, height, fill, border);
    else
        draw_box(pos_x, pos_y, width, height, fill, border);
}

void draw_cursor_box(int pos_x, int pos_y, int width, int height) {
    draw_box(pos_x, pos_y, width, height, CURSOR_FILL, CURSOR_BORDER);
}

void draw_scrollbar(int pos_y, int height, int shown, int total, int top) {
    if (total <= 0 || total <= shown)
        return;
    draw_box(SCROLLBAR_X, pos_y, 4, height, SCROLL_TRACK, SCROLL_TRACK);
    draw_box(SCROLLBAR_X, pos_y + height * top / total, 4, height * shown / total, SCROLL_THUMB, SCROLL_THUMB);
}

/* What each screen draws under its text: the cursor, card images, and scrollbars. */
static void draw_screen_parts() {
    switch (g_state) {
    case ST_CHOOSE:
        choose_draw();
        break;
    case ST_GALLERY_KINDS:
    case ST_GALLERY_CHARACTERS:
    case ST_GALLERY_CARDS:
        gallery_draw();
        break;
    case ST_SETTINGS:
    case ST_SETTINGS_CONFIRM:
        settings_draw();
        break;
    case ST_RULES:
    case ST_RULES_RESTORE:
        rules_draw();
        break;
    case ST_SET_OVER:
        set_draw();
        break;
    case ST_SCORE:
        score_draw();
        break;
    case ST_DRAFT:
    case ST_DECK:
    case ST_REWARD:
    case ST_REWARD_TYPE:
    case ST_REWARD_REMOVE:
    case ST_REWARD_CONFIRM:
    case ST_ROULETTE:
    case ST_SWEEP:
        run_draw();
        break;
    case ST_OPPONENT:
    case ST_WATCH:
        changes_draw();
        break;
    case ST_CLOSED:
        break;
    }
}

void screen_render(int opaque) {
    int wau;

    if (g_dirty)
        rebuild();
    draw_background(opaque);
    draw_screen_parts();
    for (wau = 0; wau < g_label_count; wau++)
        g_labels[wau].draw();
    for (wau = 0; wau < g_input_draw_count; wau++) {
        Sprite *sprite = &g_input_sprites[g_input_draws[wau].image];

        sprite->setPosition({g_input_draws[wau].pos_x, g_input_draws[wau].pos_y});
        sprite->draw();
    }
}

/* One warning line, made the first time it is needed. */
typedef struct {
    Sprite line;
    int made;
    SokuLib::Vector2i size;
} warning_line;

static void draw_warning(warning_line *warning, const char *text, int bottom) {
    if (!warning->made) {
        warning->made = 1;
        if (!warning->line.texture.createFromText(text, g_font_small, {600, 20}, &warning->size)) {
            warning->size.x = 0;
            return;
        }
        warning->line.setSize(warning->size.to<unsigned>());
        warning->line.rect.left = 0;
        warning->line.rect.top = 0;
        warning->line.rect.width = warning->size.x;
        warning->line.rect.height = warning->size.y;
        warning->line.tint = COLOR_RED;
    }
    if (warning->size.x <= 0)
        return;
    draw_box(16 - 8, bottom - warning->size.y - 6, warning->size.x + 16, warning->size.y + 6, 0xC0000000u, COLOR_RED);
    warning->line.setPosition({16, bottom - warning->size.y - 3});
    warning->line.draw();
}

void screen_render_peer_warnings() {
    static warning_line version;
    static warning_line rules;
    static warning_line seed;
    /* Bottom left, just above the game's key prompts (which start at about y 460): the top of the
     * screen holds the scene's title. Kept short to end before OnlinePractice's label (from x 258).
     * Only what differs shows, one line above another. A different version always shows; rules and
     * seed only with [netplay] rule_warnings. */
    int bottom = 456;

    if (peers_opponent_version_differs()) {
        draw_warning(&version, tr("StS: Opponent's version differs."), bottom);
        bottom -= 26;
    }
    if (!g_settings.rule_warnings)
        return;
    if (peers_opponent_rules_differ()) {
        draw_warning(&rules, tr("StS: Opponent's rules differ."), bottom);
        bottom -= 26;
    }
    if (peers_opponent_seed_differs())
        draw_warning(&seed, tr("StS: Opponent's seed differs."), bottom);
}

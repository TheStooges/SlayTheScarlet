#include <string.h>
#include "pf.h"
#include "sounds.h"
#include "util.h"

/* The game's folder for each character, in character order (data/se/<folder>/). */
static const char *const g_folders[STS_NUM_CHARACTERS] = {
    "reimu", "marisa", "sakuya", "alice", "patchouli", "youmu", "remilia", "yuyuko", "yukari", "suika",
    "udonge", "aya", "komachi", "iku", "tenshi", "sanae", "chirno", "meirin", "utsuho", "suwako"
};

const char *sts_sound_folder_name(int folder) {
    if (folder == STS_SOUND_COMMON)
        return "common";
    if (folder >= 0 && folder < STS_NUM_CHARACTERS)
        return g_folders[folder];
    return NULL;
}

static int folder_of(const char *text, size_t length, int *out) {
    if (length == 6 && memcmp(text, "common", 6) == 0) {
        *out = STS_SOUND_COMMON;
        return 1;
    }
    for (int wau = 0; wau < STS_NUM_CHARACTERS; wau++) {
        if (strlen(g_folders[wau]) == length && memcmp(text, g_folders[wau], length) == 0) {
            *out = wau;
            return 1;
        }
    }
    return 0;
}

static int owner_of(const char *text, int *out) {
    if (strcmp(text, "system") == 0) {
        *out = STS_SOUND_SYSTEM;
        return 1;
    }
    for (int wau = 0; wau < STS_NUM_CHARACTERS; wau++) {
        if (strcmp(text, sts_character_name(wau)) == 0) {
            *out = wau;
            return 1;
        }
    }
    return 0;
}

/* One play, "folder/number@frame", from text up to end. */
static int parse_play(const char *text, const char *end, sts_sound_play *out) {
    const char *slash = memchr(text, '/', (size_t)(end - text));
    const char *at = slash ? memchr(slash, '@', (size_t)(end - slash)) : NULL;
    int folder;
    int number;
    int frame;

    if (!slash || !at || !folder_of(text, (size_t)(slash - text), &folder)
        || !sts_parse_digits(slash + 1, at, 999, &number) || !sts_parse_digits(at + 1, end, 65535, &frame))
        return 0;
    out->folder = (int8_t)folder;
    out->number = (uint16_t)number;
    out->frame = (uint16_t)frame;
    return 1;
}

/* A '>' starts the row's next outcome, once the one before it has a sound. */
static sts_sounds_status next_outcome(sts_sound_row *row, const sts_sound_table *table) {
    if (row->count[row->outcomes - 1] == 0)
        return STS_SOUNDS_BAD_LINE;
    if (row->outcomes >= STS_SOUNDS_MAX_OUTCOMES)
        return STS_SOUNDS_OVERFLOW;
    row->first[row->outcomes] = (uint16_t)table->play_count;
    row->outcomes++;
    return STS_SOUNDS_OK;
}

/* A row's sounds: plays apart by spaces, its outcomes apart by '>'. Each outcome needs a sound. */
static sts_sounds_status parse_plays(const char *text, sts_sound_row *row, sts_sound_table *table) {
    const char *end = text + strlen(text);

    while (text < end) {
        while (text < end && *text == ' ')
            text++;
        if (text >= end)
            break;
        if (*text == '>') {
            sts_sounds_status status = next_outcome(row, table);
            if (status != STS_SOUNDS_OK)
                return status;
            text++;
            continue;
        }
        const char *play_end = text;
        while (play_end < end && *play_end != ' ' && *play_end != '>')
            play_end++;
        if (table->play_count >= STS_SOUNDS_MAX_PLAYS)
            return STS_SOUNDS_OVERFLOW;
        if (!parse_play(text, play_end, &table->plays[table->play_count]))
            return STS_SOUNDS_BAD_LINE;
        table->play_count++;
        row->count[row->outcomes - 1]++;
        text = play_end;
    }
    return row->count[row->outcomes - 1] == 0 ? STS_SOUNDS_BAD_LINE : STS_SOUNDS_OK;
}

static sts_sounds_status parse_line(char *line, sts_sound_table *table) {
    char *first_comma = strchr(line, ',');
    const char *second_comma = first_comma ? strchr(first_comma + 1, ',') : NULL;
    int owner;
    int id;

    if (!second_comma || strchr(second_comma + 1, ','))
        return STS_SOUNDS_BAD_LINE;
    *first_comma = 0;
    if (!owner_of(line, &owner) || !sts_parse_digits(first_comma + 1, second_comma, 65535, &id))
        return STS_SOUNDS_BAD_LINE;
    if (sts_sounds_find(table, owner, (uint16_t)id))
        return STS_SOUNDS_DUPLICATE;
    if (table->row_count >= STS_SOUNDS_MAX_ROWS)
        return STS_SOUNDS_OVERFLOW;
    sts_sound_row *row = &table->rows[table->row_count];
    memset(row, 0, sizeof *row);
    row->owner = (int8_t)owner;
    row->id = (uint16_t)id;
    row->outcomes = 1;
    row->first[0] = (uint16_t)table->play_count;

    sts_sounds_status status = parse_plays(second_comma + 1, row, table);
    if (status != STS_SOUNDS_OK)
        return status;
    table->row_count++;
    return STS_SOUNDS_OK;
}

sts_sounds_status sts_sounds_parse(const char *text, size_t len, sts_sound_table *out, int *err_line) {
    static char line[STS_SOUNDS_MAX_LINE];
    size_t pos = 0;
    int line_no = 0;

    memset(out, 0, sizeof *out);
    if (err_line)
        *err_line = 0;
    while (pos < len) {
        size_t length;
        size_t start = sts_next_line(text, len, &pos, &length);
        sts_sounds_status status;

        line_no++;
        if (sts_csv_line_skipped(text + start, length))
            continue;
        if (length >= STS_SOUNDS_MAX_LINE)
            status = STS_SOUNDS_OVERFLOW;
        else {
            memcpy(line, text + start, length);
            line[length] = 0;
            status = parse_line(line, out);
        }
        if (status != STS_SOUNDS_OK) {
            if (err_line)
                *err_line = line_no;
            return status;
        }
    }
    return STS_SOUNDS_OK;
}

const char *sts_sounds_status_str(sts_sounds_status status) {
    switch (status) {
    case STS_SOUNDS_OK:        return "ok";
    case STS_SOUNDS_BAD_LINE:  return "bad line";
    case STS_SOUNDS_DUPLICATE: return "the same card twice";
    case STS_SOUNDS_OVERFLOW:  return "too many sounds";
    }
    return "unknown";
}

const sts_sound_row *sts_sounds_find(const sts_sound_table *table, int owner, uint16_t id) {
    for (int wau = 0; wau < table->row_count; wau++)
        if (table->rows[wau].owner == owner && table->rows[wau].id == id)
            return &table->rows[wau];
    return NULL;
}

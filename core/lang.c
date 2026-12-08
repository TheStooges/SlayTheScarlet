#include <stdlib.h>
#include <string.h>
#include "lang.h"

/* Moves *cursor to the next % conversion and returns its length, such as 4 for "%.9s", or 0 at
 * the end of the text. "%%" is skipped, as it prints a percent sign rather than taking a value. */
static size_t next_conversion(const char **cursor) {
    const char *text = *cursor;

    for (;;) {
        text = strchr(text, '%');
        if (!text) {
            *cursor = NULL;
            return 0;
        }
        if (text[1] == '%') {
            text += 2;
            continue;
        }
        size_t length = 1;
        while (text[length] && strchr("-+ #0123456789.*hlLzjt", text[length]))
            length++;
        if (text[length])
            length++;   /* the conversion letter */
        *cursor = text;
        return length;
    }
}

int sts_lang_formats_match(const char *first, const char *second) {
    for (;;) {
        size_t first_length = next_conversion(&first);
        size_t second_length = next_conversion(&second);

        if (first_length != second_length)
            return 0;
        if (first_length == 0)
            return 1;
        if (memcmp(first, second, first_length) != 0)
            return 0;
        first += first_length;
        second += second_length;
    }
}

void sts_lang_free(sts_lang *lang) {
    free(lang->text);
    free(lang->from);
    free(lang->to);
    memset(lang, 0, sizeof *lang);
}

/* Returns the value if line is "<key>=value", else NULL. The key has no '='. */
static const char *value_of(const char *line, const char *key) {
    const char *equals = strchr(line, '=');
    size_t length = strlen(key);

    if (!equals || (size_t)(equals - line) != length || memcmp(line, key, length) != 0)
        return NULL;
    return equals + 1;
}

/* Copies the text into the table, with room for one pair of lines per line. Returns 0 if memory runs
 * out, with nothing kept. */
static int copy_text(sts_lang *lang, const char *text, size_t len) {
    size_t lines = 1;

    for (size_t wau = 0; wau < len; wau++)
        lines += text[wau] == '\n';
    lang->text = malloc(len + 1);
    lang->from = malloc(lines * sizeof *lang->from);
    lang->to = malloc(lines * sizeof *lang->to);
    if (!lang->text || !lang->from || !lang->to) {
        sts_lang_free(lang);
        return 0;
    }
    memcpy(lang->text, text, len);
    lang->text[len] = 0;
    return 1;
}

/* Cuts the line at *pos out of the copied text, without its line ending, and moves *pos past it. */
static char *cut_line(char *text, size_t len, size_t *pos) {
    char *line = text + *pos;
    char *end = strchr(line, '\n');

    if (end)
        *end = 0;
    *pos = end ? (size_t)(end - text) + 1 : len + 1;
    size_t length = strlen(line);
    if (length > 0 && line[length - 1] == '\r')
        line[length - 1] = 0;
    return line;
}

/* Reads one line. An English line waits in *pending until its translation comes. */
static sts_lang_status read_line(sts_lang *lang, const char *line, const char *code, const char **pending) {
    if (*line == 0 || *line == '#')
        return STS_LANG_OK;
    const char *english = value_of(line, "en");
    if (english) {
        if (*pending)
            return STS_LANG_UNPAIRED;
        *pending = english;
        return STS_LANG_OK;
    }
    const char *translation = value_of(line, code);
    if (!translation)
        return STS_LANG_BAD_LINE;
    if (!*pending)
        return STS_LANG_UNPAIRED;
    if (!sts_lang_formats_match(*pending, translation))
        return STS_LANG_BAD_FORMAT;
    if (sts_lang_find(lang, *pending))
        return STS_LANG_DUPLICATE;
    lang->from[lang->count] = *pending;
    lang->to[lang->count] = translation;
    lang->count++;
    *pending = NULL;
    return STS_LANG_OK;
}

sts_lang_status sts_lang_parse(const char *text, size_t len, const char *code, sts_lang *out, int *err_line) {
    size_t pos = 0;
    const char *pending = NULL;
    int line_no = 0;
    sts_lang_status status = STS_LANG_OK;

    memset(out, 0, sizeof *out);
    if (err_line)
        *err_line = 0;
    if (!copy_text(out, text, len))
        return STS_LANG_NO_MEMORY;

    /* A UTF-8 byte order mark, as some editors write, is not part of the first line. */
    if (len >= 3 && memcmp(out->text, "\xEF\xBB\xBF", 3) == 0)
        pos = 3;

    while (pos <= len && status == STS_LANG_OK) {
        line_no++;
        status = read_line(out, cut_line(out->text, len, &pos), code, &pending);
    }
    if (status == STS_LANG_OK && pending) {
        status = STS_LANG_UNPAIRED;
        line_no++;
    }
    if (status != STS_LANG_OK) {
        if (err_line)
            *err_line = line_no;
        sts_lang_free(out);   /* leaves *out empty, as the header promises */
    }
    return status;
}

const char *sts_lang_find(const sts_lang *lang, const char *english) {
    for (int wau = 0; wau < lang->count; wau++)
        if (strcmp(lang->from[wau], english) == 0)
            return lang->to[wau];
    return NULL;
}

const char *sts_lang_status_str(sts_lang_status status) {
    switch (status) {
    case STS_LANG_OK:         return "ok";
    case STS_LANG_BAD_LINE:   return "bad line";
    case STS_LANG_UNPAIRED:   return "a line without its pair";
    case STS_LANG_BAD_FORMAT: return "the translation's blanks (%d, %s) differ from the English";
    case STS_LANG_DUPLICATE:  return "the same English line twice";
    case STS_LANG_NO_MEMORY:  return "out of memory";
    }
    return "unknown";
}

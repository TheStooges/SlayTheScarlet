#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "util.h"

int sts_parse_digits(const char *text, const char *end, int max, int *out) {
    int value = 0;

    if (text >= end)
        return 0;
    for (; text < end; text++) {
        if (*text < '0' || *text > '9')
            return 0;
        value = value * 10 + (*text - '0');
        if (value > max)
            return 0;
    }
    *out = value;
    return 1;
}

size_t sts_next_line(const char *text, size_t len, size_t *pos, size_t *length) {
    size_t start = *pos;
    size_t end = *pos;

    while (end < len && text[end] != '\n')
        end++;
    *pos = end < len ? end + 1 : len;
    if (end > start && text[end - 1] == '\r')
        end--;
    *length = end - start;
    return start;
}

int sts_csv_line_skipped(const char *line, size_t length) {
    static const char header[] = "owner,";

    return length == 0 || (length >= sizeof header - 1 && memcmp(line, header, sizeof header - 1) == 0);
}

int sts_append(char *buf, size_t cap, size_t *offset, const char *format, ...) {
    va_list args;

    if (*offset >= cap)
        return 0;
    va_start(args, format);
    int written = vsnprintf(buf + *offset, cap - *offset, format, args);
    va_end(args);
    if (written < 0 || (size_t)written >= cap - *offset) {
        buf[*offset] = 0;
        return 0;
    }
    *offset += (size_t)written;
    return 1;
}

/* The size of an open file, leaving it at the start; -1 if it cannot be measured. */
static long file_size(FILE *file) {
    if (fseek(file, 0, SEEK_END) != 0)
        return -1;
    long size = ftell(file);
    if (size < 0)
        return -1;
    if (fseek(file, 0, SEEK_SET) != 0)
        return -1;
    return size;
}

char *sts_read_file(const char *path, size_t *len) {
    FILE *file = fopen(path, "rb");

    if (!file)
        return NULL;
    long size = file_size(file);
    if (size < 0) {
        fclose(file);
        return NULL;
    }
    char *buf = malloc((size_t)size + 1);
    if (!buf) {
        fclose(file);
        return NULL;
    }
    if (fread(buf, 1, (size_t)size, file) != (size_t)size) {
        free(buf);
        fclose(file);
        return NULL;
    }
    fclose(file);
    buf[size] = 0;
    *len = (size_t)size;
    return buf;
}

uint32_t sts_fnv1a(uint32_t hash, const void *data, size_t len) {
    const unsigned char *bytes = data;

    for (size_t wau = 0; wau < len; wau++) {
        hash ^= bytes[wau];
        hash *= 16777619u;
    }
    return hash;
}

#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include "util.h"

int sts_parse_digits(const char *text, const char *end, int max, int *out)
{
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

size_t sts_next_line(const char *text, size_t len, size_t *pos, size_t *length)
{
    size_t start = *pos, end = *pos;

    while (end < len && text[end] != '\n')
        end++;
    *pos = end < len ? end + 1 : len;
    if (end > start && text[end - 1] == '\r')
        end--;
    *length = end - start;
    return start;
}

int sts_append(char *buf, size_t cap, size_t *offset, const char *format, ...)
{
    va_list args;
    int written;

    if (*offset >= cap)
        return 0;
    va_start(args, format);
    written = vsnprintf(buf + *offset, cap - *offset, format, args);
    va_end(args);
    if (written < 0 || (size_t)written >= cap - *offset) {
        buf[*offset] = 0;
        return 0;
    }
    *offset += (size_t)written;
    return 1;
}

char *sts_read_file(const char *path, size_t *len)
{
    FILE *file = fopen(path, "rb");
    char *buf;
    long size;

    if (!file)
        return NULL;
    if (fseek(file, 0, SEEK_END) != 0 || (size = ftell(file)) < 0 || fseek(file, 0, SEEK_SET) != 0) {
        fclose(file);
        return NULL;
    }
    buf = (char *)malloc((size_t)size + 1);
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

uint32_t sts_fnv1a(uint32_t hash, const void *data, size_t len)
{
    const unsigned char *bytes = (const unsigned char *)data;
    size_t wau;

    for (wau = 0; wau < len; wau++) {
        hash ^= bytes[wau];
        hash *= 16777619u;
    }
    return hash;
}

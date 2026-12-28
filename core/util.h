/* Small helpers shared by the file formats in core/. */
#ifndef STS_UTIL_H
#define STS_UTIL_H

#include <stddef.h>
#include <stdint.h>

/* Reads a whole file. Returns a malloc'd, NUL-terminated buffer the caller must
 * free, and sets *len to the size without the terminator. NULL on any failure. */
char *sts_read_file(const char *path, size_t *len);

/* Digits only, from text up to end, at most max: atoi would accept "12x" and hide a damaged data
 * file. Returns 0 if the text is empty, has anything else, or is larger. */
int sts_parse_digits(const char *text, const char *end, int max, int *out);

/* The line of text that starts at *pos (of len bytes): returns where it starts, and sets *length to
 * its length without the newline or a carriage return before it. *pos moves past the newline. */
size_t sts_next_line(const char *text, size_t len, size_t *pos, size_t *length);

/* 1 if the data files' parsers skip this line (of length bytes): a blank line, or the CSV header row,
 * which starts with "owner,". The files take no comments, so that GitHub can show them as tables. */
int sts_csv_line_skipped(const char *line, size_t length);

/* Lets clang and GCC check a printf-style format against its arguments, as they do printf's. */
#if defined(__GNUC__) || defined(__clang__)
#define STS_PRINTF_FORMAT(format_index, first_argument) __attribute__((format(printf, format_index, first_argument)))
#else
#define STS_PRINTF_FORMAT(format_index, first_argument)
#endif

/* Appends formatted text at *offset of a buffer of cap bytes, for the save formats. Returns 0, adding
 * nothing, if it does not fit. */
int sts_append(char *buf, size_t cap, size_t *offset, const char *format, ...) STS_PRINTF_FORMAT(4, 5);

/* FNV-1a. Start from STS_FNV_START; chain calls to hash several pieces. */
#define STS_FNV_START 2166136261u
uint32_t sts_fnv1a(uint32_t hash, const void *data, size_t len);

#endif

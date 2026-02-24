#ifndef UTIL_H
#define UTIL_H

#include <stddef.h>
#include <stdint.h>
#include <time.h>

int util_strlcpy(char *dst, const char *src, size_t dst_size);
int util_parse_u32(const char *s, uint32_t *out);
int util_parse_date_yyyy_mm_dd(const char *s, time_t *out_midnight_local);
void util_format_time(time_t t, char *buf, size_t buf_sz);

int util_contains_case_insensitive(const char *haystack, const char *needle);

int util_escape(const char *in, char *out, size_t out_sz);
int util_unescape(const char *in, char *out, size_t out_sz);

#endif

#include "util.h"
#include <ctype.h>
#include <errno.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

int util_strlcpy(char *dst, const char *src, size_t dst_size) {
    if (!dst || !src || dst_size == 0) return -1;
    size_t n = strlen(src);
    if (n >= dst_size) {
        memcpy(dst, src, dst_size - 1);
        dst[dst_size - 1] = '\0';
        return 1;
    }
    memcpy(dst, src, n + 1);
    return 0;
}

int util_parse_u32(const char *s, uint32_t *out) {
    if (!s || !out) return -1;
    if (*s == '\0') return -1;
    for (const char *p = s; *p; p++) {
        if (!isdigit((unsigned char)*p)) return -1;
    }
    errno = 0;
    unsigned long v = strtoul(s, NULL, 10);
    if (errno != 0 || v > 0xFFFFFFFFul) return -1;
    *out = (uint32_t)v;
    return 0;
}

int util_parse_date_yyyy_mm_dd(const char *s, time_t *out_midnight_local) {
    if (!s || !out_midnight_local) return -1;
    int y = 0, m = 0, d = 0;
    if (sscanf(s, "%d-%d-%d", &y, &m, &d) != 3) return -1;
    if (y < 1970 || m < 1 || m > 12 || d < 1 || d > 31) return -1;

    struct tm t = {0};
    t.tm_year = y - 1900;
    t.tm_mon = m - 1;
    t.tm_mday = d;
    t.tm_hour = 0;
    t.tm_min = 0;
    t.tm_sec = 0;
    t.tm_isdst = -1;

    time_t res = mktime(&t);
    if (res == (time_t)-1) return -1;
    *out_midnight_local = res;
    return 0;
}

void util_format_time(time_t t, char *buf, size_t buf_sz) {
    if (!buf || buf_sz == 0) return;
    if (t == 0) {
        util_strlcpy(buf, "-", buf_sz);
        return;
    }
    struct tm tmv;
    localtime_r(&t, &tmv);
    strftime(buf, buf_sz, "%Y-%m-%d", &tmv);
}

static int ci_cmp(char a, char b) {
    return tolower((unsigned char)a) - tolower((unsigned char)b);
}

int util_contains_case_insensitive(const char *haystack, const char *needle) {
    if (!haystack || !needle) return 0;
    if (needle[0] == '\0') return 1;

    size_t hn = strlen(haystack);
    size_t nn = strlen(needle);
    if (nn > hn) return 0;

    for (size_t i = 0; i + nn <= hn; i++) {
        size_t j = 0;
        for (; j < nn; j++) {
            if (ci_cmp(haystack[i + j], needle[j]) != 0) break;
        }
        if (j == nn) return 1;
    }
    return 0;
}

int util_escape(const char *in, char *out, size_t out_sz) {
    if (!in || !out || out_sz == 0) return -1;
    size_t w = 0;
    for (size_t i = 0; in[i] != '\0'; i++) {
        char c = in[i];
        const char *rep = NULL;
        char tmp[3] = {0};
        if (c == '\\') rep = "\\\\";
        else if (c == '\t') rep = "\\t";
        else if (c == '\n') rep = "\\n";
        else {
            tmp[0] = c; tmp[1] = '\0';
            rep = tmp;
        }
        size_t rn = strlen(rep);
        if (w + rn + 1 > out_sz) return 1; // truncated
        memcpy(out + w, rep, rn);
        w += rn;
    }
    out[w] = '\0';
    return 0;
}

int util_unescape(const char *in, char *out, size_t out_sz) {
    if (!in || !out || out_sz == 0) return -1;
    size_t w = 0;
    for (size_t i = 0; in[i] != '\0'; i++) {
        char c = in[i];
        if (c == '\\') {
            char n = in[i + 1];
            if (n == '\0') break;
            char real = n;
            if (n == 't') real = '\t';
            else if (n == 'n') real = '\n';
            else if (n == '\\') real = '\\';
            else real = n; // unknown escape, keep
            if (w + 2 > out_sz) return 1;
            out[w++] = real;
            i++;
        } else {
            if (w + 2 > out_sz) return 1;
            out[w++] = c;
        }
    }
    out[w] = '\0';
    return 0;
}

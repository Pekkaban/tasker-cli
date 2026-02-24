#include "log.h"
#include <stdarg.h>
#include <time.h>

static log_level_t g_level = LOG_INFO;

void log_set_level(log_level_t level) { g_level = level; }
log_level_t log_get_level(void) { return g_level; }

static void vlog_print(log_level_t lvl, const char *tag, const char *fmt, va_list ap) {
    if (lvl > g_level) return;

    time_t now = time(NULL);
    struct tm tmv;
    localtime_r(&now, &tmv);

    char ts[32];
    strftime(ts, sizeof(ts), "%Y-%m-%d %H:%M:%S", &tmv);

    fprintf(stderr, "[%s] %s: ", ts, tag);
    vfprintf(stderr, fmt, ap);
    fprintf(stderr, "\n");
}

void log_error(const char *fmt, ...) {
    va_list ap; va_start(ap, fmt);
    vlog_print(LOG_ERROR, "ERROR", fmt, ap);
    va_end(ap);
}

void log_info(const char *fmt, ...) {
    va_list ap; va_start(ap, fmt);
    vlog_print(LOG_INFO, "INFO", fmt, ap);
    va_end(ap);
}

void log_debug(const char *fmt, ...) {
    va_list ap; va_start(ap, fmt);
    vlog_print(LOG_DEBUG, "DEBUG", fmt, ap);
    va_end(ap);
}


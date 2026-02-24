#ifndef LOG_H
#define LOG_H

#include <stdio.h>

typedef enum {
    LOG_ERROR = 0,
    LOG_INFO  = 1,
    LOG_DEBUG = 2
} log_level_t;

void log_set_level(log_level_t level);
log_level_t log_get_level(void);

void log_error(const char *fmt, ...);
void log_info(const char *fmt, ...);
void log_debug(const char *fmt, ...);

#endif


#ifndef TASK_H
#define TASK_H

#include <stdint.h>
#include <time.h>

#define TASK_TITLE_MAX 127

typedef enum {
    TASK_OPEN = 0,
    TASK_DONE = 1
} task_status_t;

typedef struct {
    uint32_t id;
    task_status_t status;
    time_t created_at;
    time_t due_at;
    char title[TASK_TITLE_MAX + 1];
} task_t;

#endif

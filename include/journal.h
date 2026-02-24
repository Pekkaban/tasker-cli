#ifndef JOURNAL_H
#define JOURNAL_H

#include "task.h"
#include <stdint.h>

int journal_append_add(const char *journal_path, uint32_t id);
int journal_append_done(const char *journal_path, uint32_t id, task_status_t prev);
int journal_append_rm(const char *journal_path, const task_t *deleted_task);

typedef enum {
    J_UNDO_NONE = 0,
    J_UNDO_ADD,
    J_UNDO_DONE,
    J_UNDO_RM
} undo_kind_t;

typedef struct {
    undo_kind_t kind;
    uint32_t id;
    task_status_t prev_status;
    task_t task;
} undo_action_t;

int journal_pop_last(const char *journal_path, undo_action_t *out);

#endif

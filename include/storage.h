#ifndef STORAGE_H
#define STORAGE_H

#include "task.h"
#include <stddef.h>
#include <stdint.h>

typedef struct {
    task_t *items;
    size_t count;
    size_t cap;
    uint32_t next_id;
} task_db_t;

void db_init(task_db_t *db);
void db_free(task_db_t *db);

int db_load(task_db_t *db, const char *path);
int db_save(const task_db_t *db, const char *path);

int db_add(task_db_t *db, const char *title, time_t due_at, uint32_t *out_id);
int db_mark_done(task_db_t *db, uint32_t id);
int db_set_status(task_db_t *db, uint32_t id, task_status_t status);
int db_remove(task_db_t *db, uint32_t id);

size_t db_count_open(const task_db_t *db);
size_t db_count_done(const task_db_t *db);

const task_t* db_find_const(const task_db_t *db, uint32_t id);
task_t* db_find(task_db_t *db, uint32_t id);

int db_get_task_copy(const task_db_t *db, uint32_t id, task_t *out);

#endif

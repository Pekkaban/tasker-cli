#include "storage.h"
#include "log.h"
#include "util.h"
#include <errno.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define DB_MAGIC "TSK1"
#define DB_VERSION 1

typedef struct __attribute__((packed)) {
    char magic[4];
    uint32_t version;
    uint32_t count;
    uint32_t next_id;
} db_header_t;

typedef struct __attribute__((packed)) {
    uint32_t id;
    uint32_t status;
    int64_t created_at;
    int64_t due_at;
    char title[TASK_TITLE_MAX + 1];
} db_record_t;

static int db_reserve(task_db_t *db, size_t want) {
    if (want <= db->cap) return 0;
    size_t new_cap = db->cap == 0 ? 16 : db->cap;
    while (new_cap < want) new_cap *= 2;
    task_t *p = (task_t*)realloc(db->items, new_cap * sizeof(task_t));
    if (!p) return -1;
    db->items = p;
    db->cap = new_cap;
    return 0;
}

void db_init(task_db_t *db) {
    if (!db) return;
    db->items = NULL;
    db->count = 0;
    db->cap = 0;
    db->next_id = 1;
}

void db_free(task_db_t *db) {
    if (!db) return;
    free(db->items);
    db_init(db);
}

static void db_sort_by_id(task_db_t *db) {
    if (!db || db->count < 2) return;
    for (size_t i = 0; i < db->count; i++) {
        for (size_t j = 0; j + 1 < db->count; j++) {
            if (db->items[j].id > db->items[j + 1].id) {
                task_t tmp = db->items[j];
                db->items[j] = db->items[j + 1];
                db->items[j + 1] = tmp;
            }
        }
    }
}

int db_load(task_db_t *db, const char *path) {
    if (!db || !path) return -1;

    FILE *f = fopen(path, "rb");
    if (!f) {
        if (errno == ENOENT) {
            log_debug("db_load: file not found, starting empty: %s", path);
            db_free(db);
            db_init(db);
            return 0;
        }
        log_error("db_load: cannot open %s: %s", path, strerror(errno));
        return -1;
    }

    db_header_t h;
    if (fread(&h, sizeof(h), 1, f) != 1) {
        fclose(f);
	db_free(db);
        db_init(db);
        return -1;
    }
    if (memcmp(h.magic, DB_MAGIC, 4) != 0 || h.version != DB_VERSION) {
        log_error("db_load: invalid magic/version");
        fclose(f);
        return -1;
    }

    db_free(db);
    db_init(db);

    db->next_id = h.next_id;
    if (db_reserve(db, h.count) != 0) {
        fclose(f);
        return -1;
    }

    for (uint32_t i = 0; i < h.count; i++) {
        db_record_t r;
        if (fread(&r, sizeof(r), 1, f) != 1) {
            log_error("db_load: bad record read");
            fclose(f);
            db_free(db);
            return -1;
        }
        task_t t;
        t.id = r.id;
        t.status = (r.status == 1) ? TASK_DONE : TASK_OPEN;
        t.created_at = (time_t)r.created_at;
        t.due_at = (time_t)r.due_at;
        t.title[0] = '\0';
        util_strlcpy(t.title, r.title, sizeof(t.title));

        db->items[db->count++] = t;
    }

    fclose(f);
    db_sort_by_id(db);
    return 0;
}

int db_save(const task_db_t *db, const char *path) {
    if (!db || !path) return -1;

    FILE *f = fopen(path, "wb");
    if (!f) {
        log_error("db_save: cannot open %s: %s", path, strerror(errno));
        return -1;
    }

    db_header_t h;
    memcpy(h.magic, DB_MAGIC, 4);
    h.version = DB_VERSION;
    h.count = (uint32_t)db->count;
    h.next_id = db->next_id;

    if (fwrite(&h, sizeof(h), 1, f) != 1) {
        log_error("db_save: header write failed");
        fclose(f);
        return -1;
    }

    for (size_t i = 0; i < db->count; i++) {
        const task_t *t = &db->items[i];
        db_record_t r;
        r.id = t->id;
        r.status = (t->status == TASK_DONE) ? 1u : 0u;
        r.created_at = (int64_t)t->created_at;
        r.due_at = (int64_t)t->due_at;
        memset(r.title, 0, sizeof(r.title));
        util_strlcpy(r.title, t->title, sizeof(r.title));

        if (fwrite(&r, sizeof(r), 1, f) != 1) {
            log_error("db_save: record write failed");
            fclose(f);
            return -1;
        }
    }

    fclose(f);
    return 0;
}

int db_add(task_db_t *db, const char *title, time_t due_at, uint32_t *out_id) {
    if (!db || !title || title[0] == '\0') return -1;
    if (db_reserve(db, db->count + 1) != 0) return -1;

    task_t t;
    t.id = db->next_id++;
    t.status = TASK_OPEN;
    t.created_at = time(NULL);
    t.due_at = due_at;
    t.title[0] = '\0';
    util_strlcpy(t.title, title, sizeof(t.title));

    db->items[db->count++] = t;
    db_sort_by_id(db);

    if (out_id) *out_id = t.id;
    return 0;
}

task_t* db_find(task_db_t *db, uint32_t id) {
    if (!db) return NULL;
    for (size_t i = 0; i < db->count; i++) {
        if (db->items[i].id == id) return &db->items[i];
    }
    return NULL;
}

const task_t* db_find_const(const task_db_t *db, uint32_t id) {
    if (!db) return NULL;
    for (size_t i = 0; i < db->count; i++) {
        if (db->items[i].id == id) return &db->items[i];
    }
    return NULL;
}


int db_get_task_copy(const task_db_t *db, uint32_t id, task_t *out) {
    if (!db || !out) return -1;
    const task_t *t = db_find_const(db, id);
    if (!t) return -1;
    *out = *t;
    return 0;
}

int db_mark_done(task_db_t *db, uint32_t id) {
    return db_set_status(db, id, TASK_DONE);
}

int db_set_status(task_db_t *db, uint32_t id, task_status_t status) {
    task_t *t = db_find(db, id);
    if (!t) return -1;
    t->status = status;
    return 0;
}

int db_remove(task_db_t *db, uint32_t id) {
    if (!db) return -1;
    for (size_t i = 0; i < db->count; i++) {
        if (db->items[i].id == id) {
            for (size_t j = i; j + 1 < db->count; j++) {
                db->items[j] = db->items[j + 1];
            }
            db->count--;
            return 0;
        }
    }
    return -1;
}

size_t db_count_open(const task_db_t *db) {
    size_t c = 0;
    if (!db) return 0;
    for (size_t i = 0; i < db->count; i++) if (db->items[i].status == TASK_OPEN) c++;
    return c;
}

size_t db_count_done(const task_db_t *db) {
    size_t c = 0;
    if (!db) return 0;
    for (size_t i = 0; i < db->count; i++) if (db->items[i].status == TASK_DONE) c++;
    return c;
}

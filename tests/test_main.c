#include "storage.h"
#include "util.h"
#include "journal.h"
#include "log.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

#define ASSERT_TRUE(x) do { if (!(x)) return 1; } while(0)
#define ASSERT_EQ_U32(a,b) do { if ((a)!=(b)) return 1; } while(0)
#define ASSERT_EQ_SZ(a,b) do { if ((a)!=(b)) return 1; } while(0)

static int make_tmpfile(char *out, size_t out_sz) {
    char tmpl[] = "/tmp/tasker_db_XXXXXX";
    int fd = mkstemp(tmpl);
    if (fd < 0) return -1;
    close(fd);
    if (strlen(tmpl) + 1 > out_sz) return -1;
    strcpy(out, tmpl);
    return 0;
}

static void jpath_from_db(const char *db, char *out, size_t out_sz) {
    snprintf(out, out_sz, "%s.journal", db);
}

static int test_add_and_counts(void) {
    task_db_t db; db_init(&db);
    ASSERT_EQ_SZ(db.count, 0);

    uint32_t id1=0,id2=0;
    ASSERT_TRUE(db_add(&db, "A", 0, &id1) == 0);
    ASSERT_TRUE(db_add(&db, "B", 0, &id2) == 0);
    ASSERT_TRUE(id2 == id1 + 1);

    ASSERT_EQ_SZ(db_count_open(&db), 2);
    ASSERT_EQ_SZ(db_count_done(&db), 0);

    db_free(&db);
    return 0;
}

static int test_mark_done_and_undo_journal(void) {
    char dbp[256];
    ASSERT_TRUE(make_tmpfile(dbp, sizeof(dbp)) == 0);
    char jp[300]; jpath_from_db(dbp, jp, sizeof(jp));

    unlink(jp);

    task_db_t db; db_init(&db);
    uint32_t id=0;
    ASSERT_TRUE(db_add(&db, "X", 0, &id) == 0);

    ASSERT_TRUE(journal_append_done(jp, id, TASK_OPEN) == 0);
    ASSERT_TRUE(db_set_status(&db, id, TASK_DONE) == 0);

    undo_action_t act;
    ASSERT_TRUE(journal_pop_last(jp, &act) == 0);
    ASSERT_TRUE(act.kind == J_UNDO_DONE);
    ASSERT_EQ_U32(act.id, id);
    ASSERT_TRUE(act.prev_status == TASK_OPEN);

    ASSERT_TRUE(db_set_status(&db, act.id, act.prev_status) == 0);
    ASSERT_TRUE(db_find_const(&db, id)->status == TASK_OPEN);

    db_free(&db);
    unlink(dbp);
    unlink(jp);
    return 0;
}

static int test_remove_and_undo_restore(void) {
    char dbp[256];
    ASSERT_TRUE(make_tmpfile(dbp, sizeof(dbp)) == 0);
    char jp[300]; jpath_from_db(dbp, jp, sizeof(jp));
    unlink(jp);

    task_db_t db; db_init(&db);
    uint32_t id=0;
    time_t due=0;
    ASSERT_TRUE(util_parse_date_yyyy_mm_dd("2026-03-01", &due) == 0);
    ASSERT_TRUE(db_add(&db, "ToDelete", due, &id) == 0);

    task_t copy;
    ASSERT_TRUE(db_get_task_copy(&db, id, &copy) == 0);

    ASSERT_TRUE(journal_append_rm(jp, &copy) == 0);
    ASSERT_TRUE(db_remove(&db, id) == 0);
    ASSERT_TRUE(db_find_const(&db, id) == NULL);

    undo_action_t act;
    ASSERT_TRUE(journal_pop_last(jp, &act) == 0);
    ASSERT_TRUE(act.kind == J_UNDO_RM);
    ASSERT_EQ_U32(act.task.id, id);

    db.items[db.count++] = act.task;
    if (act.task.id >= db.next_id) db.next_id = act.task.id + 1;

    ASSERT_TRUE(db_find_const(&db, id) != NULL);
    ASSERT_TRUE(strcmp(db_find_const(&db, id)->title, "ToDelete") == 0);

    db_free(&db);
    unlink(dbp);
    unlink(jp);
    return 0;
}

static int test_save_load_roundtrip(void) {
    char path[256];
    ASSERT_TRUE(make_tmpfile(path, sizeof(path)) == 0);

    task_db_t db; db_init(&db);
    uint32_t id1=0,id2=0;
    ASSERT_TRUE(db_add(&db, "Hello", 0, &id1) == 0);
    ASSERT_TRUE(db_add(&db, "World", 0, &id2) == 0);
    ASSERT_TRUE(db_mark_done(&db, id2) == 0);

    ASSERT_TRUE(db_save(&db, path) == 0);
    db_free(&db);

    task_db_t db2; db_init(&db2);
    ASSERT_TRUE(db_load(&db2, path) == 0);
    ASSERT_EQ_SZ(db2.count, 2);
    ASSERT_TRUE(db_find_const(&db2, id1) != NULL);
    ASSERT_TRUE(db_find_const(&db2, id2) != NULL);
    ASSERT_TRUE(db_find_const(&db2, id2)->status == TASK_DONE);

    db_free(&db2);
    unlink(path);
    return 0;
}

static int test_load_missing_file_is_ok(void) {
    task_db_t db; db_init(&db);
    ASSERT_TRUE(db_load(&db, "/tmp/this_file_should_not_exist_tasker_999.db") == 0);
    ASSERT_EQ_SZ(db.count, 0);
    db_free(&db);
    return 0;
}

static int test_parse_date(void) {
    time_t t = 0;
    ASSERT_TRUE(util_parse_date_yyyy_mm_dd("2026-02-24", &t) == 0);
    ASSERT_TRUE(t != 0);
    return 0;
}

static int test_parse_u32(void) {
    uint32_t v = 0;
    ASSERT_TRUE(util_parse_u32("123", &v) == 0);
    ASSERT_EQ_U32(v, 123);
    ASSERT_TRUE(util_parse_u32("12x", &v) != 0);
    return 0;
}

static int test_contains_ci(void) {
    ASSERT_TRUE(util_contains_case_insensitive("Hello World", "world") == 1);
    ASSERT_TRUE(util_contains_case_insensitive("Hello World", "zzz") == 0);
    return 0;
}

static int test_escape_roundtrip(void) {
    char esc[256], out[256];
    ASSERT_TRUE(util_escape("A\tB\nC\\D", esc, sizeof(esc)) == 0);
    ASSERT_TRUE(util_unescape(esc, out, sizeof(out)) == 0);
    ASSERT_TRUE(strcmp(out, "A\tB\nC\\D") == 0);
    return 0;
}

static int test_next_id_persists(void) {
    char path[256];
    ASSERT_TRUE(make_tmpfile(path, sizeof(path)) == 0);

    task_db_t db; db_init(&db);
    uint32_t id=0;
    ASSERT_TRUE(db_add(&db, "A", 0, &id) == 0);
    ASSERT_TRUE(db_save(&db, path) == 0);
    db_free(&db);

    task_db_t db2; db_init(&db2);
    ASSERT_TRUE(db_load(&db2, path) == 0);
    uint32_t id2=0;
    ASSERT_TRUE(db_add(&db2, "B", 0, &id2) == 0);
    ASSERT_TRUE(id2 == id + 1);

    db_free(&db2);
    unlink(path);
    return 0;
}

typedef struct {
    const char *name;
    int (*fn)(void);
} test_case_t;

int main(void) {
    log_set_level(LOG_ERROR);

test_case_t tests[] = {
        {"add_and_counts", test_add_and_counts},
        {"mark_done_and_undo_journal", test_mark_done_and_undo_journal},
        {"remove_and_undo_restore", test_remove_and_undo_restore},
        {"save_load_roundtrip", test_save_load_roundtrip},
        {"load_missing_file_is_ok", test_load_missing_file_is_ok},
        {"parse_date", test_parse_date},
        {"parse_u32", test_parse_u32},
        {"contains_ci", test_contains_ci},
        {"escape_roundtrip", test_escape_roundtrip},
        {"next_id_persists", test_next_id_persists},
    };

    int failed = 0;
    size_t n = sizeof(tests)/sizeof(tests[0]);

    for (size_t i = 0; i < n; i++) {
        int rc = tests[i].fn();
        if (rc != 0) {
            failed++;
            fprintf(stderr, "[FAIL] %s\n", tests[i].name);
        } else {
            fprintf(stderr, "[ OK ] %s\n", tests[i].name);
        }
    }

    if (failed) {
        fprintf(stderr, "\n%d/%zu tests failed\n", failed, n);
        return 1;
    }
    fprintf(stderr, "\nAll %zu tests passed\n", n);
    return 0;
}

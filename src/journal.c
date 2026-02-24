#include "journal.h"
#include "util.h"
#include "log.h"
#include <errno.h>
#include <stdio.h>
#include <string.h>
#include <stdlib.h>

static int append_line(const char *path, const char *line) {
    FILE *f = fopen(path, "a");
    if (!f) {
        log_error("journal: cannot open %s", path);
        return -1;
    }
    if (fprintf(f, "%s\n", line) < 0) {
        fclose(f);
        return -1;
    }
    fclose(f);
    return 0;
}

int journal_append_add(const char *journal_path, uint32_t id) {
    char buf[128];
    snprintf(buf, sizeof(buf), "ADD\t%u", id);
    return append_line(journal_path, buf);
}

int journal_append_done(const char *journal_path, uint32_t id, task_status_t prev) {
    char buf[128];
    snprintf(buf, sizeof(buf), "DONE\t%u\t%u", id, (unsigned)prev);
    return append_line(journal_path, buf);
}

int journal_append_rm(const char *journal_path, const task_t *deleted_task) {
    if (!deleted_task) return -1;
    char esc[512];
    if (util_escape(deleted_task->title, esc, sizeof(esc)) != 0) {
        log_error("journal: title too long to escape");
        return -1;
    }
    char buf[1024];
    snprintf(buf, sizeof(buf),
             "RM\t%u\t%u\t%lld\t%lld\t%s",
             deleted_task->id,
             (unsigned)deleted_task->status,
             (long long)deleted_task->created_at,
             (long long)deleted_task->due_at,
             esc);
    return append_line(journal_path, buf);
}

static int read_all_lines(const char *path, char ***out_lines, size_t *out_n) {
    *out_lines = NULL; *out_n = 0;
    FILE *f = fopen(path, "r");
    if (!f) {
        if (errno == ENOENT) return 0;
        return -1;
    }

    char **lines = NULL;
    size_t n = 0, cap = 0;

    char buf[1024];
    while (fgets(buf, sizeof(buf), f)) {
        size_t len = strlen(buf);
        while (len > 0 && (buf[len-1] == '\n' || buf[len-1] == '\r')) buf[--len] = '\0';

        if (cap == n) {
            size_t nc = cap == 0 ? 16 : cap * 2;
            char **p = (char**)realloc(lines, nc * sizeof(char*));
            if (!p) { fclose(f); return -1; }
            lines = p; cap = nc;
        }
        lines[n] = (char*)malloc(len + 1);
        if (!lines[n]) { fclose(f); return -1; }
        memcpy(lines[n], buf, len + 1);
        n++;
    }
    fclose(f);
    *out_lines = lines;
    *out_n = n;
    return 0;
}

static void free_lines(char **lines, size_t n) {
    if (!lines) return;
    for (size_t i = 0; i < n; i++) free(lines[i]);
    free(lines);
}

static int write_lines(const char *path, char **lines, size_t n) {
    if (n == 0) {
        FILE *f = fopen(path, "w");
        if (f) fclose(f);
        return 0;
    }
    FILE *f = fopen(path, "w");
    if (!f) return -1;
    for (size_t i = 0; i < n; i++) {
        if (fprintf(f, "%s\n", lines[i]) < 0) { fclose(f); return -1; }
    }
    fclose(f);
    return 0;
}

int journal_pop_last(const char *journal_path, undo_action_t *out) {
    if (!out) return -1;
    memset(out, 0, sizeof(*out));

    char **lines = NULL;
    size_t n = 0;
    if (read_all_lines(journal_path, &lines, &n) != 0) return -1;
    if (n == 0) { free_lines(lines, n); return 1; }

    char *last = lines[n - 1];

    if (strncmp(last, "ADD\t", 4) == 0) {
        out->kind = J_UNDO_ADD;
        if (util_parse_u32(last + 4, &out->id) != 0) { free_lines(lines, n); return -1; }
    } else if (strncmp(last, "DONE\t", 5) == 0) {
        out->kind = J_UNDO_DONE;
        char *p = last + 5;
        char *t1 = strchr(p, '\t');
        if (!t1) { free_lines(lines, n); return -1; }
        *t1 = '\0';
        if (util_parse_u32(p, &out->id) != 0) { free_lines(lines, n); return -1; }
        uint32_t prev = 0;
        if (util_parse_u32(t1 + 1, &prev) != 0) { free_lines(lines, n); return -1; }
        out->prev_status = (prev == 1) ? TASK_DONE : TASK_OPEN;
    } else if (strncmp(last, "RM\t", 3) == 0) {
        out->kind = J_UNDO_RM;
        char *p = last + 3;
        char *a = strchr(p, '\t'); if (!a) { free_lines(lines, n); return -1; } *a = '\0';
        char *b = strchr(a + 1, '\t'); if (!b) { free_lines(lines, n); return -1; } *b = '\0';
        char *c = strchr(b + 1, '\t'); if (!c) { free_lines(lines, n); return -1; } *c = '\0';
        char *d = strchr(c + 1, '\t'); if (!d) { free_lines(lines, n); return -1; } *d = '\0';

        uint32_t id=0, st=0;
        if (util_parse_u32(p, &id) != 0) { free_lines(lines, n); return -1; }
        if (util_parse_u32(a + 1, &st) != 0) { free_lines(lines, n); return -1; }
        long long created = atoll(b + 1);
        long long due = atoll(c + 1);

        char title[TASK_TITLE_MAX + 1];
        if (util_unescape(d + 1, title, sizeof(title)) != 0) { free_lines(lines, n); return -1; }

        out->id = id;
        out->task.id = id;
        out->task.status = (st == 1) ? TASK_DONE : TASK_OPEN;
        out->task.created_at = (time_t)created;
        out->task.due_at = (time_t)due;
        util_strlcpy(out->task.title, title, sizeof(out->task.title));
    } else {
        free_lines(lines, n);
        return -1;
    }

    free(lines[n - 1]);
    lines[n - 1] = NULL;
    int wr = write_lines(journal_path, lines, n - 1);
    free_lines(lines, n - 1);
    return wr == 0 ? 0 : -1;
}

#include "cli.h"
#include "journal.h"
#include "lock.h"
#include "log.h"
#include "storage.h"
#include "util.h"

#include <getopt.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static void print_help(void) {
    printf(
        "tasker — Task Tracker CLI (C11)\n"
        "\n"
        "Usage:\n"
        "  tasker [global opts] <command> [command opts]\n"
        "\n"
        "Global opts:\n"
        "  -f <file>   Path to DB file (default: tasks.db)\n"
        "  -v          Verbose (DEBUG)\n"
        "  -q          Quiet (ERROR only)\n"
        "  -h          Help\n"
        "\n"
        "Commands:\n"
        "  add    -t \"title\" [-d YYYY-MM-DD]\n"
        "  list   [--all|--open|--done] [--sort id|due] [--desc]\n"
        "  search -q \"substr\" [--all|--open|--done] [--sort id|due] [--desc]\n"
        "  done   <id>\n"
        "  rm     <id>\n"
        "  export -o <out.txt>\n"
        "  import -i <in.txt>\n"
        "  stats\n"
        "  undo\n"
        "\n"
    );
}

static void print_task(const task_t *t) {
    char created[32], due[32];
    util_format_time(t->created_at, created, sizeof(created));
    util_format_time(t->due_at, due, sizeof(due));

    printf("%-4u  %-4s  created:%s  due:%s  %s\n",
           t->id,
           (t->status == TASK_DONE ? "done" : "open"),
           created,
           due,
           t->title);
}

static const char* status_str(task_status_t s) {
    return (s == TASK_DONE) ? "done" : "open";
}

typedef enum { F_OPEN, F_DONE, F_ALL } filter_t;
typedef enum { S_ID, S_DUE } sort_t;

typedef struct {
    filter_t filter;
    sort_t sort;
    int desc;
    const char *query;
} view_opts_t;

static int parse_view_opts(int argc, char **argv, view_opts_t *o, int require_query) {
    memset(o, 0, sizeof(*o));
    o->filter = F_OPEN;
    o->sort = S_ID;
    o->desc = 0;
    o->query = NULL;

    static struct option long_opts[] = {
        {"open",  no_argument,       0, 'o'},
        {"done",  no_argument,       0, 'd'},
        {"all",   no_argument,       0, 'a'},
        {"sort",  required_argument, 0, 's'},
        {"desc",  no_argument,       0, 'r'},
        {"q",     required_argument, 0, 'q'},
        {0,0,0,0}
    };

    int opt, idx = 0;
    optind = 1;
    while ((opt = getopt_long(argc, argv, "", long_opts, &idx)) != -1) {
        switch (opt) {
            case 'o': o->filter = F_OPEN; break;
            case 'd': o->filter = F_DONE; break;
            case 'a': o->filter = F_ALL;  break;
            case 's':
                if (strcmp(optarg, "id") == 0) o->sort = S_ID;
                else if (strcmp(optarg, "due") == 0) o->sort = S_DUE;
                else return -1;
                break;
            case 'r': o->desc = 1; break;
            case 'q': o->query = optarg; break;
            default: return -1;
        }
    }

    if (require_query && (!o->query || o->query[0] == '\0')) return -1;
    return 0;
}

static int cmp_tasks_id_asc(const void *a, const void *b) {
    const task_t *x = *(const task_t**)a;
    const task_t *y = *(const task_t**)b;
    if (x->id < y->id) return -1;
    if (x->id > y->id) return 1;
    return 0;
}

static int cmp_tasks_due_asc(const void *a, const void *b) {
    const task_t *x = *(const task_t**)a;
    const task_t *y = *(const task_t**)b;

    time_t xd = x->due_at;
    time_t yd = y->due_at;

    if (xd == 0) xd = (time_t)0x7FFFFFFF;
    if (yd == 0) yd = (time_t)0x7FFFFFFF;

    if (xd < yd) return -1;
    if (xd > yd) return 1;

    if (x->id < y->id) return -1;
    if (x->id > y->id) return 1;
    return 0;
}

static void maybe_print_sorted(const task_db_t *db, const view_opts_t *o) {
    const task_t **arr = (const task_t**)calloc(db->count, sizeof(task_t*));
    if (!arr) return;

    size_t n = 0;
    for (size_t i = 0; i < db->count; i++) {
        const task_t *t = &db->items[i];

        if (o->filter == F_OPEN && t->status != TASK_OPEN) continue;
        if (o->filter == F_DONE && t->status != TASK_DONE) continue;
        if (o->query && !util_contains_case_insensitive(t->title, o->query)) continue;

        arr[n++] = t;
    }

    int (*cmp)(const void*, const void*) = (o->sort == S_DUE) ? cmp_tasks_due_asc : cmp_tasks_id_asc;
    qsort(arr, n, sizeof(task_t*), cmp);

    if (!o->desc) {
        for (size_t i = 0; i < n; i++) print_task(arr[i]);
    } else {
        for (size_t i = n; i > 0; i--) print_task(arr[i - 1]);
    }

    free(arr);
}

static void journal_path_from_db(const char *db_path, char *out, size_t out_sz) {
    snprintf(out, out_sz, "%s.journal", db_path);
}

static int cmd_add(int argc, char **argv, task_db_t *db, const char *db_path) {
    int opt;
    char title[256] = {0};
    time_t due_at = 0;

    optind = 1;
    while ((opt = getopt(argc, argv, "t:d:")) != -1) {
        switch (opt) {
            case 't': util_strlcpy(title, optarg, sizeof(title)); break;
            case 'd':
                if (util_parse_date_yyyy_mm_dd(optarg, &due_at) != 0) {
                    log_error("add: invalid date, expected YYYY-MM-DD");
                    return 2;
                }
                break;
            default:
                log_error("add: usage: add -t \"title\" [-d YYYY-MM-DD]");
                return 2;
        }
    }

    if (title[0] == '\0') {
        log_error("add: title required: add -t \"title\"");
        return 2;
    }

    uint32_t id = 0;
    if (db_add(db, title, due_at, &id) != 0) {
        log_error("add: failed");
        return 1;
    }

    // journal
    char jpath[512];
    journal_path_from_db(db_path, jpath, sizeof(jpath));
    if (journal_append_add(jpath, id) != 0) {
        log_error("add: cannot write journal");
        return 1;
    }

    if (db_save(db, db_path) != 0) {
        log_error("add: cannot save db");
        return 1;
    }

    printf("Added task #%u\n", id);
    return 0;
}

static int cmd_list(int argc, char **argv, const task_db_t *db) {
    view_opts_t o;
    if (parse_view_opts(argc, argv, &o, 0) != 0) {
        log_error("list: usage: list [--all|--open|--done] [--sort id|due] [--desc]");
        return 2;
    }
    maybe_print_sorted(db, &o);
    return 0;
}

static int cmd_search(int argc, char **argv, const task_db_t *db) {
    view_opts_t o;
    if (parse_view_opts(argc, argv, &o, 1) != 0) {
        log_error("search: usage: search -q \"substr\" [--all|--open|--done] [--sort id|due] [--desc]");
        return 2;
    }
    maybe_print_sorted(db, &o);
    return 0;
}

static int cmd_done(int argc, char **argv, task_db_t *db, const char *db_path) {
    if (argc < 2) {
        log_error("done: usage: done <id>");
        return 2;
    }
    uint32_t id;
    if (util_parse_u32(argv[1], &id) != 0) {
        log_error("done: invalid id");
        return 2;
    }

    const task_t *t = db_find_const(db, id);
    if (!t) {
        log_error("done: task not found");
        return 1;
    }
    task_status_t prev = t->status;

    if (db_mark_done(db, id) != 0) {
        log_error("done: failed");
        return 1;
    }

    char jpath[512];
    journal_path_from_db(db_path, jpath, sizeof(jpath));
    if (journal_append_done(jpath, id, prev) != 0) {
        log_error("done: cannot write journal");
        return 1;
    }

    if (db_save(db, db_path) != 0) {
        log_error("done: cannot save db");
        return 1;
    }
    printf("Task #%u marked done\n", id);
    return 0;
}

static int cmd_rm(int argc, char **argv, task_db_t *db, const char *db_path) {
    if (argc < 2) {
        log_error("rm: usage: rm <id>");
        return 2;
    }
    uint32_t id;
    if (util_parse_u32(argv[1], &id) != 0) {
        log_error("rm: invalid id");
        return 2;
    }

    task_t copy;
    if (db_get_task_copy(db, id, &copy) != 0) {
        log_error("rm: task not found");
        return 1;
    }

    if (db_remove(db, id) != 0) {
        log_error("rm: failed");
        return 1;
    }

    char jpath[512];
    journal_path_from_db(db_path, jpath, sizeof(jpath));
    if (journal_append_rm(jpath, &copy) != 0) {
        log_error("rm: cannot write journal");
        return 1;
    }

    if (db_save(db, db_path) != 0) {
        log_error("rm: cannot save db");
        return 1;
    }
    printf("Task #%u removed\n", id);
    return 0;
}

static int cmd_export(int argc, char **argv, const task_db_t *db) {
    int opt;
    char out[256] = {0};

    optind = 1;
    while ((opt = getopt(argc, argv, "o:")) != -1) {
        switch (opt) {
            case 'o': util_strlcpy(out, optarg, sizeof(out)); break;
            default:
                log_error("export: usage: export -o out.txt");
                return 2;
        }
    }
    if (out[0] == '\0') {
        log_error("export: output required: -o out.txt");
        return 2;
    }

    FILE *f = fopen(out, "w");
    if (!f) {
        log_error("export: cannot open output file");
        return 1;
    }

    for (size_t i = 0; i < db->count; i++) {
        const task_t *t = &db->items[i];
        char created[32], due[32];
        util_format_time(t->created_at, created, sizeof(created));
        util_format_time(t->due_at, due, sizeof(due));
        fprintf(f, "%u\t%s\tcreated:%s\tdue:%s\t%s\n",
                t->id,
                status_str(t->status),
                created,
                due,
                t->title);
    }
    fclose(f);

    printf("Exported %zu tasks to %s\n", db->count, out);
    return 0;
}

static int cmd_import(int argc, char **argv, task_db_t *db, const char *db_path) {
    int opt;
    char in[256] = {0};

    optind = 1;
    while ((opt = getopt(argc, argv, "i:")) != -1) {
        switch (opt) {
            case 'i': util_strlcpy(in, optarg, sizeof(in)); break;
            default:
                log_error("import: usage: import -i in.txt");
                return 2;
        }
    }
    if (in[0] == '\0') {
        log_error("import: input required: -i in.txt");
        return 2;
    }

    FILE *f = fopen(in, "r");
    if (!f) {
        log_error("import: cannot open %s", in);
        return 1;
    }

    char line[1024];
    size_t added = 0;

    while (fgets(line, sizeof(line), f)) {
        size_t len = strlen(line);
        while (len > 0 && (line[len-1] == '\n' || line[len-1] == '\r')) line[--len] = '\0';
        if (len == 0) continue;

        char *p = line;
        int tabs = 0;
        char *title = NULL;
        for (; *p; p++) {
            if (*p == '\t') {
                tabs++;
                if (tabs == 4) {
                    title = p + 1;
                    break;
                }
            }
        }
        if (!title || title[0] == '\0') continue;

        char *c1 = strchr(line, '\t'); if (!c1) continue;
        char *c2 = strchr(c1+1, '\t'); if (!c2) continue;
        char *c3 = strchr(c2+1, '\t'); if (!c3) continue;
        char *c4 = strchr(c3+1, '\t'); if (!c4) continue;
        *c4 = '\0';
        char *duecol = c3 + 1;

        time_t due_at = 0;
        if (strncmp(duecol, "due:", 4) == 0) {
            const char *v = duecol + 4;
            if (strcmp(v, "-") != 0) {
                util_parse_date_yyyy_mm_dd(v, &due_at);
            }
        }
        *c4 = '\t';

        uint32_t new_id = 0;
        if (db_add(db, title, due_at, &new_id) == 0) {
            char jpath[512];
            journal_path_from_db(db_path, jpath, sizeof(jpath));
            if (journal_append_add(jpath, new_id) != 0) {
                fclose(f);
                log_error("import: cannot write journal");
                return 1;
            }
            added++;
        }
    }

    fclose(f);

    if (db_save(db, db_path) != 0) {
        log_error("import: cannot save db");
        return 1;
    }

    printf("Imported %zu tasks from %s\n", added, in);
    return 0;
}

static int cmd_stats(const task_db_t *db) {
    printf("open: %zu\n", db_count_open(db));
    printf("done: %zu\n", db_count_done(db));
    printf("all : %zu\n", db->count);
    return 0;
}

static int cmd_undo(task_db_t *db, const char *db_path) {
    char jpath[512];
    journal_path_from_db(db_path, jpath, sizeof(jpath));

    undo_action_t act;
    int pr = journal_pop_last(jpath, &act);
    if (pr == 1) {
        printf("Nothing to undo\n");
        return 0;
    }
    if (pr != 0) {
        log_error("undo: cannot read journal");
        return 1;
    }

    int rc = 0;
    if (act.kind == J_UNDO_ADD) {
        rc = db_remove(db, act.id);
        if (rc != 0) { log_error("undo: failed to remove task #%u", act.id); return 1; }
        printf("Undo: removed task #%u\n", act.id);
    } else if (act.kind == J_UNDO_DONE) {
        rc = db_set_status(db, act.id, act.prev_status);
        if (rc != 0) { log_error("undo: failed to restore status for #%u", act.id); return 1; }
        printf("Undo: restored task #%u status -> %s\n", act.id, status_str(act.prev_status));
    } else if (act.kind == J_UNDO_RM) {
        if (db->count + 1 > db->cap) {
            uint32_t tmpid = 0;
            if (db_add(db, "tmp", 0, &tmpid) != 0) return 1;
            db_remove(db, tmpid);
        }
        db->items[db->count++] = act.task;
        if (act.task.id >= db->next_id) db->next_id = act.task.id + 1;

        for (size_t i = 0; i < db->count; i++) {
            for (size_t j = 0; j + 1 < db->count; j++) {
                if (db->items[j].id > db->items[j + 1].id) {
                    task_t tmp = db->items[j];
                    db->items[j] = db->items[j + 1];
                    db->items[j + 1] = tmp;
                }
            }
        }

        printf("Undo: restored task #%u\n", act.task.id);
    } else {
        log_error("undo: unknown action");
        return 1;
    }

    if (db_save(db, db_path) != 0) {
        log_error("undo: cannot save db");
        return 1;
    }
    return 0;
}

int cli_run(int argc, char **argv) {
    const char *db_path = "tasks.db";
    int opt;


    optind = 1;
    opterr = 0;

    while ((opt = getopt(argc, argv, "+f:vqh")) != -1) {
        switch (opt) {
            case 'f': db_path = optarg; break;
            case 'v': log_set_level(LOG_DEBUG); break;
            case 'q': log_set_level(LOG_ERROR); break;
            case 'h': print_help(); return 0;
            default:
                print_help();
                return 2;
        }
    }

    if (optind >= argc) {
        print_help();
        return 2;
    }

    const char *cmd = argv[optind];

    file_lock_t lk;
    if (lock_acquire(&lk, db_path) != 0) {
        return 1;
    }

    task_db_t db;
    db_init(&db);
    if (db_load(&db, db_path) != 0) {
        db_free(&db);
        lock_release(&lk);
        return 1;
    }

    int rc = 0;
    int sub_argc = argc - optind;
    char **sub_argv = &argv[optind];

    if (strcmp(cmd, "add") == 0) {
        rc = cmd_add(sub_argc, sub_argv, &db, db_path);
    } else if (strcmp(cmd, "list") == 0) {
        rc = cmd_list(sub_argc, sub_argv, &db);
    } else if (strcmp(cmd, "search") == 0) {
        rc = cmd_search(sub_argc, sub_argv, &db);
    } else if (strcmp(cmd, "done") == 0) {
        rc = cmd_done(sub_argc, sub_argv, &db, db_path);
    } else if (strcmp(cmd, "rm") == 0) {
        rc = cmd_rm(sub_argc, sub_argv, &db, db_path);
    } else if (strcmp(cmd, "export") == 0) {
        rc = cmd_export(sub_argc, sub_argv, &db);
    } else if (strcmp(cmd, "import") == 0) {
        rc = cmd_import(sub_argc, sub_argv, &db, db_path);
    } else if (strcmp(cmd, "stats") == 0) {
        rc = cmd_stats(&db);
    } else if (strcmp(cmd, "undo") == 0) {
        rc = cmd_undo(&db, db_path);
    } else if (strcmp(cmd, "help") == 0) {
        print_help();
        rc = 0;
    } else {
        log_error("Unknown command: %s", cmd);
        print_help();
        rc = 2;
    }

    db_free(&db);
    lock_release(&lk);
    return rc;
}

#ifndef LOCK_H
#define LOCK_H

typedef struct {
    int fd;
    char path[256];
} file_lock_t;

int lock_acquire(file_lock_t *lk, const char *path);
void lock_release(file_lock_t *lk);

#endif

#include "lock.h"
#include "util.h"
#include "log.h"
#include <errno.h>
#include <fcntl.h>
#include <string.h>
#include <sys/file.h>
#include <unistd.h>

int lock_acquire(file_lock_t *lk, const char *path) {
    if (!lk || !path) return -1;
    lk->fd = -1;
    lk->path[0] = '\0';

    int fd = open(path, O_RDWR | O_CREAT, 0644);
    if (fd < 0) {
        log_error("lock: cannot open %s: %s", path, strerror(errno));
        return -1;
    }
    if (flock(fd, LOCK_EX) != 0) {
        log_error("lock: cannot flock %s: %s", path, strerror(errno));
        close(fd);
        return -1;
    }

    lk->fd = fd;
    util_strlcpy(lk->path, path, sizeof(lk->path));
    return 0;
}

void lock_release(file_lock_t *lk) {
    if (!lk) return;
    if (lk->fd >= 0) {
        flock(lk->fd, LOCK_UN);
        close(lk->fd);
        lk->fd = -1;
    }
    lk->path[0] = '\0';
}

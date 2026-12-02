#ifndef CHAIR_WAIT_H
#define CHAIR_WAIT_H

/* Open a device that another process may not have registered yet.
 * Tries again every 10 ms while the path is missing, up to timeout_ms.
 * On a final miss it prints the path and how long it waited, and returns -1. */
#include <errno.h>
#include <fcntl.h>
#include <stdio.h>
#include <time.h>

#define CHAIR_DEVICE_WAIT_MS 5000u

static inline int chair_open_wait(const char *path, int flags, unsigned timeout_ms)
{
    const struct timespec step = {0, 10 * 1000 * 1000};
    for (unsigned waited = 0;; waited += 10) {
        int fd = open(path, flags);
        if (fd >= 0 || errno != ENOENT)
            return fd;
        if (waited >= timeout_ms) {
            fprintf(stderr, "%s did not appear within %u ms\n", path, timeout_ms);
            errno = ENOENT;
            return -1;
        }
        nanosleep(&step, NULL);
    }
}

#endif

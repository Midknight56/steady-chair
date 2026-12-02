#include "chair_msgs.h"
#include <errno.h>
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <sys/dispatch.h>
#include <sys/neutrino.h>
#include <time.h>

static int read_uint(const char *text, uint32_t *out)
{
    char *end;
    errno = 0;
    unsigned long value = strtoul(text, &end, 10);
    if (errno || end == text || *end || *text == '-' || value > UINT32_MAX)
        return -1;
    *out = (uint32_t)value;
    return 0;
}

static int read_axis(const char *text, float *out)
{
    char *end;
    *out = strtof(text, &end);
    return end == text || *end || !isfinite(*out) || fabsf(*out) > 1;
}

int main(int argc, char **argv)
{
    chair_joy_t joy = {.type = CHAIR_JOY_MSG, .source = CHAIR_SOURCE_RECORDED};
    if (argc != 5 || read_uint(argv[1], &joy.seq) || read_axis(argv[2], &joy.x) ||
        read_axis(argv[3], &joy.y) || read_uint(argv[4], &joy.valid_ms) ||
        !joy.valid_ms || joy.valid_ms > CHAIR_MAX_VALID_MS) {
        fprintf(stderr, "usage: chair-input sequence x y valid_ms\n");
        return 2;
    }
    int coid = name_open(CHAIR_FILTER_NAME, 0);
    if (coid < 0) { perror("open filter"); return 1; }
    struct timespec now;
    if (clock_gettime(CLOCK_MONOTONIC, &now) < 0) return 1;
    joy.capture_ns = (uint64_t)now.tv_sec * 1000000000 + now.tv_nsec;
    int rc = MsgSend(coid, &joy, sizeof(joy), NULL, 0);
    if (rc < 0) perror("send sample");
    name_close(coid);
    return rc < 0;
}

#include "guard.h"
#include "chair_wait.h"

#include <errno.h>
#include <fcntl.h>
#include <sched.h>
#include <stdio.h>
#include <string.h>
#include <time.h>
#include <unistd.h>

#define CHAIR_GUARD_PRIORITY 40
#define NANOSECONDS_PER_SECOND UINT64_C(1000000000)

static int run(int state_fd, int guard_fd)
{
    chair_guard_t guard = {0};
    int ready = 0;
    for (;;) {
        struct timespec now;
        chair_state_t state = {0};
        int error = devctl(state_fd, CHAIR_DCMD_STATE, &state, sizeof(state), NULL);
        if (clock_gettime(CLOCK_MONOTONIC, &now) < 0)
            return errno;
        uint64_t now_ns = (uint64_t)now.tv_sec * NANOSECONDS_PER_SECOND + now.tv_nsec;
        chair_veto_t veto = chair_guard_evaluate(&guard, error ? NULL : &state, now_ns);
        error = devctl(guard_fd, CHAIR_DCMD_VETO, &veto, sizeof(veto), NULL);
        if (error)
            return error;

        if (!ready) {
            puts("guard ready");
            fflush(stdout);
            ready = 1;
        }
        uint64_t next_ns = now_ns + CHAIR_STEP_NS;
        struct timespec next = {.tv_sec = next_ns / NANOSECONDS_PER_SECOND,
                                .tv_nsec = next_ns % NANOSECONDS_PER_SECOND};
        do {
            error = clock_nanosleep(CLOCK_MONOTONIC, TIMER_ABSTIME, &next, NULL);
        } while (error == EINTR);
        if (error)
            return error;
    }
}

int main(int argc, char **argv)
{
    /* T5 load uses the same guard at two priorities. Normal launches always set 40. */
    int inherit = argc == 2 && strcmp(argv[1], "--t5-load-inherit-priority") == 0;
    if (argc != 1 && !inherit)
        return 2;
    struct sched_param priority = {.sched_priority = CHAIR_GUARD_PRIORITY};
    if (!inherit && sched_setscheduler(0, SCHED_RR, &priority) < 0) {
        perror("set guard priority");
        return 1;
    }

    int state_fd = chair_open_wait(CHAIR_DEVICE, O_RDONLY, CHAIR_DEVICE_WAIT_MS);
    if (state_fd < 0) {
        perror(CHAIR_DEVICE);
        return 1;
    }
    int guard_fd = chair_open_wait(CHAIR_GUARD_DEVICE, O_WRONLY, CHAIR_DEVICE_WAIT_MS);
    if (guard_fd < 0) {
        perror(CHAIR_GUARD_DEVICE);
        close(state_fd);
        return 1;
    }
    int error = run(state_fd, guard_fd);
    close(guard_fd);
    close(state_fd);
    fprintf(stderr, "guard loop: %s\n", strerror(error));
    return 1;
}

#include "chair_msgs.h"
#include "chair_wait.h"
#include <devctl.h>
#include <errno.h>
#include <fcntl.h>
#include <stdio.h>
#include <string.h>
#include <time.h>
#include <unistd.h>

static uint64_t now_ns(void)
{
    struct timespec now;
    if (clock_gettime(CLOCK_MONOTONIC, &now) < 0)
        return 0;
    return (uint64_t)now.tv_sec * UINT64_C(1000000000) + now.tv_nsec;
}

int main(int argc, char **argv)
{
    if (argc != 2)
        return 2;
    int moving = strcmp(argv[1], "moving") == 0;
    if (!moving && strcmp(argv[1], "braked") != 0)
        return 2;
    int fd = chair_open_wait(CHAIR_DEVICE, O_RDONLY, CHAIR_DEVICE_WAIT_MS);
    if (fd < 0) {
        perror(CHAIR_DEVICE);
        return 1;
    }

    float speed = moving ? 0.5f : 0.0f;
    uint32_t reason = moving ? CHAIR_REASON_NONE : CHAIR_REASON_FILTER_LOST;
    uint64_t start = now_ns();
    uint64_t end = start + UINT64_C(5000000000);
    while (start && now_ns() < end) {
        chair_state_t state = {0};
        int error = devctl(fd, CHAIR_DCMD_STATE, &state, sizeof(state), NULL);
        if (error) {
            fprintf(stderr, "S0 FAIL: read drive state: %s\n", strerror(error));
            close(fd);
            return 1;
        }
        uint32_t tick = state.sensors.seq;
        if (state.applied.seq == 37 && state.applied.speed_mps == speed &&
            state.applied.turn_radps == 0 && state.braked == (uint32_t)!moving &&
            state.reason == reason && (state.applied.valid_ms != 0) == moving &&
            tick && state.sensors.time_ns == (uint64_t)tick * CHAIR_STEP_NS &&
            state.sensors.left_mps == speed && state.sensors.right_mps == speed) {
            printf("%u\n", tick);
            close(fd);
            return 0;
        }
        struct timespec delay = {.tv_nsec = CHAIR_STEP_NS};
        if (nanosleep(&delay, NULL) != 0 && errno != EINTR)
            break;
    }
    fprintf(stderr, "S0 FAIL: no %s drive state with matching wheel feedback\n", argv[1]);
    close(fd);
    return 1;
}

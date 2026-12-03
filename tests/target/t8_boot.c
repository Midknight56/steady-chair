/* Copyright 2026 Adrian Ferguson
 * SPDX-License-Identifier: Apache-2.0
 * T8 probe: with the drive, the filter and fresh sensors running but no guard,
 * joystick commands must leave the chair braked. Once the guard runs, the
 * same commands must move it.
 * Usage: chair-boot-t8 held|moves
 */
#include "chair_msgs.h"

#include <errno.h>
#include <fcntl.h>
#include <stdbool.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/dispatch.h>
#include <sys/neutrino.h>
#include <time.h>
#include <unistd.h>

#define STEPS 400u

#define REQUIRE(expression) do { \
    if (!(expression)) { \
        fprintf(stderr, "T8 line %d: %s\n", __LINE__, #expression); \
        exit(1); \
    } \
} while (0)

static chair_state_t read_state(int fd)
{
    chair_state_t state;
    REQUIRE(devctl(fd, CHAIR_DCMD_STATE, &state, sizeof(state), NULL) == 0);
    return state;
}

static void pause_step(void)
{
    struct timespec step = {.tv_nsec = CHAIR_STEP_NS};
    while (nanosleep(&step, &step) < 0)
        REQUIRE(errno == EINTR);
}

static void send_joy(int coid, uint32_t seq)
{
    struct timespec now;
    REQUIRE(clock_gettime(CLOCK_MONOTONIC, &now) == 0);
    chair_joy_t joy = {.type = CHAIR_JOY_MSG, .seq = seq,
                       .capture_ns = (uint64_t)now.tv_sec * 1000000000 + now.tv_nsec,
                       .x = 0.0f, .y = 0.8f, .source = CHAIR_SOURCE_RECORDED,
                       .valid_ms = CHAIR_MAX_VALID_MS};
    int result = MsgSend(coid, &joy, sizeof(joy), NULL, 0);
    REQUIRE(result == 0 || (result < 0 && errno == EBUSY));
}

int main(int argc, char **argv)
{
    REQUIRE(argc == 2);
    bool expect_held = strcmp(argv[1], "held") == 0;
    REQUIRE(expect_held || strcmp(argv[1], "moves") == 0);
    int fd = open(CHAIR_DEVICE, O_RDONLY);
    REQUIRE(fd >= 0);
    int coid = name_open(CHAIR_FILTER_NAME, 0);
    REQUIRE(coid >= 0);

    static uint32_t seq;
    unsigned braked = 0, moved = 0, fresh = 0;
    uint32_t first_tick = read_state(fd).sensors.seq;
    for (unsigned i = 0; i < STEPS; ++i) {
        send_joy(coid, ++seq + (expect_held ? 0 : 100000));
        pause_step();
        chair_state_t state = read_state(fd);
        if (state.sensors.seq > first_tick)
            ++fresh;
        if (state.braked && state.applied.speed_mps == 0 && state.applied.turn_radps == 0)
            ++braked;
        if (state.applied.speed_mps > 0)
            ++moved;
    }
    REQUIRE(fresh > 0);
    if (expect_held) {
        printf("T8 no guard yet: %u of %u commands left the chair braked, sensors fresh\n",
               braked, STEPS);
        REQUIRE(braked == STEPS && moved == 0);
    } else {
        printf("T8 guard running: the chair moved on %u of %u commands\n", moved, STEPS);
        REQUIRE(moved > 0);
    }
    name_close(coid);
    close(fd);
    return 0;
}

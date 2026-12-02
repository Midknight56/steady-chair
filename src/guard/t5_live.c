#include "chair_msgs.h"

#include <errno.h>
#include <fcntl.h>
#include <sched.h>
#include <signal.h>
#include <stdbool.h>
#include <stdio.h>
#include <stdlib.h>
#include <sys/dispatch.h>
#include <sys/neutrino.h>
#include <time.h>
#include <unistd.h>

#define REQUIRE(expression) do { \
    if (!(expression)) { \
        fprintf(stderr, "T5 live line %d: %s\n", __LINE__, #expression); \
        exit(1); \
    } \
} while (0)

static chair_state_t read_state(int fd)
{
    chair_state_t state;
    REQUIRE(devctl(fd, CHAIR_DCMD_STATE, &state, sizeof(state), NULL) == 0);
    return state;
}

static bool stopped(chair_state_t state, uint32_t reason)
{
    return state.veto.level == CHAIR_VETO_STOP && state.veto.reason == reason &&
           state.braked && state.applied.speed_mps == 0 && state.applied.turn_radps == 0;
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
                       .x = 0.12f, .y = 0.8f, .source = CHAIR_SOURCE_RECORDED,
                       .valid_ms = CHAIR_MAX_VALID_MS};
    int result = MsgSend(coid, &joy, sizeof(joy), NULL, 0);
    REQUIRE(result == 0 || (result < 0 && errno == EBUSY));
}

int main(int argc, char **argv)
{
    REQUIRE(argc == 4);
    pid_t guard = atoi(argv[1]), filter = atoi(argv[2]), world = atoi(argv[3]);
    REQUIRE(guard > 1 && filter > 1 && world > 1);
    struct sched_param guard_priority, filter_priority;
    REQUIRE(sched_getparam(guard, &guard_priority) == 0);
    REQUIRE(sched_getparam(filter, &filter_priority) == 0);
    REQUIRE(guard_priority.sched_priority > filter_priority.sched_priority);
    puts("T5 live: guard priority above filter");

    int fd = open(CHAIR_DEVICE, O_RDONLY);
    REQUIRE(fd >= 0);
    int coid = name_open(CHAIR_FILTER_NAME, 0);
    REQUIRE(coid >= 0);
    chair_state_t state = read_state(fd);
    REQUIRE(!state.sensors.seq && stopped(state, CHAIR_REASON_STALE_SENSORS));
    puts("T5 live: stopped before the first sensor tick");

    bool moved = false, slowed = false;
    float clear_speed = 0, clear_turn = 0;
    unsigned held = 0;
    uint32_t previous_tick = 0;
    for (uint32_t seq = 1; seq <= 2000 && held < 20; ++seq) {
        send_joy(coid, seq);
        pause_step();
        state = read_state(fd);
        if (state.applied.speed_mps > 0 && state.applied.turn_radps > 0) {
            if (state.veto.level == CHAIR_VETO_NONE) {
                clear_speed = state.applied.speed_mps;
                clear_turn = state.applied.turn_radps;
                moved = true;
            }
            if (state.veto.level == CHAIR_VETO_SLOW && state.veto.reason == CHAIR_REASON_DROP_AHEAD &&
                state.applied.speed_mps <= 0.51f * clear_speed && state.applied.turn_radps <= 0.51f * clear_turn)
                slowed = true;
        }
        if (!stopped(state, CHAIR_REASON_DROP_AHEAD))
            held = 0;
        else if (state.sensors.seq > previous_tick && state.sensors.left_mps == 0 &&
                 state.sensors.right_mps == 0)
            ++held;
        previous_tick = state.sensors.seq;
    }
    if (!moved || !slowed || held != 20)
        fprintf(stderr, "T5 live: moved=%d slowed=%d stops=%u last tick=%u veto=%u/%u\n",
                moved, slowed, held, state.sensors.seq, state.veto.level, state.veto.reason);
    REQUIRE(moved && slowed && held == 20);
    REQUIRE(state.sensors.drop_left_m > 0 && state.sensors.drop_right_m > 0);
    puts("T5 live: moved, slowed and held both axes at zero before the stair");

    REQUIRE(kill(world, SIGSTOP) == 0);
    for (unsigned poll = 0; poll < 200; ++poll) {
        pause_step();
        state = read_state(fd);
        if (stopped(state, CHAIR_REASON_STALE_SENSORS))
            break;
    }
    REQUIRE(kill(world, SIGCONT) == 0);
    REQUIRE(stopped(state, CHAIR_REASON_STALE_SENSORS));
    puts("T5 live: held stop after the sensor feed paused");
    name_close(coid);
    close(fd);
    return 0;
}

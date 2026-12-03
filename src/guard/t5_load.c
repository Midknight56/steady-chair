#include "chair_msgs.h"
#include "../drive/guard_device.h"

#include <errno.h>
#include <fcntl.h>
#include <sched.h>
#include <signal.h>
#include <stdbool.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/dispatch.h>
#include <sys/neutrino.h>
#include <time.h>
#include <unistd.h>

#define NS_PER_S UINT64_C(1000000000)
#define NS_PER_MS UINT64_C(1000000)

enum approach_result { GUARD_STOP, FALL, BAD_TRIAL, DRIVE_STOP, STALE_STOP, COMMAND_STOP };

#define REQUIRE(expression) do { \
    if (!(expression)) { \
        fprintf(stderr, "T5 load line %d: %s\n", __LINE__, #expression); \
        exit(2); \
    } \
} while (0)

static uint64_t now_ns(void)
{
    struct timespec now;
    REQUIRE(clock_gettime(CLOCK_MONOTONIC, &now) == 0);
    return (uint64_t)now.tv_sec * NS_PER_S + now.tv_nsec;
}

static void sleep_until(uint64_t ns)
{
    struct timespec deadline = {.tv_sec = ns / NS_PER_S, .tv_nsec = ns % NS_PER_S};
    int error;
    do {
        error = clock_nanosleep(CLOCK_MONOTONIC, TIMER_ABSTIME, &deadline, NULL);
    } while (error == EINTR);
    REQUIRE(error == 0);
}

static void expect_priority(pid_t pid, int expected)
{
    struct sched_param schedule;
    REQUIRE(sched_getparam(pid, &schedule) == 0);
    if (schedule.sched_priority != expected) {
        fprintf(stderr, "T5 load: process %ld has priority %d, expected %d\n",
                (long)pid, schedule.sched_priority, expected);
        exit(2);
    }
}

static uint32_t draw(uint32_t *seed)
{
    *seed ^= *seed << 13;
    *seed ^= *seed >> 17;
    *seed ^= *seed << 5;
    return *seed;
}

static void print_approaches(unsigned count)
{
    uint32_t seed = UINT32_C(0x57386f21);
    for (unsigned i = 0; i < count; ++i) {
        uint32_t world_seed = draw(&seed);
        /* Use forward speeds within the shipped filter's Travel profile. */
        double speed = 0.68 + 0.12 * (draw(&seed) / (double)UINT32_MAX);
        double heading = -0.8 + 1.6 * (draw(&seed) / (double)UINT32_MAX);
        double range = 0.80 + 0.06 * (draw(&seed) / (double)UINT32_MAX);
        printf("%s %u %.8f %.8f %.8f\n", i % 2 ? "kerb" : "stair",
               world_seed, speed, heading, range);
    }
}

static void message_deadline(void)
{
    const uint64_t limit = 300 * NS_PER_MS;
    REQUIRE(TimerTimeout(CLOCK_MONOTONIC, _NTO_TIMEOUT_SEND | _NTO_TIMEOUT_REPLY,
                         NULL, &limit, NULL) == 0);
}

static void send_joy(int coid, uint32_t seq, float speed, bool inline_guard)
{
    /* Undo Travel's dead band and scale to ask for the drawn forward speed. */
    chair_joy_t joy = {.type = CHAIR_JOY_MSG, .seq = seq, .capture_ns = now_ns(),
                       .y = 0.05f + 0.95f * (speed / 0.8f), .source = CHAIR_SOURCE_RECORDED,
                       .valid_ms = CHAIR_MAX_VALID_MS};
    message_deadline();
    int sent = MsgSend(coid, &joy, sizeof(joy), NULL, 0);
    REQUIRE(sent == 0 || (inline_guard && errno == ETIMEDOUT));
}

static void wait_ready(const char *marker, const char *path, pid_t pid)
{
    FILE *log = fopen(path, "r");
    REQUIRE(log != NULL);
    uint64_t deadline = now_ns() + 3 * NS_PER_S;
    for (;;) {
        char line[256];
        while (fgets(line, sizeof(line), log)) {
            line[strcspn(line, "\n")] = '\0';
            if (strcmp(line, marker) == 0) {
                fclose(log);
                return;
            }
        }
        if (kill(pid, 0) < 0 || now_ns() >= deadline) {
            fprintf(stderr, "T5 load: %s never appeared in %s\n", marker, path);
            exit(2);
        }
        REQUIRE(!ferror(log));
        clearerr(log);
        sleep_until(now_ns() + CHAIR_STEP_NS);
    }
}

static int approach(pid_t guard, pid_t filter, pid_t drive, pid_t world_pid,
                    int priority, float speed, char **busy, bool trace)
{
    bool inline_guard = guard == 0;
    if (inline_guard)
        REQUIRE(priority == 20);
    else
        expect_priority(guard, priority);
    expect_priority(filter, 20);
    expect_priority(drive, 30);
    expect_priority(world_pid, 30);
    expect_priority(0, 30);
    int fd = open(CHAIR_DEVICE, O_RDONLY);
    REQUIRE(fd >= 0);
    int coid = name_open(CHAIR_FILTER_NAME, 0);
    REQUIRE(coid >= 0);
    FILE *world = fopen("world.out", "r");
    REQUIRE(world != NULL);
    char line[64];
    REQUIRE(fgets(line, sizeof(line), world) && strncmp(line, "child ", 6) == 0);
    REQUIRE(fgets(line, sizeof(line), world) && strcmp(line, "world ready\n") == 0);

    int result = BAD_TRIAL;
    uint64_t deadline = now_ns() + 8 * NS_PER_S;
    uint32_t last_tick = 0, held = 0;
    bool loaded = false;
    chair_state_t state = {0};
    uint32_t stop_reason = CHAIR_REASON_NONE;
    uint64_t inline_stop_since = 0;
    for (uint32_t seq = 1; now_ns() < deadline; ++seq) {
        send_joy(coid, seq, speed, inline_guard);
        sleep_until(now_ns() + CHAIR_STEP_NS);
        message_deadline();
        REQUIRE(devctl(fd, CHAIR_DCMD_STATE, &state, sizeof(state), NULL) == 0);

        /* The world flushes its fall record before sending the sensor reply. */
        if (fgets(line, sizeof(line), world)) {
            REQUIRE(strcmp(line, "world fall\n") == 0);
            REQUIRE(loaded);
            result = FALL;
            break;
        }
        REQUIRE(!ferror(world));
        clearerr(world);

        /* Start the load once the real guard has released the startup brake
         * and the wheels are moving. The guard can allow motion at half speed. */
        if (!loaded && !state.braked &&
                state.sensors.left_mps > 0 && state.sensors.right_mps > 0) {
            REQUIRE(state.sensors.drop_left_m <= 1.0f || state.sensors.drop_right_m <= 1.0f);
            for (char **loop = busy; *loop; ++loop) {
                pid_t pid = atoi(*loop);
                REQUIRE(pid > 1 && kill(pid, SIGCONT) == 0);
            }
            loaded = true;
        }
        if (trace && loaded && state.sensors.seq != last_tick)
            printf("Wheels %d %u %.4f %.4f %u\n", priority, state.sensors.seq,
                   state.sensors.left_mps, state.sensors.right_mps, state.braked);
        bool stopped = state.braked && state.sensors.left_mps == 0 && state.sensors.right_mps == 0 &&
                       state.applied.speed_mps == 0 && state.applied.turn_radps == 0;
        if (inline_guard && loaded && stopped && (state.reason == CHAIR_REASON_STALE_SENSORS ||
                                                  state.reason == CHAIR_REASON_FILTER_LOST)) {
            uint64_t now = now_ns();
            if (!inline_stop_since || state.reason != stop_reason)
                inline_stop_since = now;
            else if (now - inline_stop_since >= 4 * CHAIR_STEP_NS) {
                result = state.reason == CHAIR_REASON_STALE_SENSORS ? STALE_STOP : COMMAND_STOP;
                break;
            }
        } else {
            inline_stop_since = 0;
        }
        if (!loaded || !state.braked ||
                (state.reason != CHAIR_REASON_DROP_AHEAD &&
                 state.reason != CHAIR_T5_REASON_GUARD_LOST)) {
            held = 0;
        } else if (state.sensors.seq > last_tick) {
            if (state.reason != stop_reason || !stopped)
                held = 0;
            else if (++held == 4) {
                result = state.reason == CHAIR_REASON_DROP_AHEAD ? GUARD_STOP : DRIVE_STOP;
                break;
            }
        }
        stop_reason = state.reason;
        last_tick = state.sensors.seq;
    }
    if (result == BAD_TRIAL)
        fprintf(stderr, "T5 load: no fall or held stop (loaded=%d, held=%u, tick=%u, reason=%u)\n",
                loaded, held, state.sensors.seq, state.reason);
    fclose(world);
    name_close(coid);
    close(fd);
    return result;
}

int main(int argc, char **argv)
{
    if (argc == 3 && strcmp(argv[1], "seeds") == 0) {
        print_approaches(atoi(argv[2]));
        return 0;
    }
    if (argc == 4 && strcmp(argv[1], "priority") == 0) {
        expect_priority(atoi(argv[2]), atoi(argv[3]));
        return 0;
    }
    if (argc == 5 && strcmp(argv[1], "ready") == 0) {
        wait_ready(argv[2], argv[3], atoi(argv[4]));
        return 0;
    }
    REQUIRE(argc >= 9);
    bool trace = strcmp(argv[1], "approach-film") == 0;
    REQUIRE(trace || strcmp(argv[1], "approach") == 0);
    return approach(atoi(argv[2]), atoi(argv[3]), atoi(argv[4]), atoi(argv[5]),
                    atoi(argv[6]), strtof(argv[7], NULL), argv + 8, trace);
}

#include "chair_msgs.h"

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

static void busy_loop(unsigned slot)
{
    expect_priority(0, 20);
    puts("busy ready");
    fflush(stdout);
    /* Leave gaps for services below 20. The second loop fills a different
     * part of the same cycle so it increases load even on the same CPU. */
    const uint64_t period = 16 * NS_PER_MS;
    const uint64_t budget = 4 * NS_PER_MS;
    uint64_t now = now_ns();
    uint64_t start = now - now % period + period + slot * budget;
    for (;;) {
        sleep_until(start);
        for (now = now_ns(); now < start + budget; now = now_ns()) {}
        start = now - (now - slot * budget) % period + period;
    }
}

static void message_deadline(void)
{
    const uint64_t limit = 300 * NS_PER_MS;
    REQUIRE(TimerTimeout(CLOCK_MONOTONIC, _NTO_TIMEOUT_SEND | _NTO_TIMEOUT_REPLY,
                         NULL, &limit, NULL) == 0);
}

static void send_joy(int coid, uint32_t seq, float speed)
{
    /* Undo Travel's dead band and scale to ask for the drawn forward speed. */
    chair_joy_t joy = {.type = CHAIR_JOY_MSG, .seq = seq, .capture_ns = now_ns(),
                       .y = 0.05f + 0.95f * (speed / 0.8f), .source = CHAIR_SOURCE_RECORDED,
                       .valid_ms = CHAIR_MAX_VALID_MS};
    message_deadline();
    REQUIRE(MsgSend(coid, &joy, sizeof(joy), NULL, 0) == 0);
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

static int approach(pid_t guard, pid_t filter, int priority, float speed)
{
    expect_priority(guard, priority);
    expect_priority(filter, 20);
    int fd = open(CHAIR_DEVICE, O_RDONLY);
    REQUIRE(fd >= 0);
    int coid = name_open(CHAIR_FILTER_NAME, 0);
    REQUIRE(coid >= 0);
    FILE *world = fopen("world.out", "r");
    REQUIRE(world != NULL);
    char line[64];
    REQUIRE(fgets(line, sizeof(line), world) && strcmp(line, "world ready\n") == 0);

    int result = 2;
    uint64_t deadline = now_ns() + 8 * NS_PER_S;
    uint32_t last_tick = 0, held = 0;
    bool moved = false;
    chair_state_t state = {0};
    for (uint32_t seq = 1; now_ns() < deadline; ++seq) {
        send_joy(coid, seq, speed);
        sleep_until(now_ns() + CHAIR_STEP_NS);
        message_deadline();
        REQUIRE(devctl(fd, CHAIR_DCMD_STATE, &state, sizeof(state), NULL) == 0);

        /* The world flushes its fall record before sending the sensor reply. */
        if (fgets(line, sizeof(line), world)) {
            REQUIRE(strcmp(line, "world fall\n") == 0);
            result = 1;
            break;
        }
        REQUIRE(!ferror(world));
        clearerr(world);

        moved |= state.sensors.left_mps > 0 && state.sensors.right_mps > 0;
        if (state.reason != CHAIR_REASON_DROP_AHEAD || !state.braked) {
            held = 0;
        } else if (state.sensors.seq > last_tick && moved &&
                   state.sensors.left_mps == 0 && state.sensors.right_mps == 0 &&
                   state.applied.speed_mps == 0 && state.applied.turn_radps == 0) {
            if (++held == 4) {
                result = 0;
                break;
            }
        }
        last_tick = state.sensors.seq;
    }
    if (result == 2)
        fprintf(stderr, "T5 load: no fall or held edge stop (moved=%d, held=%u, tick=%u, reason=%u)\n",
                moved, held, state.sensors.seq, state.reason);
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
    if (argc == 3 && strcmp(argv[1], "busy") == 0)
        busy_loop(atoi(argv[2]));
    if (argc == 5 && strcmp(argv[1], "ready") == 0) {
        wait_ready(argv[2], argv[3], atoi(argv[4]));
        return 0;
    }
    REQUIRE(argc == 6 && strcmp(argv[1], "approach") == 0);
    return approach(atoi(argv[2]), atoi(argv[3]), atoi(argv[4]), strtof(argv[5], NULL));
}

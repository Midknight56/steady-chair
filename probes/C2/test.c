#define _POSIX_C_SOURCE 200809L
#include "world.h"

#include <inttypes.h>
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <time.h>

#define CHECK(condition) do {                                      \
    if (!(condition)) {                                             \
        fprintf(stderr, "FAIL at line %d: %s\n", __LINE__, #condition); \
        return EXIT_FAILURE;                                        \
    }                                                               \
} while (0)

static uint64_t benchmark_sink;

static double elapsed(struct timespec start, struct timespec end)
{
    return (double)(end.tv_sec - start.tv_sec)
        + (double)(end.tv_nsec - start.tv_nsec) / 1e9;
}

int main(void)
{
    Chair chair = chair_start(1);
    CHECK(chair.tick == 0);
    CHECK(fabs(chair.range - 5.0) < 1e-12);
    chair_move(&chair, 10.0, -10.0);
    CHECK(chair.speed == C2_MAX_SPEED && chair.turn == -C2_MAX_TURN);
    CHECK(fabs(chair.heading + C2_MAX_TURN * C2_DT) < 1e-12);
    CHECK(hypot(chair.x - 1.0, chair.y - 2.0) <= C2_MAX_SPEED * C2_DT + 1e-12);

    chair = chair_start(1);
    for (unsigned i = 0; i < 500; ++i)
        chair_move(&chair, C2_MAX_SPEED, 0.0);
    CHECK(chair.x > 3.5);
    CHECK(fabs(chair.range - (6.0 - chair.x)) < 1e-12);

    chair = chair_start(1);
    chair.y = 1.0;
    for (unsigned i = 0; i < 500; ++i)
        chair_move(&chair, C2_MAX_SPEED, 0.0);
    CHECK(chair.x <= 3.0 - C2_RADIUS && chair.x > 2.79);
    CHECK(fabs(chair.range - (3.0 - chair.x)) < 1e-12);

    chair = chair_start(1);
    double initial_x = chair.x;
    for (unsigned i = 0; i < 200; ++i)
        chair_step(&chair);
    CHECK(chair.tick == 200);
    CHECK(chair.x != initial_x && isfinite(chair.range));

    uint64_t first = chair_path_hash(42, 10000);
    uint64_t repeat = chair_path_hash(42, 10000);
    uint64_t other = chair_path_hash(43, 10000);
    printf("seed 42: %016" PRIx64 " / %016" PRIx64 "\n", first, repeat);
    printf("seed 43: %016" PRIx64 "\n", other);
    CHECK(first == repeat);
    CHECK(first != other);
    puts("PASS: motion, doorway, wall, range, clock and path hashes");

    const unsigned runs = 10000;
    const unsigned steps = 400;
    struct timespec start, end;
    CHECK(clock_gettime(CLOCK_MONOTONIC, &start) == 0);
    for (unsigned i = 0; i < runs; ++i)
        benchmark_sink ^= chair_path_hash(i, steps);
    CHECK(clock_gettime(CLOCK_MONOTONIC, &end) == 0);
    double seconds = elapsed(start, end);
    CHECK(seconds > 0);
    printf("Host probe: %u runs x %u steps in %.3f s, %.0f steps/s (check %016" PRIx64 ")\n",
           runs, steps, seconds, runs * steps / seconds, benchmark_sink);
    return EXIT_SUCCESS;
}

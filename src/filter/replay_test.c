#include "loop.h"
#include "world.h"

#include <errno.h>
#include <math.h>
#include <stdio.h>
#include <stdlib.h>

static void require(int ok, const char *message)
{
    if (!ok) {
        fprintf(stderr, "T4 FAIL %s\n", message);
        exit(EXIT_FAILURE);
    }
}

static chair_joy_t sample(uint32_t seq, uint64_t time, uint32_t source)
{
    return (chair_joy_t){.type = CHAIR_JOY_MSG, .seq = seq, .capture_ns = time,
                        .x = .25f, .y = .65f, .source = source, .valid_ms = 120};
}

static void check_loop(void)
{
    const uint64_t start = 1000 * CHAIR_STEP_NS;
    chair_loop_t loop;
    chair_drive_t drive;
    require(chair_loop_init(&loop, CHAIR_FILTER_NONE, start) == 0, "start loop");
    chair_joy_t joy = sample(UINT32_MAX, start, CHAIR_SOURCE_NETWORK);
    require(chair_loop_accept(&loop, &joy, start) == 0, "accept network sample");
    require(chair_loop_accept(&loop, &joy, start) != 0, "reject duplicate");
    joy.seq--;
    require(chair_loop_accept(&loop, &joy, start) != 0, "reject old sequence");
    joy.seq = 0;
    joy.capture_ns++;
    require(chair_loop_accept(&loop, &joy, start) != 0, "reject future sample");
    joy.capture_ns = start - 120000000;
    require(chair_loop_accept(&loop, &joy, start) != 0, "reject expired sample on arrival");
    joy.capture_ns = start;
    require(chair_loop_accept(&loop, &joy, start) == 0, "accept sequence after wrap");
    require(chair_loop_tick(&loop, start + CHAIR_STEP_NS - 1, &drive) == EAGAIN,
            "never drive before deadline");
    require(chair_loop_tick(&loop, start + CHAIR_STEP_NS, &drive) == 0, "drive on deadline");
    require(drive.seq == 0 && drive.valid_ms == 100 && drive.speed_mps > 0 &&
            drive.speed_mps <= .00301f, "retain sequence, limit acceleration and cap lifetime");
    chair_loop_commit(&loop, &drive);
    uint64_t late = start + 17 * CHAIR_STEP_NS + 1000;
    require(chair_loop_tick(&loop, late, &drive) == 0 && drive.valid_ms == 34 &&
            drive.speed_mps <= .00601f, "use remaining lifetime and one step after a slip");
    require(loop.next_ns == start + 18 * CHAIR_STEP_NS, "keep the original cadence");
    require(chair_loop_tick(&loop, late, &drive) == EAGAIN, "skip missed slots with no burst");
    require(chair_loop_tick(&loop, start + 24 * CHAIR_STEP_NS, &drive) == EAGAIN,
            "stop issuing commands at expiry");
    joy = sample(10, start + 24 * CHAIR_STEP_NS, CHAIR_SOURCE_RECORDED);
    joy.valid_ms = 7;
    require(chair_loop_accept(&loop, &joy, joy.capture_ns) == 0, "accept recorded sample");
    require(chair_loop_tick(&loop, joy.capture_ns + CHAIR_STEP_NS, &drive) == 0 &&
            drive.seq == 10 && drive.valid_ms == 2 && drive.speed_mps <= .00301f,
            "honor shorter validity and restart from rest");
    chair_loop_destroy(&loop);
    puts("T4 PASS sequence, stale input, cadence and command lifetime");
}

typedef struct {
    uint32_t hits;
    double heading;
} replay_result_t;

static replay_result_t replay(unsigned kind)
{
    enum { STEPS = 1800 };
    const uint64_t start = 1000 * CHAIR_STEP_NS;
    chair_loop_t loop;
    chair_world_t *world;
    double farthest_x = 0;
    require(chair_loop_init(&loop, kind, start) == 0, "start replay loop");
    require(chair_world_load(&world, "doorway", 42, CHAIR_STEP_NS) == 0, "load doorway");
    for (uint32_t i = 1; i <= STEPS; ++i) {
        uint64_t now = start + i * CHAIR_STEP_NS;
        double seconds = (double)i / CHAIR_LOOP_HZ;
        chair_joy_t joy = sample(i, now, CHAIR_SOURCE_RECORDED);
        joy.x = (float)(0.09 + 0.42 * sin(37.69911184307752 * seconds));
        chair_step_t step = {.tick = i, .time_ns = i * CHAIR_STEP_NS};
        require(chair_loop_accept(&loop, &joy, now) == 0, "accept replay sample");
        require(chair_loop_tick(&loop, now, &step.applied) == 0 &&
                step.applied.seq == i, "drive one command per replay tick");
        require(chair_world_step(world, &step) == 0, "advance world exactly once");
        farthest_x = fmax(farthest_x, chair_world_pose(world).x_m);
        chair_loop_commit(&loop, &step.applied);
    }
    require(chair_world_sensors(world).time_ns == STEPS * CHAIR_STEP_NS, "fixed course clock");
    require(farthest_x > 2.5, "chair reached the doorway");
    replay_result_t result = {chair_world_wall_hits(world), chair_world_pose(world).heading_rad};
    chair_world_free(world);
    chair_loop_destroy(&loop);
    return result;
}

int main(void)
{
    check_loop();
    const char *names[] = {"None", "Fixed low pass", "Adaptive"};
    puts("Doorway, seed 42, 1800 steps, shared synthetic 6 Hz tremor");
    replay_result_t runs[3];
    for (unsigned kind = CHAIR_FILTER_NONE; kind <= CHAIR_FILTER_ADAPTIVE; ++kind) {
        runs[kind] = replay(kind);
        replay_result_t repeat = replay(kind);
        require(repeat.hits == runs[kind].hits && repeat.heading == runs[kind].heading,
                "repeat the measured result");
        printf("%s wall hits %u\n", names[kind], runs[kind].hits);
    }
    require(runs[CHAIR_FILTER_NONE].heading != runs[CHAIR_FILTER_LOW_PASS].heading &&
            runs[CHAIR_FILTER_NONE].heading != runs[CHAIR_FILTER_ADAPTIVE].heading,
            "filtered paths differ from raw steering");
    puts("T4 PASS paired doorway replay");
    return 0;
}

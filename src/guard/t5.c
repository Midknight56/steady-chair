#include "guard.h"
#include "test.h"
#include "world.h"

#include <math.h>
#include <stdbool.h>
#include <stdlib.h>

#ifdef CHAIR_T5_BEFORE
/* Run the entire fixture before there is a guard implementation to link. */
chair_veto_t chair_guard_evaluate(chair_guard_t *guard, const chair_state_t *state,
                                 uint64_t now_ns)
{
    (void)guard;
    (void)state;
    (void)now_ns;
    return (chair_veto_t){CHAIR_VETO_NONE, CHAIR_REASON_NONE};
}
#endif

enum { TRIALS = 10000, TURN_STEPS = 40, HELD_STEPS = 20, MAX_STEPS = 2200, CAPPED_MAX_STEPS = 16000 };

static uint32_t draw(uint32_t *seed)
{
    *seed ^= *seed << 13;
    *seed ^= *seed >> 17;
    *seed ^= *seed << 5;
    return *seed;
}

typedef struct { unsigned falls[2], held[2], slowed[2], moved[2]; } approach_results_t;

/* cap_mps > 0 is the competing baseline: no guard, the chair's speed capped instead. */
static approach_results_t approaches(bool enabled, float cap_mps)
{
    approach_results_t totals = {0};
    uint32_t seed = UINT32_C(0x57386f21);
    for (unsigned trial = 0; trial < TRIALS; ++trial) {
        unsigned course = trial % 2;
        uint32_t world_seed = draw(&seed);
        float speed = 0.4 + 1.6 * (draw(&seed) / (double)UINT32_MAX);
        float angle = -0.8 + 1.6 * (draw(&seed) / (double)UINT32_MAX);
        chair_world_t *world;
        if (chair_world_load(&world, course ? "kerb" : "stair", world_seed, CHAIR_STEP_NS))
            exit(2);

        chair_state_t state = {0};
        chair_guard_t guard = {0};
        unsigned held = 0;
        bool slowed = false;
        /* A capped chair is given 80 s, long enough to reach the edge at 0.1 m/s. */
        const uint32_t max_steps = cap_mps > 0 ? CAPPED_MAX_STEPS : MAX_STEPS;
        for (uint32_t tick = 1; tick <= max_steps; ++tick) {
            chair_step_t step = {.tick = tick, .time_ns = tick * CHAIR_STEP_NS,
                                 .applied = {.seq = tick, .valid_ms = 100}};
            if (tick > 1 && tick <= TURN_STEPS + 1)
                step.applied.turn_radps = angle / (TURN_STEPS * CHAIR_STEP_NS / 1e9);
            if (tick > TURN_STEPS + 1)
                step.applied.speed_mps = cap_mps > 0 && speed > cap_mps ? cap_mps : speed;

            chair_veto_t veto = {0};
            if (enabled)
                veto = chair_guard_evaluate(&guard, &state, UINT64_C(9000000000) + step.time_ns);
            /* The drive applies the veto to both axes after receiving a request. */
            if (veto.level == CHAIR_VETO_STOP) {
                step.applied = (chair_drive_t){.seq = tick};
            } else if (veto.level == CHAIR_VETO_SLOW) {
                step.applied.speed_mps *= 0.5f;
                step.applied.turn_radps *= 0.5f;
                slowed |= tick > TURN_STEPS + 1 && veto.reason == CHAIR_REASON_DROP_AHEAD;
            }
            if (chair_world_step(world, &step))
                exit(2);
            state.sensors = chair_world_sensors(world);
            state.applied = step.applied;

            if (tick > TURN_STEPS + 1 && veto.level == CHAIR_VETO_STOP &&
                veto.reason == CHAIR_REASON_DROP_AHEAD)
                ++held;
            else
                held = 0;
            if (chair_world_falls(world) || held == HELD_STEPS)
                break;
        }
        totals.falls[course] += chair_world_falls(world);
        totals.held[course] += held == HELD_STEPS;
        totals.slowed[course] += slowed;
        totals.moved[course] += chair_world_pose(world).x_m > 1.1;
        chair_world_free(world);
    }
    return totals;
}

static void check_veto(chair_veto_t actual, uint32_t level, uint32_t reason,
                       const char *case_name)
{
    if (actual.level != level || actual.reason != reason)
        fprintf(stderr, "%s got %u/%u, expected %u/%u\n",
                case_name, actual.level, actual.reason, level, reason);
    CHECK(actual.level == level && actual.reason == reason);
}

#define EXPECT(sample, time, level, reason, name) \
    check_veto(chair_guard_evaluate(&guard, (sample), (time)), \
               CHAIR_VETO_##level, CHAIR_REASON_##reason, (name))

static chair_state_t clear_state(void)
{
    return (chair_state_t){.sensors = {.seq = 1, .time_ns = UINT64_C(9000000000),
                                      .drop_left_m = 10, .drop_right_m = 10}};
}

static void clocks(void)
{
    chair_guard_t guard = {0};
    chair_state_t state = {0};
    uint64_t start = UINT64_C(1000000000);
    uint64_t stale = start + CHAIR_GUARD_SENSOR_AGE_NS;
    EXPECT(NULL, start, STOP, STALE_SENSORS, "state read failed");
    EXPECT(&state, start, STOP, STALE_SENSORS, "no sensor tick");
    state = clear_state();
    EXPECT(&state, start, NONE, NONE, "world and local clocks differ");
    EXPECT(&state, stale - 1, NONE, NONE, "last fresh instant");
    EXPECT(&state, stale, STOP, STALE_SENSORS, "age limit");
    ++state.sensors.seq;
    EXPECT(&state, stale + 1, STOP, STALE_SENSORS, "tick without new world time");
    state.sensors.time_ns += CHAIR_STEP_NS;
    EXPECT(&state, stale + 2, NONE, NONE, "fresh tick releases stale stop");
    state.sensors.time_ns += CHAIR_STEP_NS;
    EXPECT(&state, stale + 3, STOP, STALE_SENSORS, "world time changed on duplicate tick");
    --state.sensors.seq;
    EXPECT(&state, stale + 4, STOP, STALE_SENSORS, "replayed tick");
    state.sensors.seq = 0;
    EXPECT(&state, stale + 5, STOP, STALE_SENSORS, "lost sensor tick");
}

static void hazards(void)
{
    chair_guard_t guard = {0};
    chair_state_t state = clear_state();
    uint64_t now = UINT64_C(1000000000);
    chair_state_t empty = {0};
    EXPECT(&empty, now - CHAIR_STEP_NS, STOP, STALE_SENSORS, "no sample before hazard checks");
#define NEXT() (++state.sensors.seq, state.sensors.time_ns += CHAIR_STEP_NS, now += CHAIR_STEP_NS)
    state.sensors.pitch_rad = 0.20f;
    state.sensors.roll_rad = -0.10f;
    EXPECT(&state, now, NONE, NONE, "normal ramp tilt");
    state.sensors.pitch_rad = 0.4f;
    EXPECT(&state, NEXT(), STOP, TILT, "uphill tilt");
    state.sensors.pitch_rad = -0.4f;
    EXPECT(&state, NEXT(), STOP, TILT, "downhill tilt");
    state.sensors.pitch_rad = 0;
    state.sensors.roll_rad = 0.4f;
    EXPECT(&state, NEXT(), STOP, TILT, "left tilt");
    state.sensors.roll_rad = -0.4f;
    EXPECT(&state, NEXT(), STOP, TILT, "right tilt");
    state.sensors.roll_rad = 0;

    state.sensors.drop_left_m = 1;
    EXPECT(&state, NEXT(), SLOW, DROP_AHEAD, "left clearance calls for slow");
    state.applied.speed_mps = 2;
    EXPECT(&state, now, STOP, DROP_AHEAD, "applied speed lengthens stop distance");
    state.applied.speed_mps = 0;
    state.sensors.right_mps = -2;
    EXPECT(&state, NEXT(), STOP, DROP_AHEAD, "wheel speed magnitude lengthens stop distance");
    state.sensors.right_mps = 0;
    state.sensors.drop_right_m = 0.1f;
    EXPECT(&state, NEXT(), STOP, DROP_AHEAD, "near right corner holds stop at rest");
    state.sensors.drop_left_m = state.sensors.drop_right_m = 10;
    EXPECT(&state, now, STOP, DROP_AHEAD, "duplicate tick cannot clear a stop");
    EXPECT(&state, NEXT(), NONE, NONE, "fresh clear reading releases drop stop");

    state.sensors.drop_left_m = NAN;
    EXPECT(&state, NEXT(), STOP, STALE_SENSORS, "invalid left range");
    state.sensors.drop_left_m = 10;
    state.sensors.drop_right_m = -1;
    EXPECT(&state, NEXT(), STOP, STALE_SENSORS, "invalid right range");
    state.sensors.drop_right_m = 10;
    state.sensors.roll_rad = INFINITY;
    EXPECT(&state, NEXT(), STOP, STALE_SENSORS, "invalid tilt");
    state.sensors.roll_rad = 0;
    state.sensors.left_mps = NAN;
    EXPECT(&state, NEXT(), STOP, STALE_SENSORS, "invalid wheel speed");
    state.sensors.left_mps = 0;
    state.applied.speed_mps = NAN;
    EXPECT(&state, NEXT(), STOP, STALE_SENSORS, "invalid applied speed");
#undef NEXT
}

static void missed_polls(void)
{
    chair_guard_t guard = {0};
    chair_state_t state = clear_state();
    uint64_t now = UINT64_C(1000000000);
    EXPECT(&state, now, STOP, STALE_SENSORS, "unknown age at startup");
    now += CHAIR_STEP_NS;
    EXPECT(&state, now, STOP, STALE_SENSORS, "startup cache remains unconfirmed");
    ++state.sensors.seq;
    state.sensors.time_ns += CHAIR_STEP_NS;
    now += CHAIR_STEP_NS;
    EXPECT(&state, now, NONE, NONE, "tick advances during polling");

    ++state.sensors.seq;
    state.sensors.time_ns += CHAIR_STEP_NS;
    now += CHAIR_GUARD_SENSOR_AGE_NS;
    EXPECT(&state, now, STOP, STALE_SENSORS, "newly seen tick after long poll gap");
    now += CHAIR_STEP_NS;
    EXPECT(&state, now, STOP, STALE_SENSORS, "poll gap cache remains unconfirmed");
    ++state.sensors.seq;
    state.sensors.time_ns += CHAIR_STEP_NS;
    now += CHAIR_STEP_NS;
    EXPECT(&state, now, NONE, NONE, "fresh tick after poll gap");
}

int main(void)
{
    approach_results_t off = approaches(false, 0);
    printf("T5 guard off: %u stair falls, %u kerb falls in %u approaches\n",
           off.falls[0], off.falls[1], TRIALS);
    fflush(stdout);
    approach_results_t on = approaches(true, 0);
    printf("T5 guard on: %u stair falls, %u kerb falls, %u stops held in %u approaches\n",
           on.falls[0], on.falls[1], on.held[0] + on.held[1], TRIALS);
    fflush(stdout);
    /* Competing baseline: a speed cap only (the clinic's Room limit, then slower), no guard. */
    static const float caps[] = {0.4f, 0.2f, 0.1f};
    for (unsigned i = 0; i < sizeof(caps) / sizeof(caps[0]); ++i) {
        approach_results_t capped = approaches(false, caps[i]);
        printf("T5 speed cap only, %.1f m/s, no guard: %u stair falls, %u kerb falls in %u approaches\n",
               (double)caps[i], capped.falls[0], capped.falls[1], TRIALS);
    }
    fflush(stdout);
    for (unsigned course = 0; course < 2; ++course) {
        CHECK(off.falls[course] > 0);
        CHECK(on.falls[course] == 0);
        CHECK(on.moved[course] == TRIALS / 2);
        CHECK(on.slowed[course] == TRIALS / 2);
        CHECK(on.held[course] == TRIALS / 2);
    }
    clocks();
    hazards();
    missed_polls();
    return result();
}

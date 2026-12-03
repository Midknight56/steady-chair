#include "guard.h"
#include "test.h"
#include "world.h"

#include <math.h>
#include <stdio.h>
#include <stdbool.h>
#include <stdlib.h>
#include <string.h>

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

enum { TRIALS = 10000, TURN_STEPS = 40, HELD_STEPS = 20, MAX_STEPS = 2200, LONG_STEPS = 16000 };
/* Steps per approach: 11 s by default; --long-cap uses 80 s. */
static unsigned max_steps = MAX_STEPS;
enum { MAX_DELAY_MS = 100, AGE_STEP_MS = 10, FIXED_DELAY_MS = 40 };
#define NS_PER_MS UINT64_C(1000000)
#define AGE_WARMUP_STEPS (MAX_DELAY_MS * NS_PER_MS / CHAIR_STEP_NS + 2)
/* Progress measure: the chair's own drop sensors read the edge within this range. */
#define NEAR_EDGE_M 1.0
#define SLOW_ZONE_CAP_MPS 0.4f

typedef enum { UNGUARDED, SEPARATE_GUARD, INLINE_GUARD, SLOW_ZONE } approach_mode_t;

static uint32_t draw(uint32_t *seed)
{
    *seed ^= *seed << 13;
    *seed ^= *seed >> 17;
    *seed ^= *seed << 5;
    return *seed;
}

typedef struct {
    unsigned falls[2], held[2], slowed[2], moved[2], near[2], zone_stops[2];
    unsigned false_stops;
    double near_s[2], closest_m[2];
} approach_results_t;

typedef struct {
    unsigned delay_ms, limit_ms;
} age_case_t;

static chair_veto_t delayed_veto(chair_guard_t *guard, chair_state_t state,
                                 chair_sensors_t sample, uint64_t now_ns, uint64_t limit_ns)
{
    /* The test knows when the sample was taken. The live guard only knows when it arrived. */
    if (!sample.seq || state.sensors.time_ns - sample.time_ns >= limit_ns)
        return (chair_veto_t){CHAIR_VETO_STOP, CHAIR_REASON_STALE_SENSORS};
    state.sensors = sample;
    return chair_guard_evaluate(guard, &state, now_ns);
}

/* cap_mps > 0 is the competing baseline: no guard, the chair's speed capped instead. */
static approach_results_t approaches(approach_mode_t mode, float cap_mps, const age_case_t *age,
                                     unsigned drop_percent)
{
    approach_results_t totals = {0};
    const unsigned warmup = age ? AGE_WARMUP_STEPS : 0;
    const unsigned delay = age ? age->delay_ms * NS_PER_MS / CHAIR_STEP_NS : 0;
    uint32_t seed = UINT32_C(0x57386f21);
    uint32_t sensor_seed = UINT32_C(0x92c71a4b);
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
        chair_guard_t fresh_guard = {0};
        chair_sensors_t history[AGE_WARMUP_STEPS] = {0};
        unsigned held = 0;
        bool slowed = false, false_stop = false, zone_stopped = false;
        /* Every arm, guard or cap, gets the same 11 s and the same seeded paths. */
        double closest = 10, near_s = 0;
        for (uint32_t tick = 1; tick <= warmup + max_steps; ++tick) {
            unsigned trial_tick = tick > warmup ? tick - warmup : 0;
            chair_step_t step = {.tick = tick, .time_ns = tick * CHAIR_STEP_NS,
                                 .applied = {.seq = tick, .valid_ms = 100}};
            chair_veto_t veto = {0};
            uint64_t now_ns = UINT64_C(9000000000) + step.time_ns;
            if (mode == SEPARATE_GUARD && !age)
                veto = chair_guard_evaluate(&guard, &state, now_ns);

            if (trial_tick > 1 && trial_tick <= TURN_STEPS + 1)
                step.applied.turn_radps = angle / (TURN_STEPS * CHAIR_STEP_NS / 1e9);
            if (trial_tick > TURN_STEPS + 1)
                step.applied.speed_mps = cap_mps > 0 && speed > cap_mps ? cap_mps : speed;

            if (age) {
                unsigned slot = tick > delay ? (tick - 1 - delay) % AGE_WARMUP_STEPS : 0;
                veto = delayed_veto(&guard, state, history[slot], now_ns, age->limit_ms * NS_PER_MS);
                chair_veto_t fresh = chair_guard_evaluate(&fresh_guard, &state, now_ns);
                if (veto.level == CHAIR_VETO_STOP && (step.applied.speed_mps || step.applied.turn_radps))
                    false_stop |= fresh.level != CHAIR_VETO_STOP || fresh.reason != CHAIR_REASON_DROP_AHEAD;
            } else if (mode == INLINE_GUARD) {
                veto = chair_guard_evaluate(&guard, &state, now_ns);
            } else if (mode == SLOW_ZONE && step.applied.speed_mps > 0 &&
                       fmin(state.sensors.drop_left_m, state.sensors.drop_right_m) <= NEAR_EDGE_M) {
                step.applied.speed_mps = fminf(step.applied.speed_mps, SLOW_ZONE_CAP_MPS);
                slowed = true;
            }
            /* The drive applies the veto to both axes after receiving a request. */
            if (veto.level == CHAIR_VETO_STOP) {
                step.applied = (chair_drive_t){.seq = tick};
            } else if (veto.level == CHAIR_VETO_SLOW) {
                step.applied.speed_mps *= 0.5f;
                step.applied.turn_radps *= 0.5f;
                slowed |= trial_tick > TURN_STEPS + 1 && veto.reason == CHAIR_REASON_DROP_AHEAD;
            }
            if (mode == SLOW_ZONE && trial_tick > TURN_STEPS + 1 && step.applied.speed_mps <= 0)
                zone_stopped = true;
            if (chair_world_step(world, &step))
                exit(2);
            if (drop_percent)
                chair_world_sample_noisy_drops(world, drop_percent, &sensor_seed, &state.sensors);
            else
                state.sensors = chair_world_sensors(world);
            state.applied = step.applied;
            if (age)
                history[tick % AGE_WARMUP_STEPS] = state.sensors;
            if (!trial_tick)
                continue;
            const double range = fmin(state.sensors.drop_left_m, state.sensors.drop_right_m);
            if (!chair_world_falls(world))
                closest = fmin(closest, range);
            if (near_s == 0 && range <= NEAR_EDGE_M)
                near_s = trial_tick * (CHAIR_STEP_NS / 1e9);

            if (trial_tick > TURN_STEPS + 1 && veto.level == CHAIR_VETO_STOP &&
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
        totals.near[course] += near_s > 0;
        totals.near_s[course] += near_s;
        totals.closest_m[course] += closest;
        totals.zone_stops[course] += zone_stopped;
        totals.false_stops += false_stop;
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

static void print_comparison(const char *label, const approach_results_t *a)
{
    const unsigned near = a->near[0] + a->near[1];
    printf("T5 %s: %u falls, %u of %u reached 1.0 m, %.2f s to 1.0 m, closest %.2f m\n", label,
           a->falls[0] + a->falls[1], near, TRIALS,
           near ? (a->near_s[0] + a->near_s[1]) / near : 0.0,
           (a->closest_m[0] + a->closest_m[1]) / TRIALS);
}

static int run_t5(void)
{
    approach_results_t off = approaches(UNGUARDED, 0, NULL, 0);
    printf("T5 guard off: %u stair falls, %u kerb falls in %u approaches\n",
           off.falls[0], off.falls[1], TRIALS);
    fflush(stdout);
    approach_results_t on = approaches(SEPARATE_GUARD, 0, NULL, 0);
    printf("T5 guard on: %u stair falls, %u kerb falls, %u stops held in %u approaches\n",
           on.falls[0], on.falls[1], on.held[0] + on.held[1], TRIALS);
    fflush(stdout);
    approach_results_t inline_guard = approaches(INLINE_GUARD, 0, NULL, 0);
    approach_results_t zone = approaches(SLOW_ZONE, 0, NULL, 0);
    static const float caps[] = {0.4f, 0.2f, 0.1f};
    printf("T5 compare over the same 11 s and paths (stair+kerb): falls, reached 1.0 m from edge, "
           "mean time to 1.0 m, mean closest distance\n");
    print_comparison("no guard, no cap", &off);
    print_comparison("guard, no cap", &on);
    print_comparison("guard in filter loop, no cap", &inline_guard);
    print_comparison("slow zone (1.0 m, 0.4 m/s), no stop", &zone);
    printf("T5 slow zone: %u entries with a moving request, %u approaches with a stopped request\n",
           zone.slowed[0] + zone.slowed[1], zone.zone_stops[0] + zone.zone_stops[1]);
    for (unsigned i = 0; i < sizeof(caps) / sizeof(caps[0]); ++i) {
        approach_results_t capped = approaches(UNGUARDED, caps[i], NULL, 0);
        char label[40];
        snprintf(label, sizeof label, "cap %.1f m/s, no guard", (double)caps[i]);
        print_comparison(label, &capped);
    }
    fflush(stdout);
    for (unsigned course = 0; course < 2; ++course) {
        CHECK(off.falls[course] > 0);
        CHECK(on.falls[course] == 0);
        CHECK(on.moved[course] == TRIALS / 2);
        CHECK(on.slowed[course] == TRIALS / 2);
        CHECK(on.held[course] == TRIALS / 2);
        CHECK(inline_guard.falls[course] == 0);
        CHECK(inline_guard.moved[course] == TRIALS / 2);
        CHECK(inline_guard.slowed[course] == TRIALS / 2);
        CHECK(inline_guard.held[course] == TRIALS / 2);
        CHECK(zone.slowed[course] == TRIALS / 2);
        CHECK(zone.zone_stops[course] == 0);
    }
    clocks();
    hazards();
    missed_polls();
    return result();
}

#if !defined(__QNXNTO__) && !defined(CHAIR_T5_BEFORE)
static int run_noisy(void)
{
    static const unsigned losses[] = {5, 20};
    bool fell = false;
    for (unsigned i = 0; i < sizeof(losses) / sizeof(losses[0]); ++i) {
        approach_results_t totals = approaches(SEPARATE_GUARD, 0, NULL, losses[i]);
        unsigned falls = totals.falls[0] + totals.falls[1];
        printf("T5 noisy (%u%% missed updates): %u falls, %u stops held in %u approaches\n",
               losses[i], falls, totals.held[0] + totals.held[1], TRIALS);
        fell |= falls != 0;
    }
    return fell ? 1 : 0;
}

static void print_age_row(unsigned value, age_case_t age)
{
    approach_results_t totals = approaches(SEPARATE_GUARD, 0, &age, 0);
    unsigned near = totals.near[0] + totals.near[1];
    printf("%u\t%u\t%u\t%u\t", value, totals.falls[0] + totals.falls[1],
           totals.false_stops, near);
    if (near)
        printf("%.2f\n", (totals.near_s[0] + totals.near_s[1]) / near);
    else
        puts("n/a");
    fflush(stdout);
}

static int run_long_cap(void)
{
    /* The same seeded paths as T5, but each approach gets 80 s instead of 11 s. A slow cap
     * only delays the fall; given time, it reaches the edge. */
    static const float caps[] = {0.4f, 0.2f, 0.1f};
    max_steps = LONG_STEPS;
    printf("T5 long: the same %u stair and kerb paths, %u s per approach\n", TRIALS,
           (unsigned)(LONG_STEPS * CHAIR_STEP_NS / UINT64_C(1000000000)));
    approach_results_t on = approaches(SEPARATE_GUARD, 0, NULL, 0);
    printf("T5 long guard, no cap: %u falls, %u stops held\n", on.falls[0] + on.falls[1],
           on.held[0] + on.held[1]);
    fflush(stdout);
    for (unsigned i = 0; i < 3; ++i) {
        approach_results_t a = approaches(UNGUARDED, caps[i], NULL, 0);
        printf("T5 long cap %.1f m/s, no guard: %u falls\n", (double)caps[i], a.falls[0] + a.falls[1]);
        fflush(stdout);
    }
    return 0;
}

static int run_age_sweep(void)
{
    const unsigned shipped_limit_ms = CHAIR_GUARD_SENSOR_AGE_NS / NS_PER_MS;
    puts("Command: build/host/chair-guard-t5 --sensor-age");
    printf("Each row uses the same %u stair and kerb approaches and %u s limit as T5.\n",
           TRIALS, (unsigned)(MAX_STEPS * CHAIR_STEP_NS / UINT64_C(1000000000)));
    puts("False stop: a stop blocks a motion request when fresh data shows no edge within the guard's stop distance.");
    puts("Each approach counts at most once. Mean time uses only approaches that reached 1.0 m.");
    printf("\nDelay sweep with the shipped %u ms limit\n", shipped_limit_ms);
    puts("Delay (ms)\tFalls\tFalse stops\tReached 1.0 m\tMean time (s)");
    for (unsigned delay = 0; delay <= MAX_DELAY_MS; delay += AGE_STEP_MS)
        print_age_row(delay, (age_case_t){delay, shipped_limit_ms});

    printf("\nLimit sweep with a fixed %u ms delay\n", FIXED_DELAY_MS);
    puts("Limit (ms)\tFalls\tFalse stops\tReached 1.0 m\tMean time (s)");
    for (unsigned limit = 20; limit <= MAX_DELAY_MS; limit += AGE_STEP_MS)
        print_age_row(limit, (age_case_t){FIXED_DELAY_MS, limit});
    return 0;
}

int main(int argc, char **argv)
{
    if (argc == 1)
        return run_t5();
    if (argc == 2 && strcmp(argv[1], "--sensor-age") == 0)
        return run_age_sweep();
    if (argc == 2 && strcmp(argv[1], "--long-cap") == 0)
        return run_long_cap();
    if (argc == 2 && strcmp(argv[1], "--noisy") == 0)
        return run_noisy();
    fputs("Usage: chair-guard-t5 [--sensor-age | --long-cap | --noisy]\n", stderr);
    return 2;
}
#else
int main(void)
{
    return run_t5();
}
#endif

#include "loop.h"
#include "world.h"

#include <errno.h>
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

/* Doorway measurement provided by the simulation. */
double chair_world_doorway_clearance_m(const chair_world_t *world);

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

enum { RECORD_HZ = 100 };

static void check_preset(void)
{
    chair_loop_t loop;
    require(chair_loop_init(&loop, CHAIR_FILTER_ADAPTIVE, 0) == 0, "start adaptive loop");
    printf("T4 preset %.0f to %.0f Hz, gain %.2f\n", (double)loop.settings.tremor_min_hz,
           (double)loop.settings.tremor_max_hz, (double)loop.settings.adaptation_gain);
    require(loop.settings.low_pass_hz == 3.0f && loop.settings.tremor_min_hz == 4.0f &&
            loop.settings.tremor_max_hz == 8.0f && loop.settings.adaptation_gain == .8f,
            "loop preset must match bench/report.md");
    chair_loop_destroy(&loop);

    require(chair_loop_init(&loop, CHAIR_FILTER_DEFAULT, 0) == 0 &&
            loop.settings.kind == CHAIR_FILTER_ADAPTIVE, "default must be adaptive");
    chair_loop_destroy(&loop);
    puts("T4 PASS adaptive default and bench tuning");
}

static double *read_recording(unsigned count)
{
    double *samples = calloc(count, sizeof(*samples));
    require(samples != NULL, "allocate recording");
    double sum = 0;
    for (unsigned i = 0; i < count; ++i) {
        require(scanf("%lf", &samples[i]) == 1 && isfinite(samples[i]),
                "read the catalogue count of finite velocities");
        sum += samples[i];
    }
    char extra;
    require(scanf(" %c", &extra) == EOF && !ferror(stdin), "recording has extra data");

    const double mean = sum / count;
    double peak = 0;
    for (unsigned i = 0; i < count; ++i) {
        samples[i] -= mean;
        peak = fmax(peak, fabs(samples[i]));
    }
    require(isfinite(peak) && peak > 0, "recording must vary");
    for (unsigned i = 0; i < count; ++i)
        samples[i] = samples[i] / peak * .30;
    return samples;
}

typedef struct {
    uint32_t hits;
    unsigned passes;
    double clearance_mm, wobble_mm;
} replay_result_t;

static replay_result_t replay(unsigned kind, unsigned seed, const double *samples, unsigned count,
                              const char *course)
{
    const unsigned steps = count * CHAIR_LOOP_HZ / RECORD_HZ;
    const uint64_t start = 1000 * CHAIR_STEP_NS;
    chair_loop_t loop;
    chair_world_t *world;
    unsigned passed = 0;
    require(chair_loop_init(&loop, kind, start) == 0, "start replay loop");
    require(chair_world_load(&world, course, seed, CHAIR_STEP_NS) == 0, "load doorway");
    double min_y = chair_world_pose(world).y_m;
    double max_y = min_y;
    for (unsigned i = 0; i < steps; ++i) {
        const uint64_t now = start + (i + 1) * CHAIR_STEP_NS;
        const double position = (double)i * RECORD_HZ / CHAIR_LOOP_HZ;
        const unsigned left = (unsigned)position;
        const unsigned right = left + 1 < count ? left + 1 : left;
        chair_joy_t joy = sample(i + 1, now, CHAIR_SOURCE_RECORDED);
        joy.x = (float)(samples[left] + (position - left) * (samples[right] - samples[left]));
        joy.y = i >= 2 * CHAIR_LOOP_HZ && i < 9 * CHAIR_LOOP_HZ ? .65f : 0;
        chair_step_t step = {.tick = i + 1, .time_ns = (i + 1) * CHAIR_STEP_NS};
        require(chair_loop_accept(&loop, &joy, now) == 0, "accept replay sample");
        require(chair_loop_tick(&loop, now, &step.applied) == 0 &&
                step.applied.seq == joy.seq, "drive one command per replay tick");
        require(chair_world_step(world, &step) == 0, "advance world exactly once");
        chair_pose_t pose = chair_world_pose(world);
        if (!passed && i >= 2 * CHAIR_LOOP_HZ && i < 9 * CHAIR_LOOP_HZ) {
            min_y = fmin(min_y, pose.y_m);
            max_y = fmax(max_y, pose.y_m);
        }
        /* The doorway is at x = 3 m and the body radius is 0.40 m. */
        passed |= pose.x_m >= 3.40;
        chair_loop_commit(&loop, &step.applied);
    }
    require(chair_world_sensors(world).time_ns == steps * CHAIR_STEP_NS, "fixed course clock");
    replay_result_t result = {chair_world_wall_hits(world), passed,
                              1000 * chair_world_doorway_clearance_m(world),
                              1000 * (max_y - min_y)};
    chair_world_free(world);
    chair_loop_destroy(&loop);
    return result;
}

static unsigned read_count(const char *text, unsigned min, unsigned max)
{
    char *end;
    const unsigned long count = strtoul(text, &end, 10);
    require(end != text && *end == '\0' && count >= min && count <= max, "invalid replay count");
    return (unsigned)count;
}

int main(int argc, char **argv)
{
    if (argc == 1) {
        check_loop();
        check_preset();
        return 0;
    }

    require((argc == 4 || argc == 5) && strcmp(argv[1], "--course") == 0,
            "use --course SAMPLE_COUNT SEED_COUNT [doorway|doorway-narrow] with a recording on standard input");
    const char *course = argc == 5 ? argv[4] : "doorway";
    require(strcmp(course, "doorway") == 0 || strcmp(course, "doorway-narrow") == 0,
            "choose a doorway course");
    const unsigned count = read_count(argv[2], 9 * RECORD_HZ, UINT32_MAX / CHAIR_LOOP_HZ);
    const unsigned seeds = read_count(argv[3], 1, 1024);
    double *samples = read_recording(count);
    for (unsigned kind = CHAIR_FILTER_NONE; kind <= CHAIR_FILTER_ADAPTIVE; ++kind) {
        uint64_t hits = 0;
        unsigned passes = 0;
        double clearance_mm = INFINITY, sum_wobble_mm = 0;
        for (unsigned seed = 0; seed < seeds; ++seed) {
            const replay_result_t run = replay(kind, seed, samples, count, course);
            hits += run.hits;
            passes += run.passes;
            clearance_mm = fmin(clearance_mm, run.clearance_mm);
            sum_wobble_mm += run.wobble_mm;
        }
        printf("%u %llu %u %.9f %.9f\n", kind, (unsigned long long)hits, passes,
               clearance_mm, sum_wobble_mm / seeds);
    }
    free(samples);
    return 0;
}

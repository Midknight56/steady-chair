/* Door profile replay: a driver who aims for the doorway, with real tremor added.
 *
 * T4 holds the steering open loop, so its 815 mm pass count is set mostly by the
 * start offset. This replay adds a simple driver who sees the chair and steers
 * toward the centre of the opening after a reaction delay, and keeps pushing
 * forward until the chair is through or 30 s pass. The same held out tremor is
 * added to the driver's steering. It compares the Travel profile with the Room
 * profile (the door profile), for each filter, in the 815 mm doorway.
 *
 * Output, one line per profile and filter:
 *   profile filter passes hits seconds_to_pass_sum
 */
#include "loop.h"
#include "world.h"

#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

enum { RECORD_HZ = 100, MAX_SECONDS = 30, DELAY_STEPS = 60 /* 0.3 s reaction */ };

static const double door_x = 3.0, door_y = 2.0, through_x = 3.40;
/* Driver gains, fixed for every profile and filter (chosen once on filter None, Travel). */
static double aim_gain = 8.0;
static double tremor_scale = 1.0;

static void require(int ok, const char *message)
{
    if (!ok) {
        fprintf(stderr, "DOOR FAIL %s\n", message);
        exit(EXIT_FAILURE);
    }
}

static double *read_recording(unsigned count)
{
    double *samples = calloc(count, sizeof(*samples));
    require(samples != NULL, "allocate recording");
    double sum = 0;
    for (unsigned i = 0; i < count; ++i) {
        require(scanf("%lf", &samples[i]) == 1 && isfinite(samples[i]), "read the recording");
        sum += samples[i];
    }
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

static void room_profile(chair_loop_t *loop)
{
    /* The clinic's Room profile, src/clinic/clinic.py and src/filter/settings.c. */
    chair_filter_settings_t settings = loop->settings;
    settings.max_speed_mps = .4f;
    settings.max_turn_radps = .6f;
    settings.max_accel_mps2 = .3f;
    settings.max_turn_accel_radps2 = 2;
    require(chair_loop_apply_settings(loop, &settings) == 0, "apply Room profile");
}

typedef struct { unsigned passed; uint32_t hits; double seconds; } door_result_t;

static door_result_t replay(unsigned kind, int room, unsigned seed, const double *samples,
                            unsigned count)
{
    const unsigned steps = MAX_SECONDS * CHAIR_LOOP_HZ;
    const uint64_t start = 1000 * CHAIR_STEP_NS;
    chair_loop_t loop;
    chair_world_t *world;
    require(chair_loop_init(&loop, kind, start) == 0, "start loop");
    if (room)
        room_profile(&loop);
    require(chair_world_load(&world, "doorway-narrow", seed, CHAIR_STEP_NS) == 0, "load doorway");
    chair_pose_t seen[DELAY_STEPS];
    for (unsigned i = 0; i < DELAY_STEPS; ++i)
        seen[i] = chair_world_pose(world);
    door_result_t result = {0};
    for (unsigned i = 0; i < steps && !result.passed; ++i) {
        const uint64_t now = start + (i + 1) * CHAIR_STEP_NS;
        /* The driver acts on where the chair was one reaction time ago. */
        const chair_pose_t pose = seen[i % DELAY_STEPS];
        const double ahead = fmax(door_x + 0.2 - pose.x_m, 0.2);
        const double wanted = atan2(door_y - pose.y_m, ahead);
        double aim = aim_gain * remainder(wanted - pose.heading_rad, 6.2831853071795864769);
        const double position = fmod((double)i * RECORD_HZ / CHAIR_LOOP_HZ, count - 1);
        const unsigned left = (unsigned)position;
        const double tremor = samples[left] + (position - left) * (samples[left + 1] - samples[left]);
        double x = fmax(-1, fmin(1, aim + tremor_scale * tremor));
        chair_joy_t joy = {.type = CHAIR_JOY_MSG, .seq = i + 1, .capture_ns = now, .x = (float)x,
                           .y = .65f, .source = CHAIR_SOURCE_RECORDED, .valid_ms = 120};
        chair_step_t step = {.tick = i + 1, .time_ns = (i + 1) * CHAIR_STEP_NS};
        require(chair_loop_accept(&loop, &joy, now) == 0, "accept sample");
        require(chair_loop_tick(&loop, now, &step.applied) == 0, "one command per tick");
        require(chair_world_step(world, &step) == 0, "advance world");
        chair_loop_commit(&loop, &step.applied);
        seen[i % DELAY_STEPS] = chair_world_pose(world);
        if (chair_world_pose(world).x_m >= through_x) {
            result.passed = 1;
            result.seconds = (i + 1) / (double)CHAIR_LOOP_HZ;
        }
    }
    result.hits = chair_world_wall_hits(world);
    chair_world_free(world);
    chair_loop_destroy(&loop);
    return result;
}

int main(int argc, char **argv)
{
    require(argc == 3 || argc == 5, "use SAMPLE_COUNT SEED_COUNT [GAIN TREMOR_SCALE] with a recording on standard input");
    if (argc == 5) {
        aim_gain = strtod(argv[3], NULL);
        tremor_scale = strtod(argv[4], NULL);
    }
    const unsigned count = (unsigned)strtoul(argv[1], NULL, 10);
    const unsigned seeds = (unsigned)strtoul(argv[2], NULL, 10);
    require(count >= 2 * RECORD_HZ && seeds >= 1 && seeds <= 1024, "invalid counts");
    double *samples = read_recording(count);
    for (int room = 0; room <= 1; ++room) {
        for (unsigned kind = CHAIR_FILTER_NONE; kind <= CHAIR_FILTER_ADAPTIVE; ++kind) {
            unsigned passes = 0;
            unsigned long long hits = 0;
            double seconds = 0;
            for (unsigned seed = 0; seed < seeds; ++seed) {
                door_result_t run = replay(kind, room, seed, samples, count);
                passes += run.passed;
                hits += run.hits;
                seconds += run.seconds;
            }
            printf("%d %u %u %llu %.6f\n", room, kind, passes, hits, seconds);
        }
    }
    free(samples);
    return 0;
}

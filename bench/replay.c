#include "control.h"
#include "world.h"

#include <inttypes.h>
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

enum { RECORD_HZ = 100, RECORD_COUNT = 6282, TICKS = RECORD_COUNT * CHAIR_LOOP_HZ / RECORD_HZ };
static const uint32_t seed = 42;
static const double peak_travel = 0.30;
static const double tau = 6.283185307179586;
static const chair_filter_settings_t preset = {
    .sample_hz = CHAIR_LOOP_HZ,
    .low_pass_hz = 3.0f, .tremor_min_hz = 4.0f, .tremor_max_hz = 8.0f,
    .adaptation_gain = 0.08f, .dead_band = 0.05f, .shaping_exponent = 1.0f,
    .max_speed_mps = 0.80f, .max_turn_radps = 1.0f,
    .max_accel_mps2 = 0.60f, .max_turn_accel_radps2 = 4.0f, .valid_ms = 20,
};

typedef struct {
    chair_pose_t pose[TICKS];
    float steering[TICKS];
    uint64_t time_ns;
    uint32_t hits;
} replay_t;

static void require(int ok, const char *message)
{
    if (!ok) {
        fprintf(stderr, "Bench error: %s\n", message);
        exit(EXIT_FAILURE);
    }
}

static void read_recording(const char *path, double samples[RECORD_COUNT])
{
    FILE *file = fopen(path, "r");
    require(file != NULL, "open the recording");
    double sum = 0;
    for (unsigned i = 0; i < RECORD_COUNT; ++i) {
        require(fscanf(file, "%lf", &samples[i]) == 1 && isfinite(samples[i]),
                "expected 6282 finite velocities");
        sum += samples[i];
    }
    char extra;
    require(fscanf(file, " %c", &extra) == EOF && !ferror(file), "recording has extra data");
    fclose(file);

    const double mean = sum / RECORD_COUNT;
    double peak = 0;
    for (unsigned i = 0; i < RECORD_COUNT; ++i) {
        samples[i] -= mean;
        peak = fmax(peak, fabs(samples[i]));
    }
    require(isfinite(peak) && peak > 0, "recording must vary");
    for (unsigned i = 0; i < RECORD_COUNT; ++i)
        samples[i] = samples[i] / peak * peak_travel;
}

static float steering_at(const double *samples, unsigned index)
{
    const double position = (double)index * RECORD_HZ / CHAIR_LOOP_HZ;
    const unsigned left = (unsigned)position;
    const unsigned right = left + 1 < RECORD_COUNT ? left + 1 : left;
    const double mix = position - left;
    return (float)(samples[left] + mix * (samples[right] - samples[left]));
}

static chair_filter_t *new_filter(chair_filter_settings_t settings)
{
    chair_filter_t *filter = NULL;
    require(chair_filter_init(&filter, &settings) == 0, "create filter");
    return filter;
}

static chair_axes_t filter_sample(chair_filter_t *filter, unsigned index, float x, float y)
{
    chair_joy_t sample = {
        .type = CHAIR_JOY_MSG, .seq = index + 1, .capture_ns = index * CHAIR_STEP_NS,
        .x = x, .y = y, .source = CHAIR_SOURCE_RECORDED, .valid_ms = preset.valid_ms,
    };
    chair_axes_t clean;
    require(chair_filter_step(filter, &sample, &clean) == 0, "filter sample");
    return clean;
}

static void replay(chair_filter_settings_t settings, const double *samples, replay_t *result)
{
    chair_filter_t *filter = new_filter(settings);
    chair_world_t *world = NULL;
    require(chair_world_load(&world, "doorway", seed, CHAIR_STEP_NS) == 0, "load doorway");
    chair_drive_t previous = {0};
    for (unsigned i = 0; i < TICKS; ++i) {
        const float x = samples ? steering_at(samples, i) : 0;
        const float y = i >= 2 * CHAIR_LOOP_HZ && i < 9 * CHAIR_LOOP_HZ ? 0.65f : 0;
        chair_axes_t clean = filter_sample(filter, i, x, y);
        chair_step_t step = {.tick = i + 1, .time_ns = (i + 1) * CHAIR_STEP_NS};
        require(chair_shape_drive(&settings, clean, &previous, CHAIR_STEP_NS / 1e9f,
                                  step.tick, &step.applied) == 0, "shape drive");
        require(chair_world_step(world, &step) == 0, "advance doorway");
        previous = step.applied;
        result->pose[i] = chair_world_pose(world);
        result->steering[i] = clean.x;
    }
    result->time_ns = chair_world_sensors(world).time_ns;
    result->hits = chair_world_wall_hits(world);
    chair_world_free(world);
    chair_filter_free(filter);
}

static double path_error(const replay_t *run, const replay_t *reference)
{
    double squared = 0;
    for (unsigned i = 0; i < TICKS; ++i) {
        double dx = run->pose[i].x_m - reference->pose[i].x_m;
        double dy = run->pose[i].y_m - reference->pose[i].y_m;
        squared += dx * dx + dy * dy;
    }
    return sqrt(squared / TICKS);
}

static uint64_t path_fingerprint(const replay_t *run)
{
    uint64_t hash = UINT64_C(14695981039346656037);
    for (unsigned i = 0; i < TICKS; ++i) {
        const chair_pose_t pose = run->pose[i];
        const double values[] = {pose.x_m, pose.y_m, pose.heading_rad};
        for (unsigned axis = 0; axis < 3; ++axis) {
            uint64_t bits;
            _Static_assert(sizeof(bits) == sizeof(values[0]), "double fingerprint size");
            memcpy(&bits, &values[axis], sizeof(bits));
            for (unsigned shift = 0; shift < 64; shift += 8) {
                hash ^= (bits >> shift) & 255;
                hash *= UINT64_C(1099511628211);
            }
        }
    }
    return hash;
}

static double band_power(const replay_t *run)
{
    double windowed[TICKS];
    double mean = 0;
    for (unsigned i = 0; i < TICKS; ++i)
        mean += run->steering[i];
    mean /= TICKS;
    for (unsigned i = 0; i < TICKS; ++i)
        windowed[i] = (run->steering[i] - mean) * 0.5 * (1 - cos(tau * i / (TICKS - 1)));

    double power = 0;
    for (unsigned bin = (unsigned)ceil(3.0 * TICKS / CHAIR_LOOP_HZ);
         bin <= (unsigned)floor(12.0 * TICKS / CHAIR_LOOP_HZ); ++bin) {
        const double weight = 2 * cos(tau * bin / TICKS);
        double previous = 0, older = 0;
        /* Goertzel recurrence gives the power in one Fourier bin. */
        for (unsigned i = 0; i < TICKS; ++i) {
            double current = windowed[i] + weight * previous - older;
            older = previous;
            previous = current;
        }
        power += previous * previous + older * older - weight * previous * older;
    }
    return power;
}

static double step_delay_ms(chair_filter_settings_t settings)
{
    chair_filter_t *filter = new_filter(settings);
    unsigned i;
    for (i = 0; i < 3 * CHAIR_LOOP_HZ; ++i) {
        const float x = i < CHAIR_LOOP_HZ ? 0 : 0.40f;
        if (filter_sample(filter, i, x, 0).x >= 0.20f)
            break;
    }
    chair_filter_free(filter);
    require(i < 3 * CHAIR_LOOP_HZ, "clean step never reached half of its input");
    return (i - CHAIR_LOOP_HZ) * CHAIR_STEP_NS / 1e6;
}

int main(int argc, char **argv)
{
    require(argc == 2, "provide the checked recording path through bench/report.sh");
    static double samples[RECORD_COUNT];
    static replay_t reference, run;
    read_recording(argv[1], samples);
    chair_filter_settings_t settings = preset;
    replay(settings, NULL, &reference);

    printf("Joystick amplitude scale chosen here. Remove the mean and set the peak to %.2f "
           "of full steering travel. Interpolate to %u Hz and hold the last sample.\n",
           peak_travel, settings.sample_hz);
    printf("Same doorway course and seed %" PRIu32 " for all rows. Forward stick holds "
           "0.65 from 2 to 9 seconds and is zero otherwise.\n", seed);
    printf("Bench preset uses a %.1f Hz cutoff, %.1f to %.1f Hz adaptive tones and a %.2f learning gain.\n",
           (double)settings.low_pass_hz, (double)settings.tremor_min_hz,
           (double)settings.tremor_max_hz, (double)settings.adaptation_gain);
    printf("Dead band %.2f, shaping exponent %.1f, speed limit %.2f m/s, turn limit %.1f rad/s, "
           "acceleration limits %.2f m/s squared and %.1f rad/s squared, command lifetime %u ms.\n",
           (double)settings.dead_band, (double)settings.shaping_exponent,
           (double)settings.max_speed_mps, (double)settings.max_turn_radps,
           (double)settings.max_accel_mps2, (double)settings.max_turn_accel_radps2,
           settings.valid_ms);
    printf("Reference end x %.3f m, wall hits %" PRIu32 ".\n\n",
           reference.pose[TICKS - 1].x_m, reference.hits);
    puts("| Filter | Path error (m) | Simulated time (s) | Wall hits | Tremor cut (%) | Step delay (ms) | Path fingerprint |");
    puts("| --- | ---: | ---: | ---: | ---: | ---: | --- |");
    const char *const names[] = {"None", "Fixed low pass", "Adaptive Fourier"};
    double input_power = 0;
    for (settings.kind = CHAIR_FILTER_NONE; settings.kind <= CHAIR_FILTER_ADAPTIVE; ++settings.kind) {
        replay(settings, samples, &run);
        const double power = band_power(&run);
        if (settings.kind == CHAIR_FILTER_NONE)
            input_power = power;
        require(input_power > 0 && power >= 0, "expected valid power in the test band");
        printf("| %s | %.6f | %.3f | %" PRIu32 " | %.2f | %.1f | %016" PRIx64 " |\n",
               names[settings.kind], path_error(&run, &reference), run.time_ns / 1e9,
               run.hits, 100 * (1 - sqrt(power / input_power)), step_delay_ms(settings),
               path_fingerprint(&run));
    }
}

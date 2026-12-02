#include "control.h"

#include <errno.h>
#include <math.h>
#include <stdio.h>
#include <stdlib.h>

static const double tau = 6.283185307179586;
static chair_filter_settings_t settings = {
    .sample_hz = 200,
    .low_pass_hz = 3.0f,
    .tremor_min_hz = 4.0f,
    .tremor_max_hz = 8.0f,
    .adaptation_gain = 0.08f,
};
static const struct {
    const char *name;
    double min_reduction_pct, max_delay_ms;
} expectations[] = {
    [CHAIR_FILTER_NONE] = {"Bypass", 0.0, 0.0},
    [CHAIR_FILTER_LOW_PASS] = {"Fixed low pass", 50.0, 50.0},
    [CHAIR_FILTER_ADAPTIVE] = {"Adaptive Fourier filter", 75.0, 10.0},
};

static void require(int condition, const char *message)
{
    if (!condition) {
        fprintf(stderr, "FAIL: %s\n", message);
        exit(EXIT_FAILURE);
    }
}

static double seeded_phase(uint32_t *seed)
{
    *seed = UINT32_C(1664525) * *seed + UINT32_C(1013904223);
    return tau * (*seed / 4294967296.0);
}

static chair_filter_t *new_filter(unsigned kind)
{
    chair_filter_settings_t configured = settings;
    configured.kind = kind;
    chair_filter_t *filter = NULL;
    require(chair_filter_init(&filter, &configured) == 0 && filter,
            "create filter");
    return filter;
}

static chair_axes_t step(chair_filter_t *filter, unsigned kind, unsigned i,
                        float x, float y)
{
    const chair_joy_t sample = {
        .type = CHAIR_JOY_MSG, .seq = i + 1,
        .capture_ns = i * UINT64_C(1000000000) / settings.sample_hz,
        .x = x, .y = y, .source = CHAIR_SOURCE_RECORDED, .valid_ms = 20,
    };
    chair_axes_t result;
    require(chair_filter_step(filter, &sample, &result) == 0, "filter sample");
    require(fabsf(result.x) <= 1.0f && fabsf(result.y) <= 1.0f,
            "output stays in joystick range");
    if (kind == CHAIR_FILTER_NONE) {
        require(result.x == x && result.y == y, "bypass returns original axes");
    }
    return result;
}

static double shake_reduction(unsigned kind)
{
    chair_filter_t *filter = new_filter(kind);
    uint32_t seed = 42;
    const double phase_x = seeded_phase(&seed);
    const double phase_y = seeded_phase(&seed);
    const double amplitude_x = 0.20;
    const double amplitude_y = 0.15;
    const unsigned warmup = 6 * settings.sample_hz;
    const unsigned measured = 8 * settings.sample_hz;
    double x_sin = 0, x_cos = 0, y_sin = 0, y_cos = 0;
    double x_error_sq = 0, y_error_sq = 0;

    for (unsigned i = 0; i < warmup + measured; ++i) {
        const double t = (double)i / settings.sample_hz;
        const double angle = tau * 6.0 * t;
        const double clean_x = 0.30 * sin(tau * 0.5 * t);
        const double clean_y = 0.40 + 0.10 * cos(tau * 0.5 * t);
        chair_axes_t result = step(filter, kind, i,
                                   clean_x + amplitude_x * sin(angle + phase_x),
                                   clean_y + amplitude_y * sin(angle + phase_y));
        if (i >= warmup) {
            const double error_x = result.x - clean_x;
            const double error_y = result.y - clean_y;
            x_sin += error_x * sin(angle);
            x_cos += error_x * cos(angle);
            y_sin += error_y * sin(angle);
            y_cos += error_y * cos(angle);
            x_error_sq += error_x * error_x;
            y_error_sq += error_y * error_y;
        }
    }
    chair_filter_free(filter);

    /* Report the smaller amplitude reduction across the two axes. */
    const double remaining_x = 2 * hypot(x_sin, x_cos) / (measured * amplitude_x);
    const double remaining_y = 2 * hypot(y_sin, y_cos) / (measured * amplitude_y);
    if (kind != CHAIR_FILTER_NONE) {
        require(sqrt(x_error_sq / measured) < 0.09 &&
                sqrt(y_error_sq / measured) < 0.07,
                "filter follows the slow turn while cutting shake");
    }
    return 100.0 * (1.0 - fmax(remaining_x, remaining_y));
}

static double step_delay_ms(unsigned kind)
{
    chair_filter_t *filter = new_filter(kind);
    const unsigned step_at = settings.sample_hz;
    const unsigned end = 3 * settings.sample_hz;
    unsigned reached = end;

    for (unsigned i = 0; i < end; ++i) {
        const float x = i < step_at ? 0.0f : 0.60f;
        const float y = i < step_at ? 0.0f : -0.50f;
        chair_axes_t result = step(filter, kind, i, x, y);
        if (i >= step_at && result.x >= x / 2 && result.y <= y / 2 &&
            reached == end) {
            reached = i;
        }
        if (i >= step_at + settings.sample_hz / 4) {
            require(fabsf(result.x - x) <= 0.08f && fabsf(result.y - y) <= 0.08f,
                    "filter holds the clean step after 250 ms");
        }
    }
    chair_filter_free(filter);
    require(reached < end, "both axes reach half the clean step");
    return 1000.0 * (reached - step_at) / settings.sample_hz;
}

static void adaptive_follows_clean_turn(void)
{
    chair_filter_t *filter = new_filter(CHAIR_FILTER_ADAPTIVE);
    double error_sq = 0;
    double signal_sq = 0;
    const unsigned warmup = 4 * settings.sample_hz;
    const unsigned end = 8 * settings.sample_hz;
    for (unsigned i = 0; i < end; ++i) {
        const float demand = 0.30 * sin(tau * 2.0 * i / settings.sample_hz);
        const chair_axes_t result = step(filter, CHAIR_FILTER_ADAPTIVE, i, demand, -demand);
        if (i >= warmup) {
            const double error_x = result.x - demand;
            const double error_y = result.y + demand;
            error_sq += error_x * error_x + error_y * error_y;
            signal_sq += 2.0 * demand * demand;
        }
    }
    chair_filter_free(filter);
    const double relative_error = 100 * sqrt(error_sq / signal_sq);
    printf("Adaptive clean 2 Hz turn: %.2f%% tracking error\n", relative_error);
    require(relative_error <= 3.0, "adaptive prediction preserves clean steering below the tremor band");
}

static void check_invalid_input(void)
{
    chair_filter_settings_t invalid = settings;
    chair_filter_t *filter = NULL;
    invalid.kind = UINT32_MAX;
    require(chair_filter_init(&filter, &invalid) == EINVAL && !filter,
            "reject unknown mode");
    invalid = settings;
    invalid.sample_hz = 0;
    require(chair_filter_init(&filter, &invalid) == EINVAL && !filter,
            "reject zero sample rate");
    invalid = settings;
    invalid.kind = CHAIR_FILTER_LOW_PASS;
    invalid.low_pass_hz = invalid.sample_hz / 2.0f;
    require(chair_filter_init(&filter, &invalid) == EINVAL && !filter,
            "reject cutoff at half the sample rate");
    invalid = settings;
    invalid.kind = CHAIR_FILTER_ADAPTIVE;
    invalid.tremor_min_hz = invalid.tremor_max_hz + 1.0f;
    require(chair_filter_init(&filter, &invalid) == EINVAL && !filter,
            "reject a reversed tremor band");
    invalid = settings;
    invalid.kind = CHAIR_FILTER_ADAPTIVE;
    invalid.adaptation_gain = NAN;
    require(chair_filter_init(&filter, &invalid) == EINVAL && !filter,
            "reject a nonfinite adaptation gain");

    for (unsigned kind = CHAIR_FILTER_NONE; kind <= CHAIR_FILTER_ADAPTIVE; ++kind) {
        filter = new_filter(kind);
        chair_filter_t *reference = new_filter(kind);
        chair_joy_t sample = {.x = NAN, .y = 0.25f};
        chair_axes_t result = {.x = 0.75f, .y = -0.75f};
        require(chair_filter_step(filter, &sample, &result) == EINVAL,
                "reject a nonfinite input axis");
        require(result.x == 0.75f && result.y == -0.75f,
                "invalid input leaves output untouched");
        sample.x = 1.01f;
        require(chair_filter_step(filter, &sample, &result) == EINVAL,
                "reject an input axis outside joystick range");
        result = step(filter, kind, 0, 0.25f, -0.25f);
        chair_axes_t expected = step(reference, kind, 0, 0.25f, -0.25f);
        require(result.x == expected.x && result.y == expected.y,
                "invalid input keeps the filter's initial state");
        chair_filter_free(reference);
        chair_filter_free(filter);
    }
}

static void check_filter(unsigned kind)
{
    const double reduction = shake_reduction(kind);
    const double delay_ms = step_delay_ms(kind);
    printf("%s: %4.1f%% shake reduction, %4.1f ms step delay\n",
           expectations[kind].name, reduction + 1e-6, delay_ms);
    require(reduction + 1e-5 >= expectations[kind].min_reduction_pct,
            "6 Hz shake reduction meets the threshold");
    require(delay_ms <= expectations[kind].max_delay_ms,
            "clean step delay meets the threshold");
}

int main(void)
{
    for (unsigned kind = CHAIR_FILTER_NONE; kind <= CHAIR_FILTER_ADAPTIVE; ++kind)
        check_filter(kind);
    adaptive_follows_clean_turn();
    check_invalid_input();
    puts("PASS: T1 filter checks");

    settings.adaptation_gain = 0.8f;
    puts("Adaptive bench gain 0.8:");
    check_filter(CHAIR_FILTER_ADAPTIVE);
    adaptive_follows_clean_turn();
    puts("PASS: tuned adaptive filter checks");
    return EXIT_SUCCESS;
}

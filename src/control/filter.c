#include "control.h"

#include <errno.h>
#include <math.h>
#include <stdlib.h>

enum { MAX_TONES = 17 };
static const double tau = 6.283185307179586;

typedef struct {
    double cosine, sine;
    double rotation_cosine, rotation_sine;
    double x_cosine, x_sine, y_cosine, y_sine;
} tone_t;

typedef struct {
    double input_mean, shake_mean;
    double agreement, shake_power;
} prediction_check_t;

struct chair_filter {
    enum chair_filter_kind kind;
    unsigned tone_count;
    int started;
    double alpha, gain, retention;
    double slow_x, slow_y, check_alpha;
    prediction_check_t check_x, check_y;
    tone_t tones[MAX_TONES];
};

static int valid_frequency(double hz, double nyquist_hz)
{
    return hz > 0.0 && hz < nyquist_hz;
}

static double smoothing_gain(double hz, double sample_hz)
{
    return -expm1(-tau * hz / sample_hz);
}

static void init_adaptive(chair_filter_t *filter, const chair_filter_settings_t *settings)
{
    const double start_hz = settings->tremor_min_hz;
    const double width_hz = settings->tremor_max_hz - start_hz;
    const unsigned intervals = (unsigned)fmin(ceil(width_hz), MAX_TONES - 1);
    const double spacing_hz = intervals ? width_hz / intervals : 0.0;

    filter->tone_count = intervals + 1;
    filter->alpha = smoothing_gain(start_hz / 2, settings->sample_hz);
    filter->check_alpha = smoothing_gain(start_hz / 8, settings->sample_hz);
    /* Spread the learning rate across the tones with headroom for a step. */
    filter->gain = (double)settings->adaptation_gain / (2 * filter->tone_count);
    /* Decay old weights when the input no longer contains that tone. */
    filter->retention = 1.0 - 0.01 * filter->gain;

    /* Space the tones by at most 1 Hz until the tone count reaches its cap. */
    for (unsigned i = 0; i < filter->tone_count; ++i) {
        const double rotation = tau * (start_hz + i * spacing_hz) / settings->sample_hz;
        filter->tones[i].cosine = 1.0;
        filter->tones[i].rotation_cosine = cos(rotation);
        filter->tones[i].rotation_sine = sin(rotation);
    }
}

int chair_filter_init(chair_filter_t **out, const chair_filter_settings_t *settings)
{
    if (!out) {
        return EINVAL;
    }
    *out = NULL;
    if (!settings || settings->sample_hz == 0 || settings->kind > CHAIR_FILTER_ADAPTIVE) {
        return EINVAL;
    }
    const double nyquist_hz = settings->sample_hz / 2.0;
    if (settings->kind == CHAIR_FILTER_LOW_PASS &&
        !valid_frequency(settings->low_pass_hz, nyquist_hz)) {
        return EINVAL;
    }
    if (settings->kind == CHAIR_FILTER_ADAPTIVE &&
        (!valid_frequency(settings->tremor_min_hz, nyquist_hz) ||
         !valid_frequency(settings->tremor_max_hz, nyquist_hz) ||
         settings->tremor_min_hz > settings->tremor_max_hz ||
         !(settings->adaptation_gain > 0.0f && settings->adaptation_gain <= 1.0f))) {
        return EINVAL;
    }

    chair_filter_t *filter = calloc(1, sizeof(*filter));
    if (!filter) {
        return ENOMEM;
    }
    filter->kind = settings->kind;
    if (filter->kind == CHAIR_FILTER_LOW_PASS) {
        filter->alpha = smoothing_gain(settings->low_pass_hz, settings->sample_hz);
    } else if (filter->kind == CHAIR_FILTER_ADAPTIVE) {
        init_adaptive(filter, settings);
    }
    *out = filter;
    return 0;
}

void chair_filter_free(chair_filter_t *filter)
{
    free(filter);
}

static float clamp_axis(double value)
{
    return (float)fmax(-1.0, fmin(1.0, value));
}

static double supported_shake(prediction_check_t *check, double input, double shake, double alpha)
{
    /* Remove offsets before estimating how much predicted shake is present
     * in the input. Scale down predictions that would add steering variance. */
    const double input_delta = input - check->input_mean;
    const double shake_delta = shake - check->shake_mean;
    check->input_mean += alpha * input_delta;
    check->shake_mean += alpha * shake_delta;
    check->agreement += alpha * (input_delta * shake_delta - check->agreement);
    check->shake_power += alpha * (shake_delta * shake_delta - check->shake_power);
    if (check->agreement <= 0)
        return 0;
    if (check->agreement >= check->shake_power)
        return shake;
    return shake * (check->agreement / check->shake_power);
}

static chair_axes_t adaptive_step(chair_filter_t *filter, const chair_joy_t *sample)
{
    double shake_x = 0.0;
    double shake_y = 0.0;
    for (unsigned i = 0; i < filter->tone_count; ++i) {
        const tone_t *tone = &filter->tones[i];
        shake_x += tone->x_cosine * tone->cosine + tone->x_sine * tone->sine;
        shake_y += tone->y_cosine * tone->cosine + tone->y_sine * tone->sine;
    }

    /* Keep slow steering in the output and remove it from the learning error. */
    const double clean_x = sample->x - shake_x;
    const double clean_y = sample->y - shake_y;
    filter->slow_x += filter->alpha * (clean_x - filter->slow_x);
    filter->slow_y += filter->alpha * (clean_y - filter->slow_y);
    const double update_x = filter->gain * (clean_x - filter->slow_x);
    const double update_y = filter->gain * (clean_y - filter->slow_y);

    /* Learn sine and cosine weights independently for each axis. */
    for (unsigned i = 0; i < filter->tone_count; ++i) {
        tone_t *tone = &filter->tones[i];
        const double cosine = tone->cosine;
        const double sine = tone->sine;
        tone->x_cosine = filter->retention * tone->x_cosine + update_x * cosine;
        tone->x_sine = filter->retention * tone->x_sine + update_x * sine;
        tone->y_cosine = filter->retention * tone->y_cosine + update_y * cosine;
        tone->y_sine = filter->retention * tone->y_sine + update_y * sine;
        tone->cosine = cosine * tone->rotation_cosine - sine * tone->rotation_sine;
        tone->sine = sine * tone->rotation_cosine + cosine * tone->rotation_sine;
    }
    const double supported_x = supported_shake(&filter->check_x, sample->x, shake_x, filter->check_alpha);
    const double supported_y = supported_shake(&filter->check_y, sample->y, shake_y, filter->check_alpha);
    return (chair_axes_t){clamp_axis(sample->x - supported_x), clamp_axis(sample->y - supported_y)};
}

int chair_filter_step(chair_filter_t *filter, const chair_joy_t *sample, chair_axes_t *clean)
{
    if (!filter || !sample || !clean ||
        !(fabsf(sample->x) <= 1.0f && fabsf(sample->y) <= 1.0f)) {
        return EINVAL;
    }
    if (!filter->started) {
        filter->check_x.input_mean = filter->slow_x = sample->x;
        filter->check_y.input_mean = filter->slow_y = sample->y;
        filter->started = 1;
    }
    switch (filter->kind) {
    case CHAIR_FILTER_NONE:
        *clean = (chair_axes_t){sample->x, sample->y};
        break;
    case CHAIR_FILTER_LOW_PASS:
        filter->slow_x += filter->alpha * (sample->x - filter->slow_x);
        filter->slow_y += filter->alpha * (sample->y - filter->slow_y);
        *clean = (chair_axes_t){(float)filter->slow_x, (float)filter->slow_y};
        break;
    case CHAIR_FILTER_ADAPTIVE:
        *clean = adaptive_step(filter, sample);
        break;
    }
    return 0;
}

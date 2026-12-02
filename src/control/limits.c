#include "control.h"

#include <errno.h>
#include <math.h>

static int positive(float value)
{
    return isfinite(value) && value > 0;
}

static float shape_axis(float axis, float dead_band, float exponent)
{
    float magnitude = fminf(fabsf(axis), 1);
    if (magnitude <= dead_band)
        return 0;
    float travel = (magnitude - dead_band) / (1 - dead_band);
    return copysignf(powf(travel, exponent), axis);
}

static float limit_axis(float axis, float previous, float cap, float acceleration,
                        float dt_s, const chair_filter_settings_t *settings)
{
    double target = (double)cap * shape_axis(axis, settings->dead_band,
                                             settings->shaping_exponent);
    double change = (double)acceleration * dt_s;
    double next = fmin(fmax(target, previous - change), previous + change);

    /* A lower cap takes effect immediately when settings change. */
    return (float)fmin(fmax(next, -cap), cap);
}

int chair_shape_drive(const chair_filter_settings_t *settings, chair_axes_t clean,
                      const chair_drive_t *previous, float dt_s, uint32_t seq,
                      chair_drive_t *wanted)
{
    if (!settings || !previous || !wanted ||
        !isfinite(clean.x) || !isfinite(clean.y) ||
        !isfinite(previous->speed_mps) || !isfinite(previous->turn_radps) ||
        !isfinite(dt_s) || dt_s < 0 ||
        !isfinite(settings->dead_band) || settings->dead_band < 0 ||
        settings->dead_band >= 1 || !positive(settings->shaping_exponent) ||
        !positive(settings->max_speed_mps) || !positive(settings->max_turn_radps) ||
        !positive(settings->max_accel_mps2) ||
        !positive(settings->max_turn_accel_radps2) ||
        !settings->valid_ms || settings->valid_ms > CHAIR_MAX_VALID_MS)
        return EINVAL;

    *wanted = (chair_drive_t){
        .seq = seq,
        .speed_mps = limit_axis(clean.y, previous->speed_mps, settings->max_speed_mps,
                                settings->max_accel_mps2, dt_s, settings),
        .turn_radps = limit_axis(clean.x, previous->turn_radps, settings->max_turn_radps,
                                 settings->max_turn_accel_radps2, dt_s, settings),
        .valid_ms = settings->valid_ms,
    };
    return 0;
}

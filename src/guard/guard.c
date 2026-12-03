#include "guard.h"
#include "control.h"

#include <math.h>

static const double reaction_s = 0.10;
/* Level braking distance, rounded toward weaker braking: docs/research/ottobock-490e163-braking.txt. */
static const double brake_mps2 = 1.66;
static const double margin_m = 0.18;
/* Nominal top speed for the simulated chair: docs/research/ottobock-490e163-speed.txt. */
static const double world_speed_mps = 2.0;
static const float tilt_limit_rad = 0.30f;

static bool read_sample(chair_guard_t *guard, const chair_sensors_t *sample,
                        uint64_t now_ns)
{
    if (sample->reserved || now_ns < guard->last_poll_ns || sample->seq < guard->sample.seq)
        return false;

    if (sample->seq > guard->sample.seq) {
        if (sample->time_ns <= guard->sample.time_ns)
            return false;
        guard->sample = *sample;
        /* The last poll bounds the oldest possible arrival of this new tick. */
        guard->sample_after_ns = guard->last_poll_ns;
        guard->sample_confirmed = guard->polled;
    } else if (sample->time_ns != guard->sample.time_ns) {
        return false;
    }
    guard->last_poll_ns = now_ns;
    guard->polled = true;
    return guard->sample_confirmed && now_ns - guard->sample_after_ns < CHAIR_GUARD_SENSOR_AGE_NS;
}

chair_veto_t chair_guard_evaluate(chair_guard_t *guard, const chair_state_t *state,
                                 uint64_t now_ns)
{
    const chair_veto_t stale = {CHAIR_VETO_STOP, CHAIR_REASON_STALE_SENSORS};
    if (!state || !read_sample(guard, &state->sensors, now_ns))
        return stale;

    const chair_sensors_t *sample = &guard->sample;
    if (!isfinite(sample->drop_left_m) || sample->drop_left_m < 0 ||
        !isfinite(sample->drop_right_m) || sample->drop_right_m < 0 ||
        !isfinite(sample->pitch_rad) || !isfinite(sample->roll_rad) ||
        !isfinite(sample->left_mps) || !isfinite(sample->right_mps) ||
        !isfinite(state->applied.speed_mps))
        return stale;

    if (fabsf(sample->pitch_rad) >= tilt_limit_rad || fabsf(sample->roll_rad) >= tilt_limit_rad)
        return (chair_veto_t){CHAIR_VETO_STOP, CHAIR_REASON_TILT};

    double clearance = fmin(sample->drop_left_m, sample->drop_right_m);
    double speed = fmax(fabs(state->applied.speed_mps),
                        fmax(fabs(sample->left_mps), fabs(sample->right_mps)));
    /* A new request can arrive before the next poll, even while we hold STOP.
     * Allow for full world speed with NONE and half world speed with SLOW. */
    double slow_speed = fmax(speed, 0.5 * world_speed_mps);
    double full_speed = fmax(speed, world_speed_mps);
    if (clearance <= stop_distance(slow_speed, reaction_s, brake_mps2, margin_m))
        return (chair_veto_t){CHAIR_VETO_STOP, CHAIR_REASON_DROP_AHEAD};
    if (clearance <= stop_distance(full_speed, reaction_s, brake_mps2, margin_m))
        return (chair_veto_t){CHAIR_VETO_SLOW, CHAIR_REASON_DROP_AHEAD};
    return (chair_veto_t){CHAIR_VETO_NONE, CHAIR_REASON_NONE};
}

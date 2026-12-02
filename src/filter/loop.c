#include "loop.h"

#include <errno.h>
#include <math.h>

int chair_joy_valid(const chair_joy_t *sample)
{
    return sample->type == CHAIR_JOY_MSG && sample->reserved16 == 0 &&
           fabsf(sample->x) <= 1 && fabsf(sample->y) <= 1 &&
           sample->valid_ms && sample->valid_ms <= CHAIR_MAX_VALID_MS &&
           (sample->source == CHAIR_SOURCE_NETWORK || sample->source == CHAIR_SOURCE_RECORDED);
}

int chair_loop_init(chair_loop_t *loop, unsigned kind, uint64_t now)
{
    /* Adaptive default and tuning come from bench/report.md. */
    *loop = (chair_loop_t){
        .settings = {
            .kind = kind == CHAIR_FILTER_DEFAULT ? CHAIR_FILTER_ADAPTIVE : kind,
            .sample_hz = CHAIR_LOOP_HZ,
            .low_pass_hz = 3.0f, .tremor_min_hz = 4.0f, .tremor_max_hz = 8.0f,
            .adaptation_gain = .8f, .dead_band = .05f, .shaping_exponent = 1.0f,
            .max_speed_mps = .8f, .max_turn_radps = 1.0f,
            .max_accel_mps2 = .6f, .max_turn_accel_radps2 = 4.0f,
            .valid_ms = CHAIR_DRIVE_VALID_MS,
        },
        .next_ns = now + CHAIR_STEP_NS,
    };
    return chair_filter_init(&loop->filter, &loop->settings);
}

void chair_loop_destroy(chair_loop_t *loop)
{
    chair_filter_free(loop->filter);
}

int chair_loop_apply_settings(chair_loop_t *loop, const chair_filter_settings_t *settings)
{
    chair_drive_t drive;
    int err = chair_shape_drive(settings, (chair_axes_t){0}, &loop->previous, 0, 0, &drive);
    if (err)
        return err;
    chair_filter_t *fresh;
    err = chair_filter_init(&fresh, settings);
    if (err)
        return err;
    chair_filter_free(loop->filter);
    loop->filter = fresh;
    loop->settings = *settings;
    return 0;
}

int chair_loop_accept(chair_loop_t *loop, const chair_joy_t *sample, uint64_t now)
{
    if (!chair_joy_valid(sample) || sample->capture_ns > now)
        return EINVAL;
    uint32_t valid = sample->valid_ms;
    if (valid > CHAIR_INPUT_VALID_MS)
        valid = CHAIR_INPUT_VALID_MS;
    uint64_t expires = sample->capture_ns + valid * CHAIR_NS_PER_MS;
    if (expires <= now || (loop->expires_ns && sample->capture_ns < loop->sample.capture_ns))
        return ESTALE;

    unsigned source = sample->source;
    uint32_t advance = sample->seq - loop->last_seq[source];
    if ((loop->seen_sources & (1u << source)) && (!advance || advance > INT32_MAX))
        return EALREADY;

    if (loop->expires_ns && now >= loop->expires_ns)
        loop->reset_filter = 1;
    loop->last_seq[source] = sample->seq;
    loop->seen_sources |= 1u << source;
    loop->sample = *sample;
    loop->expires_ns = expires;
    return 0;
}

int chair_loop_tick(chair_loop_t *loop, uint64_t now, chair_drive_t *drive)
{
    if (now < loop->next_ns)
        return EAGAIN;
    loop->next_ns += ((now - loop->next_ns) / CHAIR_STEP_NS + 1) * CHAIR_STEP_NS;
    if (now >= loop->expires_ns || loop->expires_ns - now < CHAIR_NS_PER_MS) {
        if (loop->expires_ns)
            loop->reset_filter = 1;
        return EAGAIN;
    }
    if (loop->reset_filter) {
        chair_filter_t *fresh;
        int err = chair_filter_init(&fresh, &loop->settings);
        if (err)
            return err;
        chair_filter_free(loop->filter);
        loop->filter = fresh;
        loop->previous = (chair_drive_t){0};
        loop->reset_filter = 0;
    }
    chair_axes_t clean;
    int err = chair_filter_step(loop->filter, &loop->sample, &clean);
    if (err)
        return err;
    err = chair_shape_drive(&loop->settings, clean, &loop->previous,
                            CHAIR_STEP_NS / 1e9f, loop->sample.seq, drive);
    if (!err) {
        uint64_t remaining_ms = (loop->expires_ns - now) / CHAIR_NS_PER_MS;
        if (drive->valid_ms > remaining_ms)
            drive->valid_ms = remaining_ms;
    }
    return err;
}

void chair_loop_commit(chair_loop_t *loop, const chair_drive_t *drive)
{
    loop->previous = *drive;
}

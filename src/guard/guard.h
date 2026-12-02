#ifndef CHAIR_GUARD_H
#define CHAIR_GUARD_H

#include "chair_msgs.h"

#include <stdbool.h>

#include "../drive/guard_device.h" /* CHAIR_GUARD_DEVICE, CHAIR_GUARD_TIMEOUT_MS */
#define CHAIR_GUARD_SENSOR_AGE_NS UINT64_C(50000000)

typedef struct {
    chair_sensors_t sample;
    uint64_t last_poll_ns, sample_after_ns;
    bool polled, sample_confirmed;
} chair_guard_t;

/* Start with zero state. now_ns is local monotonic time. NULL means STATE failed. */
chair_veto_t chair_guard_evaluate(chair_guard_t *guard, const chair_state_t *state,
                                 uint64_t now_ns);

#endif

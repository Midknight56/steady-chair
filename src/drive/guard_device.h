#ifndef CHAIR_GUARD_DEVICE_H
#define CHAIR_GUARD_DEVICE_H

#define CHAIR_GUARD_DEVICE "/dev/chair/guard"
#define CHAIR_GUARD_TIMEOUT_MS 100u

/* Only the T5 test drive reports this reason for an expired renewal. */
#define CHAIR_T5_REASON_GUARD_LOST UINT32_C(8)

#endif

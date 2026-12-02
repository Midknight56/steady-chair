#ifndef CHAIR_MSGS_H
#define CHAIR_MSGS_H
#include <stdint.h>

#define CHAIR_DEVICE "/dev/chair/drive"
#define CHAIR_FILTER_NAME "chair-filter"
#define CHAIR_JOY_MSG 0x1200u
#define CHAIR_LOOP_HZ 200u
#define CHAIR_STEP_NS (UINT64_C(1000000000) / CHAIR_LOOP_HZ)
#define CHAIR_WORLD_PORT 14106u
#define CHAIR_MAX_VALID_MS 3000u

enum chair_source { CHAIR_SOURCE_RECORDED = 1, CHAIR_SOURCE_NETWORK = 2 };
enum chair_veto_level { CHAIR_VETO_NONE, CHAIR_VETO_SLOW, CHAIR_VETO_STOP };
enum chair_reason {
    CHAIR_REASON_NONE, CHAIR_REASON_STALE_INPUT, CHAIR_REASON_STALE_SENSORS,
    CHAIR_REASON_DROP_AHEAD, CHAIR_REASON_TILT, CHAIR_REASON_FILTER_LOST,
    CHAIR_REASON_INPUT_LOST, CHAIR_REASON_OPERATOR_STOP
};

/* x is positive for a left turn. y is positive for forward motion. */
typedef struct {
    uint16_t type, reserved16;
    uint32_t seq;
    uint64_t capture_ns;
    float x, y;
    uint32_t source, valid_ms;
} chair_joy_t;

typedef struct {
    uint32_t seq;
    float speed_mps, turn_radps;
    uint32_t valid_ms;
} chair_drive_t;

typedef struct {
    uint32_t seq, reserved;
    uint64_t time_ns;
    float drop_left_m, drop_right_m;
    float pitch_rad, roll_rad;
    float left_mps, right_mps;
} chair_sensors_t;

typedef struct { uint32_t level, reason; } chair_veto_t;

typedef struct {
    chair_drive_t applied;
    chair_veto_t veto;
    uint64_t received_ns;
    uint32_t braked, reason;
    chair_sensors_t sensors;
} chair_state_t;

/* One world step. The sensor reply carries the same tick and time. */
typedef struct {
    uint32_t tick, reserved;
    uint64_t time_ns;
    chair_drive_t applied;
} chair_step_t;

/* The command identifiers use class 5 and the exact QNX direction and size. */
#ifdef __QNXNTO__
#include <devctl.h>
#define CHAIR_DCMD_DRIVE __DIOT(_DCMD_MISC, 0x40, chair_drive_t)
#define CHAIR_DCMD_VETO  __DIOT(_DCMD_MISC, 0x41, chair_veto_t)
#define CHAIR_DCMD_STATE __DIOF(_DCMD_MISC, 0x42, chair_state_t)
#else
#define CHAIR_DCMD_DRIVE UINT32_C(0x80100540)
#define CHAIR_DCMD_VETO  UINT32_C(0x80080541)
#define CHAIR_DCMD_STATE UINT32_C(0x40500542)
#endif

_Static_assert(sizeof(float) == 4 && sizeof(chair_joy_t) == 32, "joy layout");
_Static_assert(sizeof(chair_drive_t) == 16 && sizeof(chair_veto_t) == 8, "drive layout");
_Static_assert(sizeof(chair_state_t) == 80 && sizeof(chair_step_t) == 32, "state layout");
_Static_assert(sizeof(chair_sensors_t) == 40, "sensor layout");
_Static_assert((uint32_t)CHAIR_DCMD_DRIVE == UINT32_C(0x80100540), "drive command");
_Static_assert((uint32_t)CHAIR_DCMD_VETO == UINT32_C(0x80080541), "veto command");
_Static_assert((uint32_t)CHAIR_DCMD_STATE == UINT32_C(0x40500542), "state command");
#endif

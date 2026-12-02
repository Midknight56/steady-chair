#include "test.h"
#include "chair_msgs.h"
#include "control.h"
#include "world.h"
#include <stddef.h>

int main(void)
{
    CHECK(sizeof(chair_joy_t) == 32);
    CHECK(sizeof(chair_drive_t) == 16);
    CHECK(sizeof(chair_sensors_t) == 40);
    CHECK(sizeof(chair_veto_t) == 8);
    CHECK(sizeof(chair_state_t) == 80);
    CHECK(offsetof(chair_joy_t, capture_ns) == 8);
    CHECK(offsetof(chair_sensors_t, time_ns) == 8);
    CHECK(offsetof(chair_state_t, sensors) == 40);
    CHECK(CHAIR_REASON_NONE == 0 && CHAIR_REASON_OPERATOR_STOP == 7);
    CHECK(CHAIR_FILTER_NONE != CHAIR_FILTER_LOW_PASS);
    CHECK(CHAIR_FILTER_LOW_PASS != CHAIR_FILTER_ADAPTIVE);
    CHECK(CHAIR_VETO_NONE < CHAIR_VETO_SLOW && CHAIR_VETO_SLOW < CHAIR_VETO_STOP);
    CHECK(CHAIR_DCMD_DRIVE != CHAIR_DCMD_STATE);
    CHECK(CHAIR_DCMD_VETO != CHAIR_DCMD_STATE);
    CHECK(sizeof(chair_filter_settings_t) > 0 && sizeof(chair_pose_t) > 0);
    return result();
}

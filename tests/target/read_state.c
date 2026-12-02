#include "chair_msgs.h"
#include <devctl.h>
#include <fcntl.h>
#include <stdio.h>
#include <string.h>
#include <unistd.h>

int main(int argc, char **argv)
{
    chair_state_t state = {0};
    int fd = open(CHAIR_DEVICE, O_RDONLY);
    if (fd < 0 || devctl(fd, CHAIR_DCMD_STATE, &state, sizeof(state), NULL))
        return 1;
    close(fd);
    if (argc != 2)
        return 2;
    int moving = strcmp(argv[1], "moving") == 0;
    if (!moving && strcmp(argv[1], "braked") != 0)
        return 2;
    float speed = moving ? 0.5f : 0.0f;
    uint32_t tick = moving ? 1 : 2;
    if (state.applied.seq != 37 || state.applied.speed_mps != speed ||
        state.applied.turn_radps != 0 || state.braked != (uint32_t)!moving ||
        state.reason != (moving ? CHAIR_REASON_NONE : CHAIR_REASON_FILTER_LOST) ||
        state.sensors.seq != tick || state.sensors.time_ns != (uint64_t)tick * CHAIR_STEP_NS ||
        state.sensors.left_mps != speed || state.sensors.right_mps != speed)
        return 1;
    printf("%s: seq=37 tick=%u wheel=%.3f\n", argv[1], tick, (double)speed);
    return 0;
}

#include "world.h"
#include <stdio.h>

int main(void)
{
    chair_world_t *world;
    if (chair_world_load(&world, "stub", 42, CHAIR_STEP_NS))
        return 1;
    chair_step_t step = {.tick = 1, .time_ns = CHAIR_STEP_NS,
                         .applied = {.seq = 37, .speed_mps = 0.5f, .valid_ms = 50}};
    int error = chair_world_step(world, &step);
    float moving = chair_world_sensors(world).left_mps;
    step.tick++;
    step.time_ns += CHAIR_STEP_NS;
    step.applied.speed_mps = 0;
    error |= chair_world_step(world, &step);
    float stopped = chair_world_sensors(world).left_mps;
    chair_world_free(world);
    if (error)
        return 1;
    printf("fixture steps=2 moving=%.3f stopped=%.3f\n", (double)moving, (double)stopped);
    return 0;
}

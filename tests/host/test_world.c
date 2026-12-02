#include "test.h"
#include "world.h"
#include <errno.h>

int main(void)
{
    chair_world_t *world = NULL;
    CHECK(chair_world_load(&world, "absent", 42, CHAIR_STEP_NS) == EINVAL);
    CHECK(chair_world_load(&world, "stub", 42, CHAIR_STEP_NS) == 0);
    if (!world) return result();
    chair_step_t step = {.tick = 1, .time_ns = CHAIR_STEP_NS,
                         .applied = {.seq = 37, .speed_mps = 0.5f}};
    CHECK(chair_world_step(world, &step) == 0);
    CHECK(chair_world_sensors(world).left_mps == 0.5f);
    CHECK(chair_world_pose(world).x_m > 0);
    CHECK(chair_world_step(world, &step) == EINVAL);
    step.tick = 3;
    CHECK(chair_world_step(world, &step) == EINVAL);
    CHECK(chair_world_sensors(world).seq == 1);
    CHECK(chair_world_wall_hits(world) == 0 && chair_world_falls(world) == 0);
    chair_world_free(world);
    return result();
}

#include "world.h"
#include <errno.h>
#include <math.h>
#include <stdlib.h>
#include <string.h>

struct chair_world {
    uint64_t dt_ns;
    chair_sensors_t sensors;
    chair_pose_t pose;
};

int chair_world_load(chair_world_t **out, const char *course, uint32_t seed, uint64_t dt_ns)
{
    (void)seed;
    if (!out || !course || strcmp(course, "stub") || !dt_ns)
        return EINVAL;
    *out = calloc(1, sizeof(**out));
    if (!*out)
        return ENOMEM;
    (*out)->dt_ns = dt_ns;
    return 0;
}

void chair_world_free(chair_world_t *world) { free(world); }

int chair_world_step(chair_world_t *world, const chair_step_t *step)
{
    if (!world || !step || step->reserved || step->tick != world->sensors.seq + 1 ||
        step->time_ns != world->sensors.time_ns + world->dt_ns ||
        !isfinite(step->applied.speed_mps) || !isfinite(step->applied.turn_radps))
        return EINVAL;
    world->sensors = (chair_sensors_t){
        .seq = step->tick, .time_ns = step->time_ns,
        .drop_left_m = 10, .drop_right_m = 10,
        .left_mps = step->applied.speed_mps, .right_mps = step->applied.speed_mps
    };
    double dt_s = world->dt_ns / 1e9;
    world->pose.x_m += cos(world->pose.heading_rad) * step->applied.speed_mps * dt_s;
    world->pose.y_m += sin(world->pose.heading_rad) * step->applied.speed_mps * dt_s;
    world->pose.heading_rad += step->applied.turn_radps * dt_s;
    return 0;
}

chair_sensors_t chair_world_sensors(const chair_world_t *world) { return world->sensors; }
chair_pose_t chair_world_pose(const chair_world_t *world) { return world->pose; }
uint32_t chair_world_wall_hits(const chair_world_t *world) { (void)world; return 0; }
uint32_t chair_world_falls(const chair_world_t *world) { (void)world; return 0; }

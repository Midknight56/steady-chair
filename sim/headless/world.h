#ifndef CHAIR_WORLD_H
#define CHAIR_WORLD_H
#include "chair_msgs.h"

typedef struct chair_world chair_world_t;
typedef struct { double x_m, y_m, heading_rad; } chair_pose_t;

/* Load stub, doorway, stair, kerb or ramp at tick zero. Return zero or errno.
 * Courses with geometry take a fixed step of at most 100 ms. */
int chair_world_load(chair_world_t **out, const char *course, uint32_t seed, uint64_t dt_ns);
void chair_world_free(chair_world_t *world);
/* Set a short runway for a live approach before the first tick. */
int chair_world_start_approach(chair_world_t *world, double heading_rad, double range_m);
/* Each accepted command advances one tick and dt_ns. A rejection changes no state. */
int chair_world_step(chair_world_t *world, const chair_step_t *step);
chair_sensors_t chair_world_sensors(const chair_world_t *world);
/* Test reader for drop sensor faults. Start with a zeroed sample and a nonzero seed.
 * On a missed update, keep the previous sample, including its time and sequence. */
void chair_world_sample_noisy_drops(const chair_world_t *world, unsigned drop_percent,
                                  uint32_t *seed, chair_sensors_t *sample);
chair_pose_t chair_world_pose(const chair_world_t *world);
uint32_t chair_world_wall_hits(const chair_world_t *world);
uint32_t chair_world_falls(const chair_world_t *world);
#endif

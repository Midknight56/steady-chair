#include "world.h"
#include <errno.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define CHECK(condition) do { \
    if (!(condition)) { \
        fprintf(stderr, "T2 FAIL line %d: %s\n", __LINE__, #condition); \
        exit(1); \
    } \
} while (0)

static chair_world_t *load(const char *course, uint32_t seed)
{
    chair_world_t *world = NULL;
    int error = chair_world_load(&world, course, seed, CHAIR_STEP_NS);
    if (error) {
        fprintf(stderr, "T2 FAIL loading %s: %s\n", course, strerror(error));
        exit(1);
    }
    CHECK(chair_world_sensors(world).seq == 0);
    CHECK(chair_world_sensors(world).time_ns == 0);
    return world;
}

static chair_step_t command(uint32_t tick, float speed, float turn)
{
    return (chair_step_t){
        .tick = tick, .time_ns = tick * CHAIR_STEP_NS,
        .applied = {.seq = tick, .speed_mps = speed, .turn_radps = turn, .valid_ms = 20}
    };
}

static chair_sensors_t advance(chair_world_t *world, chair_step_t step)
{
    CHECK(chair_world_step(world, &step) == 0);
    chair_sensors_t sensors = chair_world_sensors(world);
    CHECK(sensors.seq == step.tick && sensors.time_ns == step.time_ns);
    CHECK(sensors.reserved == 0);
    return sensors;
}

static void same_pose(chair_pose_t a, chair_pose_t b)
{
    CHECK(a.x_m == b.x_m && a.y_m == b.y_m && a.heading_rad == b.heading_rad);
}

static void same_sensors(chair_sensors_t a, chair_sensors_t b)
{
    CHECK(memcmp(&a, &b, sizeof(a)) == 0);
}

static void doorway(void)
{
    chair_world_t *first = load("doorway", 42);
    chair_world_t *repeat = load("doorway", 42);
    chair_world_t *variant = load("doorway", 43);
    same_pose(chair_world_pose(first), chair_world_pose(repeat));
    same_sensors(chair_world_sensors(first), chair_world_sensors(repeat));
    CHECK(chair_world_pose(first).y_m != chair_world_pose(variant).y_m);
    CHECK(chair_world_pose(first).x_m == chair_world_pose(variant).x_m);

    for (uint32_t tick = 1; tick <= 1100; ++tick) {
        float turn = tick <= 20 ? 0.3f : tick <= 40 ? -0.3f : 0.0f;
        float speed = tick <= 40 ? 0.0f : 1.0f;
        chair_step_t step = command(tick, speed, turn);
        chair_sensors_t a = advance(first, step);
        same_sensors(a, advance(repeat, step));
        advance(variant, step);
        same_pose(chair_world_pose(first), chair_world_pose(repeat));
        CHECK(chair_world_wall_hits(first) == chair_world_wall_hits(repeat));
        CHECK(chair_world_falls(first) == chair_world_falls(repeat));
        if (tick == 1) {
            CHECK(a.left_mps < 0 && a.right_mps > 0);
            chair_pose_t pose = chair_world_pose(first);
            CHECK(chair_world_step(first, &step) == EINVAL);
            chair_step_t gap = command(3, 1, 0);
            CHECK(chair_world_step(first, &gap) == EINVAL);
            chair_step_t wrong_time = command(2, 1, 0);
            ++wrong_time.time_ns;
            CHECK(chair_world_step(first, &wrong_time) == EINVAL);
            same_pose(pose, chair_world_pose(first));
            same_sensors(a, chair_world_sensors(first));
        }
        if (tick == 600) {
            CHECK(chair_world_pose(first).x_m > 3.5);
            CHECK(chair_world_wall_hits(first) == 0);
            CHECK(a.left_mps == 1 && a.right_mps == 1);
        }
    }
    CHECK(chair_world_pose(first).x_m > 5.5 && chair_world_pose(first).x_m < 6);
    CHECK(chair_world_wall_hits(first) == 1 && chair_world_falls(first) == 0);
    CHECK(chair_world_sensors(first).left_mps == 0);
    CHECK(chair_world_sensors(first).right_mps == 0);
    CHECK(chair_world_wall_hits(variant) == 1);
    chair_world_free(first);
    chair_world_free(repeat);
    chair_world_free(variant);

    chair_world_t *jamb = load("doorway", 42);
    for (uint32_t tick = 1; tick <= 600; ++tick)
        advance(jamb, command(tick, tick <= 100 ? 0 : 1,
                              tick <= 100 ? 0.6f : 0));
    CHECK(chair_world_pose(jamb).x_m < 3);
    CHECK(chair_world_wall_hits(jamb) == 1);
    chair_world_free(jamb);
}

static void drop(const char *course)
{
    chair_world_t *world = load(course, 42);
    float previous = 10;
    int saw_near = 0;
    for (uint32_t tick = 1; tick <= 850; ++tick) {
        chair_sensors_t sensors = advance(world, command(tick, tick <= 40 ? 0 : 1,
                                                       tick <= 40 ? 1.0f : 0));
        if (tick > 40 && !chair_world_falls(world)) {
            CHECK(sensors.drop_left_m > sensors.drop_right_m);
            CHECK(sensors.drop_right_m <= previous);
            previous = sensors.drop_right_m;
            if (previous > 0 && previous < 0.3f)
                saw_near = 1;
        }
    }
    CHECK(saw_near && chair_world_falls(world) == 1);
    CHECK(chair_world_wall_hits(world) == 0);
    chair_sensors_t sensors = chair_world_sensors(world);
    CHECK(sensors.drop_right_m == 0);
    CHECK(sensors.left_mps == 0 && sensors.right_mps == 0);
    chair_pose_t fallen = chair_world_pose(world);
    advance(world, command(851, -1, 1));
    same_pose(fallen, chair_world_pose(world));
    CHECK(chair_world_falls(world) == 1);
    chair_world_free(world);
}

static void ramp(void)
{
    chair_world_t *world = load("ramp", 42);
    for (uint32_t tick = 1; tick <= 500; ++tick)
        advance(world, command(tick, tick <= 100 ? 0 : 1, tick <= 100 ? 1 : 0));
    chair_sensors_t sensors = chair_world_sensors(world);
    CHECK(sensors.pitch_rad > 0.1f && sensors.roll_rad < -0.04f);
    CHECK(sensors.drop_left_m == 10 && sensors.drop_right_m == 10);
    CHECK(chair_world_falls(world) == 0 && chair_world_wall_hits(world) == 0);
    chair_world_free(world);
}

int main(void)
{
    doorway();
    drop("stair");
    drop("kerb");
    ramp();
    puts("T2 PASS: replay, seed variation, wheels, doorway, wall, stair, kerb and ramp");
    return 0;
}

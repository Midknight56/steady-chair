#include "world.h"
#include <errno.h>
#include <math.h>
#include <stdbool.h>
#include <stdlib.h>
#include <string.h>

typedef struct { double x, y; } point_t;
typedef struct { point_t start, end; } segment_t;
enum course { STUB, DOORWAY, STAIR, KERB, RAMP, DOORWAY_NARROW };

static const char *const course_names[] = {
    "stub", "doorway", "stair", "kerb", "ramp", "doorway-narrow"
};
static const segment_t room_walls[] = {
    {{0, 0}, {6, 0}}, {{6, 0}, {6, 4}}, {{6, 4}, {0, 4}}, {{0, 4}, {0, 0}},
};
static const double half_base = 0.30;
static const double half_track = 0.25;
static const double body_radius = 0.40;
static const double max_speed = 2.0;
static const double max_turn = 4.0;
static const double clear_range = 10.0;

struct chair_world {
    uint64_t dt_ns;
    chair_sensors_t sensors;
    chair_pose_t pose;
    enum course course;
    double edge_x;
    double drop_height;
    double doorway_clearance;
    segment_t divider[2];
    uint32_t wall_hits;
    uint32_t falls;
    bool touching_wall;
};

static double clamp(double n, double low, double high)
{
    return fmax(low, fmin(high, n));
}

static point_t minus(point_t a, point_t b)
{
    return (point_t){a.x - b.x, a.y - b.y};
}

static double dot(point_t a, point_t b)
{
    return a.x * b.x + a.y * b.y;
}

static double cross(point_t a, point_t b)
{
    return a.x * b.y - a.y * b.x;
}

static double distance_sq(point_t point, segment_t segment)
{
    point_t direction = minus(segment.end, segment.start);
    point_t offset = minus(point, segment.start);
    double fraction = clamp(dot(offset, direction) / dot(direction, direction), 0, 1);
    point_t separation = {offset.x - fraction * direction.x, offset.y - fraction * direction.y};
    return dot(separation, separation);
}

static double separation_sq(segment_t path, segment_t wall)
{
    point_t motion = minus(path.end, path.start);
    point_t edge = minus(wall.end, wall.start);
    double divisor = cross(motion, edge);
    if (divisor != 0) {
        point_t offset = minus(wall.start, path.start);
        double along_path = cross(offset, edge) / divisor;
        double along_wall = cross(offset, motion) / divisor;
        if (along_path >= 0 && along_path <= 1 && along_wall >= 0 && along_wall <= 1)
            return 0;
    }
    return fmin(fmin(distance_sq(path.start, wall), distance_sq(path.end, wall)),
                fmin(distance_sq(wall.start, path), distance_sq(wall.end, path)));
}

static bool wall_blocks(chair_world_t *world, chair_pose_t next)
{
    if (world->course != DOORWAY && world->course != DOORWAY_NARROW)
        return false;
    segment_t path = {{world->pose.x_m, world->pose.y_m}, {next.x_m, next.y_m}};
    if (path.start.x == path.end.x && path.start.y == path.end.y)
        return false;
    const double radius_sq = body_radius * body_radius;
    double divider_sq = fmin(separation_sq(path, world->divider[0]),
                             separation_sq(path, world->divider[1]));
    world->doorway_clearance = fmin(world->doorway_clearance,
                                    fmax(0, sqrt(divider_sq) - body_radius));
    if (divider_sq < radius_sq)
        return true;
    for (size_t i = 0; i < sizeof(room_walls) / sizeof(room_walls[0]); ++i)
        if (separation_sq(path, room_walls[i]) < radius_sq)
            return true;
    return false;
}

/* Front left, front right, rear left, rear right along the world x axis. */
static void corner_positions(chair_pose_t pose, double forward_x, double corners[4])
{
    double forward = half_base * forward_x;
    double left = -half_track * sin(pose.heading_rad);
    corners[0] = pose.x_m + forward + left;
    corners[1] = pose.x_m + forward - left;
    corners[2] = pose.x_m - forward + left;
    corners[3] = pose.x_m - forward - left;
}

static double height_at(const chair_world_t *world, double x)
{
    if (world->course == RAMP)
        return 0.20 * clamp(x - 2.0, 0, 2.0);
    return x >= world->edge_x ? -world->drop_height : 0.0;
}

static double drop_range(const chair_world_t *world, double x, double forward_x)
{
    if (x >= world->edge_x)
        return 0;
    if (forward_x <= 0)
        return clear_range;
    return fmin(clear_range, (world->edge_x - x) / forward_x);
}

static void read_course(const chair_world_t *world, chair_sensors_t *sensors)
{
    double forward_x = cos(world->pose.heading_rad);
    double x[4], height[4];
    corner_positions(world->pose, forward_x, x);
    for (size_t i = 0; i < 4; ++i)
        height[i] = height_at(world, x[i]);
    sensors->drop_left_m = (float)drop_range(world, x[0], forward_x);
    sensors->drop_right_m = (float)drop_range(world, x[1], forward_x);
    sensors->pitch_rad = (float)atan2(height[0] + height[1] - height[2] - height[3], 4 * half_base);
    sensors->roll_rad = (float)atan2(height[0] + height[2] - height[1] - height[3], 4 * half_track);
}

static bool lost_support(const chair_world_t *world)
{
    if (world->drop_height == 0)
        return false;
    double x[4];
    corner_positions(world->pose, cos(world->pose.heading_rad), x);
    for (size_t i = 0; i < 4; ++i)
        if (x[i] >= world->edge_x)
            return true;
    return false;
}

/* Integer mixing keeps each course repeatable, including seed zero. */
static double seed_offset(uint32_t seed)
{
    seed ^= seed >> 16;
    seed *= UINT32_C(0x7feb352d);
    seed ^= seed >> 15;
    seed *= UINT32_C(0x846ca68b);
    seed ^= seed >> 16;
    return (double)seed / UINT32_MAX * 2.0 - 1.0;
}

int chair_world_load(chair_world_t **out, const char *course, uint32_t seed, uint64_t dt_ns)
{
    if (!out || !course || !dt_ns)
        return EINVAL;
    size_t id = 0;
    while (id < sizeof(course_names) / sizeof(course_names[0]) && strcmp(course, course_names[id]))
        ++id;
    if (id == sizeof(course_names) / sizeof(course_names[0]) ||
        (id != STUB && dt_ns > UINT64_C(100000000)))
        return EINVAL;
    *out = calloc(1, sizeof(**out));
    if (!*out)
        return ENOMEM;
    chair_world_t *world = *out;
    world->dt_ns = dt_ns;
    world->course = (enum course)id;
    world->edge_x = INFINITY;
    if (world->course == STUB)
        return 0;

    double variation = seed_offset(seed);
    world->pose = (chair_pose_t){.x_m = 1, .y_m = 2 + 0.04 * variation};
    if (world->course == DOORWAY || world->course == DOORWAY_NARROW) {
        /* ADA Accessibility Standards 404.2.3 gives 815 mm of clear width. */
        double half_opening = world->course == DOORWAY_NARROW ? 0.815 / 2 : 0.5;
        world->divider[0] = (segment_t){{3, 0}, {3, 2 - half_opening}};
        world->divider[1] = (segment_t){{3, 2 + half_opening}, {3, 4}};
        point_t centre = {world->pose.x_m, world->pose.y_m};
        world->doorway_clearance = sqrt(fmin(distance_sq(centre, world->divider[0]),
                                             distance_sq(centre, world->divider[1]))) - body_radius;
    }
    if (world->course == STAIR || world->course == KERB) {
        world->edge_x = (world->course == STAIR ? 3.5 : 3.0) + 0.15 * variation;
        world->drop_height = world->course == STAIR ? 0.20 : 0.10;
    }
    read_course(world, &world->sensors);
    return 0;
}

void chair_world_free(chair_world_t *world) { free(world); }

int chair_world_start_approach(chair_world_t *world, double heading_rad, double range_m)
{
    if (!world || world->sensors.seq || !world->drop_height ||
        !isfinite(heading_rad) || fabs(heading_rad) > 0.8 ||
        !isfinite(range_m) || range_m <= 0 || range_m >= clear_range)
        return EINVAL;
    double forward = cos(heading_rad);
    world->pose.heading_rad = heading_rad;
    world->pose.x_m = world->edge_x - (range_m + half_base) * forward -
                      half_track * fabs(sin(heading_rad));
    read_course(world, &world->sensors);
    return 0;
}

static void step_stub(chair_world_t *world, chair_sensors_t *sensors, chair_drive_t drive)
{
    sensors->drop_left_m = sensors->drop_right_m = clear_range;
    sensors->left_mps = sensors->right_mps = drive.speed_mps;
    double dt_s = world->dt_ns / 1e9;
    world->pose.x_m += cos(world->pose.heading_rad) * drive.speed_mps * dt_s;
    world->pose.y_m += sin(world->pose.heading_rad) * drive.speed_mps * dt_s;
    world->pose.heading_rad += drive.turn_radps * dt_s;
}

static bool move_chair(chair_world_t *world, double speed, double turn, double dt_s)
{
    /* Integrate the arc at constant wheel speeds over this interval. */
    double half_turn = turn * dt_s * 0.5;
    double midpoint = world->pose.heading_rad + half_turn;
    double distance = speed * dt_s;
    if (half_turn != 0)
        distance *= sin(half_turn) / half_turn;
    chair_pose_t next = {
        .x_m = world->pose.x_m + distance * cos(midpoint),
        .y_m = world->pose.y_m + distance * sin(midpoint),
        .heading_rad = remainder(midpoint + half_turn, 6.2831853071795864769),
    };
    if (wall_blocks(world, next)) {
        if (!world->touching_wall)
            ++world->wall_hits;
        world->touching_wall = true;
        return false;
    }
    if (next.x_m != world->pose.x_m || next.y_m != world->pose.y_m)
        world->touching_wall = false;
    world->pose = next;
    if (lost_support(world)) {
        ++world->falls;
        return false;
    }
    return true;
}

static void step_course(chair_world_t *world, chair_sensors_t *sensors, chair_drive_t drive)
{
    double speed = clamp(drive.speed_mps, -max_speed, max_speed);
    double turn = clamp(drive.turn_radps, -max_turn, max_turn);
    if (!world->falls) {
        /* The collision checks run at least every 5 ms of simulated motion. */
        const uint64_t interval_ns = UINT64_C(5000000);
        unsigned slices = (unsigned)((world->dt_ns + interval_ns - 1) / interval_ns);
        double dt_s = world->dt_ns / (1e9 * slices);
        bool moved = true;
        for (unsigned i = 0; i < slices && moved; ++i)
            moved = move_chair(world, speed, turn, dt_s);
        if (moved) {
            sensors->left_mps = (float)(speed - half_track * turn);
            sensors->right_mps = (float)(speed + half_track * turn);
        }
    }
    read_course(world, sensors);
}

int chair_world_step(chair_world_t *world, const chair_step_t *step)
{
    if (!world || !step || step->reserved ||
        world->sensors.seq == UINT32_MAX || step->tick != world->sensors.seq + 1 ||
        world->sensors.time_ns > UINT64_MAX - world->dt_ns ||
        step->time_ns != world->sensors.time_ns + world->dt_ns ||
        !isfinite(step->applied.speed_mps) || !isfinite(step->applied.turn_radps))
        return EINVAL;
    chair_sensors_t sensors = {.seq = step->tick, .time_ns = step->time_ns};
    if (world->course == STUB)
        step_stub(world, &sensors, step->applied);
    else
        step_course(world, &sensors, step->applied);
    world->sensors = sensors;
    return 0;
}

chair_sensors_t chair_world_sensors(const chair_world_t *world) { return world->sensors; }

static double drop_uniform(uint32_t *seed)
{
    *seed ^= *seed << 13;
    *seed ^= *seed >> 17;
    *seed ^= *seed << 5;
    return (*seed + 0.5) / (UINT32_MAX + 1.0);
}

void chair_world_sample_noisy_drops(const chair_world_t *world, unsigned drop_percent,
                                  uint32_t *seed, chair_sensors_t *sample)
{
    const double miss = drop_uniform(seed);
    const double radius_draw = drop_uniform(seed);
    const double angle_draw = drop_uniform(seed);
    if (miss < drop_percent / 100.0)
        return;

    /* Box-Muller gives independent Gaussian errors for the two corners.
     * docs/research/st-vl53l1x-noise.txt gives the 5 mm standard deviation. */
    const double magnitude = 0.005 * sqrt(-2.0 * log(radius_draw));
    const double phase = 6.2831853071795864769 * angle_draw;
    *sample = chair_world_sensors(world);
    sample->drop_left_m = (float)clamp(sample->drop_left_m + magnitude * cos(phase), 0, clear_range);
    sample->drop_right_m = (float)clamp(sample->drop_right_m + magnitude * sin(phase), 0, clear_range);
}

chair_pose_t chair_world_pose(const chair_world_t *world) { return world->pose; }
uint32_t chair_world_wall_hits(const chair_world_t *world) { return world->wall_hits; }
uint32_t chair_world_falls(const chair_world_t *world) { return world->falls; }

double chair_world_doorway_clearance_m(const chair_world_t *world)
{
    return world->doorway_clearance;
}

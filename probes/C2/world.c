#include "world.h"

#include <math.h>
#include <string.h>

typedef struct { double x, y; } Point;
typedef struct { Point start, end; } Wall;

/* Metres. The divider at x = 3 has a one metre doorway. */
static const Wall walls[] = {
    {{0, 0}, {6, 0}},
    {{6, 0}, {6, 4}},
    {{6, 4}, {0, 4}},
    {{0, 4}, {0, 0}},
    {{3, 0}, {3, 1.5}},
    {{3, 2.5}, {3, 4}},
};
static const double tau = 6.2831853071795864769;

static double clamp(double value, double low, double high)
{
    return fmax(low, fmin(value, high));
}

static Point subtract(Point a, Point b)
{
    return (Point){a.x - b.x, a.y - b.y};
}

static double cross(Point a, Point b)
{
    return a.x * b.y - a.y * b.x;
}

static double dot(Point a, Point b)
{
    return a.x * b.x + a.y * b.y;
}

static int overlaps_wall(Point position)
{
    for (size_t i = 0; i < sizeof walls / sizeof walls[0]; ++i) {
        Wall wall = walls[i];
        Point segment = subtract(wall.end, wall.start);
        Point offset = subtract(position, wall.start);
        double fraction = clamp(dot(offset, segment) / dot(segment, segment), 0.0, 1.0);
        Point separation = subtract(offset, (Point){fraction * segment.x, fraction * segment.y});
        if (dot(separation, separation) < C2_RADIUS * C2_RADIUS)
            return 1;
    }
    return 0;
}

static double forward_range(Point position, Point direction)
{
    double nearest = INFINITY;
    for (size_t i = 0; i < sizeof walls / sizeof walls[0]; ++i) {
        Wall wall = walls[i];
        Point segment = subtract(wall.end, wall.start);
        Point offset = subtract(wall.start, position);
        double divisor = cross(direction, segment);
        if (divisor == 0.0)
            continue;
        double distance = cross(offset, segment) / divisor;
        double fraction = cross(offset, direction) / divisor;
        if (distance >= 0.0 && fraction >= 0.0 && fraction <= 1.0)
            nearest = fmin(nearest, distance);
    }
    return nearest;
}

Chair chair_start(uint32_t seed)
{
    Chair chair = {.x = 1.0, .y = 2.0, .stick_speed = 0.75, .random = seed};
    chair.range = forward_range((Point){chair.x, chair.y}, (Point){1, 0});
    return chair;
}

void chair_move(Chair *chair, double speed, double turn)
{
    chair->speed = clamp(speed, -C2_MAX_SPEED, C2_MAX_SPEED);
    chair->turn = clamp(turn, -C2_MAX_TURN, C2_MAX_TURN);
    chair->heading = remainder(chair->heading + chair->turn * C2_DT, tau);
    Point direction = {cos(chair->heading), sin(chair->heading)};
    Point next = {
        chair->x + direction.x * chair->speed * C2_DT,
        chair->y + direction.y * chair->speed * C2_DT,
    };
    if (!overlaps_wall(next)) {
        chair->x = next.x;
        chair->y = next.y;
    } else {
        chair->speed = 0.0;
    }
    chair->range = forward_range((Point){chair->x, chair->y}, direction);
    ++chair->tick;
}

static double random_signed(Chair *chair)
{
    chair->random = chair->random * UINT32_C(1664525) + UINT32_C(1013904223);
    return (double)(chair->random >> 8) / 8388608.0 - 1.0;
}

void chair_step(Chair *chair)
{
    chair->stick_speed = clamp(chair->stick_speed + 0.035 * random_signed(chair), 0.45, 1.1);
    chair->stick_turn = clamp(chair->stick_turn + 0.045 * random_signed(chair), -0.45, 0.45);

    /* At 200 steps per second, the 6 Hz shake repeats every 100 steps. */
    double phase = tau * ((chair->tick % 100) * 3 % 100) / 100.0;
    double stick_speed = chair->stick_speed + 0.15 * sin(phase);
    double stick_turn = chair->stick_turn + 0.35 * sin(phase);
    const double blend = 0.12;
    chair->filtered_speed += blend * (stick_speed - chair->filtered_speed);
    chair->filtered_turn += blend * (stick_turn - chair->filtered_turn);
    chair_move(chair, chair->filtered_speed, chair->filtered_turn);
}

static uint64_t hash_value(uint64_t hash, double value)
{
    unsigned char bytes[sizeof value];
    memcpy(bytes, &value, sizeof bytes);
    for (size_t i = 0; i < sizeof bytes; ++i) {
        hash ^= bytes[i];
        hash *= UINT64_C(1099511628211);
    }
    return hash;
}

uint64_t chair_path_hash(uint32_t seed, unsigned steps)
{
    Chair chair = chair_start(seed);
    uint64_t hash = UINT64_C(14695981039346656037);
    for (unsigned i = 0; i < steps; ++i) {
        chair_step(&chair);
        hash = hash_value(hash, chair.x);
        hash = hash_value(hash, chair.y);
        hash = hash_value(hash, chair.heading);
    }
    return hash;
}

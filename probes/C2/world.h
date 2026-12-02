#ifndef C2_WORLD_H
#define C2_WORLD_H

#include <stdint.h>

#define C2_DT 0.005
#define C2_RADIUS 0.20
#define C2_MAX_SPEED 1.20
#define C2_MAX_TURN 1.50

typedef struct {
    double x, y, heading;
    double speed, turn, range;
    double stick_speed, stick_turn;
    double filtered_speed, filtered_turn;
    uint32_t random;
    uint64_t tick;
} Chair;

Chair chair_start(uint32_t seed);
void chair_move(Chair *chair, double speed, double turn);
void chair_step(Chair *chair);
uint64_t chair_path_hash(uint32_t seed, unsigned steps);

#endif

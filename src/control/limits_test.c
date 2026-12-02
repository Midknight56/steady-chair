#include "control.h"

#include <assert.h>
#include <errno.h>
#include <math.h>
#include <stdio.h>

static void near(double actual, double expected)
{
    assert(fabs(actual - expected) < 1e-6);
}

int main(void)
{
    chair_filter_settings_t settings = {
        .dead_band = 0.25f, .shaping_exponent = 2.0f,
        .max_speed_mps = 2.0f, .max_turn_radps = 4.0f,
        .max_accel_mps2 = 1.0f, .max_turn_accel_radps2 = 2.0f,
        .valid_ms = 50,
    };
    chair_drive_t previous = {0};
    chair_drive_t wanted;

    assert(chair_shape_drive(&settings, (chair_axes_t){0.1f, -0.25f},
                            &previous, 2, 7, &wanted) == 0);
    near(wanted.speed_mps, 0);
    near(wanted.turn_radps, 0);
    assert(wanted.seq == 7 && wanted.valid_ms == 50);

    assert(chair_shape_drive(&settings, (chair_axes_t){-0.625f, 0.625f},
                            &previous, 2, 8, &wanted) == 0);
    near(wanted.speed_mps, 0.5);
    near(wanted.turn_radps, -1);

    assert(chair_shape_drive(&settings, (chair_axes_t){1, 1},
                            &previous, 2, 9, &wanted) == 0);
    near(wanted.speed_mps, 2);
    near(wanted.turn_radps, 4);
    assert(chair_shape_drive(&settings, (chair_axes_t){-2, -2},
                            &previous, 2, 10, &wanted) == 0);
    near(wanted.speed_mps, -2);
    near(wanted.turn_radps, -4);

    assert(chair_shape_drive(&settings, (chair_axes_t){1, 1},
                            &previous, 0.25f, 11, &wanted) == 0);
    near(wanted.speed_mps, 0.25);
    near(wanted.turn_radps, 0.5);
    previous = wanted;
    assert(chair_shape_drive(&settings, (chair_axes_t){-1, -1},
                            &previous, 0.125f, 12, &wanted) == 0);
    near(wanted.speed_mps, 0.125);
    near(wanted.turn_radps, 0.25);
    assert(chair_shape_drive(&settings, (chair_axes_t){NAN, 0},
                            &previous, 1, 13, &wanted) == EINVAL);
    assert(chair_shape_drive(&settings, (chair_axes_t){0, 0},
                            &previous, -1, 13, &wanted) == EINVAL);
    assert(wanted.seq == 12);
    puts("T1 limits: PASS");

    near(stop_distance(0, 0.5, 2, 0.25), 0.25);
    near(stop_distance(4, 0.5, 2, 0.25), 6.25);
    near(stop_distance(-4, 0.5, 2, 0.25), 6.25);
    assert(stop_distance(4, 0.5, 0, 0.25) == INFINITY);
    assert(stop_distance(4, 0.5, -1, 0.25) == INFINITY);
    assert(stop_distance(4, 0.5, NAN, 0.25) == INFINITY);
    assert(stop_distance(4, 0.5, INFINITY, 0.25) == INFINITY);
    assert(stop_distance(0, 0.5, 0, 0.25) == INFINITY);
    assert(stop_distance(4, -0.5, 2, 0.25) == INFINITY);
    assert(stop_distance(4, 0.5, 2, -0.25) == INFINITY);
    puts("T1 stop distance: PASS");
    return 0;
}

#ifndef CHAIR_CONTROL_H
#define CHAIR_CONTROL_H
#include "chair_msgs.h"

enum chair_filter_kind { CHAIR_FILTER_NONE, CHAIR_FILTER_LOW_PASS, CHAIR_FILTER_ADAPTIVE };
typedef struct {
    uint32_t kind, sample_hz;
    float low_pass_hz, tremor_min_hz, tremor_max_hz, adaptation_gain;
    float dead_band, shaping_exponent;
    float max_speed_mps, max_turn_radps;
    float max_accel_mps2, max_turn_accel_radps2;
    uint32_t valid_ms;
} chair_filter_settings_t;

typedef struct chair_filter chair_filter_t;
typedef struct { float x, y; } chair_axes_t;
/* Allocate and validate once. Step operates on caller owned output without allocation.
 * Functions returning int give zero on success, or an errno value on error. */
int chair_filter_init(chair_filter_t **out, const chair_filter_settings_t *settings);
void chair_filter_free(chair_filter_t *filter);
int chair_filter_step(chair_filter_t *filter, const chair_joy_t *sample, chair_axes_t *clean);
int chair_shape_drive(const chair_filter_settings_t *settings, chair_axes_t clean,
                      const chair_drive_t *previous, float dt_s, uint32_t seq,
                      chair_drive_t *wanted);
double stop_distance(double speed_mps, double reaction_s, double brake_mps2, double margin_m);
#endif

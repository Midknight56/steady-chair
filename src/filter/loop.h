#ifndef CHAIR_LOOP_H
#define CHAIR_LOOP_H

#include "control.h"

#define CHAIR_NS_PER_MS UINT64_C(1000000)
#define CHAIR_NS_PER_SEC UINT64_C(1000000000)
#define CHAIR_FILTER_DEFAULT (CHAIR_FILTER_ADAPTIVE + 1u)
#define CHAIR_INPUT_VALID_MS 120u
#define CHAIR_DRIVE_VALID_MS 100u

typedef struct {
    chair_filter_settings_t settings;
    chair_filter_t *filter;
    chair_drive_t previous;
    chair_joy_t sample;
    uint64_t next_ns, expires_ns;
    uint32_t last_seq[CHAIR_SOURCE_NETWORK + 1];
    unsigned seen_sources;
    int reset_filter;
} chair_loop_t;

int chair_joy_valid(const chair_joy_t *sample);
int chair_loop_init(chair_loop_t *loop, unsigned kind, uint64_t now);
int chair_settings_read(const char *path, chair_filter_settings_t *settings);
int chair_loop_apply_settings(chair_loop_t *loop, const chair_filter_settings_t *settings);
void chair_loop_destroy(chair_loop_t *loop);
int chair_loop_accept(chair_loop_t *loop, const chair_joy_t *sample, uint64_t now);
/* EAGAIN means that no command is due or no fresh sample remains. */
int chair_loop_tick(chair_loop_t *loop, uint64_t now, chair_drive_t *drive);
/* Acceleration starts from the last command accepted by the drive. */
void chair_loop_commit(chair_loop_t *loop, const chair_drive_t *drive);

#endif

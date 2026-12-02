#include "chair_msgs.h"

#include <fcntl.h>
#include <inttypes.h>
#include <math.h>
#include <stdio.h>
#include <string.h>
#include <unistd.h>

int main(void)
{
    int fd = open(CHAIR_DEVICE, O_RDONLY);
    if (fd < 0) {
        perror("open state");
        return 1;
    }
    chair_state_t state = {0};
    int err = devctl(fd, CHAIR_DCMD_STATE, &state, sizeof(state), NULL);
    close(fd);
    if (err) {
        fprintf(stderr, "read state: %s\n", strerror(err));
        return 1;
    }
    chair_sensors_t s = state.sensors;
    if (!isfinite(state.applied.speed_mps) || !isfinite(state.applied.turn_radps) ||
        !isfinite(s.drop_left_m) || !isfinite(s.drop_right_m) ||
        !isfinite(s.pitch_rad) || !isfinite(s.roll_rad) ||
        !isfinite(s.left_mps) || !isfinite(s.right_mps))
        return 1;
    return printf("{\"seq\":%" PRIu32 ",\"speed_mps\":%.9g,\"turn_radps\":%.9g,"
                  "\"valid_ms\":%" PRIu32 ",\"braked\":%" PRIu32 ",\"reason\":%" PRIu32 ","
                  "\"veto_level\":%" PRIu32 ",\"veto_reason\":%" PRIu32 ","
                  "\"sensor_tick\":%" PRIu32 ",\"sensor_time_ns\":%" PRIu64 ","
                  "\"drop_left_m\":%.9g,\"drop_right_m\":%.9g,\"pitch_rad\":%.9g,"
                  "\"roll_rad\":%.9g,\"left_mps\":%.9g,\"right_mps\":%.9g}\n",
                  state.applied.seq, (double)state.applied.speed_mps,
                  (double)state.applied.turn_radps, state.applied.valid_ms, state.braked,
                  state.reason, state.veto.level, state.veto.reason, s.seq, s.time_ns,
                  (double)s.drop_left_m, (double)s.drop_right_m, (double)s.pitch_rad,
                  (double)s.roll_rad, (double)s.left_mps, (double)s.right_mps) < 0;
}

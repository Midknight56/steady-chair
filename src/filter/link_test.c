#include "chair_msgs.h"
#include "../drive/guard_device.h"

#include <arpa/inet.h>
#include <errno.h>
#include <fcntl.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/socket.h>
#include <time.h>
#include <unistd.h>

static void require(int condition, const char *message)
{
    if (!condition) {
        fprintf(stderr, "T4 FAIL %s\n", message);
        exit(EXIT_FAILURE);
    }
}

static void pause_ms(long ms)
{
    struct timespec delay = {.tv_nsec = ms * 1000000};
    while (nanosleep(&delay, &delay) < 0 && errno == EINTR) {}
}

static chair_state_t state(int fd)
{
    chair_state_t current;
    require(devctl(fd, CHAIR_DCMD_STATE, &current, sizeof(current), NULL) == 0,
            "read drive state");
    return current;
}

static void observe(int fd, uint32_t seq, int braked, int single)
{
    chair_state_t current = {0};
    /* Wait by the clock, not by a loop count: on a busy machine each poll can take far
     * longer than 2 ms, and the replay or the input process may start late. */
    struct timespec start, now;
    clock_gettime(CLOCK_MONOTONIC, &start);
    for (;;) {
        clock_gettime(CLOCK_MONOTONIC, &now);
        if ((now.tv_sec - start.tv_sec) * 1000L + (now.tv_nsec - start.tv_nsec) / 1000000L > 10000L)
            break;
        current = state(fd);
        if (current.applied.seq == seq && current.braked == (unsigned)braked) {
            if (single) {
                uint32_t tick = braked ? 2 : 1;
                float speed = braked ? 0 : .5f;
                if (current.sensors.seq != tick)
                    continue;
                require(current.sensors.time_ns == tick * CHAIR_STEP_NS &&
                        current.sensors.left_mps == speed && current.sensors.right_mps == speed,
                        "single sample round trip matches world wheels and tick");
            }
            if (!braked) {
                require(current.applied.speed_mps > 0, "observed positive drive speed");
                require(single ? current.applied.speed_mps == .5f &&
                                 current.applied.valid_ms == 3000 :
                                 current.applied.valid_ms > 0 && current.applied.valid_ms <= 100,
                        "observed expected command lifetime and motion");
            } else {
                require(current.applied.speed_mps == 0 && current.applied.turn_radps == 0,
                        "brake zeroes both outputs");
                require(current.reason == CHAIR_REASON_FILTER_LOST, "drive expired the last command");
            }
            return;
        }
        if (!braked && current.applied.seq == seq && current.braked)
            require(0, "missed the moving window: the drive already braked on this command");
        pause_ms(1);
    }
    fprintf(stderr, "drive state seq=%u braked=%u reason=%u\n",
            current.applied.seq, current.braked, current.reason);
    require(0, braked ? "observe drive brake" : "observe commanded motion");
}

static void network(int fd)
{
    int sock = socket(AF_INET, SOCK_DGRAM, 0);
    require(sock >= 0, "open gamepad socket");
    struct sockaddr_in to = {.sin_family = AF_INET, .sin_port = htons(19002),
                             .sin_addr.s_addr = htonl(INADDR_LOOPBACK)};
    chair_joy_t joy = {.type = CHAIR_JOY_MSG, .seq = 530, .y = .65f,
                       .source = CHAIR_SOURCE_NETWORK, .valid_ms = 120};
    require(sendto(sock, &joy, sizeof(joy), 0, (struct sockaddr *)&to, sizeof(to)) == sizeof(joy),
            "send gamepad sample");
    observe(fd, joy.seq, 0, 0);
    for (unsigned i = 0; i < 40; ++i) {
        require(sendto(sock, &joy, sizeof(joy), 0, (struct sockaddr *)&to, sizeof(to)) == sizeof(joy),
                "send duplicate gamepad sample");
        pause_ms(5);
    }
    observe(fd, joy.seq, 1, 0);
    close(sock);
    puts("T4 PASS UDP gamepad, duplicate rejection and stale brake");
}

static void approved_speed(int fd, uint32_t seq, float speed)
{
    /* Watch the whole replay. The speed must never pass the approved cap, and must reach it.
     * A single read at the last sample is fragile: a late input sample on a busy machine
     * correctly restarts the ramp from zero, so the last value alone can be below the cap.
     * Each replay is 1200 readings (6 s at 200 per second). With 600 readings, one gate run in three
     * on a busy PC ended the replay before the drive reached the cap (run 1, 3 Dec), and the same
     * check flaked once before. The cap is never allowed to be passed, at any length. */
    struct timespec start, now;
    clock_gettime(CLOCK_MONOTONIC, &start);
    float highest = 0;
    uint32_t last_seq = 0;
    chair_state_t last = {0};
    for (;;) {
        clock_gettime(CLOCK_MONOTONIC, &now);
        if ((now.tv_sec - start.tv_sec) * 1000L + (now.tv_nsec - start.tv_nsec) / 1000000L > 15000L)
            break;
        chair_state_t current = state(fd);
        if (!current.braked && current.applied.seq + 1200u > seq && current.applied.seq <= seq) {
            if (current.applied.speed_mps > speed) {
                fprintf(stderr, "seq=%u applied=%.6f cap=%.6f\n",
                        current.applied.seq, current.applied.speed_mps, speed);
                require(0, "drive speed stayed at or under the approved cap");
            }
            if (current.applied.speed_mps > highest)
                highest = current.applied.speed_mps;
            last_seq = current.applied.seq;
        }
        if (last_seq == seq || (current.applied.seq == seq && current.braked)) {
            if (highest != speed)
                fprintf(stderr, "highest=%.6f cap=%.6f\n", highest, speed);
            require(highest == speed, "drive reached the approved speed cap");
            return;
        }
        pause_ms(1);
        last = current;
    }
    fprintf(stderr, "want seq=%u cap=%.3f; last seq=%u braked=%u speed=%.6f reason=%u highest=%.6f\n",
            seq, speed, last.applied.seq, last.braked, last.applied.speed_mps, last.reason, highest);
    require(0, "observe approved settings in live motion");
}

int main(int argc, char **argv)
{
    require(argc == 2, "select link check");
    if (strcmp(argv[1], "guard") == 0) {
        int guard = open(CHAIR_GUARD_DEVICE, O_WRONLY);
        require(guard >= 0, "guard account opens guard path");
        chair_veto_t clear = {0};
        puts("test guard ready");
        fflush(stdout);
        for (;;) {
            require(devctl(guard, CHAIR_DCMD_VETO, &clear, sizeof(clear), NULL) == 0,
                    "refresh test guard");
            pause_ms(5);
        }
    }
    require(geteuid() != 0 && getegid() == 1803, "check input account and shared group");
    int fd = open(CHAIR_DEVICE, O_RDWR);
    require(fd >= 0, "filter account opens drive path");
    if (strcmp(argv[1], "access") == 0) {
        int guard = open(CHAIR_GUARD_DEVICE, O_WRONLY);
        require(guard < 0 && (errno == EACCES || errno == EPERM), "filter account refused guard path");
        puts("T4 PASS filter account opens drive and is refused guard");
    } else if (strcmp(argv[1], "network") == 0) {
        network(fd);
    } else if (strcmp(argv[1], "recorded") == 0) {
        observe(fd, 639, 0, 0);
        observe(fd, 639, 1, 0);
        puts("T4 PASS recorded drive and end of input brake");
    } else if (strcmp(argv[1], "single-moving") == 0) {
        observe(fd, 37, 0, 1);
    } else if (strcmp(argv[1], "single-braked") == 0) {
        observe(fd, 37, 1, 1);
        puts("S0 PASS single sample retains drive values and expires");
    } else if (strcmp(argv[1], "approved-start") == 0) {
        approved_speed(fd, 2000, .4f);
    } else if (strcmp(argv[1], "approved-reload") == 0) {
        approved_speed(fd, 3400, .8f);
    } else if (strcmp(argv[1], "approved-invalid") == 0) {
        approved_speed(fd, 4800, .8f);
    } else if (strcmp(argv[1], "approved-private") == 0) {
        approved_speed(fd, 6200, .8f);
    } else {
        require(0, "unknown link check");
    }
    close(fd);
    return 0;
}

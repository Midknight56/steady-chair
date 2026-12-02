#include "guard.h"
#include "world.h"

#include <arpa/inet.h>
#include <errno.h>
#include <poll.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/socket.h>
#include <unistd.h>

enum { TICKS_PER_FRAME = CHAIR_LOOP_HZ / 25, SEED = 42, IDLE_MS = 15000 };

static void header(void)
{
    puts("course,tick,time_ns,x,y,heading,drop_left,drop_right,pitch,roll,"
         "wheel_left,wheel_right,request,applied,applied_turn,veto,reason,hits,falls,edge_x");
}

static double edge_x(const chair_world_t *world)
{
    return chair_world_pose(world).x_m + 0.30 + chair_world_sensors(world).drop_left_m;
}

static void frame(const chair_world_t *world, const char *course, double edge,
                  chair_step_t step, float request, int veto, int reason)
{
    chair_pose_t pose = chair_world_pose(world);
    chair_sensors_t sensors = chair_world_sensors(world);
    printf("%s,%u,%llu,%.9f,%.9f,%.9f,%.9g,%.9g,%.9g,%.9g,%.9g,%.9g,"
           "%.9g,%.9g,%.9g,%d,%d,%u,%u,%.9f\n",
           course, sensors.seq, (unsigned long long)sensors.time_ns,
           pose.x_m, pose.y_m, pose.heading_rad, sensors.drop_left_m, sensors.drop_right_m,
           sensors.pitch_rad, sensors.roll_rad, sensors.left_mps, sensors.right_mps,
           request, step.applied.speed_mps, step.applied.turn_radps, veto, reason,
           chair_world_wall_hits(world), chair_world_falls(world), edge);
}

static int demo_course(const char *course, unsigned frames, float speed)
{
    chair_world_t *world;
    int error = chair_world_load(&world, course, SEED, CHAIR_STEP_NS);
    if (error)
        return error;

    double edge = edge_x(world);
    chair_guard_t guard = {0};
    chair_state_t state = {0};
    for (unsigned tick = 1; tick <= frames * TICKS_PER_FRAME; ++tick) {
        float request = tick > 24 ? speed : 0;
        chair_step_t step = {
            .tick = tick, .time_ns = tick * CHAIR_STEP_NS,
            .applied = {.seq = tick, .speed_mps = request, .valid_ms = 100},
        };
        chair_veto_t veto = chair_guard_evaluate(&guard, &state, step.time_ns);
        if (veto.level == CHAIR_VETO_STOP)
            step.applied = (chair_drive_t){.seq = tick};
        else if (veto.level == CHAIR_VETO_SLOW)
            step.applied.speed_mps *= 0.5f;

        error = chair_world_step(world, &step);
        if (error)
            break;
        state.sensors = chair_world_sensors(world);
        state.applied = step.applied;
        if (tick % TICKS_PER_FRAME == 0)
            frame(world, course, edge, step, request, veto.level, veto.reason);
    }
    chair_world_free(world);
    return error;
}

static int live_steps(int socket_fd, chair_world_t *world, const char *course, unsigned ticks)
{
    double edge = edge_x(world);
    chair_step_t previous = {0};
    header();
    while (previous.tick < ticks) {
        struct pollfd watched = {.fd = socket_fd, .events = POLLIN};
        int ready = poll(&watched, 1, IDLE_MS);
        if (ready <= 0)
            return ready == 0 ? ETIMEDOUT : errno;
        struct sockaddr_in peer;
        socklen_t size = sizeof(peer);
        unsigned char packet[sizeof(chair_step_t) + 1];
        ssize_t count = recvfrom(socket_fd, packet, sizeof(packet), 0,
                                 (struct sockaddr *)&peer, &size);
        if (count < 0)
            return errno;
        if (count != sizeof(chair_step_t))
            continue;

        chair_step_t step;
        memcpy(&step, packet, sizeof(step));
        if (!previous.tick || memcmp(&step, &previous, sizeof(step))) {
            if (chair_world_step(world, &step))
                continue;
            previous = step;
            if (step.tick % TICKS_PER_FRAME == 0)
                frame(world, course, edge, step, -1, -1, -1);
        }
        chair_sensors_t reply = chair_world_sensors(world);
        if (sendto(socket_fd, &reply, sizeof(reply), 0, (struct sockaddr *)&peer, size) < 0)
            return errno;
    }
    return 0;
}

static int live(const char *address, const char *course, unsigned ticks, unsigned port)
{
    struct sockaddr_in local = {.sin_family = AF_INET, .sin_port = htons(port)};
    if (inet_pton(AF_INET, address, &local.sin_addr) != 1)
        return EINVAL;
    chair_world_t *world;
    int error = chair_world_load(&world, course, SEED, CHAIR_STEP_NS);
    if (error)
        return error;

    int fd = socket(AF_INET, SOCK_DGRAM, 0);
    socklen_t size = sizeof(local);
    if (fd < 0 || bind(fd, (struct sockaddr *)&local, sizeof(local)) < 0 ||
        getsockname(fd, (struct sockaddr *)&local, &size) < 0) {
        error = errno;
    } else {
        fprintf(stderr, "world ready %u\n", ntohs(local.sin_port));
        error = live_steps(fd, world, course, ticks);
    }
    if (fd >= 0)
        close(fd);
    chair_world_free(world);
    return error;
}

static int valid_number(const char *value, unsigned long limit, unsigned long *number)
{
    if (!*value || value[strspn(value, "0123456789")])
        return 0;
    errno = 0;
    *number = strtoul(value, NULL, 10);
    return !errno && *number <= limit;
}

int main(int argc, char **argv)
{
    int error = EINVAL;
    if (argc == 1) {
        header();
        error = demo_course("doorway", 80, 1.2f);
        if (!error)
            error = demo_course("ramp", 90, 1.12f);
        if (!error)
            error = demo_course("stair", 110, 1.5f);
    } else if (argc == 6 && strcmp(argv[1], "live") == 0) {
        unsigned long ticks, port;
        if (valid_number(argv[4], 60000, &ticks) && ticks && ticks % TICKS_PER_FRAME == 0 &&
            valid_number(argv[5], 65535, &port))
            error = live(argv[2], argv[3], ticks, port);
    }
    if (error)
        fprintf(stderr, "film world: %s\n", strerror(error));
    return error ? 1 : 0;
}

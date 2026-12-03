#include "world.h"
#include <arpa/inet.h>
#include <errno.h>
#include <stdbool.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/socket.h>
#include <unistd.h>

int main(int argc, char **argv)
{
    const char *bind_ip = argc >= 2 ? argv[1] : "127.0.0.1";
    const char *course = argc >= 3 ? argv[2] : "stub";
    unsigned long seed = 42;
    if (argc >= 4) {
        const char *value = argv[3];
        if (!*value || value[strspn(value, "0123456789")] != '\0')
            return 2;
        errno = 0;
        seed = strtoul(value, NULL, 10);
        if (errno || seed > UINT32_MAX)
            return 2;
    }
    struct sockaddr_in local = {.sin_family = AF_INET, .sin_port = htons(CHAIR_WORLD_PORT)};
    bool approach = argc == 7 && strcmp(argv[4], "--approach") == 0;
    if ((!approach && argc > 4) || inet_pton(AF_INET, bind_ip, &local.sin_addr) != 1)
        return 2;
    chair_world_t *world;
    int error = chair_world_load(&world, course, (uint32_t)seed, CHAIR_STEP_NS);
    if (error) {
        fprintf(stderr, "world course: %s\n", strerror(error));
        return 2;
    }
    if (approach) {
        char *heading_end, *range_end;
        double heading = strtod(argv[5], &heading_end);
        double range = strtod(argv[6], &range_end);
        if (heading_end == argv[5] || *heading_end || range_end == argv[6] || *range_end ||
            chair_world_start_approach(world, heading, range)) {
            chair_world_free(world);
            return 2;
        }
    }
    int fd = socket(AF_INET, SOCK_DGRAM, 0);
    if (fd < 0 || bind(fd, (struct sockaddr *)&local, sizeof(local)) < 0) {
        perror("world socket");
        if (fd >= 0)
            close(fd);
        chair_world_free(world);
        return 1;
    }
    setvbuf(stdout, NULL, _IOLBF, 0);
    puts("world ready");
    chair_step_t previous = {0};
    bool reported_fall = false;
    for (;;) {
        unsigned char buf[sizeof(chair_step_t) + 1];
        struct sockaddr_in peer;
        socklen_t len = sizeof(peer);
        ssize_t n = recvfrom(fd, buf, sizeof(buf), 0, (struct sockaddr *)&peer, &len);
        if (n < 0) {
            if (errno == EINTR) continue;
            perror("world receive");
            break;
        }
        if ((size_t)n != sizeof(previous))
            continue;
        chair_step_t step;
        memcpy(&step, buf, sizeof(step));
        if (!previous.tick || memcmp(&previous, &step, sizeof(step))) {
            if (chair_world_step(world, &step)) continue;
            previous = step;
            if (!approach)
                printf("world tick=%u seq=%u wheel=%.3f\n", step.tick, step.applied.seq,
                       (double)chair_world_sensors(world).left_mps);
            else if (!reported_fall && chair_world_falls(world)) {
                puts("world fall");
                reported_fall = true;
            }
        }
        chair_sensors_t sensors = chair_world_sensors(world);
        if (sendto(fd, &sensors, sizeof(sensors), 0, (struct sockaddr *)&peer, len) < 0)
            perror("world reply");
    }
    close(fd);
    chair_world_free(world);
    return 1;
}

#include "world.h"
#include <arpa/inet.h>
#include <errno.h>
#include <stdio.h>
#include <string.h>
#include <sys/socket.h>
#include <unistd.h>

int main(int argc, char **argv)
{
    const char *bind_ip = argc == 2 ? argv[1] : "127.0.0.1";
    struct sockaddr_in local = {.sin_family = AF_INET, .sin_port = htons(CHAIR_WORLD_PORT)};
    if (argc > 2 || inet_pton(AF_INET, bind_ip, &local.sin_addr) != 1)
        return 2;
    int fd = socket(AF_INET, SOCK_DGRAM, 0);
    if (fd < 0 || bind(fd, (struct sockaddr *)&local, sizeof(local)) < 0) {
        perror("world socket");
        return 1;
    }
    chair_world_t *world;
    if (chair_world_load(&world, "stub", 42, CHAIR_STEP_NS))
        return 1;
    setvbuf(stdout, NULL, _IOLBF, 0);
    puts("world ready");
    chair_step_t previous = {0};
    for (;;) {
        unsigned char buf[sizeof(chair_step_t) + 1];
        struct sockaddr_in peer;
        socklen_t len = sizeof(peer);
        ssize_t n = recvfrom(fd, buf, sizeof(buf), 0, (struct sockaddr *)&peer, &len);
        if (n < 0) {
            if (errno == EINTR) continue;
            perror("world receive");
            return 1;
        }
        if ((size_t)n != sizeof(previous))
            continue;
        chair_step_t step;
        memcpy(&step, buf, sizeof(step));
        if (!previous.tick || memcmp(&previous, &step, sizeof(step))) {
            if (chair_world_step(world, &step)) continue;
            previous = step;
            printf("world tick=%u seq=%u wheel=%.3f\n", step.tick, step.applied.seq,
                   (double)chair_world_sensors(world).left_mps);
        }
        chair_sensors_t sensors = chair_world_sensors(world);
        if (sendto(fd, &sensors, sizeof(sensors), 0, (struct sockaddr *)&peer, len) < 0)
            perror("world reply");
    }
}

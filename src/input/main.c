#include "../filter/loop.h"
#include <arpa/inet.h>
#include <errno.h>
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/dispatch.h>
#include <sys/neutrino.h>
#include <sys/socket.h>
#include <time.h>
#include <unistd.h>

static int read_uint(const char *text, uint32_t *out)
{
    char *end;
    errno = 0;
    unsigned long value = strtoul(text, &end, 10);
    if (errno || *text < '0' || *text > '9' || *end || value > UINT32_MAX)
        return -1;
    *out = (uint32_t)value;
    return 0;
}

static int read_axis(const char *text, float *out)
{
    char *end;
    *out = strtof(text, &end);
    return end == text || *end || !isfinite(*out) || fabsf(*out) > 1;
}

static uint64_t now_ns(void)
{
    struct timespec now;
    clock_gettime(CLOCK_MONOTONIC, &now);
    return (uint64_t)now.tv_sec * CHAIR_NS_PER_SEC + now.tv_nsec;
}

static int send_sample(int coid, chair_joy_t *joy)
{
    const uint64_t allowance = CHAIR_DRIVE_VALID_MS * CHAIR_NS_PER_MS;
    joy->capture_ns = now_ns();
    if (TimerTimeout(CLOCK_MONOTONIC, _NTO_TIMEOUT_SEND | _NTO_TIMEOUT_REPLY,
                     NULL, &allowance, NULL) < 0)
        return errno;
    return MsgSend(coid, joy, sizeof(*joy), NULL, 0) < 0 ? errno : 0;
}

static int network(int coid, const struct sockaddr_in *address)
{
    int fd = socket(AF_INET, SOCK_DGRAM, 0);
    if (fd < 0)
        return errno;
    int err = bind(fd, (const struct sockaddr *)address, sizeof(*address)) < 0 ? errno : 0;
    if (!err) {
        puts("input ready");
        fflush(stdout);
    }
    while (!err) {
        unsigned char packet[sizeof(chair_joy_t) + 1];
        ssize_t bytes = recv(fd, packet, sizeof(packet), 0);
        if (bytes < 0 && errno != EINTR)
            err = errno;
        if (bytes != sizeof(chair_joy_t))
            continue;
        chair_joy_t joy;
        memcpy(&joy, packet, sizeof(joy));
        if (joy.source != CHAIR_SOURCE_NETWORK || joy.capture_ns != 0)
            continue;
        err = send_sample(coid, &joy);
        if (err == EINVAL || err == EALREADY || err == ESTALE)
            err = 0;
    }
    close(fd);
    return err;
}

static int replay(int coid, const char *path)
{
    FILE *record = fopen(path, "r");
    if (!record)
        return errno;
    uint64_t next = now_ns();
    char *line = NULL;
    size_t capacity = 0;
    int err = 0;
    ssize_t length;
    const char space[] = " \t\r\n";
    while (!err && (length = getline(&line, &capacity, record)) >= 0) {
        chair_joy_t joy = {.type = CHAIR_JOY_MSG, .source = CHAIR_SOURCE_RECORDED,
                           .valid_ms = CHAIR_INPUT_VALID_MS};
        if (memchr(line, '\0', (size_t)length)) {
            err = EINVAL;
            break;
        }
        char *rest;
        char *seq = strtok_r(line, space, &rest);
        char *x = strtok_r(NULL, space, &rest);
        char *y = strtok_r(NULL, space, &rest);
        if (!seq || !x || !y || strtok_r(NULL, space, &rest) ||
            read_uint(seq, &joy.seq) || read_axis(x, &joy.x) || read_axis(y, &joy.y)) {
            err = EINVAL;
            break;
        }
        struct timespec deadline = {.tv_sec = next / CHAIR_NS_PER_SEC,
                                    .tv_nsec = next % CHAIR_NS_PER_SEC};
        do {
            err = clock_nanosleep(CLOCK_MONOTONIC, TIMER_ABSTIME, &deadline, NULL);
        } while (err == EINTR);
        if (err)
            break;
        err = send_sample(coid, &joy);
        uint64_t now = now_ns();
        /* Keep the schedule but avoid sending a burst after a slow cycle. */
        next += ((now - next) / CHAIR_STEP_NS + 1) * CHAIR_STEP_NS;
    }
    if (!err && !feof(record))
        err = errno ? errno : EIO;
    free(line);
    fclose(record);
    return err;
}

int main(int argc, char **argv)
{
    int use_network = argc == 4 && strcmp(argv[1], "--network") == 0;
    int use_replay = argc == 3 && strcmp(argv[1], "--replay") == 0;
    struct sockaddr_in address = {.sin_family = AF_INET};
    chair_joy_t joy = {.type = CHAIR_JOY_MSG, .source = CHAIR_SOURCE_RECORDED};
    uint32_t port;
    if (use_network && (inet_pton(AF_INET, argv[2], &address.sin_addr) != 1 ||
                        read_uint(argv[3], &port) || port == 0 || port > UINT16_MAX))
        goto usage;
    if (use_network)
        address.sin_port = htons(port);
    if (!use_network && !use_replay &&
        (argc != 5 || read_uint(argv[1], &joy.seq) || read_axis(argv[2], &joy.x) ||
         read_axis(argv[3], &joy.y) || read_uint(argv[4], &joy.valid_ms) ||
         !joy.valid_ms || joy.valid_ms > CHAIR_MAX_VALID_MS))
        goto usage;

    int coid = name_open(CHAIR_FILTER_NAME, 0);
    if (coid < 0) { perror("open filter"); return 1; }
    int err;
    if (use_network)
        err = network(coid, &address);
    else if (use_replay)
        err = replay(coid, argv[2]);
    else
        err = send_sample(coid, &joy);
    name_close(coid);
    if (err)
        fprintf(stderr, "input: %s\n", strerror(err));
    return err != 0;

usage:
    fprintf(stderr, "usage: chair-input sequence x y valid_ms\n"
                    "       chair-input --network bind_ipv4 port\n"
                    "       chair-input --replay file\n");
    return 2;
}

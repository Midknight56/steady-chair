#include "chair_msgs.h"
#include "../../src/drive/guard_device.h"
#include "../../src/filter/loop.h"

#include <arpa/inet.h>
#include <errno.h>
#include <fcntl.h>
#include <signal.h>
#include <stdbool.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/socket.h>
#include <time.h>
#include <unistd.h>

#define TEST_INPUT_PORT 29026
#define TEST_INPUT_VALID_MS 80u

static const char *test = "setup";

static void require(bool ok, const char *message)
{
    if (!ok) {
        fprintf(stderr, "T6 %s FAIL: %s\n", test, message);
        exit(EXIT_FAILURE);
    }
}

static uint64_t now_ns(void)
{
    struct timespec now;
    require(clock_gettime(CLOCK_MONOTONIC, &now) == 0, "read clock");
    return (uint64_t)now.tv_sec * CHAIR_NS_PER_SEC + now.tv_nsec;
}

static void pause_step(void)
{
    struct timespec delay = {.tv_nsec = CHAIR_STEP_NS};
    while (nanosleep(&delay, &delay) < 0)
        require(errno == EINTR, "wait for a control step");
}

static chair_state_t read_state(int fd)
{
    chair_state_t state;
    require(devctl(fd, CHAIR_DCMD_STATE, &state, sizeof(state), NULL) == 0,
            "read drive state");
    return state;
}

static void send_sample(int udp, uint32_t seq)
{
    const struct sockaddr_in to = {.sin_family = AF_INET, .sin_port = htons(TEST_INPUT_PORT),
                                   .sin_addr.s_addr = htonl(INADDR_LOOPBACK)};
    const chair_joy_t sample = {.type = CHAIR_JOY_MSG, .seq = seq, .x = .3f, .y = .8f,
                                .source = CHAIR_SOURCE_NETWORK, .valid_ms = TEST_INPUT_VALID_MS};
    require(sendto(udp, &sample, sizeof(sample), 0, (const struct sockaddr *)&to, sizeof(to))
            == sizeof(sample), "send joystick sample");
}

static bool world_saw_brake(uint32_t after_tick, uint32_t applied_seq)
{
    FILE *log = fopen("world.out", "r");
    require(log != NULL, "open world output");
    char line[256];
    bool found = false;
    while (fgets(line, sizeof(line), log)) {
        unsigned tick, seq;
        float wheel;
        if (sscanf(line, "world tick=%u seq=%u wheel=%f", &tick, &seq, &wheel) == 3 &&
            tick > after_tick && seq == applied_seq && wheel == 0) {
            found = true;
            break;
        }
    }
    fclose(log);
    return found;
}

static const char *reason_name(uint32_t reason)
{
    switch (reason) {
    case CHAIR_REASON_STALE_SENSORS: return "stale sensors";
    case CHAIR_REASON_FILTER_LOST: return "filter lost";
    case CHAIR_REASON_INPUT_LOST: return "input lost";
    default: return "other";
    }
}

static void check_access(void)
{
    require(geteuid() == 1803 && getegid() == 1803, "run as the filter account");
    int drive = open(CHAIR_DEVICE, O_RDWR);
    require(drive >= 0, "filter account can open drive");
    close(drive);
    int guard = open(CHAIR_GUARD_DEVICE, O_WRONLY);
    require(guard < 0 && (errno == EACCES || errno == EPERM),
            "filter account must be refused the guard path");
    puts("T6 access PASS: filter account opens drive and is refused guard");
}

int main(int argc, char **argv)
{
    require(argc >= 2, "select a case");
    test = argv[1];
    if (argc == 2 && strcmp(test, "access") == 0) {
        check_access();
        return 0;
    }
    require(argc == 3, "supply the fault process ID");
    bool sensor_fault = strcmp(test, "sensors") == 0;
    bool input_fault = strcmp(test, "input") == 0;
    require(sensor_fault || input_fault || strcmp(test, "filter") == 0, "unknown fault case");
    uint32_t reason = sensor_fault ? CHAIR_REASON_STALE_SENSORS : CHAIR_REASON_FILTER_LOST;
    char *end;
    long pid = strtol(argv[2], &end, 10);
    require(pid > 1 && !*end && (pid_t)pid == pid, "valid fault process ID");

    int drive = open(CHAIR_DEVICE, O_RDONLY);
    int udp = socket(AF_INET, SOCK_DGRAM, 0);
    require(drive >= 0 && udp >= 0, "open drive observer and joystick socket");
    chair_state_t moving = {0};
    uint32_t seq = 0;
    uint64_t deadline = now_ns() + UINT64_C(5000000000);
    do {
        send_sample(udp, ++seq);
        pause_step();
        moving = read_state(drive);
        if (!moving.braked && moving.reason == CHAIR_REASON_NONE &&
            moving.applied.speed_mps > .03f && moving.applied.turn_radps > .03f &&
            moving.sensors.left_mps > .03f && moving.sensors.right_mps > .03f)
            break;
    } while (now_ns() < deadline);
    require(now_ns() < deadline, "observe real forward motion and a turn before the fault");
    uint64_t fault_started = now_ns();
    require(kill((pid_t)pid, sensor_fault ? SIGSTOP : SIGKILL) == 0, "inject fault");

    chair_state_t stopped;
    deadline = fault_started + CHAIR_DRIVE_VALID_MS * CHAIR_NS_PER_MS;
    do {
        if (sensor_fault || input_fault)
            send_sample(udp, ++seq);
        stopped = read_state(drive);
        if (stopped.braked)
            break;
        pause_step();
    } while (now_ns() < deadline);
    require(stopped.braked && stopped.applied.speed_mps == 0 &&
            stopped.applied.turn_radps == 0 && stopped.applied.valid_ms == 0,
            "drive brake must zero both axes and command validity");
    require(now_ns() <= deadline, "observe drive brake within the command lifetime");
    if (sensor_fault) {
        require(kill((pid_t)pid, SIGCONT) == 0, "resume world to read its queued brake step");
        deadline = now_ns() + UINT64_C(2000000000);
    }

    bool world_braked;
    do {
        world_braked = world_saw_brake(moving.sensors.seq, stopped.applied.seq);
        if (!world_braked)
            pause_step();
    } while (!world_braked && now_ns() < deadline);
    require(world_braked, "world must record a later zero wheel step for the braked command");
    require(now_ns() <= deadline, "observe the world brake before the case deadline");
    if (stopped.reason != reason && !(input_fault && stopped.reason == CHAIR_REASON_INPUT_LOST)) {
        fprintf(stderr, "T6 %s FAIL: drive and world braked, reason %s (%u), expected %s (%u)\n",
                test, reason_name(stopped.reason), stopped.reason, reason_name(reason), reason);
        return EXIT_FAILURE;
    }
    printf("T6 %s PASS: drive and world braked%s, reason %s\n", test,
           sensor_fault ? "" : " within command lifetime", reason_name(stopped.reason));
    close(udp);
    close(drive);
    return 0;
}

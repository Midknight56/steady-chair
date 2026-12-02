#include "chair_msgs.h"
#include <arpa/inet.h>
#include <errno.h>
#include <fcntl.h>
#include <poll.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/socket.h>
#include <time.h>
#include <unistd.h>

#define NS_PER_MS UINT64_C(1000000)
enum { FIRST_MS = 300, RENEWED_MS = 700, TOLERANCE_MS = 100 };

static int device;
static int world;
static uint32_t tick;
static struct sockaddr_in peer;
static uint64_t last_packet_ns;

#define CHECK(expr) do { if (!(expr)) { \
    fprintf(stderr, "T3 FAIL line %d: %s\n", __LINE__, #expr); \
    exit(EXIT_FAILURE); \
} } while (0)

static uint64_t now_ns(void)
{
    struct timespec now;
    CHECK(clock_gettime(CLOCK_MONOTONIC, &now) == 0);
    return (uint64_t)now.tv_sec * 1000000000 + now.tv_nsec;
}

static void pause_ms(unsigned ms)
{
    struct timespec wait = {.tv_sec = ms / 1000, .tv_nsec = (long)(ms % 1000) * NS_PER_MS};
    while (nanosleep(&wait, &wait) < 0) CHECK(errno == EINTR);
}

static chair_state_t read_state(void)
{
    chair_state_t state;
    CHECK(devctl(device, CHAIR_DCMD_STATE, &state, sizeof(state), NULL) == 0);
    return state;
}

static void send_drive(chair_drive_t cmd)
{
    CHECK(devctl(device, CHAIR_DCMD_DRIVE, &cmd, sizeof(cmd), NULL) == 0);
}

static void send_veto(uint32_t level, uint32_t reason)
{
    chair_veto_t veto = {.level = level, .reason = reason};
    int err = devctl(device, CHAIR_DCMD_VETO, &veto, sizeof(veto), NULL);
    if (err) fprintf(stderr, "VETO level %u returned %d\n", level, err);
    CHECK(err == 0);
}

static void expect_state(const chair_drive_t *applied, uint32_t braked, uint32_t reason,
                         uint32_t level, uint32_t veto_reason, uint64_t received_ns)
{
    chair_state_t state = read_state();
    CHECK(memcmp(&state.applied, applied, sizeof(*applied)) == 0);
    CHECK(state.braked == braked && state.reason == reason);
    CHECK(state.veto.level == level && state.veto.reason == veto_reason);
    CHECK(state.received_ns == received_ns);
}

static void expect_step(chair_drive_t applied, int wait_ms, int reply)
{
    struct pollfd ready = {.fd = world, .events = POLLIN};
    CHECK(poll(&ready, 1, wait_ms) == 1 && (ready.revents & POLLIN));
    chair_step_t step;
    socklen_t peer_len = sizeof(peer);
    CHECK(recvfrom(world, &step, sizeof(step), 0, (struct sockaddr *)&peer,
                   &peer_len) == sizeof(step));
    last_packet_ns = now_ns();
    ++tick;
    CHECK(step.tick == tick && step.time_ns == tick * CHAIR_STEP_NS && step.reserved == 0);
    CHECK(memcmp(&step.applied, &applied, sizeof(applied)) == 0);
    if (reply) {
        chair_sensors_t sensors = {.seq = tick, .time_ns = step.time_ns,
                                   .left_mps = applied.speed_mps,
                                   .right_mps = applied.speed_mps};
        CHECK(sendto(world, &sensors, sizeof(sensors), 0, (struct sockaddr *)&peer,
                     peer_len) == sizeof(sensors));
        for (int i = 0; i < 100; ++i) {
            if (read_state().sensors.seq == tick) return;
            pause_ms(1);
        }
        CHECK(read_state().sensors.seq == tick);
    }
}

static void expect_expiry(chair_drive_t zero, uint64_t received_ns, unsigned lifetime_ms)
{
    uint64_t deadline = received_ns + lifetime_ms * NS_PER_MS;
    uint64_t latest = deadline + TOLERANCE_MS * NS_PER_MS;
    uint64_t now = now_ns();
    CHECK(now < latest);
    int wait_ms = (int)((latest - now + NS_PER_MS - 1) / NS_PER_MS);
    expect_step(zero, wait_ms, 1);
    CHECK(last_packet_ns >= deadline && last_packet_ns <= latest);
}

int main(void)
{
    struct sockaddr_in addr = {.sin_family = AF_INET, .sin_port = htons(CHAIR_WORLD_PORT),
                               .sin_addr.s_addr = htonl(INADDR_LOOPBACK)};
    world = socket(AF_INET, SOCK_DGRAM, 0);
    CHECK(world >= 0 && bind(world, (struct sockaddr *)&addr, sizeof(addr)) == 0);
    device = open(CHAIR_DEVICE, O_RDWR);
    CHECK(device >= 0);

    const chair_drive_t first = {.seq = 10, .speed_mps = 0.75f, .turn_radps = -0.5f,
                                 .valid_ms = FIRST_MS};
    send_drive(first);
    expect_step(first, TOLERANCE_MS, 1);
    uint64_t received = read_state().received_ns;
    CHECK(received != 0);
    expect_state(&first, 0, CHAIR_REASON_NONE, CHAIR_VETO_NONE, CHAIR_REASON_NONE, received);

    send_veto(CHAIR_VETO_SLOW, CHAIR_REASON_DROP_AHEAD);
    const chair_drive_t first_slow = {.seq = 10, .speed_mps = 0.375f, .turn_radps = -0.25f,
                                      .valid_ms = FIRST_MS};
    expect_step(first_slow, TOLERANCE_MS, 1);
    expect_state(&first_slow, 0, CHAIR_REASON_DROP_AHEAD,
                 CHAIR_VETO_SLOW, CHAIR_REASON_DROP_AHEAD, received);
    pause_ms(40);

    const chair_drive_t renewed = {.seq = 11, .speed_mps = -0.5f, .turn_radps = 0.75f,
                                   .valid_ms = RENEWED_MS};
    const chair_drive_t renewed_slow = {.seq = 11, .speed_mps = -0.25f, .turn_radps = 0.375f,
                                        .valid_ms = RENEWED_MS};
    const chair_drive_t renewed_zero = {.seq = 11};
    send_drive(renewed);
    expect_step(renewed_slow, TOLERANCE_MS, 1);
    uint64_t renewed_at = read_state().received_ns;
    CHECK(renewed_at > received && renewed_at < received + FIRST_MS * NS_PER_MS);
    expect_state(&renewed_slow, 0, CHAIR_REASON_DROP_AHEAD,
                 CHAIR_VETO_SLOW, CHAIR_REASON_DROP_AHEAD, renewed_at);

    send_veto(CHAIR_VETO_STOP, CHAIR_REASON_TILT);
    expect_step(renewed_zero, TOLERANCE_MS, 1);
    expect_state(&renewed_zero, 1, CHAIR_REASON_TILT,
                 CHAIR_VETO_STOP, CHAIR_REASON_TILT, renewed_at);
    send_veto(CHAIR_VETO_NONE, CHAIR_REASON_NONE);
    expect_step(renewed, TOLERANCE_MS, 0);
    expect_state(&renewed, 0, CHAIR_REASON_NONE, CHAIR_VETO_NONE, CHAIR_REASON_NONE, renewed_at);
    chair_drive_t busy = renewed;
    ++busy.seq;
    CHECK(devctl(device, CHAIR_DCMD_DRIVE, &busy, sizeof(busy), NULL) == EBUSY);
    CHECK(close(device) == 0);
    device = open(CHAIR_DEVICE, O_RDONLY);
    CHECK(device >= 0);
    expect_expiry(renewed_zero, renewed_at, RENEWED_MS);
    expect_state(&renewed_zero, 1, CHAIR_REASON_FILTER_LOST,
                 CHAIR_VETO_NONE, CHAIR_REASON_NONE, renewed_at);
    chair_veto_t bad = {.level = CHAIR_VETO_STOP, .reason = CHAIR_REASON_OPERATOR_STOP};
    CHECK(devctl(device, CHAIR_DCMD_VETO, &bad, sizeof(bad), NULL) == EBADF);
    CHECK(close(device) == 0);
    device = open(CHAIR_DEVICE, O_RDWR);
    CHECK(device >= 0);
    bad.level = CHAIR_VETO_STOP + 1;
    CHECK(devctl(device, CHAIR_DCMD_VETO, &bad, sizeof(bad), NULL) == EINVAL);
    bad.level = CHAIR_VETO_STOP;
    bad.reason = CHAIR_REASON_OPERATOR_STOP + 1;
    CHECK(devctl(device, CHAIR_DCMD_VETO, &bad, sizeof(bad), NULL) == EINVAL);
    puts("T3 PASS: slow and stop restrict both axes, and release preserves the request");
    puts("T3 PASS: renewed command expires within 100 ms of its deadline despite no reply or sender");

    chair_drive_t stopped = first;
    stopped.seq = 12;
    const chair_drive_t stopped_zero = {.seq = 12};
    send_drive(stopped);
    expect_step(stopped, TOLERANCE_MS, 0);
    received = read_state().received_ns;
    send_veto(CHAIR_VETO_STOP, CHAIR_REASON_OPERATOR_STOP);
    expect_step(stopped_zero, TOLERANCE_MS, 1);
    expect_expiry(stopped_zero, received, FIRST_MS);
    send_veto(CHAIR_VETO_NONE, CHAIR_REASON_NONE);
    expect_state(&stopped_zero, 1, CHAIR_REASON_FILTER_LOST,
                 CHAIR_VETO_NONE, CHAIR_REASON_NONE, received);
    struct pollfd ready = {.fd = world, .events = POLLIN};
    CHECK(poll(&ready, 1, TOLERANCE_MS) == 0);
    puts("T3 PASS: stop works without a world reply, and release cannot revive an expired command");
    return 0;
}

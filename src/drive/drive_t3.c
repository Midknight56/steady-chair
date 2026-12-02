#include "chair_msgs.h"
#include "guard_device.h"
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
enum { GUARD_TEST_MS = 100, GUARD_RENEW_MS = 20 };

static int device;
static int guard;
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
    int err = devctl(guard, CHAIR_DCMD_VETO, &veto, sizeof(veto), NULL);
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

static void renew_until_drive_expiry(uint64_t received, unsigned life,
                                     uint32_t level, uint32_t reason)
{
    /* Leave the drive expiry to its timer while keeping the guard current. */
    uint64_t cutoff = received + (life - 35) * NS_PER_MS;
    while (now_ns() < cutoff) {
        send_veto(level, reason);
        pause_ms(GUARD_RENEW_MS);
    }
}

static void test_guard_loss(void)
{
    const chair_drive_t moving = {.seq = 13, .speed_mps = 0.75f, .turn_radps = -0.5f,
                                  .valid_ms = RENEWED_MS};
    const chair_drive_t zero = {.seq = 13};
    send_drive(moving);
    expect_step(moving, TOLERANCE_MS, 1);
    uint64_t received = read_state().received_ns;
    send_veto(CHAIR_VETO_NONE, CHAIR_REASON_NONE);
    pause_ms(60);
    uint64_t renewal = now_ns();
    send_veto(CHAIR_VETO_NONE, CHAIR_REASON_NONE);
    expect_expiry(zero, renewal, GUARD_TEST_MS);
    expect_state(&zero, 1, CHAIR_REASON_STALE_SENSORS,
                 CHAIR_VETO_STOP, CHAIR_REASON_STALE_SENSORS, received);
    renewal = now_ns();
    send_veto(CHAIR_VETO_NONE, CHAIR_REASON_NONE);
    expect_step(moving, TOLERANCE_MS, 1);
    expect_state(&moving, 0, CHAIR_REASON_NONE, CHAIR_VETO_NONE, CHAIR_REASON_NONE, received);
    puts("T3 PASS: guard renewal extends its deadline, silence brakes, and a fresh veto restores motion");

    int duplicate = dup(guard);
    CHECK(duplicate >= 0 && close(guard) == 0);
    guard = duplicate;
    CHECK(open(CHAIR_GUARD_DEVICE, O_WRONLY) == -1 && errno == EBUSY);
    expect_state(&moving, 0, CHAIR_REASON_NONE, CHAIR_VETO_NONE, CHAIR_REASON_NONE, received);
    CHECK(close(guard) == 0);
    expect_step(zero, TOLERANCE_MS, 1);
    CHECK(last_packet_ns < renewal + GUARD_TEST_MS * NS_PER_MS);
    expect_state(&zero, 1, CHAIR_REASON_STALE_SENSORS,
                 CHAIR_VETO_STOP, CHAIR_REASON_STALE_SENSORS, received);

    guard = open(CHAIR_GUARD_DEVICE, O_WRONLY);
    CHECK(guard >= 0);
    expect_state(&zero, 1, CHAIR_REASON_STALE_SENSORS,
                 CHAIR_VETO_STOP, CHAIR_REASON_STALE_SENSORS, received);
    send_veto(CHAIR_VETO_NONE, CHAIR_REASON_NONE);
    expect_step(moving, TOLERANCE_MS, 1);
    expect_state(&moving, 0, CHAIR_REASON_NONE, CHAIR_VETO_NONE, CHAIR_REASON_NONE, received);
    puts("T3 PASS: final guard close brakes and reopening needs a fresh veto");
}

static void s0_guard(void)
{
    for (int retry = 0; retry < 1000; ++retry) {
        guard = open(CHAIR_GUARD_DEVICE, O_WRONLY);
        if (guard >= 0) break;
        CHECK(errno == ENOENT);
        pause_ms(10);
    }
    CHECK(guard >= 0);
    send_veto(CHAIR_VETO_NONE, CHAIR_REASON_NONE);
    puts("guard ready");
    fflush(stdout);
    for (;;) {
        pause_ms(GUARD_RENEW_MS);
        send_veto(CHAIR_VETO_NONE, CHAIR_REASON_NONE);
    }
}

int main(int argc, char **argv)
{
    if (argc == 2 && strcmp(argv[1], "s0-guard") == 0) s0_guard();
    CHECK(argc == 1);
    struct sockaddr_in addr = {.sin_family = AF_INET, .sin_port = htons(CHAIR_WORLD_PORT),
                               .sin_addr.s_addr = htonl(INADDR_LOOPBACK)};
    world = socket(AF_INET, SOCK_DGRAM, 0);
    CHECK(world >= 0 && bind(world, (struct sockaddr *)&addr, sizeof(addr)) == 0);
    device = open(CHAIR_DEVICE, O_RDWR);
    CHECK(device >= 0);

    const chair_drive_t first = {.seq = 10, .speed_mps = 0.75f, .turn_radps = -0.5f,
                                 .valid_ms = FIRST_MS};
    const chair_drive_t idle = {0};
    expect_state(&idle, 1, CHAIR_REASON_STALE_SENSORS,
                 CHAIR_VETO_STOP, CHAIR_REASON_STALE_SENSORS, 0);
    chair_drive_t before_guard = first;
    before_guard.seq = 9;
    const chair_drive_t before_guard_zero = {.seq = 9};
    send_drive(before_guard);
    expect_step(before_guard_zero, TOLERANCE_MS, 1);
    uint64_t before_guard_received = read_state().received_ns;
    guard = open(CHAIR_GUARD_DEVICE, O_RDWR);
    CHECK(guard >= 0);
    CHECK(open(CHAIR_GUARD_DEVICE, O_WRONLY) == -1 && errno == EBUSY);
    chair_drive_t misplaced = first;
    CHECK(devctl(guard, CHAIR_DCMD_DRIVE, &misplaced, sizeof(misplaced), NULL) == EPERM);
    expect_state(&before_guard_zero, 1, CHAIR_REASON_STALE_SENSORS,
                 CHAIR_VETO_STOP, CHAIR_REASON_STALE_SENSORS, before_guard_received);
    send_veto(CHAIR_VETO_NONE, CHAIR_REASON_NONE);
    expect_step(before_guard, TOLERANCE_MS, 1);
    puts("T3 PASS: startup blocks motion until the first guard veto");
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
    chair_veto_t clear = {.level = CHAIR_VETO_NONE, .reason = CHAIR_REASON_NONE};
    int clear_status = devctl(device, CHAIR_DCMD_VETO, &clear, sizeof(clear), NULL);
    chair_state_t after_clear = read_state();
    if (clear_status != EPERM || !after_clear.braked)
        fprintf(stderr, "Drive veto returned %d (expected EPERM %d), braked=%u (expected 1)\n",
                clear_status, EPERM, after_clear.braked);
    CHECK(clear_status == EPERM && after_clear.braked);
    expect_state(&renewed_zero, 1, CHAIR_REASON_TILT,
                 CHAIR_VETO_STOP, CHAIR_REASON_TILT, renewed_at);
    puts("T3 PASS: guard has one open, and each device refuses the other device's command");
    send_veto(CHAIR_VETO_NONE, CHAIR_REASON_NONE);
    expect_step(renewed, TOLERANCE_MS, 0);
    expect_state(&renewed, 0, CHAIR_REASON_NONE, CHAIR_VETO_NONE, CHAIR_REASON_NONE, renewed_at);
    chair_drive_t busy = renewed;
    ++busy.seq;
    CHECK(devctl(device, CHAIR_DCMD_DRIVE, &busy, sizeof(busy), NULL) == EBUSY);
    CHECK(close(device) == 0);
    device = open(CHAIR_DEVICE, O_RDONLY);
    CHECK(device >= 0);
    CHECK(devctl(device, CHAIR_DCMD_DRIVE, &busy, sizeof(busy), NULL) == EBADF);
    renew_until_drive_expiry(renewed_at, RENEWED_MS, CHAIR_VETO_NONE, CHAIR_REASON_NONE);
    expect_expiry(renewed_zero, renewed_at, RENEWED_MS);
    expect_state(&renewed_zero, 1, CHAIR_REASON_FILTER_LOST,
                 CHAIR_VETO_NONE, CHAIR_REASON_NONE, renewed_at);
    CHECK(close(guard) == 0);
    guard = open(CHAIR_GUARD_DEVICE, O_RDONLY);
    CHECK(guard >= 0);
    chair_veto_t bad = {.level = CHAIR_VETO_STOP, .reason = CHAIR_REASON_OPERATOR_STOP};
    CHECK(devctl(guard, CHAIR_DCMD_VETO, &bad, sizeof(bad), NULL) == EBADF);
    CHECK(close(guard) == 0);
    guard = open(CHAIR_GUARD_DEVICE, O_RDWR);
    CHECK(guard >= 0);
    CHECK(close(device) == 0);
    device = open(CHAIR_DEVICE, O_RDWR);
    CHECK(device >= 0);
    bad.level = CHAIR_VETO_STOP + 1;
    CHECK(devctl(guard, CHAIR_DCMD_VETO, &bad, sizeof(bad), NULL) == EINVAL);
    bad.level = CHAIR_VETO_STOP;
    bad.reason = CHAIR_REASON_OPERATOR_STOP + 1;
    CHECK(devctl(guard, CHAIR_DCMD_VETO, &bad, sizeof(bad), NULL) == EINVAL);
    send_veto(CHAIR_VETO_NONE, CHAIR_REASON_NONE);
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
    renew_until_drive_expiry(received, FIRST_MS, CHAIR_VETO_STOP, CHAIR_REASON_OPERATOR_STOP);
    expect_expiry(stopped_zero, received, FIRST_MS);
    send_veto(CHAIR_VETO_NONE, CHAIR_REASON_NONE);
    expect_state(&stopped_zero, 1, CHAIR_REASON_FILTER_LOST,
                 CHAIR_VETO_NONE, CHAIR_REASON_NONE, received);
    struct pollfd ready = {.fd = world, .events = POLLIN};
    CHECK(poll(&ready, 1, TOLERANCE_MS) == 0);
    puts("T3 PASS: stop works without a world reply, and release cannot revive an expired command");
    send_veto(CHAIR_VETO_NONE, CHAIR_REASON_NONE);
    test_guard_loss();
    return 0;
}

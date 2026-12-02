#include <arpa/inet.h>
#include <errno.h>
#include <fcntl.h>
#include <inttypes.h>
#include <limits.h>
#include <pthread.h>
#include <sched.h>
#include <signal.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <sys/neutrino.h>
#include <sys/socket.h>
#include <time.h>
#include <unistd.h>

enum { NS_PER_SECOND = 1000000000, LATE_NS = 1000000, DRAIN_LIMIT = 256 };
enum { TICK_PULSE = _PULSE_CODE_MINAVAIL };

struct inputs {
    unsigned char *seen;
    int unique;
    int duplicates;
    int invalid;
    int sequence;
    int x;
    int y;
};

static void fail(const char *operation)
{
    perror(operation);
    exit(EXIT_FAILURE);
}

static long number(const char *text, long minimum, long maximum)
{
    char *end;
    errno = 0;
    long value = strtol(text, &end, 10);
    if (errno || end == text || *end || value < minimum || value > maximum) {
        fprintf(stderr, "invalid argument: %s\n", text);
        exit(EXIT_FAILURE);
    }
    return value;
}

static int64_t now_ns(void)
{
    struct timespec now;
    if (clock_gettime(CLOCK_MONOTONIC, &now) == -1)
        fail("read probe clock");
    return (int64_t)now.tv_sec * NS_PER_SECOND + now.tv_nsec;
}

static struct timespec to_timespec(int64_t ns)
{
    return (struct timespec){ns / NS_PER_SECOND, ns % NS_PER_SECOND};
}

static void read_input(struct inputs *inputs, char *packet, ssize_t length,
                       int cycles)
{
    int sequence, x, y;
    char extra;
    if (length >= 63) {
        ++inputs->invalid;
        return;
    }
    packet[length] = '\0';
    if (sscanf(packet, "J %d %d %d %c", &sequence, &x, &y, &extra) != 3 ||
        sequence < 1 || sequence > cycles ||
        x < -1000 || x > 1000 || y < -1000 || y > 1000) {
        ++inputs->invalid;
        return;
    }
    if (inputs->seen[sequence]) {
        ++inputs->duplicates;
        return;
    }
    inputs->seen[sequence] = 1;
    ++inputs->unique;
    if (sequence > inputs->sequence) {
        inputs->sequence = sequence;
        inputs->x = x;
        inputs->y = y;
    }
}

static int open_input(int port)
{
    int fd = socket(AF_INET, SOCK_DGRAM, 0);
    if (fd == -1)
        fail("open probe socket");
    struct sockaddr_in local = {
        .sin_family = AF_INET,
        .sin_port = htons((uint16_t)port),
        .sin_addr.s_addr = htonl(INADDR_ANY),
    };
    if (bind(fd, (struct sockaddr *)&local, sizeof(local)) == -1)
        fail("bind probe socket");
    return fd;
}

static void wait_for_host(int fd, struct inputs *inputs, int cycles)
{
    struct sockaddr_in peer;
    while (inputs->unique == 0) {
        char packet[64];
        socklen_t peer_size = sizeof(peer);
        ssize_t length = recvfrom(fd, packet, sizeof(packet) - 1, 0,
                                  (struct sockaddr *)&peer, &peer_size);
        if (length == -1)
            fail("receive first probe packet");
        read_input(inputs, packet, length, cycles);
    }
    if (connect(fd, (struct sockaddr *)&peer, sizeof(peer)) == -1)
        fail("set probe peer");
    if (fcntl(fd, F_SETFL, O_NONBLOCK) == -1)
        fail("set nonblocking probe socket");
}

static int drain_input(int fd, struct inputs *inputs, int cycles)
{
    for (int count = 0; count < DRAIN_LIMIT; ++count) {
        char packet[64];
        ssize_t length = recv(fd, packet, sizeof(packet) - 1, 0);
        if (length == -1) {
            if (errno == EAGAIN || errno == EWOULDBLOCK)
                return 0;
            fail("receive probe packet");
        }
        read_input(inputs, packet, length, cycles);
    }
    return 1;
}

static int priority_for_run(int requested, int *policy)
{
    struct sched_param params = {.sched_priority = requested};
    if (requested) {
        errno = pthread_setschedparam(pthread_self(), SCHED_FIFO, &params);
        if (errno)
            fail("set probe priority");
    }
    errno = pthread_getschedparam(pthread_self(), policy, &params);
    if (errno)
        fail("read probe priority");
    if (requested && (*policy != SCHED_FIFO || params.sched_priority != requested)) {
        fputs("requested probe priority differs from active priority\n", stderr);
        exit(EXIT_FAILURE);
    }
    return params.sched_priority;
}

int main(int argc, char **argv)
{
    if (argc != 5) {
        fprintf(stderr, "usage: %s port rate cycles priority\n", argv[0]);
        return EXIT_FAILURE;
    }
    int port = (int)number(argv[1], 1, 65535);
    int rate = (int)number(argv[2], 100, 200);
    if (rate != 100 && rate != 200) {
        fputs("rate must be 100 or 200\n", stderr);
        return EXIT_FAILURE;
    }
    int cycles = (int)number(argv[3], 1, INT_MAX - 1);
    int requested = (int)number(argv[4], 0, 255);
    int policy;
    int priority = priority_for_run(requested, &policy);
    int fd = open_input(port);
    struct inputs inputs = {.seen = calloc((size_t)cycles + 1, 1)};
    if (!inputs.seen)
        fail("allocate probe input map");

    int channel = ChannelCreate(_NTO_CHF_PRIVATE | _NTO_CHF_FIXED_PRIORITY);
    if (channel == -1)
        fail("open probe channel");
    int connection = ConnectAttach(0, 0, channel, _NTO_SIDE_CHANNEL, 0);
    if (connection == -1)
        fail("attach probe channel");
    struct sigevent event;
    SIGEV_PULSE_INIT(&event, connection, priority, TICK_PULSE, 0);
    timer_t timer;
    if (timer_create(CLOCK_MONOTONIC, &event, &timer) == -1)
        fail("create periodic probe timer");

    const char *policy_name =
        policy == SCHED_FIFO ? "FIFO" : policy == SCHED_RR ? "RR" : "OTHER";
    alarm((unsigned)(cycles / rate + 20));
    printf("ready rate=%d cycles=%d priority=%d policy=%s\n",
           rate, cycles, priority, policy_name);
    fflush(stdout);
    wait_for_host(fd, &inputs, cycles);
    int64_t period = NS_PER_SECOND / rate;
    int64_t origin = now_ns();
    int64_t deadline = origin + period;
    struct itimerspec schedule = {
        .it_value = to_timespec(deadline),
        .it_interval = to_timespec(period),
    };
    if (timer_settime(timer, TIMER_ABSTIME, &schedule, NULL) == -1)
        fail("arm periodic probe timer");

    int late = 0, late_period = 0, sent = 0, drain_limits = 0;
    int64_t started = 0;
    for (int cycle = 1; cycle <= cycles; ++cycle, deadline += period) {
        struct _pulse pulse;
        do {
            if (MsgReceivePulse(channel, &pulse, sizeof(pulse), NULL) == -1)
                fail("wait for probe pulse");
        } while (pulse.code != TICK_PULSE);
        started = now_ns();
        late += started - deadline > LATE_NS;
        late_period += started - deadline >= period;
        drain_limits += drain_input(fd, &inputs, cycles);
        char reply[128];
        int length = snprintf(reply, sizeof(reply), "R %d %" PRId64 " %d %d",
                              cycle, started, inputs.sequence, inputs.x - inputs.y);
        sent += send(fd, reply, (size_t)length, 0) == length;
    }
    timer_delete(timer);
    printf("guest_cycles=%d late_cycles=%d cycles_late_by_a_period=%d "
           "loop_elapsed_ns=%" PRId64 " guest_unique_inputs=%d "
           "guest_missing_inputs=%d guest_duplicate_inputs=%d "
           "guest_invalid_inputs=%d drain_limits=%d guest_sent_replies=%d "
           "guest_send_errors=%d\n",
           cycles, late, late_period, started - origin, inputs.unique,
           cycles - inputs.unique, inputs.duplicates, inputs.invalid,
           drain_limits, sent, cycles - sent);
    close(fd);
    free(inputs.seen);
    return EXIT_SUCCESS;
}

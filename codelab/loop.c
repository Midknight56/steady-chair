#include <errno.h>
#include <signal.h>
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/neutrino.h>
#include <sys/wait.h>
#include <time.h>
#include <unistd.h>

#define NS_PER_SEC UINT64_C(1000000000)
#define PERIOD_NS UINT64_C(100000000)
#define COMMAND_LIFE_NS (4 * PERIOD_NS)

enum {
    TICK_PULSE = _PULSE_CODE_MINAVAIL,
    STOP_REQUEST = 1,
    FRESH_TICKS = 4,
    TICK_LIMIT = 30,
};

static _Noreturn void fail(const char *operation)
{
    perror(operation);
    exit(EXIT_FAILURE);
}

static uint64_t now_ns(void)
{
    struct timespec now;
    if (clock_gettime(CLOCK_MONOTONIC, &now) == -1)
        fail("Read monotonic clock");
    return (uint64_t)now.tv_sec * NS_PER_SEC + now.tv_nsec;
}

static int command(int filtered, bool vetoed, uint64_t deadline, uint64_t now)
{
    return vetoed || now >= deadline ? 0 : filtered;
}

static pid_t start_guard(int channel)
{
    pid_t loop_pid = getpid();
    pid_t guard = fork();
    if (guard == -1)
        fail("Start guard");
    if (guard != 0)
        return guard;

    int link = ConnectAttach(0, loop_pid, channel, _NTO_SIDE_CHANNEL, 0);
    if (link == -1)
        fail("Connect guard");
    int request = STOP_REQUEST;
    if (MsgSend(link, &request, sizeof(request), NULL, 0) == -1)
        fail("Send veto");
    _exit(EXIT_SUCCESS);
}

static bool run_loop(int channel, bool guard_run)
{
    unsigned ticks = 0;
    int filtered = 0;
    uint64_t deadline = 0;
    bool vetoed = false;
    pid_t guard = 0;

    while (ticks < TICK_LIMIT) {
        union {
            struct _pulse pulse;
            int request;
        } message;
        struct _msg_info info;
        rcvid_t sender = MsgReceive(channel, &message, sizeof(message), &info);
        if (sender == -1) {
            if (errno == EINTR)
                continue;
            fail("Receive pulse or message");
        }

        if (sender != 0) {
            if (guard == 0 || info.pid != guard || info.srcmsglen != sizeof(message.request) ||
                message.request != STOP_REQUEST || vetoed) {
                MsgError(sender, EINVAL);
                continue;
            }
            vetoed = true;
            printf("Applied command: %d (guard veto)\n",
                   command(filtered, vetoed, deadline, now_ns()));
            if (MsgReply(sender, 0, NULL, 0) == -1)
                fail("Reply to guard");
            continue;
        }

        if (message.pulse.code != TICK_PULSE)
            continue;

        ++ticks;
        uint64_t now = now_ns();
        bool fresh = guard_run || ticks <= FRESH_TICKS;
        int input = ticks % 2 ? 80 : 120;
        if (fresh) {
            filtered = ticks == 1 ? input : filtered + (input - filtered) / 4;
            deadline = now + COMMAND_LIFE_NS;
        }
        int applied = command(filtered, vetoed, deadline, now);

        if (ticks <= 2)
            printf("Tick %u: input %d, applied command %d\n", ticks, input, applied);
        if (guard_run && ticks == 2)
            guard = start_guard(channel);

        if (vetoed) {
            int status;
            if (waitpid(guard, &status, 0) == -1)
                fail("Wait for guard");
            printf("Applied command at the next tick: %d\n", applied);
            return applied == 0 && WIFEXITED(status) && WEXITSTATUS(status) == 0;
        }
        if (!fresh && ticks == FRESH_TICKS + 1)
            puts("Fresh input paused.");
        if (!fresh && applied == 0) {
            printf("Applied command: %d (stale input)\n", applied);
            return true;
        }
    }
    return false;
}

int main(int argc, char **argv)
{
    if (argc != 2 || (strcmp(argv[1], "veto") != 0 && strcmp(argv[1], "stale") != 0)) {
        fprintf(stderr, "Usage: %s veto|stale\n", argv[0]);
        return EXIT_FAILURE;
    }

    int channel = ChannelCreate(0);
    if (channel == -1)
        fail("Create channel");
    int link = ConnectAttach(0, 0, channel, _NTO_SIDE_CHANNEL, 0);
    if (link == -1)
        fail("Connect timer");

    struct sigevent event;
    SIGEV_PULSE_INIT(&event, link, SIGEV_PULSE_PRIO_INHERIT, TICK_PULSE, 0);
    timer_t timer;
    if (timer_create(CLOCK_MONOTONIC, &event, &timer) == -1)
        fail("Create pulse timer");
    const struct itimerspec period = {
        .it_value = {.tv_nsec = PERIOD_NS},
        .it_interval = {.tv_nsec = PERIOD_NS},
    };
    if (timer_settime(timer, 0, &period, NULL) == -1)
        fail("Start pulse timer");

    bool demonstrated = run_loop(channel, strcmp(argv[1], "veto") == 0);
    timer_delete(timer);
    ConnectDetach(link);
    ChannelDestroy(channel);
    if (!demonstrated)
        fprintf(stderr, "The lab did not reach the expected stop.\n");
    return demonstrated ? EXIT_SUCCESS : EXIT_FAILURE;
}

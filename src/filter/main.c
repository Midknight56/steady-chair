#include "loop.h"
#include "chair_wait.h"
#ifdef CHAIR_FILTER_T5_INLINE_GUARD
#include "../guard/guard.h"
#endif

#include <errno.h>
#include <fcntl.h>
#include <pthread.h>
#include <signal.h>
#include <stdio.h>
#include <string.h>
#include <sys/dispatch.h>
#include <sys/neutrino.h>
#include <time.h>
#include <unistd.h>

static volatile sig_atomic_t stopping;
static volatile sig_atomic_t reload_pending;

static void stop(int signal_number)
{
    (void)signal_number;
    stopping = 1;
}

static void request_reload(int signal_number)
{
    (void)signal_number;
    reload_pending = 1;
}

static void load_settings(chair_loop_t *loop, const char *path, const char *when)
{
    chair_filter_settings_t settings;
    int err = chair_settings_read(path, &settings);
    if (!err)
        err = chair_loop_apply_settings(loop, &settings);
    if (err)
        fprintf(stderr, "filter settings rejected %s: %s\n", when,
                err == EINVAL ? "invalid settings" :
                err == EACCES ? "unapproved file" : strerror(err));
    else
        fprintf(stderr, "filter settings applied %s\n", when);
}

static uint64_t now_ns(void)
{
    struct timespec now;
    clock_gettime(CLOCK_MONOTONIC, &now);
    return (uint64_t)now.tv_sec * CHAIR_NS_PER_SEC + now.tv_nsec;
}

#ifdef CHAIR_FILTER_T5_INLINE_GUARD
static int inline_guard_fd;

static int poll_inline_guard(int state_fd)
{
    static chair_guard_t guard;
    chair_state_t state = {0};
    int err = devctl(state_fd, CHAIR_DCMD_STATE, &state, sizeof(state), NULL);
    chair_veto_t veto = chair_guard_evaluate(&guard, err ? NULL : &state, now_ns());
    return devctl(inline_guard_fd, CHAIR_DCMD_VETO, &veto, sizeof(veto), NULL);
}
#endif

static int send_drive(int fd, chair_drive_t *wanted)
{
    const uint64_t allowance = CHAIR_DRIVE_VALID_MS * CHAIR_NS_PER_MS;
    if (TimerTimeout(CLOCK_MONOTONIC, _NTO_TIMEOUT_SEND | _NTO_TIMEOUT_REPLY,
                     NULL, &allowance, NULL) < 0)
        return errno;
    return devctl(fd, CHAIR_DCMD_DRIVE, wanted, sizeof(*wanted), NULL);
}

static int submit_live(int fd, chair_drive_t *wanted, const sigset_t *reload_signal)
{
    if (!reload_signal)
        return send_drive(fd, wanted);
    /* A reload must not interrupt a drive command with an unknown result. */
    sigset_t previous;
    int err = pthread_sigmask(SIG_BLOCK, reload_signal, &previous);
    if (err)
        return err;
    err = send_drive(fd, wanted);
    int restore = pthread_sigmask(SIG_SETMASK, &previous, NULL);
    return restore ? restore : err;
}

static int submit_single(int fd, const chair_joy_t *joy, uint64_t now)
{
    if (!chair_joy_valid(joy) || joy->source != CHAIR_SOURCE_RECORDED || joy->capture_ns > now)
        return EINVAL;
    if (now - joy->capture_ns >= joy->valid_ms * CHAIR_NS_PER_MS)
        return ESTALE;
    chair_drive_t drive = {.seq = joy->seq, .speed_mps = joy->y, .turn_radps = joy->x,
                           .valid_ms = joy->valid_ms};
    return send_drive(fd, &drive);
}

static int serve(int chid, int fd, chair_loop_t *loop, int single, const char *settings_path)
{
    sigset_t reload_signal;
    sigemptyset(&reload_signal);
    sigaddset(&reload_signal, SIGHUP);
    while (!stopping) {
        if (reload_pending) {
            reload_pending = 0;
            load_settings(loop, settings_path, "on reload");
        }
        if (!single) {
            uint64_t now = now_ns();
            chair_drive_t drive;
#ifdef CHAIR_FILTER_T5_INLINE_GUARD
            bool guard_due = now >= loop->next_ns;
#endif
            int err = chair_loop_tick(loop, now, &drive);
            if (err != 0 && err != EAGAIN)
                return err;
#ifdef CHAIR_FILTER_T5_INLINE_GUARD
            if (guard_due) {
                int guard_error = poll_inline_guard(fd);
                if (guard_error)
                    return guard_error;
            }
#endif
            if (!err) {
                /* Account for time spent computing the command before submitting it. */
                now = now_ns();
                if (now >= loop->expires_ns || loop->expires_ns - now < CHAIR_NS_PER_MS)
                    continue;
                uint64_t remaining_ms = (loop->expires_ns - now) / CHAIR_NS_PER_MS;
                if (drive.valid_ms > remaining_ms)
                    drive.valid_ms = remaining_ms;
                err = submit_live(fd, &drive, settings_path ? &reload_signal : NULL);
                if (!err)
                    chair_loop_commit(loop, &drive);
                else if (err != EBUSY)
                    return err;
            }
            if (TimerTimeout(CLOCK_MONOTONIC, _NTO_TIMEOUT_RECEIVE | TIMER_ABSTIME,
                             NULL, &loop->next_ns, NULL) < 0)
                return errno;
        }
        union { struct _pulse pulse; chair_joy_t joy; struct _io_connect connect; } msg = {0};
        struct _msg_info info;
        rcvid_t id = MsgReceive(chid, &msg, sizeof(msg), &info);
        if (id < 0) {
            if (errno == EINTR || errno == ETIMEDOUT)
                continue;
            return errno;
        }
        if (id == 0) {
            if (msg.pulse.code == _PULSE_CODE_DISCONNECT)
                ConnectDetach(msg.pulse.scoid);
            continue;
        }
        int err = ENOSYS;
        if (msg.joy.type == _IO_CONNECT && msg.connect.subtype == _IO_CONNECT_OPEN)
            err = 0;
        else if (msg.joy.type == CHAIR_JOY_MSG) {
            if (info.srcmsglen != sizeof(chair_joy_t))
                err = EINVAL;
            else if (!single)
                err = chair_loop_accept(loop, &msg.joy, now_ns());
            else
                err = submit_single(fd, &msg.joy, now_ns());
        }
        if (err)
            MsgError(id, err);
        else
            MsgReply(id, 0, NULL, 0);
        if (single && !err && msg.joy.type == CHAIR_JOY_MSG)
            break;
    }
    return 0;
}

int main(int argc, char **argv)
{
    unsigned kind = CHAIR_FILTER_DEFAULT;
    int single = 0;
    const char *settings_path = NULL;
    if (argc == 2 && strcmp(argv[1], "--single") == 0)
        single = 1;
    else if (argc == 2 && strcmp(argv[1], "none") == 0)
        kind = CHAIR_FILTER_NONE;
    else if (argc == 2 && strcmp(argv[1], "adaptive") == 0)
        kind = CHAIR_FILTER_ADAPTIVE;
    else if (argc == 2 && strcmp(argv[1], "lowpass") == 0)
        kind = CHAIR_FILTER_LOW_PASS;
    else if (argc == 3 && strcmp(argv[1], "--settings") == 0 && argv[2][0])
        settings_path = argv[2];
    else if (argc != 1) {
        fprintf(stderr, "usage: chair-filter [none|lowpass|adaptive|--single|--settings FILE]\n");
        return 2;
    }
    struct sched_param schedule = {.sched_priority = 20};
    int err = pthread_setschedparam(pthread_self(), SCHED_FIFO, &schedule);
    if (err) {
        fprintf(stderr, "set filter priority: %s\n", strerror(err));
        return 1;
    }
    struct sigaction action = {.sa_handler = stop};
    sigemptyset(&action.sa_mask);
    if (sigaction(SIGTERM, &action, NULL) < 0 || sigaction(SIGINT, &action, NULL) < 0) {
        perror("set filter signals");
        return 1;
    }
    action.sa_handler = request_reload;
    if (settings_path && sigaction(SIGHUP, &action, NULL) < 0) {
        perror("set settings signal");
        return 1;
    }
#ifdef CHAIR_FILTER_T5_INLINE_GUARD
    inline_guard_fd = chair_open_wait(CHAIR_GUARD_DEVICE, O_WRONLY, CHAIR_DEVICE_WAIT_MS);
    if (inline_guard_fd < 0) { perror("open guard"); return 1; }
    int fd = chair_open_wait(CHAIR_DEVICE, O_RDWR, CHAIR_DEVICE_WAIT_MS);
#else
    int fd = chair_open_wait(CHAIR_DEVICE, O_WRONLY, CHAIR_DEVICE_WAIT_MS);
#endif
    if (fd < 0) { perror("open drive"); return 1; }
    int chid = ChannelCreate(_NTO_CHF_DISCONNECT | _NTO_CHF_FIXED_PRIORITY);
    dispatch_t *dispatch = chid < 0 ? NULL : dispatch_create_channel(chid, 0);
    name_attach_t *service = dispatch ? name_attach(dispatch, CHAIR_FILTER_NAME, 0) : NULL;
    if (!service) { perror("register filter"); close(fd); return 1; }
    chair_loop_t loop;
    err = chair_loop_init(&loop, kind, now_ns());
    if (!err) {
        if (settings_path) {
            fprintf(stderr, "filter settings process %ld\n", (long)getpid());
            load_settings(&loop, settings_path, "at start");
        }
        puts("filter ready");
        fflush(stdout);
        err = serve(service->chid, fd, &loop, single, settings_path);
        chair_loop_destroy(&loop);
    }
    name_detach(service, 0);
    close(fd);
#ifdef CHAIR_FILTER_T5_INLINE_GUARD
    close(inline_guard_fd);
#endif
    if (err)
        fprintf(stderr, "filter: %s\n", strerror(err));
    return err != 0;
}

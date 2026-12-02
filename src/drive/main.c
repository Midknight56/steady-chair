#include "chair_msgs.h"
#include <arpa/inet.h>
#include <errno.h>
#include <fcntl.h>
#include <math.h>
#include <stdio.h>
#include <string.h>
#include <sys/iofunc.h>
#include <sys/dispatch.h>
#include <sys/neutrino.h>
#include <sys/socket.h>
#include <time.h>
#include <unistd.h>

/* One dispatch thread owns the device, sensor socket and expiry pulse. */
static chair_state_t state = {.braked = 1, .reason = CHAIR_REASON_FILTER_LOST};
static chair_step_t step;
static timer_t expiry_timer;
static uint64_t expiry_ns;
static int world_fd;

static uint64_t now_ns(void)
{
    struct timespec now;
    clock_gettime(CLOCK_MONOTONIC, &now);
    return (uint64_t)now.tv_sec * 1000000000 + now.tv_nsec;
}

static int send_step(void)
{
    ++step.tick;
    step.time_ns += CHAIR_STEP_NS;
    step.applied = state.applied;
    if (send(world_fd, &step, sizeof(step), 0) == sizeof(step)) return 0;
    return errno;
}

static void brake(void)
{
    state.applied.speed_mps = 0;
    state.applied.turn_radps = 0;
    state.applied.valid_ms = 0;
    state.braked = 1;
    state.reason = CHAIR_REASON_FILTER_LOST;
    if (send_step()) perror("send brake");
}

static int on_expiry(message_context_t *ctp, int code, unsigned flags, void *handle)
{
    (void)ctp; (void)code; (void)flags; (void)handle;
    if (!state.braked && now_ns() >= expiry_ns) brake();
    return 0;
}

static int on_sensors(select_context_t *ctp, int fd, unsigned flags, void *handle)
{
    (void)ctp; (void)flags; (void)handle;
    unsigned char buf[sizeof(chair_sensors_t) + 1];
    if (recv(fd, buf, sizeof(buf), 0) == sizeof(chair_sensors_t)) {
        chair_sensors_t reply;
        memcpy(&reply, buf, sizeof(reply));
        if (reply.seq == step.tick && reply.time_ns == step.time_ns)
            state.sensors = reply;
    }
    return 0;
}

static int apply(const chair_drive_t *wanted)
{
    if (!wanted->valid_ms || wanted->valid_ms > CHAIR_MAX_VALID_MS ||
        !isfinite(wanted->speed_mps) || !isfinite(wanted->turn_radps)) return EINVAL;
    if (state.sensors.seq != step.tick) return EBUSY;
    uint64_t received = now_ns();
    uint64_t deadline = received + (uint64_t)wanted->valid_ms * 1000000;
    struct itimerspec timer = {.it_value = {.tv_sec = deadline / 1000000000,
                                            .tv_nsec = deadline % 1000000000}};
    if (timer_settime(expiry_timer, TIMER_ABSTIME, &timer, NULL) < 0) return errno;
    state.received_ns = received;
    expiry_ns = deadline;
    state.applied = *wanted;
    state.braked = 0;
    state.reason = CHAIR_REASON_NONE;
    int err = send_step();
    if (err) brake();
    return err;
}

static int device_control(resmgr_context_t *ctp, io_devctl_t *msg, iofunc_ocb_t *ocb)
{
    int code = msg->i.dcmd;
    if (code != CHAIR_DCMD_STATE && code != CHAIR_DCMD_DRIVE)
        return iofunc_devctl_default(ctp, msg, ocb);
    if (!state.braked && now_ns() >= expiry_ns) brake();
    if (code == CHAIR_DCMD_STATE) {
        if (!(ocb->ioflag & _IO_FLAG_RD)) return EBADF;
        if (msg->i.nbytes != sizeof(state)) return EINVAL;
        memset(&msg->o, 0, sizeof(msg->o));
        msg->o.nbytes = sizeof(state);
        memcpy(_DEVCTL_DATA(msg->o), &state, sizeof(state));
        return _RESMGR_PTR(ctp, &msg->o, sizeof(msg->o) + sizeof(state));
    }
    if (!(ocb->ioflag & _IO_FLAG_WR)) return EBADF;
    if (msg->i.nbytes != sizeof(chair_drive_t)) return EINVAL;
    chair_drive_t wanted;
    if (resmgr_msgread(ctp, &wanted, sizeof(wanted), sizeof(msg->i)) != sizeof(wanted))
        return EINVAL;
    int err = apply(&wanted);
    if (err) return err;
    memset(&msg->o, 0, sizeof(msg->o));
    return _RESMGR_PTR(ctp, &msg->o, sizeof(msg->o));
}

int main(int argc, char **argv)
{
    const char *world_ip = argc == 2 ? argv[1] : "127.0.0.1";
    struct sockaddr_in addr = {.sin_family = AF_INET, .sin_port = htons(CHAIR_WORLD_PORT)};
    if (argc > 2 || inet_pton(AF_INET, world_ip, &addr.sin_addr) != 1) return 2;
    world_fd = socket(AF_INET, SOCK_DGRAM, 0);
    if (world_fd < 0 || connect(world_fd, (struct sockaddr *)&addr, sizeof(addr)) < 0 ||
        fcntl(world_fd, F_SETFL, O_NONBLOCK) < 0) { perror("world link"); return 1; }

    dispatch_t *dp = dispatch_create();
    if (!dp) { perror("dispatch"); return 1; }
    resmgr_connect_funcs_t connect_funcs;
    resmgr_io_funcs_t io;
    iofunc_func_init(_RESMGR_CONNECT_NFUNCS, &connect_funcs, _RESMGR_IO_NFUNCS, &io);
    io.devctl = device_control;
    iofunc_attr_t attr;
    iofunc_attr_init(&attr, S_IFCHR | 0660, NULL, NULL);
    if (resmgr_attach(dp, NULL, CHAIR_DEVICE, _FTYPE_ANY, 0, &connect_funcs, &io, &attr) < 0 ||
        select_attach(dp, NULL, world_fd, SELECT_FLAG_READ, on_sensors, NULL) < 0) {
        perror("attach drive"); return 1;
    }
    int code = pulse_attach(dp, MSG_FLAG_ALLOC_PULSE, 0, on_expiry, NULL);
    int coid = message_connect(dp, MSG_FLAG_SIDE_CHANNEL);
    if (code < 0 || coid < 0) { perror("attach expiry"); return 1; }
    struct sigevent event;
    SIGEV_PULSE_INIT(&event, coid, SIGEV_PULSE_PRIO_INHERIT, code, 0);
    if (timer_create(CLOCK_MONOTONIC, &event, &expiry_timer) < 0) {
        perror("expiry timer"); return 1;
    }
    dispatch_context_t *ctx = dispatch_context_alloc(dp);
    if (!ctx) { perror("allocate context"); return 1; }
    puts("drive ready");
    fflush(stdout);
    for (;;) {
        dispatch_context_t *ready = dispatch_block(ctx);
        if (!ready) {
            if (errno == EINTR) continue;
            perror("wait for drive event"); return 1;
        }
        ctx = ready;
        dispatch_handler(ctx);
    }
}

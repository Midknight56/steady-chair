#include "chair_msgs.h"
#include "guard_device.h"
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

/* One dispatch thread owns both devices, the sensor socket and the timers. */
#define NS_PER_SEC UINT64_C(1000000000)
#define NS_PER_MS UINT64_C(1000000)

static chair_state_t state = {
    .veto = {.level = CHAIR_VETO_STOP, .reason = CHAIR_REASON_STALE_SENSORS},
    .braked = 1,
    .reason = CHAIR_REASON_STALE_SENSORS,
};
static iofunc_attr_t guard_attr;
static chair_step_t step;
static chair_drive_t wanted;
static timer_t expiry_timer;
static timer_t guard_timer;
static uint64_t expiry_ns;
static uint64_t guard_expiry_ns;
static int world_fd;

static uint64_t now_ns(void)
{
    struct timespec now;
    clock_gettime(CLOCK_MONOTONIC, &now);
    return (uint64_t)now.tv_sec * NS_PER_SEC + now.tv_nsec;
}

static int send_step(void)
{
    chair_step_t next = {.tick = step.tick + 1, .time_ns = step.time_ns + CHAIR_STEP_NS,
                         .applied = state.applied};
    ssize_t sent = send(world_fd, &next, sizeof(next), 0);
    if (sent < 0) return errno;
    if (sent != sizeof(next)) return EIO;
    step = next;
    return 0;
}

static int update_applied(void)
{
    chair_drive_t previous = state.applied;
    state.braked = expiry_ns == 0 || state.veto.level == CHAIR_VETO_STOP;
    state.reason = CHAIR_REASON_NONE;
    if (state.veto.level == CHAIR_VETO_STOP) state.reason = state.veto.reason;
    else if (expiry_ns == 0) state.reason = CHAIR_REASON_FILTER_LOST;
    else if (state.veto.level != CHAIR_VETO_NONE) state.reason = state.veto.reason;

    state.applied = wanted;
    if (state.braked) {
        state.applied = (chair_drive_t){.seq = wanted.seq};
    } else if (state.veto.level == CHAIR_VETO_SLOW) {
        state.applied.speed_mps *= 0.5f;
        state.applied.turn_radps *= 0.5f;
    }
    return previous.speed_mps != state.applied.speed_mps ||
           previous.turn_radps != state.applied.turn_radps ||
           previous.valid_ms != state.applied.valid_ms;
}

static void send_brake(void)
{
    int err = send_step();
    if (err) fprintf(stderr, "send brake: %s\n", strerror(err));
}

static void mark_guard_lost(void)
{
    guard_expiry_ns = 0;
    state.veto = (chair_veto_t){.level = CHAIR_VETO_STOP, .reason = CHAIR_REASON_STALE_SENSORS};
}

static void check_expiry(void)
{
    uint64_t now = now_ns();
    int drive_expired = expiry_ns && now >= expiry_ns;
    int guard_expired = guard_expiry_ns && now >= guard_expiry_ns;
    if (!drive_expired && !guard_expired) return;
    if (drive_expired) expiry_ns = 0;
    if (guard_expired) {
        mark_guard_lost();
#ifdef CHAIR_DRIVE_T5_FIXED_PRIORITY
        state.veto.reason = CHAIR_T5_REASON_GUARD_LOST;
#endif
    }
    if (update_applied() || drive_expired) send_brake();
}

static int on_expiry(message_context_t *ctp, int code, unsigned flags, void *handle)
{
    (void)ctp; (void)code; (void)flags; (void)handle;
    check_expiry();
    return 0;
}

static int on_sensors(select_context_t *ctp, int fd, unsigned flags, void *handle)
{
    (void)ctp; (void)flags; (void)handle;
    check_expiry();
    unsigned char buf[sizeof(chair_sensors_t) + 1];
    if (recv(fd, buf, sizeof(buf), 0) == sizeof(chair_sensors_t)) {
        chair_sensors_t reply;
        memcpy(&reply, buf, sizeof(reply));
        if (reply.seq == step.tick && reply.time_ns == step.time_ns &&
            reply.seq != state.sensors.seq && reply.reserved == 0)
            state.sensors = reply;
    }
    return 0;
}

static int send_applied(void)
{
    int err = send_step();
    if (err) {
        expiry_ns = 0;
        update_applied();
        send_brake();
    }
    return err;
}

static int arm_expiry(timer_t timer, uint64_t deadline)
{
    struct itimerspec time = {.it_value = {.tv_sec = deadline / NS_PER_SEC,
                                           .tv_nsec = deadline % NS_PER_SEC}};
    return timer_settime(timer, TIMER_ABSTIME, &time, NULL) < 0 ? errno : 0;
}

static int apply_drive(const chair_drive_t *command)
{
    if (!command->valid_ms || command->valid_ms > CHAIR_MAX_VALID_MS ||
        !isfinite(command->speed_mps) || !isfinite(command->turn_radps)) return EINVAL;
    if (state.sensors.seq != step.tick) return EBUSY;
    uint64_t received = now_ns();
    uint64_t deadline = received + command->valid_ms * NS_PER_MS;
    int err = arm_expiry(expiry_timer, deadline);
    if (err) return err;
    state.received_ns = received;
    expiry_ns = deadline;
    wanted = *command;
    update_applied();
    return send_applied();
}

static int apply_veto(const chair_veto_t *veto)
{
    if (veto->level > CHAIR_VETO_STOP || veto->reason > CHAIR_REASON_OPERATOR_STOP)
        return EINVAL;
#ifndef CHAIR_DRIVE_T5_NO_GUARD_TIMEOUT
    uint64_t deadline = now_ns() + CHAIR_GUARD_TIMEOUT_MS * NS_PER_MS;
    int err = arm_expiry(guard_timer, deadline);
    if (err) {
        mark_guard_lost();
        if (update_applied()) send_brake();
        return err;
    }
    guard_expiry_ns = deadline;
#endif
    state.veto = *veto;
    return update_applied() ? send_applied() : 0;
}

static int open_device(resmgr_context_t *ctp, io_open_t *msg, iofunc_attr_t *attr, void *extra)
{
    if (attr == &guard_attr && attr->count) return EBUSY;
    return iofunc_open_default(ctp, msg, attr, extra);
}

static int close_device(resmgr_context_t *ctp, void *reserved, iofunc_ocb_t *ocb)
{
    if (ocb->attr == &guard_attr) {
        check_expiry();
        mark_guard_lost();
        if (update_applied()) send_brake();
    }
    return iofunc_close_ocb_default(ctp, reserved, ocb);
}

static int device_control(resmgr_context_t *ctp, io_devctl_t *msg, iofunc_ocb_t *ocb)
{
    int code = msg->i.dcmd;
    if (code != CHAIR_DCMD_STATE && code != CHAIR_DCMD_DRIVE && code != CHAIR_DCMD_VETO)
        return iofunc_devctl_default(ctp, msg, ocb);
    check_expiry();
    int on_guard = ocb->attr == &guard_attr;
    if ((code == CHAIR_DCMD_DRIVE && on_guard) || (code == CHAIR_DCMD_VETO && !on_guard))
        return EPERM;
    if (code == CHAIR_DCMD_STATE) {
        if (!(ocb->ioflag & _IO_FLAG_RD)) return EBADF;
        if (msg->i.nbytes != sizeof(state)) return EINVAL;
        memset(&msg->o, 0, sizeof(msg->o));
        msg->o.nbytes = sizeof(state);
        memcpy(_DEVCTL_DATA(msg->o), &state, sizeof(state));
        return _RESMGR_PTR(ctp, &msg->o, sizeof(msg->o) + sizeof(state));
    }
    if (!(ocb->ioflag & _IO_FLAG_WR)) return EBADF;
    int err;
    if (code == CHAIR_DCMD_VETO) {
        chair_veto_t veto;
        if (msg->i.nbytes != sizeof(veto) ||
            resmgr_msgread(ctp, &veto, sizeof(veto), sizeof(msg->i)) != sizeof(veto))
            return EINVAL;
        err = apply_veto(&veto);
    } else {
        chair_drive_t command;
        if (msg->i.nbytes != sizeof(command) ||
            resmgr_msgread(ctp, &command, sizeof(command), sizeof(msg->i)) != sizeof(command))
            return EINVAL;
        err = apply_drive(&command);
    }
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

#ifdef CHAIR_DRIVE_T5_FIXED_PRIORITY
    /* Model a motor controller that keeps its launch priority even when a
     * lower priority client sends a command. Used only in the T5 check. */
    int chid = ChannelCreate(_NTO_CHF_DISCONNECT | _NTO_CHF_UNBLOCK | _NTO_CHF_FIXED_PRIORITY);
    dispatch_t *dp = chid < 0 ? NULL : dispatch_create_channel(chid, 0);
#else
    dispatch_t *dp = dispatch_create();
#endif
    if (!dp) { perror("dispatch"); return 1; }
    resmgr_connect_funcs_t connect_funcs;
    resmgr_io_funcs_t io;
    iofunc_func_init(_RESMGR_CONNECT_NFUNCS, &connect_funcs, _RESMGR_IO_NFUNCS, &io);
    connect_funcs.open = open_device;
    io.devctl = device_control;
    io.close_ocb = close_device;
    iofunc_attr_t drive_attr;
    iofunc_attr_init(&drive_attr, S_IFCHR | 0660, NULL, NULL);
    iofunc_attr_init(&guard_attr, S_IFCHR | 0600, NULL, NULL);
    if (resmgr_attach(dp, NULL, CHAIR_DEVICE, _FTYPE_ANY, 0, &connect_funcs, &io, &drive_attr) < 0 ||
        resmgr_attach(dp, NULL, CHAIR_GUARD_DEVICE, _FTYPE_ANY, 0, &connect_funcs, &io, &guard_attr) < 0 ||
        select_attach(dp, NULL, world_fd, SELECT_FLAG_READ, on_sensors, NULL) < 0) {
        perror("attach drive"); return 1;
    }
    int code = pulse_attach(dp, MSG_FLAG_ALLOC_PULSE, 0, on_expiry, NULL);
    int coid = message_connect(dp, MSG_FLAG_SIDE_CHANNEL);
    if (code < 0 || coid < 0) { perror("attach expiry"); return 1; }
    struct sigevent event;
    SIGEV_PULSE_INIT(&event, coid, SIGEV_PULSE_PRIO_INHERIT, code, 0);
    if (timer_create(CLOCK_MONOTONIC, &event, &expiry_timer) < 0 ||
        timer_create(CLOCK_MONOTONIC, &event, &guard_timer) < 0) {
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

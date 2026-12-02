#include "chair_msgs.h"
#include <errno.h>
#include <fcntl.h>
#include <math.h>
#include <stdio.h>
#include <sys/dispatch.h>
#include <sys/neutrino.h>
#include <unistd.h>

static int submit(const chair_joy_t *joy)
{
    if (!isfinite(joy->x) || !isfinite(joy->y) || fabsf(joy->x) > 1 || fabsf(joy->y) > 1 ||
        joy->reserved16 || !joy->valid_ms || joy->valid_ms > CHAIR_MAX_VALID_MS ||
        (joy->source != CHAIR_SOURCE_RECORDED && joy->source != CHAIR_SOURCE_NETWORK))
        return EINVAL;
    chair_drive_t wanted = {.seq = joy->seq, .speed_mps = joy->y, .turn_radps = joy->x,
                            .valid_ms = joy->valid_ms};
    int fd = open(CHAIR_DEVICE, O_WRONLY);
    if (fd < 0) return errno;
    int err = devctl(fd, CHAIR_DCMD_DRIVE, &wanted, sizeof(wanted), NULL);
    close(fd);
    return err;
}

int main(void)
{
    name_attach_t *service = name_attach(NULL, CHAIR_FILTER_NAME, 0);
    if (!service) { perror("register filter"); return 1; }
    puts("filter ready");
    fflush(stdout);
    for (;;) {
        union { struct _pulse pulse; chair_joy_t joy; struct _io_connect connect; } msg;
        struct _msg_info info;
        rcvid_t id = MsgReceive(service->chid, &msg, sizeof(msg), &info);
        if (id < 0) {
            if (errno == EINTR) continue;
            perror("receive sample");
            return 1;
        }
        if (id == 0) {
            if (msg.pulse.code == _PULSE_CODE_DISCONNECT) ConnectDetach(msg.pulse.scoid);
            continue;
        }
        int err = ENOSYS;
        if (msg.joy.type == _IO_CONNECT && msg.connect.subtype == _IO_CONNECT_OPEN)
            err = 0;
        else if (msg.joy.type == CHAIR_JOY_MSG)
            err = info.srcmsglen == sizeof(chair_joy_t) ? submit(&msg.joy) : EINVAL;
        if (err) MsgError(id, err);
        else MsgReply(id, 0, NULL, 0);
    }
}

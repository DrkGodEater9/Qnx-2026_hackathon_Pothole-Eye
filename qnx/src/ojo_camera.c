/*
 * ojo_camera - simulated dashboard-camera driver (QNX resource manager).
 *
 * Registers /dev/cameraN and plays a .drive recording in real time. A kernel timer delivers a
 * pulse every frame period. read() returns the newest frame; if the client already has it, the
 * read is left unanswered (_RESMGR_NOREPLY) and replied to from the next timer pulse, so the AI
 * wakes up exactly when a frame exists, with no polling. Playback starts on the first read().
 *
 * usage: ojo_camera -d car0.drive [-n unit] [-l]
 *   -d  recording to play     -n  publishes /dev/camera<unit> (default 0)     -l  loop
 */
#include <errno.h>
#include <signal.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/dispatch.h>
#include <sys/iofunc.h>
#include <sys/neutrino.h>
#include <time.h>
#include <unistd.h>
#include "ojo/camera.h"
#include "ojo_ipc.h"

#define MAX_WAITING 8
#define FRAME_BYTES (sizeof(ojo_cam_header_t) + OJO_FRAME_W * OJO_FRAME_H)

static ojo_drive_t drive;
static ojo_cam_header_t header;
static uint8_t pixels[OJO_FRAME_W * OJO_FRAME_H];
static int loop_playback, started;
static timer_t frame_timer;
static struct itimerspec frame_period;

/* Clients blocked in read() until the next frame. ocb->offset holds (last frame delivered + 1). */
static struct { int rcvid; iofunc_ocb_t *ocb; } waiting[MAX_WAITING];
static int nwaiting;

static void reply_frame(int rcvid, iofunc_ocb_t *ocb)
{
    iov_t iov[2];
    SETIOV(&iov[0], &header, sizeof header);
    SETIOV(&iov[1], pixels, sizeof pixels);
    ocb->offset = header.index + 1;
    MsgReplyv(rcvid, FRAME_BYTES, iov, 2);
}

static int load_frame(uint32_t index)
{
    ojo_frame_meta_t m;
    if (ojo_drive_read(&drive, index, &m, pixels)) return -1;
    header.index = index;
    header.seg = m.seg;
    header.s = m.s;
    header.speed = m.speed;
    header.route_s = ojo_route_s(&drive.route, m.seg, m.s);
    return 0;
}

static int io_read(resmgr_context_t *ctp, io_read_t *msg, RESMGR_OCB_T *ocb)
{
    int status = iofunc_read_verify(ctp, msg, ocb, NULL);
    if (status != EOK) return status;
    if ((msg->i.xtype & _IO_XTYPE_MASK) != _IO_XTYPE_NONE) return ENOSYS;
    if (msg->i.nbytes < FRAME_BYTES) return EMSGSIZE;

    if (!started) {
        timer_settime(frame_timer, 0, &frame_period, NULL);
        started = 1;
    }
    if (ocb->offset <= header.index) {   /* there is a frame this client has not seen */
        reply_frame(ctp->rcvid, ocb);
        return _RESMGR_NOREPLY;
    }
    if (nwaiting >= MAX_WAITING) return EAGAIN;
    waiting[nwaiting].rcvid = ctp->rcvid;
    waiting[nwaiting].ocb = ocb;
    nwaiting++;
    return _RESMGR_NOREPLY;   /* client stays blocked until the next frame */
}

/* A blocked client was interrupted (e.g. Ctrl-C): release it. */
static int io_unblock(resmgr_context_t *ctp, io_pulse_t *msg, RESMGR_OCB_T *ocb)
{
    for (int i = 0; i < nwaiting; i++)
        if (waiting[i].rcvid == ctp->rcvid) {
            MsgError(ctp->rcvid, EINTR);
            waiting[i] = waiting[--nwaiting];
            break;
        }
    return _RESMGR_NOREPLY;
}

static int io_close_ocb(resmgr_context_t *ctp, void *reserved, RESMGR_OCB_T *ocb)
{
    for (int i = 0; i < nwaiting; i++)
        if (waiting[i].ocb == ocb) waiting[i--] = waiting[--nwaiting];
    return iofunc_close_ocb_default(ctp, reserved, ocb);
}

static int io_devctl(resmgr_context_t *ctp, io_devctl_t *msg, RESMGR_OCB_T *ocb)
{
    int status = iofunc_devctl_default(ctp, msg, ocb);
    if (status != _RESMGR_DEFAULT) return status;
    if (msg->i.dcmd != DCMD_OJO_CAM_STATUS) return ENOSYS;

    ojo_cam_status_t *st = _DEVCTL_DATA(msg->i);
    memset(st, 0, sizeof *st);
    st->car_id = drive.car_id;
    st->index = header.index;
    st->route = drive.route;
    st->route_s = header.route_s;
    st->speed = header.speed;
    memset(&msg->o, 0, sizeof msg->o);
    msg->o.nbytes = sizeof *st;
    return _RESMGR_PTR(ctp, &msg->o, sizeof msg->o + sizeof *st);
}

/* Timer pulse: advance one frame and wake every blocked reader. */
static int on_frame_tick(message_context_t *ctp, int code, unsigned flags, void *handle)
{
    uint32_t next = header.index + 1;
    if (next >= drive.nframes) {
        if (!loop_playback) return 0;   /* end of the drive: the car stops */
        next = 0;
        for (int i = 0; i < nwaiting; i++) waiting[i].ocb->offset = 0;
    }
    if (load_frame(next)) return 0;
    for (int i = 0; i < nwaiting; i++) reply_frame(waiting[i].rcvid, waiting[i].ocb);
    nwaiting = 0;
    return 0;
}

int main(int argc, char **argv)
{
    const char *path = NULL;
    int unit = 0, opt;
    while ((opt = getopt(argc, argv, "d:n:l")) != -1)
        switch (opt) {
        case 'd': path = optarg; break;
        case 'n': unit = atoi(optarg); break;
        case 'l': loop_playback = 1; break;
        default: break;
        }
    if (!path || ojo_drive_open(&drive, path)) {
        fprintf(stderr, "usage: %s -d recording.drive [-n unit] [-l]\n", argv[0]);
        return EXIT_FAILURE;
    }
    header.car_id = drive.car_id;
    header.nframes = drive.nframes;
    header.fps = drive.fps;
    load_frame(0);

    dispatch_t *dpp = dispatch_create();
    resmgr_attr_t rattr;
    memset(&rattr, 0, sizeof rattr);
    rattr.nparts_max = 2;
    rattr.msg_max_size = 2048;
    static resmgr_connect_funcs_t connect_funcs;
    static resmgr_io_funcs_t io_funcs;
    static iofunc_attr_t attr;
    iofunc_func_init(_RESMGR_CONNECT_NFUNCS, &connect_funcs, _RESMGR_IO_NFUNCS, &io_funcs);
    io_funcs.read = io_read;
    io_funcs.devctl = io_devctl;
    io_funcs.unblock = io_unblock;
    io_funcs.close_ocb = io_close_ocb;
    iofunc_attr_init(&attr, S_IFCHR | 0444, NULL, NULL);

    char name[32];
    snprintf(name, sizeof name, "/dev/camera%d", unit);
    if (resmgr_attach(dpp, &rattr, name, _FTYPE_ANY, 0, &connect_funcs, &io_funcs, &attr) == -1) {
        perror("resmgr_attach");
        return EXIT_FAILURE;
    }

    /* kernel timer -> pulse on our own channel, at the recording's frame rate */
    const int code = pulse_attach(dpp, MSG_FLAG_ALLOC_PULSE, 0, on_frame_tick, NULL);
    const int coid = message_connect(dpp, MSG_FLAG_SIDE_CHANNEL);
    struct sigevent ev;
    SIGEV_PULSE_INIT(&ev, coid, SIGEV_PULSE_PRIO_INHERIT, code, 0);
    if (timer_create(CLOCK_MONOTONIC, &ev, &frame_timer) == -1) {
        perror("timer_create");
        return EXIT_FAILURE;
    }
    const long ns = (long)(1e9 / drive.fps);
    frame_period.it_value.tv_sec = frame_period.it_interval.tv_sec = ns / 1000000000;
    frame_period.it_value.tv_nsec = frame_period.it_interval.tv_nsec = ns % 1000000000;

    printf("ojo_camera: %s ready (car %u, %u frames at %.0f fps)\n", name, drive.car_id, drive.nframes, drive.fps);
    dispatch_context_t *ctp = dispatch_context_alloc(dpp);
    for (;;) {
        if ((ctp = dispatch_block(ctp)) == NULL) {
            perror("dispatch_block");
            return EXIT_FAILURE;
        }
        dispatch_handler(ctp);
    }
}

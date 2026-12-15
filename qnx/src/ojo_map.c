/*
 * ojo_map - the fleet's learned pothole map (QNX resource manager at /dev/potholes).
 *
 *   cat /dev/potholes          human-readable map
 *   devctl DCMD_OJO_MAP_HIT    a car saw a pothole (positive evidence)
 *   devctl DCMD_OJO_MAP_MISS   a car drove past and did not see it (negative evidence)
 *   devctl DCMD_OJO_MAP_QUERY  potholes ahead on a route + alternative route costs
 *
 * Runs at normal priority. When the priority-40 AI sends it a message, QNX lends it the
 * client's priority while it serves the request (priority inheritance through message passing),
 * so a lower-priority CPU hog cannot delay the AI. The map is saved to disk once a second if it
 * changed, so it survives a reboot.
 *
 * usage: ojo_map [-f /data/ojo/potholes.db] [-r]      -r  start from an empty map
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
#include "ojo/potmap.h"
#include "ojo/telemetry.h"
#include "ojo_ipc.h"

static ojo_potmap_t map;
static const char *db_path = "/data/ojo/potholes.db";
static char text[32768];
static int dirty;

static void save_map(void)
{
    char tmp[256];
    snprintf(tmp, sizeof tmp, "%s.tmp", db_path);
    FILE *f = fopen(tmp, "wb");
    if (!f) return;
    const int ok = fwrite(&map, sizeof map, 1, f) == 1;
    fclose(f);
    if (ok) rename(tmp, db_path);   /* atomic replace: never a half-written map */
}

static void load_map(void)
{
    FILE *f = fopen(db_path, "rb");
    if (!f) return;
    if (fread(&map, sizeof map, 1, f) == 1)
        printf("ojo_map: loaded %s (version %u)\n", db_path, map.version);
    else
        ojo_potmap_init(&map);
    fclose(f);
}

static int io_read(resmgr_context_t *ctp, io_read_t *msg, RESMGR_OCB_T *ocb)
{
    int status = iofunc_read_verify(ctp, msg, ocb, NULL);
    if (status != EOK) return status;
    if ((msg->i.xtype & _IO_XTYPE_MASK) != _IO_XTYPE_NONE) return ENOSYS;

    if (ocb->offset == 0) ocb->attr->nbytes = ojo_potmap_format_text(&map, text, sizeof text);   /* snapshot */
    const off_t left = ocb->attr->nbytes - ocb->offset;
    const size_t n = left <= 0 ? 0 : ((size_t)left < msg->i.nbytes ? (size_t)left : msg->i.nbytes);
    _IO_SET_READ_NBYTES(ctp, n);
    if (n == 0) return _RESMGR_NPARTS(0);
    SETIOV(ctp->iov, text + ocb->offset, n);
    ocb->offset += n;
    return _RESMGR_NPARTS(1);
}

static int io_devctl(resmgr_context_t *ctp, io_devctl_t *msg, RESMGR_OCB_T *ocb)
{
    int status = iofunc_devctl_default(ctp, msg, ocb);
    if (status != _RESMGR_DEFAULT) return status;

    void *data = _DEVCTL_DATA(msg->i);
    size_t out = 0;
    switch (msg->i.dcmd) {
    case DCMD_OJO_MAP_HIT: {
        ojo_map_hit_t *h = data;
        h->id = ojo_potmap_hit(&map, h->seg, h->s, h->x, h->conf, h->car);
        out = sizeof *h;
        dirty = 1;
        break;
    }
    case DCMD_OJO_MAP_MISS:
        ojo_potmap_miss(&map, ((ojo_map_miss_t *)data)->id);
        dirty = 1;
        break;
    case DCMD_OJO_MAP_QUERY: {
        ojo_map_query_t *q = data;
        if (q->route.nseg > OJO_MAX_ROUTE) q->route.nseg = OJO_MAX_ROUTE;
        q->n = (uint32_t)ojo_nav_ahead(&map, &q->route, q->car_s, q->horizon_m, q->min_prob, q->alerts, OJO_QUERY_MAX);
        q->cost_a = ojo_nav_route_cost(&map, OJO_ROUTE_A, 2);
        q->cost_b = ojo_nav_route_cost(&map, OJO_ROUTE_B, 2);
        q->version = map.version;
        out = sizeof *q;
        break;
    }
    default:
        return ENOSYS;
    }
    memset(&msg->o, 0, sizeof msg->o);
    msg->o.nbytes = out;
    return _RESMGR_PTR(ctp, &msg->o, sizeof msg->o + out);
}

/* Once a second: persist if changed, and push the map to the dashboard. */
static int on_tick(message_context_t *ctp, int code, unsigned flags, void *handle)
{
    static char json[32768];
    if (dirty) {
        save_map();
        dirty = 0;
    }
    ojo_potmap_format_json(&map, json, sizeof json);
    ojo_telemetry_send(json, NULL, 0);
    return 0;
}

int main(int argc, char **argv)
{
    int opt, fresh = 0;
    while ((opt = getopt(argc, argv, "f:r")) != -1)
        switch (opt) {
        case 'f': db_path = optarg; break;
        case 'r': fresh = 1; break;
        default: break;
        }
    ojo_potmap_init(&map);
    if (!fresh) load_map();
    ojo_telemetry_open();

    dispatch_t *dpp = dispatch_create();
    resmgr_attr_t rattr;
    memset(&rattr, 0, sizeof rattr);
    rattr.nparts_max = 1;
    rattr.msg_max_size = sizeof(io_devctl_t) + sizeof(ojo_map_query_t) + 64;
    static resmgr_connect_funcs_t connect_funcs;
    static resmgr_io_funcs_t io_funcs;
    static iofunc_attr_t attr;
    iofunc_func_init(_RESMGR_CONNECT_NFUNCS, &connect_funcs, _RESMGR_IO_NFUNCS, &io_funcs);
    io_funcs.read = io_read;
    io_funcs.devctl = io_devctl;
    iofunc_attr_init(&attr, S_IFCHR | 0666, NULL, NULL);
    if (resmgr_attach(dpp, &rattr, OJO_MAP_PATH, _FTYPE_ANY, 0, &connect_funcs, &io_funcs, &attr) == -1) {
        perror("resmgr_attach");
        return EXIT_FAILURE;
    }

    const int code = pulse_attach(dpp, MSG_FLAG_ALLOC_PULSE, 0, on_tick, NULL);
    const int coid = message_connect(dpp, MSG_FLAG_SIDE_CHANNEL);
    struct sigevent ev;
    SIGEV_PULSE_INIT(&ev, coid, SIGEV_PULSE_PRIO_INHERIT, code, 0);
    timer_t timer;
    if (timer_create(CLOCK_MONOTONIC, &ev, &timer) == -1) {
        perror("timer_create");
        return EXIT_FAILURE;
    }
    const struct itimerspec every_second = { { 1, 0 }, { 1, 0 } };
    timer_settime(timer, 0, &every_second, NULL);

    printf("ojo_map: %s ready\n", OJO_MAP_PATH);
    dispatch_context_t *ctp = dispatch_context_alloc(dpp);
    for (;;) {
        if ((ctp = dispatch_block(ctp)) == NULL) {
            perror("dispatch_block");
            return EXIT_FAILURE;
        }
        dispatch_handler(ctp);
    }
}

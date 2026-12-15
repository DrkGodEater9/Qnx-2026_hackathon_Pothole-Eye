/*
 * ojo_ai - the car's on-board AI.
 *
 * Reads /dev/cameraN, runs the CNN, tracks potholes over time, reports them to the fleet map and
 * tells the map about known potholes it drove past without seeing. Runs SCHED_FIFO at high
 * priority; every frame has a deadline (the camera period), measured with ClockCycles().
 *
 * usage: ojo_ai [-c /dev/camera0] [-p 40] [-t 0.7] [-m 4]
 *   -c camera   -p priority   -t CNN threshold   -m frames needed before reporting
 */
#include <errno.h>
#include <fcntl.h>
#include <pthread.h>
#include <sched.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/neutrino.h>
#include <sys/syspage.h>
#include <unistd.h>
#include "ojo/camera.h"
#include "ojo/detect.h"
#include "ojo/evidence.h"
#include "ojo/telemetry.h"
#include "ojo/telemetry_json.h"
#include "ojo_ipc.h"

typedef struct {
    int map_fd;
    ojo_cam_status_t status;
    ojo_evidence_t evidence;
    unsigned reports;
} ai_t;

/* Tracker callback: a pothole was seen in enough frames. devctl() = MsgSend(): the map serves it
 * at OUR priority. */
static void on_report(void *ctx, float route_s, float x, float conf)
{
    ai_t *ai = ctx;
    ojo_map_hit_t hit = { .car = ai->status.car_id, .x = x, .conf = conf };
    if (ojo_route_to_seg(&ai->status.route, route_s, &hit.seg, &hit.s)) return;
    if (devctl(ai->map_fd, DCMD_OJO_MAP_HIT, &hit, sizeof hit, NULL) != EOK) return;
    ojo_evidence_seen(&ai->evidence, hit.id);
    ai->reports++;
    printf("[car %u] pothole on street %u at %.1f m (x=%.1f, conf %.2f) -> map id %d\n",
           ai->status.car_id, hit.seg, hit.s, x, conf, hit.id);
}

static void set_realtime(int priority)
{
    struct sched_param sp = { .sched_priority = priority };
    if (pthread_setschedparam(pthread_self(), SCHED_FIFO, &sp) != EOK)
        fprintf(stderr, "ojo_ai: warning: could not set priority %d\n", priority);
}

int main(int argc, char **argv)
{
    const char *camera = "/dev/camera0";
    int priority = 40, min_hits = 4, opt;
    float threshold = 0.7f;
    while ((opt = getopt(argc, argv, "c:p:t:m:")) != -1)
        switch (opt) {
        case 'c': camera = optarg; break;
        case 'p': priority = atoi(optarg); break;
        case 't': threshold = (float)atof(optarg); break;
        case 'm': min_hits = atoi(optarg); break;
        default: break;
        }
    set_realtime(priority);

    static ai_t ai;
    const int cam_fd = open(camera, O_RDONLY);
    if (cam_fd < 0) { perror(camera); return EXIT_FAILURE; }
    ai.map_fd = open(OJO_MAP_PATH, O_RDWR);
    if (ai.map_fd < 0) { perror(OJO_MAP_PATH); return EXIT_FAILURE; }
    if (devctl(cam_fd, DCMD_OJO_CAM_STATUS, &ai.status, sizeof ai.status, NULL) != EOK) {
        perror("DCMD_OJO_CAM_STATUS");
        return EXIT_FAILURE;
    }
    ojo_evidence_init(&ai.evidence);
    ojo_telemetry_open();

    static struct { ojo_cam_header_t h; uint8_t pixels[OJO_FRAME_W * OJO_FRAME_H]; } frame;
    static char json[4096];
    const uint64_t cycles_per_sec = SYSPAGE_ENTRY(qtime)->cycles_per_sec;
    ojo_tracker_t tracker;
    ojo_tracker_init(&tracker, min_hits);
    unsigned frames = 0, missed_deadlines = 0;
    double worst_ms = 0, sum_ms = 0;

    printf("ojo_ai: car %u, %s, priority %d, threshold %.2f\n", ai.status.car_id, camera, priority, threshold);
    for (;;) {
        /* blocks inside the camera driver until a new frame exists (deferred reply) */
        if (read(cam_fd, &frame, sizeof frame) != (ssize_t)sizeof frame) { perror("read camera"); break; }
        const uint64_t t0 = ClockCycles();

        float prob[OJO_NPATCH];
        ojo_cnn_frame(frame.pixels, prob);
        ojo_detection_t det[OJO_MAX_DET];
        const int n = ojo_detect(prob, threshold, det, OJO_MAX_DET);
        ojo_tracker_update(&tracker, frame.h.route_s, det, n, on_report, &ai);

        /* fleet knowledge: known potholes ahead, and negative evidence for the ones we passed */
        ojo_map_query_t q;
        memset(&q, 0, sizeof q);
        q.route = ai.status.route;
        q.car_s = frame.h.route_s;
        q.horizon_m = 300.f;
        q.min_prob = 0.5f;
        if (devctl(ai.map_fd, DCMD_OJO_MAP_QUERY, &q, sizeof q, NULL) != EOK) q.n = 0;
        uint32_t missed[OJO_QUERY_MAX];
        const int nm = ojo_evidence_update(&ai.evidence, q.alerts, (int)q.n, missed, OJO_QUERY_MAX);
        for (int k = 0; k < nm; k++) {
            ojo_map_miss_t miss = { missed[k] };
            devctl(ai.map_fd, DCMD_OJO_MAP_MISS, &miss, sizeof miss, NULL);
        }

        const double ms = (double)(ClockCycles() - t0) * 1000.0 / (double)cycles_per_sec;
        const double deadline_ms = 1000.0 / frame.h.fps;
        frames++;
        sum_ms += ms;
        if (ms > worst_ms) worst_ms = ms;
        if (ms > deadline_ms) missed_deadlines++;

        const ojo_frame_stats_t st = { .car = ai.status.car_id, .index = frame.h.index, .seg = frame.h.seg,
                                       .missed = missed_deadlines, .reports = ai.reports, .priority = priority,
                                       .s = frame.h.s, .route_s = frame.h.route_s, .speed = frame.h.speed,
                                       .ms = ms, .worst_ms = worst_ms, .avg_ms = sum_ms / frames };
        ojo_json_frame(json, sizeof json, &st, prob, q.alerts, (int)q.n);
        ojo_telemetry_send(json, frame.pixels, sizeof frame.pixels);

        if (frames % 50 == 0)
            printf("[car %u] frame %u: AI %.1f ms avg, %.1f ms worst, deadline %.0f ms, %u missed\n",
                   ai.status.car_id, frame.h.index, sum_ms / frames, worst_ms, deadline_ms, missed_deadlines);
        if (frame.h.index + 1 >= frame.h.nframes) {
            printf("[car %u] end of drive, %u potholes reported\n", ai.status.car_id, ai.reports);
            break;
        }
    }
    return EXIT_SUCCESS;
}

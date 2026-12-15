/*
 * ojo_nav - the navigator. Every 200 ms asks the fleet map which potholes are ahead on the route,
 * warns the driver with escalating levels and recommends the alternative route with fewer potholes.
 * Medium priority: warning the driver matters, but never more than the AI.
 *
 * usage: ojo_nav [-c /dev/camera0] [-p 20]
 */
#include <errno.h>
#include <fcntl.h>
#include <pthread.h>
#include <sched.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include "ojo/telemetry.h"
#include "ojo/telemetry_json.h"
#include "ojo_ipc.h"

#define PERIOD_US (200 * 1000)

int main(int argc, char **argv)
{
    const char *camera = "/dev/camera0";
    int priority = 20, opt;
    while ((opt = getopt(argc, argv, "c:p:")) != -1)
        switch (opt) {
        case 'c': camera = optarg; break;
        case 'p': priority = atoi(optarg); break;
        default: break;
        }
    struct sched_param sp = { .sched_priority = priority };
    if (pthread_setschedparam(pthread_self(), SCHED_FIFO, &sp) != EOK)
        fprintf(stderr, "ojo_nav: warning: could not set priority %d\n", priority);

    const int cam_fd = open(camera, O_RDONLY), map_fd = open(OJO_MAP_PATH, O_RDWR);
    if (cam_fd < 0 || map_fd < 0) { perror("open"); return EXIT_FAILURE; }
    ojo_telemetry_open();

    uint32_t last_warned = 0;
    char last_best = 0, json[512];
    for (;;) {
        ojo_cam_status_t st;
        if (devctl(cam_fd, DCMD_OJO_CAM_STATUS, &st, sizeof st, NULL) != EOK) break;
        ojo_map_query_t q;
        memset(&q, 0, sizeof q);
        q.route = st.route;
        q.car_s = st.route_s;
        q.horizon_m = 250.f;
        q.min_prob = 0.6f;
        if (devctl(map_fd, DCMD_OJO_MAP_QUERY, &q, sizeof q, NULL) != EOK) break;

        if (q.n && q.alerts[0].id != last_warned && ojo_nav_level(q.alerts[0].dist_m, st.speed) >= OJO_LEVEL_CAUTION) {
            printf("[nav car %u] POTHOLE in %.0f m (%.0f%% sure) -> slow down\n", st.car_id, q.alerts[0].dist_m,
                   q.alerts[0].prob * 100);
            last_warned = q.alerts[0].id;
        }
        const char best = q.cost_a <= q.cost_b ? 'A' : 'B';
        if (best != last_best) {
            printf("[nav] recommended route: %s (cost A=%.0f, B=%.0f)\n",
                   best == 'A' ? "A, Carrera 7 + Av. 68" : "B, Calle 26 + Carrera 15", q.cost_a, q.cost_b);
            last_best = best;
        }
        ojo_json_nav(json, sizeof json, st.car_id, st.route_s, st.speed, q.alerts, (int)q.n, q.cost_a, q.cost_b);
        ojo_telemetry_send(json, NULL, 0);
        usleep(PERIOD_US);
    }
    return EXIT_SUCCESS;
}

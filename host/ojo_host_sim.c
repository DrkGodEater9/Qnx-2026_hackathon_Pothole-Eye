/* PC simulator (no QNX): runs the fleet in real time in one process and sends the same telemetry
 * as the QNX services. Handy for working on the dashboard and as a demo fallback.
 *
 * usage: OJO_HOST=127.0.0.1 ojo_host_sim [-g seconds_between_cars] car0.drive [car1.drive ...] */
#include <stdio.h>
#include <stdlib.h>
#include <unistd.h>
#include "fleet.h"
#include "ojo/telemetry.h"
#include "ojo/telemetry_json.h"

#define MAX_CARS 8
#define FRAME_MS 100.0

int main(int argc, char **argv)
{
    int gap_s = 30, opt;
    while ((opt = getopt(argc, argv, "g:")) != -1)
        if (opt == 'g') gap_s = atoi(optarg);
    const int ncar = argc - optind;
    if (ncar < 1 || ncar > MAX_CARS) {
        fprintf(stderr, "usage: %s [-g seconds_between_cars] car0.drive [car1.drive ...]\n", argv[0]);
        return 2;
    }

    static ojo_potmap_t map;
    static fleet_car_t cars[MAX_CARS];
    static fleet_frame_t f;
    static char js[32768];
    int done[MAX_CARS] = {0};
    ojo_potmap_init(&map);
    ojo_telemetry_open();
    for (int k = 0; k < ncar; k++)
        if (fleet_car_open(&cars[k], argv[optind + k], &map)) { perror(argv[optind + k]); return 1; }

    for (int tick = 0, alive = ncar; alive; tick++) {
        const double t_start = ojo_now_ms();
        alive = 0;
        for (int k = 0; k < ncar; k++) {
            if (done[k]) continue;
            alive++;
            if (tick < k * gap_s * 10) continue;   /* cars leave one after another */
            fleet_car_t *c = &cars[k];
            if (fleet_car_step(c, &f)) { done[k] = 1; continue; }

            const ojo_frame_stats_t st = { .car = c->drive.car_id, .index = f.meta.index, .seg = f.meta.seg,
                                           .reports = (unsigned)c->reports, .s = f.meta.s, .route_s = f.route_s,
                                           .speed = f.meta.speed, .ms = f.ms, .worst_ms = c->worst_ms,
                                           .avg_ms = c->sum_ms / c->next_frame };
            ojo_json_frame(js, sizeof js, &st, f.prob, f.ahead, f.nahead);
            ojo_telemetry_send(js, f.pixels, sizeof f.pixels);
            ojo_json_nav(js, sizeof js, c->drive.car_id, f.route_s, f.meta.speed, f.ahead, f.nahead,
                         ojo_nav_route_cost(&map, OJO_ROUTE_A, 2), ojo_nav_route_cost(&map, OJO_ROUTE_B, 2));
            ojo_telemetry_send(js, NULL, 0);
        }
        if (tick % 10 == 0) {
            ojo_potmap_format_json(&map, js, sizeof js);
            ojo_telemetry_send(js, NULL, 0);
        }
        const double wait = FRAME_MS - (ojo_now_ms() - t_start);
        if (wait > 0) usleep((useconds_t)(wait * 1000));
    }
    ojo_potmap_format_json(&map, js, sizeof js);
    ojo_telemetry_send(js, NULL, 0);
    for (int k = 0; k < ncar; k++) fleet_car_close(&cars[k]);
    return 0;
}

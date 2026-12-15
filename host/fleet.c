#include <string.h>
#include "fleet.h"

static void on_report(void *ctx, float route_s, float x, float conf)
{
    fleet_car_t *c = ctx;
    uint32_t seg;
    float s;
    if (ojo_route_to_seg(&c->drive.route, route_s, &seg, &s)) return;
    ojo_evidence_seen(&c->evidence, ojo_potmap_hit(c->map, seg, s, x, conf, c->drive.car_id));
    c->reports++;
}

int fleet_car_open(fleet_car_t *c, const char *path, ojo_potmap_t *map)
{
    memset(c, 0, sizeof *c);
    if (ojo_drive_open(&c->drive, path)) return -1;
    ojo_tracker_init(&c->tracker, FLEET_MIN_HITS);
    ojo_evidence_init(&c->evidence);
    c->map = map;
    return 0;
}

int fleet_car_step(fleet_car_t *c, fleet_frame_t *f)
{
    if (ojo_drive_read(&c->drive, c->next_frame, &f->meta, f->pixels)) return -1;
    c->next_frame++;
    f->route_s = ojo_route_s(&c->drive.route, f->meta.seg, f->meta.s);

    const double t0 = ojo_now_ms();
    ojo_cnn_frame(f->pixels, f->prob);
    ojo_detection_t det[OJO_MAX_DET];
    const int n = ojo_detect(f->prob, FLEET_THRESHOLD, det, OJO_MAX_DET);
    ojo_tracker_update(&c->tracker, f->route_s, det, n, on_report, c);

    f->nahead = ojo_nav_ahead(c->map, &c->drive.route, f->route_s, 300.f, 0.5f, f->ahead, FLEET_MAX_AHEAD);
    uint32_t missed[FLEET_MAX_AHEAD];
    const int nm = ojo_evidence_update(&c->evidence, f->ahead, f->nahead, missed, FLEET_MAX_AHEAD);
    for (int k = 0; k < nm; k++) ojo_potmap_miss(c->map, missed[k]);

    f->ms = ojo_now_ms() - t0;
    c->sum_ms += f->ms;
    if (f->ms > c->worst_ms) c->worst_ms = f->ms;
    return 0;
}

void fleet_car_close(fleet_car_t *c) { ojo_drive_close(&c->drive); }

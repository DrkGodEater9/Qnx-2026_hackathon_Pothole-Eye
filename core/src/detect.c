#include <math.h>
#include <string.h>
#include "ojo/detect.h"

#define MERGE_DIST_M 2.5f
#define MERGE_LAT_M 1.2f

int ojo_detect(const float prob[OJO_NPATCH], float threshold, ojo_detection_t *out, int max)
{
    int n = 0;
    for (int r = 0; r < OJO_GRID_ROWS; r++)
        for (int c = 0; c < OJO_GRID_COLS; c++) {
            const float p = prob[r * OJO_GRID_COLS + c];
            if (p < threshold) continue;

            /* patch centre -> point on a flat road */
            const float v = OJO_GRID_Y[r] + OJO_PATCH / 2.f, u = ojo_grid_x(c) + OJO_PATCH / 2.f;
            const float dz = OJO_CAM_F * OJO_CAM_HEIGHT / (v - OJO_CAM_HORIZON + 0.5f);
            const float x = OJO_CAM_EGO_X + (u - OJO_CAM_CX) * dz / OJO_CAM_F;

            /* patches overlap (stride 16, size 32): merge with a nearby detection */
            int merged = 0;
            for (int k = 0; k < n && !merged; k++) {
                if (fabsf(out[k].dist_m - dz) >= MERGE_DIST_M || fabsf(out[k].lat_m - x) >= MERGE_LAT_M) continue;
                const float w = out[k].conf + p;
                out[k].dist_m = (out[k].dist_m * out[k].conf + dz * p) / w;
                out[k].lat_m = (out[k].lat_m * out[k].conf + x * p) / w;
                if (p > out[k].conf) out[k].conf = p;
                merged = 1;
            }
            if (!merged && n < max) out[n++] = (ojo_detection_t){ dz, x, p };
        }
    return n;
}

void ojo_tracker_init(ojo_tracker_t *t, int min_hits)
{
    memset(t, 0, sizeof *t);
    for (int i = 0; i < OJO_MAX_TRACKS; i++) t->t[i].age = -1;   /* -1 = free slot */
    t->min_hits = min_hits;
}

static int find_track(ojo_tracker_t *t, float ws, float wx)
{
    int best = -1;
    float best_d = 1e9f;
    for (int i = 0; i < OJO_MAX_TRACKS; i++) {
        const ojo_track_t *tr = &t->t[i];
        if (tr->age < 0) continue;
        const float ds = fabsf(tr->route_s - ws), dx = fabsf(tr->x - wx);
        if (ds < MERGE_DIST_M && dx < MERGE_LAT_M && ds + dx < best_d) { best_d = ds + dx; best = i; }
    }
    return best;
}

void ojo_tracker_update(ojo_tracker_t *t, float car_s, const ojo_detection_t *det, int n,
                        ojo_report_fn report, void *ctx)
{
    for (int i = 0; i < OJO_MAX_TRACKS; i++)
        if (t->t[i].age >= 0) t->t[i].age++;

    for (int k = 0; k < n; k++) {
        const float ws = car_s + det[k].dist_m, wx = det[k].lat_m;
        int i = find_track(t, ws, wx);
        if (i < 0) {
            for (int j = 0; j < OJO_MAX_TRACKS && i < 0; j++) if (t->t[j].age < 0) i = j;
            if (i < 0) continue;   /* all slots busy: drop */
            t->t[i] = (ojo_track_t){ .route_s = ws, .x = wx };
        }
        ojo_track_t *tr = &t->t[i];
        /* near detections are more precise: weight them more */
        const float w = 1.f / (1.f + det[k].dist_m * 0.15f);
        if (tr->hits) {
            tr->route_s = (tr->route_s * 0.6f + ws * w) / (0.6f + w);
            tr->x = (tr->x * 0.6f + wx * w) / (0.6f + w);
        }
        tr->hits++;
        tr->age = 0;
        if (det[k].conf > tr->conf) tr->conf = det[k].conf;
    }

    for (int i = 0; i < OJO_MAX_TRACKS; i++) {
        ojo_track_t *tr = &t->t[i];
        if (tr->age < 0) continue;
        const int passed = tr->route_s < car_s + 2.5f;   /* left the camera's view under the car */
        if (!tr->reported && tr->hits >= t->min_hits && (passed || tr->age > 3)) {
            report(ctx, tr->route_s, tr->x, tr->conf);
            tr->reported = 1;
        }
        if (passed || tr->age > 6) tr->age = -1;
    }
}

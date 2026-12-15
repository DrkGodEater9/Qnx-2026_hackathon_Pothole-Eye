#include "ojo/nav.h"

#define POTHOLE_COST_M 60.f   /* one expected pothole is "worth" a 60 m detour */

const uint32_t OJO_ROUTE_A[2] = {1, 2};
const uint32_t OJO_ROUTE_B[2] = {3, 4};

int ojo_nav_ahead(const ojo_potmap_t *m, const ojo_route_t *r, float car_s, float horizon, float min_prob,
                  ojo_alert_t *out, int max)
{
    int n = 0;
    for (int i = 0; i < OJO_MAP_MAX; i++) {
        const ojo_pothole_t *p = &m->p[i];
        if (!p->active || p->x < 0.f) continue;   /* only the car's own lane matters */
        const float prob = ojo_potmap_prob(p);
        if (prob < min_prob) continue;
        for (uint32_t k = 0; k < r->nseg && n < max; k++) {
            if (r->seg_ids[k] != p->seg) continue;
            const float dist = r->seg_start[k] + p->s - car_s;
            if (dist > 0.f && dist <= horizon) out[n++] = (ojo_alert_t){ dist, prob, p->id };
        }
    }
    for (int i = 1; i < n; i++)   /* insertion sort by distance: n is tiny */
        for (int j = i; j > 0 && out[j].dist_m < out[j - 1].dist_m; j--) {
            const ojo_alert_t tmp = out[j];
            out[j] = out[j - 1];
            out[j - 1] = tmp;
        }
    return n;
}

float ojo_nav_route_cost(const ojo_potmap_t *m, const uint32_t *segs, int n)
{
    float cost = n * OJO_SEG_LEN;
    for (int i = 0; i < OJO_MAP_MAX; i++) {
        const ojo_pothole_t *p = &m->p[i];
        if (!p->active) continue;
        for (int k = 0; k < n; k++)
            if (segs[k] == p->seg) cost += POTHOLE_COST_M * ojo_potmap_prob(p);
    }
    return cost;
}

ojo_level_t ojo_nav_level(float dist_m, float speed_mps)
{
    const float t = dist_m / (speed_mps > 0.5f ? speed_mps : 0.5f);   /* seconds to the pothole */
    return t < 3.f ? OJO_LEVEL_DANGER : t < 8.f ? OJO_LEVEL_CAUTION : OJO_LEVEL_NOTICE;
}

const char *ojo_level_name(ojo_level_t l)
{
    static const char *names[] = {"clear", "notice", "caution", "danger"};
    return (unsigned)l < 4 ? names[l] : "?";
}

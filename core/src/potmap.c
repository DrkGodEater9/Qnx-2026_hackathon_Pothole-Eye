#include <math.h>
#include <stdio.h>
#include <string.h>
#include "ojo/potmap.h"

#define LOGODDS_MAX 6.f

void ojo_potmap_init(ojo_potmap_t *m)
{
    memset(m, 0, sizeof *m);
    m->next_id = 1;
}

float ojo_potmap_prob(const ojo_pothole_t *p) { return 1.f / (1.f + expf(-p->logodds)); }
int ojo_potmap_confirmed(const ojo_pothole_t *p) { return p->logodds >= OJO_MAP_CONFIRM; }

int ojo_potmap_hit(ojo_potmap_t *m, uint32_t seg, float s, float x, float conf, uint32_t car)
{
    int best = -1;
    float best_d = OJO_MAP_MERGE_M;
    for (int i = 0; i < OJO_MAP_MAX; i++) {
        const ojo_pothole_t *p = &m->p[i];
        if (!p->active || p->seg != seg) continue;
        const float d = hypotf(p->s - s, (p->x - x) * 2.5f);   /* lateral error is smaller: weight it more */
        if (d < best_d) { best_d = d; best = i; }
    }
    if (best < 0) {
        for (int i = 0; i < OJO_MAP_MAX && best < 0; i++) if (!m->p[i].active) best = i;
        if (best < 0) return -1;
        m->p[best] = (ojo_pothole_t){ .id = m->next_id++, .seg = seg, .s = s, .x = x, .active = 1 };
    }

    ojo_pothole_t *p = &m->p[best];
    const float w = 1.f / (p->hits + 1);   /* running mean of the position */
    p->s += (s - p->s) * w;
    p->x += (x - p->x) * w;
    p->logodds += 0.3f + 1.2f * conf;
    if (p->cars && !(p->cars & (1u << car))) p->logodds += 1.0f;   /* independent confirmation */
    if (p->logodds > LOGODDS_MAX) p->logodds = LOGODDS_MAX;
    p->hits++;
    p->cars |= 1u << car;
    m->version++;
    return (int)p->id;
}

void ojo_potmap_miss(ojo_potmap_t *m, uint32_t id)
{
    for (int i = 0; i < OJO_MAP_MAX; i++) {
        ojo_pothole_t *p = &m->p[i];
        if (!p->active || p->id != id) continue;
        p->logodds -= 1.0f;
        p->misses++;
        if (p->logodds < OJO_MAP_FORGET) p->active = 0;
        m->version++;
        return;
    }
}

int ojo_potmap_count(const ojo_potmap_t *m, int *confirmed)
{
    int n = 0, c = 0;
    for (int i = 0; i < OJO_MAP_MAX; i++)
        if (m->p[i].active) { n++; c += ojo_potmap_confirmed(&m->p[i]); }
    if (confirmed) *confirmed = c;
    return n;
}

/* snprintf that never runs past the buffer */
#define APPEND(...) do { if (o < len) o += snprintf(buf + o, (size_t)(len - o), __VA_ARGS__); } while (0)

int ojo_potmap_format_text(const ojo_potmap_t *m, char *buf, int len)
{
    int o = 0;
    APPEND("# Pothole Eye - fleet pothole map, version %u\n", m->version);
    APPEND("#  id street  s(m)   x(m)  prob  seen  missed  cars  state\n");
    for (int i = 0; i < OJO_MAP_MAX; i++) {
        const ojo_pothole_t *p = &m->p[i];
        if (!p->active) continue;
        APPEND("%4u %6u %6.1f %5.1f  %4.2f %5u %7u  0x%02x  %s\n", p->id, p->seg, p->s, p->x, ojo_potmap_prob(p),
               p->hits, p->misses, p->cars, ojo_potmap_confirmed(p) ? "CONFIRMED" : "possible");
    }
    return o < len ? o : len;
}

int ojo_potmap_format_json(const ojo_potmap_t *m, char *buf, int len)
{
    int o = 0, first = 1;
    APPEND("{\"type\":\"map\",\"version\":%u,\"potholes\":[", m->version);
    for (int i = 0; i < OJO_MAP_MAX; i++) {
        const ojo_pothole_t *p = &m->p[i];
        if (!p->active) continue;
        APPEND("%s{\"id\":%u,\"seg\":%u,\"s\":%.1f,\"x\":%.2f,\"p\":%.3f,\"hits\":%u,\"misses\":%u,\"cars\":%u}",
               first ? "" : ",", p->id, p->seg, p->s, p->x, ojo_potmap_prob(p), p->hits, p->misses, p->cars);
        first = 0;
    }
    APPEND("]}");
    return o < len ? o : len;
}

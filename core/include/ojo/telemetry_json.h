/* JSON messages shared by the QNX services and the PC simulator, so the dashboard sees one format. */
#ifndef OJO_TELEMETRY_JSON_H
#define OJO_TELEMETRY_JSON_H

#include <stdio.h>
#include "ojo/cnn.h"
#include "ojo/nav.h"

typedef struct {
    unsigned car, index, seg, missed, reports;
    int priority;
    float s, route_s, speed;
    double ms, worst_ms, avg_ms;
} ojo_frame_stats_t;

static inline int ojo_json_frame(char *buf, int len, const ojo_frame_stats_t *st, const float prob[OJO_NPATCH],
                                 const ojo_alert_t *ahead, int nahead)
{
    int o = snprintf(buf, (size_t)len,
                     "{\"type\":\"frame\",\"car\":%u,\"i\":%u,\"seg\":%u,\"s\":%.1f,\"rs\":%.1f,\"v\":%.1f,\"ms\":%.2f,"
                     "\"worst\":%.2f,\"avg\":%.2f,\"missed\":%u,\"prio\":%d,\"reports\":%u,\"prob\":[",
                     st->car, st->index, st->seg, st->s, st->route_s, st->speed, st->ms, st->worst_ms, st->avg_ms,
                     st->missed, st->priority, st->reports);
    for (int k = 0; k < OJO_NPATCH && o < len; k++) o += snprintf(buf + o, (size_t)(len - o), "%s%.2f", k ? "," : "", prob[k]);
    if (o < len) o += snprintf(buf + o, (size_t)(len - o), "],\"ahead\":[");
    for (int k = 0; k < nahead && k < 6 && o < len; k++)
        o += snprintf(buf + o, (size_t)(len - o), "%s{\"d\":%.0f,\"p\":%.2f}", k ? "," : "", ahead[k].dist_m, ahead[k].prob);
    if (o < len) o += snprintf(buf + o, (size_t)(len - o), "]}");
    return o;
}

static inline int ojo_json_nav(char *buf, int len, unsigned car, float route_s, float speed, const ojo_alert_t *ahead,
                               int nahead, float cost_a, float cost_b)
{
    const ojo_level_t level = nahead ? ojo_nav_level(ahead[0].dist_m, speed) : OJO_LEVEL_CLEAR;
    return snprintf(buf, (size_t)len,
                    "{\"type\":\"nav\",\"car\":%u,\"rs\":%.1f,\"n\":%d,\"next\":%.0f,\"p\":%.2f,\"level\":\"%s\","
                    "\"cost_a\":%.0f,\"cost_b\":%.0f,\"best\":\"%c\"}",
                    car, route_s, nahead, nahead ? ahead[0].dist_m : -1.f, nahead ? ahead[0].prob : 0.f,
                    ojo_level_name(level), cost_a, cost_b, cost_a <= cost_b ? 'A' : 'B');
}

#endif

/*
 * Navigation helpers on top of the pothole map: what is ahead on my route, how bad is a route,
 * and how urgent is the next pothole.
 */
#ifndef OJO_NAV_H
#define OJO_NAV_H

#include <stdint.h>
#include "ojo/drive.h"
#include "ojo/potmap.h"

typedef struct {
    float dist_m;
    float prob;
    uint32_t id;
} ojo_alert_t;

typedef enum { OJO_LEVEL_CLEAR, OJO_LEVEL_NOTICE, OJO_LEVEL_CAUTION, OJO_LEVEL_DANGER } ojo_level_t;

/* Known potholes in the car's lane within `horizon_m` ahead, sorted by distance. */
int ojo_nav_ahead(const ojo_potmap_t *m, const ojo_route_t *r, float car_route_s, float horizon_m,
                  float min_prob, ojo_alert_t *out, int max);

/* Route cost in "equivalent metres": length plus a penalty per expected pothole. */
float ojo_nav_route_cost(const ojo_potmap_t *m, const uint32_t *segs, int n);

/* Warning level from time-to-pothole. */
ojo_level_t ojo_nav_level(float dist_m, float speed_mps);
const char *ojo_level_name(ojo_level_t l);

/* The two alternative routes the navigator compares (street ids in data/city.json). */
extern const uint32_t OJO_ROUTE_A[2];   /* Carrera 7 + Avenida 68 */
extern const uint32_t OJO_ROUTE_B[2];   /* Calle 26 + Carrera 15 */

#endif

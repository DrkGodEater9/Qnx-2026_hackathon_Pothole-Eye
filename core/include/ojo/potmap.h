/*
 * The fleet's learned pothole map.
 *
 * Every pothole carries a log-odds belief that it exists:
 *   - a sighting adds evidence (more for a confident CNN, a bonus when a *different* car confirms it);
 *   - a car that drives past without seeing it removes evidence;
 *   - below OJO_MAP_FORGET the pothole is dropped (it was probably repaired).
 * Fixed-size, no heap, so it can be saved to disk as a single blob.
 */
#ifndef OJO_POTMAP_H
#define OJO_POTMAP_H

#include <stdint.h>

#define OJO_MAP_MAX 256
#define OJO_MAP_MERGE_M 3.0f    /* reports closer than this belong to the same pothole */
#define OJO_MAP_CONFIRM 2.0f    /* log-odds for "confirmed" (~88 %) */
#define OJO_MAP_FORGET -2.0f

typedef struct {
    uint32_t id, seg;
    float s, x;           /* position on the street (metres along, metres lateral) */
    float logodds;
    uint16_t hits, misses;
    uint32_t cars;        /* bitmask of cars that have seen it */
    int active;
} ojo_pothole_t;

typedef struct {
    ojo_pothole_t p[OJO_MAP_MAX];
    uint32_t next_id;
    uint32_t version;     /* bumped on every change */
} ojo_potmap_t;

void  ojo_potmap_init(ojo_potmap_t *m);
/* Adds a sighting; returns the pothole id (new or merged), or -1 if the map is full. */
int   ojo_potmap_hit(ojo_potmap_t *m, uint32_t seg, float s, float x, float conf, uint32_t car);
/* Adds negative evidence for pothole `id`. */
void  ojo_potmap_miss(ojo_potmap_t *m, uint32_t id);
float ojo_potmap_prob(const ojo_pothole_t *p);
int   ojo_potmap_confirmed(const ojo_pothole_t *p);
int   ojo_potmap_count(const ojo_potmap_t *m, int *confirmed);

/* Human-readable table (served by `cat /dev/potholes`). Returns bytes written. */
int ojo_potmap_format_text(const ojo_potmap_t *m, char *buf, int len);
/* JSON for the dashboard. Returns bytes written. */
int ojo_potmap_format_json(const ojo_potmap_t *m, char *buf, int len);

#endif

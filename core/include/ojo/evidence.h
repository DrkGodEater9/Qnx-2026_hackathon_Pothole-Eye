/*
 * Negative evidence: notices when the car drove past a pothole the map knows about, had it in
 * clear view, and the AI did not see it. Those ids are reported as "missed" to the map, which is
 * how the fleet forgets potholes that were repaired (and false alarms).
 */
#ifndef OJO_EVIDENCE_H
#define OJO_EVIDENCE_H

#include <stdint.h>
#include "ojo/nav.h"

#define OJO_EVIDENCE_IDS 1024           /* ids above this are ignored */
#define OJO_VIEW_NEAR_M 4.f             /* the camera grid sees roughly 4-14 m ahead reliably */
#define OJO_VIEW_FAR_M 14.f
#define OJO_PASSED_M 2.5f
#define OJO_MIN_VIEW_FRAMES 3

typedef struct {
    uint8_t visible[OJO_EVIDENCE_IDS];  /* frames the pothole was in clear view */
    uint8_t seen[OJO_EVIDENCE_IDS];     /* this car reported it */
    uint8_t passed[OJO_EVIDENCE_IDS];
} ojo_evidence_t;

void ojo_evidence_init(ojo_evidence_t *e);
void ojo_evidence_seen(ojo_evidence_t *e, int id);
/* Feed the known potholes ahead (from ojo_nav_ahead) every frame; returns how many ids were
 * written to `missed`. */
int ojo_evidence_update(ojo_evidence_t *e, const ojo_alert_t *ahead, int n, uint32_t *missed, int max);

#endif

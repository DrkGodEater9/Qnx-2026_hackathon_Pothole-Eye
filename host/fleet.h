/*
 * Host-side (no QNX) fleet runner: the same per-frame pipeline as qnx/src/ojo_ai.c, but with the
 * map in-process. Used by the end-to-end test and by the PC simulator that feeds the dashboard.
 */
#ifndef OJO_FLEET_H
#define OJO_FLEET_H

#include "ojo/camera.h"
#include "ojo/detect.h"
#include "ojo/drive.h"
#include "ojo/evidence.h"
#include "ojo/nav.h"
#include "ojo/potmap.h"

#define FLEET_THRESHOLD 0.7f
#define FLEET_MIN_HITS 4
#define FLEET_MAX_AHEAD 24

typedef struct {
    ojo_drive_t drive;
    ojo_tracker_t tracker;
    ojo_evidence_t evidence;
    ojo_potmap_t *map;
    uint32_t next_frame;
    int reports;
    double worst_ms, sum_ms;
} fleet_car_t;

typedef struct {
    ojo_frame_meta_t meta;
    float route_s;
    float prob[OJO_NPATCH];
    ojo_alert_t ahead[FLEET_MAX_AHEAD];
    int nahead;
    double ms;
    uint8_t pixels[OJO_FRAME_W * OJO_FRAME_H];
} fleet_frame_t;

int  fleet_car_open(fleet_car_t *c, const char *path, ojo_potmap_t *map);
/* Processes the next frame. Returns 0, or -1 when the drive is over. */
int  fleet_car_step(fleet_car_t *c, fleet_frame_t *out);
void fleet_car_close(fleet_car_t *c);

#endif

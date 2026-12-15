/*
 * From CNN patch probabilities to potholes in world coordinates.
 *
 * 1. ojo_detect(): positive patches -> metres ahead / lateral offset (flat-ground model),
 *    merging neighbouring patches.
 * 2. ojo_tracker_update(): associates detections across frames in route coordinates and
 *    reports a pothole only after it has been seen in at least `min_hits` frames.
 */
#ifndef OJO_DETECT_H
#define OJO_DETECT_H

#include "ojo/cnn.h"

#define OJO_MAX_DET 16
#define OJO_MAX_TRACKS 32

typedef struct {
    float dist_m;   /* metres ahead of the camera */
    float lat_m;    /* lateral position on the road (0 = centre line, + = right) */
    float conf;     /* CNN probability */
} ojo_detection_t;

int ojo_detect(const float prob[OJO_NPATCH], float threshold, ojo_detection_t *out, int max);

typedef struct {
    float route_s, x, conf;
    int hits, age, reported;
} ojo_track_t;

typedef struct {
    ojo_track_t t[OJO_MAX_TRACKS];
    int min_hits;
} ojo_tracker_t;

/* Called once per confirmed pothole with its best position estimate. */
typedef void (*ojo_report_fn)(void *ctx, float route_s, float x, float conf);

void ojo_tracker_init(ojo_tracker_t *t, int min_hits);
void ojo_tracker_update(ojo_tracker_t *t, float car_route_s, const ojo_detection_t *det, int n,
                        ojo_report_fn report, void *ctx);

#endif

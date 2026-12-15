/*
 * Reader for .drive files: recorded dashboard-camera video with per-frame position.
 *
 * Format (little-endian), written by ml/ojo_ml/city.py:
 *   "OJOB" u32 version=1, u32 width, u32 height, u32 nframes, f32 fps, u32 car_id,
 *   u32 nseg, u32 seg_ids[nseg], f32 seg_start[nseg]
 *   per frame: u32 seg_id, f32 s_in_seg, f32 speed, u8 pixels[width*height]
 */
#ifndef OJO_DRIVE_H
#define OJO_DRIVE_H

#include <stdint.h>
#include <stdio.h>

#define OJO_SEG_LEN 200.0f     /* every street in the simulated city is 200 m long */
#define OJO_MAX_ROUTE 8

/* A car's route: an ordered list of streets ("segments"). */
typedef struct {
    uint32_t nseg;
    uint32_t seg_ids[OJO_MAX_ROUTE];
    float seg_start[OJO_MAX_ROUTE];   /* route distance where each street begins */
} ojo_route_t;

typedef struct {
    FILE *f;
    uint32_t width, height, nframes, car_id;
    float fps;
    ojo_route_t route;
    long data_off;
} ojo_drive_t;

typedef struct {
    uint32_t index;   /* frame number */
    uint32_t seg;     /* current street */
    float s;          /* metres along the current street */
    float speed;      /* m/s */
} ojo_frame_meta_t;

int  ojo_drive_open(ojo_drive_t *d, const char *path);
int  ojo_drive_read(ojo_drive_t *d, uint32_t index, ojo_frame_meta_t *meta, uint8_t *pixels);
void ojo_drive_close(ojo_drive_t *d);

/* Distance from the start of the route for a (street, s) position. */
float ojo_route_s(const ojo_route_t *r, uint32_t seg, float s);
/* Inverse of ojo_route_s(). Returns 0 on success, -1 if outside the route. */
int ojo_route_to_seg(const ojo_route_t *r, float route_s, uint32_t *seg, float *s);

/* Monotonic clock in milliseconds. */
double ojo_now_ms(void);

#endif

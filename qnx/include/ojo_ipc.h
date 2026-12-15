/*
 * Protocol between the QNX services: devctl() commands on the /dev/cameraN and /dev/potholes
 * resource managers. Every devctl() is a microkernel MsgSend(): the client blocks, the server
 * runs at the client's (inherited) priority and replies.
 */
#ifndef OJO_IPC_H
#define OJO_IPC_H

#include <devctl.h>
#include <stdint.h>
#include "ojo/drive.h"
#include "ojo/nav.h"

#define OJO_MAP_PATH "/dev/potholes"

/* Header returned by read() on /dev/cameraN, followed by OJO_FRAME_W * OJO_FRAME_H pixels. */
typedef struct {
    uint32_t index, seg, car_id, nframes;
    float s, speed, route_s, fps;
} ojo_cam_header_t;

/* DCMD_OJO_CAM_STATUS: the car's route and current position. */
typedef struct {
    uint32_t car_id, index;
    ojo_route_t route;
    float route_s, speed;
} ojo_cam_status_t;

/* DCMD_OJO_MAP_HIT: a car saw a pothole. */
typedef struct {
    uint32_t car, seg;
    float s, x, conf;
    int32_t id;   /* out: id of the pothole in the map */
} ojo_map_hit_t;

/* DCMD_OJO_MAP_MISS: a car drove past pothole `id` and did not see it. */
typedef struct {
    uint32_t id;
} ojo_map_miss_t;

/* DCMD_OJO_MAP_QUERY: known potholes ahead on a route, plus the alternative route costs. */
#define OJO_QUERY_MAX 24
typedef struct {
    /* in */
    ojo_route_t route;
    float car_s, horizon_m, min_prob;
    /* out */
    uint32_t n, version;
    ojo_alert_t alerts[OJO_QUERY_MAX];
    float cost_a, cost_b;
} ojo_map_query_t;

#define DCMD_OJO_CAM_STATUS __DIOF(_DCMD_MISC, 0x101, ojo_cam_status_t)
#define DCMD_OJO_MAP_HIT    __DIOTF(_DCMD_MISC, 0x201, ojo_map_hit_t)
#define DCMD_OJO_MAP_MISS   __DIOT(_DCMD_MISC, 0x202, ojo_map_miss_t)
#define DCMD_OJO_MAP_QUERY  __DIOTF(_DCMD_MISC, 0x203, ojo_map_query_t)

#endif

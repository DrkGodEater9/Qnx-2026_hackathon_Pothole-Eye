/*
 * Fire-and-forget UDP telemetry to the dashboard.
 * Destination from OJO_HOST (default 10.0.2.2, the host as seen from QEMU user networking)
 * and OJO_PORT (default 5005). A packet is one JSON line, optionally followed by '\n' and a
 * binary payload (a camera frame).
 */
#ifndef OJO_TELEMETRY_H
#define OJO_TELEMETRY_H

#include <stddef.h>

int  ojo_telemetry_open(void);
void ojo_telemetry_send(const char *json, const void *payload, size_t payload_len);

#endif

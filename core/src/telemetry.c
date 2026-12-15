#include <arpa/inet.h>
#include <netinet/in.h>
#include <stdlib.h>
#include <string.h>
#include <sys/socket.h>
#include <unistd.h>
#include "ojo/telemetry.h"

static int sock = -1;
static struct sockaddr_in dst;

int ojo_telemetry_open(void)
{
    const char *host = getenv("OJO_HOST"), *port = getenv("OJO_PORT");
    sock = socket(AF_INET, SOCK_DGRAM, 0);
    if (sock < 0) return -1;
    memset(&dst, 0, sizeof dst);
    dst.sin_family = AF_INET;
    dst.sin_port = htons(port ? (uint16_t)atoi(port) : 5005);
    if (inet_pton(AF_INET, host ? host : "10.0.2.2", &dst.sin_addr) != 1) {
        close(sock);
        sock = -1;
        return -1;
    }
    return 0;
}

void ojo_telemetry_send(const char *json, const void *payload, size_t payload_len)
{
    static char pkt[65000];
    if (sock < 0) return;
    size_t n = strlen(json);
    if (n >= sizeof pkt) return;
    if (n + 1 + payload_len > sizeof pkt) payload_len = 0;
    memcpy(pkt, json, n);
    if (payload_len) {
        pkt[n++] = '\n';
        memcpy(pkt + n, payload, payload_len);
        n += payload_len;
    }
    /* best effort: if nobody listens, the packet is simply dropped */
    sendto(sock, pkt, n, 0, (const struct sockaddr *)&dst, sizeof dst);
}

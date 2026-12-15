#include <string.h>
#include "ojo/evidence.h"

void ojo_evidence_init(ojo_evidence_t *e) { memset(e, 0, sizeof *e); }

void ojo_evidence_seen(ojo_evidence_t *e, int id)
{
    if (id > 0 && id < OJO_EVIDENCE_IDS) e->seen[id] = 1;
}

int ojo_evidence_update(ojo_evidence_t *e, const ojo_alert_t *ahead, int n, uint32_t *missed, int max)
{
    int nm = 0;
    for (int k = 0; k < n; k++) {
        const uint32_t id = ahead[k].id;
        if (id >= OJO_EVIDENCE_IDS || e->passed[id]) continue;
        if (ahead[k].dist_m > OJO_VIEW_NEAR_M && ahead[k].dist_m < OJO_VIEW_FAR_M && e->visible[id] < 255) e->visible[id]++;
        if (ahead[k].dist_m < OJO_PASSED_M) {
            e->passed[id] = 1;
            if (e->visible[id] >= OJO_MIN_VIEW_FRAMES && !e->seen[id] && nm < max) missed[nm++] = id;
        }
    }
    return nm;
}

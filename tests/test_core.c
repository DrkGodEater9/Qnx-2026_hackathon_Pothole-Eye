/* Unit tests for the portable core: route math, detection geometry, tracker, map learning, navigation. */
#include <math.h>
#include <stdio.h>
#include <string.h>
#include "ojo/detect.h"
#include "ojo/nav.h"
#include "ojo/potmap.h"

static int failures, checks;
#define CHECK(cond) do { checks++; if (!(cond)) { failures++; printf("  FAIL %s:%d: %s\n", __FILE__, __LINE__, #cond); } } while (0)
#define NEAR(a, b, tol) CHECK(fabsf((float)(a) - (float)(b)) <= (tol))

static ojo_route_t route3(void)
{
    ojo_route_t r = { .nseg = 3, .seg_ids = {0, 1, 2}, .seg_start = {0.f, 200.f, 400.f} };
    return r;
}

static void test_route(void)
{
    ojo_route_t r = route3();
    uint32_t seg;
    float s;
    NEAR(ojo_route_s(&r, 1, 50.f), 250.f, 1e-4f);
    CHECK(ojo_route_to_seg(&r, 450.f, &seg, &s) == 0 && seg == 2);
    NEAR(s, 50.f, 1e-4f);
    CHECK(ojo_route_to_seg(&r, 650.f, &seg, &s) == -1);
}

static void test_detect_geometry(void)
{
    float prob[OJO_NPATCH] = {0};
    prob[3 * OJO_GRID_COLS + 6] = 0.9f;   /* bottom row, just right of centre */
    ojo_detection_t d[OJO_MAX_DET];
    CHECK(ojo_detect(prob, 0.5f, d, OJO_MAX_DET) == 1);
    /* row centre v = 112 -> dz = 160 * 1.3 / 76.5 */
    NEAR(d[0].dist_m, 160.f * 1.3f / 76.5f, 1e-3f);
    CHECK(d[0].lat_m > OJO_CAM_EGO_X);

    prob[3 * OJO_GRID_COLS + 7] = 0.8f;   /* overlapping neighbour merges */
    CHECK(ojo_detect(prob, 0.5f, d, OJO_MAX_DET) == 1);
    CHECK(ojo_detect(prob, 0.95f, d, OJO_MAX_DET) == 0);
}

static int reports;
static float last_s;
static void on_report(void *ctx, float s, float x, float conf) { (void)ctx; (void)x; (void)conf; reports++; last_s = s; }

static void test_tracker(void)
{
    ojo_tracker_t t;
    ojo_tracker_init(&t, 4);
    reports = 0;
    /* a pothole fixed at route 100 m, car approaching at 1.1 m per frame */
    for (int i = 0; i < 100; i++) {
        const float car = 80.f + 1.1f * i, ahead = 100.f - car;
        ojo_detection_t d = { ahead, 2.f, 0.9f };
        ojo_tracker_update(&t, car, &d, (ahead > 3.f && ahead < 15.f) ? 1 : 0, on_report, NULL);
    }
    CHECK(reports == 1);
    NEAR(last_s, 100.f, 0.5f);

    /* a one-frame flicker is never reported */
    ojo_tracker_init(&t, 4);
    reports = 0;
    ojo_detection_t d = { 10.f, 1.f, 0.99f };
    ojo_tracker_update(&t, 0.f, &d, 1, on_report, NULL);
    for (int i = 1; i < 20; i++) ojo_tracker_update(&t, 1.1f * i, NULL, 0, on_report, NULL);
    CHECK(reports == 0);
}

static void test_map_learning(void)
{
    ojo_potmap_t m;
    ojo_potmap_init(&m);
    const int id = ojo_potmap_hit(&m, 1, 50.f, 2.f, 0.9f, 0);
    CHECK(id == 1);
    CHECK(!ojo_potmap_confirmed(&m.p[0]));                       /* one car is not enough */
    CHECK(ojo_potmap_hit(&m, 1, 51.f, 2.1f, 0.9f, 1) == id);     /* nearby report merges */
    CHECK(ojo_potmap_confirmed(&m.p[0]));                        /* second car confirms */
    NEAR(m.p[0].s, 50.5f, 1e-3f);
    CHECK(ojo_potmap_hit(&m, 1, 80.f, 2.f, 0.9f, 0) != id);      /* far away: new pothole */
    CHECK(ojo_potmap_hit(&m, 2, 50.f, 2.f, 0.9f, 0) != id);      /* other street: new pothole */

    for (int i = 0; i < 10; i++) ojo_potmap_miss(&m, (uint32_t)id);  /* repaired: forgotten */
    int confirmed;
    CHECK(ojo_potmap_count(&m, &confirmed) == 2 && confirmed == 0);

    char buf[4096];
    CHECK(ojo_potmap_format_text(&m, buf, sizeof buf) > 0 && strstr(buf, "possible"));
    CHECK(ojo_potmap_format_json(&m, buf, sizeof buf) > 0 && buf[strlen(buf) - 1] == '}');
    CHECK(ojo_potmap_format_json(&m, buf, 16) <= 16);            /* never overflows */
}

static void test_nav(void)
{
    ojo_potmap_t m;
    ojo_potmap_init(&m);
    ojo_route_t r = route3();
    ojo_potmap_hit(&m, 1, 120.f, 2.f, 1.f, 0);    /* right lane, 320 m along the route */
    ojo_potmap_hit(&m, 1, 20.f, 2.f, 1.f, 0);     /* right lane, 220 m */
    ojo_potmap_hit(&m, 1, 60.f, -2.f, 1.f, 0);    /* opposite lane: ignored */
    ojo_alert_t a[8];
    const int n = ojo_nav_ahead(&m, &r, 100.f, 250.f, 0.5f, a, 8);
    CHECK(n == 2);
    NEAR(a[0].dist_m, 120.f, 1e-3f);
    CHECK(a[0].dist_m < a[1].dist_m);
    CHECK(ojo_nav_route_cost(&m, OJO_ROUTE_A, 2) > ojo_nav_route_cost(&m, OJO_ROUTE_B, 2));
    CHECK(ojo_nav_level(20.f, 10.f) == OJO_LEVEL_DANGER);
    CHECK(ojo_nav_level(50.f, 10.f) == OJO_LEVEL_CAUTION);
    CHECK(ojo_nav_level(200.f, 10.f) == OJO_LEVEL_NOTICE);
}

int main(void)
{
    test_route();
    test_detect_geometry();
    test_tracker();
    test_map_learning();
    test_nav();
    printf("core unit tests: %d/%d checks passed -> %s\n", checks - failures, checks, failures ? "FAIL" : "PASS");
    return failures != 0;
}

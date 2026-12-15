/* End-to-end test without QNX: drives every car through the full pipeline and writes the learned map.
 * usage: test_pipeline map.json car0.drive [car1.drive ...]   (then: python3 tests/eval_map.py) */
#include <stdio.h>
#include "../host/fleet.h"

int main(int argc, char **argv)
{
    if (argc < 3) { fprintf(stderr, "usage: %s map.json car.drive...\n", argv[0]); return 2; }
    static ojo_potmap_t map;
    static fleet_frame_t frame;
    static char buf[65536];
    ojo_potmap_init(&map);

    for (int a = 2; a < argc; a++) {
        fleet_car_t car;
        if (fleet_car_open(&car, argv[a], &map)) { perror(argv[a]); return 1; }
        while (fleet_car_step(&car, &frame) == 0) {}
        printf("car %u: %u frames, %d potholes reported, AI %.1f ms avg / %.1f ms worst\n", car.drive.car_id,
               car.next_frame, car.reports, car.sum_ms / car.next_frame, car.worst_ms);
        fleet_car_close(&car);
    }
    ojo_potmap_format_text(&map, buf, sizeof buf);
    fputs(buf, stdout);
    printf("route cost A (Carrera 7 + Av. 68) = %.0f, B (Calle 26 + Carrera 15) = %.0f\n",
           ojo_nav_route_cost(&map, OJO_ROUTE_A, 2), ojo_nav_route_cost(&map, OJO_ROUTE_B, 2));

    FILE *f = fopen(argv[1], "w");
    if (!f) { perror(argv[1]); return 1; }
    ojo_potmap_format_json(&map, buf, sizeof buf);
    fputs(buf, f);
    fclose(f);
    return 0;
}

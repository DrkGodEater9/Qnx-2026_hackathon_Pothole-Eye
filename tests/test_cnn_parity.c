/* The C CNN must match PyTorch (tests/fixtures/cnn_vectors.bin, written by ojo_ml.train). Also times a frame. */
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include "ojo/cnn.h"
#include "ojo/drive.h"

#define TOLERANCE 1e-3f   /* float32 summation order differs from PyTorch */

int main(int argc, char **argv)
{
    const char *path = argc > 1 ? argv[1] : "tests/fixtures/cnn_vectors.bin";
    FILE *f = fopen(path, "rb");
    if (!f) { perror(path); return 2; }
    int n;
    if (fread(&n, 4, 1, f) != 1 || n <= 0) return 2;
    uint8_t *x = malloc((size_t)n * OJO_PATCH * OJO_PATCH);
    float *ref = malloc((size_t)n * sizeof *ref);
    if (fread(x, OJO_PATCH * OJO_PATCH, (size_t)n, f) != (size_t)n || fread(ref, 4, (size_t)n, f) != (size_t)n) return 2;
    fclose(f);

    float max_err = 0.f;
    int agree = 0;
    for (int i = 0; i < n; i++) {
        const float p = ojo_cnn_patch(x + i * OJO_PATCH * OJO_PATCH, OJO_PATCH);
        const float e = fabsf(p - ref[i]);
        if (e > max_err) max_err = e;
        agree += (p > 0.5f) == (ref[i] > 0.5f);
    }

    static uint8_t frame[OJO_FRAME_W * OJO_FRAME_H];
    float prob[OJO_NPATCH];
    const double t0 = ojo_now_ms();
    for (int k = 0; k < 20; k++) ojo_cnn_frame(frame, prob);
    const double ms = (ojo_now_ms() - t0) / 20;

    printf("cnn parity: %d patches, max |C - PyTorch| = %.2e, decisions agree %d/%d -> %s\n",
           n, max_err, agree, n, (max_err < TOLERANCE && agree == n) ? "PASS" : "FAIL");
    printf("cnn timing: %.2f ms per frame (%d patches)\n", ms, OJO_NPATCH);
    free(x);
    free(ref);
    return (max_err < TOLERANCE && agree == n) ? 0 : 1;
}

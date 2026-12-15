#include <math.h>
#include "ojo/cnn.h"
#include "ojo/cnn_weights.h"

const int OJO_GRID_Y[OJO_GRID_ROWS] = {48, 64, 80, 96};

/* 3x3 convolution (padding 1) + ReLU + 2x2 max-pool. in: [cin][n][n] -> out: [cout][n/2][n/2]. */
static void conv_relu_pool(const float *in, int cin, int n, const float *w, const float *b, int cout, float *out)
{
    const int h = n / 2;
    for (int o = 0; o < cout; o++)
        for (int y = 0; y < h; y++)
            for (int x = 0; x < h; x++) {
                float best = 0.f;   /* ReLU before max == max(0, ...) */
                for (int dy = 0; dy < 2; dy++)
                    for (int dx = 0; dx < 2; dx++) {
                        const int yy = 2 * y + dy, xx = 2 * x + dx;
                        float acc = b[o];
                        for (int c = 0; c < cin; c++) {
                            const float *ip = in + c * n * n;
                            const float *wp = w + (o * cin + c) * 9;
                            for (int ky = -1; ky <= 1; ky++) {
                                const int iy = yy + ky;
                                if (iy < 0 || iy >= n) continue;
                                for (int kx = -1; kx <= 1; kx++) {
                                    const int ix = xx + kx;
                                    if (ix < 0 || ix >= n) continue;
                                    acc += ip[iy * n + ix] * wp[(ky + 1) * 3 + kx + 1];
                                }
                            }
                        }
                        if (acc > best) best = acc;
                    }
                out[(o * h + y) * h + x] = best;
            }
}

float ojo_cnn_patch(const uint8_t *patch, int stride)
{
    float in[OJO_PATCH * OJO_PATCH], a1[8 * 16 * 16], a2[16 * 8 * 8], a3[16 * 4 * 4], f1[32];
    float sum = 0.f, sq = 0.f;

    for (int y = 0; y < OJO_PATCH; y++)
        for (int x = 0; x < OJO_PATCH; x++) {
            const float v = patch[y * stride + x] / 255.f;
            in[y * OJO_PATCH + x] = v;
            sum += v;
            sq += v * v;
        }
    /* per-patch standardisation: robust to day/night brightness */
    const float n = OJO_PATCH * OJO_PATCH, mean = sum / n, var = sq / n - mean * mean;
    const float sd = sqrtf(var > 0.f ? var : 0.f) + 0.05f;
    for (int i = 0; i < OJO_PATCH * OJO_PATCH; i++) in[i] = (in[i] - mean) / sd;

    conv_relu_pool(in, 1, 32, OJO_C1_W, OJO_C1_B, 8, a1);
    conv_relu_pool(a1, 8, 16, OJO_C2_W, OJO_C2_B, 16, a2);
    conv_relu_pool(a2, 16, 8, OJO_C3_W, OJO_C3_B, 16, a3);
    for (int j = 0; j < 32; j++) {
        float acc = OJO_F1_B[j];
        for (int i = 0; i < 256; i++) acc += a3[i] * OJO_F1_W[j * 256 + i];
        f1[j] = acc > 0.f ? acc : 0.f;
    }
    float z = OJO_F2_B[0];
    for (int i = 0; i < 32; i++) z += f1[i] * OJO_F2_W[i];
    return 1.f / (1.f + expf(-z));
}

void ojo_cnn_frame(const uint8_t *frame, float prob[OJO_NPATCH])
{
    for (int r = 0; r < OJO_GRID_ROWS; r++)
        for (int c = 0; c < OJO_GRID_COLS; c++)
            prob[r * OJO_GRID_COLS + c] = ojo_cnn_patch(frame + OJO_GRID_Y[r] * OJO_FRAME_W + ojo_grid_x(c), OJO_FRAME_W);
}

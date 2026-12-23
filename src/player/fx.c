// See fx.h. A low shelf at 110 Hz (up to 12 dB), a small Schroeder reverb after Freeverb (four combs, two all-passes a
// side), a gain, and a limiter behind all of it.
#include <math.h>
#include <string.h>
#include "fx.h"

#define TOP 32000.0f                       /* the limiter's ceiling */
#ifndef M_PI
#define M_PI 3.14159265358979323846
#endif

static const int COMB[4] = { 1214, 1293, 1390, 1476 }, PASS[2] = { 605, 480 };
#define SPREAD 25                          /* the right side's lines are longer by this */
static float g_comb[2][4][1476 + SPREAD], g_low[2][4], g_pass[2][2][605 + SPREAD];
static int g_ci[2][4], g_pi[2][2];

static float room(int side, float in) {
    float sum = 0;
    for (int i = 0; i < 4; i++) {
        float *c = &g_comb[side][i][g_ci[side][i]], y = *c;
        g_low[side][i] = y * 0.7f + g_low[side][i] * 0.3f;
        *c = in + g_low[side][i] * 0.86f;
        if (++g_ci[side][i] >= COMB[i] + side * SPREAD) g_ci[side][i] = 0;
        sum += y;
    }
    for (int i = 0; i < 2; i++) {
        float *p = &g_pass[side][i][g_pi[side][i]], y = *p;
        *p = sum + y * 0.5f;
        if (++g_pi[side][i] >= PASS[i] + side * SPREAD) g_pi[side][i] = 0;
        sum = y - sum;
    }
    return sum;
}

void fx_run(float *st, int n, const struct fx_set *s) {
    static int bass, wet;                  /* what the state below belongs to */
    static float b0, b1, b2, a1, a2, x1[2], x2[2], y1[2], y2[2], hold = 1;
    if (s->bass != bass) {                 /* the shelf's coefficients (RBJ, slope 1) */
        if (!bass) memset(x1, 0, sizeof x1), memset(x2, 0, sizeof x2), memset(y1, 0, sizeof y1), memset(y2, 0, sizeof y2);
        bass = s->bass;
        double A = pow(10, bass * 0.12 / 40), w = 2 * M_PI * 110 / 48000, c = cos(w), q = 2 * sqrt(A) * sin(w) / 2 * sqrt(2);
        double a0 = (A + 1) + (A - 1) * c + q;
        b0 = (float)(A * ((A + 1) - (A - 1) * c + q) / a0);
        b1 = (float)(2 * A * ((A - 1) - (A + 1) * c) / a0);
        b2 = (float)(A * ((A + 1) - (A - 1) * c - q) / a0);
        a1 = (float)(-2 * ((A - 1) + (A + 1) * c) / a0);
        a2 = (float)(((A + 1) + (A - 1) * c - q) / a0);
    }
    if (s->reverb && !wet) {               /* no echo of what played when it was last on */
        memset(g_comb, 0, sizeof g_comb);
        memset(g_pass, 0, sizeof g_pass);
        memset(g_low, 0, sizeof g_low);
    }
    wet = s->reverb;
    if (!bass && !wet && s->boost == 1 && hold > 0.999f) return;
    for (int i = 0; i < n; i++) {
        float *f = st + 2 * i;
        for (int c = 0; bass && c < 2; c++) {
            float x = f[c], y = b0 * x + b1 * x1[c] + b2 * x2[c] - a1 * y1[c] - a2 * y2[c] + 1e-9f;   /* never a denormal */
            x2[c] = x1[c]; x1[c] = x; y2[c] = y1[c]; y1[c] = y;
            f[c] = y;
        }
        if (wet) {
            float in = (f[0] + f[1]) * 0.045f + 1e-9f, w = (float)wet / 100;
            f[0] += room(0, in) * w;
            f[1] += room(1, in) * w;
        }
        f[0] *= s->boost;
        f[1] *= s->boost;
        float a = fabsf(f[0]), b = fabsf(f[1]), top = a > b ? a : b;
        hold += (1 - hold) * 0.0001f;      /* back in about 0.2 s */
        if (top * hold > TOP) hold = TOP / top;
        f[0] *= hold;
        f[1] *= hold;
    }
}

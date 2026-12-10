// Streaming sample-rate converter to 48 kHz, see resampler.h.
//
// Filter design, in units of the lower of the two rates: 2 x ZERO_CROSSINGS taps of a sinc with its cut-off at
// CUTOFF, shaped by a Kaiser window of KAISER_BETA. Beta 9 gives about 90 dB of stop-band attenuation; with 96 taps
// the transition band is about 0.06 wide, so it runs from 0.44 to 0.50: flat to 19.4 kHz for 44.1 kHz input, and
// nothing above the lower Nyquist frequency gets through. When the input rate is higher than 48 kHz the kernel is
// stretched by in / 48000, so the cut-off follows the output's Nyquist frequency.
#include <math.h>
#include <stdlib.h>
#include <string.h>
#include "resampler.h"

#define ZERO_CROSSINGS 48
#define CUTOFF 0.47
#define KAISER_BETA 9.0
#define RESAMPLER_PHASES 512

static double bessel_i0(double x) {
    double sum = 1, term = 1;
    for (int k = 1; k < 100; k++) {
        term *= (x / (2.0 * k)) * (x / (2.0 * k));
        sum += term;
        if (term < sum * 1e-16) break;
    }
    return sum;
}

static unsigned gcd(unsigned a, unsigned b) {
    while (b) { unsigned t = a % b; a = b; b = t; }
    return a;
}

int resampler_open(struct resampler *r, unsigned rate) {
    memset(r, 0, sizeof *r);
    if (rate < 8000 || rate > 192000) return -1;
    unsigned g = gcd(rate, RESAMPLER_OUT_RATE);
    r->step_num = rate / g;
    r->step_den = RESAMPLER_OUT_RATE / g;
    if (rate == RESAMPLER_OUT_RATE) return 0;

    double scale = rate > RESAMPLER_OUT_RATE ? (double)RESAMPLER_OUT_RATE / rate : 1.0;   /* lower rate / input rate */
    double reach = ZERO_CROSSINGS / scale;                                                 /* in input frames */
    r->half = (unsigned)ceil(reach);
    size_t taps = 2 * (size_t)r->half;
    r->table = malloc(sizeof(float) * taps * (RESAMPLER_PHASES + 1));
    if (!r->table) return -1;
    double norm = bessel_i0(KAISER_BETA), bw = 2 * CUTOFF * scale;
    for (unsigned p = 0; p <= RESAMPLER_PHASES; p++) {
        float *row = r->table + p * taps;
        double total = 0;
        for (size_t k = 0; k < taps; k++) {
            double d = (double)p / RESAMPLER_PHASES + (r->half - 1.0) - (double)k;   /* read position minus tap */
            double u = d / reach, v = 0;
            if (fabs(u) < 1) {
                double x = M_PI * bw * d;
                v = (x == 0 ? 1 : sin(x) / x) * bessel_i0(KAISER_BETA * sqrt(1 - u * u)) / norm;
            }
            row[k] = (float)v;
            total += v;
        }
        for (size_t k = 0; k < taps; k++) row[k] = (float)(row[k] / total);   /* unit gain at 0 Hz in every phase */
    }
    return 0;
}

void resampler_close(struct resampler *r) {
    free(r->table);
    free(r->buf);
    memset(r, 0, sizeof *r);
}

/* Drops what no later output reads and makes room for `more` frames. 0 when memory ran out. */
static int make_room(struct resampler *r, size_t more) {
    size_t keep_from = !r->started ? 0 : r->half ? r->pos - (r->half - 1) : r->pos;
    if (keep_from) {
        memmove(r->buf, r->buf + 2 * keep_from, sizeof(float) * 2 * (r->len - keep_from));
        r->len -= keep_from;
        r->pos -= keep_from;
    }
    if (r->len + more <= r->cap) return 1;
    size_t cap = r->cap ? r->cap : 4096;
    while (cap < r->len + more) cap *= 2;
    float *b = realloc(r->buf, sizeof(float) * 2 * cap);
    if (!b) return 0;
    r->buf = b;
    r->cap = cap;
    return 1;
}

static void append(struct resampler *r, float left, float right, size_t times) {
    for (; times; times--, r->len++) {
        r->buf[2 * r->len] = left;
        r->buf[2 * r->len + 1] = right;
    }
}

void resampler_write(struct resampler *r, const int16_t *in, size_t frames, unsigned channels) {
    if (!frames || !channels || r->finished) return;
    size_t lead = r->started ? 0 : (r->half ? r->half - 1 : 0);
    if (!make_room(r, frames + lead)) return;
    float second = channels > 1 ? in[1] : in[0];
    if (!r->started) {             /* the filter's history before the first frame: that frame, so it starts without a step */
        append(r, in[0], second, lead);
        r->pos = lead;
        r->started = 1;
    }
    for (size_t f = 0; f < frames; f++) {
        const int16_t *s = in + f * channels;
        append(r, s[0], channels > 1 ? s[1] : s[0], 1);
    }
}

void resampler_finish(struct resampler *r) {
    if (!r->started || r->finished) return;
    r->finished = 1;
    if (!r->half || !make_room(r, r->half)) return;
    append(r, r->buf[2 * r->len - 2], r->buf[2 * r->len - 1], r->half);   /* the future after the last frame: that frame */
}

size_t resampler_read(struct resampler *r, float *out, size_t max) {
    size_t n = 0;
    if (!r->half) {
        n = r->len - r->pos < max ? r->len - r->pos : max;
        memcpy(out, r->buf + 2 * r->pos, sizeof(float) * 2 * n);
        r->pos += n;
        return n;
    }
    size_t taps = 2 * (size_t)r->half;
    for (; n < max && r->pos + r->half < r->len; n++) {
        double at = (double)r->frac * RESAMPLER_PHASES / r->step_den;
        unsigned phase = (unsigned)at;
        float w = (float)(at - phase);
        const float *c0 = r->table + phase * taps, *c1 = c0 + taps;
        const float *x = r->buf + 2 * (r->pos - (r->half - 1));
        float left = 0, right = 0;
        for (size_t k = 0; k < taps; k++) {
            float c = c0[k] + w * (c1[k] - c0[k]);
            left += x[2 * k] * c;
            right += x[2 * k + 1] * c;
        }
        out[2 * n] = left;
        out[2 * n + 1] = right;
        r->frac += r->step_num;
        r->pos += r->frac / r->step_den;
        r->frac %= r->step_den;
    }
    return n;
}

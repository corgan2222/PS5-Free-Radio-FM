// The resampler: tones keep their level and frequency, what lies above the output's Nyquist frequency stays out, the
// output length follows the ratio, and chunked input gives the same output as one call.
//   cc -O2 -Isrc/player -o resampler_test tests/resampler_test.c src/player/resampler.c -lm && ./resampler_test
#include <assert.h>
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include "resampler.h"

#define AMP 10000.0

static int16_t *tone(unsigned rate, double hz, size_t frames, unsigned channels) {
    int16_t *s = malloc(sizeof *s * frames * channels);
    for (size_t i = 0; i < frames; i++)
        for (unsigned c = 0; c < channels; c++) s[i * channels + c] = (int16_t)lrint(AMP * sin(2 * M_PI * hz * i / rate));
    return s;
}

/* Feeds `in` in chunks of `chunk` frames (0: all at once) and returns the output; its frame count in *out_frames. */
static float *convert(unsigned rate, const int16_t *in, size_t frames, unsigned channels, size_t chunk, size_t *out_frames) {
    struct resampler r;
    assert(!resampler_open(&r, rate));
    size_t cap = frames * 48000 / rate + 4096, n = 0;
    float *out = malloc(sizeof *out * 2 * cap);
    unsigned seed = 7;
    for (size_t at = 0; at < frames;) {
        size_t k = chunk ? 1 + (seed = seed * 1103515245u + 12345u) / 65536 % chunk : frames - at;   /* uneven chunks */
        if (k > frames - at) k = frames - at;
        resampler_write(&r, in + at * channels, k, channels);
        at += k;
        for (size_t got; (got = resampler_read(&r, out + 2 * n, cap - n)) > 0;) n += got;
    }
    resampler_finish(&r);
    for (size_t got; (got = resampler_read(&r, out + 2 * n, cap - n)) > 0;) n += got;
    resampler_close(&r);
    *out_frames = n;
    return out;
}

/* The level of `hz` in the middle half of the left channel, Hann-windowed, relative to AMP in dB. */
static double level_db(const float *out, size_t frames, double hz) {
    double re = 0, im = 0, wsum = 0;
    size_t from = frames / 4, n = frames / 2;
    for (size_t i = 0; i < n; i++) {
        double w = 0.5 - 0.5 * cos(2 * M_PI * i / (n - 1)), t = 2 * M_PI * hz * (from + i) / 48000.0;
        re += w * out[2 * (from + i)] * cos(t);
        im += w * out[2 * (from + i)] * sin(t);
        wsum += w;
    }
    return 20 * log10(2 * sqrt(re * re + im * im) / wsum / AMP);
}

/* Everything in the middle half of the left channel, as a level relative to a full tone of AMP, in dB. */
static double rms_db(const float *out, size_t frames) {
    double sum = 0;
    size_t from = frames / 4, n = frames / 2;
    for (size_t i = 0; i < n; i++) sum += (double)out[2 * (from + i)] * out[2 * (from + i)];
    return 20 * log10(sqrt(sum / n) / (AMP / sqrt(2)));
}

static void check_tone(unsigned rate, double hz, unsigned channels) {
    size_t frames = rate, n;
    int16_t *in = tone(rate, hz, frames, channels);
    float *out = convert(rate, in, frames, channels, 0, &n);
    double db = level_db(out, n, hz);
    printf("%6u Hz in, %5.0f Hz tone, %u ch: %.4f dB, %zu frames out\n", rate, hz, channels, db, n);
    assert(fabs(db) < 0.2);
    assert(labs((long)n - (long)(frames * 48000 / rate)) <= 2);
    for (size_t i = 0; i < n; i++) assert(out[2 * i] == out[2 * i + 1]);   /* mono goes to both sides */
    free(in);
    free(out);
}

int main(void) {
    struct resampler r;
    assert(resampler_open(&r, 7999) && resampler_open(&r, 192001));
    assert(!resampler_open(&r, 8000)); resampler_close(&r);
    assert(!resampler_open(&r, 192000)); resampler_close(&r);

    check_tone(44100, 1000, 2);
    check_tone(44100, 15000, 2);
    check_tone(44100, 15000, 1);
    check_tone(32000, 12000, 2);
    check_tone(22050, 5000, 1);
    check_tone(96000, 10000, 2);
    check_tone(8000, 1000, 1);

    {   /* above the output's Nyquist frequency: 30 kHz at 96 kHz would fold to 18 kHz */
        size_t n;
        int16_t *in = tone(96000, 30000, 96000, 2);
        float *out = convert(96000, in, 96000, 2, 0, &n);
        double db = rms_db(out, n);
        printf(" 96000 Hz in, 30000 Hz tone: %.1f dB left\n", db);
        assert(db < -70);
        free(in);
        free(out);
    }

    {   /* upsampling: a 20 kHz tone at 44.1 kHz leaves no image at 24.1 kHz - 20 kHz mirrored on the input's Nyquist */
        size_t n;
        int16_t *in = tone(44100, 20000, 44100, 2);
        float *out = convert(44100, in, 44100, 2, 0, &n);
        double tone_db = level_db(out, n, 20000), image_db = level_db(out, n, 23900);   /* 24.1 kHz folds to 23.9 */
        printf(" 44100 Hz in, 20000 Hz tone: %.2f dB, image %.1f dB\n", tone_db, image_db);
        assert(fabs(tone_db) < 1 && image_db < -80);
        free(in);
        free(out);
    }

    {   /* chunks of uneven size give the same samples as one call */
        static const unsigned rates[] = { 44100, 22050, 96000, 48000, 11025, 192000 };
        for (size_t i = 0; i < sizeof rates / sizeof *rates; i++) {
            unsigned rate = rates[i];
            size_t frames = rate / 2, n1, n2;
            int16_t *in = tone(rate, 997, frames, 2);
            for (size_t f = 0; f < frames; f++) in[2 * f + 1] = (int16_t)(f * 37 % 2000 - 1000);   /* the sides differ */
            float *a = convert(rate, in, frames, 2, 0, &n1), *b = convert(rate, in, frames, 2, 300, &n2);
            assert(n1 == n2);
            double worst = 0;
            for (size_t k = 0; k < 2 * n1; k++) worst = fmax(worst, fabs(a[k] - b[k]));
            printf("%6u Hz in chunks: %zu frames, largest difference %g\n", rate, n2, worst);
            assert(worst < 1e-3);
            if (rate == 48000) for (size_t k = 0; k < 2 * frames; k++) assert(a[k] == in[k]);   /* 48 kHz is copied */
            free(in);
            free(a);
            free(b);
        }
    }
    puts("resampler ok");
    return 0;
}

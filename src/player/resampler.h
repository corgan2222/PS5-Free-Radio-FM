/* Streaming sample-rate converter to 48 kHz stereo float.
 *
 * Input: int16 frames, mono or stereo, at 8 to 192 kHz. Output: 48 kHz stereo float in int16 scale (the caller clamps).
 * The filter is a Kaiser-windowed sinc whose pass band ends just below the lower of the two Nyquist frequencies and
 * whose stop band (at least 80 dB down) begins there, kept as a polyphase table with linear interpolation between
 * neighbouring phases. The read position advances by an exact fraction, so it never drifts. 48 kHz input is copied.
 *
 * Use: resampler_open, then resampler_write and resampler_read in turn (read until it returns 0), resampler_finish
 * after the last write to get the tail, resampler_close. Splitting the input into chunks does not change the output. */
#pragma once
#include <stddef.h>
#include <stdint.h>

#define RESAMPLER_OUT_RATE 48000u

struct resampler {
    unsigned step_num, step_den; /* input frames per output frame: step_num / step_den */
    unsigned frac;               /* position between buf frames pos and pos + 1, in 1 / step_den */
    unsigned half;               /* filter half-width in input frames (0: copy) */
    int started, finished;
    float *table;                /* (RESAMPLER_PHASES + 1) rows of 2 * half coefficients */
    float *buf;                  /* stereo input frames */
    size_t pos, len, cap;        /* the frame being read, frames held, room */
};

/* 0 when `rate` can be converted; then resampler_close frees the memory. */
int resampler_open(struct resampler *r, unsigned rate);
void resampler_close(struct resampler *r);
/* Appends `frames` frames of `channels` channels (1 or 2; more: the first two are used). */
void resampler_write(struct resampler *r, const int16_t *in, size_t frames, unsigned channels);
/* The input has ended: the last frames become readable. */
void resampler_finish(struct resampler *r);
/* Up to `max` output frames into `out` (2 floats each). Returns how many; 0 means it needs more input. */
size_t resampler_read(struct resampler *r, float *out, size_t max);

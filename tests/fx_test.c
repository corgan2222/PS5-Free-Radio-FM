// Host check of the sound effects.  cc -Isrc/player -o t tests/fx_test.c src/player/fx.c -lm && ./t
#include <assert.h>
#include <math.h>
#include <stdio.h>
#include <string.h>
#include "fx.h"
static float b[2 * 48000];
/* a second of a tone through the effects; the peak of its second half */
static float tone(double hz, float amp, struct fx_set s) {
    for (int i = 0; i < 48000; i++) b[2 * i] = b[2 * i + 1] = amp * (float)sin(2 * 3.14159265358979 * hz * i / 48000);
    for (int i = 0; i < 48000; i += 512) fx_run(b + 2 * i, 48000 - i < 512 ? 48000 - i : 512, &s);
    float top = 0;
    for (int i = 24000; i < 48000; i++) { assert(isfinite(b[2 * i]) && fabsf(b[2 * i]) <= 32001); if (fabsf(b[2 * i]) > top) top = fabsf(b[2 * i]); }
    return top;
}
int main(void) {
    struct fx_set off = { 0, 0, 1 };
    float a = tone(440, 8000, off);
    assert(a > 7999 && a < 8001);                                       /* off: nothing changes */
    a = tone(40, 4000, (struct fx_set){ 100, 0, 1 });
    assert(a > 14000 && a < 16500);                                     /* 12 dB at the bottom, */
    a = tone(4000, 4000, (struct fx_set){ 100, 0, 1 });
    assert(a > 3800 && a < 4200);                                       /* nothing further up */
    a = tone(440, 8000, (struct fx_set){ 0, 0, 2 });
    assert(a > 15900 && a < 16100);                                     /* 200 percent */
    tone(440, 30000, (struct fx_set){ 100, 100, 2 });                   /* all of it, loud: held below the ceiling (tone checks) */
    tone(440, 8000, off);                                               /* the limiter lets go again */
    a = tone(440, 8000, off);
    assert(a > 7900 && a < 8001);
    memset(b, 0, sizeof b);                                             /* a click rings on, and dies away */
    b[0] = b[1] = 20000;
    struct fx_set r = { 0, 100, 1 };
    fx_run(b, 48000, &r);
    float early = 0, late = 0;
    for (int i = 2000; i < 9000; i++) early = fmaxf(early, fabsf(b[2 * i]));
    memset(b, 0, sizeof b);
    for (int k = 0; k < 3; k++) { memset(b, 0, sizeof b); fx_run(b, 48000, &r); }
    for (int i = 40000; i < 48000; i++) late = fmaxf(late, fabsf(b[2 * i]));
    assert(early > 50 && late < 1);
    puts("ok");
    return 0;
}

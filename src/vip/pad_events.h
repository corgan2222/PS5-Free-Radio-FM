// What the held buttons mean for the radio, in the radio wheel and outside it: pad.c reads them on the PS5, src/pc/game.c
// on the PC. h: L2 0x1, R2 0x2, L3 0x200, R3 0x400, square 0x80, circle 0x20, right 0x2000, down 0x4000, left 0x8000.
// last: what was held at the call before. Call every 50 ms; returns PAD_*.
#pragma once
#include <stdint.h>
#include "game_hook.h"
#define STICK 0x600u                /* L3 or R3: R3 is the other hand from the D-pad */

static int pad_events(uint32_t h, uint32_t last, int in_wheel, long long now_ms) {
    static long long lock_until, up_since;
    static uint32_t trig;
    static int trig_n, trig_done, trig_in;
    int ev = PAD_NONE;
    if (in_wheel) {
        if ((h & 0x400) && !(last & 0x400)) ev = PAD_FOLDER;   /* R3 */
        if ((h & 0x80) && !(last & 0x80)) ev = PAD_VOL_DOWN;   /* square; it and circle (0x20) follow the PS3 pad's bit order too */
        if ((h & 0x20) && !(last & 0x20)) ev = PAD_VOL_UP;
    } else {
        int st = (h & STICK) != 0, was = (last & STICK) != 0;      /* a stick held, and a direction with it */
        if (st && (h & 0x2000) && !(was && (last & 0x2000))) ev = PAD_NEXT;
        if (st && (h & 0x8000) && !(was && (last & 0x8000))) ev = PAD_PREV;
        if (st && (h & 0x4000) && !(was && (last & 0x4000))) ev = PAD_PAUSE;
    }
    /* R2 / L2: a press is one trigger held for two polls, or a quick tap already released. After a skip both
       triggers must be up for 150 ms (analog flicker gave pairs), and 400 ms pass between skips. */
    uint32_t t = h & 3, which = 0;
    int fire = 0;
    if (t == 1 || t == 2) {
        if (t == trig) trig_n++; else { trig = t; trig_n = 1; trig_in = in_wheel; }   /* in_wheel: the wheel's mark flickers at a room's radio */
        up_since = 0;
        if (trig_n == 2 && !trig_done) { fire = 1; which = t; }
    } else {
        if (!t && trig && trig_n == 1 && !trig_done) { fire = 1; which = trig; }
        if (!t) { if (!up_since) up_since = now_ms; if (now_ms - up_since >= 150) trig_done = 0; } else up_since = 0;
        trig = 0;
        trig_n = 0;
    }
    if (fire && now_ms >= lock_until && trig_in) {
        ev = which == 2 ? PAD_NEXT : PAD_PREV;
        lock_until = now_ms + 400;
        trig_done = 1;
    }
    return ev;
}

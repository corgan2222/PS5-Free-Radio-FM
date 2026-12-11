// The pad in the radio wheel, after VI-Patch's rc_pad (GTA VI, PPSA38500 01.002.001). Read only.
//   radio wheel open on our station:  R2 = next entry, L2 = previous entry, R3 = next source, square / circle = quieter / louder
//   anywhere while our music plays:   R3 (or L3) + D-pad right / left = next / previous entry, + D-pad down = pause / resume
// "Radio wheel open" is not just the slow-motion bit (the weapon wheel sets it too): the wheel's script registers a
// station callback on the radio object while it is open, and that entry is looked for.
#include <stdint.h>
#include <string.h>
#include "../player/klock.h"
#include "game_hook.h"

#define BASE 0x400000ULL
/* u32: L2 0x1, R2 0x2, L3 0x200, right 0x2000, left 0x8000 are measured; they follow the bit order of the PS3 pad, from
   which R3 0x400 and down 0x4000 are taken. */
#define PAD0_HELD 0xE063660ULL
#define STICK 0x600u                /* L3 or R3: R3 is the other hand from the D-pad */
#define TIMEFLAGS 0xADB71ACULL      /* byte 0 bit 0x04 = slow time (a wheel is open), byte 1 = paused */
#define RADIO_OBJ 0xDCEC6C0ULL
#define RO_CALLBACKS 0xD88          /* radio object: {u32 capacity, u32 count, u64 entries} */
#define RW_CB_VT 0xA2EE5A8ULL       /* vtable of a callback entry */
#define RW_CB_FN 0x0010A92Eu        /* function reference of the radio wheel script's station callback */
#define SCR_HEAPS 0xABC28B8ULL      /* the three script heap contexts */
#define SCR_DELEGATE 0xA2AD150ULL   /* type descriptor of a script delegate */

static pid_t g_pid = -1;
static uint32_t g_wheel_cb, g_last;
static int rd(uint64_t a, void *o, size_t n) { return g_pid > 0 && kx_mdbg_copyout(g_pid, (intptr_t)a, o, n) == 0; }

/* The script function a callback's handle runs; 0 = none or not readable. */
static uint32_t cb_function(uint32_t h) {
    uint64_t ctx[3] = { 0 }, slot = 0, d[4] = { 0 };
    uint32_t heap = 0, idx = (h >> 4) & 0xFFFF;
    struct { uint64_t base; uint32_t cap, stride; } t = { 0 };
    if (!(h & 0x80000000u) || !rd(BASE + SCR_HEAPS, ctx, sizeof ctx)) return 0;
    for (int i = 0; i < 3; i++) {
        if (!ctx[i] || !rd(ctx[i] + 0x17E8, &heap, 4) || heap != ((h >> 28) & 7)) continue;
        if (!rd(ctx[i] + 0x15A8 + (h & 0xF) * 0x40ull, &t, sizeof t) || !t.base || t.stride != 8 || idx >= t.cap ||
            !rd(t.base + idx * 8ull, &slot, 8)) return 0;
        slot &= 0x00FFFFFFFFFFFFFFull;
        if (!slot || !rd(slot, d, sizeof d) || d[1] != BASE + SCR_DELEGATE || d[2]) return 0;
        return (uint32_t)d[3];
    }
    return 0;
}

static int radio_wheel_open(uint64_t ro) {
    struct { uint32_t cap, count; uint64_t arr; } l = { 0 };
    struct { uint64_t vt; int32_t kind; uint32_t thread, fn, id; } e;
    uint64_t ent[16];
    if (!rd(ro + RO_CALLBACKS, &l, sizeof l) || !l.count || l.count > 16 || l.count > l.cap || !l.arr || !rd(l.arr, ent, l.count * 8ull)) return 0;
    for (uint32_t i = 0; i < l.count; i++) {
        if (!ent[i] || !rd(ent[i], &e, sizeof e) || e.vt != BASE + RW_CB_VT || e.kind != 1 || !e.id) continue;
        if (e.id == g_wheel_cb) return 1;
        if (cb_function(e.fn) == RW_CB_FN) { g_wheel_cb = e.id; return 1; }
    }
    return 0;
}

/* The radio wheel is open and the radio plays our station. */
static int wheel_on_ours(uint64_t station) {
    uint8_t tf[2] = { 0 }, on = 0;
    uint64_t ro = 0, cur = 0;
    if (!station || !rd(BASE + TIMEFLAGS, tf, 2) || !(tf[0] & 0x04) || tf[1] || !rd(BASE + RADIO_OBJ, &ro, 8) || !ro || !radio_wheel_open(ro)) {
        g_wheel_cb = 0;
        return 0;
    }
    return rd(ro + 0xF68, &cur, 8) && rd(ro + 0x1008, &on, 1) && cur == station && on == 1;
}

/* Call every 50 ms. `heard`: our music is the player's to control (our station in the vehicle, or the direct output
   on foot, playing or paused). Returns PAD_*. */
int pad_poll(pid_t pid, uint64_t station, int heard, long long now_ms) {
    static long long wheel_seen, lock_until, up_since;
    static uint32_t trig;
    static int trig_n, trig_done, trig_in;
    uint32_t h = 0;
    int ev = PAD_NONE;
    if (pid != g_pid) { g_pid = pid; g_wheel_cb = 0; g_last = 0; }
    if (!heard || !rd(BASE + PAD0_HELD, &h, 4)) { g_last = 0; return ev; }
    int open = wheel_on_ours(station);
    if (open) wheel_seen = now_ms;
    int in_wheel = wheel_seen && now_ms - wheel_seen <= 300;
    if (in_wheel) {
        if ((h & 0x400) && !(g_last & 0x400)) ev = PAD_FOLDER;   /* R3 */
        if ((h & 0x80) && !(g_last & 0x80)) ev = PAD_VOL_DOWN;   /* square; it and circle (0x20) follow the PS3 pad's bit order too */
        if ((h & 0x20) && !(g_last & 0x20)) ev = PAD_VOL_UP;
    } else {
        int st = (h & STICK) != 0, was = (g_last & STICK) != 0;      /* a stick held, and a direction with it */
        if (st && (h & 0x2000) && !(was && (g_last & 0x2000))) ev = PAD_NEXT;
        if (st && (h & 0x8000) && !(was && (g_last & 0x8000))) ev = PAD_PREV;
        if (st && (h & 0x4000) && !(was && (g_last & 0x4000))) ev = PAD_PAUSE;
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
    g_last = h;
    return ev;
}

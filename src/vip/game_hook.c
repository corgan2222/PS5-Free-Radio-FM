// The game side of the radio, after VI-Patch's radio inject (GTA VI, PPSA38500 01.002.001):
//   1. a small piece of code (cave/ri.c, built into ri_cave.h) goes into free padding of the game's code. It becomes
//      slot 0 of the wave player's vtable: it lets the game make its frame, and for one station replaces the result
//      with the PCM that waits in a ring;
//   2. a state block in the tail of the game's data says which station, where the ring is and how loud;
//   3. a station the game has but does not show ("hidden", hash 0xFD094486) is put on the radio wheel; its sound id
//      becomes the target.
// Nothing here is permanent: it lives in the running game's memory only.
// Writes go through the debugger copy call. Code and the vtable are read-only: there the page is made writable and,
// where the debugger copy still refuses, the kernel's process copy writes these few hundred bytes.
#include <stdint.h>
#include <stdio.h>
#include <string.h>
#include <sys/mman.h>
#include "../player/klock.h"
#include "ri_cave.h"
#include "txt_cave.h"
#include "icon_cave.h"
#include "game_hook.h"
#include "label.h"

#define BASE 0x400000ULL
#define RI_ST 0xE7C6E00ULL          /* the state block (struct RS in cave/ri.c), 0x80 bytes cleared */
#define RI_VT 0xA395598ULL          /* the wave player's vtable, slot 0 */
#define RI_GENF 0x6049F0ULL         /* what slot 0 holds in an untouched game */
#define RI_MAGIC 0x44415249u
#define RADIO_OBJ 0xDCEC6C0ULL      /* pointer to the radio object */
#define O_LIST 0x40                 /* its station pointers */
#define O_COUNT 0x840               /* how many, 141 in 01.002.001 */
#define O_WHEEL 0x964               /* how many of them are on the wheel, 22 */
#define O_CHANGED 0x978             /* 1 = the list changed, build the wheel again */
#define O_EMIT_N 0xFA8              /* the world's radios: a hash table, this many buckets (u32) ... */
#define O_EMIT_TAB 0xFB0            /* ... at this address; a bucket is 16 state bytes (0x80 = free), then 16 {key, radio} */
#define EMIT_BUCKET 0x110
#define E_STATION 0x1C0             /* a radio's station */
#define E_ON 0x3D7                  /* 1 = it is switched on */
#define ST_ASSET 0x368
#define HIDDEN_HASH 0xFD094486u
#define ICON_DONOR 0x914C61B6u      /* a station that is not on the wheel; ours borrows its icon */
#define FX_REF 0x0020283Cu          /* the hidden station's effect, which plays the left input on both sides */
/* The hidden station's name in the wheel is a text object {class, char *} on the game's heap; VI-Patch found it at
   the same address on every start. Its string pointer goes to one of two buffers in the tail of the game's data. */
#define TXT_OBJ 0x80616726D10ULL
#define TXT_CLASS 0xA7B7D20ULL      /* absolute, with the game at BASE */
#define TXT_NAME "Thrillbilly Mud Club Radio"
#define TXT_A 0xE7C6800ULL          /* two buffers of WHEEL_CAP bytes in the unused stretch below the title */
#define TXT_B 0xE7C6A00ULL

static log_fn L;
static pid_t g_pid = -1;
static int g_state;                 /* 0 not tried, 1 installed, -1 refused for this game */
static uint64_t g_station;
static double g_stable_since;
static uint64_t g_stable_obj;

static int rd(uint64_t a, void *o, size_t n) { return kx_mdbg_copyout(g_pid, (intptr_t)a, o, n) == 0; }
/* The debugger copy first; on this firmware it refuses writes into the game, then the kernel's process copy. */
static int wr(uint64_t a, const void *i, size_t n) {
    return kx_mdbg_copyin(g_pid, i, (intptr_t)a, n) == 0 || kx_proc_copyin(g_pid, i, (intptr_t)a, n) == 0;
}
/* A write into code or read-only data: the page gets write permission first. */
static int wr_prot(uint64_t a, const void *i, size_t n) {
    uint64_t start = a & ~0x3FFFULL, end = (a + n + 0x3FFFULL) & ~0x3FFFULL;
    int cur = kx_get_vmem_protection(g_pid, (intptr_t)start, end - start);
    if (cur < 0 || !(cur & PROT_WRITE)) {
        int rc = kx_mprotect(g_pid, (intptr_t)start, end - start, (cur > 0 ? cur : PROT_READ | PROT_EXEC) | PROT_WRITE);
        if (rc) { L("game: page %llx not writable (now %x, rc %d)", (unsigned long long)start, cur, rc); return 0; }
    }
    return wr(a, i, n);
}

/* Code, state block and vtable slot. Returns 1 when the hook is in (or was already). */
static int install(void) {
    static unsigned char cur[RI_CAVE_LEN];
    uint64_t slot = 0, cave = BASE + RI_CAVE_RVA, genf = BASE + RI_GENF;
    if (!rd(BASE + RI_VT, &slot, 8) || (slot != genf && slot != cave)) {
        L("game: wave player slot reads %llx, not %llx: another game version or another mod, radio off", (unsigned long long)slot, (unsigned long long)genf);
        return 0;
    }
    /* A first start in this game: everything the radio keeps in the tail of the game's data must still be unused.
       Another mod, or another version of one, may keep its own data there; then nothing is written at all. */
    uint32_t have = 0;
    rd(BASE + RI_ST + 0x2C, &have, 4);
    if (have != RI_MAGIC) {
        static unsigned char tail[0xC40];             /* 0xE7C63C0..0xE7C7000 */
        if (!rd(BASE + 0xE7C63C0ULL, tail, sizeof tail)) { L("game: the data tail is unreadable, radio off"); return 0; }
        for (unsigned i = 0; i < sizeof tail; i++) {
            if (i >= 0x140 && i < 0x240) continue;    /* the menu's own block: the menu checks that itself */
            if (!tail[i]) continue;
            L("game: the data the radio needs is in use at %llx, by another mod or another version of one: radio off",
              (unsigned long long)(0xE7C63C0ULL + i));
            return 0;
        }
    }
    if (!rd(cave, cur, RI_CAVE_LEN)) { L("game: code padding unreadable"); return 0; }
    if (memcmp(cur, RI_CAVE, RI_CAVE_LEN)) {
        for (int i = 0; i < RI_CAVE_LEN; i++)
            if (cur[i]) { L("game: code padding at %x is in use by something else, radio off", RI_CAVE_RVA); return 0; }
        if (!wr_prot(cave, RI_CAVE, RI_CAVE_LEN) || !rd(cave, cur, RI_CAVE_LEN) || memcmp(cur, RI_CAVE, RI_CAVE_LEN)) {
            L("game: code write failed");
            return 0;
        }
    }
    uint32_t handle = 0, ver = 0;
    intptr_t m = 0;
    static const char *const libs[] = { "libSceLibcInternal.sprx", "libc.prx", "libSceLibcInternal.prx" };
    for (int i = 0; i < 3 && !m; i++)
        if (!kx_dynlib_handle(g_pid, libs[i], &handle) && handle) m = kx_dynlib_dlsym(g_pid, handle, "malloc");
    if (!m) { L("game: malloc not found"); return 0; }
    uint64_t mallocfn = (uint64_t)m;
    rd(BASE + RI_ST + 0x2C, &ver, 4);
    if (ver != RI_MAGIC) {                        /* a fresh block: no station yet, full gain until the player sets it */
        static const unsigned char zero[0x80];
        uint32_t none = 0xFFFF;
        float gain = 1.0f / 32768.0f;
        if (!wr(BASE + RI_ST, zero, sizeof zero) || !wr(BASE + RI_ST + 0x18, &none, 4) || !wr(BASE + RI_ST + 0x20, &gain, 4)) { L("game: state write failed"); return 0; }
    }
    uint32_t magic = RI_MAGIC;
    if (!wr(BASE + RI_ST, &mallocfn, 8) || !wr(BASE + RI_ST + 0x2C, &magic, 4)) { L("game: state write failed"); return 0; }
    if (slot != cave && (!wr_prot(BASE + RI_VT, &cave, 8) || !rd(BASE + RI_VT, &slot, 8) || slot != cave)) { L("game: vtable write failed"); return 0; }
    L("game: radio hook in (code %llx, malloc %llx)", (unsigned long long)cave, (unsigned long long)mallocfn);
    return 1;
}

/* Puts the hidden station on the wheel. Returns the station, 0 when it is not there (yet). */
static uint64_t unlock(uint64_t obj) {
    static uint64_t list[256];
    uint32_t count = 0, wheel = 0, maxo = 0;
    uint64_t st = 0, as = 0;
    rd(obj + O_COUNT, &count, 4);
    rd(obj + O_WHEEL, &wheel, 4);
    if (!count || count > 256 || !rd(obj + O_LIST, list, 8ull * count)) return 0;
    for (uint32_t i = 0; i < count; i++) {
        uint64_t a = 0;
        uint32_t h = 0, o = 0;
        if (!list[i] || !rd(list[i] + ST_ASSET, &a, 8) || !a || !rd(a + 8, &h, 4)) continue;
        if (i < wheel && h != HIDDEN_HASH && rd(a + 0xC, &o, 4) && o > maxo && o < 1000000) maxo = o;
        if (h == HIDDEN_HASH) { st = list[i]; as = a; }
    }
    if (!st) { L("game: hidden station not in the list"); return 0; }
    uint32_t fl = 0, ord = 0, fx = 0, nofx = 0xFFFFFFFFu;
    unsigned char one = 1;
    rd(as + 1, &fl, 4);
    rd(as + 0xC, &ord, 4);
    uint32_t nfl = fl & ~0x30u, nord = maxo + 1000;
    if (nfl != fl) wr(as + 1, &nfl, 4);            /* not hidden any more */
    if (ord <= maxo) wr(as + 0xC, &nord, 4);       /* last on the wheel */
    wr(obj + O_CHANGED, &one, 1);
    if (rd(as + 0x2C, &fx, 4) && fx == FX_REF) wr(as + 0x2C, &nofx, 4);   /* stereo: without the effect that sums to mono */
    /* the wheel's entry for the station ({hash, text key, icon keys} of 0x18 bytes): the icon of the donor */
    uint64_t tab = 0, donor = 0;
    uint16_t cnt = 0;
    int mine = -1;
    rd(obj + 0x8, &tab, 8);
    rd(obj + 0x10, &cnt, 2);
    for (int i = 0; tab && i < cnt && i < 64; i++) {
        uint32_t h = 0;
        if (!rd(tab + (uint64_t)i * 0x18, &h, 4)) continue;
        if (h == HIDDEN_HASH) mine = i;
        else if (h == ICON_DONOR) rd(tab + (uint64_t)i * 0x18 + 8, &donor, 8);
    }
    if (mine >= 0 && donor) wr(tab + (uint64_t)mine * 0x18 + 8, &donor, 8);
    L("game: hidden station %llx on the wheel (flags %x -> %x, order %u -> %u, icon %s)", (unsigned long long)st, fl, nfl, ord,
      ord <= maxo ? nord : ord, mine >= 0 && donor ? "borrowed" : "none");
    return st;
}

void game_init(log_fn log) { L = log; }

/* 1 when `o` is the station's text object: the class, and a string that is the hidden station's own name or one of
   our two buffers. Only then is it written to. */
static int text_ok(uint64_t o, uint64_t *str) {
    uint64_t cls = 0;
    char cur[sizeof TXT_NAME] = "";
    if (!rd(o, &cls, 8) || cls != TXT_CLASS || !rd(o + 8, str, 8) || !*str) return 0;
    if (*str == BASE + TXT_A || *str == BASE + TXT_B) return 1;
    if (*str == BASE + 0xE7C6D80ULL || *str == BASE + 0xE7C6E80ULL) return 1;   /* where a version before 0.60 kept the text, in a game it set up */
    return rd(*str, cur, sizeof TXT_NAME - 1) && !memcmp(cur, TXT_NAME, sizeof TXT_NAME - 1);
}

/* Where the object is not at TXT_OBJ, the game is asked for it: a few bytes of code (cave/txt_cave.py) behind a jump
   at the start of the game's text lookup keep what the lookup returns for the station's name. The game looks the
   name up when the radio wheel shows the station; after that the jump is taken out again. */
static uint64_t g_txt = TXT_OBJ;
static int g_cap;                   /* 0 not tried, 1 waiting for the wheel, 2 done, -1 refused */
static void capture_step(void) {
    unsigned char site[8], cur[TXT_CAVE_LEN];
    uint64_t obj = 0, str = 0;
    if (g_cap < 0 || g_cap == 2) return;
    if (!rd(BASE + TXT_SITE_RVA, site, 8) || !rd(BASE + TXT_SLOT_RVA, &obj, 8)) return;
    int ours = !memcmp(site, TXT_SITE_JMP, 5), orig = !memcmp(site, TXT_SITE_ORIG, 8);
    if (obj) {
        if (ours && !wr_prot(BASE + TXT_SITE_RVA, TXT_SITE_ORIG, 5)) L("game: text lookup could not be put back");
        g_cap = 2;
        if (text_ok(obj, &str)) { g_txt = obj; L("game: text object at %llx", (unsigned long long)obj); return; }
        uint64_t q[2] = { 0, 0 };
        char t[41] = "";
        rd(obj, q, 16);
        if (q[1]) rd(q[1], t, 40);
        for (char *c = t; *c; c++) if ((unsigned char)*c < 0x20 || (unsigned char)*c > 0x7E) *c = '.';
        L("game: the lookup gave %llx: class %llx, string %llx \"%s\": not what was expected, no text in the wheel",
          (unsigned long long)obj, (unsigned long long)q[0], (unsigned long long)q[1], t);
        return;
    }
    if (ours) { if (g_cap != 1) { g_cap = 1; L("game: waiting for the radio wheel to show the station"); } return; }
    if (site[0] == 0xE9) return;                  /* a jump: another piece holds the lookup for a moment */
    if (!orig) { g_cap = -1; L("game: the text lookup is changed by something else, no text in the wheel"); return; }
    if (!rd(BASE + TXT_CAVE_RVA, cur, TXT_CAVE_LEN)) return;
    if (memcmp(cur, TXT_CAVE, TXT_CAVE_LEN)) {
        for (int i = 0; i < TXT_CAVE_LEN; i++)
            if (cur[i]) { g_cap = -1; L("game: code padding at %llx is in use, no text in the wheel", (unsigned long long)TXT_CAVE_RVA); return; }
        if (!wr_prot(BASE + TXT_CAVE_RVA, TXT_CAVE, TXT_CAVE_LEN) || !rd(BASE + TXT_CAVE_RVA, cur, TXT_CAVE_LEN) || memcmp(cur, TXT_CAVE, TXT_CAVE_LEN)) {
            g_cap = -1; L("game: code write for the text lookup failed"); return;
        }
    }
    if (!wr_prot(BASE + TXT_SITE_RVA, TXT_SITE_JMP, 5)) { g_cap = -1; L("game: jump write at the text lookup failed"); return; }
    g_cap = 1;
    L("game: text lookup hooked, waiting for the radio wheel to show the station");
}

/* The wheel shows a track line of the hidden station's own programme under our text. The game's "current track of a
   station" gets a jump to a few bytes (cave/txt_cave.py) that answer "none" for our station; every caller copes
   with that (VI-Patch does the same). The jump stays: the station it compares with stands in the game's data. */
static int g_blank;                 /* 0 not tried, 1 in, -1 refused */
static void blank_step(void) {
    unsigned char site[7], cur[TRK_CAVE_LEN];
    uint64_t st = 0;
    if (rd(BASE + TRK_SLOT_RVA, &st, 8) && st != g_station) wr(BASE + TRK_SLOT_RVA, &g_station, 8);   /* also after the game cleared it */
    if (g_blank) return;
    g_blank = -1;
    if (!rd(BASE + TRK_SITE_RVA, site, 7) || !rd(BASE + TRK_CAVE_RVA, cur, TRK_CAVE_LEN)) return;
    if (!memcmp(site, TRK_SITE_JMP, 5)) { g_blank = 1; return; }
    if (memcmp(site, TRK_SITE_ORIG, 7)) { L("game: the track lookup is changed by something else, the foreign track line stays"); return; }
    if (memcmp(cur, TRK_CAVE, TRK_CAVE_LEN)) {
        for (int i = 0; i < TRK_CAVE_LEN; i++)
            if (cur[i]) { L("game: code padding at %llx is in use, the foreign track line stays", (unsigned long long)TRK_CAVE_RVA); return; }
        if (!wr_prot(BASE + TRK_CAVE_RVA, TRK_CAVE, TRK_CAVE_LEN) || !rd(BASE + TRK_CAVE_RVA, cur, TRK_CAVE_LEN) || memcmp(cur, TRK_CAVE, TRK_CAVE_LEN)) {
            L("game: code write for the track lookup failed");
            return;
        }
    }
    if (!wr_prot(BASE + TRK_SITE_RVA, TRK_SITE_JMP, 5)) { L("game: jump write at the track lookup failed"); return; }
    g_blank = 1;
    L("game: the hidden station's own track line is off");
}

void game_label(const char *label, int sources, int volume, int lang) {
    static char last[WHEEL_CAP];
    static pid_t for_pid;
    char t[WHEEL_CAP], now[WHEEL_CAP];
    uint64_t str = 0, a = BASE + TXT_A, b = BASE + TXT_B;
    if (g_pid <= 0 || !g_station) return;
    if (for_pid != g_pid) { for_pid = g_pid; last[0] = 0; g_txt = TXT_OBJ; g_cap = 0; g_blank = 0; }
    blank_step();
    if (!text_ok(g_txt, &str)) { capture_step(); return; }
    int mine = str == a || str == b;
    wheel_text(t, label, sources, volume, lang);
    size_t l = strlen(last) + 1;                  /* something wrote over our text: again */
    if (mine && last[0] && (!rd(str, now, l) || memcmp(now, last, l))) last[0] = 0;
    if (!strcmp(t, last)) return;
    uint64_t buf = str == a ? b : a;              /* the buffer not shown: the game never reads a half-written text */
    if (!wr(buf, t, strlen(t) + 1) || !wr(g_txt + 8, &buf, 8)) { L("game: wheel text write failed"); return; }
    if (mine) wr(str, t, strlen(t) + 1);          /* a view that still holds the old pointer shows the new text too */
    memcpy(last, t, sizeof last);
    L("game: wheel text \"%s\"", t);
}
uint64_t game_station(void) { return g_station; }
uint32_t game_flags(void) { uint32_t f = 0; return g_pid > 0 && rd(BASE + 0xADB71ACULL, &f, 4) ? f : 0; }

int game_heard(int *on_foot) {
    uint64_t obj = 0, veh = 0, cur = 0;
    unsigned char on = 0;
    *on_foot = 0;
    if (g_pid <= 0 || !g_station || !rd(BASE + RADIO_OBJ, &obj, 8) || !obj) return -1;
    if (!rd(obj + 0xF98, &veh, 8) || !rd(obj + 0xF68, &cur, 8) || !rd(obj + 0x1008, &on, 1)) return -1;
    *on_foot = veh == 0;
    return veh && cur == g_station && on == 1;
}

/* Diagnosis: every radio of the world with its station and state, written when the picture changes. */
void game_emitters_log(void) {
    static uint64_t last;
    uint64_t obj = 0, tab = 0, cur = 0, sum = 0;
    uint32_t n = 0;
    char line[1600];
    int o = 0, all = 0;
    if (g_pid <= 0 || !g_station || !rd(BASE + RADIO_OBJ, &obj, 8) || !obj) return;
    if (!rd(obj + O_EMIT_N, &n, 4) || !rd(obj + O_EMIT_TAB, &tab, 8) || !n || !tab || n > 4096) return;
    rd(obj + 0xF68, &cur, 8);
    for (uint32_t b = 0; b < n; b++) {
        unsigned char bk[EMIT_BUCKET], e[E_ON + 1 - E_STATION];
        if (!rd(tab + (uint64_t)b * EMIT_BUCKET, bk, sizeof bk)) return;
        for (int s = 0; s < 16; s++) {
            uint64_t radio = 0, station = 0;
            uint16_t id = 0;
            if (bk[s] & 0x80) continue;
            memcpy(&radio, bk + 0x18 + s * 16, 8);
            if (!radio || !rd(radio + E_STATION, e, sizeof e)) continue;
            memcpy(&station, e, 8);
            if (station) rd(station + 8, &id, 2);
            all++;
            sum = sum * 31 + radio + station * 7 + e[sizeof e - 1];
            if (o < (int)sizeof line - 60) o += snprintf(line + o, sizeof line - (size_t)o, " %llx:%llx/%x%s", (unsigned long long)radio, (unsigned long long)station, id, e[sizeof e - 1] ? "*" : "");
        }
    }
    if (sum == last) return;
    last = sum;
    L("game: radios %d in %u buckets, ours %llx, tuned %llx (radio:station/id, * = on):%s", all, n, (unsigned long long)g_station, (unsigned long long)cur, o ? line : " none");
}

int game_emitters(uint64_t *out, int cap) {
    uint64_t obj = 0, tab = 0;
    uint32_t n = 0;
    int found = 0;
    if (g_pid <= 0 || !g_station || !rd(BASE + RADIO_OBJ, &obj, 8) || !obj) return -1;
    if (!rd(obj + O_EMIT_N, &n, 4) || !rd(obj + O_EMIT_TAB, &tab, 8) || !n || !tab || n > 4096) return -1;
    for (uint32_t b = 0; b < n; b++) {
        unsigned char bk[EMIT_BUCKET], e[E_ON + 1 - E_STATION];
        if (!rd(tab + (uint64_t)b * EMIT_BUCKET, bk, sizeof bk)) return -1;
        for (int s = 0; s < 16; s++) {
            uint64_t radio = 0, station = 0;
            if (bk[s] & 0x80) continue;
            memcpy(&radio, bk + 0x18 + s * 16, 8);
            if (!radio || !rd(radio + E_STATION, e, sizeof e)) continue;   /* one read: the station and, further on, "on" */
            memcpy(&station, e, 8);
            if (station == g_station && e[sizeof e - 1] && found < cap) out[found++] = radio;
        }
    }
    return found;
}

void game_tick(pid_t pid, double now) {
    if (pid != g_pid) { g_pid = pid; g_state = 0; g_station = 0; g_stable_since = 0; g_stable_obj = 0; }
    if (g_pid <= 0 || g_state < 0) return;
    /* wait until the game has built its radio: the list as it is in this version, unchanged for 10 s */
    uint64_t obj = 0;
    uint32_t count = 0, wheel = 0;
    if (!rd(BASE + RADIO_OBJ, &obj, 8) || !obj || !rd(obj + O_COUNT, &count, 4) || !rd(obj + O_WHEEL, &wheel, 4)) { g_stable_since = 0; return; }
    if (!g_station) {
        if (count != 141 || (wheel != 22 && wheel != 23) || obj != g_stable_obj) { g_stable_obj = obj; g_stable_since = now; return; }
        if (now - g_stable_since < 10.0) return;
        if (!g_state) { g_state = install() ? 1 : -1; if (g_state < 0) return; }
        g_station = unlock(obj);
        if (!g_station) { g_stable_since = now; return; }
    }
    uint16_t id = 0xFFFF;                         /* the station's sound id can change: the hook follows it */
    uint32_t target = 0;
    if (rd(g_station + 8, &id, 2) && rd(BASE + RI_ST + 0x18, &target, 4) && target != id) {
        target = id;
        wr(BASE + RI_ST + 0x18, &target, 4);
        L("game: target sound id %u", id);
    }
}

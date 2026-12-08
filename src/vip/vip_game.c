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
#include <stdlib.h>
#include <string.h>
#include <sys/mman.h>
#include <sys/sysctl.h>
#include <sys/time.h>
#include <sys/user.h>
#include <ps5/kernel.h>
#include <ps5/mdbg.h>
#include "ri_cave.h"
#include "vip_game.h"
#include "vip_label.h"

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
#define ST_ASSET 0x368
#define HIDDEN_HASH 0xFD094486u
#define ICON_DONOR 0x914C61B6u      /* a station that is not on the wheel; ours borrows its icon */
#define FX_REF 0x0020283Cu          /* the hidden station's effect, which plays the left input on both sides */
/* The hidden station's name in the wheel is a text object {class, char *} on the game's heap; VI-Patch found it at
   the same address on every start. Its string pointer goes to one of two buffers in the tail of the game's data. */
#define TXT_OBJ 0x80616726D10ULL
#define TXT_CLASS 0xA7B7D20ULL      /* absolute, with the game at BASE */
#define TXT_NAME "Thrillbilly Mud Club Radio"
#define TXT_A 0xE7C6D80ULL
#define TXT_B 0xE7C6E80ULL

static vip_log_fn L;
static pid_t g_pid = -1;
static int g_state;                 /* 0 not tried, 1 installed, -1 refused for this game */
static uint64_t g_station;
static double g_stable_since;
static uint64_t g_stable_obj;

static int rd(uint64_t a, void *o, size_t n) { return mdbg_copyout(g_pid, (intptr_t)a, o, n) == 0; }
/* The debugger copy first; on this firmware it refuses writes into the game, then the kernel's process copy. */
static int wr(uint64_t a, const void *i, size_t n) {
    return mdbg_copyin(g_pid, i, (intptr_t)a, n) == 0 || kernel_proc_copyin(g_pid, i, (intptr_t)a, n) == 0;
}
/* A write into code or read-only data: the page gets write permission first. */
static int wr_prot(uint64_t a, const void *i, size_t n) {
    uint64_t start = a & ~0x3FFFULL, end = (a + n + 0x3FFFULL) & ~0x3FFFULL;
    int cur = kernel_get_vmem_protection(g_pid, (intptr_t)start, end - start);
    if (cur < 0 || !(cur & PROT_WRITE)) {
        int rc = kernel_mprotect(g_pid, (intptr_t)start, end - start, (cur > 0 ? cur : PROT_READ | PROT_EXEC) | PROT_WRITE);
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
        if (!kernel_dynlib_handle(g_pid, libs[i], &handle) && handle) m = kernel_dynlib_dlsym(g_pid, handle, "malloc");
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

void vip_game_init(vip_log_fn log) { L = log; }

/* 1 when `o` is the station's text object: the class, and a string that is the hidden station's own name or one of
   our two buffers. Only then is it written to. */
static int text_ok(uint64_t o, uint64_t *str) {
    uint64_t cls = 0;
    char cur[sizeof TXT_NAME] = "";
    if (!rd(o, &cls, 8) || cls != TXT_CLASS || !rd(o + 8, str, 8) || !*str) return 0;
    if (*str == BASE + TXT_A || *str == BASE + TXT_B) return 1;
    return rd(*str, cur, sizeof TXT_NAME - 1) && !memcmp(cur, TXT_NAME, sizeof TXT_NAME - 1);
}

/* The search for the text object where it is not at TXT_OBJ: the game's writable memory, nearest to TXT_OBJ first,
   read in slices of about 60 ms per call so the music keeps its turn. Reading only. */
#define FIND_CHUNK (256 * 1024)
#define FIND_LIMIT_S 1500.0
struct span { uint64_t s, e; };
static struct { int state, tries, n, i, classes, names, pass, refs; struct span *r; uint64_t at, done, name[8]; double t0, logged; } F;   /* state 1 = searching */
static uint64_t g_txt = TXT_OBJ;
static double mono(void) { struct timeval tv; gettimeofday(&tv, NULL); return (double)tv.tv_sec + (double)tv.tv_usec / 1e6; }
static uint64_t far_from(const struct span *p) { return p->s > TXT_OBJ ? p->s - TXT_OBJ : p->e > TXT_OBJ ? 0 : TXT_OBJ - p->e; }
static int by_distance(const void *a, const void *b) {
    uint64_t x = far_from(a), y = far_from(b);
    return x < y ? -1 : x > y;
}
static void find_end(const char *why) {
    free(F.r);
    F.r = NULL;
    F.state = 0;
    if (why) L("game: text object search ended after %.0f s and %llu MB: %s (%d objects of the text class, name seen %d times)",
               mono() - F.t0, (unsigned long long)(F.done >> 20), why, F.classes, F.names);
}
static void find_step(void) {
    static unsigned char buf[FIND_CHUNK + 8];
    if (F.state == 0) {
        if (F.tries >= 1) return;
        F.tries++;
        { uint64_t q[2] = { 0, 0 };
          int got = rd(TXT_OBJ, q, 16);
          L("game: the known address %llx reads %s: %llx %llx", (unsigned long long)TXT_OBJ, got ? "fine" : "not at all", (unsigned long long)q[0], (unsigned long long)q[1]); }
        int mib[4] = { CTL_KERN, KERN_PROC, KERN_PROC_VMMAP, (int)g_pid };
        size_t len = 0;
        if (sysctl(mib, 4, NULL, &len, NULL, 0) || !len) { L("game: the station's text object is not at its usual place and the memory map cannot be read: no text in the wheel"); return; }
        len += len / 3;
        unsigned char *map = malloc(len);
        if (!map || sysctl(mib, 4, map, &len, NULL, 0)) { free(map); L("game: memory map unreadable, no text in the wheel"); return; }
        F.r = malloc(sizeof(struct span) * 4096);
        F.n = 0;
        int all = 0, unread = 0;
        uint64_t top = 0;
        for (size_t at = 0; F.r && at + sizeof(struct kinfo_vmentry) <= len && F.n < 4096;) {
            const struct kinfo_vmentry *e = (const struct kinfo_vmentry *)(map + at);
            if (e->kve_structsize <= 0) break;
            all++;
            if (!(e->kve_protection & 1)) unread++;
            if (e->kve_end > top) top = e->kve_end;
            /* readable data of any size; the game's own image is not where heap objects live */
            if (!(e->kve_protection & 4) && e->kve_end > e->kve_start && e->kve_start >= 0x20000000ull)
                F.r[F.n++] = (struct span){ e->kve_start, e->kve_end };
            at += (size_t)e->kve_structsize;
        }
        free(map);
        if (!F.r || !F.n) { find_end(NULL); L("game: no memory to search, no text in the wheel"); return; }
        qsort(F.r, (size_t)F.n, sizeof *F.r, by_distance);
        uint64_t total = 0;
        for (int k = 0; k < F.n; k++) total += F.r[k].e - F.r[k].s;
        F.i = 0; F.at = F.r[0].s; F.done = 0; F.classes = F.names = F.refs = 0; F.pass = 1; F.t0 = F.logged = mono(); F.state = 1;
        L("game: the memory map has %d areas, %d of them not readable, the highest ends at %llx", all, unread, (unsigned long long)top);
        L("game: the station's text object is not at its usual place: searching %d areas, %llu MB, first %llx..%llx", F.n,
          (unsigned long long)(total >> 20), (unsigned long long)F.r[0].s, (unsigned long long)F.r[0].e);
        return;
    }
    double start = mono();
    while (mono() - start < 0.06) {
        if (F.at >= F.r[F.i].e) {
            if (++F.i >= F.n) {
                if (F.pass == 2 || !F.names) { find_end("not found, no text in the wheel"); return; }
                F.pass = 2;                       /* nothing of the class holds the name: who points at it? */
                F.i = 0;
                for (int j = 0; j < F.names && j < 8; j++) {
                    unsigned char b[48] = { 0 };
                    char hex[100] = "";
                    rd(F.name[j] - 32, b, 48);
                    for (int x = 0; x < 32; x++) snprintf(hex + x * 3, 4, "%02x ", b[x]);
                    L("game: before the name at %llx: %s", (unsigned long long)F.name[j], hex);
                }
                L("game: second pass, pointers to the name");
            }
            F.at = F.r[F.i].s;
        }
        uint64_t left = F.r[F.i].e - F.at, n = left < FIND_CHUNK ? left : FIND_CHUNK;
        if (rd(F.at, buf, n)) {
            for (uint64_t k = 0; k + 8 <= n; k += 8) {
                uint64_t v, str;
                memcpy(&v, buf + k, 8);
                if (F.pass == 2) {                /* a pointer to the name, or up to 32 bytes before it (a string header) */
                    for (int j = 0; j < F.names && j < 8; j++) {
                        if (v > F.name[j] || F.name[j] - v > 32 || F.refs++ >= 24) continue;
                        uint64_t w[4] = { 0, 0, 0, 0 };
                        if (k >= 16) memcpy(w, buf + k - 16, 16);
                        if (k + 24 <= n) memcpy(w + 2, buf + k + 8, 16);
                        L("game: %llx points at %llx; around it: %llx %llx [.] %llx %llx", (unsigned long long)(F.at + k), (unsigned long long)v,
                          (unsigned long long)w[0], (unsigned long long)w[1], (unsigned long long)w[2], (unsigned long long)w[3]);
                    }
                    continue;
                }
                if (v != TXT_CLASS) continue;
                if (F.classes++ < 12) {           /* what the first few objects of the class say */
                    char s[41] = "";
                    uint64_t p = 0;
                    memcpy(&p, buf + k + 8, 8);
                    if (p) rd(p, s, 40);
                    for (char *c = s; *c; c++) if ((unsigned char)*c < 0x20 || (unsigned char)*c > 0x7E) *c = '.';
                    L("game: text class object at %llx, string %llx \"%s\"", (unsigned long long)(F.at + k), (unsigned long long)p, s);
                }
                if (!text_ok(F.at + k, &str)) continue;
                g_txt = F.at + k;
                F.tries = 0;
                find_end("found");
                L("game: text object at %llx", (unsigned long long)g_txt);
                return;
            }
        }
        else memset(buf, 0, n);
        for (uint64_t k = 0; F.pass == 1 && k + 15 <= n; k++)    /* where the station's name stands, in bytes or in 16-bit characters */
            if (buf[k] == 'T' && (!memcmp(buf + k, "Thrillbilly Mud", 15) || !memcmp(buf + k, "T\0h\0r\0i\0l\0l\0b\0i", 15))) {
                if (F.names < 8) F.name[F.names] = F.at + k;
                if (F.names++ < 12) L("game: the name stands at %llx (%s)", (unsigned long long)(F.at + k), buf[k + 1] ? "bytes" : "16-bit");
            }
        F.at += n;
        F.done += n;
    }
    if (start - F.logged > 15) { F.logged = start; L("game: text object search: %llu MB so far", (unsigned long long)(F.done >> 20)); }
    if (start - F.t0 > FIND_LIMIT_S) find_end("time is up, no text in the wheel");
}

void vip_game_label(const char *label) {
    static char last[VIP_WHEEL_CAP];
    static pid_t for_pid;
    char t[VIP_WHEEL_CAP], now[VIP_WHEEL_CAP];
    uint64_t str = 0, a = BASE + TXT_A, b = BASE + TXT_B;
    if (g_pid <= 0 || !g_station) return;
    if (for_pid != g_pid) { for_pid = g_pid; last[0] = 0; g_txt = TXT_OBJ; if (F.state) find_end(NULL); F.tries = 0; }
    if (F.state || !text_ok(g_txt, &str)) { find_step(); return; }
    int mine = str == a || str == b;
    vip_wheel_text(t, label);
    size_t l = strlen(last) + 1;                  /* something wrote over our text: again */
    if (mine && last[0] && (!rd(str, now, l) || memcmp(now, last, l))) last[0] = 0;
    if (!strcmp(t, last)) return;
    uint64_t buf = str == a ? b : a;              /* the buffer not shown: the game never reads a half-written text */
    if (!wr(buf, t, strlen(t) + 1) || !wr(g_txt + 8, &buf, 8)) { L("game: wheel text write failed"); return; }
    if (mine) wr(str, t, strlen(t) + 1);          /* a view that still holds the old pointer shows the new text too */
    memcpy(last, t, sizeof last);
    L("game: wheel text \"%s\"", t);
}
uint64_t vip_game_station(void) { return g_station; }

int vip_game_heard(int *on_foot) {
    uint64_t obj = 0, veh = 0, cur = 0;
    unsigned char on = 0;
    *on_foot = 0;
    if (g_pid <= 0 || !g_station || !rd(BASE + RADIO_OBJ, &obj, 8) || !obj) return -1;
    if (!rd(obj + 0xF98, &veh, 8) || !rd(obj + 0xF68, &cur, 8) || !rd(obj + 0x1008, &on, 1)) return -1;
    *on_foot = veh == 0;
    return veh && cur == g_station && on == 1;
}

void vip_game_tick(pid_t pid, double now) {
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

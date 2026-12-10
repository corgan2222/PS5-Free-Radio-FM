// Our own picture for the station in the radio wheel (GTA VI, PPSA38500 01.002.001), after VI-Patch's "own wheel icon":
//   1. a one-shot hook at the game's text lookup (cave/icon.c, a game UI thread runs it) asks the game's UI image
//      factory for a 128x128 RGBA image; the payload writes the pixels into it;
//   2. the same hook, a second time, starts one helper thread that asks the render thread for the image's texture;
//   3. that texture is held once more (its count at +0x46), so no release by the game frees it;
//   4. a hook in the game's "UI image from icon key" (cave/icon_cave.py) hands the wheel our texture for the icon key
//      our station borrowed from a donor station, and checks before every hand-out that the texture is still ours and
//      held; otherwise, and for every other key, the game's own texture is used;
//   5. a new picture is copied straight into the texture's pixel memory.
// Nothing of ours is written into game-owned memory except the pixels of our own image and texture and the one count.
// Nothing here is permanent: it lives in the running game's memory only.
#include <stdint.h>
#include <string.h>
#include <time.h>
#include <sys/mman.h>
#include <ps5/kernel.h>
#include <ps5/mdbg.h>
#include "icon_cave.h"
#include "txt_cave.h"
#include "vip_icon.h"

#define BASE 0x400000ULL
#define RADIO_OBJ 0xDCEC6C0ULL      /* pointer to the radio object */
#define O_LIST 0x40                 /* its station pointers */
#define O_WHEEL 0x964               /* how many of them are on the wheel */
#define ST_ASSET 0x368
#define HIDDEN_HASH 0xFD094486u     /* our station */
#define ICON_DONOR 0x914C61B6u      /* the station whose icon key ours carries (vip_game.c, unlock) */
#define HAL_A 0xAF8D9F0ULL          /* data pointers to the two UI HALs; HAL +0x9E80 = texture manager */
#define HAL_B 0xAF8D9F8ULL
#define TM_VT 0xA3E59A8ULL          /* texture manager vtable */
#define TEX_VT 0xA3E5C50ULL         /* UI texture vtable */
#define TIMEFLAGS 0xADB71ACULL      /* bit 0x04: slow time, set while a wheel is open */
#define PX_BYTES (128 * 128 * 4)
#define IC (BASE + IC_RVA)          /* request block of cave/icon.c */
#define D (BASE + IP_DATA_RVA)      /* data of the image hook */

enum { S_OFF = -1, S_START, S_IMG_ARM, S_IMG_WAIT, S_FILL, S_TEX_ARM, S_TEX_WAIT, S_PIN, S_PICK, S_LIVE };

static vip_log_fn L;
static pid_t g_pid = -1;
static int g_s;                     /* S_* */
static long long g_t;               /* when the current state began, ms */
static int g_said;                  /* the current state's waiting line is logged */
static uint64_t g_key, g_img, g_tex, g_grc, g_hash;
static unsigned g_ver;              /* version of the pixels in our picture */
static int g_px_said, g_cleared;    /* lines logged once per game */
static int g_lent;                  /* our jump stands where the text capture's stood: that one goes back, not the original */
static int g_tries;                 /* passes that saw no text lookup (the game shows no new text while nobody plays) */
static long long g_wait_until;      /* no new pass before this moment */

/* A pass without a text lookup in 10 s: the jump comes out, and after a pause the same pass starts again. Returns 0
   once that has gone on for about ten minutes. */
static void go(int s);
static void ich_back(void);
static long long now_ms(void);
static int again(int state) {
    ich_back();
    if (++g_tries > 40) return 0;
    if (g_tries == 1) L("icon: the game looks up no text right now, trying again until it does");
    g_wait_until = now_ms() + 5000;
    go(state);
    return 1;
}
static unsigned char g_px_buf[PX_BYTES];   /* the picture being written into the texture, row by row */
static int g_px_row = -1;           /* its next row, -1 = none under way */
static uint64_t g_px_mem;
static long long g_px_t0;
static long long g_t_log;

/* A refusal: one line, then nothing more for this game. */
#define OFF(...) do { L(__VA_ARGS__); g_s = S_OFF; return; } while (0)

static long long now_ms(void) {
    struct timespec ts;
    clock_gettime(CLOCK_MONOTONIC, &ts);
    return ts.tv_sec * 1000LL + ts.tv_nsec / 1000000;
}
static void go(int s) { g_s = s; g_t = now_ms(); g_said = 0; }
static int say_once(void) { return !g_said && (g_said = 1); }

/* The debugger copy first, the kernel's process copy where it refuses (game heap, texture memory). */
static int rd(uint64_t a, void *o, size_t n) {
    return mdbg_copyout(g_pid, (intptr_t)a, o, n) == 0 || kernel_proc_copyout(g_pid, (intptr_t)a, o, n) == 0;
}
static int wr(uint64_t a, const void *i, size_t n) {
    return mdbg_copyin(g_pid, i, (intptr_t)a, n) == 0 || kernel_proc_copyin(g_pid, i, (intptr_t)a, n) == 0;
}
/* A write into code: the page gets write permission first. */
static int wr_prot(uint64_t a, const void *i, size_t n) {
    uint64_t start = a & ~0x3FFFULL, end = (a + n + 0x3FFFULL) & ~0x3FFFULL;
    int cur = kernel_get_vmem_protection(g_pid, (intptr_t)start, end - start);
    if (cur < 0 || !(cur & PROT_WRITE)) {
        int rc = kernel_mprotect(g_pid, (intptr_t)start, end - start, (cur > 0 ? cur : PROT_READ | PROT_EXEC) | PROT_WRITE);
        if (rc) { L("icon: page %llx not writable (now %x, rc %d)", (unsigned long long)start, cur, rc); return 0; }
    }
    return wr(a, i, n);
}

static uint64_t fnv(const unsigned char *p, size_t n) {
    uint64_t h = 0xCBF29CE484222325ULL;
    while (n--) h = (h ^ *p++) * 0x100000001B3ULL;
    return h;
}

/* The icon key the wheel asks for our station: the donor's, once vip_game.c has copied it into our entry. 0 = not
   (yet). The donor itself must not be on the wheel, or both stations would show our picture; that sets *bad. */
static uint64_t icon_key(int *bad) {
    static uint64_t list[64];
    uint64_t obj = 0, tab = 0, mine = 0, donor = 0;
    uint16_t cnt = 0;
    uint32_t wheel = 0;
    *bad = 0;
    if (!rd(BASE + RADIO_OBJ, &obj, 8) || !obj || !rd(obj + 0x8, &tab, 8) || !tab || !rd(obj + 0x10, &cnt, 2)) return 0;
    for (int i = 0; i < cnt && i < 64; i++) {
        uint32_t h = 0;
        if (!rd(tab + (uint64_t)i * 0x18, &h, 4)) continue;
        if (h == HIDDEN_HASH) rd(tab + (uint64_t)i * 0x18 + 8, &mine, 8);
        else if (h == ICON_DONOR) rd(tab + (uint64_t)i * 0x18 + 8, &donor, 8);
    }
    if (!donor || mine != donor) return 0;
    if (!rd(obj + O_WHEEL, &wheel, 4) || wheel > 64 || !rd(obj + O_LIST, list, 8ull * wheel)) return 0;
    for (uint32_t i = 0; i < wheel; i++) {
        uint64_t a = 0;
        uint32_t h = 0;
        if (list[i] && rd(list[i] + ST_ASSET, &a, 8) && a && rd(a + 8, &h, 4) && h == ICON_DONOR) { *bad = 1; return 0; }
    }
    return donor;
}

/* The jump at the text lookup. 1 = ours is in, -1 = wait (our text capture holds the site), -2 = the site is changed by
   something else, -3 = the write failed. */
static int ich_arm(void) {
    unsigned char s[8];
    if (!rd(BASE + ICH_SITE_RVA, s, 8)) return -1;
    if (!memcmp(s, ICH_SITE_JMP, 5)) return 1;
    if (!memcmp(s, TXT_SITE_JMP, 5)) {  /* the text capture waits there for the wheel: its jump out for our pass, back afterwards */
        g_lent = 1;
        return wr_prot(BASE + ICH_SITE_RVA, ICH_SITE_JMP, 5) ? 1 : -3;
    }
    if (s[0] == 0xE9) return -1;        /* a jump: another piece (the menu's thread start) holds the site for a moment */
    if (memcmp(s, ICH_SITE_ORIG, 8)) return -2;
    g_lent = 0;
    return wr_prot(BASE + ICH_SITE_RVA, ICH_SITE_JMP, 5) ? 1 : -3;
}
static void ich_back(void) {        /* only when it is ours */
    unsigned char s[8];
    if (rd(BASE + ICH_SITE_RVA, s, 8) && !memcmp(s, ICH_SITE_JMP, 5) && !wr_prot(BASE + ICH_SITE_RVA, g_lent ? TXT_SITE_JMP : ICH_SITE_ORIG, 5))
        L("icon: text lookup could not be put back");
}

/* image +0x10 == tex, tex's vtable, [[tex+0x60]] = grcTexture of 128x128. Returns the grcTexture, 0 = not ours. */
static uint64_t check_tex(uint64_t img, uint64_t tex) {
    uint64_t link = 0, vt = 0, p60 = 0, g = 0;
    uint16_t wh[2] = { 0, 0 };
    if (!img || !tex || !rd(img + 0x10, &link, 8) || link != tex || !rd(tex, &vt, 8) || vt != BASE + TEX_VT ||
        !rd(tex + 0x60, &p60, 8) || !p60 || !rd(p60, &g, 8)) return 0;
    if (g < 0x100000000ULL || (g & 7) || !rd(g + 0x38, wh, 4) || wh[0] != 128 || wh[1] != 128) return 0;
    return g;
}
static int alive(void) {
    uint16_t rc = 0;
    return g_grc && check_tex(g_img, g_tex) == g_grc && rd(g_grc + 0x46, &rc, 2) && rc >= 1;
}

/* The image hook's data, which the game may have cleared: the entry first, the key last, so the hook never sees our
   key with a half-written entry it could not refuse. Returns 1 when something had to be written. */
static int put_data(void) {
    uint64_t cur[4] = { 0, 0, 0, 0 }, ent[3] = { g_grc, g_img, g_tex }, tail[2] = { 0, 0 }, want[2] = { g_grc, g_hash };
    int w = 0;
    if (!rd(D, cur, sizeof cur)) return 0;
    if (memcmp(cur + 1, ent, sizeof ent)) { wr(D + IP_GRC, ent, sizeof ent); w = 1; }
    if (cur[0] != g_key) { wr(D + IP_KEY, &g_key, 8); w = 1; }
    if (rd(D + IP_PINNED, tail, sizeof tail) && memcmp(tail, want, sizeof want)) wr(D + IP_PINNED, want, sizeof want);
    return w;
}

/* A new picture into our texture's pixel memory (linear RGBA, pitch 512, as VI-Patch measured). Only when that memory
   holds exactly what we put in last: then it is our picture and nothing else. */
static void live_pixels(const unsigned char *rgba, unsigned version) {
    static unsigned char cur[PX_BYTES];
    uint64_t mem = 0;
    g_ver = version;
    if (!rd(g_grc + 0x18, &mem, 8) || mem < 0x100000000ULL || (mem & 0xFF)) {
        if (!(g_px_said & 1)) { g_px_said |= 1; L("icon: picture memory not found (%llx): the picture stays", (unsigned long long)mem); }
        return;
    }
    if (!rd(mem, cur, PX_BYTES) || fnv(cur, PX_BYTES) != g_hash) {
        if (!(g_px_said & 2)) { g_px_said |= 2; L("icon: memory %llx does not hold our last picture: the picture stays", (unsigned long long)mem); }
        return;
    }
    memcpy(g_px_buf, rgba, PX_BYTES);   /* a copy: the caller's picture may change before the last row is in */
    g_px_mem = mem;
    g_px_row = 0;
    g_px_t0 = now_ms();
}
/* The rows of that copy, for at most 40 ms a call: texture memory can be slow to write and the music must keep its turn. */
static void live_rows(void) {
    long long t0 = now_ms();
    while (g_px_row < 128 && now_ms() - t0 < 40) {
        if (!wr(g_px_mem + (uint64_t)g_px_row * 512, g_px_buf + g_px_row * 512, 512)) {
            L("icon: picture write failed at row %d: the picture stays as it is", g_px_row);
            g_px_row = -1;
            return;
        }
        g_px_row++;
    }
    if (g_px_row < 128) return;
    g_px_row = -1;
    g_hash = fnv(g_px_buf, PX_BYTES);
    wr(D + IP_HASH, &g_hash, 8);
    L("icon: new picture in the wheel (%lld ms)", now_ms() - g_px_t0);
}

static void start(void) {
    int bad = 0;
    g_key = icon_key(&bad);
    if (bad) OFF("icon: the donor station is on the wheel itself: no own picture");
    if (!g_key) { if (say_once()) L("icon: waiting for the station's wheel entry"); return; }
    /* an earlier payload in this game: its image hook with a living picture */
    unsigned char site[8], cave[IP_CAVE_LEN];
    if (rd(BASE + IP_SITE_RVA, site, 8) && !memcmp(site, IP_SITE_JMP, 5) && rd(BASE + IP_CAVE_RVA, cave, IP_CAVE_LEN) &&
        !memcmp(cave, IP_CAVE, IP_CAVE_LEN)) {
        uint64_t e[3] = { 0, 0, 0 };
        rd(D + IP_GRC, e, sizeof e);
        g_grc = e[0]; g_img = e[1]; g_tex = e[2];
        if (alive()) {
            rd(D + IP_HASH, &g_hash, 8);
            g_ver = ~0u;                /* a different version: the current picture is written if the memory is ours */
            put_data();
            go(S_LIVE);
            L("icon: picture %llx from an earlier payload in this game", (unsigned long long)g_grc);
            return;
        }
        g_grc = g_img = g_tex = 0;
    }
    /* an earlier payload's request that got as far as an image or a texture */
    uint32_t rq[2] = { 0, 0 };
    uint64_t img = 0;
    rd(IC, rq, 8);
    rd(IC + 8, &img, 8);
    if (img && rq[1] == 1) { g_img = img; go(S_FILL); L("icon: image %llx from an earlier payload in this game", (unsigned long long)img); return; }
    if (img && (rq[1] == 2 || rq[1] == 3)) { g_img = img; go(S_TEX_WAIT); L("icon: texture of image %llx from an earlier payload", (unsigned long long)img); return; }
    /* fresh: the hook's code, the request, then the jump */
    unsigned char cur[ICH_CAVE_LEN];
    if (!rd(BASE + ICH_CAVE_RVA, cur, ICH_CAVE_LEN)) return;
    if (memcmp(cur, ICH_CAVE, ICH_CAVE_LEN)) {
        for (int i = 0; i < ICH_CAVE_LEN; i++)
            if (cur[i]) OFF("icon: code padding at %llx is in use by something else, no own picture", (unsigned long long)ICH_CAVE_RVA);
        if (!wr_prot(BASE + ICH_CAVE_RVA, ICH_CAVE, ICH_CAVE_LEN) || !rd(BASE + ICH_CAVE_RVA, cur, ICH_CAVE_LEN) ||
            memcmp(cur, ICH_CAVE, ICH_CAVE_LEN)) OFF("icon: code write for the icon hook failed");
    }
    uint64_t ic[5] = { 1, 0, 0, 0, 0 };       /* req 1, done 0 | img | tm | pthread_create | tex */
    if (!wr(IC, ic, sizeof ic)) OFF("icon: request write failed");
    go(S_IMG_ARM);
}

/* The jump at the text lookup for one pass. */
static void arm(int next, const char *what) {
    if (now_ms() < g_wait_until) return;
    int r = ich_arm();
    if (r == 1) { go(next); if (!g_tries) L("icon: asking the game for %s", what); return; }
    if (r == -1) { if (say_once()) L("icon: waiting for the text lookup to be free"); return; }
    if (r == -2) OFF("icon: the text lookup is changed by something else, no own picture");
    OFF("icon: jump write at the text lookup failed");
}

static void img_wait(void) {
    uint32_t done = 0;
    if (!rd(IC + 4, &done, 4)) return;
    if (!done) {
        if (now_ms() - g_t > 10000 && !again(S_IMG_ARM)) OFF("icon: no text lookup for ten minutes: no own picture");
        return;
    }
    ich_back();
    g_tries = 0;
    if (done != 1 || !rd(IC + 8, &g_img, 8) || !g_img) OFF("icon: the factory gave no image (done %u): no own picture", done);
    go(S_FILL);
}

static void fill(const unsigned char *rgba, unsigned version) {
    struct { uint32_t w, h; uint64_t pitch, size, data; } d = { 0, 0, 0, 0, 0 };
    uint64_t dp = 0, link = 0;
    if (!rgba) return;
    if (!rd(g_img + 0x38, &dp, 8) || !dp || !rd(dp, &d, sizeof d)) OFF("icon: image %llx unreadable: no own picture", (unsigned long long)g_img);
    if (d.w != 128 || d.h != 128 || d.pitch < 0x200 || d.pitch > 0x2000 || d.size < d.pitch * 128 || !d.data)
        OFF("icon: image %llx is %ux%u pitch %llu size %llu data %llx: not used", (unsigned long long)g_img, d.w, d.h,
            (unsigned long long)d.pitch, (unsigned long long)d.size, (unsigned long long)d.data);
    if (!rd(g_img + 0x10, &link, 8) || link) OFF("icon: image %llx already has a texture %llx: not used", (unsigned long long)g_img, (unsigned long long)link);
    for (int r = 0; r < 128; r++)       /* pixels before the texture is made: the render thread copies them */
        if (!wr(d.data + (uint64_t)r * d.pitch, rgba + r * 512, 512)) OFF("icon: pixel write failed at row %d", r);
    g_hash = fnv(rgba, PX_BYTES);
    g_ver = version;
    uint64_t tm = 0, pc = 0;
    static const uint64_t hals[2] = { HAL_A, HAL_B };
    for (int i = 0; i < 2 && !tm; i++) {
        uint64_t hal = 0, t = 0, vt = 0;
        if (rd(BASE + hals[i], &hal, 8) && hal && rd(hal + 0x9E80, &t, 8) && t && rd(t, &vt, 8) && vt == BASE + TM_VT) tm = t;
    }
    static const char *const libs[] = { "libkernel.sprx", "libkernel_web.sprx", "libkernel_sys.sprx" };
    uint32_t h = 0;
    for (int i = 0; i < 3 && !pc; i++)
        if (!kernel_dynlib_handle(g_pid, libs[i], &h) && h) pc = (uint64_t)kernel_dynlib_dlsym(g_pid, h, "pthread_create");
    if (!tm || !pc) OFF("icon: texture manager %llx or pthread_create %llx missing: no own picture", (unsigned long long)tm, (unsigned long long)pc);
    uint64_t t3[3] = { tm, pc, 0 };
    uint32_t req = 3;
    if (!wr(IC + 0x10, t3, sizeof t3) || !wr(IC, &req, 4)) OFF("icon: texture request write failed");
    L("icon: our picture in image %llx (data %llx pitch %llu), texture manager %llx", (unsigned long long)g_img,
      (unsigned long long)d.data, (unsigned long long)d.pitch, (unsigned long long)tm);
    go(S_TEX_ARM);
}

static void tex_wait(void) {
    uint32_t done = 0;
    if (!rd(IC + 4, &done, 4)) return;
    if (done >= 2) ich_back();
    if (done == 4) OFF("icon: helper thread did not start: no own picture");
    if (done != 3) {
        long long el = now_ms() - g_t;
        if (done < 2 && el > 10000) { if (!again(S_TEX_ARM)) OFF("icon: no text lookup for ten minutes (texture step): no own picture"); return; }
        if (done == 2 && el > 15000) OFF("icon: texture not made in 15 s: no own picture");
        return;
    }
    uint64_t tex = 0;
    rd(IC + 0x20, &tex, 8);
    uint64_t g = check_tex(g_img, tex);
    if (!g) OFF("icon: texture check failed (image %llx texture %llx): no own picture", (unsigned long long)g_img, (unsigned long long)tex);
    g_tex = tex;
    g_grc = g;
    L("icon: texture %llx made in %lld ms, grcTexture %llx 128x128", (unsigned long long)tex, now_ms() - g_t, (unsigned long long)g);
    go(S_PIN);
}

/* One more count on our grcTexture before any game code can see it, so no game release frees it. Once per texture:
   the data block remembers it for a later payload in the same game. */
static void pin(void) {
    uint64_t p0 = 0;
    uint16_t rc = 0, rc1, chk = 0;
    if (!rd(D + IP_PINNED, &p0, 8)) return;
    if (p0 != g_grc) {
        if (!rd(g_grc + 0x46, &rc, 2)) return;
        rc1 = (uint16_t)(rc + 1);
        if (!wr(g_grc + 0x46, &rc1, 2) || !rd(g_grc + 0x46, &chk, 2) || chk != rc1) OFF("icon: pin failed: no own picture");
        wr(D + IP_PINNED, &g_grc, 8);
        L("icon: texture %llx count %u -> %u (held)", (unsigned long long)g_grc, rc, rc1);
    }
    go(S_PICK);
}

static void pick(void) {
    unsigned char site[8], cur[IP_CAVE_LEN];
    uint8_t tf = 0;
    if (!alive()) OFF("icon: our texture failed its check before the image hook: no own picture");
    if (!rd(BASE + IP_SITE_RVA, site, 8) || !rd(BASE + IP_CAVE_RVA, cur, IP_CAVE_LEN)) return;
    if (memcmp(site, IP_SITE_JMP, 5) || memcmp(cur, IP_CAVE, IP_CAVE_LEN)) {
        if (memcmp(site, IP_SITE_ORIG, 8)) OFF("icon: image site %llx is not original: no own picture", (unsigned long long)IP_SITE_RVA);
        for (int i = 0; i < IP_CAVE_LEN; i++)
            if (cur[i]) OFF("icon: code padding at %llx is in use by something else, no own picture", (unsigned long long)IP_CAVE_RVA);
        if (!rd(BASE + TIMEFLAGS, &tf, 1) || (tf & 4)) { if (say_once()) L("icon: waiting for the wheel to close"); return; }
        uint64_t zero = 0;
        if (!wr(D + IP_KEY, &zero, 8)) OFF("icon: data write failed");
        uint64_t key = g_key;
        g_key = 0;                      /* the entry first, the key after the jump */
        put_data();
        g_key = key;
        if (!wr_prot(BASE + IP_CAVE_RVA, IP_CAVE, IP_CAVE_LEN) || !rd(BASE + IP_CAVE_RVA, cur, IP_CAVE_LEN) ||
            memcmp(cur, IP_CAVE, IP_CAVE_LEN)) OFF("icon: code write for the image hook failed");
        if (!wr_prot(BASE + IP_SITE_RVA, IP_SITE_JMP, 5) || !rd(BASE + IP_SITE_RVA, site, 8) || memcmp(site, IP_SITE_JMP, 5)) {
            wr_prot(BASE + IP_SITE_RVA, IP_SITE_ORIG, 5);
            OFF("icon: jump write at the image site failed");
        }
    }
    put_data();
    go(S_LIVE);
    L("icon: own picture in the wheel (key %llx, texture %llx)", (unsigned long long)g_key, (unsigned long long)g_grc);
}

static void live(const unsigned char *rgba, unsigned version) {
    if (!alive()) {
        uint64_t zero = 0;
        wr(D + IP_KEY, &zero, 8);       /* the hook refuses on its own already; this makes it plain */
        OFF("icon: our picture was dropped by the game: the donor's icon from now on");
    }
    if (put_data() && !g_cleared++) L("icon: image hook data written again (the game had cleared it)");
    if (g_px_row >= 0) live_rows();
    else if (rgba && version != g_ver) live_pixels(rgba, version);
    if (now_ms() - g_t_log > 30000) {
        uint32_t c[4] = { 0, 0, 0, 0 };
        uint64_t last = 0;
        uint16_t rc = 0;
        g_t_log = now_ms();
        rd(D + IP_SEEN, c, sizeof c);
        rd(D + IP_LAST, &last, 8);
        rd(g_grc + 0x46, &rc, 2);
        L("icon: images for our key %u (ours %u, refused %u), all icon images %u, last key %llx, our count %u",
          c[0], c[1], c[3], c[2], (unsigned long long)last, rc);
    }
}

void vip_icon_init(vip_log_fn log) { L = log; }

void vip_icon_tick(pid_t pid, uint64_t station, const unsigned char *rgba, unsigned version) {
    if (pid != g_pid) { g_pid = pid; go(S_START); g_key = g_img = g_tex = g_grc = g_hash = 0; g_ver = 0; g_px_said = g_cleared = 0; g_t_log = 0; g_px_row = -1; g_tries = 0; g_wait_until = 0; }
    if (g_pid <= 0 || !station || g_s == S_OFF) return;
    switch (g_s) {
    case S_START: if (rgba) start(); break;
    case S_IMG_ARM: arm(S_IMG_WAIT, "a 128x128 image"); break;
    case S_IMG_WAIT: img_wait(); break;
    case S_FILL: fill(rgba, version); break;
    case S_TEX_ARM: arm(S_TEX_WAIT, "the image's texture"); break;
    case S_TEX_WAIT: tex_wait(); break;
    case S_PIN: pin(); break;
    case S_PICK: pick(); break;
    case S_LIVE: live(rgba, version); break;
    }
}

// Sound straight to the PS5's audio output (see foot_audio.h). The thread is started once per game process, through a
// one-shot jump at the game's text lookup, exactly as the wheel picture's hook is (wheel_icon.c).
#include <stddef.h>
#include <string.h>
#include <sys/mman.h>
#include <sys/time.h>
#include <ps5/kernel.h>
#include <ps5/mdbg.h>
#include "out_block.h"
#include "out_cave.h"
#include "foot_audio.h"

#define BASE 0x400000ULL
#define OB (BASE + OB_RVA)

static log_fn L;
static pid_t g_pid = -1;
static int g_s;                     /* 0 not asked for, 1 start requested (our jump is in), 2 runs, -1 off for this game */
static int g_tries, g_on, g_said;
static long long g_at, g_retry, g_noport;
static struct out_block B;
static uint32_t g_w;                /* frames written so far */

static long long now_ms(void) { struct timeval tv; gettimeofday(&tv, NULL); return tv.tv_sec * 1000LL + tv.tv_usec / 1000; }
static int rd(uint64_t a, void *o, size_t n) { return mdbg_copyout(g_pid, (intptr_t)a, o, n) == 0; }
/* The debugger copy first; on this firmware it refuses writes into the game, then the kernel's process copy. */
static int wr(uint64_t a, const void *i, size_t n) {
    return mdbg_copyin(g_pid, i, (intptr_t)a, n) == 0 || kernel_proc_copyin(g_pid, i, (intptr_t)a, n) == 0;
}
/* A write into code: the page gets write permission first. */
static int wr_prot(uint64_t a, const void *i, size_t n) {
    uint64_t start = a & ~0x3FFFULL, end = (a + n + 0x3FFFULL) & ~0x3FFFULL;
    int cur = kernel_get_vmem_protection(g_pid, (intptr_t)start, end - start);
    if (cur < 0 || !(cur & PROT_WRITE)) {
        int rc = kernel_mprotect(g_pid, (intptr_t)start, end - start, (cur > 0 ? cur : PROT_READ | PROT_EXEC) | PROT_WRITE);
        if (rc) { L("out: page %llx not writable (now %x, rc %d)", (unsigned long long)start, cur, rc); return 0; }
    }
    return wr(a, i, n);
}
static uint64_t sym(const char *const *libs, int n, const char *name) {
    for (int i = 0; i < n; i++) {
        uint32_t h = 0;
        intptr_t p = 0;
        if (!kernel_dynlib_handle(g_pid, libs[i], &h) && h && (p = kernel_dynlib_dlsym(g_pid, h, name))) return (uint64_t)p;
    }
    return 0;
}
/* The text capture may sit at the lookup until the radio wheel is opened. Its jump is taken out for our moment and
   put back afterwards (OUT_OTHER_JMP[0] is that jump). */
static int g_lent;
static void site_back(void) {       /* only when the jump is ours */
    unsigned char s[8];
    if (rd(BASE + OUT_SITE_RVA, s, 8) && !memcmp(s, OUT_SITE_JMP, 5) && !wr_prot(BASE + OUT_SITE_RVA, g_lent ? OUT_OTHER_JMP[0] : OUT_SITE_ORIG, 5))
        L("out: text lookup could not be put back");
}
#define OFF(...) do { L(__VA_ARGS__); g_s = -1; return -1; } while (0)

void foot_audio_init(log_fn log) { L = log; }

int foot_audio_ready(pid_t pid) {
    long long now = now_ms();
    if (pid != g_pid) { g_pid = pid; g_s = 0; g_tries = 0; g_retry = 0; g_on = 0; g_said = 0; g_noport = 0; }
    if (g_pid <= 0) return 0;
    if (g_s < 0) return -1;
    if (now < g_retry || !rd(OB, &B, sizeof B)) return 0;
    if (B.magic == OB_MAGIC && B.ring) {           /* the thread runs, perhaps started by an earlier copy of this payload */
        if (g_s != 2) { site_back(); g_s = 2; L("out: thread runs, ring %llx, port %d", (unsigned long long)B.ring, B.port); }
        if (B.port >= 0) { g_noport = 0; return 1; }
        if (!g_noport) g_noport = now;             /* it retries the open every 2 s: three tries, then no sound on foot */
        if (now - g_noport > 7000) OFF("out: the PS5 gave no audio port (result %x): no sound on foot", (unsigned)B.port);
        return 0;
    }
    if (g_s == 2) return 0;                        /* the game cleared the block: the thread writes it again */
    unsigned char site[8], cur[OUT_CAVE_LEN];
    if (!rd(BASE + OUT_SITE_RVA, site, 8) || !rd(BASE + OUT_CAVE_RVA, cur, OUT_CAVE_LEN)) return 0;
    if (g_s == 1 || !memcmp(site, OUT_SITE_JMP, 5)) {   /* asked for: wait for the game to pass the lookup */
        if (g_s != 1) { g_s = 1; g_at = now; }
        if (B.start_state == 4 || B.status == OB_ST_NO_FUNCTIONS || B.status == OB_ST_NO_MEMORY) {
            site_back();
            OFF("out: thread did not start (state %u, status %u): no sound on foot", B.start_state, B.status);
        }
        if (B.start_state == 2) site_back();       /* created: its block follows within moments */
        if (now - g_at > 30000) {
            site_back();
            if (++g_tries >= 12) OFF("out: no start in ten minutes: no sound on foot");
            g_s = 0;
            g_retry = now + 20000;
            L("out: no start in 30 s (state %u): again in 20 s", B.start_state);
        }
        return 0;
    }
    int lent = !memcmp(site, OUT_OTHER_JMP[0], 5);
    if (!lent && memcmp(site, OUT_SITE_ORIG, 8)) { /* another piece holds the lookup for a moment */
        if (!g_said++) L("out: the text lookup is in use, waiting");
        g_retry = now + 1000;
        return 0;
    }
    if (memcmp(cur, OUT_CAVE, OUT_CAVE_LEN)) {
        for (int i = 0; i < OUT_CAVE_LEN; i++)
            if (cur[i]) OFF("out: code padding at %llx is in use by something else: no sound on foot", (unsigned long long)OUT_CAVE_RVA);
        if (!wr_prot(BASE + OUT_CAVE_RVA, OUT_CAVE, OUT_CAVE_LEN) || !rd(BASE + OUT_CAVE_RVA, cur, OUT_CAVE_LEN) || memcmp(cur, OUT_CAVE, OUT_CAVE_LEN))
            OFF("out: code write failed: no sound on foot");
    }
    static const char *const kern[] = { "libkernel.sprx", "libkernel_web.sprx", "libkernel_sys.sprx" };
    static const char *const libc[] = { "libSceLibcInternal.sprx", "libc.prx", "libSceLibcInternal.prx" };
    static const char *const audio[] = { "libSceAudioOut.sprx" };
    struct out_block nb;
    memset(&nb, 0, sizeof nb);
    nb.pcreate = sym(kern, 3, "pthread_create");
    nb.sleepfn = sym(kern, 3, "usleep");
    if (!nb.sleepfn) nb.sleepfn = sym(kern, 3, "sceKernelUsleep");
    nb.mallocfn = sym(libc, 3, "malloc");
    nb.openfn = sym(audio, 1, "sceAudioOutOpen");
    nb.outfn = sym(audio, 1, "sceAudioOutOutput");
    if (!nb.pcreate || !nb.sleepfn || !nb.mallocfn || !nb.openfn || !nb.outfn)
        OFF("out: a function is missing (pthread_create %llx, usleep %llx, malloc %llx, open %llx, output %llx): no sound on foot",
            (unsigned long long)nb.pcreate, (unsigned long long)nb.sleepfn, (unsigned long long)nb.mallocfn,
            (unsigned long long)nb.openfn, (unsigned long long)nb.outfn);
    /* the block must be unused, or hold an earlier start of ours: never write over something else's data */
    static const struct out_block none;
    if (memcmp(&B, &none, sizeof B) && (B.pcreate != nb.pcreate || B.outfn != nb.outfn))
        OFF("out: its data block is in use by something else: no sound on foot");
    nb.start_req = 1;
    if (!wr(OB, &nb, sizeof nb)) OFF("out: block write failed: no sound on foot");
    g_lent = lent;
    if (!wr_prot(BASE + OUT_SITE_RVA, OUT_SITE_JMP, 5)) OFF("out: jump write at the text lookup failed: no sound on foot");
    g_s = 1;
    g_at = now;
    L("out: start requested (open %llx, output %llx)", (unsigned long long)nb.openfn, (unsigned long long)nb.outfn);
    return 0;
}

long foot_audio_fill(void) {
    if (g_s != 2 || !rd(OB, &B, sizeof B) || B.magic != OB_MAGIC || !B.ring || B.port < 0) { g_on = 0; return -1; }
    if (!g_on || B.enable != 1) {                  /* first use, or the game cleared the block: from where the thread stands */
        uint32_t one = 1;
        g_w = B.rpos;
        if (!wr(OB + offsetof(struct out_block, wpos), &g_w, 4) || !wr(OB + offsetof(struct out_block, enable), &one, 4)) return -1;
        g_on = 1;
    }
    uint32_t q = g_w - B.rpos;
    if (q > OB_FRAMES) { g_w = B.rpos; wr(OB + offsetof(struct out_block, wpos), &g_w, 4); q = 0; }
    return (long)q;
}

void foot_audio_write(const int16_t *frames, uint32_t n) {
    while (n) {
        uint32_t at = g_w & (OB_FRAMES - 1), k = OB_FRAMES - at < n ? OB_FRAMES - at : n;
        if (!wr(B.ring + (uint64_t)at * 4, frames, (size_t)k * 4)) { L("out: ring write failed"); g_on = 0; return; }
        g_w += k; frames += k * 2; n -= k;
    }
    wr(OB + offsetof(struct out_block, wpos), &g_w, 4);
}

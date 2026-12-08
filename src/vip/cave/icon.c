/* One-shot icon hook inside the game (GTA VI 01.002.001): asks the game's UI for our own wheel picture.
 * A 5-byte jump at the start of the game's text lookup (RVA 0x1F6B340, called on game UI threads) leads here while the
 * payload wants something; the payload takes the jump out again once a pass is done. Every call goes on into the text
 * lookup itself: the lookup's own first 8 bytes run here, then a jump behind them (as cave/txt_cave.py does).
 * Pass 1 (IC.req = 1): one 128x128 RGBA image from the game's UI image factory (RVA 0x8EE1900, RawImage::Create(format 1,
 *   1 mip, &{w 128, h 128}, 0, 0, 0)), kept alive (+1 on its count at +8), stored in IC.img. It has no GPU texture yet
 *   (+0x10 = 0): the payload fills its pixels first.
 * Pass 2 (IC.req = 3): starts ONE helper thread (libkernel pthread_create, address from the payload) and returns at once.
 *   The helper calls the image's GetTexture (RVA 0x8EF1290, vtable slot 22) with the UI texture manager (IC.tm). Off the
 *   render thread that call queues the texture and waits until the render thread has made it, so it must never run on a
 *   game thread: only our own helper thread waits.
 * The same steps as VI-Patch's src/radioinject/icon.c; here the hook continues into the lookup instead of another cave.
 * Code pages are execute-only for the game: no constants in memory, data only through rip-relative access into IC.
 */
typedef unsigned int u32; typedef unsigned long long u64;

struct IC {                         /* bss, IC in icon.ld, 0x28 bytes */
    u32 req;                        /* +0x00 payload: 1 = make the image, 3 = make its texture; hook: 2 / 4 = taken */
    u32 done;                       /* +0x04 hook: 1 = image made, 2 = helper started, 4 = helper start failed; helper: 3 */
    u64 img;                        /* +0x08 hook: the image (0 = factory failed) */
    u64 tm;                         /* +0x10 payload: the UI texture manager */
    u64 pcreate;                    /* +0x18 payload: libkernel pthread_create */
    u64 tex;                        /* +0x20 helper: GetTexture result (0 = failed) */
};
extern struct IC IC __attribute__((visibility("hidden")));
extern u64 FACTORY(u64 a, u64 b, u64 *desc, u64 c, u64 d, u64 e) __attribute__((visibility("hidden")));
extern u64 GETTEX(u64 img, u64 tm) __attribute__((visibility("hidden")));

/* Entry from the jump at the lookup. Nothing to do (the usual case): the lookup's own first 8 bytes and on behind them,
   every register as it came. A request: every argument register (and xmm0..7) is kept around the C part. Entry stack
   is 8 mod 16 (the caller's call); nine pushes make it 0 mod 16 for the call. */
__asm__(
    ".section .text.0hook,\"ax\",@progbits\n"
    ".globl icon_hook\n"
    ".hidden icon_hook\n"
    "icon_hook:\n"
    "  cmpl $1, IC(%rip)\n"
    "  je 1f\n"
    "  cmpl $3, IC(%rip)\n"
    "  je 1f\n"
    "2:\n"
    "  .byte 0x55, 0x48, 0x89, 0xe5, 0x41, 0x57, 0x41, 0x56\n"   /* push rbp; mov rbp, rsp; push r15; push r14 */
    "  jmp SITE8\n"
    "1:\n"
    "  push %rax\n  push %rdi\n  push %rsi\n  push %rdx\n  push %rcx\n  push %r8\n  push %r9\n  push %r10\n  push %r11\n"
    "  sub $0x80, %rsp\n"
    "  movdqu %xmm0, 0x00(%rsp)\n  movdqu %xmm1, 0x10(%rsp)\n  movdqu %xmm2, 0x20(%rsp)\n  movdqu %xmm3, 0x30(%rsp)\n"
    "  movdqu %xmm4, 0x40(%rsp)\n  movdqu %xmm5, 0x50(%rsp)\n  movdqu %xmm6, 0x60(%rsp)\n  movdqu %xmm7, 0x70(%rsp)\n"
    "  call icon_body\n"
    "  movdqu 0x00(%rsp), %xmm0\n  movdqu 0x10(%rsp), %xmm1\n  movdqu 0x20(%rsp), %xmm2\n  movdqu 0x30(%rsp), %xmm3\n"
    "  movdqu 0x40(%rsp), %xmm4\n  movdqu 0x50(%rsp), %xmm5\n  movdqu 0x60(%rsp), %xmm6\n  movdqu 0x70(%rsp), %xmm7\n"
    "  add $0x80, %rsp\n"
    "  pop %r11\n  pop %r10\n  pop %r9\n  pop %r8\n  pop %rcx\n  pop %rdx\n  pop %rsi\n  pop %rdi\n  pop %rax\n"
    "  jmp 2b\n"
    ".text\n");

static void *icon_worker(void *arg) {
    volatile struct IC *c = &IC;
    (void)arg;
    u64 t = GETTEX(c->img, c->tm);
    c->tex = t;
    __atomic_store_n(&c->done, 3u, __ATOMIC_RELEASE);
    return 0;
}

/* The exchange makes sure only one game thread takes a request, however many run the lookup at once. */
__attribute__((visibility("hidden"), used)) void icon_body(void) {
    volatile struct IC *c = &IC;
    u32 r = c->req;
    if (r == 1 && __atomic_exchange_n(&c->req, 2u, __ATOMIC_ACQ_REL) == 1) {
        u64 desc = (0x80ull << 32) | 0x80ull;                  /* {u32 w = 128, u32 h = 128} */
        u64 img = FACTORY(1, 1, &desc, 0, 0, 0);
        if (img) __atomic_add_fetch((volatile u32 *)(img + 8), 1u, __ATOMIC_ACQ_REL);   /* ours: never released */
        c->img = img;
        c->done = 1;
    } else if (r == 3 && __atomic_exchange_n(&c->req, 4u, __ATOMIC_ACQ_REL) == 3) {
        u64 tid = 0;
        int (*pc)(u64 *, void *, void *(*)(void *), void *) = (int (*)(u64 *, void *, void *(*)(void *), void *))c->pcreate;
        int rc = (c->img && c->tm && pc) ? pc(&tid, 0, icon_worker, 0) : -1;
        if (c->done != 3) c->done = rc ? 4u : 2u;               /* the helper may already be done */
    }
}

/* The menu's copy thread inside the game (GTA VI 01.002.001), and the one-shot hook that starts it.
 *
 * Why: the payload's own writes into the frame-generation mod's picture buffers (graphics memory, see mvfg_bridge.h) are
 * far too slow, while its writes into ordinary game heap are fast. So the payload fills a staging buffer on the game's
 * heap, and this thread, running in the game, copies it into the picture buffer with a plain CPU copy.
 *
 * Start: a 5-byte jump at the start of the game's text lookup (RVA 0x1F6B340, called on game UI threads) leads to
 * rm_hook while the payload wants the thread (rb.start_req = 1). The hook runs the lookup's own first 8 bytes and
 * jumps behind them, every register as it came; with a request it first calls libkernel pthread_create (address
 * from the payload) once. The payload takes the jump out again afterwards. Same pattern as src/vip/cave/icon.c.
 *
 * The thread: copies its function pointers to its stack, takes a staging buffer from the game's malloc once and
 * publishes it in the block (rm_block.h). Then for ever: sleep 8 ms; when the block was cleared by the game, write it
 * again; when the payload's request number changed, check the request and copy. It writes only into one of the two
 * buffers named by the mod's bridge block, never into the one the mod shows right now. It never exits after the start.
 *
 * Code pages are execute-only for the game: no constants in memory, data only through rip-relative access into the
 * block and the bridge block, or on the stack. */
#include "../rm_block.h"
#include "../../player/mvfg_bridge.h"

typedef unsigned int u32; typedef unsigned long long u64; typedef unsigned char u8;

extern struct rm_block RB __attribute__((visibility("hidden")));
extern struct mvfg_bridge BRIDGE __attribute__((visibility("hidden")));
/* The block's address in a register: every field is then reached as [reg + offset] (4 bytes) instead of a 7-byte
   rip-relative operand, which keeps the code inside its 800 bytes. */
#define OPAQUE(p) ({ __typeof__(p) o_ = (p); __asm__("" : "+r"(o_)); o_; })

/* Entry from the jump at the lookup. Nothing to do (the usual case): the lookup's own first 8 bytes and on behind them.
   A request: every argument register (and xmm0..7) is kept around the C part. Entry stack is 8 mod 16 (the caller's
   call); nine pushes make it 0 mod 16 for the call. */
__asm__(
    ".section .text.0hook,\"ax\",@progbits\n"
    ".globl rm_hook\n"
    ".hidden rm_hook\n"
    "rm_hook:\n"
    "  cmpl $1, RB(%rip)\n"
    "  je 1f\n"
    "2:\n"
    "  .byte 0x55, 0x48, 0x89, 0xe5, 0x41, 0x57, 0x41, 0x56\n"   /* push rbp; mov rbp, rsp; push r15; push r14 */
    "  jmp SITE8\n"
    "1:\n"
    "  push %rax\n  push %rdi\n  push %rsi\n  push %rdx\n  push %rcx\n  push %r8\n  push %r9\n  push %r10\n  push %r11\n"
    "  sub $0x80, %rsp\n"
    "  movdqu %xmm0, 0x00(%rsp)\n  movdqu %xmm1, 0x10(%rsp)\n  movdqu %xmm2, 0x20(%rsp)\n  movdqu %xmm3, 0x30(%rsp)\n"
    "  movdqu %xmm4, 0x40(%rsp)\n  movdqu %xmm5, 0x50(%rsp)\n  movdqu %xmm6, 0x60(%rsp)\n  movdqu %xmm7, 0x70(%rsp)\n"
    "  call rm_body\n"
    "  movdqu 0x00(%rsp), %xmm0\n  movdqu 0x10(%rsp), %xmm1\n  movdqu 0x20(%rsp), %xmm2\n  movdqu 0x30(%rsp), %xmm3\n"
    "  movdqu 0x40(%rsp), %xmm4\n  movdqu 0x50(%rsp), %xmm5\n  movdqu 0x60(%rsp), %xmm6\n  movdqu 0x70(%rsp), %xmm7\n"
    "  add $0x80, %rsp\n"
    "  pop %r11\n  pop %r10\n  pop %r9\n  pop %r8\n  pop %rcx\n  pop %rdx\n  pop %rsi\n  pop %rdi\n  pop %rax\n"
    "  jmp 2b\n"
    ".text\n");

/* 1 when [dst, dst + len) lies inside one of the bridge's two buffers and that buffer is not the one the mod shows
   right now. len is at most the staging size, so dst - base + len cannot wrap. */
static int target_ok(u64 dst, u64 len) {
    volatile struct mvfg_bridge *f = OPAQUE(&BRIDGE);
    if (f->magic != MVFG_BRIDGE_MAGIC || f->buf_bytes != MVFG_BUF_BYTES) return 0;
    for (int i = 0; i < 2; i++) {
        u64 base = f->buf_va[i];
        if (!base || dst < base || dst - base > MVFG_BUF_BYTES - len) continue;
        return !(f->layer_magic == MVFG_LAYER_MAGIC && f->active == 1 && f->col_va == base);
    }
    return 0;
}

static void *rm_thread(void *arg) {
    volatile struct rm_block *b = OPAQUE(&RB);
    void *(*mal)(u64) = (void *(*)(u64))b->mallocfn;
    int (*nap)(u32) = (int (*)(u32))b->sleepfn;
    (void)arg;
    if (!mal || !nap) { b->status = RB_ST_NO_FUNCTIONS; return 0; }
    u64 size = MVFG_BUF_BYTES;
    u8 *stage;
    while (!(stage = (u8 *)mal(size)) && size > 0x80000) size >>= 1;   /* less heap: the payload sends pieces */
    if (!stage) { b->status = RB_ST_NO_MEMORY; return 0; }
    u64 seen = 0;
    for (int first = 1;; first = 0) {
        if (!first) nap(8000);
        /* the start, or the game cleared the block: publish it (again), the magic last, so the payload never sees
           the magic with half the fields */
        if (first || b->magic != RB_MAGIC || !b->stage || !b->size) {
            seen = b->req;
            b->done = seen;
            b->stage = (u64)stage;
            b->size = size;
            b->status = RB_ST_RUNNING;
            __atomic_store_n(&b->magic, RB_MAGIC, __ATOMIC_RELEASE);
            continue;
        }
        if (b->stage != (u64)stage) continue;                         /* a second thread's block: stay out of it */
        b->beat = b->beat + 1;
        u64 r = b->req;
        if (r == seen) continue;
        seen = r;
        u64 dst = b->dst, len = b->len, chk = b->check, res = RB_DONE_REFUSED;
        if (r && chk == (r ^ dst ^ len ^ RB_KEY) && len && len <= size && !(len & 63) && target_ok(dst, len)) {
            u64 t0 = __builtin_ia32_rdtsc();
            void *d = (void *)dst, *s = stage;
            u64 n = len;
            __asm__ volatile("rep movsb" : "+D"(d), "+S"(s), "+c"(n) : : "memory");
            b->ticks = __builtin_ia32_rdtsc() - t0;
            b->copies = b->copies + 1;
            res = RB_DONE_COPIED;
        }
        b->result = res;
        __atomic_store_n(&b->done, r, __ATOMIC_RELEASE);
    }
}

/* The compare-and-swap makes sure only one game thread takes the request, however many run the lookup at once. */
__attribute__((visibility("hidden"), used)) void rm_body(void) {
    volatile struct rm_block *b = OPAQUE(&RB);
    u32 one = 1;
    if (!__atomic_compare_exchange_n(&b->start_req, &one, 2u, 0, __ATOMIC_ACQ_REL, __ATOMIC_ACQUIRE)) return;
    int (*pc)(u64 *, void *, void *(*)(void *), void *) = (int (*)(u64 *, void *, void *(*)(void *), void *))b->pcreate;
    u64 tid = 0;
    int rc = pc ? pc(&tid, 0, rm_thread, 0) : -1;      /* the thread checks malloc and usleep itself */
    b->start_state = rc ? 4u : 2u;
}

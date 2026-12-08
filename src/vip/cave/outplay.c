/* The radio's audio output thread inside the game (GTA VI 01.002.001), and the one-shot hook that starts it.
 *
 * Why: while the player is on foot there is no car radio to carry the stream, so the payload plays its PCM straight to
 * the PS5's audio output. The payload writes 48 kHz stereo 16-bit PCM into a ring on the game's heap; this thread,
 * running in the game, hands it to the system's audio-out library in blocks of OB_GRAIN frames.
 *
 * Start: a 5-byte jump at the start of the game's text lookup (RVA 0x1F6B340, called on game UI threads) leads to
 * out_hook while the payload wants the thread (ob.start_req = 1). The hook runs the lookup's own first 8 bytes and
 * jumps behind them, every register as it came; with a request it first calls libkernel pthread_create (address
 * from the payload) once. The payload takes the jump out again afterwards. Same pattern as src/menu/cave/rmcopy.c.
 *
 * The thread: copies its function pointers to its stack, takes the ring from the game's malloc once and zeroes it.
 * Then for ever: when the block was cleared by the game, write it again; while the audio port is missing, open it
 * (on the first pass, then every 2 s while the open fails); when enabled and at least OB_GRAIN frames are waiting, output one block (the
 * call blocks until the port takes it, about 10 ms, which paces the loop). It reads the ring only through its own
 * stack copy of the pointer, with an offset masked into the ring, whatever the block holds. It never exits after the
 * malloc.
 *
 * Code pages are execute-only for the game: no constants in memory, data only through rip-relative access into the
 * block, or on the stack. */
#include "../out_block.h"

typedef unsigned int u32; typedef unsigned long long u64; typedef unsigned char u8;

extern struct out_block OB __attribute__((visibility("hidden")));
/* The block's address in a register: every field is then reached as [reg + offset] instead of a 7-byte rip-relative
   operand, which keeps the code inside its 800 bytes. */
#define OPAQUE(p) ({ __typeof__(p) o_ = (p); __asm__("" : "+r"(o_)); o_; })

/* Entry from the jump at the lookup. Nothing to do (the usual case): the lookup's own first 8 bytes and on behind them.
   A request: every argument register (and xmm0..7) is kept around the C part. Entry stack is 8 mod 16 (the caller's
   call); nine pushes make it 0 mod 16 for the call. */
__asm__(
    ".section .text.0hook,\"ax\",@progbits\n"
    ".globl out_hook\n"
    ".hidden out_hook\n"
    "out_hook:\n"
    "  cmpl $1, OB(%rip)\n"
    "  je 1f\n"
    "2:\n"
    "  .byte 0x55, 0x48, 0x89, 0xe5, 0x41, 0x57, 0x41, 0x56\n"   /* push rbp; mov rbp, rsp; push r15; push r14 */
    "  jmp SITE8\n"
    "1:\n"
    "  push %rax\n  push %rdi\n  push %rsi\n  push %rdx\n  push %rcx\n  push %r8\n  push %r9\n  push %r10\n  push %r11\n"
    "  sub $0x80, %rsp\n"
    "  movdqu %xmm0, 0x00(%rsp)\n  movdqu %xmm1, 0x10(%rsp)\n  movdqu %xmm2, 0x20(%rsp)\n  movdqu %xmm3, 0x30(%rsp)\n"
    "  movdqu %xmm4, 0x40(%rsp)\n  movdqu %xmm5, 0x50(%rsp)\n  movdqu %xmm6, 0x60(%rsp)\n  movdqu %xmm7, 0x70(%rsp)\n"
    "  call out_body\n"
    "  movdqu 0x00(%rsp), %xmm0\n  movdqu 0x10(%rsp), %xmm1\n  movdqu 0x20(%rsp), %xmm2\n  movdqu 0x30(%rsp), %xmm3\n"
    "  movdqu 0x40(%rsp), %xmm4\n  movdqu 0x50(%rsp), %xmm5\n  movdqu 0x60(%rsp), %xmm6\n  movdqu 0x70(%rsp), %xmm7\n"
    "  add $0x80, %rsp\n"
    "  pop %r11\n  pop %r10\n  pop %r9\n  pop %r8\n  pop %rcx\n  pop %rdx\n  pop %rsi\n  pop %rdi\n  pop %rax\n"
    "  jmp 2b\n"
    ".text\n");

typedef int (*open_fn)(int user, int type, int index, u32 len, u32 freq, u32 param);
typedef int (*out_fn)(int handle, const void *ptr);

static void *out_thread(void *arg) {
    volatile struct out_block *b = OPAQUE(&OB);
    void *(*mal)(u64) = (void *(*)(u64))b->mallocfn;
    int (*nap)(u32) = (int (*)(u32))b->sleepfn;
    open_fn opn = (open_fn)b->openfn;
    out_fn out = (out_fn)b->outfn;
    (void)arg;
    if (!mal || !nap || !opn || !out) { b->status = OB_ST_NO_FUNCTIONS; return 0; }
    u8 *ring = (u8 *)mal((u64)OB_FRAMES * 4);
    if (!ring) { b->status = OB_ST_NO_MEMORY; return 0; }
    for (u32 i = 0; i < OB_FRAMES; i++) ((volatile u32 *)ring)[i] = 0;   /* volatile: no memset call */
    int port = -1;                      /* the first pass after the publish opens the port */
    u32 rpos = 0;
    for (;;) {
        u32 wait = 5000;
        if (b->magic != OB_MAGIC || !b->ring) {
            /* the start, or the game cleared the block: publish it (again), the magic last, so the payload never sees
               the magic with half the fields. rpos restarts at the payload's wpos, rounded down to a block, so nothing
               stale plays and every block stays whole inside the ring. A thread started while another one's block is
               in place never publishes and never opens a port: one player per game. */
            rpos = b->wpos & ~(OB_GRAIN - 1);
            b->rpos = rpos;
            b->ring = (u64)ring;
            b->frames = OB_FRAMES;
            b->port = port;
            b->status = port < 0 ? OB_ST_NO_PORT : OB_ST_RUNNING;
            __atomic_store_n(&b->magic, OB_MAGIC, __ATOMIC_RELEASE);
        } else if (b->ring == (u64)ring) {                            /* else a second thread's block: stay out of it */
            b->beat = b->beat + 1;
            if (port < 0) {
                /* user 255 = system, type 0 = main, index 0, OB_GRAIN frames, 48 kHz, param 1 = 16-bit stereo */
                port = opn(255, 0, 0, OB_GRAIN, 48000, 1);
                b->port = port;
                b->status = port < 0 ? OB_ST_NO_PORT : OB_ST_RUNNING;
                if (port < 0) wait = 2000000;
            } else {
                u32 w = b->wpos, n = w - rpos;
                if (n > OB_FRAMES) {                                  /* overrun or a restarted payload: skip ahead */
                    rpos = w & ~(OB_GRAIN - 1);
                    b->rpos = rpos;
                } else if (b->enable == 1 && n >= OB_GRAIN) {
                    /* the mask keeps the block inside the ring even if rpos were not a multiple of OB_GRAIN */
                    int r = out(port, ring + (u64)(rpos & ((OB_FRAMES - 1) & ~(OB_GRAIN - 1))) * 4);
                    rpos += OB_GRAIN;
                    b->rpos = rpos;
                    b->played = b->played + 1;
                    wait = 0;
                    if (r < 0) { b->last_error = r; wait = 20000; }
                }
            }
        }
        if (wait) nap(wait);
    }
}

/* The compare-and-swap makes sure only one game thread takes the request, however many run the lookup at once. */
__attribute__((visibility("hidden"), used)) void out_body(void) {
    volatile struct out_block *b = OPAQUE(&OB);
    u32 one = 1;
    if (!__atomic_compare_exchange_n(&b->start_req, &one, 2u, 0, __ATOMIC_ACQ_REL, __ATOMIC_ACQUIRE)) return;
    int (*pc)(u64 *, void *, void *(*)(void *), void *) = (int (*)(u64 *, void *, void *(*)(void *), void *))b->pcreate;
    u64 tid = 0;
    int rc = pc ? pc(&tid, 0, out_thread, 0) : -1;     /* the thread checks its other functions itself */
    b->start_state = rc ? 4u : 2u;
}

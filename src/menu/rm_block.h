/* rm_block.h - the block between radiomenu (a payload) and its copy thread inside the game (cave/rmcopy.c).
 * It lives in the tail of the game's .bss at RVA 0xE7C6500 (RB_RVA), 0x100 bytes reserved. The game clears parts of
 * that tail now and then: the thread keeps everything it needs on its own stack and writes its fields again when it
 * finds them cleared; the payload writes its request again when a request goes unanswered.
 * Shared by the payload and the in-game code, so both agree on every offset. */
#pragma once
#include <stdint.h>

#define RB_RVA 0xE7C6500u
#define RB_SPAN 0x100u
#define RB_MAGIC UINT64_C(0x59504F43554E454D)   /* "MENUCOPY": the thread runs and the fields below are its own */
#define RB_KEY UINT64_C(0x3A5C96E1D2B4F087)     /* check = req ^ dst ^ len ^ RB_KEY: a half-cleared request is refused */

enum {                       /* rb.status, written by the thread */
    RB_ST_RUNNING = 1,
    RB_ST_NO_FUNCTIONS = 4,  /* malloc or usleep missing in the block when it started: it ended */
    RB_ST_NO_MEMORY = 5,     /* malloc gave nothing: it ended */
};
enum { RB_DONE_COPIED = 1, RB_DONE_REFUSED = 2 };   /* rb.result */

struct rm_block {
    uint32_t start_req;      /* +0x00 payload: 1 = start the thread; hook: 2 = taken */
    uint32_t start_state;    /* +0x04 hook: 2 = pthread_create succeeded, 4 = it failed */
    uint64_t pcreate;        /* +0x08 payload: libkernel pthread_create */
    uint64_t mallocfn;       /* +0x10 payload: libc malloc */
    uint64_t sleepfn;        /* +0x18 payload: libkernel usleep */
    uint64_t magic;          /* +0x20 thread: RB_MAGIC, written last */
    uint64_t stage;          /* +0x28 thread: its staging buffer on the game's heap */
    uint64_t size;           /* +0x30 thread: the staging buffer's size */
    uint64_t beat;           /* +0x38 thread: +1 on every pass (about every 8 ms) */
    uint64_t req;            /* +0x40 payload: request number, written after dst / len / check */
    uint64_t dst;            /* +0x48 payload: where the copy goes (inside one of the bridge's two buffers, mvfg_bridge.h) */
    uint64_t len;            /* +0x50 payload: how many bytes from the start of the staging buffer */
    uint64_t check;          /* +0x58 payload: req ^ dst ^ len ^ RB_KEY */
    uint64_t done;           /* +0x60 thread: the last request it handled */
    uint64_t result;         /* +0x68 thread: RB_DONE_* of that request */
    uint64_t ticks;          /* +0x70 thread: TSC ticks of that copy */
    uint64_t copies;         /* +0x78 thread: copies made */
    uint32_t status;         /* +0x80 thread: RB_ST_* */
    uint32_t pad;
};
_Static_assert(sizeof(struct rm_block) == 0x88 && sizeof(struct rm_block) <= RB_SPAN, "rm_block layout");

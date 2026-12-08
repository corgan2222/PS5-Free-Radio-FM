/* out_block.h - the block between the radio payload and its audio output thread inside the game (cave/outplay.c).
 * It lives in the tail of the game's .bss at RVA 0xE7C6600 (OB_RVA), 0x100 bytes reserved. The game clears parts of
 * that tail now and then: the thread keeps everything it needs on its own stack and writes its fields again when it
 * finds them cleared (magic gone or ring 0). A cleared block also clears enable and wpos: the payload then waits for
 * the magic, takes rpos as its new write position and sets enable again.
 *
 * The ring: OB_FRAMES stereo frames of signed 16-bit PCM at 48 kHz (4 bytes a frame) on the game's heap. The payload
 * writes frames at (wpos & (OB_FRAMES - 1)), then advances wpos. The thread hands OB_GRAIN frames at a time to the
 * audio output and advances rpos by OB_GRAIN. Both counters run free and wrap at 2^32.
 * The payload keeps wpos - rpos <= OB_FRAMES - OB_GRAIN: the block the output got last may still be read while the
 * thread waits in the next call. More than OB_FRAMES ahead counts as an overrun: the thread skips to wpos.
 * Shared by the payload and the in-game code, so both agree on every offset. */
#pragma once
#include <stdint.h>

#define OB_RVA 0xE7C6600u
#define OB_SPAN 0x100u
#define OB_MAGIC UINT64_C(0x4C5054554F445541)   /* "AUDOUTPL": the thread runs and the fields below are its own */
#define OB_FRAMES 32768u                          /* ring capacity in stereo frames, a power of two */
#define OB_GRAIN 512u                             /* frames per output call, the port's length */

enum {                        /* ob.status, written by the thread */
    OB_ST_RUNNING = 1,        /* port open, playing when enabled */
    OB_ST_NO_PORT = 3,        /* sceAudioOutOpen failed (result in port): it retries every 2 s */
    OB_ST_NO_FUNCTIONS = 4,   /* malloc, usleep, open or output missing in the block when it started: it ended */
    OB_ST_NO_MEMORY = 5,      /* malloc gave nothing: it ended */
};

struct out_block {
    uint32_t start_req;       /* +0x00 payload: 1 = start the thread; hook: 2 = taken */
    uint32_t start_state;     /* +0x04 hook: 2 = pthread_create succeeded, 4 = it failed */
    uint64_t pcreate;         /* +0x08 payload: libkernel pthread_create */
    uint64_t mallocfn;        /* +0x10 payload: libc malloc */
    uint64_t sleepfn;         /* +0x18 payload: libkernel usleep */
    uint64_t openfn;          /* +0x20 payload: libSceAudioOut sceAudioOutOpen */
    uint64_t outfn;           /* +0x28 payload: libSceAudioOut sceAudioOutOutput */
    uint64_t magic;           /* +0x30 thread: OB_MAGIC, written last */
    uint64_t ring;            /* +0x38 thread: the PCM ring on the game's heap */
    uint32_t frames;          /* +0x40 thread: ring capacity in frames (OB_FRAMES) */
    int32_t port;             /* +0x44 thread: handle from sceAudioOutOpen; negative = the error it returned */
    uint32_t wpos;            /* +0x48 payload: frames written so far, written after the PCM */
    uint32_t rpos;            /* +0x4C thread: frames handed to the output so far, a multiple of OB_GRAIN */
    uint32_t enable;          /* +0x50 payload: 1 = play */
    uint32_t status;          /* +0x54 thread: OB_ST_* */
    uint64_t beat;            /* +0x58 thread: +1 on every pass */
    uint64_t played;          /* +0x60 thread: output calls made */
    int32_t last_error;       /* +0x68 thread: last negative result of an output call */
    uint32_t pad;
};
_Static_assert(sizeof(struct out_block) == 0x70 && sizeof(struct out_block) <= OB_SPAN, "out_block layout");

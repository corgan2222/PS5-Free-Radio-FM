/* Runs inside the game as slot 0 of the wave player vtable, in place of the game's GenerateFrame (RVA 0x6049F0).
 *
 * The game keeps calling its own GenerateFrame first, so every wave player behaves as before. Only a wave player
 * of the station named in the shared state then gets its mixer channel buffers overwritten with our PCM, taken
 * from a ring that the radio player process fills from outside the game.
 *
 * The mixer may ask several wave players of the same station (car radio, portable radio, left and right) within
 * one tick. The first one per tick converts 256 frames from the ring into a float block; all of them copy that
 * block, so every source of the station plays the same audio.
 *
 * Constraints of the place this code runs in:
 * - code pages are execute-only, so no constant may live in memory; float constants are built from integer
 *   immediates and the link fails if anything ends up in .rodata;
 * - it runs on the game's audio thread: fixed work per call, no waiting, no library calls;
 * - the whole function is linked to start at offset 0 of the cave, which is what the vtable slot points to.
 */
typedef unsigned char u8;
typedef unsigned short u16;
typedef unsigned int u32;
typedef unsigned long long u64;
typedef short s16;

#define HIDDEN __attribute__((visibility("hidden")))
#define INLINE static inline __attribute__((always_inline))

#define STATE_MAGIC 0x44415249u          /* written by the player once the block below is valid */
#define RING_FRAMES 65536u               /* stereo int16 frames; must stay a power of two */
#define MIX_BLOCK_BYTES 0xC00u           /* float scratch block at the start of the ring */
#define FRAMES_PER_TICK 256u             /* the mixer consumes 256 frames per channel per tick */
#define NO_SLOT 0xFFFFu
#define MAX_CHANNELS 8u

/* Offsets inside game objects (game version 01.002.001). */
#define WP_SLOTS 0x08                    /* u16[]: mixer channel index per channel of the wave player */
#define WP_SOUND_ID 0x34                 /* u16: sound id of the station this wave player belongs to */
#define WP_CHANNELS 0x78                 /* u16: number of channels */
#define AUDIO_TICK 0x1548                /* u32 in the audio globals: mixer tick counter */
#define OUT_BUFFERS 0x28                 /* u64 in the output object: base of the mixer channel buffers */
#define CHANNEL_STRIDE 0x400u            /* one channel buffer: 256 floats */

/* Shared with the player (struct ri_st in vipradio.c); the player clears 0x80 bytes before first use. */
struct hook_state {
    u64 alloc;          /* +0x00 player: the game's malloc */
    u64 ring;           /* +0x08 hook: MIX_BLOCK_BYTES scratch, then RING_FRAMES frames */
    u32 write_pos;      /* +0x10 player: frames written, free-running */
    u32 read_pos;       /* +0x14 hook: frames consumed, free-running */
    u32 station;        /* +0x18 player: sound id to replace, 0xFFFF for none */
    u32 last_tick;      /* +0x1C hook: mixer tick of the last converted block */
    float gain;         /* +0x20 player: volume / 32768 */
    u32 spare;          /* +0x24 */
    u32 alloc_claimed;  /* +0x28 hook: set by the one call that allocates the ring */
    u32 magic;          /* +0x2C player: STATE_MAGIC */
    u32 n_calls;        /* +0x30 */
    u32 n_hits;         /* +0x34 calls that wrote our audio */
    u32 n_underruns;    /* +0x38 ticks with fewer than 256 frames queued */
    u32 n_allocs;       /* +0x3C */
    u32 flush_req;      /* +0x40 player: changes when queued audio must be dropped */
    u32 flush_done;     /* +0x44 hook: last flush_req acted on */
    u32 n_blocks;       /* +0x48 blocks taken from the ring */
    u32 last_channels;  /* +0x4C channel count of the last hit */
};

/* Addresses come from link.ld. */
extern struct hook_state hook_state HIDDEN;
extern u64 audio_globals HIDDEN;
extern u64 mixer_out HIDDEN;
extern u8 game_generate_frame(void *wave_player) HIDDEN;

INLINE u16 rd16(const u8 *base, u32 off) { return *(const volatile u16 *)(base + off); }

/* A float from its bit pattern, kept in a register so the compiler cannot turn it into a memory constant. */
INLINE float float_bits(u32 bits) {
    __asm__("" : "+r"(bits));
    float f;
    __builtin_memcpy(&f, &bits, sizeof f);
    return f;
}

/* Ring frames from `first` on, scaled, into the block: left, right, and their average for mono sources. */
INLINE void convert_block(float *left, const u32 *frames, u32 first, float gain) {
    float *right = left + FRAMES_PER_TICK, *mono = right + FRAMES_PER_TICK;
    float half = float_bits(0x3F000000u);
    for (u32 n = 0; n < FRAMES_PER_TICK; n++) {
        u32 pair = frames[(first + n) & (RING_FRAMES - 1)];
        float l = (float)(s16)pair * gain;
        float r = (float)(s16)(pair >> 16) * gain;
        left[n] = l;
        right[n] = r;
        mono[n] = (l + r) * half;
    }
}

/* String instructions keep these two fills short; the cave has room for only a few hundred bytes. */
INLINE void silence_block(float *block) {
    u64 words = 3 * FRAMES_PER_TICK / 2;
    __asm__ volatile("rep stosq" : "+D"(block), "+c"(words) : "a"(0ull) : "memory");
}

/* One channel buffer is exactly one 256-float row of the block. */
INLINE void copy_row(float *dst, const float *src) {
    u64 words = FRAMES_PER_TICK / 2;
    __asm__ volatile("rep movsq" : "+D"(dst), "+S"(src), "+c"(words) : : "memory");
}

/* Called once per mixer tick, by whichever wave player wins the tick: refills the block and moves read_pos. */
INLINE void advance_ring(volatile struct hook_state *st, u8 *ring) {
    u32 wpos = st->write_pos, rpos = st->read_pos;
    u32 req = st->flush_req;
    if (req != st->flush_done) {            /* track changed: skip everything queued so far */
        st->flush_done = req;
        rpos = wpos;
    }
    if (wpos - rpos > RING_FRAMES) rpos = wpos;   /* writer restarted or lapped us: resync, nothing queued */
    float *block = (float *)ring;
    if (wpos - rpos < FRAMES_PER_TICK) {
        /* Not enough queued: play silence rather than letting the game's own song through. */
        silence_block(block);
        st->n_underruns++;
    } else {
        convert_block(block, (const u32 *)(ring + MIX_BLOCK_BYTES), rpos, st->gain);
        rpos += FRAMES_PER_TICK;
        st->n_blocks++;
    }
    st->read_pos = rpos;
}

/* The ring does not exist until the first call: only the game's own malloc gives memory the game can see.
   The atomic claim makes sure only one audio thread ever allocates. */
INLINE void allocate_ring(volatile struct hook_state *st) {
    if (!st->alloc || __atomic_exchange_n(&st->alloc_claimed, 1u, __ATOMIC_ACQ_REL)) return;
    void *(*game_malloc)(u64) = (void *(*)(u64))st->alloc;
    void *mem = game_malloc(MIX_BLOCK_BYTES + RING_FRAMES * 4u);
    st->n_allocs++;
    if (mem) st->ring = (u64)mem;
}

u8 radio_hook_frame(u8 *wp) {
    u8 produced = game_generate_frame(wp);
    volatile struct hook_state *st = &hook_state;
    if (st->magic != STATE_MAGIC) return produced;
    st->n_calls++;

    u8 *ring = (u8 *)st->ring;
    if (!ring) {
        allocate_ring(st);
        return produced;
    }
    if (!produced || rd16(wp, WP_SOUND_ID) != (u16)st->station) return produced;

    u64 globals = audio_globals, out = mixer_out;
    if (!globals || !out) return produced;
    u8 *buffers = *(u8 *const *)(out + OUT_BUFFERS);
    if (!buffers) return produced;

    u32 tick = *(const volatile u32 *)(globals + AUDIO_TICK);
    u32 seen = st->last_tick;
    if (tick != seen && __atomic_compare_exchange_n(&st->last_tick, &seen, tick, 0, __ATOMIC_ACQ_REL, __ATOMIC_RELAXED))
        advance_ring(st, ring);

    const float *block = (const float *)ring;
    u32 channels = rd16(wp, WP_CHANNELS);
    if (channels > MAX_CHANNELS) channels = MAX_CHANNELS;
    for (u32 c = 0; c < channels; c++) {
        u32 slot = rd16(wp, WP_SLOTS + 2 * c);
        if (slot == NO_SLOT) continue;
        u32 row = channels == 1 ? 2 : (c & 1);   /* 0 left, 1 right, 2 mono */
        copy_row((float *)(buffers + (u64)slot * CHANNEL_STRIDE), block + row * FRAMES_PER_TICK);
    }
    st->last_channels = channels;
    st->n_hits++;
    return produced;
}

/* Host test of src/vip/cave/radio_hook.c, the code that runs inside the game as the wave player's GenerateFrame.
 *
 * The hook is included as plain C. The game around it is faked: the original GenerateFrame, the audio globals with
 * the mixer tick, the output object with the channel buffers, the game's malloc and a wave player object. The player
 * side is modelled the way vipradio.c drives it (ri_fill, ri_write, ri_flush, put_gain): it only ever touches the
 * shared state through its byte offsets, so the test checks the contract, not the hook's own struct.
 *
 *   clang -Wall -Wextra -g -fsanitize=address,undefined -o /tmp/t tests/radio_hook_test.c && /tmp/t
 *
 * Another implementation of the same hook can be checked with -DHOOK_SRC='"path.c"' plus -D renames of its four
 * external symbols and its entry point to the names used here.
 */
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#ifndef HOOK_SRC
#define HOOK_SRC "../src/vip/cave/radio_hook.c"
#endif
#include HOOK_SRC

/* The contract, as the player sees it (vipradio.c, vip_game.c). */
#define C_MAGIC 0x44415249u
#define C_NFR 65536u
#define C_BLK 0xC00u
#define C_RING_BYTES (C_BLK + C_NFR * 4u)
#define O_MALLOC 0x00
#define O_RING 0x08
#define O_WPOS 0x10
#define O_RPOS 0x14
#define O_TARGET 0x18
#define O_GAIN 0x20
#define O_LOCK 0x28
#define O_VER 0x2C
#define O_CALLS 0x30
#define O_HITS 0x34
#define O_UNDER 0x38
#define O_ALLOCS 0x3C
#define O_FLUSHREQ 0x40
#define O_FLUSHSEEN 0x44
#define O_BLOCKS 0x48
#define O_LASTCH 0x4C

/* Storage for the symbols the hook declares extern; in the game the linker script places them. */
__typeof__(hook_state) hook_state;
unsigned long long audio_globals, mixer_out;

static int failures;
#define CHECK(c) do { if (!(c)) { failures++; fprintf(stderr, "%s:%d: CHECK(%s) failed\n", __FILE__, __LINE__, #c); } } while (0)

static uint32_t *st32(unsigned off) { return (uint32_t *)((unsigned char *)&hook_state + off); }
static uint64_t *st64(unsigned off) { return (uint64_t *)((unsigned char *)&hook_state + off); }
static void set_gain(float g) { memcpy(st32(O_GAIN), &g, 4); }

/* --- the fake game --- */
#define SLOTS 16
#define GAME_MARK 12345.0f                /* what the game's own GenerateFrame leaves in the channel buffers */
static unsigned char generate_result = 1;
static int generate_calls;
static unsigned char globals_obj[0x1550];
static unsigned char out_obj[0x30];
static float *buffers;                    /* SLOTS * 256 floats */

unsigned char game_generate_frame(void *wp) {
    (void)wp;
    generate_calls++;
    for (unsigned i = 0; i < SLOTS * 256u; i++) buffers[i] = GAME_MARK;
    return generate_result;
}

static int malloc_calls;
static size_t malloc_size;
static int malloc_fails;
static void *fake_malloc(unsigned long long n) {
    malloc_calls++;
    malloc_size = (size_t)n;
    return malloc_fails ? NULL : calloc(1, (size_t)n);
}

static void set_tick(uint32_t t) { memcpy(globals_obj + 0x1548, &t, 4); }

struct wave_player { _Alignas(16) unsigned char raw[0x80]; };
static void wp_init(struct wave_player *w, uint16_t sound_id, uint16_t channels, const uint16_t *slots) {
    memset(w->raw, 0, sizeof w->raw);
    memcpy(w->raw + 0x34, &sound_id, 2);
    memcpy(w->raw + 0x78, &channels, 2);
    for (unsigned i = 0; i < channels && i < 8; i++) memcpy(w->raw + 0x08 + 2 * i, &slots[i], 2);
}
static unsigned char call(struct wave_player *w) { return radio_hook_frame(w->raw); }

/* --- the player side, as vipradio.c does it --- */
static uint32_t player_w;
static int16_t pcm_l(uint32_t n) { return (int16_t)(n * 7u - 900u); }
static int16_t pcm_r(uint32_t n) { return (int16_t)(0u - n * 3u); }
static void player_write(uint32_t count) {         /* frame number n carries pcm_l(n), pcm_r(n) */
    unsigned char *ring = (unsigned char *)(uintptr_t)*st64(O_RING);
    for (uint32_t k = 0; k < count; k++, player_w++) {
        int16_t f[2] = { pcm_l(player_w), pcm_r(player_w) };
        memcpy(ring + C_BLK + (size_t)(player_w & (C_NFR - 1)) * 4, f, 4);
    }
    *st32(O_WPOS) = player_w;
}
static void player_jump(uint32_t pos) { player_w = pos; *st32(O_WPOS) = pos; *st32(O_RPOS) = pos; }

static void fresh_state(void) {                    /* what vip_game.c install() writes */
    memset(&hook_state, 0, sizeof hook_state);
    *st32(O_TARGET) = 0xFFFF;
    set_gain(1.0f / 32768.0f);
    *st64(O_MALLOC) = (uint64_t)(uintptr_t)fake_malloc;
    *st32(O_VER) = C_MAGIC;
}

static float *slot_buf(unsigned s) { return buffers + s * 256u; }
static int slot_is(unsigned s, float v) {
    for (unsigned i = 0; i < 256; i++) if (slot_buf(s)[i] != v) return 0;
    return 1;
}
/* Frames first..first+255, one side, scaled by g; side 0 left, 1 right, 2 mono. */
static int slot_has(unsigned s, uint32_t first, int side, float g) {
    for (unsigned i = 0; i < 256; i++) {
        float l = (float)pcm_l(first + i) * g, r = (float)pcm_r(first + i) * g;
        float want = side == 0 ? l : side == 1 ? r : (l + r) * 0.5f;
        if (slot_buf(s)[i] != want) { fprintf(stderr, "slot %u frame %u: %g, want %g\n", s, i, slot_buf(s)[i], want); return 0; }
    }
    return 1;
}
static int others_untouched(const unsigned *used, unsigned n) {
    for (unsigned s = 0; s < SLOTS; s++) {
        int u = 0;
        for (unsigned i = 0; i < n; i++) u |= used[i] == s;
        if (!u && !slot_is(s, GAME_MARK)) { fprintf(stderr, "slot %u was written\n", s); return 0; }
    }
    return 1;
}
static uint64_t pcm_sum(void) {                    /* the hook must never write into the PCM part of the ring */
    const unsigned char *ring = (const unsigned char *)(uintptr_t)*st64(O_RING);
    uint64_t h = 1469598103934665603ull;
    for (size_t i = C_BLK; i < C_RING_BYTES; i++) h = (h ^ ring[i]) * 1099511628211ull;
    return h;
}

int main(void) {
    buffers = malloc(SLOTS * 256u * sizeof(float));
    uint64_t gp = (uint64_t)(uintptr_t)globals_obj, bp = (uint64_t)(uintptr_t)buffers;
    memcpy(out_obj + 0x28, &bp, 8);
    audio_globals = gp;
    mixer_out = (uint64_t)(uintptr_t)out_obj;
    CHECK(sizeof hook_state >= 0x50);

    const uint16_t sid = 0x1234;
    struct wave_player car, portable, mono, other, wide;
    const uint16_t car_slots[2] = { 3, 4 }, port_slots[2] = { 6, 0xFFFF }, mono_slot[1] = { 8 }, other_slots[2] = { 10, 11 };
    uint16_t wide_slots[8] = { 1, 2, 5, 7, 9, 12, 13, 14 };
    wp_init(&car, sid, 2, car_slots);
    wp_init(&portable, sid, 2, port_slots);
    wp_init(&mono, sid, 1, mono_slot);
    wp_init(&other, 0x999, 2, other_slots);
    wp_init(&wide, sid, 8, wide_slots);
    uint16_t many = 12;
    memcpy(wide.raw + 0x78, &many, 2);             /* more channels than the hook handles: it stops at 8 */

    /* No magic: the game's frame passes untouched, nothing is counted or allocated. */
    memset(&hook_state, 0, sizeof hook_state);
    *st64(O_MALLOC) = (uint64_t)(uintptr_t)fake_malloc;
    generate_result = 7;
    CHECK(call(&car) == 7);
    CHECK(generate_calls == 1 && malloc_calls == 0 && *st32(O_CALLS) == 0 && slot_is(3, GAME_MARK));

    /* First calls with magic: the ring is allocated through the supplied pointer, exactly once. */
    fresh_state();
    generate_result = 1;
    CHECK(call(&car) == 1);
    CHECK(malloc_calls == 1 && malloc_size == C_RING_BYTES && *st64(O_RING) != 0);
    CHECK(*st32(O_ALLOCS) == 1 && *st32(O_CALLS) == 1 && *st32(O_LOCK) != 0);
    CHECK(slot_is(3, GAME_MARK));                  /* the allocating call leaves the game's frame alone */
    void *ring_mem = (void *)(uintptr_t)*st64(O_RING);
    call(&car);
    call(&portable);
    CHECK(malloc_calls == 1 && *st32(O_CALLS) == 3);

    /* The player sees the ring and starts where the hook reads (ri_fill). */
    *st32(O_TARGET) = sid;
    player_jump(*st32(O_RPOS));
    uint64_t sum = pcm_sum();

    /* Nothing queued: silence, read position stays. */
    set_tick(1);
    call(&car);
    CHECK(slot_is(3, 0.0f) && slot_is(4, 0.0f));
    CHECK(*st32(O_RPOS) == player_w && *st32(O_UNDER) == 1 && *st32(O_BLOCKS) == 0);

    /* Fewer than 256 frames queued: still silence, and the read position never passes the write position. */
    player_write(100);
    set_tick(2);
    call(&car);
    CHECK(slot_is(3, 0.0f) && *st32(O_RPOS) == player_w - 100 && *st32(O_UNDER) == 2);

    /* Enough queued: 256 frames in order, gain applied, left and right on their channels. */
    player_write(1000);
    sum = pcm_sum();
    set_gain(2.0f);
    uint32_t r0 = *st32(O_RPOS);
    set_tick(3);
    CHECK(call(&car) == 1);
    CHECK(slot_has(3, r0, 0, 2.0f) && slot_has(4, r0, 1, 2.0f));
    CHECK(*st32(O_RPOS) == r0 + 256 && *st32(O_BLOCKS) == 1 && *st32(O_LASTCH) == 2);
    { unsigned used[] = { 3, 4 }; CHECK(others_untouched(used, 2)); }

    /* Same tick, other sources of the station: the same block, no second advance; slot 0xFFFF is skipped. */
    call(&portable);
    CHECK(slot_has(6, r0, 0, 2.0f) && *st32(O_RPOS) == r0 + 256);
    { unsigned used[] = { 6 }; CHECK(others_untouched(used, 1)); }
    call(&mono);
    CHECK(slot_has(8, r0, 2, 2.0f) && *st32(O_LASTCH) == 1);
    call(&wide);
    CHECK(*st32(O_LASTCH) == 8);
    for (unsigned i = 0; i < 8; i++) CHECK(slot_has(wide_slots[i], r0, (int)(i & 1), 2.0f));
    { unsigned used[] = { 1, 2, 5, 7, 9, 12, 13, 14 }; CHECK(others_untouched(used, 8)); }
    CHECK(*st32(O_HITS) == 6 && *st32(O_BLOCKS) == 1);   /* the two silent ticks above were hits too */

    /* A station that is not the target, or a frame the game did not produce: the game's audio stays. */
    call(&other);
    CHECK(slot_is(10, GAME_MARK) && slot_is(11, GAME_MARK));
    set_tick(4);
    generate_result = 0;
    CHECK(call(&car) == 0);
    CHECK(slot_is(3, GAME_MARK) && *st32(O_RPOS) == r0 + 256);
    generate_result = 1;

    /* Next tick: the next 256 frames, with the new gain. */
    set_gain(0.25f);
    call(&car);
    CHECK(slot_has(3, r0 + 256, 0, 0.25f) && slot_has(4, r0 + 256, 1, 0.25f) && *st32(O_RPOS) == r0 + 512);

    /* No audio globals or no output object: nothing happens, the tick is not used up. */
    audio_globals = 0;
    set_tick(5);
    call(&car);
    CHECK(slot_is(3, GAME_MARK) && *st32(O_RPOS) == r0 + 512);
    audio_globals = gp;
    uint64_t zero = 0;
    memcpy(out_obj + 0x28, &zero, 8);
    call(&car);
    CHECK(slot_is(3, GAME_MARK) && *st32(O_RPOS) == r0 + 512);
    memcpy(out_obj + 0x28, &bp, 8);
    call(&car);
    CHECK(slot_has(3, r0 + 512, 0, 0.25f) && *st32(O_RPOS) == r0 + 768);

    /* Flush (next track): everything queued is dropped, the tick plays silence. */
    (*st32(O_FLUSHREQ))++;
    set_tick(6);
    call(&car);
    CHECK(slot_is(3, 0.0f) && *st32(O_RPOS) == player_w && *st32(O_FLUSHSEEN) == *st32(O_FLUSHREQ));
    player_write(300);
    set_tick(7);
    uint32_t r1 = *st32(O_RPOS);
    call(&car);
    CHECK(slot_has(3, r1, 0, 0.25f) && *st32(O_RPOS) == r1 + 256);

    /* Ring wrap-around: frames straddle the end of the ring and the u32 positions overflow. */
    player_jump(0xFFFFFFFFu - 100u);
    player_write(600);
    set_tick(8);
    call(&car);
    CHECK(slot_has(3, 0xFFFFFFFFu - 100u, 0, 0.25f) && slot_has(4, 0xFFFFFFFFu - 100u, 1, 0.25f));
    CHECK(*st32(O_RPOS) == 0xFFFFFFFFu - 100u + 256u);
    player_jump(C_NFR - 50u);
    player_write(400);
    set_tick(9);
    call(&car);
    CHECK(slot_has(3, C_NFR - 50u, 0, 0.25f) && *st32(O_RPOS) == C_NFR - 50u + 256u);

    /* Writer far ahead (more than a ring): start over at the write position. */
    *st32(O_WPOS) = *st32(O_RPOS) + C_NFR + 1u;
    set_tick(10);
    call(&car);
    CHECK(slot_is(3, 0.0f) && *st32(O_RPOS) == *st32(O_WPOS));

    /* The hook only ever wrote its block; the PCM the player wrote is unchanged. */
    set_tick(11);
    player_write(512);
    sum = pcm_sum();
    call(&car);
    CHECK(pcm_sum() == sum);
    CHECK(malloc_calls == 1 && *st64(O_RING) == (uint64_t)(uintptr_t)ring_mem);

    /* A failed allocation is not retried: the claim stays taken. */
    fresh_state();
    malloc_fails = 1;
    call(&car);
    call(&car);
    CHECK(malloc_calls == 2 && *st64(O_RING) == 0 && *st32(O_ALLOCS) == 1);

    free(ring_mem);
    free(buffers);
    if (failures) { fprintf(stderr, "radio_hook_test: %d failure(s)\n", failures); return 1; }
    printf("radio_hook_test: ok\n");
    return 0;
}

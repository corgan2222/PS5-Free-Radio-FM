// Host check of src/player/fmp4.c on small boxes built here. Each input lies in a heap block of exactly its size, so
// AddressSanitizer reports any read outside it.
//   make build/test/fmp4 && ./build/test/fmp4
#include <assert.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "fmp4.h"

static uint8_t g_b[512];
static size_t g_n;
static void u8(unsigned v) { g_b[g_n++] = (uint8_t)v; }
static void u32(uint32_t v) { u8(v >> 24); u8(v >> 16 & 0xFF); u8(v >> 8 & 0xFF); u8(v & 0xFF); }
static void tag(const char *t) { memcpy(g_b + g_n, t, 4); g_n += 4; }
static size_t open_box(const char *t) { size_t at = g_n; u32(0); tag(t); return at; }
static void close_box(size_t at) { size_t len = g_n - at; g_b[at] = (uint8_t)(len >> 24); g_b[at + 1] = (uint8_t)(len >> 16); g_b[at + 2] = (uint8_t)(len >> 8); g_b[at + 3] = (uint8_t)len; }

static uint8_t *exact(void) { uint8_t *p = malloc(g_n); memcpy(p, g_b, g_n); return p; }

struct seen { int n; uint32_t size[8]; uint8_t first[8]; };
static int each(void *ud, const uint8_t *data, uint32_t size) {
    struct seen *s = ud;
    if (s->n < 8) { s->size[s->n] = size; s->first[s->n] = data[0]; }
    s->n++;
    return 0;
}

/* moof > traf > (tfhd, trun) and an mdat with `payload` bytes 0xA0, 0xA1, ...; the trun has flags `fl`, `cnt` samples
   of the sizes in `sizes` (with 0x200) and the data offset `off` (with 0x1, -1 = right after the mdat header). */
static int segment(uint32_t fl, uint32_t cnt, const uint32_t *sizes, int64_t off, uint32_t def, size_t payload) {
    g_n = 0;
    size_t moof = open_box("moof"), traf = open_box("traf"), tfhd = open_box("tfhd");
    u32(def ? 0x10 : 0);
    u32(1);
    if (def) u32(def);
    close_box(tfhd);
    size_t trun = open_box("trun");
    u32(fl);
    u32(cnt);
    size_t off_at = g_n;
    if (fl & 0x1) u32(0);
    for (uint32_t i = 0; (fl & 0x200) && sizes && i < cnt; i++) u32(sizes[i]);   /* NULL: announced, not written */
    close_box(trun);
    close_box(traf);
    close_box(moof);
    size_t mdat = open_box("mdat");
    for (size_t i = 0; i < payload; i++) u8(0xA0 + (unsigned)i);
    close_box(mdat);
    if (fl & 0x1) {
        uint32_t v = off == -1 ? (uint32_t)(mdat + 8 - moof) : (uint32_t)(int32_t)off;
        g_b[off_at] = (uint8_t)(v >> 24); g_b[off_at + 1] = (uint8_t)(v >> 16); g_b[off_at + 2] = (uint8_t)(v >> 8); g_b[off_at + 3] = (uint8_t)v;
    }
    uint8_t *p = exact();
    struct seen s = { 0 };
    int rc = fmp4_samples(p, g_n, each, &s);
    if (rc > 0) assert(s.first[0] == 0xA0);
    free(p);
    return rc;
}

int main(void) {
    const uint32_t two[2] = { 3, 5 }, big[1] = { 80 }, wrap[2] = { 4, 0xFFFFFFF0u };
    assert(segment(0x201, 2, two, -1, 0, 8) == 2);           /* sizes from the trun, offset into the mdat */
    assert(segment(0x200, 2, two, 0, 0, 8) == 2);            /* no offset: right after the mdat header */
    assert(segment(0x000, 3, NULL, 0, 2, 6) == 3);           /* the tfhd's default size */
    assert(segment(0x201, 2, two, -1, 0, 7) == -1);          /* one byte short */
    assert(segment(0x201, 1, big, -64, 0, 8) == -1);         /* a negative offset: before the moof */
    assert(segment(0x201, 1, big, 0x7FFFFFF0, 0, 8) == -1);  /* an offset far past the end */
    assert(segment(0x201, 2, wrap, -1, 0, 8) == -1);         /* a size that would wrap the end check */
    assert(segment(0x200, 2, NULL, 0, 0, 8) == -1);          /* sizes announced, not there */
    assert(segment(0x000, 1, NULL, 0, 0, 8) == -1);          /* no size at all */

    /* a box that claims more than there is */
    g_n = 0;
    size_t moof = open_box("moof");
    close_box(moof);
    g_b[3] = 200;
    uint8_t *p = exact();
    assert(fmp4_samples(p, g_n, each, &(struct seen){ 0 }) == -1);
    free(p);

    /* esds: ES_Descriptor (3) > DecoderConfig (4) > DecoderSpecificInfo (5), with and without the optional fields */
    for (int flags = 0; flags < 8; flags++) {
        g_n = 0;
        size_t esds = open_box("esds");
        u32(0);                                               /* version and flags */
        u8(3); u8(0x80); u8(0x80); u8(0x80); u8(30);          /* a length in four bytes, as encoders write it */
        u8(0); u8(1); u8((unsigned)flags << 5);
        if (flags & 4) { u8(0); u8(2); }
        if (flags & 2) { u8(3); u8('a'); u8('b'); u8('c'); }
        if (flags & 1) { u8(0); u8(3); }
        u8(4); u8(17); u8(0x40); u8(0x15); for (int i = 0; i < 11; i++) u8(0);
        u8(5); u8(2); u8(0x12); u8(0x10);
        close_box(esds);
        p = exact();
        const uint8_t *asc = NULL;
        assert(fmp4_asc(p, g_n, &asc) == 2 && asc[0] == 0x12 && asc[1] == 0x10);
        free(p);
    }
    g_n = 0;                                                  /* the config's length runs past the box */
    size_t esds = open_box("esds");
    u32(0);
    u8(3); u8(20); u8(0); u8(1); u8(0);
    u8(4); u8(15); u8(0x40); u8(0x15); for (int i = 0; i < 11; i++) u8(0);
    u8(5); u8(40); u8(0x12);
    close_box(esds);
    p = exact();
    const uint8_t *asc = NULL;
    assert(fmp4_asc(p, g_n, &asc) == 0);
    free(p);
    puts("ok");
    return 0;
}

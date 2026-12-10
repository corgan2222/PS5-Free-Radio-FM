// The picture an MP3 file carries in its ID3v2 tag (the APIC frame; PIC in version 2.2).
#ifndef ID3ART_H
#define ID3ART_H
#include <stddef.h>
#include <stdint.h>
#include <string.h>

#define ID3_TAG_MAX (6u * 1024 * 1024)   /* a tag larger than this is not read for its picture */

static uint32_t id3_syncsafe(const uint8_t *p) { return (uint32_t)(p[0] & 0x7f) << 21 | (uint32_t)(p[1] & 0x7f) << 14 | (uint32_t)(p[2] & 0x7f) << 7 | (p[3] & 0x7f); }
static uint32_t id3_be32(const uint8_t *p) { return (uint32_t)p[0] << 24 | (uint32_t)p[1] << 16 | (uint32_t)p[2] << 8 | p[3]; }

/* How many bytes the tag at the start of a file takes, its ten bytes of header included; 0 when there is none.
   `h` holds the file's first ten bytes. */
static size_t id3_tag_size(const uint8_t *h) {
    if (memcmp(h, "ID3", 3) || h[3] == 0xff || h[4] == 0xff || h[3] < 2 || h[3] > 4) return 0;
    return 10 + (size_t)id3_syncsafe(h + 6);
}

/* The first JPEG or PNG picture of the tag in t[0..n): 1 with where it starts and how long it is. A picture that the
   n bytes do not hold whole, and a tag written with unsynchronisation, count as none. */
static int id3_picture(const uint8_t *t, size_t n, const uint8_t **img, size_t *len) {
    if (n < 10 || !id3_tag_size(t) || (t[5] & 0x80)) return 0;
    int ver = t[3], hl = ver == 2 ? 6 : 10;
    size_t end = id3_tag_size(t), o = 10;
    if (end > n) end = n;
    if ((t[5] & 0x40) && ver > 2) {                         /* an extended header comes first */
        if (o + 4 > end) return 0;
        o += ver == 4 ? id3_syncsafe(t + o) : (size_t)id3_be32(t + o) + 4;
    }
    while (o + (size_t)hl <= end && t[o]) {
        size_t sz = ver == 2 ? (size_t)t[o + 3] << 16 | (size_t)t[o + 4] << 8 | t[o + 5] : ver == 4 ? id3_syncsafe(t + o + 4) : id3_be32(t + o + 4);
        int pic = ver == 2 ? !memcmp(t + o, "PIC", 3) : !memcmp(t + o, "APIC", 4);
        o += (size_t)hl;
        if (sz > end - o) return 0;
        /* the picture follows a text encoding, a type and a description: its first bytes say where it begins */
        for (size_t k = 1; pic && k + 4 <= sz && k < 400; k++) {
            const uint8_t *p = t + o + k;
            if ((p[0] == 0xFF && p[1] == 0xD8 && p[2] == 0xFF) || !memcmp(p, "\x89PNG", 4)) { *img = p; *len = sz - k; return 1; }
        }
        o += sz;
    }
    return 0;
}
#endif

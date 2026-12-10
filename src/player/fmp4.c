// The two pieces of fragmented MP4 that HLS playback needs, see fmp4.h.
#include <string.h>
#include "fmp4.h"

static uint32_t be32(const uint8_t *p) { return (uint32_t)p[0] << 24 | (uint32_t)p[1] << 16 | (uint32_t)p[2] << 8 | p[3]; }

size_t fmp4_asc(const uint8_t *b, size_t n, const uint8_t **asc) {
    for (size_t i = 4; i + 8 < n; i++) {
        if (memcmp(b + i, "esds", 4)) continue;
        size_t p = i + 8, end = i - 4 + be32(b + i - 4);
        if (end > n) end = n;
        while (p + 2 <= end) {
            uint8_t tag = b[p++];
            size_t len = 0;
            for (int k = 0; k < 4 && p < end; k++) { uint8_t c = b[p++]; len = len << 7 | (c & 0x7F); if (!(c & 0x80)) break; }
            if (tag == 3) {                       /* ES_Descriptor: ES_ID, flags and what they announce, then nested ones */
                if (p + 3 > end) return 0;
                uint8_t fl = b[p + 2];
                p += 3;
                if (fl & 0x80) p += 2;            /* dependsOn_ES_ID */
                if (fl & 0x40) { if (p >= end) return 0; p += 1 + (size_t)b[p]; }   /* URL: its length, then the text */
                if (fl & 0x20) p += 2;            /* OCR_ES_Id */
            } else if (tag == 4) p += 13;         /* object type, stream type, buffer size, bitrates */
            else if (tag == 5) { if (len > end - p) return 0; *asc = b + p; return len; }
            else p += len;
        }
        return 0;
    }
    return 0;
}

int fmp4_samples(const uint8_t *b, size_t n, int (*each)(void *ud, const uint8_t *data, uint32_t size), void *ud) {
    int count = 0;
    for (size_t o = 0; o + 8 <= n;) {
        size_t sz = be32(b + o);
        if (sz < 8 || sz > n - o) return -1;
        if (!memcmp(b + o + 4, "moof", 4)) {
            uint32_t def_size = 0;
            for (size_t t = o + 8; t + 8 <= o + sz;) {
                size_t tsz = be32(b + t);
                if (tsz < 8 || tsz > o + sz - t) return -1;
                if (!memcmp(b + t + 4, "traf", 4)) {
                    for (size_t x = t + 8; x + 12 <= t + tsz;) {
                        size_t xsz = be32(b + x);
                        if (xsz < 12 || xsz > t + tsz - x) return -1;
                        uint32_t fl = be32(b + x + 8) & 0xFFFFFF;
                        size_t p = x + 12, end = x + xsz;          /* offsets: a pointer past the box is not formed */
                        if (!memcmp(b + x + 4, "tfhd", 4)) {
                            p += 4;                                   /* track id */
                            if (fl & 0x1) p += 8;
                            if (fl & 0x2) p += 4;
                            if (fl & 0x8) p += 4;
                            if ((fl & 0x10) && p + 4 <= end) def_size = be32(b + p);
                        } else if (!memcmp(b + x + 4, "trun", 4)) {
                            if (p + 4 > end) return -1;
                            uint32_t cnt = be32(b + p); p += 4;
                            size_t data = o + sz + 8;                 /* default: right after the mdat header */
                            if (fl & 0x1) {                           /* a signed offset from the moof; never before it */
                                if (p + 4 > end) return -1;
                                int32_t off = (int32_t)be32(b + p);
                                p += 4;
                                if (off < 0 || (size_t)off > n - o) return -1;
                                data = o + (size_t)off;
                            }
                            if (fl & 0x4) p += 4;
                            for (uint32_t i = 0; i < cnt; i++) {
                                uint32_t ssz = def_size;
                                if (fl & 0x100) p += 4;
                                if (fl & 0x200) { if (p + 4 > end) return -1; ssz = be32(b + p); p += 4; }
                                if (fl & 0x400) p += 4;
                                if (fl & 0x800) p += 4;
                                if (!ssz || data > n || ssz > n - data) return -1;
                                if (each(ud, b + data, ssz)) return count;
                                data += ssz;
                                count++;
                            }
                        }
                        x += xsz;
                    }
                }
                t += tsz;
            }
        }
        o += sz;
    }
    return count;
}

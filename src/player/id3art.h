// What an MP3 file's ID3v2 tag says: its picture (the APIC frame; PIC in version 2.2) and its artist, album and genre
// (TPE1, TALB, TCON; TP1, TAL, TCO in version 2.2).
#ifndef ID3ART_H
#define ID3ART_H
#include <stddef.h>
#include <stdint.h>
#include <string.h>

#define ID3_TAG_MAX (6u * 1024 * 1024)   /* a tag larger than this is not read */

static uint32_t id3_syncsafe(const uint8_t *p) { return (uint32_t)(p[0] & 0x7f) << 21 | (uint32_t)(p[1] & 0x7f) << 14 | (uint32_t)(p[2] & 0x7f) << 7 | (p[3] & 0x7f); }
static uint32_t id3_be32(const uint8_t *p) { return (uint32_t)p[0] << 24 | (uint32_t)p[1] << 16 | (uint32_t)p[2] << 8 | p[3]; }

/* How many bytes the tag at the start of a file takes, its ten bytes of header included; 0 when there is none.
   `h` holds the file's first ten bytes. */
static size_t id3_tag_size(const uint8_t *h) {
    if (memcmp(h, "ID3", 3) || h[3] == 0xff || h[4] == 0xff || h[3] < 2 || h[3] > 4) return 0;
    return 10 + (size_t)id3_syncsafe(h + 6);
}

/* Walks the frames of the tag in t[0..n): *o starts at 0. Returns 1 with the frame's id (3 or 4 signs) and body, 0
   after the last frame or at one that the n bytes do not hold whole. A tag written with unsynchronisation has none. */
static int id3_frame(const uint8_t *t, size_t n, size_t *o, const uint8_t **id, const uint8_t **body, size_t *sz) {
    if (n < 10 || !id3_tag_size(t) || (t[5] & 0x80)) return 0;
    int ver = t[3], hl = ver == 2 ? 6 : 10;
    size_t end = id3_tag_size(t);
    if (end > n) end = n;
    if (!*o) {
        *o = 10;
        if ((t[5] & 0x40) && ver > 2) {                     /* an extended header comes first */
            if (*o + 4 > end) return 0;
            *o += ver == 4 ? id3_syncsafe(t + *o) : (size_t)id3_be32(t + *o) + 4;
        }
    }
    if (*o + (size_t)hl > end || !t[*o]) return 0;
    size_t s = ver == 2 ? (size_t)t[*o + 3] << 16 | (size_t)t[*o + 4] << 8 | t[*o + 5] : ver == 4 ? id3_syncsafe(t + *o + 4) : id3_be32(t + *o + 4);
    *id = t + *o;
    *o += (size_t)hl;
    if (s > end - *o) return 0;
    *body = t + *o;
    *sz = s;
    *o += s;
    return 1;
}

/* The first JPEG or PNG picture of the tag in t[0..n): 1 with where it starts and how long it is. A picture that the
   n bytes do not hold whole counts as none. */
static int id3_picture(const uint8_t *t, size_t n, const uint8_t **img, size_t *len) {
    const uint8_t *id, *b;
    size_t o = 0, sz;
    while (id3_frame(t, n, &o, &id, &b, &sz)) {
        if (t[3] == 2 ? memcmp(id, "PIC", 3) : memcmp(id, "APIC", 4)) continue;
        /* the picture follows a text encoding, a type and a description: its first bytes say where it begins */
        for (size_t k = 1; k + 4 <= sz && k < 400; k++) {
            const uint8_t *p = b + k;
            if ((p[0] == 0xFF && p[1] == 0xD8 && p[2] == 0xFF) || !memcmp(p, "\x89PNG", 4)) { *img = p; *len = sz - k; return 1; }
        }
    }
    return 0;
}

/* A text frame's body b[0..n) (its encoding byte first) as UTF-8 into out: Latin-1 (0), UTF-16 with a byte order mark
   (1), UTF-16BE (2) or UTF-8 (3). Only the first string; control signs become blanks, blanks at the end go. */
static void id3_text(const uint8_t *b, size_t n, char *out, size_t cap) {
    size_t o = 0, i = 1;
    int enc = n ? b[0] : 0, le = 0;
    if (!cap) return;
    if (enc == 1 && n >= 3 && ((b[1] == 0xFF && b[2] == 0xFE) || (b[1] == 0xFE && b[2] == 0xFF))) { le = b[1] == 0xFF; i = 3; }
    while (i < n) {
        unsigned long c;
        int len = 1;
        if (enc == 1 || enc == 2) {
            if (i + 1 >= n) break;
            c = le ? (unsigned long)b[i + 1] << 8 | b[i] : (unsigned long)b[i] << 8 | b[i + 1];
            i += 2;
            if (c >= 0xD800 && c < 0xDC00 && i + 1 < n) {          /* a surrogate pair: one sign */
                unsigned long lo = le ? (unsigned long)b[i + 1] << 8 | b[i] : (unsigned long)b[i] << 8 | b[i + 1];
                if (lo >= 0xDC00 && lo < 0xE000) { c = 0x10000 + ((c - 0xD800) << 10) + (lo - 0xDC00); i += 2; }
            }
            if (c >= 0xD800 && c < 0xE000) c = '?';
        } else if (enc == 3) {
            c = b[i];
            len = c < 0x80 ? 1 : c >= 0xF0 ? 4 : c >= 0xE0 ? 3 : c >= 0xC0 ? 2 : 0;
            if (!len || i + (size_t)len > n) break;
            if (len > 1) {                                            /* copied as it is, never cut in the middle */
                if (o + (size_t)len >= cap) break;
                memcpy(out + o, b + i, (size_t)len);
                o += (size_t)len;
                i += (size_t)len;
                continue;
            }
            i++;
        } else c = b[i++];
        if (!c) break;
        if (c < 0x20) c = ' ';
        char u[4];
        len = c < 0x80 ? 1 : c < 0x800 ? 2 : c < 0x10000 ? 3 : 4;
        if (len == 1) u[0] = (char)c;
        else if (len == 2) { u[0] = (char)(0xC0 | c >> 6); u[1] = (char)(0x80 | (c & 63)); }
        else if (len == 3) { u[0] = (char)(0xE0 | c >> 12); u[1] = (char)(0x80 | (c >> 6 & 63)); u[2] = (char)(0x80 | (c & 63)); }
        else { u[0] = (char)(0xF0 | c >> 18); u[1] = (char)(0x80 | (c >> 12 & 63)); u[2] = (char)(0x80 | (c >> 6 & 63)); u[3] = (char)(0x80 | (c & 63)); }
        if (o + (size_t)len >= cap) break;
        memcpy(out + o, u, (size_t)len);
        o += (size_t)len;
    }
    while (o && out[o - 1] == ' ') o--;
    out[o] = 0;
}

/* Artist, album and genre of the tag in t[0..n), "" for each it does not name. A genre written as "(17)Rock" is taken
   as "Rock"; "(17)" alone stays as it is. Returns 1 when t holds a tag. */
static int id3_tags(const uint8_t *t, size_t n, char *artist, char *album, char *genre, size_t cap) {
    static const char *const want[3][2] = { { "TPE1", "TP1" }, { "TALB", "TAL" }, { "TCON", "TCO" } };
    char *to[3] = { artist, album, genre };
    const uint8_t *id, *b;
    size_t o = 0, sz;
    for (int k = 0; k < 3; k++) if (cap) to[k][0] = 0;
    if (n < 10 || !id3_tag_size(t)) return 0;
    while (cap && id3_frame(t, n, &o, &id, &b, &sz)) {
        int v4 = t[3] == 4, fl = t[3] > 2 ? id[9] : 0;
        if (t[3] == 3 && (fl & 0xC0)) continue;                    /* compressed or encrypted */
        if (v4 && (fl & 0x0E)) continue;                           /* compressed, encrypted or unsynchronised */
        if (v4 && (fl & 0x01)) { if (sz < 4) continue; b += 4; sz -= 4; }   /* a data length comes first */
        for (int k = 0; k < 3; k++)
            if (!to[k][0] && !memcmp(id, want[k][t[3] == 2], t[3] == 2 ? 3 : 4)) id3_text(b, sz, to[k], cap);
    }
    char *close = genre[0] == '(' ? strchr(genre, ')') : NULL;
    if (close && close[1] && close > genre + 1 && strspn(genre + 1, "0123456789") == (size_t)(close - genre - 1)) memmove(genre, close + 1, strlen(close));
    return 1;
}
#endif

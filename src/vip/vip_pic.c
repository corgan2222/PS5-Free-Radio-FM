// Pictures for the radio wheel (see vip_pic.h).
#include "vip_pic.h"
#ifndef VIP_PIC_NO_FILES
#define STB_IMAGE_IMPLEMENTATION
#define STBI_ONLY_JPEG
#define STBI_ONLY_PNG
#define STBI_NO_LINEAR
#define STBI_NO_HDR
#include "../third_party/stb_image.h"
#endif

void vip_pic_scale(const unsigned char *src, int w, int h, unsigned char out[VIP_PIC_BYTES]) {
    for (int y = 0; y < VIP_PIC_SIDE; y++) {
        int y0 = y * h / VIP_PIC_SIDE, y1 = (y + 1) * h / VIP_PIC_SIDE;
        if (y1 <= y0) y1 = y0 + 1;                 /* a source smaller than the target: the nearest pixel */
        for (int x = 0; x < VIP_PIC_SIDE; x++) {
            int x0 = x * w / VIP_PIC_SIDE, x1 = (x + 1) * w / VIP_PIC_SIDE;
            if (x1 <= x0) x1 = x0 + 1;
            unsigned sum[4] = { 0, 0, 0, 0 }, n = (unsigned)((y1 - y0) * (x1 - x0));
            for (int sy = y0; sy < y1; sy++)
                for (int sx = x0; sx < x1; sx++)
                    for (int c = 0; c < 4; c++) sum[c] += src[((long)sy * w + sx) * 4 + c];
            for (int c = 0; c < 4; c++) out[(y * VIP_PIC_SIDE + x) * 4 + c] = (unsigned char)(sum[c] / n);
        }
    }
}

#ifndef VIP_PIC_NO_FILES
int vip_pic_load(const char *path, unsigned char out[VIP_PIC_BYTES]) {
    int w = 0, h = 0, n = 0;
    unsigned char *px = stbi_load(path, &w, &h, &n, 4);
    if (!px) return 0;
    int ok = w > 0 && h > 0 && w <= 4096 && h <= 4096;
    if (ok) vip_pic_scale(px, w, h, out);
    stbi_image_free(px);
    return ok;
}
#endif

#ifndef VIP_PIC_NO_FILES
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

static unsigned pic_crc(unsigned c, const unsigned char *p, size_t n) {
    c = ~c;
    while (n--) { c ^= *p++; for (int k = 0; k < 8; k++) c = c >> 1 ^ (0xEDB88320u & (0u - (c & 1))); }
    return ~c;
}
static void pic_chunk(FILE *f, const char *type, const unsigned char *d, size_t n) {
    unsigned char b[4] = { (unsigned char)(n >> 24), (unsigned char)(n >> 16), (unsigned char)(n >> 8), (unsigned char)n };
    unsigned c = pic_crc(pic_crc(0, (const unsigned char *)type, 4), d, n);
    fwrite(b, 1, 4, f);
    fwrite(type, 1, 4, f);
    fwrite(d, 1, n, f);
    b[0] = (unsigned char)(c >> 24); b[1] = (unsigned char)(c >> 16); b[2] = (unsigned char)(c >> 8); b[3] = (unsigned char)c;
    fwrite(b, 1, 4, f);
}
int vip_pic_png(const char *path, const unsigned char *rgb, int w, int h) {
    size_t row = (size_t)w * 3 + 1, raw = row * (size_t)h, zn = 0;
    unsigned char *z = malloc(raw + raw / 65535 * 5 + 16), head[13] = { (unsigned char)(w >> 24), (unsigned char)(w >> 16), (unsigned char)(w >> 8), (unsigned char)w,
        (unsigned char)(h >> 24), (unsigned char)(h >> 16), (unsigned char)(h >> 8), (unsigned char)h, 8, 2, 0, 0, 0 };   /* 8 bits, RGB */
    FILE *f = z ? fopen(path, "wb") : NULL;
    unsigned a = 1, b = 0;
    if (!f) { free(z); return 0; }
    z[zn++] = 0x78; z[zn++] = 0x01;                /* zlib, then stored blocks of at most 65535 bytes */
    for (size_t at = 0; at < raw; at += 65535) {
        size_t k = raw - at > 65535 ? 65535 : raw - at;
        z[zn++] = at + k >= raw;
        z[zn++] = (unsigned char)k; z[zn++] = (unsigned char)(k >> 8); z[zn++] = (unsigned char)~k; z[zn++] = (unsigned char)(~k >> 8);
        for (size_t i = 0; i < k; i++) {           /* each row: a filter byte of 0, then its pixels */
            size_t p = at + i, x = p % row;
            unsigned char v = x ? rgb[p / row * (size_t)w * 3 + x - 1] : 0;
            z[zn++] = v;
            a = (a + v) % 65521; b = (b + a) % 65521;
        }
    }
    z[zn++] = (unsigned char)(b >> 8); z[zn++] = (unsigned char)b; z[zn++] = (unsigned char)(a >> 8); z[zn++] = (unsigned char)a;
    fwrite("\x89PNG\r\n\x1a\n", 1, 8, f);
    pic_chunk(f, "IHDR", head, 13);
    pic_chunk(f, "IDAT", z, zn);
    pic_chunk(f, "IEND", z, 0);
    free(z);
    return fclose(f) == 0;
}
int vip_pic_store(const char *base, const unsigned char *data, unsigned long len) {
    enum { KEEP_BYTES = 300000, KEEP_SIDE = 1024, SMALL = 256, MAX_SIDE = 5000 };
    char path[800], other[800];
    int w = 0, h = 0, n = 0, png = len > 4 && !memcmp(data, "\x89PNG", 4), ok = 0;
    if (!stbi_info_from_memory(data, (int)len, &w, &h, &n) || w < 1 || h < 1 || w > MAX_SIDE || h > MAX_SIDE) return 0;
    if (len <= KEEP_BYTES && w <= KEEP_SIDE && h <= KEEP_SIDE) {
        snprintf(path, sizeof path, "%s%s", base, png ? ".png" : ".jpg");
        snprintf(other, sizeof other, "%s%s", base, png ? ".jpg" : ".png");
        FILE *f = fopen(path, "wb");
        if (f) { ok = fwrite(data, 1, len, f) == len; fclose(f); }
    } else {
        int tw = w >= h ? SMALL : SMALL * w / h, th = h >= w ? SMALL : SMALL * h / w;
        if (tw < 1) tw = 1;
        if (th < 1) th = 1;
        unsigned char *px = stbi_load_from_memory(data, (int)len, &w, &h, &n, 3), *out = malloc((size_t)tw * th * 3);
        snprintf(path, sizeof path, "%s.png", base);
        snprintf(other, sizeof other, "%s.jpg", base);
        for (int y = 0; px && out && y < th; y++) {      /* each target pixel: the mean of the source pixels it covers */
            int y0 = y * h / th, y1 = (y + 1) * h / th;
            if (y1 <= y0) y1 = y0 + 1;
            for (int x = 0; x < tw; x++) {
                int x0 = x * w / tw, x1 = (x + 1) * w / tw;
                if (x1 <= x0) x1 = x0 + 1;
                unsigned sum[3] = { 0, 0, 0 }, cnt = (unsigned)((y1 - y0) * (x1 - x0));
                for (int sy = y0; sy < y1; sy++)
                    for (int sx = x0; sx < x1; sx++)
                        for (int c = 0; c < 3; c++) sum[c] += px[((long)sy * w + sx) * 3 + c];
                for (int c = 0; c < 3; c++) out[(y * tw + x) * 3 + c] = (unsigned char)(sum[c] / cnt);
            }
        }
        if (px && out) ok = vip_pic_png(path, out, tw, th);
        if (px) stbi_image_free(px);
        free(out);
    }
    if (ok) unlink(other);
    return ok;
}
#endif

void vip_pic_default(unsigned char out[VIP_PIC_BYTES]) {
    static const unsigned char top[3] = { 0x2A, 0x0F, 0x52 }, bottom[3] = { 0xFF, 0x4F, 0x8B };
    for (int y = 0; y < VIP_PIC_SIDE; y++)
        for (int x = 0; x < VIP_PIC_SIDE; x++) {
            unsigned char *p = out + (y * VIP_PIC_SIDE + x) * 4;
            for (int c = 0; c < 3; c++) p[c] = (unsigned char)(top[c] + (bottom[c] - top[c]) * y / (VIP_PIC_SIDE - 1));
            p[3] = 255;
        }
}

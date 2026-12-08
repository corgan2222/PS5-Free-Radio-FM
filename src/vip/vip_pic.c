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

void vip_pic_default(unsigned char out[VIP_PIC_BYTES]) {
    static const unsigned char top[3] = { 0x2A, 0x0F, 0x52 }, bottom[3] = { 0xFF, 0x4F, 0x8B };
    for (int y = 0; y < VIP_PIC_SIDE; y++)
        for (int x = 0; x < VIP_PIC_SIDE; x++) {
            unsigned char *p = out + (y * VIP_PIC_SIDE + x) * 4;
            for (int c = 0; c < 3; c++) p[c] = (unsigned char)(top[c] + (bottom[c] - top[c]) * y / (VIP_PIC_SIDE - 1));
            p[3] = 255;
        }
}

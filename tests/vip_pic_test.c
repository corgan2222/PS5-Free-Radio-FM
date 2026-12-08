// Host check of the wheel pictures.  cc -DVIP_PIC_NO_FILES -Isrc/vip -o t tests/vip_pic_test.c src/vip/vip_pic.c && ./t
#include <assert.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "vip_pic.h"

int main(void) {
    static unsigned char out[VIP_PIC_BYTES];
    /* 256x256, left half white and right half black, opaque: each target pixel is the mean of its 2x2 block */
    unsigned char *src = malloc(256 * 256 * 4);
    for (int y = 0; y < 256; y++)
        for (int x = 0; x < 256; x++) {
            unsigned char *p = src + (y * 256 + x) * 4;
            p[0] = p[1] = p[2] = x < 128 ? 255 : 0;
            p[3] = 255;
        }
    vip_pic_scale(src, 256, 256, out);
    assert(out[0] == 255 && out[63 * 4] == 255 && out[64 * 4] == 0 && out[127 * 4] == 0 && out[3] == 255);
    /* 300x300 (a cover's size): a checker of single pixels comes out as mid grey everywhere but never out of range */
    src = realloc(src, 300 * 300 * 4);
    for (int i = 0; i < 300 * 300; i++) { memset(src + i * 4, (i % 300 + i / 300) % 2 ? 255 : 0, 3); src[i * 4 + 3] = 255; }
    vip_pic_scale(src, 300, 300, out);
    for (int i = 0; i < VIP_PIC_SIDE * VIP_PIC_SIDE; i++) assert(out[i * 4] >= 60 && out[i * 4] <= 195 && out[i * 4 + 3] == 255);
    /* smaller than the target: no read outside the source (run under ASan) */
    vip_pic_scale(src, 5, 3, out);
    free(src);
    vip_pic_default(out);
    assert(out[0] == 0x2A && out[3] == 255 && out[(127 * 128 + 127) * 4] == 0xFF && out[(127 * 128 + 127) * 4 + 2] == 0x8B);
    puts("ok");
    return 0;
}

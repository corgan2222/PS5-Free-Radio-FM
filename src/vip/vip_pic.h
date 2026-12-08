// Pictures for the radio wheel: 128x128 pixels, four bytes each (red, green, blue, alpha).
#pragma once
#define VIP_PIC_SIDE 128
#define VIP_PIC_BYTES (VIP_PIC_SIDE * VIP_PIC_SIDE * 4)

/* Scales `src` (w x h pixels, four bytes each) to 128x128 by averaging the pixels each target pixel covers. */
void vip_pic_scale(const unsigned char *src, int w, int h, unsigned char out[VIP_PIC_BYTES]);
/* A JPEG or PNG file as such a picture. Returns 1 when it could be read. */
int vip_pic_load(const char *path, unsigned char out[VIP_PIC_BYTES]);
/* The picture for an entry that has none: a plain evening-sky tile. */
void vip_pic_default(unsigned char out[VIP_PIC_BYTES]);

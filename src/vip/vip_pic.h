// Pictures for the radio wheel: 128x128 pixels, four bytes each (red, green, blue, alpha).
#pragma once
#define VIP_PIC_SIDE 128
#define VIP_PIC_BYTES (VIP_PIC_SIDE * VIP_PIC_SIDE * 4)

/* Scales `src` (w x h pixels, four bytes each) to 128x128 by averaging the pixels each target pixel covers. */
void vip_pic_scale(const unsigned char *src, int w, int h, unsigned char out[VIP_PIC_BYTES]);
/* A JPEG or PNG file as such a picture. Returns 1 when it could be read. */
int vip_pic_load(const char *path, unsigned char out[VIP_PIC_BYTES]);
/* Stores the JPEG or PNG in data[0..len) as `base`.jpg or `base`.png. A picture of at most 300 KB and 1024 pixels a
   side is stored as it is; a larger one is scaled so that its longer side is 256 pixels and written as PNG. The file
   of the other ending is removed. Returns 1 when a picture was stored. */
int vip_pic_store(const char *base, const unsigned char *data, unsigned long len);
/* Writes w x h pixels of three bytes each as a PNG file (not compressed). Returns 1 when it is written. */
int vip_pic_png(const char *path, const unsigned char *rgb, int w, int h);
/* The picture for an entry that has none: a plain evening-sky tile. */
void vip_pic_default(unsigned char out[VIP_PIC_BYTES]);

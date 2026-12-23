// Pictures for the radio wheel: PIC_SIDE pixels a side, four bytes each (red, green, blue, alpha). 128 is what the PS5's
// wheel takes; on the PC it shows them at 216 pixels in 4K.
#pragma once
#ifdef _WIN32
#define PIC_SIDE 256
#else
#define PIC_SIDE 128
#endif
#define PIC_BYTES (PIC_SIDE * PIC_SIDE * 4)

/* Scales `src` (w x h pixels, four bytes each) to that by averaging the pixels each target pixel covers. */
void pic_scale(const unsigned char *src, int w, int h, unsigned char out[PIC_BYTES]);
/* A JPEG or PNG file as such a picture. Returns 1 when it could be read. */
int pic_load(const char *path, unsigned char out[PIC_BYTES]);
/* Stores the JPEG or PNG in data[0..len) as `base`.jpg or `base`.png. A picture of at most 300 KB and 1024 pixels a
   side is stored as it is; a larger one is scaled so that its longer side is 256 pixels and written as PNG. The file
   of the other ending is removed. Returns 1 when a picture was stored. */
int pic_store(const char *base, const unsigned char *data, unsigned long len);
/* Writes w x h pixels of three bytes each as a PNG file (not compressed). Returns 1 when it is written. */
int pic_png(const char *path, const unsigned char *rgb, int w, int h);
/* The picture for an entry that has none: a plain evening-sky tile. */
void pic_default(unsigned char out[PIC_BYTES]);

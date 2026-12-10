#pragma once
#include <stddef.h>
#include <stdint.h>
typedef struct hls hls_t;
/* Opens an HLS playlist of unencrypted AAC in fragmented MP4 and starts decoding. NULL when it cannot play. */
hls_t *hls_open(const char *m3u8, unsigned *rate, unsigned *ch);
long hls_read(hls_t *h, int16_t *buf, long frames);
void hls_close(hls_t *h);

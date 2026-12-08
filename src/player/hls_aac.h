#pragma once
#include <stddef.h>
#include <stdint.h>
typedef struct hls hls_t;
/* Opens an HLS playlist of unencrypted AAC in fragmented MP4 and starts decoding. NULL when it cannot play. */
hls_t *hls_open(const char *m3u8, unsigned *rate, unsigned *ch);
long hls_read(hls_t *h, int16_t *buf, long frames);
int hls_alive(hls_t *h);
void hls_close(hls_t *h);
/* The parsers, exposed for the host check. */
size_t fmp4_asc(const uint8_t *b, size_t n, const uint8_t **asc);
int fmp4_samples(const uint8_t *b, size_t n, int (*each)(void *ud, const uint8_t *data, uint32_t size), void *ud);

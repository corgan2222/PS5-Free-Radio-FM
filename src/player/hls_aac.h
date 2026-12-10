#pragma once
#include <stddef.h>
#include <stdint.h>
typedef struct hls hls_t;
/* Opens an HLS playlist of unencrypted AAC in fragmented MP4 and starts decoding at `start_ms` (0: the start): from
   the segment that holds it by the playlist's #EXTINF lengths, the audio before it in that segment dropped. *at_ms
   gets the position the first frame is at. NULL when it cannot play, or when `start_ms` lies past the end. */
hls_t *hls_open(const char *m3u8, long start_ms, unsigned *rate, unsigned *ch, long *at_ms);
long hls_read(hls_t *h, int16_t *buf, long frames);
void hls_close(hls_t *h);

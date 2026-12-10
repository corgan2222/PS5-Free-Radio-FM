/* Fragmented MP4 as SoundCloud's HLS segments carry it: the decoder setup of an init segment and the samples of a
   media segment. Both read only inside [b, b + n). */
#pragma once
#include <stddef.h>
#include <stdint.h>
/* The AudioSpecificConfig inside an init segment's esds box (descriptor tags 3 > 4 > 5). Returns its length, 0 = none. */
size_t fmp4_asc(const uint8_t *b, size_t n, const uint8_t **asc);
/* Calls `each` for every sample of a media segment (moof + mdat pairs, sample data relative to the moof); `each`
   returning non-zero stops the walk. Returns the number of samples, -1 when the boxes do not add up. */
int fmp4_samples(const uint8_t *b, size_t n, int (*each)(void *ud, const uint8_t *data, uint32_t size), void *ud);

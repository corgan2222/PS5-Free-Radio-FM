// AAC over HLS, as SoundCloud serves most tracks: a playlist (.m3u8) names one init segment and many media segments
// of fragmented MP4. A thread fetches them in order, takes the AAC frames out of each fragment and decodes them
// (FAAD2) into a ring of PCM; hls_read() takes from that ring.
// Not handled: encrypted playlists (EXT-X-KEY), live playlists that grow, more than one track per file.
#include <pthread.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include <unistd.h>
#include <neaacdec.h>
#include "hls_aac.h"
#include "stream.h"

#define LIST_MAX (8u << 20)
#define SEG_MAX (8u << 20)
#define RING_FRAMES (48000u * 4u)   /* about 4 s decoded ahead */

static uint32_t be32(const uint8_t *p) { return (uint32_t)p[0] << 24 | (uint32_t)p[1] << 16 | (uint32_t)p[2] << 8 | p[3]; }

/* The AudioSpecificConfig inside an init segment's esds box (descriptor tags 3 > 4 > 5). Returns its length, 0 = none. */
size_t fmp4_asc(const uint8_t *b, size_t n, const uint8_t **asc) {
    for (size_t i = 4; i + 8 < n; i++) {
        if (memcmp(b + i, "esds", 4)) continue;
        size_t p = i + 8, end = i - 4 + be32(b + i - 4);
        if (end > n) end = n;
        while (p + 2 <= end) {
            uint8_t tag = b[p++];
            size_t len = 0;
            for (int k = 0; k < 4 && p < end; k++) { uint8_t c = b[p++]; len = len << 7 | (c & 0x7F); if (!(c & 0x80)) break; }
            if (tag == 3) p += 3;                 /* ES_ID, flags: then the nested descriptors */
            else if (tag == 4) p += 13;           /* object type, stream type, buffer size, bitrates */
            else if (tag == 5) { if (p + len > end) return 0; *asc = b + p; return len; }
            else p += len;
        }
        return 0;
    }
    return 0;
}

/* Calls `each` for every sample of a media segment (moof + mdat pairs, sample data relative to the moof).
   Returns the number of samples, -1 when the boxes do not add up. */
int fmp4_samples(const uint8_t *b, size_t n, int (*each)(void *ud, const uint8_t *data, uint32_t size), void *ud) {
    int count = 0;
    for (size_t o = 0; o + 8 <= n;) {
        size_t sz = be32(b + o);
        if (sz < 8 || o + sz > n) return -1;
        if (!memcmp(b + o + 4, "moof", 4)) {
            uint32_t def_size = 0;
            for (size_t t = o + 8; t + 8 <= o + sz;) {
                size_t tsz = be32(b + t);
                if (tsz < 8 || t + tsz > o + sz) return -1;
                if (!memcmp(b + t + 4, "traf", 4)) {
                    for (size_t x = t + 8; x + 12 <= t + tsz;) {
                        size_t xsz = be32(b + x);
                        if (xsz < 12 || x + xsz > t + tsz) return -1;
                        uint32_t fl = be32(b + x + 8) & 0xFFFFFF;
                        const uint8_t *p = b + x + 12, *end = b + x + xsz;
                        if (!memcmp(b + x + 4, "tfhd", 4)) {
                            p += 4;                                   /* track id */
                            if (fl & 0x1) p += 8;
                            if (fl & 0x2) p += 4;
                            if (fl & 0x8) p += 4;
                            if ((fl & 0x10) && p + 4 <= end) def_size = be32(p);
                        } else if (!memcmp(b + x + 4, "trun", 4)) {
                            if (p + 4 > end) return -1;
                            uint32_t cnt = be32(p); p += 4;
                            size_t data = o + sz + 8;                 /* default: right after the mdat header */
                            if (fl & 0x1) { if (p + 4 > end) return -1; data = o + (size_t)(int32_t)be32(p); p += 4; }
                            if (fl & 0x4) p += 4;
                            for (uint32_t i = 0; i < cnt; i++) {
                                uint32_t ssz = def_size;
                                if (fl & 0x100) p += 4;
                                if (fl & 0x200) { if (p + 4 > end) return -1; ssz = be32(p); p += 4; }
                                if (fl & 0x400) p += 4;
                                if (fl & 0x800) p += 4;
                                if (!ssz || data + ssz > n) return -1;
                                if (each(ud, b + data, ssz)) return count;
                                data += ssz;
                                count++;
                            }
                        }
                        x += xsz;
                    }
                }
                t += tsz;
            }
        }
        o += sz;
    }
    return count;
}

struct hls {
    char *list;                 /* the playlist text; segment addresses point into it */
    char **seg; int nseg;
    char *map;                  /* init segment address */
    void *http;                 /* kept connection */
    NeAACDecHandle dec;
    unsigned rate, ch;
    int16_t *ring; uint32_t head, tail;   /* in frames, modulo RING_FRAMES */
    pthread_mutex_t mx; pthread_cond_t cv;
    pthread_t thr;
    volatile int alive, ready, started;
    uint8_t *buf;
};

static uint32_t ring_have(hls_t *h) { return (h->head + RING_FRAMES - h->tail) % RING_FRAMES; }

static int on_sample(void *ud, const uint8_t *data, uint32_t size) {
    hls_t *h = ud;
    NeAACDecFrameInfo info;
    int16_t *pcm = NeAACDecDecode(h->dec, &info, (unsigned char *)data, size);
    if (info.error || !pcm || !info.samples || !info.channels) return 0;   /* a broken frame: skip it */
    uint32_t frames = (uint32_t)(info.samples / info.channels), done = 0;
    while (done < frames) {
        pthread_mutex_lock(&h->mx);
        uint32_t room = RING_FRAMES - 1 - ring_have(h), k = frames - done < room ? frames - done : room;
        for (uint32_t i = 0; i < k; i++) {
            for (unsigned c = 0; c < h->ch; c++)
                h->ring[(size_t)h->head * h->ch + c] = pcm[(size_t)(done + i) * info.channels + (c < info.channels ? c : 0)];
            h->head = (h->head + 1) % RING_FRAMES;
        }
        if (k) pthread_cond_signal(&h->cv);
        pthread_mutex_unlock(&h->mx);
        done += k;
        if (done < frames) { if (!h->alive) return 1; usleep(10000); }
    }
    return h->alive ? 0 : 1;
}

static void *hls_thread(void *arg) {
    hls_t *h = arg;
    size_t n = 0;
    const uint8_t *asc;
    unsigned long rate = 0;
    unsigned char ch = 0;
    if (!h->map || vr_http_fetch(&h->http, h->map, (char *)h->buf, SEG_MAX, &n) != 200) goto out;
    size_t alen = fmp4_asc(h->buf, n, &asc);
    if (!alen || NeAACDecInit2(h->dec, (unsigned char *)asc, (unsigned long)alen, &rate, &ch) < 0 || !rate || !ch) goto out;
    h->rate = (unsigned)rate;
    h->ch = ch > 2 ? 2 : ch;
    if (!(h->ring = malloc((size_t)RING_FRAMES * h->ch * sizeof(int16_t)))) goto out;
    h->ready = 1;
    for (int i = 0; i < h->nseg && h->alive; i++) {
        long st = vr_http_fetch(&h->http, h->seg[i], (char *)h->buf, SEG_MAX, &n);
        if (st != 200) st = vr_http_fetch(&h->http, h->seg[i], (char *)h->buf, SEG_MAX, &n);   /* once more */
        if (st != 200) break;
        if (fmp4_samples(h->buf, n, on_sample, h) < 0) break;
    }
out:
    h->alive = 0;
    pthread_mutex_lock(&h->mx);
    pthread_cond_broadcast(&h->cv);
    pthread_mutex_unlock(&h->mx);
    return NULL;
}

void hls_close(hls_t *h) {
    if (!h) return;
    h->alive = 0;
    pthread_mutex_lock(&h->mx);
    pthread_cond_broadcast(&h->cv);
    pthread_mutex_unlock(&h->mx);
    if (h->started) pthread_join(h->thr, NULL);
    if (h->dec) NeAACDecClose(h->dec);
    vr_http_done(&h->http);
    pthread_mutex_destroy(&h->mx);
    pthread_cond_destroy(&h->cv);
    free(h->ring); free(h->buf); free(h->seg); free(h->list);
    free(h);
}

hls_t *hls_open(const char *m3u8, unsigned *rate, unsigned *ch) {
    hls_t *h = calloc(1, sizeof *h);
    if (!h) return NULL;
    pthread_mutex_init(&h->mx, NULL);
    pthread_cond_init(&h->cv, NULL);
    h->list = malloc(LIST_MAX);
    h->buf = malloc(SEG_MAX);
    size_t n = 0;
    if (!h->list || !h->buf || vr_http_fetch(&h->http, m3u8, h->list, LIST_MAX, &n) != 200 || strstr(h->list, "#EXT-X-KEY")) {
        hls_close(h);
        return NULL;
    }
    int cap = 0;
    for (char *l = h->list, *e; l && *l; l = e) {
        e = strchr(l, '\n');
        if (e) *e++ = 0;
        size_t len = strlen(l);
        if (len && l[len - 1] == '\r') l[len - 1] = 0;
        if (!strncmp(l, "#EXT-X-MAP:URI=\"", 16)) {
            h->map = l + 16;
            char *q = strchr(h->map, '"');
            if (q) *q = 0;
        } else if (!strncmp(l, "http", 4)) {
            if (h->nseg == cap) {
                cap = cap ? cap * 2 : 256;
                char **s = realloc(h->seg, (size_t)cap * sizeof *s);
                if (!s) break;
                h->seg = s;
            }
            h->seg[h->nseg++] = l;
        }
    }
    h->dec = NeAACDecOpen();
    if (!h->nseg || !h->dec) { hls_close(h); return NULL; }
    NeAACDecConfigurationPtr cfg = NeAACDecGetCurrentConfiguration(h->dec);
    cfg->outputFormat = FAAD_FMT_16BIT;
    cfg->downMatrix = 1;
    NeAACDecSetConfiguration(h->dec, cfg);

    h->alive = 1;
    if (pthread_create(&h->thr, NULL, hls_thread, h)) { hls_close(h); return NULL; }
    h->started = 1;
    for (int i = 0; i < 400 && h->alive; i++) {    /* up to 20 s: init segment and the first audio */
        pthread_mutex_lock(&h->mx);
        uint32_t have = h->ready ? ring_have(h) : 0;
        pthread_mutex_unlock(&h->mx);
        if (have >= 4096) break;
        usleep(50000);
    }
    if (!h->ready) { hls_close(h); return NULL; }
    *rate = h->rate;
    *ch = h->ch;
    return h;
}

long hls_read(hls_t *h, int16_t *buf, long frames) {
    long done = 0;
    while (done < frames) {
        pthread_mutex_lock(&h->mx);
        while (!ring_have(h) && h->alive) {
            struct timespec ts;
            clock_gettime(CLOCK_REALTIME, &ts);
            ts.tv_sec += 15;
            if (pthread_cond_timedwait(&h->cv, &h->mx, &ts)) { pthread_mutex_unlock(&h->mx); return done; }
        }
        uint32_t have = ring_have(h);
        long k = frames - done < (long)have ? frames - done : (long)have;
        for (long i = 0; i < k; i++) {
            memcpy(buf + (size_t)(done + i) * h->ch, h->ring + (size_t)h->tail * h->ch, h->ch * sizeof(int16_t));
            h->tail = (h->tail + 1) % RING_FRAMES;
        }
        pthread_mutex_unlock(&h->mx);
        done += k;
        if (!k && !h->alive) break;
    }
    return done;
}

int hls_alive(hls_t *h) { return h->alive; }

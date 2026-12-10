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
#include "fmp4.h"
#include "hls_aac.h"
#include "audio_stream.h"
#include "as_core.h"

#define LIST_MAX (8u << 20)
#define SEG_MAX (8u << 20)
#define RING_FRAMES (48000u * 4u)   /* about 4 s decoded ahead */

struct hls {
    char *list;                 /* the playlist text; segment addresses point into it */
    char **seg; int nseg;
    float *dur;                 /* each segment's length in seconds (#EXTINF) */
    int first;                  /* the segment the thread starts with */
    long skip_ms;               /* audio at the start of that segment before the position asked for */
    uint64_t skip;              /* the same in frames, still to be dropped */
    char *map;                  /* init segment address */
    void *http;                 /* kept connection */
    NeAACDecHandle dec;
    unsigned rate, ch;
    int16_t *ring; uint32_t head, tail;   /* in frames, modulo RING_FRAMES */
    pthread_mutex_t mx; pthread_cond_t cv;
    pthread_t thr;
    volatile int alive, ready, started;
    time_t stall_since;         /* the reader's: since when hls_read found nothing, 0 while audio comes */
    uint8_t *buf;
};

static uint32_t ring_have(hls_t *h) { return (h->head + RING_FRAMES - h->tail) % RING_FRAMES; }

static int on_sample(void *ud, const uint8_t *data, uint32_t size) {
    hls_t *h = ud;
    NeAACDecFrameInfo info;
    int16_t *pcm = NeAACDecDecode(h->dec, &info, (unsigned char *)data, size);
    if (info.error || !pcm || !info.samples || !info.channels) return 0;   /* a broken frame: skip it */
    uint32_t frames = (uint32_t)(info.samples / info.channels), done = 0;
    if (h->skip) {                                  /* before the position asked for: dropped */
        done = h->skip < frames ? (uint32_t)h->skip : frames;
        h->skip -= done;
    }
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
    if (!h->map || http_fetch_while(&h->http, &h->alive, h->map, (char *)h->buf, SEG_MAX, &n) != 200) goto out;
    size_t alen = fmp4_asc(h->buf, n, &asc);
    if (!alen || NeAACDecInit2(h->dec, (unsigned char *)asc, (unsigned long)alen, &rate, &ch) < 0 || !rate || !ch) goto out;
    h->rate = (unsigned)rate;
    h->ch = ch > 2 ? 2 : ch;
    h->skip = (uint64_t)h->skip_ms * h->rate / 1000;
    if (!(h->ring = malloc((size_t)RING_FRAMES * h->ch * sizeof(int16_t)))) goto out;
    h->ready = 1;
    for (int i = h->first; i < h->nseg && h->alive; i++) {
        long st = http_fetch_while(&h->http, &h->alive, h->seg[i], (char *)h->buf, SEG_MAX, &n);
        if (st != 200) st = http_fetch_while(&h->http, &h->alive, h->seg[i], (char *)h->buf, SEG_MAX, &n);   /* once more */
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
    http_keep_close(&h->http);
    pthread_mutex_destroy(&h->mx);
    pthread_cond_destroy(&h->cv);
    free(h->ring); free(h->buf); free(h->seg); free(h->dur); free(h->list);
    free(h);
}

hls_t *hls_open(const char *m3u8, long start_ms, unsigned *rate, unsigned *ch, long *at_ms) {
    hls_t *h = calloc(1, sizeof *h);
    if (!h) return NULL;
    pthread_mutex_init(&h->mx, NULL);
    pthread_cond_init(&h->cv, NULL);
    h->list = malloc(LIST_MAX);
    h->buf = malloc(SEG_MAX);
    size_t n = 0;
    if (!h->list || !h->buf || http_fetch(&h->http, m3u8, h->list, LIST_MAX, &n) != 200 || strstr(h->list, "#EXT-X-KEY")) {
        hls_close(h);
        return NULL;
    }
    int cap = 0;
    float next_dur = 0;
    for (char *l = h->list, *e; l && *l; l = e) {
        e = strchr(l, '\n');
        if (e) *e++ = 0;
        size_t len = strlen(l);
        if (len && l[len - 1] == '\r') l[len - 1] = 0;
        if (!strncmp(l, "#EXT-X-MAP:URI=\"", 16)) {
            h->map = l + 16;
            char *q = strchr(h->map, '"');
            if (q) *q = 0;
        } else if (!strncmp(l, "#EXTINF:", 8)) {
            next_dur = strtof(l + 8, NULL);
        } else if (!strncmp(l, "http", 4)) {
            if (h->nseg == cap) {
                cap = cap ? cap * 2 : 256;
                char **s = realloc(h->seg, (size_t)cap * sizeof *s);
                if (s) h->seg = s;
                float *d = s ? realloc(h->dur, (size_t)cap * sizeof *d) : NULL;
                if (!d) break;
                h->dur = d;
            }
            h->dur[h->nseg] = next_dur;
            h->seg[h->nseg++] = l;
            next_dur = 0;
        }
    }
    h->dec = NeAACDecOpen();
    long seg_ms = 0;
    if (start_ms > 0 && (h->first = hls_segment_at(h->dur, h->nseg, start_ms, &seg_ms)) < 0) h->nseg = 0;   /* past the end */
    h->skip_ms = start_ms > 0 ? start_ms - seg_ms : 0;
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
    *at_ms = start_ms > 0 ? start_ms : 0;
    return h;
}

/* Waits at most a second, so that the caller can answer commands while a slow segment comes in; gives up after
   STALL_SECONDS without audio. */
long hls_read(hls_t *h, int16_t *buf, long frames) {
    enum { STALL_SECONDS = 15 };
    struct timespec ts;
    pthread_mutex_lock(&h->mx);
    if (!ring_have(h) && h->alive) {
        clock_gettime(CLOCK_REALTIME, &ts);
        ts.tv_sec += 1;
        pthread_cond_timedwait(&h->cv, &h->mx, &ts);
    }
    uint32_t have = ring_have(h);
    long k = frames < (long)have ? frames : (long)have;
    for (long i = 0; i < k; i++) {
        memcpy(buf + (size_t)i * h->ch, h->ring + (size_t)h->tail * h->ch, h->ch * sizeof(int16_t));
        h->tail = (h->tail + 1) % RING_FRAMES;
    }
    pthread_mutex_unlock(&h->mx);
    clock_gettime(CLOCK_MONOTONIC, &ts);
    if (k || !h->alive) { h->stall_since = 0; return k; }
    if (!h->stall_since) h->stall_since = ts.tv_sec;
    return ts.tv_sec - h->stall_since < STALL_SECONDS ? AS_WAIT : 0;
}


// The stream reader's parts without network or decoder, see as_core.h.
#include <ctype.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>
#include <time.h>
#include "as_core.h"

// ---- byte ring ----

int ring_init(struct byte_ring *r, size_t size) {
    memset(r, 0, sizeof *r);
    if (!(r->data = malloc(size))) return -1;
    r->size = size;
    pthread_mutex_init(&r->lock, NULL);
    pthread_cond_init(&r->changed, NULL);
    return 0;
}

void ring_free(struct byte_ring *r) {
    if (!r->data) return;
    free(r->data);
    pthread_mutex_destroy(&r->lock);
    pthread_cond_destroy(&r->changed);
    r->data = NULL;
}

static struct timespec deadline_in(int ms) {
    struct timespec t;
    clock_gettime(CLOCK_REALTIME, &t);
    t.tv_sec += ms / 1000;
    t.tv_nsec += (long)(ms % 1000) * 1000000L;
    if (t.tv_nsec >= 1000000000L) { t.tv_sec++; t.tv_nsec -= 1000000000L; }
    return t;
}

int ring_write(struct byte_ring *r, const uint8_t *p, size_t n) {
    pthread_mutex_lock(&r->lock);
    while (n && !r->reader_gone) {
        if (r->count == r->size) {                /* full: the decoder is behind or paused */
            struct timespec t = deadline_in(1000);
            pthread_cond_timedwait(&r->changed, &r->lock, &t);
            continue;
        }
        size_t end = (r->start + r->count) % r->size;
        size_t k = r->size - r->count;            /* free bytes, of which the first run ends at the buffer's end */
        if (k > r->size - end) k = r->size - end;
        if (k > n) k = n;
        memcpy(r->data + end, p, k);
        r->count += k;
        p += k;
        n -= k;
        pthread_cond_broadcast(&r->changed);
    }
    int gone = r->reader_gone;
    pthread_mutex_unlock(&r->lock);
    return gone ? -1 : 0;
}

size_t ring_read(struct byte_ring *r, uint8_t *p, size_t n, int wait_ms) {
    size_t got = 0;
    pthread_mutex_lock(&r->lock);
    struct timespec t = deadline_in(wait_ms);
    while (got < n) {
        if (!r->count) {
            if (r->writer_done || pthread_cond_timedwait(&r->changed, &r->lock, &t)) break;
            continue;
        }
        size_t k = r->count < r->size - r->start ? r->count : r->size - r->start;
        if (k > n - got) k = n - got;
        memcpy(p + got, r->data + r->start, k);
        r->start = (r->start + k) % r->size;
        r->count -= k;
        got += k;
        t = deadline_in(wait_ms);
        pthread_cond_broadcast(&r->changed);
    }
    pthread_mutex_unlock(&r->lock);
    return got;
}

size_t ring_wait_for(struct byte_ring *r, size_t want, int wait_ms) {
    pthread_mutex_lock(&r->lock);
    struct timespec t = deadline_in(wait_ms);
    while (r->count < want && !r->writer_done && !pthread_cond_timedwait(&r->changed, &r->lock, &t)) {}
    size_t have = r->count;
    pthread_mutex_unlock(&r->lock);
    return have;
}

void ring_writer_done(struct byte_ring *r) {
    pthread_mutex_lock(&r->lock);
    r->writer_done = 1;
    pthread_cond_broadcast(&r->changed);
    pthread_mutex_unlock(&r->lock);
}

void ring_reader_gone(struct byte_ring *r) {
    pthread_mutex_lock(&r->lock);
    r->reader_gone = 1;
    pthread_cond_broadcast(&r->changed);
    pthread_mutex_unlock(&r->lock);
}

// ---- ICY metadata ----

void icy_start(struct icy_filter *f, unsigned interval) {
    memset(f, 0, sizeof *f);
    f->interval = interval;
    f->audio_left = interval;
}

int icy_feed(struct icy_filter *f, const uint8_t *p, size_t n, int (*audio)(void *ud, const uint8_t *p, size_t n),
             void *ud) {
    if (!f->interval) return n && audio(ud, p, n) ? -1 : 0;
    while (n) {
        if (f->audio_left) {                      /* audio up to the next length byte */
            size_t k = n < f->audio_left ? n : f->audio_left;
            if (audio(ud, p, k)) return -1;
            f->audio_left -= (unsigned)k;
            p += k;
            n -= k;
        } else if (!f->meta_left) {               /* the length byte; a zero means no text this time */
            f->meta_left = *p * 16u;
            f->meta_len = 0;
            p++;
            n--;
            if (!f->meta_left) f->audio_left = f->interval;
        } else {                                  /* text, possibly split over several calls */
            size_t k = n < f->meta_left ? n : f->meta_left;
            memcpy(f->meta + f->meta_len, p, k);
            f->meta_len += (unsigned)k;
            f->meta_left -= (unsigned)k;
            p += k;
            n -= k;
            if (!f->meta_left) {
                f->meta[f->meta_len] = 0;
                char t[sizeof f->title];
                if (icy_title(f->meta, f->meta_len, t, sizeof t) && t[0]) { memcpy(f->title, t, sizeof t); f->titles++; }
                f->audio_left = f->interval;
            }
        }
    }
    return 0;
}

/* 1 when s[0..n) starts with a key and its opening quote: letters, then "='". */
static int starts_key(const char *s, size_t n) {
    size_t i = 0;
    while (i < n && isalpha((unsigned char)s[i])) i++;
    return i > 0 && i + 1 < n && s[i] == '=' && s[i + 1] == '\'';
}

int icy_title(const char *meta, size_t len, char *out, size_t cap) {
    static const char key[] = "StreamTitle='";
    size_t k = sizeof key - 1, from = 0;
    while (len && !meta[len - 1]) len--;          /* the zero padding */
    while (from + k <= len && memcmp(meta + from, key, k)) from++;
    if (from + k > len || !cap) return 0;
    from += k;
    size_t end = len;                             /* no "';" at all: the rest, without a closing quote */
    for (size_t i = from; i + 1 < len; i++) {
        if (meta[i] != '\'' || meta[i + 1] != ';') continue;
        size_t after = i + 2;
        if (after == len || starts_key(meta + after, len - after)) { end = i; break; }
    }
    if (end == len && end > from && meta[end - 1] == '\'') end--;
    size_t take = end - from < cap - 1 ? end - from : cap - 1;
    memcpy(out, meta + from, take);
    out[take] = 0;
    return 1;
}

// ---- header lines ----

int header_value(const char *line, size_t len, const char *name, char *out, size_t cap) {
    size_t k = strlen(name);
    if (len <= k || line[k] != ':' || strncasecmp(line, name, k) || !cap) return 0;
    const char *v = line + k + 1, *end = line + len;
    while (v < end && (*v == ' ' || *v == '\t')) v++;
    while (end > v && (end[-1] == '\r' || end[-1] == '\n' || end[-1] == ' ' || end[-1] == '\t')) end--;
    size_t take = (size_t)(end - v) < cap - 1 ? (size_t)(end - v) : cap - 1;
    memcpy(out, v, take);
    out[take] = 0;
    return 1;
}

int header_is_status(const char *line, size_t len) {
    return (len >= 5 && !memcmp(line, "HTTP/", 5)) || (len >= 4 && !memcmp(line, "ICY ", 4));
}

// ---- host names ----

int url_host_is_local(const char *url) {
    static const char *const LAN[] = { ".local", ".lan", ".home", ".internal", ".localdomain", ".home.arpa" };
    const char *h = strstr(url, "://");
    h = h ? h + 3 : url;
    size_t n = strcspn(h, "/?#");
    const char *at = memchr(h, '@', n);                  /* user:password@ */
    if (at) { n -= (size_t)(at + 1 - h); h = at + 1; }
    if (n && h[0] == '[') return 1;                       /* an IPv6 literal */
    const char *colon = memchr(h, ':', n);
    if (colon) n = (size_t)(colon - h);
    if (n && h[n - 1] == '.') n--;
    if (!n) return 0;
    size_t digits = 0;
    for (size_t i = 0; i < n; i++) digits += (h[i] >= '0' && h[i] <= '9') || h[i] == '.';
    if (digits == n || !memchr(h, '.', n) || (n == 9 && !strncasecmp(h, "localhost", 9))) return 1;
    for (size_t i = 0; i < sizeof LAN / sizeof *LAN; i++) {
        size_t k = strlen(LAN[i]);
        if (n > k && !strncasecmp(h + n - k, LAN[i], k)) return 1;
    }
    return 0;
}

// ---- MP3 length ----

/* Layer III bit rates in kbit/s by the header's 4-bit index (0 = free format, 15 = invalid): MPEG-1, then MPEG-2
   and 2.5 (ISO/IEC 11172-3 and 13818-3). */
static const unsigned short KBPS_MPEG1[16] = {
    0, 32, 40, 48, 56, 64, 80, 96,
    112, 128, 160, 192, 224, 256, 320, 0,
};
static const unsigned short KBPS_MPEG2[16] = {
    0, 8, 16, 24, 32, 40, 48, 56,
    64, 80, 96, 112, 128, 144, 160, 0,
};

long mp3_length_ms(uint64_t pcm_frames, unsigned rate, const uint8_t frame[4], uint64_t bytes, uint64_t audio_start) {
    if (pcm_frames != UINT64_MAX && rate) return (long)(pcm_frames * 1000 / rate);
    if (frame[0] != 0xFF || (frame[1] & 0xE0) != 0xE0) return 0;   /* not a frame header */
    unsigned version = (frame[1] >> 3) & 3;      /* 3: MPEG-1, 2: MPEG-2, 0: MPEG-2.5, 1: reserved */
    if (version == 1) return 0;
    unsigned kbps = (version == 3 ? KBPS_MPEG1 : KBPS_MPEG2)[frame[2] >> 4];
    if (!kbps || bytes == UINT64_MAX || bytes <= audio_start) return 0;
    return (long)((bytes - audio_start) * 8 / kbps);  /* bits / (kbit/s) = ms */
}

// ---- seeking ----

uint64_t mp3_byte_at(uint64_t audio_start, uint64_t bytes, long length_ms, long pos_ms) {
    if (bytes <= audio_start || length_ms <= 0 || pos_ms <= 0) return audio_start;
    if (pos_ms >= length_ms) return bytes;
    return audio_start + (uint64_t)((double)(bytes - audio_start) * (double)pos_ms / (double)length_ms);
}

int jf_is_stream(const char *url) {
    const char *a = strstr(url, "/Audio/"), *q = strchr(url, '?');
    return a && q && a < q && strstr(a, "/stream") && strstr(q, "api_key=");
}

int jf_url_at(const char *url, long ms, char *out, size_t cap) {
    static const char key[] = "startTimeTicks=";
    size_t o = 0, n = strlen(url);
    if (!cap) return -1;
    for (size_t i = 0; i < n;) {                      /* copy, leaving out any startTimeTicks parameter */
        int param = i > 0 && (url[i - 1] == '?' || url[i - 1] == '&');
        if (param && !strncasecmp(url + i, key, sizeof key - 1)) {
            size_t e = i + strcspn(url + i, "&#");
            if (url[e] == '&') e++;
            else if (o && (out[o - 1] == '&')) o--;   /* it was the last one: its '&' goes too */
            i = e;
            continue;
        }
        if (o + 1 >= cap) return -1;
        out[o++] = url[i++];
    }
    out[o] = 0;
    int k = snprintf(out + o, cap - o, "%s%s%lld", strchr(out, '?') ? (o && (out[o - 1] == '?' || out[o - 1] == '&') ? "" : "&") : "?",
                     key, (long long)(ms < 0 ? 0 : ms) * 10000LL);
    return k < 0 || (size_t)k >= cap - o ? -1 : 0;
}

int hls_segment_at(const float *dur, int n, long ms, long *seg_ms) {
    double at = 0;
    for (int i = 0; i < n; i++) {
        double next = at + (double)dur[i] * 1000.0;
        if ((double)ms < next) { *seg_ms = (long)(at + 0.5); return i; }
        at = next;
    }
    *seg_ms = (long)(at + 0.5);
    return -1;
}

int seek_target_ms(const char *arg, long cur_ms, long dur_ms, long *out) {
    char *end;
    while (*arg == ' ') arg++;
    int absolute = *arg == '=';
    if (absolute) arg++;
    if (!absolute && *arg != '+' && *arg != '-') return 0;
    long s = strtol(arg, &end, 10);
    if (end == arg || (*end && *end != ' ') || dur_ms <= 0 || s > 86400 || s < -86400) return 0;
    long t = absolute ? s * 1000 : cur_ms + s * 1000;
    *out = t < 0 ? 0 : t > dur_ms ? dur_ms : t;
    return 1;
}

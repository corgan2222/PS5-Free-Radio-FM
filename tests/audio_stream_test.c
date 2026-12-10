// The stream reader's parts without network: ICY metadata taken out of the audio across any chunk boundary, the
// StreamTitle with quotes and semicolons, header lines, the byte ring's wrap-around and back-pressure, the MP3
// length estimate, and what seeking computes without a stream.
//   cc -fsanitize=address,undefined -Isrc/player -o audio_stream_test tests/audio_stream_test.c src/player/as_core.c -lpthread
//   ./audio_stream_test
#include <assert.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include <unistd.h>
#include "as_core.h"

struct collect { uint8_t buf[4096]; size_t len; };
static int collect(void *ud, const uint8_t *p, size_t n) {
    struct collect *c = ud;
    assert(c->len + n <= sizeof c->buf);
    memcpy(c->buf + c->len, p, n);
    c->len += n;
    return 0;
}

/* Appends one metadata block: the length byte, the text, zero padding to a multiple of 16. */
static size_t put_meta(uint8_t *at, const char *text) {
    size_t n = strlen(text), blocks = (n + 15) / 16;
    at[0] = (uint8_t)blocks;
    memset(at + 1, 0, blocks * 16);
    memcpy(at + 1, text, n);
    return 1 + blocks * 16;
}

static void test_icy(void) {
    enum { EVERY = 16 };
    uint8_t wire[2048], audio[512];
    size_t w = 0, a = 0;
    const char *meta[] = { "StreamTitle='First';StreamUrl='http://x.test/';", "",
                           "StreamTitle='Rock 'n' Roll; Live';StreamUrl='';", NULL };
    for (int block = 0; block < 6; block++) {
        for (int i = 0; i < EVERY; i++) audio[a] = (uint8_t)(a * 7 + 1), wire[w++] = audio[a++];
        const char *m = block < 3 ? meta[block] : "";
        w += put_meta(wire + w, m);                  /* blocks 1, 3, 4, 5: a zero length byte */
    }
    for (size_t chunk = 1; chunk <= w; chunk++) {     /* every chunk size, so each boundary falls everywhere once */
        struct icy_filter f;
        struct collect c = { .len = 0 };
        unsigned changes = 0;
        char seen[3][256] = { "", "", "" };
        icy_start(&f, EVERY);
        for (size_t at = 0; at < w; at += chunk) {
            size_t k = w - at < chunk ? w - at : chunk;
            assert(!icy_feed(&f, wire + at, k, collect, &c));
            if (f.titles != changes && changes < 3) snprintf(seen[changes++], sizeof seen[0], "%s", f.title);
        }
        assert(c.len == a && !memcmp(c.buf, audio, a));
        assert(f.titles == 2);
        if (chunk == 1) assert(!strcmp(seen[0], "First") && !strcmp(seen[1], "Rock 'n' Roll; Live"));
        assert(!strcmp(f.title, "Rock 'n' Roll; Live"));
    }
    struct icy_filter plain;                          /* no metaint: everything is audio */
    struct collect c = { .len = 0 };
    icy_start(&plain, 0);
    assert(!icy_feed(&plain, wire, 100, collect, &c) && c.len == 100 && !memcmp(c.buf, wire, 100));
}

static int refuse(void *ud, const uint8_t *p, size_t n) { (void)ud; (void)p; (void)n; return 1; }

static void test_titles(void) {
    char t[32];
    const char *m;
    m = "StreamTitle='A - B';";
    assert(icy_title(m, strlen(m), t, sizeof t) && !strcmp(t, "A - B"));
    m = "StreamTitle='It's 5 o'clock';StreamUrl='u';";
    assert(icy_title(m, strlen(m), t, sizeof t) && !strcmp(t, "It's 5 o'clock"));
    m = "StreamTitle='a';b';StreamUrl='';";           /* "';" inside the title, not followed by a key */
    assert(icy_title(m, strlen(m), t, sizeof t) && !strcmp(t, "a';b"));
    m = "StreamTitle='no end";
    assert(icy_title(m, strlen(m), t, sizeof t) && !strcmp(t, "no end"));
    m = "StreamTitle='';";
    assert(icy_title(m, strlen(m), t, sizeof t) && !strcmp(t, ""));
    m = "StreamUrl='x';";
    assert(!icy_title(m, strlen(m), t, sizeof t));
    m = "StreamTitle='A title far longer than the buffer holds';";
    assert(icy_title(m, strlen(m), t, sizeof t) && strlen(t) == sizeof t - 1);
    struct icy_filter f;                              /* an empty title leaves the last one standing */
    uint8_t wire[64];
    icy_start(&f, 1);
    size_t n = 0;
    wire[n++] = 'x';
    n += put_meta(wire + n, "StreamTitle='';");
    struct collect c = { .len = 0 };
    assert(!icy_feed(&f, wire, n, collect, &c) && f.titles == 0 && c.len == 1);
    assert(icy_feed(&f, (const uint8_t *)"y", 1, refuse, NULL) == -1);
}

static void test_headers(void) {
    char v[16];
    const char *l = "icy-metaint: 16000\r\n";
    assert(header_value(l, strlen(l), "icy-metaint", v, sizeof v) && !strcmp(v, "16000"));
    l = "ICY-Name:\tRadio X  \r\n";
    assert(header_value(l, strlen(l), "icy-name", v, sizeof v) && !strcmp(v, "Radio X"));
    l = "Content-Length: 123456789012345678901234\r\n";
    assert(header_value(l, strlen(l), "content-length", v, sizeof v) && strlen(v) == sizeof v - 1);
    l = "icy-name-extra: x\r\n";
    assert(!header_value(l, strlen(l), "icy-name", v, sizeof v));
    l = "icy-metaint\r\n";
    assert(!header_value(l, strlen(l), "icy-metaint", v, sizeof v));
    assert(header_is_status("HTTP/1.1 302 Found\r\n", 20) && header_is_status("ICY 200 OK\r\n", 12));
    assert(!header_is_status("icy-br: 128\r\n", 13));
}

static struct byte_ring g_ring;
enum { TOTAL = 1 << 20 };

static void *writer(void *arg) {
    (void)arg;
    uint8_t chunk[777];
    for (size_t at = 0; at < TOTAL;) {
        size_t k = TOTAL - at < sizeof chunk ? TOTAL - at : sizeof chunk;
        for (size_t i = 0; i < k; i++) chunk[i] = (uint8_t)((at + i) * 31 >> 3);
        assert(!ring_write(&g_ring, chunk, k));
        at += k;
    }
    ring_writer_done(&g_ring);
    return NULL;
}

static void *stuck_writer(void *arg) {
    static const uint8_t lots[5000];
    *(int *)arg = ring_write(&g_ring, lots, sizeof lots);
    return NULL;
}

static double now(void) {
    struct timespec t;
    clock_gettime(CLOCK_MONOTONIC, &t);
    return t.tv_sec + t.tv_nsec / 1e9;
}

static void test_ring(void) {
    uint8_t out[1500];
    /* wrap-around and back-pressure: a small ring, a slow reader with uneven reads */
    assert(!ring_init(&g_ring, 1000));
    pthread_t t;
    pthread_create(&t, NULL, writer, NULL);
    size_t got = 0, full_seen = 0;
    unsigned seed = 1;
    for (;;) {
        pthread_mutex_lock(&g_ring.lock);
        full_seen += g_ring.count == g_ring.size;
        pthread_mutex_unlock(&g_ring.lock);
        size_t want = 1 + (seed = seed * 1103515245u + 12345u) / 65536 % sizeof out;
        size_t n = ring_read(&g_ring, out, want, 2000);
        for (size_t i = 0; i < n; i++) assert(out[i] == (uint8_t)((got + i) * 31 >> 3));
        got += n;
        if (n < want) break;
        if (got % 64 == 0) usleep(100);
    }
    pthread_join(t, NULL);
    assert(got == TOTAL);
    assert(full_seen > 0);                         /* the writer had to wait */
    assert(ring_read(&g_ring, out, 10, 2000) == 0);   /* done and empty: at once */
    ring_free(&g_ring);

    /* a reader that leaves frees a writer that waits for room */
    assert(!ring_init(&g_ring, 1000));
    int rc = 0;
    pthread_create(&t, NULL, stuck_writer, &rc);
    assert(ring_wait_for(&g_ring, 1000, 2000) == 1000);
    usleep(50000);
    double t0 = now();
    ring_reader_gone(&g_ring);
    pthread_join(t, NULL);
    assert(rc == -1 && now() - t0 < 0.5);
    ring_free(&g_ring);

    /* an empty ring with a writer still there: the reader gives up after its wait */
    assert(!ring_init(&g_ring, 64));
    t0 = now();
    assert(ring_read(&g_ring, out, 10, 150) == 0);
    assert(now() - t0 >= 0.14 && now() - t0 < 1.0);
    assert(ring_write(&g_ring, (const uint8_t *)"abc", 3) == 0);
    assert(ring_wait_for(&g_ring, 64, 100) == 3);  /* not enough: it returns what is there after the wait */
    assert(ring_read(&g_ring, out, 10, 100) == 3 && !memcmp(out, "abc", 3));
    ring_free(&g_ring);
}

static void test_length(void) {
    const uint8_t mpeg1_128[4] = { 0xFF, 0xFB, 0x90, 0x64 };   /* MPEG-1 layer III, 128 kbit/s, 44.1 kHz */
    const uint8_t mpeg2_64[4] = { 0xFF, 0xF3, 0x80, 0xC4 };    /* MPEG-2 layer III, 64 kbit/s, 22.05 kHz */
    const uint8_t mpeg25_8[4] = { 0xFF, 0xE3, 0x10, 0xC4 };    /* MPEG-2.5 layer III, 8 kbit/s */
    const uint8_t junk[4] = { 0x49, 0x44, 0x33, 0x03 };
    assert(mp3_length_ms(44100 * 60, 44100, junk, 0, 0) == 60000);                 /* frame count from Xing/Info */
    assert(mp3_length_ms(UINT64_MAX, 44100, mpeg1_128, 1000000 + 417, 417) == 62500);
    assert(mp3_length_ms(UINT64_MAX, 22050, mpeg2_64, 80000, 0) == 10000);
    assert(mp3_length_ms(UINT64_MAX, 8000, mpeg25_8, 1000, 0) == 1000);
    assert(mp3_length_ms(UINT64_MAX, 44100, mpeg1_128, 0, 0) == 0);                /* no length sent */
    assert(mp3_length_ms(UINT64_MAX, 44100, mpeg1_128, 100, 417) == 0);
    assert(mp3_length_ms(UINT64_MAX, 44100, mpeg1_128, UINT64_MAX, 0) == 0);
    assert(mp3_length_ms(UINT64_MAX, 44100, junk, 100000, 0) == 0);
    const uint8_t free_format[4] = { 0xFF, 0xFB, 0x00, 0x64 };
    assert(mp3_length_ms(UINT64_MAX, 44100, free_format, 100000, 0) == 0);
}

/* Which names skip DNS over HTTPS: the home network's own names and addresses. */
static void test_local_names(void) {
    assert(url_host_is_local("http://nas/music/"));
    assert(url_host_is_local("http://jellyfin:8096"));
    assert(url_host_is_local("http://user:secret@nas:8080/x"));
    assert(url_host_is_local("http://192.0.2.10:8096/Audio/1"));
    assert(url_host_is_local("http://[2001:db8::1]:8096/"));
    assert(url_host_is_local("http://media.local/a.mp3") && url_host_is_local("http://NAS.LAN./a"));
    assert(url_host_is_local("http://box.home.arpa/") && url_host_is_local("http://localhost:9180/"));
    assert(!url_host_is_local("https://soundcloud.com/demo-artist"));
    assert(!url_host_is_local("https://radio.example:8000/stream?a=b.local"));
    assert(!url_host_is_local("http://local.example.com/"));
    assert(!url_host_is_local("http://nas.example.org@radio.example/"));   /* the host is after the @ */
    assert(!url_host_is_local("http:///x"));
}

/* Seeking: the byte offset of a position, the Jellyfin start address, the HLS segment, the command's parsing. */
static void test_seek(void) {
    /* 128 kbit/s: 16000 bytes a second behind a 417-byte tag */
    assert(mp3_byte_at(417, 417 + 16000 * 600, 600000, 0) == 417);
    assert(mp3_byte_at(417, 417 + 16000 * 600, 600000, 10000) == 417 + 160000);
    assert(mp3_byte_at(417, 417 + 16000 * 600, 600000, 599000) == 417 + 16000 * 599);
    assert(mp3_byte_at(417, 417 + 16000 * 600, 600000, 700000) == 417 + 16000 * 600);   /* past the end: the end */
    assert(mp3_byte_at(0, 9600000, 0, 5000) == 0 && mp3_byte_at(100, 50, 1000, 500) == 100);   /* no length, no audio */
    assert(mp3_byte_at(0, 4000000000ULL * 2, 36000000, 18000000) == 4000000000ULL);   /* 8 GB, ten hours: no overflow */

    char u[300];
    const char *jf = "http://jf:8096/Audio/0a1b/stream.mp3?api_key=k&audioCodec=mp3&audioBitRate=320000";
    assert(jf_is_stream(jf) && !jf_is_stream("http://nas/Audio/x.mp3") && !jf_is_stream("http://web/stream.mp3?x=1"));
    assert(jf_url_at(jf, 95500, u, sizeof u) == 0);
    assert(!strcmp(u, "http://jf:8096/Audio/0a1b/stream.mp3?api_key=k&audioCodec=mp3&audioBitRate=320000&startTimeTicks=955000000"));
    char again[300];                                        /* a second seek replaces the first one's start */
    assert(jf_url_at(u, 10000, again, sizeof again) == 0);
    assert(!strcmp(again, "http://jf:8096/Audio/0a1b/stream.mp3?api_key=k&audioCodec=mp3&audioBitRate=320000&startTimeTicks=100000000"));
    assert(jf_url_at("http://jf/Audio/1/stream?startTimeTicks=5&api_key=k", 0, u, sizeof u) == 0 &&
           !strcmp(u, "http://jf/Audio/1/stream?api_key=k&startTimeTicks=0"));
    assert(jf_url_at("http://jf/Audio/1/stream?api_key=k&StartTimeTicks=5", 1, u, sizeof u) == 0 &&
           !strcmp(u, "http://jf/Audio/1/stream?api_key=k&startTimeTicks=10000"));
    assert(jf_url_at("http://jf/Audio/1/stream", 1000, u, sizeof u) == 0 && !strcmp(u, "http://jf/Audio/1/stream?startTimeTicks=10000000"));
    assert(jf_url_at(jf, 1000, u, 40) == -1);

    const float seg[4] = { 10.0f, 10.0f, 9.5f, 4.0f };
    long at = -1;
    assert(hls_segment_at(seg, 4, 0, &at) == 0 && at == 0);
    assert(hls_segment_at(seg, 4, 9999, &at) == 0 && at == 0);
    assert(hls_segment_at(seg, 4, 10000, &at) == 1 && at == 10000);
    assert(hls_segment_at(seg, 4, 29400, &at) == 2 && at == 20000);
    assert(hls_segment_at(seg, 4, 29500, &at) == 3 && at == 29500);
    assert(hls_segment_at(seg, 4, 33500, &at) == -1 && at == 33500);
    assert(hls_segment_at(seg, 0, 0, &at) == -1);

    long t = -1;
    assert(seek_target_ms("+10", 5000, 200000, &t) && t == 15000);
    assert(seek_target_ms("-10", 5000, 200000, &t) && t == 0);      /* not before the start */
    assert(seek_target_ms("+10", 195000, 200000, &t) && t == 200000);   /* not past the end */
    assert(seek_target_ms("=95", 5000, 200000, &t) && t == 95000);
    assert(seek_target_ms(" =0", 5000, 200000, &t) && t == 0);
    assert(seek_target_ms("=999", 5000, 200000, &t) && t == 200000);
    assert(!seek_target_ms("10", 5000, 200000, &t) && !seek_target_ms("+", 5000, 200000, &t));
    assert(!seek_target_ms("+1x", 5000, 200000, &t) && !seek_target_ms("", 5000, 200000, &t));
    assert(!seek_target_ms("+10", 5000, 0, &t));                     /* no length: nothing to seek in */
    assert(!seek_target_ms("+99999999999", 5000, 200000, &t));
}

int main(void) {
    test_seek();
    test_icy();
    test_titles();
    test_headers();
    test_ring();
    test_length();
    test_local_names();
    puts("audio_stream ok");
    return 0;
}

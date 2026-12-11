// Host check of the directory answer's reading.  cc -DDIR_NO_NET -Isrc/vip -o t tests/directory_test.c src/vip/directory.c && ./t
#include <assert.h>
#include <stdio.h>
#include <string.h>
#include "directory.h"

int main(void) {
    struct dir_row r[DIR_PAGE];
    const char *json =
        "[{\"changeuuid\":\"a\",\"name\":\"# TOP 100 | DJ = Charts\",\"url\":\"http://a.example/x\",\"url_resolved\":\"https://b.example/stream?x={1}\","
        "\"favicon\":\"https://b.example/logo.png\",\"tags\":\"dance,pop\",\"countrycode\":\"DE\",\"bitrate\":128,\"lastcheckok\":1},"
        "{\"name\":\"Caf\\u00e9 \\\"Jazz\\\" \\u2013 Radio\",\"url\":\"http://c.example/s\",\"url_resolved\":\"\",\"favicon\":\"\",\"tags\":\"\","
        "\"countrycode\":\"FR\",\"bitrate\":0},"
        "{\"name\":\"no address\",\"url\":\"\",\"url_resolved\":null,\"tags\":\"x\"},"
        "{\"name\":\"!!!\",\"url\":\"http://d.example/s\"},"
        "{\"name\":\"ftp one\",\"url_resolved\":\"ftp://e.example/s\"},"
        "{\"name\":\"A name that is much longer than the forty bytes a station name may have in the list\",\"url_resolved\":\"http://f.example/s\","
        "\"favicon\":\"javascript:alert(1)\",\"tags\":\"a very long genre name indeed, second\",\"bitrate\":320}]";
    int n = dir_parse(json, r, DIR_PAGE);
    assert(n == 3);
    /* the sign in front goes (a # would make the line a comment), = and | become blanks; the resolved address wins */
    assert(!strcmp(r[0].name, "TOP 100   DJ   Charts") && !strcmp(r[0].url, "https://b.example/stream?x={1}"));
    assert(!strcmp(r[0].genre, "dance") && !strcmp(r[0].cc, "DE") && r[0].bitrate == 128 && !strcmp(r[0].icon, "https://b.example/logo.png"));
    /* escapes: é and – as UTF-8, the quotes kept; an empty resolved address falls back to url */
    assert(!strcmp(r[1].name, "Caf\xc3\xa9 \"Jazz\" \xe2\x80\x93 Radio") && !strcmp(r[1].url, "http://c.example/s") && !r[1].genre[0] && !r[1].icon[0]);
    /* too long: cut at 40 and 20 bytes; a picture address that is not http is dropped */
    assert(strlen(r[2].name) == 40 && strlen(r[2].genre) == 20 && !r[2].icon[0] && r[2].bitrate == 320);
    assert(dir_parse("no json at all", r, DIR_PAGE) == 0 && dir_parse("[{\"name\":\"cut", r, DIR_PAGE) == 0);
    assert(dir_parse(json, r, 1) == 1);
    int c[17];
    memset(c, 0, sizeof c);
    dir_parse_counts("[{\"name\":\"pop\",\"stationcount\":4123},{\"name\":\"techno pop\",\"stationcount\":7},"
                         "{\"name\":\"techno\",\"stationcount\":1558},{\"name\":\"drum and bass\",\"stationcount\":301}]", c);
    assert(c[0] == 0 && c[1] == 1558 && c[4] == 301 && c[10] == 4123 && c[2] == 0);   /* only the exact names count */

    /* the cache: a file per query, kept apart by tag, country and offset; no sign of the tag reaches the name */
    char a[64], b[64];
    dir_cache_name("drum and bass", "DE", 0, a, sizeof a);
    assert(!strncmp(a, "q-de-0-", 7) && strlen(a) == 7 + 8 + 5 && !strcmp(a + strlen(a) - 5, ".json"));
    dir_cache_name("drum and bass", "", 8, b, sizeof b);
    assert(!strncmp(b, "q-xx-8-", 7) && strcmp(a + 7, b + 7) == 0);
    dir_cache_name("house", "DE", 0, b, sizeof b);
    assert(strcmp(a, b));
    dir_cache_name("../x", "../", -3, b, sizeof b);
    assert(!strncmp(b, "q-xx-0-", 7) && !strchr(b + 2, '/'));
    /* a day long fresh; a time ahead of the clock or none is not */
    assert(dir_cache_fresh(1000, 1000 + DIR_FRESH - 1) && !dir_cache_fresh(1000, 1000 + DIR_FRESH) && !dir_cache_fresh(2000, 1000) && !dir_cache_fresh(0, 5));
    /* eviction: the oldest go until count and bytes fit */
    long long mt[5] = { 50, 10, 40, 20, 30 };
    long sz[5] = { 100, 100, 100, 100, 700 };
    int drop[5];
    assert(dir_evict(mt, sz, 5, 5, 2000, drop) == 0);
    assert(dir_evict(mt, sz, 5, 3, 2000, drop) == 2 && drop[0] == 1 && drop[1] == 3);
    assert(dir_evict(mt, sz, 5, 5, 500, drop) == 3 && drop[0] == 1 && drop[1] == 3 && drop[2] == 4);   /* 1100 bytes, then 300 */
    assert(dir_evict(mt, sz, 0, 0, 0, drop) == 0);
    /* retries: no answer, 429 and 5xx three more times with a growing pause; other statuses and a fourth not */
    assert(dir_retry_ms(1, 503) == 2000 && dir_retry_ms(2, 502) == 4000 && dir_retry_ms(3, -1) == 8000 && dir_retry_ms(1, 429) == 2000);
    assert(dir_retry_ms(4, 503) < 0 && dir_retry_ms(1, 404) < 0 && dir_retry_ms(1, 400) < 0 && dir_retry_ms(0, 503) < 0);
    /* a preload pass at most once a day */
    assert(dir_pass_due(0, 100) && !dir_pass_due(1000, 1000 + DIR_FRESH - 1) && dir_pass_due(1000, 1000 + DIR_FRESH) && dir_pass_due(5000, 100));
    puts("ok");
    return 0;
}

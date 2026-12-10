// Host check of the directory answer's reading.  cc -DVIP_DIR_NO_NET -Isrc/vip -o t tests/vip_dir_test.c src/vip/vip_dir.c && ./t
#include <assert.h>
#include <stdio.h>
#include <string.h>
#include "vip_dir.h"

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
    int n = vip_dir_parse(json, r, DIR_PAGE);
    assert(n == 3);
    /* the sign in front goes (a # would make the line a comment), = and | become blanks; the resolved address wins */
    assert(!strcmp(r[0].name, "TOP 100   DJ   Charts") && !strcmp(r[0].url, "https://b.example/stream?x={1}"));
    assert(!strcmp(r[0].genre, "dance") && !strcmp(r[0].cc, "DE") && r[0].bitrate == 128 && !strcmp(r[0].icon, "https://b.example/logo.png"));
    /* escapes: é and – as UTF-8, the quotes kept; an empty resolved address falls back to url */
    assert(!strcmp(r[1].name, "Caf\xc3\xa9 \"Jazz\" \xe2\x80\x93 Radio") && !strcmp(r[1].url, "http://c.example/s") && !r[1].genre[0] && !r[1].icon[0]);
    /* too long: cut at 40 and 20 bytes; a picture address that is not http is dropped */
    assert(strlen(r[2].name) == 40 && strlen(r[2].genre) == 20 && !r[2].icon[0] && r[2].bitrate == 320);
    assert(vip_dir_parse("no json at all", r, DIR_PAGE) == 0 && vip_dir_parse("[{\"name\":\"cut", r, DIR_PAGE) == 0);
    assert(vip_dir_parse(json, r, 1) == 1);
    int c[17];
    memset(c, 0, sizeof c);
    vip_dir_parse_counts("[{\"name\":\"pop\",\"stationcount\":4123},{\"name\":\"techno pop\",\"stationcount\":7},"
                         "{\"name\":\"techno\",\"stationcount\":1558},{\"name\":\"drum and bass\",\"stationcount\":301}]", c);
    assert(c[0] == 0 && c[1] == 1558 && c[4] == 301 && c[10] == 4123 && c[2] == 0);   /* only the exact names count */
    puts("ok");
    return 0;
}

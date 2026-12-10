// Playlist files: entries of an M3U with and without #EXTINF, a PLS, and what counts as a playlist address.
//   cc -Isrc/player -o m3u_test tests/m3u_test.c && ./m3u_test
#include <assert.h>
#include "m3u.h"

int main(void) {
    char line[200], title[100];
    int secs;
    const char *m = "\xEF\xBB\xBF#EXTM3U\r\n#EXTINF:215,Neon Palms - Night Drive\r\nVice Nights\\01 Neon Palms - Night Drive.mp3\r\n\r\n"
                    "# a remark\r\n  /data/music/b.mp3  \r\n#EXTINF:-1,Some Radio\nhttp://radio.test:8000/live?x=1\n";
    const char *p = m;
    assert(m3u_next(&p, line, sizeof line, title, sizeof title, &secs) && !strcmp(line, "Vice Nights\\01 Neon Palms - Night Drive.mp3") &&
           !strcmp(title, "Neon Palms - Night Drive") && secs == 215);
    assert(m3u_next(&p, line, sizeof line, title, sizeof title, &secs) && !strcmp(line, "/data/music/b.mp3") && !title[0] && !secs);
    assert(m3u_next(&p, line, sizeof line, title, sizeof title, &secs) && !strcmp(line, "http://radio.test:8000/live?x=1") &&
           !strcmp(title, "Some Radio") && !secs);
    assert(!m3u_next(&p, line, sizeof line, title, sizeof title, &secs));

    assert(m3u_first_stream(m, line, sizeof line) && !strcmp(line, "http://radio.test:8000/live?x=1"));
    assert(m3u_first_stream("[playlist]\nNumberOfEntries=2\nFile1=https://a.test/one\nTitle1=One\nLength1=-1\nFile2=http://a.test/two\nVersion=2\n",
                            line, sizeof line) && !strcmp(line, "https://a.test/one"));
    assert(!m3u_first_stream("#EXTM3U\nsong.mp3\n", line, sizeof line) && !line[0]);

    char tiny[8];                                              /* a line longer than the buffer is cut, never written past it */
    p = "http://a-very-long-address.test/stream\n";
    assert(m3u_next(&p, tiny, sizeof tiny, title, sizeof title, &secs) && !strcmp(tiny, "http://"));

    assert(m3u_is_list("http://a.test/listen.m3u") && m3u_is_list("http://a.test/LISTEN.PLS?sid=1") && m3u_is_list("/data/music/mix.m3u"));
    assert(!m3u_is_list("http://a.test/live.m3u8") && !m3u_is_list("http://a.test/stream.mp3") && !m3u_is_list("m3u"));
    puts("ok");
    return 0;
}

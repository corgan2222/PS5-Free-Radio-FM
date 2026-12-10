// Host check of the stream path: opens each address, decodes a few seconds and prints what came out.
//   cc -DSC_CACHE='"/tmp/sc_client_id.txt"' -DVR_DOH_URL='""' -Isrc/player -o stream_test \
//      tests/stream_test.c src/player/stream.c src/player/soundcloud.c src/player/hls_aac.c <faad2 objects> -lcurl -lpthread -lm
//   ./stream_test <address> [more addresses]     exit code 0 = every address gave audio
#define DR_MP3_IMPLEMENTATION
#include "../src/third_party/dr_mp3.h"
#include <stdio.h>
#include <sys/stat.h>
#include <string.h>
#include "soundcloud.h"
#include "stream.h"

int main(int argc, char **argv) {
    int bad = 0;
#ifdef PS5_TEST   /* on the console: fixed addresses, the result in a file */
    static char *fixed[] = { "", "https://st01.sslstream.dlf.de/dlf/01/128/mp3/stream.mp3", "http://radio.plaza.one/mp3",
                             "https://soundcloud.com/corgan/fred-the-cat-a2-mukke",
                             "https://soundcloud.com/jaweniam/jawxn-moodclub-30-11-2025" };
    argc = 5; argv = fixed;
    mkdir("/data/gta6-free-radio-fm", 0777);
    if (!freopen("/data/gta6-free-radio-fm/stream_test.log", "w", stdout)) return 9;
#ifdef PS5_SYNC   /* instead: list the SoundCloud pages named in soundcloud.txt */
    printf("sync: %d tracks\n", sc_sync("/data/gta6-free-radio-fm"));
    return 0;
#endif
#endif
    if (argc == 3 && !strcmp(argv[1], "--sync")) {   /* --sync <dir>: the profiles in <dir>/soundcloud.txt as a list */
        int n = sc_sync(argv[2]);
        printf("sync: %d tracks\n", n);
        return n > 0 ? 0 : 1;
    }
    for (int i = 1; i < argc; i++) {
        unsigned rate = 0, ch = 0;
        char title[256] = "";
        vr_stream *s = vr_stream_open(argv[i], &rate, &ch, title, sizeof title);
        if (!s) { printf("FAIL open   %s (%s)\n", argv[i], vr_stream_error()); bad++; continue; }
        static int16_t pcm[4096 * 2];
        long frames = 0, loud = 0;
        while (frames < (long)rate * 5) {
            long got = vr_stream_read(s, pcm, 4096);
            if (got <= 0) break;
            for (long k = 0; k < got * (long)ch; k++) if (pcm[k] > 500 || pcm[k] < -500) loud++;
            frames += got;
        }
        int ok = frames >= (long)rate * 5;
        printf("%s %u Hz %u ch, %ld frames, %ld loud samples, title \"%s\", now \"%s\"\n", ok ? "OK  " : "FAIL", rate, ch,
               frames, loud, title, vr_stream_title(s));
        if (!ok) bad++;
        vr_stream_close(s);
        fflush(stdout);
    }
    return bad;
}

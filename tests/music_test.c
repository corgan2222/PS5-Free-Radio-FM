// The music list: only MP3 files, subfolders included, sorted by path, named without folder and ending.
//   cc -Isrc/player -o music_test tests/music_test.c && ./music_test
#include <assert.h>
#include <unistd.h>
#include "music.h"

static void touch(const char *dir, const char *name) {
    char p[400];
    snprintf(p, sizeof p, "%s/%s", dir, name);
    FILE *f = fopen(p, "w");
    assert(f);
    fclose(f);
}

static int fake_tags(const char *addr, char *artist, char *album, char *genre, size_t cap) {
    if (!strstr(addr, "x.mp3")) return 0;
    snprintf(artist, cap, "Tagged"); snprintf(album, cap, "A"); snprintf(genre, cap, "Jazz");
    return 1;
}

int main(void) {
    char data[200], m[300], sub[400], nm[64], *out[8];
    snprintf(data, sizeof data, "/tmp/music-test-%ld", (long)getpid());
    snprintf(m, sizeof m, "%s/music", data);
    snprintf(sub, sizeof sub, "%s/Album", m);
    mkdir(data, 0777); mkdir(m, 0777); mkdir(sub, 0777);
    touch(m, "b song.MP3"); touch(m, "a song.mp3"); touch(m, "notes.txt"); touch(m, ".hidden.mp3"); touch(sub, "01 first.mp3");
    int n = music_scan(data, out, 8);
    assert(n == 3);
    music_name(out[0], nm, sizeof nm); assert(!strcmp(nm, "a song"));
    music_name(out[1], nm, sizeof nm); assert(!strcmp(nm, "01 first"));      /* "…/Album/…" sorts between "a song" and "b song" */
    music_name(out[2], nm, sizeof nm); assert(!strcmp(nm, "b song"));
    for (int i = 0; i < n; i++) free(out[i]);
    assert(music_scan(data, out, 2) == 2);                                    /* never more than asked for */
    free(out[0]); free(out[1]);

    music_entry_name("/data/music/Album/01 first.mp3", nm, sizeof nm); assert(!strcmp(nm, "01 first"));
    music_entry_name("smb://nas/share/b song.mp3", nm, sizeof nm); assert(!strcmp(nm, "b song"));
    music_entry_name("http://nas/music/My%20Song.mp3", nm, sizeof nm); assert(!strcmp(nm, "My Song"));
    music_entry_name("Station One=http://radio.test/x.mp3", nm, sizeof nm); assert(!strcmp(nm, "Station One"));
    music_entry_name("Artist - Title\x1f" "Album\x1f" "215=http://jelly.test:8096/Audio/1/stream.mp3?api_key=k", nm, sizeof nm);
    assert(!strcmp(nm, "Artist - Title"));                                     /* a media server's entry: its first part */

    /* the meta of an entry: from a media server's entry (old and new form), from the tags of a file */
    struct music_meta mm;
    music_meta_of("A - T\x1f" "Alb\x1f" "61\x1f" "A\x1f" "Alb\x1f" "Pop=http://x.test/a.mp3?k=1", &mm, fake_tags);
    assert(!strcmp(mm.folder, "Alb") && !strcmp(mm.artist, "A") && !strcmp(mm.album, "Alb") && !strcmp(mm.genre, "Pop"));
    music_entry_field("A - T\x1f" "Alb\x1f" "61\x1f" "A\x1f" "Alb\x1f" "Pop=http://x.test/a.mp3", MUSIC_F_SECS, nm, sizeof nm);
    assert(!strcmp(nm, "61"));
    music_meta_of("Old\x1f" "Folder\x1f" "7=http://x.test/a=b.mp3", &mm, fake_tags);
    assert(!strcmp(mm.folder, "Folder") && !mm.artist[0] && !mm.album[0] && !mm.genre[0]);
    music_meta_of("http://nas/music/My%20Album/x.mp3", &mm, fake_tags);
    assert(!strcmp(mm.folder, "My Album") && !strcmp(mm.artist, "Tagged") && !strcmp(mm.genre, "Jazz"));
    music_meta_of("/data/music/Loose/y.mp3", &mm, NULL);
    assert(!strcmp(mm.folder, "Loose") && !mm.artist[0]);
    music_entry_field("/data/music/y.mp3", MUSIC_F_ARTIST, nm, sizeof nm);
    assert(!nm[0]);                                                            /* a file has no parts */
    puts("ok");
    return 0;
}

// netfs: the links of a web folder's page, what an address is taken for, and how a refused source is reported.
// With arguments it asks a real computer:  netfs_test shares <host> <user> <password>
//                                           netfs_test dirs <host> <share> <path> <user> <password>
#include <assert.h>
#include <stdio.h>
#include <string.h>
#include <sys/stat.h>
#include <unistd.h>
#include "netfs.h"
#include "id3art.h"

static const char PAGE[] =
    "<html><body><h1>Index of /music/</h1><a href=\"../\">../</a>\n"
    "<a href=\"Album%20One/\">Album One/</a> <a href='01%20Intro.mp3'>01 Intro.mp3</a>\n"
    "<a href=\"cover.jpg\">cover.jpg</a><a href=\"?C=N&amp;O=D\">Name</a><a href=\"B&amp;W.MP3\">x</a>"
    "<a href=\"http://elsewhere/x.mp3\">x</a><a href=\"/music/abs.mp3\">abs</a></body></html>";

static long fake_get(const char *url, char *out, size_t cap) {
    if (!strcmp(url, "http://nas/music/")) { snprintf(out, cap, "%s", PAGE); return 200; }
    if (!strcmp(url, "http://nas/music/Album%20One/")) { snprintf(out, cap, "<a href=\"a.mp3\">a</a>"); return 200; }
    return 404;
}

/* An ID3v2.3 tag holding one text frame and a picture of five bytes. */
static const unsigned char TAG[] = { 'I', 'D', '3', 3, 0, 0, 0, 0, 0, 41,
    'T', 'I', 'T', '2', 0, 0, 0, 3, 0, 0, 0, 'h', 'i',
    'A', 'P', 'I', 'C', 0, 0, 0, 18, 0, 0, 0, 'i', 'm', 'a', 'g', 'e', '/', 'j', 'p', 'g', 0, 3, 0, 0xFF, 0xD8, 0xFF, 0xE0, 0x42 };

static long fake_bytes(const char *url, char *out, size_t cap, size_t *len, int tag_only) {
    const char *body = strstr(url, "cover.jpg") ? "FOLDERPIC" : strstr(url, "Intro") ? (const char *)TAG : "\xff\xfb no tag here";
    size_t n = strstr(url, "Intro") ? sizeof TAG : strlen(body);
    (void)tag_only;
    if (n > cap) n = cap;
    memcpy(out, body, n);
    *len = n;
    return 200;
}
static int file_is(const char *dir, const char *name, const char *want, size_t n) {
    char p[400], got[64];
    snprintf(p, sizeof p, "%s/mcovers/%s", dir, name);
    FILE *f = fopen(p, "rb");
    size_t k = f ? fread(got, 1, sizeof got, f) : 0;
    if (f) fclose(f);
    return k == n && !memcmp(got, want, n);
}

int main(int argc, char **argv) {
    static char out[65536];
    if (argc > 4 && !strcmp(argv[1], "shares")) { netfs_shares(argv[2], argv[3], argv[4], out, sizeof out); puts(out); return 0; }
    if (argc > 6 && !strcmp(argv[1], "dirs")) { netfs_dirs(argv[2], argv[3], argv[4], argv[5], argv[6], out, sizeof out); puts(out); return 0; }

    const uint8_t *img;
    size_t ilen = 0;
    assert(id3_tag_size(TAG) == sizeof TAG && id3_picture(TAG, sizeof TAG, &img, &ilen) && ilen == 5 && img[4] == 0x42);
    assert(!id3_picture(TAG, sizeof TAG - 1, &img, &ilen));                  /* a picture that is not there whole is none */
    assert(!id3_tag_size((const uint8_t *)"\xff\xfb\x90\x00 12345"));

    char href[200];
    const char *p = PAGE;
    int files = 0, dirs = 0, other = 0;
    while (netfs_next_link(&p, href, sizeof href)) {
        int k = netfs_link_kind(href);
        if (k == 1) files++; else if (k == 2) dirs++; else other++;
        if (k == 1 && files == 2) assert(!strcmp(href, "B&W.MP3"));           /* &amp; is an ampersand, the ending counts in any case */
    }
    assert(files == 2 && dirs == 1 && other == 5);                           /* "../", the picture, the sort link, another site, an absolute path */

    char dir[200], path[300], line[400];
    snprintf(dir, sizeof dir, "/tmp/netfs-test-%ld", (long)getpid());
    mkdir(dir, 0777);
    netfs_http_get = fake_get;
    netfs_http_bytes = fake_bytes;
    netfs_init(dir);
    assert(netfs_add("ftp://nas/music", "", "", out, sizeof out) < 0 && strstr(out, "\"error\""));
    assert(netfs_add("smb://nas", "", "", out, sizeof out) < 0);             /* no share */
    assert(netfs_add("http://nas/music", "u", "secret", out, sizeof out) > 0 && strstr(out, "\"files\":3"));
    assert(netfs_sources(out, sizeof out) > 0 && strstr(out, "http://nas/music") && strstr(out, "\"user\":\"u\"") && !strstr(out, "secret"));
    snprintf(path, sizeof path, "%s/network.list", dir);
    FILE *f = fopen(path, "r");
    assert(f && fgets(line, sizeof line, f) && !strcmp(line, "http://nas/music/01%20Intro.mp3\n"));
    assert(fgets(line, sizeof line, f) && !strcmp(line, "http://nas/music/Album%20One/a.mp3\n"));
    fclose(f);
    assert(file_is(dir, "01 Intro.jpg", "\xFF\xD8\xFF\xE0\x42", 5));     /* the picture inside the file */
    assert(file_is(dir, "B&W.jpg", "FOLDERPIC", 9));                        /* no picture inside: the folder's cover.jpg */
    assert(!file_is(dir, "a.jpg", "FOLDERPIC", 9));                         /* the subfolder has no picture of its own */
    assert(netfs_add("http://nas/music/Album%20One", "", "", out, sizeof out) > 0 && strstr(out, "\"files\":3"));   /* a folder inside the first: nothing twice */
    assert(netfs_del(1, out, sizeof out) > 0 && strstr(out, "\"files\":3"));
    netfs_init(dir);                                                          /* the sources come back from the file */
    assert(netfs_sources(out, sizeof out) > 0 && strstr(out, "http://nas/music"));
    assert(netfs_del(0, out, sizeof out) > 0 && strstr(out, "\"files\":0"));
    puts("ok");
    return 0;
}

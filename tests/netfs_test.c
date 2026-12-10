// netfs: the links of a web folder's page, what an address is taken for, and how a refused source is reported.
// With arguments it asks a real computer:  netfs_test shares <host> <user> <password>
//                                           netfs_test dirs <host> <share> <path> <user> <password>
#include <assert.h>
#include <stdio.h>
#include <string.h>
#include <sys/stat.h>
#include <unistd.h>
#include "netfs.h"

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

int main(int argc, char **argv) {
    static char out[65536];
    if (argc > 4 && !strcmp(argv[1], "shares")) { netfs_shares(argv[2], argv[3], argv[4], out, sizeof out); puts(out); return 0; }
    if (argc > 6 && !strcmp(argv[1], "dirs")) { netfs_dirs(argv[2], argv[3], argv[4], argv[5], argv[6], out, sizeof out); puts(out); return 0; }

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
    assert(netfs_add("http://nas/music/Album%20One", "", "", out, sizeof out) > 0 && strstr(out, "\"files\":3"));   /* a folder inside the first: nothing twice */
    assert(netfs_del(1, out, sizeof out) > 0 && strstr(out, "\"files\":3"));
    netfs_init(dir);                                                          /* the sources come back from the file */
    assert(netfs_sources(out, sizeof out) > 0 && strstr(out, "http://nas/music"));
    assert(netfs_del(0, out, sizeof out) > 0 && strstr(out, "\"files\":0"));
    puts("ok");
    return 0;
}

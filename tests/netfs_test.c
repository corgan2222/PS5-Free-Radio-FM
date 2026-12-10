// netfs: the links of a web folder's page, what an address is taken for, and how a refused source is reported.
// With arguments it asks a real computer:  netfs_test shares <host> <user> <password>
//                                           netfs_test dirs <host> <share> <path> <user> <password>
#include <assert.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <unistd.h>
#include "netfs.h"
#include "dlna.h"
#include "id3art.h"
#include "jellyfin.h"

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
/* A Jellyfin server and a DLNA media server, as far as a scan asks them. */
static int g_polls;
static char g_last_auth[400];
static const char DIDL_ROOT[] =
    "<DIDL-Lite xmlns:dc=\"http://purl.org/dc/elements/1.1/\" xmlns:upnp=\"urn:schemas-upnp-org:metadata-1-0/upnp/\">"
    "<container id=\"1$2\" parentID=\"0\" childCount=\"3\"><dc:title>Rock &amp; Roll</dc:title><upnp:class>object.container</upnp:class></container>"
    "<item id=\"f1\" parentID=\"0\"><dc:title>Lossless</dc:title><res protocolInfo=\"http-get:*:audio/flac:*\">http://dl.test/f1.flac</res></item>"
    "</DIDL-Lite>";
static const char DIDL_ROCK[] =
    "<DIDL-Lite xmlns:dc=\"http://purl.org/dc/elements/1.1/\" xmlns:upnp=\"urn:schemas-upnp-org:metadata-1-0/upnp/\">"
    "<item id=\"t1\" parentID=\"1$2\"><dc:title>Fish &amp; Chips</dc:title><upnp:artist>Band</upnp:artist>"
    "<upnp:artist role=\"AlbumArtist\">Other</upnp:artist><upnp:album>Album &#233;</upnp:album><upnp:publisher />"
    "<upnp:albumArtURI>http://dl.test/art?a=1&amp;b=2</upnp:albumArtURI>"
    "<res protocolInfo=\"http-get:*:audio/flac:*\" duration=\"0:09:00\">http://dl.test/t1.flac</res>"
    "<res duration=\"0:03:25.120\" protocolInfo=\"http-get:*:audio/mpeg:DLNA.ORG_PN=MP3\">http://dl.test/t1.mp3?x=1&amp;y=2</res></item>"
    "<item id=\"t2\"><dc:title>No Artist</dc:title><dc:creator>Writer</dc:creator><res>http://dl.test/T2.MP3</res></item>"
    "<item id=\"t1b\"><dc:title>Same file elsewhere</dc:title><res protocolInfo=\"x:audio/mpeg\">http://dl.test/t1.mp3?x=1&amp;y=2</res></item>"
    "</DIDL-Lite>";
/* A Browse answer: the DIDL-Lite text escaped once more, as servers send it. */
static long browse_answer(const char *didl, int n, char *out, size_t cap) {
    size_t o = (size_t)snprintf(out, cap, "<s:Envelope><s:Body><u:BrowseResponse><Result>");
    for (const char *c = didl; *c && o + 8 < cap; c++) {
        const char *r = *c == '&' ? "&amp;" : *c == '<' ? "&lt;" : *c == '>' ? "&gt;" : *c == '"' ? "&quot;" : NULL;
        if (r) { memcpy(out + o, r, strlen(r)); o += strlen(r); } else out[o++] = *c;
    }
    snprintf(out + o, cap - o, "</Result><NumberReturned>%d</NumberReturned><TotalMatches>%d</TotalMatches></u:BrowseResponse></s:Body></s:Envelope>", n, n);
    return 200;
}
static const char SIGNED_IN[] = "{\"User\":{\"Name\":\"Ann\",\"ServerId\":\"s\",\"Id\":\"abc123\",\"Policy\":{\"IsAdministrator\":false}},"
                                "\"SessionInfo\":{\"Id\":\"x\"},\"AccessToken\":\"tok456\",\"ServerId\":\"s\"}";
static long fake_req(const char *url, const char *const *h, const char *body, char *out, size_t cap, size_t *len) {
    long st = 404;
    out[0] = 0;
    for (; h && *h; h++) if (!strncmp(*h, "Authorization:", 14)) snprintf(g_last_auth, sizeof g_last_auth, "%s", *h);
    if (!strcmp(url, "http://jelly.test:8096/Users/AuthenticateByName")) {
        st = body && !strcmp(body, "{\"Username\":\"Ann \\\"A\\\"\",\"Pw\":\"pa\\\\ss\"}") ? 200 : 401;
        if (st == 200) snprintf(out, cap, "%s", SIGNED_IN);
    } else if (strstr(url, "jelly.test:8096/Users/abc123/Items?") && strstr(url, "Recursive=true")) {
        st = 200;
        if (strstr(url, "StartIndex=0&"))
            snprintf(out, cap, "{\"Items\":[{\"Name\":\"Caf\\u00e9\",\"Id\":\"1111\",\"RunTimeTicks\":2150000000,\"Album\":\"Disc/One\",\"AlbumId\":\"aa\","
                     "\"AlbumArtist\":\"Ann Artist\",\"Artists\":[\"x\"],\"ImageTags\":{\"Primary\":\"t\"}},"
                     "{\"Name\":\"Two\",\"Id\":\"2222\",\"Album\":\"Disc/One\",\"AlbumId\":\"aa\",\"Artists\":[\"Solo\",\"B\"]}],\"TotalRecordCount\":3,\"StartIndex\":0}");
        else if (strstr(url, "StartIndex=2&"))
            snprintf(out, cap, "{\"Items\":[{\"Name\":\"Lone\",\"Id\":\"3333\",\"RunTimeTicks\":10}],\"TotalRecordCount\":3}");
        else snprintf(out, cap, "{\"Items\":[],\"TotalRecordCount\":3}");
    } else if (strstr(url, "jelly.test:8096/Items/") && strstr(url, "/Images/Primary?") && strstr(url, "api_key=tok456")) {
        st = strstr(url, "/Items/aa/") ? 200 : 404;
        if (st == 200) snprintf(out, cap, "JPEGALBUM");
    } else if (!strcmp(url, "http://jelly.test:8096/QuickConnect/Initiate") && body) {
        st = 200;
        snprintf(out, cap, "{\"Authenticated\":false,\"Secret\":\"5ec7e7\",\"Code\":\"123456\",\"DeviceId\":\"d\"}");
    } else if (!strcmp(url, "http://jelly.test:8096/QuickConnect/Connect?secret=5ec7e7")) {
        st = 200;
        snprintf(out, cap, "{\"Authenticated\":%s,\"Secret\":\"5ec7e7\"}", g_polls++ ? "true" : "false");
    } else if (!strcmp(url, "http://jelly.test:8096/Users/AuthenticateWithQuickConnect")) {
        st = body && !strcmp(body, "{\"Secret\":\"5ec7e7\"}") ? 200 : 400;
        if (st == 200) snprintf(out, cap, "%s", SIGNED_IN);
    } else if (!strncmp(url, "http://off.test:8096/QuickConnect/", 34)) {
        st = 401;
    } else if (!strcmp(url, "http://dl.test/ctl") && body) {
        if (strstr(body, "<ObjectID>0</ObjectID>")) st = browse_answer(DIDL_ROOT, 2, out, cap);
        else if (strstr(body, "<ObjectID>1$2</ObjectID>")) st = browse_answer(DIDL_ROCK, 3, out, cap);
    } else if (!strcmp(url, "http://dl.test/art?a=1&b=2")) {
        st = 200;
        snprintf(out, cap, "DLNAART");
    }
    if (len) *len = strlen(out);
    return st;
}
static const char DESC[] =
    "<?xml version=\"1.0\"?><root xmlns=\"urn:schemas-upnp-org:device-1-0\"><URLBase>http://dl.test:8200/base/</URLBase>"
    "<device><deviceType>urn:schemas-upnp-org:device:MediaServer:1</deviceType><friendlyName> Media &amp; More </friendlyName>"
    "<serviceList><service><serviceType>urn:schemas-upnp-org:service:ConnectionManager:1</serviceType><controlURL>/cm</controlURL></service>"
    "<service><serviceType>urn:schemas-upnp-org:service:ContentDirectory:1</serviceType><controlURL>cd/control</controlURL></service>"
    "</serviceList></device></root>";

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
    if (argc > 2 && (!strcmp(argv[1], "desc") || !strcmp(argv[1], "browse"))) {   /* a saved answer of a real server */
        static char xml[1 << 21], didl[1 << 21];
        char a[300], b[600];
        FILE *in = fopen(argv[2], "rb");
        size_t n = in ? fread(xml, 1, sizeof xml - 1, in) : 0;
        struct dlna_obj o;
        if (in) fclose(in);
        xml[n] = 0;
        if (argv[1][0] == 'd') { int r = dlna_desc(xml, argc > 3 ? argv[3] : "http://server.test/", a, sizeof a, b, sizeof b); printf("%d [%s] [%s]\n", r, a, b); return 0; }
        dlna_tag(xml, xml + n, "Result", didl, sizeof didl);
        for (const char *p = didl; dlna_next(&p, &o);)
            printf("%s id=[%s] title=[%s] artist=[%s] album=[%s] secs=%d art=%d res=[%.60s]\n", o.item ? "item" : "container", o.id, o.title, o.artist, o.album, o.secs, !!o.art[0], o.res);
        return 0;
    }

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

    /* entries of a media server: name, folder and length travel with the address */
    char *e = netfs_entry("A\tB", "T\nU", "F\x1fG", 61, "http://x.test/a.mp3");
    assert(e && !strcmp(e, "A B - T U\x1f" "F G\x1f" "61=http://x.test/a.mp3"));
    free(e);
    assert(!netfs_entry("", "T", "", 0, "ftp://x.test/a.mp3") && !netfs_entry("", "T", "", 0, "http://x.test/a b.mp3"));

    /* Jellyfin: sign-in, scan in pages, pictures per album, the token never shown */
    char name[200], ctl[300];
    netfs_http_req = fake_req;
    assert(jf_login("jelly.test:8096/", "Ann", "wrong", out, sizeof out) < 0 && strstr(out, "did not accept"));
    assert(strstr(g_last_auth, "MediaBrowser Client=\"Free Radio FM\"") && strstr(g_last_auth, "Device=\"PS5\"") && !strstr(g_last_auth, "Token="));
    assert(jf_login("jelly.test:8096/", "Ann \"A\"", "pa\\ss", out, sizeof out) > 0 && strstr(out, "\"files\":3"));
    assert(strstr(g_last_auth, "Token=\"tok456\""));
    assert(netfs_sources(out, sizeof out) > 0 && strstr(out, "\"url\":\"jellyfin+http://jelly.test:8096\"") && strstr(out, "\"user\":\"Ann\"") &&
           !strstr(out, "tok456") && !strstr(out, "abc123"));
    f = fopen(path, "r");
    assert(f && fgets(line, sizeof line, f) &&
           !strcmp(line, "Ann Artist - Caf\xc3\xa9\x1f" "Disc/One\x1f" "215=http://jelly.test:8096/Audio/1111/stream.mp3?api_key=tok456&audioCodec=mp3&audioBitRate=320000\n"));
    assert(fgets(line, sizeof line, f) && strstr(line, "Solo - Two\x1f" "Disc/One\x1f" "0=http://jelly.test:8096/Audio/2222/") == line);
    assert(fgets(line, sizeof line, f) && strstr(line, "Lone\x1f\x1f" "0=http") == line && !fgets(line, sizeof line, f));
    fclose(f);
    assert(file_is(dir, "Ann Artist - Caf\xc3\xa9.jpg", "JPEGALBUM", 9) && file_is(dir, "Solo - Two.jpg", "JPEGALBUM", 9) && !file_is(dir, "Lone.jpg", "JPEGALBUM", 9));
    snprintf(path, sizeof path, "%s/network.txt", dir);
    f = fopen(path, "r");
    assert(f && fgets(line, sizeof line, f) && !strcmp(line, "jellyfin+http://jelly.test:8096\tAnn\tabc123:tok456\n"));   /* no password */
    fclose(f);
    netfs_init(dir);                                                          /* the long sign-in comes back whole */
    assert(netfs_scan(out, sizeof out) > 0 && strstr(out, "\"files\":3") && strstr(out, "\"errors\":[]"));
    assert(netfs_del(0, out, sizeof out) > 0);

    /* Quick Connect: a code, waiting, then the same as a sign-in */
    assert(jf_qc_start("http://off.test:8096", out, sizeof out) < 0 && strstr(out, "Quick Connect is turned off"));
    assert(jf_qc_start("http://jelly.test:8096", out, sizeof out) > 0 && !strcmp(out, "{\"code\":\"123456\",\"secret\":\"5ec7e7\"}"));
    assert(jf_qc_poll("http://jelly.test:8096", "5ec7e7", out, sizeof out) > 0 && !strcmp(out, "{\"done\":false}"));
    assert(jf_qc_poll("http://jelly.test:8096", "../x", out, sizeof out) < 0);
    int r = jf_qc_poll("http://jelly.test:8096", "5ec7e7", out, sizeof out);
    assert(r > 0 && (size_t)r == strlen(out) && !strcmp(out, "{\"done\":true,\"errors\":[],\"files\":3}"));
    assert(netfs_del(0, out, sizeof out) > 0);

    /* DLNA: the description, a folder's view, a scan of a folder and its subfolders */
    char un[64];
    dlna_unescape("a&amp;b&lt;&#233;&#x41;&bogus;&", 31, un, sizeof un);
    assert(!strcmp(un, "a&b<\xc3\xa9" "A&bogus;&"));
    assert(!dlna_desc(DESC, "http://dl.test:8200/desc.xml", name, sizeof name, ctl, sizeof ctl));
    assert(!strcmp(name, "Media & More") && !strcmp(ctl, "http://dl.test:8200/base/cd/control"));
    assert(dlna_desc("<root><friendlyName>x</friendlyName></root>", "http://a.test/", name, sizeof name, ctl, sizeof ctl));
    assert(dlna_dirs("http://dl.test/ctl", "", out, sizeof out) > 0 && !strcmp(out, "{\"dirs\":[{\"id\":\"1$2\",\"title\":\"Rock & Roll\"}],\"files\":0}"));
    assert(dlna_dirs("http://dl.test/ctl", "1$2", out, sizeof out) > 0 && strstr(out, "\"dirs\":[],\"files\":3"));
    assert(dlna_dirs("http://dl.test/ctl", "nothing", out, sizeof out) < 0 && strstr(out, "did not list"));
    assert(netfs_add("dlna+http://dl.test/ctl#0", "", "", out, sizeof out) > 0 && strstr(out, "\"files\":2"));
    snprintf(path, sizeof path, "%s/network.list", dir);
    f = fopen(path, "r");
    assert(f && fgets(line, sizeof line, f) && !strcmp(line, "Band - Fish & Chips\x1f" "Album \xc3\xa9\x1f" "205=http://dl.test/t1.mp3?x=1&y=2\n"));
    assert(fgets(line, sizeof line, f) && !strcmp(line, "Writer - No Artist\x1f" "Rock & Roll\x1f" "0=http://dl.test/T2.MP3\n") && !fgets(line, sizeof line, f));
    fclose(f);
    assert(file_is(dir, "Band - Fish & Chips.jpg", "DLNAART", 7));
    assert(netfs_add("dlna+http://dl.test/ctl#1%242", "", "", out, sizeof out) > 0 && strstr(out, "\"files\":2"));   /* the subfolder again: nothing twice */
    puts("ok");
    return 0;
}

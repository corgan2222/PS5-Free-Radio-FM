// dlna: music from UPnP / DLNA media servers, see dlna.h.
#include <arpa/inet.h>
#include <netinet/in.h>
#include <poll.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>
#include <sys/socket.h>
#include <sys/time.h>
#include <unistd.h>

#include "dlna.h"
#include "netfs.h"
#include "radio_version.h"

#define DL_BUF (2u * 1024 * 1024)        /* a Browse answer of 200 children */
#define DL_PAGE 200
#define DL_DEPTH 6                       /* folders below the one that was added */
#define DL_KIDS 300                      /* subfolders of one folder that a scan visits */
#define DL_ART (4u * 1024 * 1024)
#define DL_DESC 262144                   /* a device description */

// ---------------- XML, just enough of it ----------------
/* `s` in [p, end): the first place, NULL when it is not there. */
static const char *find_str(const char *p, const char *end, const char *s) {
    size_t l = strlen(s);
    for (; p && p + l <= end; p++) {
        if (!(p = memchr(p, s[0], (size_t)(end - p))) || p + l > end) return NULL;
        if (!memcmp(p, s, l)) return p;
    }
    return NULL;
}
/* The start tag of element `name` ("<name>", "<name attr=..>", "<name/>") in [p, end). */
static const char *find_tag(const char *p, const char *end, const char *name) {
    size_t l = strlen(name);
    for (; p && p < end && (p = memchr(p, '<', (size_t)(end - p))); p++)
        if ((size_t)(end - p) > l + 1 && !strncmp(p + 1, name, l) && p[1 + l] && strchr(" \t\r\n/>", p[1 + l])) return p;
    return NULL;
}
static size_t utf8(unsigned long c, char *out) {
    if (c < 0x80) { out[0] = (char)c; return 1; }
    if (c < 0x800) { out[0] = (char)(0xC0 | c >> 6); out[1] = (char)(0x80 | (c & 63)); return 2; }
    if (c < 0x10000) { out[0] = (char)(0xE0 | c >> 12); out[1] = (char)(0x80 | (c >> 6 & 63)); out[2] = (char)(0x80 | (c & 63)); return 3; }
    out[0] = (char)(0xF0 | c >> 18); out[1] = (char)(0x80 | (c >> 12 & 63)); out[2] = (char)(0x80 | (c >> 6 & 63)); out[3] = (char)(0x80 | (c & 63));
    return 4;
}
size_t dlna_unescape(const char *in, size_t len, char *out, size_t cap) {
    static const struct { const char *name; char c; } ent[] = { { "lt;", '<' }, { "gt;", '>' }, { "amp;", '&' }, { "quot;", '"' }, { "apos;", '\'' } };
    size_t o = 0, i = 0;
    if (!cap) return 0;
    while (i < len && o + 4 < cap) {
        if (in[i] == '&') {
            const char *semi = memchr(in + i, ';', len - i < 12 ? len - i : 12);
            unsigned long c = 0;
            for (size_t k = 0; semi && !c && k < sizeof ent / sizeof ent[0]; k++)
                if ((size_t)(semi - in - i) == strlen(ent[k].name) && !strncmp(in + i + 1, ent[k].name, strlen(ent[k].name))) c = (unsigned char)ent[k].c;
            if (semi && !c && in[i + 1] == '#')
                c = in[i + 2] == 'x' || in[i + 2] == 'X' ? strtoul(in + i + 3, NULL, 16) : strtoul(in + i + 2, NULL, 10);
            if (c && c <= 0x10FFFF) { o += utf8(c, out + o); i = (size_t)(semi - in) + 1; continue; }
        }
        out[o++] = in[i++];
    }
    out[o] = 0;
    return o;
}
/* Without blanks and line breaks at both ends. */
static void trim(char *s) {
    size_t a = strspn(s, " \t\r\n"), l = strlen(s);
    while (l > a && strchr(" \t\r\n", s[l - 1])) l--;
    memmove(s, s + a, l - a);
    s[l - a] = 0;
}
const char *dlna_tag(const char *p, const char *end, const char *name, char *out, size_t cap) {
    char close[80];
    const char *s = find_tag(p, end, name), *gt;
    if (cap) out[0] = 0;
    if (!s || !(gt = memchr(s, '>', (size_t)(end - s))) || snprintf(close, sizeof close, "</%s>", name) >= (int)sizeof close) return NULL;
    if (gt[-1] == '/') return gt + 1;                        /* <name/>: empty */
    const char *c = find_str(gt + 1, end, close);
    if (!c) return NULL;
    dlna_unescape(gt + 1, (size_t)(c - gt - 1), out, cap);
    trim(out);
    return c + strlen(close);
}
/* Attribute `name` of the start tag [s, gt), unescaped into out ("" when it has none). */
static void attr(const char *s, const char *gt, const char *name, char *out, size_t cap) {
    size_t l = strlen(name);
    out[0] = 0;
    for (const char *p = s; p + l + 3 < gt; p++) {
        if (!strchr(" \t\r\n", p[0]) || strncmp(p + 1, name, l) || p[1 + l] != '=' || (p[2 + l] != '"' && p[2 + l] != '\'')) continue;
        const char *v = p + 3 + l, *q = memchr(v, p[2 + l], (size_t)(gt - v));
        if (q) dlna_unescape(v, (size_t)(q - v), out, cap);
        return;
    }
}
/* `rel` against the address `base` into out. */
static void resolve(const char *base, const char *rel, char *out, size_t cap) {
    const char *h = strstr(base, "://"), *path = h ? strchr(h + 3, '/') : NULL;
    if (!strncmp(rel, "http://", 7) || !strncmp(rel, "https://", 8)) snprintf(out, cap, "%s", rel);
    else if (!h) out[0] = 0;
    else if (rel[0] == '/') snprintf(out, cap, "%.*s%s", path ? (int)(path - base) : (int)strlen(base), base, rel);
    else if (path) snprintf(out, cap, "%.*s%s", (int)(strrchr(path, '/') - base + 1), base, rel);
    else snprintf(out, cap, "%s/%s", base, rel);
}
int dlna_desc(const char *xml, const char *url, char *name, size_t ncap, char *control, size_t ccap) {
    const char *end = xml + strlen(xml);
    char base[600], rel[600], type[200];
    control[0] = 0;
    dlna_tag(xml, end, "friendlyName", name, ncap);
    if (!dlna_tag(xml, end, "URLBase", base, sizeof base) || !base[0]) snprintf(base, sizeof base, "%s", url);
    for (const char *s = xml, *e; (s = find_tag(s, end, "service")) && (e = find_str(s, end, "</service>")); s = e) {
        dlna_tag(s, e, "serviceType", type, sizeof type);
        if (strstr(type, ":service:ContentDirectory:") && dlna_tag(s, e, "controlURL", rel, sizeof rel) && rel[0]) {
            resolve(base, rel, control, ccap);
            break;
        }
    }
    return name[0] && control[0] ? 0 : -1;
}
int dlna_next(const char **p, struct dlna_obj *o) {
    const char *end = *p + strlen(*p), *c = find_tag(*p, end, "container"), *i = find_tag(*p, end, "item");
    const char *s = c && (!i || c < i) ? c : i, *gt;
    if (!s || !(gt = memchr(s, '>', (size_t)(end - s)))) return 0;
    memset(o, 0, sizeof *o);
    o->item = s == i;
    const char *close = find_str(gt, end, o->item ? "</item>" : "</container>"), *stop = close ? close : end;
    attr(s, gt, "id", o->id, sizeof o->id);
    dlna_tag(gt, stop, "dc:title", o->title, sizeof o->title);
    if (o->item) {
        dlna_tag(gt, stop, "upnp:album", o->album, sizeof o->album);
        dlna_tag(gt, stop, "upnp:genre", o->genre, sizeof o->genre);
        if (!dlna_tag(gt, stop, "upnp:artist", o->artist, sizeof o->artist) || !o->artist[0]) dlna_tag(gt, stop, "dc:creator", o->artist, sizeof o->artist);
        dlna_tag(gt, stop, "upnp:albumArtURI", o->art, sizeof o->art);
        for (const char *r = gt, *rg; (r = find_tag(r, stop, "res")) && (rg = memchr(r, '>', (size_t)(stop - r)));) {
            char info[300], dur[40];
            int h = 0, m = 0, sec = 0;
            attr(r, rg, "protocolInfo", info, sizeof info);
            attr(r, rg, "duration", dur, sizeof dur);
            const char *after = dlna_tag(r, stop, "res", o->res, sizeof o->res);
            size_t al = strcspn(o->res, "?");
            if ((!strncmp(o->res, "http://", 7) || !strncmp(o->res, "https://", 8)) &&
                (strstr(info, "audio/mpeg") || (al > 4 && !strncasecmp(o->res + al - 4, ".mp3", 4)))) {
                if (sscanf(dur, "%d:%d:%d", &h, &m, &sec) == 3 && h >= 0 && m >= 0 && sec >= 0) o->secs = h * 3600 + m * 60 + sec;
                break;
            }
            o->res[0] = 0;
            if (!after) break;
            r = after;
        }
    }
    *p = close ? close + 1 : end;
    return 1;
}

// ---------------- the server ----------------
/* One page of the children of `id`: the DIDL-Lite text into didl. Returns how many came, -1 on failure (with the
   reason in err when err is given); *total gets how many there are. */
static int browse(const char *control, const char *id, int start, char *buf, char *didl, int *total, char *err, size_t ecap) {
    static const char *const hdr[] = { "Content-Type: text/xml; charset=\"utf-8\"",
                                       "SOAPACTION: \"urn:schemas-upnp-org:service:ContentDirectory:1#Browse\"", NULL };
    char body[2400], eid[1200], num[32];
    size_t o = 0, len = 0;
    for (const char *c = id; *c && o + 7 < sizeof eid; c++) {   /* the id, XML-escaped */
        const char *rep = *c == '&' ? "&amp;" : *c == '<' ? "&lt;" : *c == '>' ? "&gt;" : *c == '"' ? "&quot;" : NULL;
        if (rep) { memcpy(eid + o, rep, strlen(rep)); o += strlen(rep); } else eid[o++] = *c;
    }
    eid[o] = 0;
    snprintf(body, sizeof body,
             "<?xml version=\"1.0\" encoding=\"utf-8\"?><s:Envelope xmlns:s=\"http://schemas.xmlsoap.org/soap/envelope/\" "
             "s:encodingStyle=\"http://schemas.xmlsoap.org/soap/encoding/\"><s:Body><u:Browse xmlns:u=\"urn:schemas-upnp-org:service:ContentDirectory:1\">"
             "<ObjectID>%s</ObjectID><BrowseFlag>BrowseDirectChildren</BrowseFlag><Filter>*</Filter><StartingIndex>%d</StartingIndex>"
             "<RequestedCount>%d</RequestedCount><SortCriteria></SortCriteria></u:Browse></s:Body></s:Envelope>", eid, start, DL_PAGE);
    long st = netfs_http_req ? netfs_http_req(control, hdr, body, buf, DL_BUF, &len) : -1;
    if (st != 200 || !dlna_tag(buf, buf + len, "Result", didl, DL_BUF)) {
        if (err && st < 0) snprintf(err, ecap, "The media server %s cannot be reached from the " RADIO_HOME, control);
        else if (err) snprintf(err, ecap, "The media server %s did not list this folder (HTTP %ld)", control, st);
        return -1;
    }
    dlna_tag(buf, buf + len, "TotalMatches", num, sizeof num);
    *total = atoi(num);
    dlna_tag(buf, buf + len, "NumberReturned", num, sizeof num);
    return atoi(num);
}

int dlna_dirs(const char *control, const char *id, char *out, size_t cap) {
    char err[400] = "";
    int files = 0, nd = 0;
    if (strncmp(control, "http://", 7) && strncmp(control, "https://", 8)) return netfs_fail(out, cap, "This is not the address of a media server");
    char *buf = malloc(DL_BUF), *didl = malloc(DL_BUF);
    size_t o = (size_t)snprintf(out, cap, "{\"dirs\":[");
    for (int start = 0, total = 1, k; buf && didl && start < total && start < 5000; start += k) {
        struct dlna_obj ob;
        if ((k = browse(control, id[0] ? id : "0", start, buf, didl, &total, err, sizeof err)) <= 0) break;
        for (const char *p = didl; dlna_next(&p, &ob);) {
            if (ob.item) { files += ob.res[0] != 0; continue; }
            if (!ob.id[0] || o + 1200 >= cap) continue;
            o += (size_t)snprintf(out + o, cap - o, "%s{\"id\":", nd++ ? "," : "");
            o = netfs_jstr(out, o, cap, ob.id);
            o += (size_t)snprintf(out + o, cap - o, ",\"title\":");
            o = netfs_jstr(out, o, cap, ob.title[0] ? ob.title : ob.id);
            out[o++] = '}';
        }
    }
    if (!buf || !didl) snprintf(err, sizeof err, "Out of memory");
    free(buf);
    free(didl);
    if (err[0]) return netfs_fail(out, cap, err);
    o += (size_t)snprintf(out + o, cap - o, "],\"files\":%d}", files);
    return (int)o;
}

struct walk { const char *control; char *buf, *didl, *pic; size_t plen; char last[512]; char **files; int *n, max, first; };
struct kid { char id[256], title[256]; };

/* The files of `id`, then those of its folders. */
static void walk(struct walk *w, const char *id, const char *title, int depth, char *err, size_t ecap) {
    struct kid *kids = NULL;
    int nk = 0;
    for (int start = 0, total = 1, k, had = -1; start < total && *w->n < w->max; start += k) {
        struct dlna_obj o;
        if (*w->n + nk == had) break;                    /* the last page added nothing: a server that lies about its total */
        had = *w->n + nk;
        if ((k = browse(w->control, id, start, w->buf, w->didl, &total, err, ecap)) <= 0) break;
        for (const char *p = w->didl; dlna_next(&p, &o);) {
            if (!o.item) {
                if (depth < DL_DEPTH && o.id[0] && nk < DL_KIDS && (kids || (kids = malloc(DL_KIDS * sizeof *kids)))) {
                    snprintf(kids[nk].id, sizeof kids[nk].id, "%s", o.id);
                    snprintf(kids[nk].title, sizeof kids[nk].title, "%s", o.title);
                    nk++;
                }
                continue;
            }
            if (!o.res[0] || *w->n >= w->max) continue;
            size_t rl = strlen(o.res);
            int dup = 0;                                     /* one file in several views (albums, artists, genres): once */
            for (int j = w->first; j < *w->n && !dup; j++) {
                size_t l = strlen(w->files[j]);
                dup = l > rl && w->files[j][l - rl - 1] == '=' && !strcmp(w->files[j] + l - rl, o.res);
            }
            char *e = dup ? NULL : netfs_entry(o.artist, o.title[0] ? o.title : "Untitled", o.album[0] ? o.album : title, o.secs, o.album, o.genre, o.res);
            if (!e) continue;
            w->files[(*w->n)++] = e;
            if (strncmp(o.art, "http://", 7) && strncmp(o.art, "https://", 8)) continue;
            if (!netfs_art_missing(e)) continue;
            if (strcmp(o.art, w->last)) {                    /* the tracks of an album share their picture: fetched once */
                snprintf(w->last, sizeof w->last, "%s", o.art);
                if (netfs_http_req(o.art, NULL, NULL, w->pic, DL_ART, &w->plen) != 200) w->plen = 0;
            }
            if (w->plen) netfs_art_write(e, (const uint8_t *)w->pic, w->plen);
        }
    }
    for (int i = 0; i < nk && *w->n < w->max; i++) walk(w, kids[i].id, kids[i].title, depth + 1, NULL, 0);   /* a subfolder that fails is skipped quietly */
    free(kids);
}

void dlna_scan(const char *src, char **files, int *n, int max, char *err, size_t ecap) {
    char control[600], id[256];
    const char *hash = strrchr(src, '#');
    size_t o = 0;
    if (!hash || (size_t)(hash - src) >= sizeof control || !netfs_http_req) { snprintf(err, ecap, "%s is not a DLNA folder", src); return; }
    snprintf(control, sizeof control, "%.*s", (int)(hash - src), src);
    for (const char *r = hash + 1; *r && o + 1 < sizeof id; ) {   /* the object id was URL-encoded */
        unsigned v;
        if (r[0] == '%' && r[1] && r[2] && sscanf(r + 1, "%2x", &v) == 1) { id[o++] = (char)v; r += 3; }
        else id[o++] = *r++;
    }
    id[o] = 0;
    struct walk w = { control, malloc(DL_BUF), malloc(DL_BUF), malloc(DL_ART), 0, "", files, n, max, *n };
    if (w.buf && w.didl && w.pic) walk(&w, id[0] ? id : "0", "", 0, err, ecap);
    free(w.buf);
    free(w.didl);
    free(w.pic);
}

// ---------------- finding servers: SSDP ----------------
static long now_ms(void) { struct timeval tv; gettimeofday(&tv, NULL); return (long)tv.tv_sec * 1000 + tv.tv_usec / 1000; }

int dlna_find(char *out, size_t cap) {
    static const char ask[] = "M-SEARCH * HTTP/1.1\r\nHOST: 239.255.255.250:1900\r\nMAN: \"ssdp:discover\"\r\nMX: 2\r\n"
                              "ST: urn:schemas-upnp-org:device:MediaServer:1\r\n\r\n";
    char loc[16][400], ctl[16][600], buf[2048], name[200];
    int s = socket(AF_INET, SOCK_DGRAM, 0), nl = 0, nc = 0;
    unsigned char ttl = 2;
    struct sockaddr_in a, me;
    socklen_t ml = sizeof me;
    if (s < 0) return netfs_fail(out, cap, "The " RADIO_HOME " could not open a network socket");
    memset(&a, 0, sizeof a);
    a.sin_family = AF_INET;
    a.sin_port = htons(53);
    a.sin_addr.s_addr = htonl(0x08080808);
    int u = socket(AF_INET, SOCK_DGRAM, 0);                  /* the own address, for the interface the question leaves by */
    if (u >= 0 && !connect(u, (struct sockaddr *)&a, sizeof a) && !getsockname(u, (struct sockaddr *)&me, &ml))
        setsockopt(s, IPPROTO_IP, IP_MULTICAST_IF, &me.sin_addr, sizeof me.sin_addr);
    if (u >= 0) close(u);
    setsockopt(s, IPPROTO_IP, IP_MULTICAST_TTL, &ttl, sizeof ttl);
    a.sin_port = htons(1900);
    a.sin_addr.s_addr = inet_addr("239.255.255.250");
    for (int i = 0; i < 2; i++) sendto(s, ask, sizeof ask - 1, 0, (struct sockaddr *)&a, sizeof a);   /* UDP may lose one */
    for (long end = now_ms() + 2500, left; (left = end - now_ms()) > 0;) {
        struct pollfd p = { s, POLLIN, 0 };
        if (poll(&p, 1, (int)left) <= 0) break;
        long k = recv(s, buf, sizeof buf - 1, 0);
        if (k <= 0) continue;
        buf[k] = 0;
        for (char *l = buf, *next; l && *l; l = next) {
            if ((next = strstr(l, "\r\n"))) { *next = 0; next += 2; }
            if (strncasecmp(l, "LOCATION:", 9)) continue;
            l += 9 + strspn(l + 9, " \t");
            int dup = strncmp(l, "http://", 7) || strlen(l) >= sizeof loc[0];
            for (int i = 0; i < nl && !dup; i++) dup = !strcmp(loc[i], l);
            if (!dup && nl < 16) snprintf(loc[nl++], sizeof loc[0], "%s", l);
        }
    }
    close(s);
    char *desc = malloc(DL_DESC);
    size_t o = 0;
    out[o++] = '[';
    for (int i = 0; desc && i < nl; i++) {
        if (!netfs_http_get || netfs_http_get(loc[i], desc, DL_DESC) != 200) continue;
        desc[DL_DESC - 1] = 0;
        if (dlna_desc(desc, loc[i], name, sizeof name, ctl[nc], sizeof ctl[0])) continue;
        int dup = 0;
        for (int j = 0; j < nc && !dup; j++) dup = !strcmp(ctl[j], ctl[nc]);
        if (dup || o + 1500 >= cap) continue;
        o += (size_t)snprintf(out + o, cap - o, "%s{\"name\":", nc ? "," : "");
        o = netfs_jstr(out, o, cap, name);
        o += (size_t)snprintf(out + o, cap - o, ",\"control\":");
        o = netfs_jstr(out, o, cap, ctl[nc++]);
        out[o++] = '}';
    }
    free(desc);
    out[o++] = ']';
    out[o] = 0;
    return (int)o;
}

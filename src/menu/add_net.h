// The pages that add content (add_view.h): their keys, and their requests to the player. They go to the player's own
// web page interface (src/player/web.c) at 127.0.0.1, one after the other in a thread: a search in the network takes
// seconds, and the menu must stay quick. The answers are taken up by add_step in the menu's own thread. What somebody
// typed as a password is neither logged nor kept: it is wiped when the pages are left.
#pragma once
#include <poll.h>
#include <pthread.h>
#include <strings.h>

enum { AJ_ROWS, AJ_SHARES, AJ_SDIR, AJ_DDIR, AJ_LINK, AJ_UNLINK, AJ_STATION, AJ_SCAN, AJ_SOURCES, AJ_PROGRESS, AJ_QC, AJ_QCPOLL };
struct add_job { int what, turn, counts; const char *path, *then; char *body; };   /* then: a second request once the first was taken */
static struct { struct add_job q[4]; int n, turn; struct add_job now; volatile int state; int status; char *out; } g_net;   /* state: 0 idle, 1 runs, 2 answered */
enum { ADD_REPLY = 256 << 10 };

static void add_wipe(char *s) { for (volatile char *p = s; s && *p; p++) *p = 0; }
#define ADD_CLEAR(a) do { for (volatile char *p_ = (a); p_ < (a) + sizeof (a); p_++) *p_ = 0; } while (0)   /* also what a shorter text left behind its end */
/* POST to the player. Returns the HTTP status, 0 without an answer; the body lands in out. */
static int add_http(const char *path, const char *body, char *out, size_t cap) {
    struct sockaddr_in a;
    char h[256];
    size_t n = 0, len = strlen(body), at = 0;
    int s = socket(AF_INET, SOCK_STREAM, 0), status = 0;
    out[0] = 0;
    if (s < 0) return 0;
    memset(&a, 0, sizeof a);
    a.sin_family = AF_INET; a.sin_port = htons(RADIO_WEB_PORT); a.sin_addr.s_addr = htonl(0x7F000001u);
    int k = snprintf(h, sizeof h, "POST %s HTTP/1.1\r\nHost: 127.0.0.1\r\nX-Free-Radio: 1\r\nContent-Length: %zu\r\nConnection: close\r\n\r\n", path, len);
    if (connect(s, (struct sockaddr *)&a, sizeof a) || send(s, h, (size_t)k, 0) != k) { close(s); return 0; }
    while (at < len) { long w = (long)send(s, body + at, len - at, 0); if (w <= 0) break; at += (size_t)w; }
    for (int wait = 0; at == len && wait < 90 && n + 1 < cap;) {   /* a search of the whole network may take a minute */
        struct pollfd p = { s, POLLIN, 0 };
#ifdef _WIN32
        if (pc_off) break;
#endif
        int r = poll(&p, 1, 1000);
        if (r < 0) break;
        if (!r) { wait++; continue; }
        long g = (long)recv(s, out + n, cap - 1 - n, 0);
        if (g <= 0) break;
        n += (size_t)g;
    }
    close(s);
    out[n] = 0;
    char *b = strstr(out, "\r\n\r\n");
    if (!b || sscanf(out, "HTTP/1.%*d %d", &status) != 1) { out[0] = 0; return 0; }
    memmove(out, b + 4, strlen(b + 4) + 1);
    return status;
}
static void *add_thread(void *arg) {
    (void)arg;
    g_net.status = add_http(g_net.now.path, g_net.now.body, g_net.out, ADD_REPLY);
    if (g_net.status == 200 && g_net.now.then) { char r[1024]; add_http(g_net.now.then, "", r, sizeof r); }
    __atomic_store_n(&g_net.state, 2, __ATOMIC_RELEASE);
    return NULL;
}
static void add_say(int bad, const char *s) { snprintf(g_add.msg, sizeof g_add.msg, "%s", s); utf8_cut(g_add.msg); g_add.bad = bad; }
/* Takes body (allocated, or NULL when there was no room for it). counts: it is sent even when its page was left meanwhile. */
static int add_ask(int what, const char *path, char *body, const char *then, int counts) {
    int k = 0;
    for (int i = 0; i < g_net.n; i++) {                      /* what a page asked that was left since */
        if (g_net.q[i].counts || g_net.q[i].turn == g_net.turn) g_net.q[k++] = g_net.q[i];
        else { add_wipe(g_net.q[i].body); free(g_net.q[i].body); }
    }
    g_net.n = k;
    if (!body || g_net.n >= 4) { add_wipe(body); free(body); add_say(1, AT(A_SILENT)); return 0; }
    g_net.q[g_net.n++] = (struct add_job){ what, g_net.turn, counts, path, then, body };
    if (what != AJ_PROGRESS) g_add.busy = 1;
    return 1;
}
static char *add_text(const char *fmt, ...) {
    va_list a, b;
    va_start(a, fmt); va_copy(b, a);
    int n = vsnprintf(NULL, 0, fmt, a);
    char *s = n < 0 ? NULL : malloc((size_t)n + 1);
    if (s) vsnprintf(s, (size_t)n + 1, fmt, b);
    va_end(a); va_end(b);
    return s;
}

/* A JSON string decoded where it stands: *p at its first quote, afterwards behind its last. */
static char *add_str(char **p) {
    char *s = ++*p, *o = s, *i = s;
    while (*i && *i != '"') {
        if (*i != '\\' || !i[1]) { *o++ = *i++; continue; }
        i++;
        unsigned u = 0, lo = 0;
        if (*i == 'u' && sscanf(i + 1, "%4x", &u) == 1 && strspn(i + 1, "0123456789abcdefABCDEF") >= 4) {
            i += 5;
            if (u >= 0xD800 && u < 0xDC00 && i[0] == '\\' && i[1] == 'u' && sscanf(i + 2, "%4x", &lo) == 1 && lo >= 0xDC00 && lo < 0xE000) { u = 0x10000 + ((u - 0xD800) << 10) + (lo - 0xDC00); i += 6; }
            if (u < 32) *o++ = ' ';
            else if (u < 0x80) *o++ = (char)u;
            else if (u < 0x800) { *o++ = (char)(0xC0 | u >> 6); *o++ = (char)(0x80 | (u & 63)); }
            else if (u < 0x10000) { *o++ = (char)(0xE0 | u >> 12); *o++ = (char)(0x80 | (u >> 6 & 63)); *o++ = (char)(0x80 | (u & 63)); }
            else { *o++ = (char)(0xF0 | u >> 18); *o++ = (char)(0x80 | (u >> 12 & 63)); *o++ = (char)(0x80 | (u >> 6 & 63)); *o++ = (char)(0x80 | (u & 63)); }
        } else { *o++ = *i == 'n' || *i == 't' || *i == 'r' ? ' ' : *i; i++; }
    }
    *p = *i ? i + 1 : i;
    *o = 0;
    return s;
}
/* The string of `key` in s, "" without one. */
static void add_value(const char *s, const char *key, char *out, size_t cap) {
    char k[40];
    snprintf(k, sizeof k, "\"%s\":\"", key);
    const char *v = strstr(s, k);
    out[0] = 0;
    if (!v) return;
    char *copy = strdup(v + strlen(k) - 1), *p = copy;
    if (copy) { snprintf(out, cap, "%s", add_str(&p)); utf8_cut(out); add_wipe(copy); free(copy); }
}
static int add_number(const char *s, const char *key) { const char *v = strstr(s, key); return v ? atoi(v + strlen(key)) : 0; }
/* The rows in a list of strings, or of objects with a name and an id. */
static int add_parse(char *s, const char *kname, const char *kid) {
    char *key = NULL, *name = NULL, *id = NULL;
    int n = 0;
    for (char *p = s; *p && n < ADD_ROWS;) {
        if (*p == '"') {
            char *v = add_str(&p);
            if (*p == ':') { key = v; p++; continue; }
            if (!key) { g_add.row[n].name = v; g_add.row[n++].id = v; }
            else if (!strcmp(key, kname)) name = v;
            else if (!strcmp(key, kid)) id = v;
            key = NULL;
            continue;
        }
        if (*p == '[') key = NULL;
        if (*p == '}') {
            if (id) { g_add.row[n].name = name && name[0] ? name : id; g_add.row[n++].id = id; }
            name = id = key = NULL;
        }
        p++;
    }
    return n;
}
static int add_by_name(const void *a, const void *b) { return strcasecmp(*(char *const *)a, *(char *const *)b); }   /* name comes first in a row */
static void add_rows(char *buf, int page, const char *kname, const char *kid) {
    free(g_add.buf);
    g_add.buf = buf;
    g_add.nrow = buf ? add_parse(buf, kname, kid) : 0;
    g_add.rows_of = page;
    if (page == AP_SHARE || page == AP_SDIR) qsort(g_add.row, (size_t)g_add.nrow, sizeof *g_add.row, add_by_name);
}

/* A file of the player's as it stands, "" without one. */
static char *add_file(const char *name) {
    char p[300], *s = calloc(1, (64 << 10) + 1);
    snprintf(p, sizeof p, RADIO_DATA "/%s", name);
    FILE *f = fopen(p, "rb");
    if (f && s) s[fread(s, 1, 64 << 10, f)] = 0;
    if (f) fclose(f);
    return s;
}
static int add_is_sc(const char *l) {
    const char *h = strstr(l, "://");
    if (!h) return 0;
    h += 3;
    h += !strncasecmp(h, "www.", 4) ? 4 : !strncasecmp(h, "m.", 2) ? 2 : 0;
    return !strncasecmp(h, "soundcloud.com/", 15) && h[15];
}
static void add_links(void) {                               /* the profiles and playlists there are, as rows */
    char *s = add_file("soundcloud.txt");
    free(g_add.buf);
    g_add.buf = s; g_add.nrow = 0; g_add.rows_of = AP_SC;
    for (char *l = s, *e; l && *l && g_add.nrow < ADD_ROWS; l = e) {
        e = l + strcspn(l, "\r\n");
        while (*e == '\r' || *e == '\n') *e++ = 0;
        if (!add_is_sc(l)) continue;
        g_add.row[g_add.nrow].name = strstr(l, "soundcloud.com/") ? strstr(l, "soundcloud.com/") + 15 : l;
        g_add.row[g_add.nrow++].id = l;
    }
}

/* What a failure means, in the menu's language. */
static void add_failed(int status, const char *reply) {
    static const struct { const char *in; int say; } plain[] = { { "ACCESS_DENIED", A_DENIED }, { "LOGON_FAILURE", A_DENIED }, { "WRONG_PASSWORD", A_DENIED }, { "ACCOUNT_", A_DENIED },
        { "BAD_NETWORK_NAME", A_NO_FOLDER }, { "HOST_UNREACHABLE", A_NO_HOST }, { "TIMED_OUT", A_NO_HOST }, { "timed out", A_NO_HOST }, { "refused", A_NO_HOST }, { "No route", A_NO_HOST }, { "resolve", A_NO_HOST } };
    char e[300];
    if (!status) { add_say(1, AT(A_SILENT)); return; }
    add_value(reply, "error", e, sizeof e);
    if (!e[0]) snprintf(e, sizeof e, "%s", reply[0] == '{' ? "" : reply);
    if (!e[0]) { add_say(1, AT(A_FAILED)); return; }
    for (size_t i = 0; i < sizeof ATR_ERR / sizeof *ATR_ERR; i++)
        if (strstr(e, ATR_ERR[i].start)) { const char *t = ATR_ERR[i].text[g_lang]; add_say(1, t ? t : strstr(e, ATR_ERR[i].start)); return; }
    for (size_t i = 0; i < sizeof plain / sizeof *plain; i++) if (strstr(e, plain[i].in)) { add_say(1, AT(plain[i].say)); return; }
    add_say(1, e);
}

static void add_go(int page) {
    if (page != AP_SHOST && page != AP_SHARE && page != AP_SDIR) ADD_CLEAR(g_add.f[AF_PASS]);
    if (page != AP_JLOGIN && page != AP_JCODE) ADD_CLEAR(g_add.f[AF_JPASS]);
    if (page != AP_JCODE) ADD_CLEAR(g_add.secret);
    g_net.turn++;                                           /* what is still on its way belongs to the page left behind */
    g_add.page = page; g_add.sel = g_add.off = g_add.sure = g_add.busy = g_add.edit = 0; g_add.msg[0] = 0;
}
static void add_find(void) {                                /* who offers music in the network */
    g_add.nrow = 0;
    if (add_ask(AJ_ROWS, g_add.page == AP_DLNA ? "/api/net/dlna_find" : g_add.page == AP_JF ? "/api/net/jf_find" : "/api/net/hosts", strdup(""), NULL, 0)) add_say(0, AT(A_SEARCHING));
}
static void add_shares(void) {
    if (add_ask(AJ_SHARES, "/api/net/shares", add_text("%s\n%s\n%s", g_add.f[AF_HOST], g_add.f[AF_USER], g_add.f[AF_PASS]), NULL, 0)) add_say(0, AT(A_READING));
}
static void add_sdir(void) {
    if (add_ask(AJ_SDIR, "/api/net/dirs", add_text("%s\n%s\n%s\n%s\n%s", g_add.f[AF_HOST], g_add.share, g_add.npath, g_add.f[AF_USER], g_add.f[AF_PASS]), NULL, 0)) add_say(0, AT(A_READING));
}
static void add_ddir(int depth) {
    g_add.ndepth = depth;
    if (add_ask(AJ_DDIR, "/api/net/dlna_dirs", add_text("%s\n%s", g_add.control, depth ? g_add.dir[depth - 1].id : "0"), NULL, 0)) add_say(0, AT(A_READING));
}
static void add_open(int page) {
    int had = g_add.rows_of == page && g_add.nrow;
    add_go(page);
    if (page == AP_SC) add_links();
    if ((page == AP_DLNA || page == AP_JF || page == AP_SMB) && !had) add_find();
    if (page == AP_SOURCES) add_ask(AJ_SOURCES, "/api/net/sources", strdup(""), NULL, 0);
}
/* The player reads the sources now: their page, with how far it is. */
static void add_reading(int show) {
    g_add.scanning = 1; g_add.scan_at = 0;
    if (show) { add_open(AP_SOURCES); add_say(0, AT(A_READING)); }
}
static void add_source(const char *address, const char *user, const char *pass, const char *name) {
    if (add_ask(AJ_SCAN, "/api/net/add", add_text("%s\n%s\n%s\n%s", address, user, pass, name), NULL, 1)) add_say(0, AT(A_READING));
}

static void add_trim(char *s) {
    size_t a = strspn(s, " \t"), n;
    memmove(s, s + a, strlen(s + a) + 1);
    for (n = strlen(s); n && (s[n - 1] == ' ' || s[n - 1] == '\t'); ) s[--n] = 0;
}
/* An address as people type or paste it: with http in front when it has none. */
static void add_scheme(char *s, size_t cap, const char *scheme) {
    char t[500];
    add_trim(s);
    if (!s[0] || strstr(s, "://")) return;
    snprintf(t, sizeof t, "%s", s);
    snprintf(s, cap, "%s%.*s", scheme, (int)(cap - strlen(scheme) - 1), t);
}
static int add_has_line(const char *all, const char *line, size_t n) {
    for (const char *l = all; l && *l; l = strchr(l, '\n') ? strchr(l, '\n') + 1 : NULL) if (strcspn(l, "\r\n") == n && !strncmp(l, line, n)) return 1;
    return 0;
}
static void add_link(void) {
    char *u = g_add.f[AF_LINK];
    add_scheme(u, sizeof g_add.f[0], "https://");
    if (!u[0]) return;
    u[strcspn(u, "?#")] = 0;                                /* what a shared link carries behind the address */
    if (!add_is_sc(u) || strlen(u) >= 300) { add_say(1, AT(A_BAD_SC)); return; }
    char *all = add_file("soundcloud.txt");
    if (all && add_has_line(all, u, strlen(u))) { u[0] = 0; add_say(0, AT(A_THERE)); }
    else if (add_ask(AJ_LINK, "/api/soundcloud/add", strdup(u), "/api/sync", 1)) add_say(0, AT(A_READING));
    free(all);
}
static void add_station(void) {
    char *n = g_add.f[AF_NAME], *u = g_add.f[AF_ADDR], *g = g_add.f[AF_GENRE], *all;
    for (char *p = n; *p; p++) if (*p == '=' || *p == '|') *p = ' ';
    for (char *p = g; *p; p++) if (*p == '=' || *p == '|') *p = ' ';
    add_trim(n); add_trim(g); add_scheme(u, sizeof g_add.f[0], "http://");
    if (!n[0] || n[0] == '#' || (strncasecmp(u, "http://", 7) && strncasecmp(u, "https://", 8)) || strlen(n) + strlen(g) + strlen(u) > 690) { add_say(1, AT(A_BAD_STATION)); return; }
    memcpy(u, "http", 4);
    if (u[4] == 'S') u[4] = 's';
    char *at = (all = add_file("stations.txt")) ? strstr(all, u) : NULL;
    if (at && at > all && at[-1] == '=' && strcspn(at, "\r\n") == strlen(u)) add_say(0, AT(A_THERE));
    else if (add_ask(AJ_STATION, "/api/station/add", add_text("%s%s%s=%s", n, g[0] ? "|" : "", g, u), NULL, 1)) {
        snprintf(g_add.name, sizeof g_add.name, "%s", n); snprintf(g_add.genre, sizeof g_add.genre, "%s", g);
        add_say(0, AT(A_CHECKING));
    }
    free(all);
}
static void add_edit(int field) {
    g_v.find = 1; g_v.fkey = 10; g_add.set = 0; g_add.edit = field + 1;
    snprintf(g_v.ftext, sizeof g_v.ftext, "%s", g_add.f[field]);
#ifdef _WIN32
    if (!g_v.ftext[0] && (field == AF_LINK || field == AF_ADDR || field == AF_URL || field == AF_JHOST)) {   /* an address was copied: most likely this one */
        char c[500] = "";
        ingame_clipboard(c, sizeof c);
        add_trim(c);
        if (!strncmp(c, "http", 4) && !strchr(c, ' ') && add_is_sc(c) == (field == AF_LINK)) snprintf(g_v.ftext, sizeof g_v.ftext, "%s", c);
    }
#endif
}
/* The letters are done: the field has what they wrote (menu.c, find_keys), and the next row is marked. */
static void add_typed(int took) {
    int f = g_add.edit - 1;
    g_add.edit = 0;
    if (took) {
        snprintf(g_add.f[f], sizeof g_add.f[f], "%s", g_v.ftext);
        if (!add_secret(f)) add_trim(g_add.f[f]);
        g_add.msg[0] = 0;
    }
    ADD_CLEAR(g_v.ftext);
    if (!took) return;
    if (f == AF_LINK) add_link();
    else if (f == AF_HOST || f == AF_JHOST) { if (g_add.f[f][0]) add_go(f == AF_HOST ? AP_SHOST : AP_JLOGIN); }
    else if (g_add.f[f][0] && g_add.sel + 1 < add_total()) g_add.sel++;
    else if (f == AF_PASS) g_add.sel = 0;
}
static void add_back(void) {
    int p = g_add.page;
    if ((g_add.busy || g_add.bad) && (p == AP_SDIR || p == AP_DDIR)) add_open(p == AP_SDIR ? AP_SHOST : AP_DLNA);   /* the server says nothing: out of here */
    else if (p == AP_SDIR && g_add.path[0]) {                    /* one folder up */
        char *s;
        g_net.turn++;
        snprintf(g_add.npath, sizeof g_add.npath, "%s", g_add.path);
        if ((s = strrchr(g_add.npath, '/'))) *s = 0; else g_add.npath[0] = 0;
        add_sdir();
    } else if (p == AP_SDIR) { g_net.turn++; add_shares(); }
    else if (p == AP_DDIR && g_add.depth) { g_net.turn++; add_ddir(g_add.depth - 1); }
    else if (ADD_PAGE[p].parent) {
        int to = ADD_PAGE[p].parent;
        if (to == AP_MENU && g_add.tabbed) add_go(AP_NONE);
        else if (to == AP_MENU) { add_go(to); for (int i = 0; i < add_total(); i++) if (add_row(i).arg == p) g_add.sel = i; }
        else add_open(to);
    } else add_go(AP_NONE);
}
/* The buttons on one of the pages. Returns 1 when something changed. */
static int add_keys(uint32_t edge) {
    int n = add_total();
    if (!edge) return 0;
    if (edge & B_CIRCLE) { add_back(); return 1; }
    if (g_add.page == AP_JCODE) return 0;
    int was = g_add.sel;
    if (n && (edge & B_DOWN)) g_add.sel = (g_add.sel + 1) % n;
    if (n && (edge & B_UP)) g_add.sel = (g_add.sel + n - 1) % n;
    if (edge & B_RIGHT) g_add.sel = g_add.sel + add_shown() < n ? g_add.sel + add_shown() : n ? n - 1 : 0;
    if (edge & B_LEFT) g_add.sel = g_add.sel > add_shown() ? g_add.sel - add_shown() : 0;
    if (g_add.sel != was) g_add.sure = 0;
    if (!(edge & B_CROSS) || g_add.sel >= n) return 1;
    struct add_row r = add_row(g_add.sel);
    if (g_add.busy && r.kind != AR_TYPE) return 1;          /* an address may be typed while the search still runs */
    const char *name = r.kind == AR_LIST ? g_add.row[r.arg].name : "", *id = r.kind == AR_LIST ? g_add.row[r.arg].id : "";
    switch (r.kind) {
    case AR_PAGE: add_open(r.arg); break;
    case AR_FIELD: case AR_TYPE: add_edit(r.arg); break;
    case AR_FIND: add_find(); break;
    case AR_FOLDERS: add_shares(); break;
    case AR_RESCAN: if (add_ask(AJ_SCAN, "/api/net/scan", strdup(""), NULL, 1)) add_say(0, AT(A_READING)); break;
    case AR_SAVE:
        if (g_add.page == AP_STATION) { add_station(); break; }
        add_scheme(g_add.f[AF_URL], sizeof g_add.f[0], "http://");
        if (!g_add.f[AF_URL][0]) add_say(1, AT(A_NEED));
        else if (strncasecmp(g_add.f[AF_URL], "http://", 7) && strncasecmp(g_add.f[AF_URL], "https://", 8)) add_say(1, AT(A_BAD_URL));
        else add_source(g_add.f[AF_URL], "", "", "");
        break;
    case AR_QC: if (add_ask(AJ_QC, "/api/net/jf_qc_start", strdup(g_add.f[AF_JHOST]), NULL, 0)) add_say(0, AT(A_READING)); break;
    case AR_LOGIN:
        if (!g_add.f[AF_JUSER][0]) { add_say(1, AT(A_NEED_USER)); break; }
        if (add_ask(AJ_SCAN, "/api/net/jf_login", add_text("%s\n%s\n%s", g_add.f[AF_JHOST], g_add.f[AF_JUSER], g_add.f[AF_JPASS]), NULL, 1)) add_say(0, AT(A_SIGNING));
        break;
    case AR_USE:
        if (g_add.page == AP_SDIR) {
            char *a = add_text("smb://%s/%s%s%s", g_add.f[AF_HOST], g_add.share, g_add.path[0] ? "/" : "", g_add.path);
            if (a) add_source(a, g_add.f[AF_USER], g_add.f[AF_PASS], "");
            free(a);
        } else {                                            /* named as it was reached: server / folder; its id as a web address has it */
            char a[1600], nm[900];
            const char *i = g_add.depth ? g_add.dir[g_add.depth - 1].id : "0";
            size_t o = (size_t)snprintf(a, sizeof a, "dlna+%s#", g_add.control), k = (size_t)snprintf(nm, sizeof nm, "%s", g_add.server);
            for (; *i && o + 4 < sizeof a; i++) o += (size_t)snprintf(a + o, sizeof a - o, (*i >= '0' && *i <= '9') || ((*i | 32) >= 'a' && (*i | 32) <= 'z') || strchr("-_.!~*'()", *i) ? "%c" : "%%%02X", (unsigned char)*i);
            for (int d = 0; d < g_add.depth && k + 170 < sizeof nm; d++) k += (size_t)snprintf(nm + k, sizeof nm - k, " / %s", g_add.dir[d].title);
            add_source(a, "", "", nm);
        }
        break;
    case AR_LIST:
        if (add_removes(g_add.page)) {
            if (g_add.sure != g_add.sel + 1) { g_add.sure = g_add.sel + 1; break; }
            g_add.sure = 0;
            char said[200];
            snprintf(said, sizeof said, "%s", name);
            if (g_add.page == AP_SOURCES) {
                if (add_ask(AJ_SCAN, "/api/net/del", add_text("%d\n%s", r.arg, name), NULL, 1)) { tr_fmt(g_add.msg, sizeof g_add.msg, AT(A_REMOVED), said); g_add.bad = 0; }
                break;
            }
            if (add_ask(AJ_UNLINK, "/api/soundcloud/del", strdup(id), "/api/sync", 1)) { tr_fmt(g_add.msg, sizeof g_add.msg, AT(A_REMOVED), said); g_add.bad = 0; }
            break;
        }
        switch (g_add.page) {
        case AP_JF: snprintf(g_add.f[AF_JHOST], sizeof g_add.f[0], "%s", id); add_go(AP_JLOGIN); break;
        case AP_SMB: snprintf(g_add.f[AF_HOST], sizeof g_add.f[0], "%s", id); add_go(AP_SHOST); break;
        case AP_SHARE: snprintf(g_add.share, sizeof g_add.share, "%s", name); g_add.npath[0] = 0; add_sdir(); break;
        case AP_SDIR: snprintf(g_add.npath, sizeof g_add.npath, "%s%s%s", g_add.path, g_add.path[0] ? "/" : "", name); add_sdir(); break;
        case AP_DLNA: snprintf(g_add.control, sizeof g_add.control, "%s", id); snprintf(g_add.server, sizeof g_add.server, "%s", name); add_ddir(0); break;
        case AP_DDIR:
            if (g_add.depth >= ADD_DEPTH || strlen(id) >= sizeof g_add.dir[0].id) break;
            snprintf(g_add.dir[g_add.depth].id, sizeof g_add.dir[0].id, "%s", id);
            snprintf(g_add.dir[g_add.depth].title, sizeof g_add.dir[0].title, "%s", name);
            add_ddir(g_add.depth + 1);
        }
    }
    return 1;
}

/* An answer is there. */
static void add_answer(struct add_job *j, int status, char *out) {
    int here = j->turn == g_net.turn, ok = status == 200;   /* the menu still waits for it */
    if (j->what == AJ_PROGRESS) {
        char src[200], err[300] = "", *e = strstr(out, "\"errors\":[\"");
        g_add.scan_at = now_ms() + 1000;
        if (!ok) return;
        if (strstr(out, "\"running\":true")) {
            add_value(out, "source", src, sizeof src);
            if (g_add.page == AP_SOURCES && src[0] && !g_add.busy) { tr_fmt(g_add.msg, sizeof g_add.msg, AT(A_SCAN), src); g_add.bad = 0; }
            return;
        }
        g_add.scanning = 0;
        player("rescan", NULL, 0);                          /* the player reads its list again */
        if (g_add.page != AP_SOURCES) return;
        if (e) { e += 10; snprintf(err, sizeof err, "{\"error\":%s", e); add_failed(422, err); }
        else { add_count(g_add.msg, sizeof g_add.msg, A_SCANNED, add_number(out, "\"files\":")); g_add.bad = 0; }
        if (!g_add.busy) add_ask(AJ_SOURCES, "/api/net/sources", strdup(""), NULL, 0);
        return;
    }
    if (j->what == AJ_SCAN && ok) { add_reading(here && g_add.page); return; }
    if (j->what == AJ_STATION && ok) { make_icon(g_add.name, g_add.genre); g_v.fresh = 0; }
    if (j->what == AJ_QCPOLL && ok && strstr(out, "\"done\":true")) { add_reading(here); return; }
    if (!here) return;
    g_add.busy = 0;
    if (!ok) {
        if (j->what == AJ_QCPOLL) add_open(AP_JLOGIN);
        add_failed(status, out);
        return;
    }
    if (j->what != AJ_UNLINK && j->what != AJ_SOURCES) g_add.msg[0] = 0;
    char *keep = strdup(out);
    switch (j->what) {
    case AJ_ROWS:
        add_rows(keep, g_add.page, "name", g_add.page == AP_DLNA ? "control" : g_add.page == AP_JF ? "address" : "ip"); keep = NULL;
        if (g_add.sel) g_add.sel += g_add.nrow;             /* somebody went on to a row below meanwhile: it stays the marked one */
        if (!g_add.nrow) add_say(0, AT(g_add.page == AP_DLNA ? A_NO_DLNA : g_add.page == AP_JF ? A_NO_JF : A_NO_SMB));
        break;
    case AJ_SHARES: case AJ_SDIR: case AJ_DDIR: {
        int page = j->what == AJ_SHARES ? AP_SHARE : j->what == AJ_SDIR ? AP_SDIR : AP_DDIR;
        g_add.files = add_number(out, "\"files\":");
        if (page == AP_SDIR) memcpy(g_add.path, g_add.npath, sizeof g_add.path);
        if (page == AP_DDIR) g_add.depth = g_add.ndepth;
        g_add.page = page;
        g_add.sel = g_add.off = 0;
        add_rows(keep, page, "title", "id"); keep = NULL;
        if (page == AP_SHARE && !g_add.nrow) add_say(1, AT(A_NO_SHARES));
        break;
    }
    case AJ_LINK:
        tr_fmt(g_add.msg, sizeof g_add.msg, AT(A_ADDED), g_add.f[AF_LINK]);
        g_add.f[AF_LINK][0] = 0; g_v.fresh = 0;
        add_links();
        break;
    case AJ_UNLINK: add_links(); if (g_add.sel >= add_total()) g_add.sel = add_total() - 1; break;
    case AJ_STATION:
        tr_fmt(g_add.msg, sizeof g_add.msg, AT(A_ADDED), g_add.name);
        g_add.f[AF_NAME][0] = g_add.f[AF_ADDR][0] = g_add.f[AF_GENRE][0] = 0; g_add.sel = 0;
        break;
    case AJ_SOURCES:
        add_rows(keep, AP_SOURCES, "label", "kind"); keep = NULL;
        if (g_add.sel >= add_total()) g_add.sel = add_total() - 1;
        break;
    case AJ_QC:
        add_value(out, "code", g_add.code, sizeof g_add.code);
        add_value(out, "secret", g_add.secret, sizeof g_add.secret);
        g_add.page = AP_JCODE;
        g_add.qc_end = now_ms() + 120000; g_add.qc_at = now_ms() + 2000;
        break;
    case AJ_QCPOLL:
        g_add.qc_at = now_ms() + 2000;
    }
    free(keep);
}
/* Every turn of the menu's loop, also while it is closed. Returns 1 when the picture changed. */
static int add_step(uint64_t now, int open) {
    int changed = 0;
    if (!open && g_add.page) { add_go(AP_NONE); ADD_CLEAR(g_v.ftext); }
    if (__atomic_load_n(&g_net.state, __ATOMIC_ACQUIRE) == 2) {
        if (g_net.now.what != AJ_PROGRESS || g_net.status != 200) say("add: %s answered %d", g_net.now.path, g_net.status);   /* never what was asked: it may hold a password */
        add_answer(&g_net.now, g_net.status, g_net.out);
        add_wipe(g_net.now.body); free(g_net.now.body);
        add_wipe(g_net.out);
        memset(&g_net.now, 0, sizeof g_net.now);
        g_net.state = 0;
        changed = 1;
    }
    if (g_net.state) return changed;
    if (g_add.page == AP_JCODE && !g_net.n && now >= g_add.qc_end) { add_open(AP_JLOGIN); add_say(1, AT(A_QC_OVER)); changed = 1; }
    if (g_add.page == AP_JCODE && !g_net.n && now >= g_add.qc_at) add_ask(AJ_QCPOLL, "/api/net/jf_qc_poll", add_text("%s\n%s", g_add.f[AF_JHOST], g_add.secret), NULL, 0);
    if (g_add.scanning && !g_net.n && now >= g_add.scan_at) add_ask(AJ_PROGRESS, "/api/net/progress", strdup(""), NULL, 1);
    while (g_net.n) {
        pthread_t t;
        g_net.now = g_net.q[0];
        memmove(g_net.q, g_net.q + 1, (size_t)--g_net.n * sizeof *g_net.q);
        if (!g_net.now.counts && g_net.now.turn != g_net.turn) { add_wipe(g_net.now.body); free(g_net.now.body); continue; }   /* its page is gone */
        if (!g_net.out) g_net.out = malloc(ADD_REPLY);
        g_net.state = 1;
        if (g_net.out && !pthread_create(&t, NULL, add_thread, NULL)) { pthread_detach(t); break; }
        if (!g_net.out) { g_net.state = 0; add_wipe(g_net.now.body); free(g_net.now.body); add_say(1, AT(A_SILENT)); g_add.busy = 0; break; }
        g_net.out[0] = 0; g_net.status = 0; g_net.state = 2;   /* no thread: as without an answer */
        break;
    }
    return changed;
}

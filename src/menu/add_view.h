// The pages that add content, inside src/menu/menu.c: what they hold and how they look. add_net.h, further down in
// menu.c, has their keys and their requests to the player.
#pragma once
#include "add_text.h"
#include "logos.h"

enum { AP_NONE, AP_MENU, AP_SC, AP_STATION, AP_DLNA, AP_DDIR, AP_JF, AP_JLOGIN, AP_JCODE, AP_SMB, AP_SHOST, AP_SHARE, AP_SDIR, AP_WEBDIR, AP_SOURCES, AP_PAGES };
enum { AF_LINK, AF_NAME, AF_ADDR, AF_GENRE, AF_HOST, AF_USER, AF_PASS, AF_JHOST, AF_JUSER, AF_JPASS, AF_URL, AF_FIELDS };
enum { ADD_ROWS = 3000, ADD_DEPTH = 16 };
static struct {
    int page, sel, off;
    int top;                                                /* the place above a tab's list is marked (top_slot) */
    int tip, tabbed;                                        /* the marked row in an empty tab; a page opened from there goes back there */
    char f[AF_FIELDS][500];                                 /* what was typed */
    int edit, set;                                          /* the field the letters write to, + 1; which letters: small, capital, signs */
    struct { char *name, *id; } row[ADD_ROWS]; int nrow;    /* what was found: names and addresses, inside buf */
    char *buf;
    int rows_of;                                            /* the page they belong to */
    int busy, bad, sure;                                    /* an answer is awaited; the message is a failure; the row to remove, + 1 */
    char msg[240];
    char name[500], genre[500];                             /* the station that is being checked */
    int files;                                              /* MP3 files right in the open folder */
    char share[200], path[600], npath[600];                 /* SMB: the open folder, and the one asked for */
    char control[600], server[200]; int depth, ndepth;      /* DLNA: the same */
    struct { char id[300], title[160]; } dir[ADD_DEPTH];
    char code[16], secret[300]; uint64_t qc_end, qc_at;     /* Quick Connect */
    int scanning; uint64_t scan_at;                         /* the player reads the sources */
} g_add;

static const char *AT(int k) { const char *s = ATR[k][g_lang]; return s ? s : ATR[k][L_EN]; }
static void add_count(char *out, size_t cap, int key, int n) {
    char f[120];
    const char *s = AT(key);
    for (int k = tr_plural(g_lang, n); k > 0 && strchr(s, '|'); k--) s = strchr(s, '|') + 1;
    snprintf(f, sizeof f, "%.*s", (int)strcspn(s, "|"), s);
    tr_fmt(out, cap, f, n);
}

/* The rows of a page: some of its own, then what was found, then more of its own. */
enum { AR_LIST, AR_PAGE, AR_FIELD, AR_SAVE, AR_FIND, AR_TYPE, AR_USE, AR_QC, AR_LOGIN, AR_FOLDERS, AR_RESCAN };
struct add_row { int kind, arg, title, sub; };              /* arg: the page or the field */
static const struct add_row ADD_MENU[] = {
    { AR_PAGE, AP_SC, -1, A_SC_SUB }, { AR_PAGE, AP_STATION, A_STATION, A_STATION_SUB },
    { AR_PAGE, AP_DLNA, -1, A_DLNA_SUB }, { AR_PAGE, AP_JF, -1, A_JF_SUB }, { AR_PAGE, AP_SMB, A_SMB, A_SMB_SUB },
    { AR_PAGE, AP_WEBDIR, A_WEB, A_WEB_SUB }, { AR_PAGE, AP_SOURCES, A_SOURCES, A_SOURCES_SUB } };
static const struct add_row ADD_LINK[] = { { AR_FIELD, AF_LINK, A_LINK, A_LINK_SUB } };
static const struct add_row ADD_STATION[] = { { AR_FIELD, AF_NAME, A_NAME, A_EMPTY }, { AR_FIELD, AF_ADDR, A_ADDR, A_EMPTY }, { AR_FIELD, AF_GENRE, A_GENRE, A_OPTIONAL }, { AR_SAVE, 0, A_SAVE, A_SAVE_SUB } };
static const struct add_row ADD_AGAIN[] = { { AR_FIND, 0, A_FIND, -1 } };
static const struct add_row ADD_JF[] = { { AR_FIND, 0, A_FIND, -1 }, { AR_TYPE, AF_JHOST, A_TYPE, -1 } };
static const struct add_row ADD_SMB[] = { { AR_FIND, 0, A_FIND, -1 }, { AR_TYPE, AF_HOST, A_TYPE, -1 } };
static const struct add_row ADD_USE[] = { { AR_USE, 0, A_USE, A_MP3 } };
static const struct add_row ADD_JLOGIN[] = { { AR_QC, 0, -2, A_QC_SUB }, { AR_FIELD, AF_JUSER, A_USER, A_EMPTY }, { AR_FIELD, AF_JPASS, A_PASS, A_OPTIONAL }, { AR_LOGIN, 0, A_SIGNIN, -1 } };
static const struct add_row ADD_SHOST[] = { { AR_FOLDERS, 0, A_FOLDERS, -1 }, { AR_FIELD, AF_USER, A_USER, A_GUEST }, { AR_FIELD, AF_PASS, A_PASS, A_OPTIONAL } };
static const struct add_row ADD_WEBDIR[] = { { AR_FIELD, AF_URL, A_ADDR, A_WEB_SUB }, { AR_SAVE, 0, A_SAVE, -1 } };
static const struct add_row ADD_SOURCES[] = { { AR_RESCAN, 0, A_RESCAN, A_RESCAN_SUB } };
#define AN(a) a, (int)(sizeof a / sizeof *a)
static const struct { const struct add_row *head; int nhead; const struct add_row *tail; int ntail; int parent; } ADD_PAGE[AP_PAGES] = {
    [AP_MENU] = { AN(ADD_MENU), NULL, 0, 0 }, [AP_SC] = { AN(ADD_LINK), .parent = AP_MENU }, [AP_STATION] = { AN(ADD_STATION), .parent = AP_MENU },
    [AP_DLNA] = { NULL, 0, AN(ADD_AGAIN), AP_MENU }, [AP_DDIR] = { AN(ADD_USE), .parent = AP_DLNA },
    [AP_JF] = { NULL, 0, AN(ADD_JF), AP_MENU }, [AP_JLOGIN] = { AN(ADD_JLOGIN), .parent = AP_JF }, [AP_JCODE] = { .parent = AP_JLOGIN },
    [AP_SMB] = { NULL, 0, AN(ADD_SMB), AP_MENU }, [AP_SHOST] = { AN(ADD_SHOST), .parent = AP_SMB }, [AP_SHARE] = { .parent = AP_SHOST },
    [AP_SDIR] = { AN(ADD_USE), .parent = AP_SHARE }, [AP_WEBDIR] = { AN(ADD_WEBDIR), .parent = AP_MENU }, [AP_SOURCES] = { AN(ADD_SOURCES), .parent = AP_MENU } };
static int add_found(void) { return g_add.rows_of == g_add.page ? g_add.nrow : 0; }
static int add_total(void) { return ADD_PAGE[g_add.page].nhead + add_found() + ADD_PAGE[g_add.page].ntail; }
static struct add_row add_row(int i) {
    int h = ADD_PAGE[g_add.page].nhead, n = add_found();
    return i < h ? ADD_PAGE[g_add.page].head[i] : i < h + n ? (struct add_row){ AR_LIST, i - h, 0, 0 } : ADD_PAGE[g_add.page].tail[i - h - n];
}
/* On this page cross removes what was found. */
static int add_removes(int page) { return page == AP_SC || page == AP_SOURCES; }
/* What the page is called: its folder, its server, or its kind. */
static void add_head(char *out, size_t cap) {
    switch (g_add.page) {
    case AP_MENU: snprintf(out, cap, "%s", AT(A_HEAD)); break;
    case AP_SC: snprintf(out, cap, "SoundCloud"); break;
    case AP_STATION: snprintf(out, cap, "%s", AT(A_STATION)); break;
    case AP_DLNA: snprintf(out, cap, "DLNA"); break;
    case AP_DDIR: snprintf(out, cap, "%s", g_add.depth ? g_add.dir[g_add.depth - 1].title : g_add.server); break;
    case AP_JF: snprintf(out, cap, "Jellyfin"); break;
    case AP_JLOGIN: case AP_JCODE: snprintf(out, cap, "%s", g_add.f[AF_JHOST]); break;
    case AP_SMB: snprintf(out, cap, "%s", AT(A_SMB)); break;
    case AP_SHOST: case AP_SHARE: snprintf(out, cap, "%s", g_add.f[AF_HOST]); break;
    case AP_SDIR: snprintf(out, cap, "%s", g_add.path[0] ? strrchr(g_add.path, '/') ? strrchr(g_add.path, '/') + 1 : g_add.path : g_add.share); break;
    case AP_WEBDIR: snprintf(out, cap, "%s", AT(A_WEB)); break;
    default: snprintf(out, cap, "%s", AT(A_SOURCES));
    }
}
static void add_dots(const char *s, char *out, size_t cap) {
    size_t o = 0;
    for (; *s; s++) if ((*s & 0xC0) != 0x80 && o + 4 < cap) { memcpy(out + o, "\u2022", 3); o += 3; }
    out[o] = 0;
}
static int add_secret(int field) { return field == AF_PASS || field == AF_JPASS; }
/* The two lines of row i. Returns 1 when the second is what somebody typed or found, not one of the menu's own texts. */
static int add_lines(struct add_row r, int i, char *t, size_t tcap, char *s, size_t scap) {
    static const char *const own[] = { "SoundCloud", "DLNA", "Jellyfin" };
    s[0] = 0;
    if (r.kind == AR_LIST) {
        snprintf(t, tcap, "%s", g_add.row[r.arg].name);
        if (g_add.sure == i + 1) snprintf(s, scap, "%s", AT(A_AGAIN));
        else if (g_add.page == AP_SOURCES) {
            const char *k = g_add.row[r.arg].id;
            snprintf(s, scap, "%s", !strcmp(k, "smb") ? AT(A_SMB) : !strcmp(k, "web") ? AT(A_WEB) : !strcmp(k, "dlna") ? "DLNA" : "Jellyfin");
        } else if (g_add.page == AP_JF || g_add.page == AP_SMB) snprintf(s, scap, "%s", g_add.row[r.arg].id);
        return 1;
    }
    snprintf(t, tcap, "%s", r.kind == AR_PAGE && r.title == -1 ? own[r.arg == AP_SC ? 0 : r.arg == AP_DLNA ? 1 : 2] : r.kind == AR_QC ? "Quick Connect" : AT(r.title));
    if (r.kind == AR_FIELD && r.arg != AF_LINK && g_add.f[r.arg][0]) {
        if (add_secret(r.arg)) add_dots(g_add.f[r.arg], s, scap); else snprintf(s, scap, "%s", g_add.f[r.arg]);
        return 1;
    }
    if (r.kind == AR_USE) add_count(s, scap, A_MP3, g_add.files);
    else if (r.sub >= 0) snprintf(s, scap, "%s", AT(r.sub));
    return 0;
}

static void plus_icon(int x, int y, int size, rgb c) {
    int l = size / 2, w = size / 9;
    rrect(x + (size - l) / 2, y + (size - w) / 2, l, w, w / 2, c, 255);
    rrect(x + (size - w) / 2, y + (size - l) / 2, w, l, w / 2, c, 255);
}
/* A sign of logos.h in a square of this size, its colour running from a to b across it. */
static void logo(const unsigned char *m, int x, int y, int size, rgb a, rgb b) {
    for (int j = 0; j < size; j++)
        for (int i = 0; i < size; i++) {
            float u = (i + 0.5f) * 64 / size - 0.5f, v = (j + 0.5f) * 64 / size - 0.5f, k = 0, f = (float)(i + j) / (2 * size - 2);
            for (int q = 0; q < 4; q++) {
                int c = (int)floorf(u) + q % 2, r = (int)floorf(v) + q / 2, at = r * 64 + c;
                if (c >= 0 && c < 64 && r >= 0 && r < 64) k += (1 - fabsf(u - c)) * (1 - fabsf(v - r)) * (at % 2 ? m[at / 2] & 15 : m[at / 2] >> 4);
            }
            rgb c = { (uint8_t)(a.r + (b.r - a.r) * f), (uint8_t)(a.g + (b.g - a.g) * f), (uint8_t)(a.b + (b.b - a.b) * f) };
            if (k > 0.3f) rrect(x + i, y + j, 1, 1, 0, c, (unsigned)(k * 17));
        }
}
static void add_icon(int page, int x, int y, int size) {
    int u = size / 16, cx = x + size / 2;
    rrect(x, y, size, size, size / 6, DEEP, 255);
    switch (page) {
    case AP_SC: rrect(x, y, size, size, size / 6, (rgb){ 255, 85, 0 }, 255); logo(LOGO_SOUNDCLOUD, x + 2 * u, y + 2 * u, size - 4 * u, (rgb){ 255, 255, 255 }, (rgb){ 255, 255, 255 }); break;   /* white on its orange */
    case AP_STATION: rrect(cx - u / 2 - 1, y + 5 * u, u + 1, 8 * u, 1, SUN, 255);   /* a mast and its waves */
        for (int i = 0; i < 3; i++) for (int s = -1; s < 2; s += 2) rrect(cx + s * (2 + 2 * i) * u - u / 2, y + (5 - i) * u - u, u, (2 + 2 * i) * u, 1, i ? TEAL : SUN, 255);
        break;
    case AP_DLNA: logo(LOGO_DLNA, x + 3 * u, y + 3 * u, size - 6 * u, (rgb){ 92, 200, 84 }, (rgb){ 72, 168, 66 }); break;
    case AP_JF: logo(LOGO_JELLYFIN, x + 3 * u, y + 3 * u, size - 6 * u, (rgb){ 170, 92, 195 }, (rgb){ 0, 164, 220 }); break;
    case AP_SMB: logo(LOGO_SMB, x + 5 * u / 2, y + 5 * u / 2, size - 5 * u, (rgb){ 255, 214, 92 }, (rgb){ 255, 184, 40 }); break;
    case AP_WEBDIR:
        rrect(x + 3 * u, y + 4 * u, 4 * u, 3 * u, 2, ORANGE, 255);
        rrect(x + 3 * u, y + 5 * u, 10 * u, 7 * u, 2, ORANGE, 255);
        break;
    default: for (int i = 0; i < 3; i++) { rrect(x + 3 * u, y + (4 + 3 * i) * u, 2 * u, 2 * u, 1, SUN, 255); rrect(x + 6 * u, y + (4 + 3 * i) * u, 7 * u, 2 * u, 1, SOFT, 255); }
    }
}

static int add_row_h(void) { return g_large ? 90 : 66; }
static int add_shown(void) { return (g_add.msg[0] ? 6 : 7) + !g_large; }
static int add_row_at(int y) {                              /* the row under the PC's mouse, -1 for none */
    int r = y >= LY->list_y ? (y - LY->list_y) / add_row_h() : -1;
    return r >= 0 && r < add_shown() && r + g_add.off < add_total() ? r + g_add.off : -1;
}
/* What the menu has to say, on up to two lines and never cut. */
static void add_message(const char *s, int y, rgb c) {
    char a[300], b[300];
    float ts = g_large ? 25 : 19;
    while (!split2(s, ts, W - 68, a, b, sizeof a) && ts > 15) ts -= 0.5f;
    if (!split2(s, ts, W - 68, a, b, sizeof a)) { g_ui_cut++; g_ui_what = s; }
    two_lines(-1, s, 34, y, ts, g_large ? 32 : 24, W - 68, c);
}
/* One row: its sign (ic pixels wide, 0 for none) and its two lines. */
static void add_draw_row(struct add_row r, int i, int y, int sel, int ic) {
    const layout *l = LY;
    char t[520], s[1600], c[520];
    int rh = add_row_h(), tx = ic ? 26 + ic + 16 : 34, room = W - 34 - tx, found = add_lines(r, i, t, sizeof t, s, sizeof s), own = r.kind != AR_LIST;
    float ts = g_large ? 29 : 21, ss = g_large ? 21 : 16;
    if (sel) {
        rrect(14, y, W - 28, rh - 6, l->sel_rad, HOT, g_large ? 96 : 70);
        rrect(14, y + l->sel_inset, 5, rh - 6 - 2 * l->sel_inset, 2, PINK, 255);
    }
    if (ic) add_icon(r.arg, 26, y + (rh - 6 - ic) / 2, ic);
    if (own && text_width(t, ts) > (float)room) { g_ui_cut++; g_ui_what = AT(A_HEAD); }
    int ty = y + (s[0] ? (rh - 6 - (int)(ts + ss) - 6) / 2 : (rh - 6 - (int)ts) / 2) - 1, sy = ty + (int)ts + 6;
    if (sel) scroll_text(MQ_ROW, t, tx, ty, ts, room, INK, 255);
    else { fit(t, ts, (float)room, c, sizeof c); text(c, tx, ty, ts, g_large ? SOFT : DIM, 255); }
    if (!s[0]) return;
    float z = found ? ss : fit_size(s, ss, (float)room, 14);
    fit(s, z, (float)room, c, sizeof c);
    text(c, tx, sy, z, g_add.sure && g_add.sure == i + 1 ? ORANGE : found && own ? SUN : DIM, 255);
}
enum { ADD_IC = 66, ADD_IC_CLASSIC = 48 };
/* A tab that lists what the player added and has nothing yet offers right there what can be added to it. */
static const int TIPS[4][6] = { { AP_SC }, { AP_STATION }, { 0 }, { AP_SMB, AP_WEBDIR, AP_DLNA, AP_JF, AP_SOURCES } };
static int tip_n(void) {
    int n = 0;
    if (g_v.total || !g_v.ncat || g_v.tab > 3 || g_add.page || g_v.opt || g_v.web || g_v.find) return 0;
    while (TIPS[g_v.tab][n]) n++;
    return n;
}
static int tip_y(void) { return LY->list_y + (g_large ? 52 : 36); }
static int tip_at(int y) { int r = y >= tip_y() ? (y - tip_y()) / add_row_h() : -1; return r < tip_n() ? r : -1; }   /* the row under the PC's mouse */
static void tip_panel(void) {
    text(AT(A_HEAD), 30, LY->list_y + 6, (float)LY->ohead, TEAL, 255);
    for (int k = 0, n = tip_n(); k < n; k++)
        for (size_t i = 0; i < sizeof ADD_MENU / sizeof *ADD_MENU; i++)
            if (ADD_MENU[i].arg == TIPS[g_v.tab][k]) add_draw_row(ADD_MENU[i], -1, tip_y() + k * add_row_h(), !g_v.onrow && k == g_add.tip, g_large ? ADD_IC : ADD_IC_CLASSIC);
}
static void add_panel(void) {
    const layout *l = LY;
    char t[520], c[520];
    int n = add_total(), rh = add_row_h(), shown = add_shown(), ic = g_add.page == AP_MENU ? g_large ? ADD_IC : ADD_IC_CLASSIC : 0;
    float hs = (float)l->ohead;
    add_head(t, sizeof t);
    fit(t, hs, W - 60, c, sizeof c);
    text(c, 30, l->ohead_y, hs, TEAL, 255);
    if (g_add.page == AP_JCODE) {
        float z = g_large ? 92 : 72;
        text(g_add.code, (W - (int)text_width(g_add.code, z)) / 2, l->list_y + 150, z, SUN, 255);
        add_message(AT(A_CODE), l->list_y + 30, INK);
        return;
    }
    if (g_add.off > g_add.sel) g_add.off = g_add.sel;
    if (g_add.off < g_add.sel - shown + 1) g_add.off = g_add.sel - shown + 1;
    if (g_add.off > n - shown) g_add.off = n > shown ? n - shown : 0;
    for (int i = g_add.off; i < n && i < g_add.off + shown; i++) add_draw_row(add_row(i), i, l->list_y + (i - g_add.off) * rh, i == g_add.sel, ic);
    if (g_add.msg[0]) add_message(g_add.msg, l->list_y + shown * rh + 10, g_add.bad ? ORANGE : SUN);
}
/* What cross does on the marked row, for the key line. */
static const char *add_cross(void) {
    if (g_add.sel >= add_total()) return NULL;               /* the code, or an empty list */
    struct add_row r = add_row(g_add.sel);
    return r.kind == AR_LIST && add_removes(g_add.page) ? T(T_REMOVE) : r.kind == AR_FIELD ? T(r.arg == AF_LINK ? T_ADD : T_CHANGE) : r.kind == AR_USE ? T(T_ADD) : r.kind == AR_SAVE ? AT(A_SAVE) : r.kind == AR_LOGIN ? AT(A_SIGNIN) : T(T_OPEN);
}

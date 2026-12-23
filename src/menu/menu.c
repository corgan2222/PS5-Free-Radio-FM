// The radio's in-game menu, drawn into the picture of a frame-generation mod through the block the mod
// shares with the radio (src/player/mvfg_bridge.h).
//
// The mod (ps5-mvfg with the bridge, see its native/m3b3/fmradio.inc) keeps a block in the game's memory with two
// picture buffers and the pad's buttons. This payload draws a 512 x 1024 picture (premultiplied RGBA8, in the display
// buffers' tile order, plus one alpha byte per texel) and gets it into the buffer that is not shown, then points the
// block at it. While the menu is open the mod gives the game no buttons.
//
// The picture buffers are graphics memory, which a payload can only write very slowly. So the payload writes the
// picture into a staging buffer on the game's heap (fast), and a small thread inside the game (cave/rmcopy.c, block
// in rm_block.h) copies it from there. The thread is started once, when the menu opens or a now-playing card is
// first shown.
//
// While the menu is closed, the payload asks the player once a second what plays. When a title starts that is heard
// and differs from the last one shown, a card (TOAST_*: 4 x 2 or 4 x 1 tiles at the top centre) shows it for seven
// seconds, fades out in three steps, and the layer is switched off as when the menu closes. The card leaves the game
// all its buttons (menu_open 0); opening the menu takes the layer over at once.
//
// The menu talks to the radio player over its control port (UDP 127.0.0.1:9181): status, time, cats, music, opts,
// volstep, vol, fvol, foot, notify, shuffle, direct, list F <first>, groups, glist, goto F N, cat N, pause, resume, del,
// and for the Browse tab find, found, counts, add, added, try. When the player gives no answer for a while (it may be
// busy opening a stream), the menu keeps showing what it said last. Tabs: the SoundCloud tracks (pictures from <data>/covers/<name>.jpg, as the
// player's sync stores them) and the stations (pictures from <data>/icons/<name>.jpg or .png, genres from
// <data>/stations.txt), and Browse: a genre, then the most listened stations of the free directory radio-browser.info,
// which the player asks. Cross adds a station (the player tries it first), square plays it without adding it.
//
//   L1 + R1 + right open / close    up / down an entry    left / right a page     L1 / R1 the other tab
//   cross play (on the entry that plays: pause / resume)    triangle the marked entry in or out of the favourites
//   (fav, favs, goto fav; the first tab, a star, lists them from every source; marked rows end in a star)
//   L2 / R2 ten seconds back / on in the playing title (held: repeats)
//   L3 / R3 volume down / up where the player stands (held: repeats)    circle close
//   OPTIONS the settings (up and down wrap around)
//   touchpad (without L1 or R1, which with it open the frame-generation mod's menu): the web page's address and a
//   QR code for it (touchpad or circle: back to the list)
//   up on the first entry: the tab row (left / right switch, down back to the list)
//   SoundCloud: square the next source, All, then each profile or playlist the sync listed tracks for (groups, glist
//   and goto with folder 0 and kind source). Stations: square twice removes the marked station. Browse: the first
//   row picks the country. Music: square the next view, All, Folders, Artists, Albums, Genres (groups, list, glist and
//   goto with a group); in a grouped view cross opens a group and plays in it, circle goes back to the groups.
//   /data/gta6-free-radio-fm/menu.log     one line per step; the logs of the last ten starts in its logs folder
//                                         (src/player/logs.h)
//
// Host preview:  make preview  (builds build/menu-preview), then  build/menu-preview <covers dir> out.ppm
//   (prints a hash of the menu's tiles and checks what a moving title sends; CLASSIC=1 in the environment: the
//   classic view). The moving title, the SoundCloud rows, the settings and both cards as PNGs:
//   ./menu shots <dir with sample-cover.png> <out dir>. The card alone:
//   ./menu toast <dir with sample-cover.png> <out dir>  writes toast-track.ppm, toast-station.ppm, toast-long.ppm and
//   toast-on-bg.ppm and checks what a tick of its bar sends. The Music tab by groups:
//   ./menu music <covers dir> <out dir>  writes music-albums.png (the groups) and music-album.png (one group open).
//   Every tab, panel and card with the web page's sample names:  ./menu demo <pictures dir> <out dir>  writes
//   <view>.pam files (RGBA) of the large view and <view>-classic.pam of the classic one; tools/screenshots.mjs turns
//   them into the README's pictures.
//   Each of these in another language: MENU_LANG=<code> in the environment (de, fr, pl, ru, ...; src/player/lang.h).
//   /data/gta6-free-radio-fm/menu.txt     the menu's own settings, one key=value per line: large=1 the large view,
//                                         card=large|small the now-playing card's size, lang=<code>|auto the language
//                                         (auto: the PS5's system language; the player reads this line too),
//                                         style=vice|ember the colours
#include <math.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#if defined(RADIO_ONE) && !defined(HOST)
/* In the single file (src/one/main.c) a failed internal check of the font or picture code ends only the menu's
   thread, not the process with the radio in it. stb is never called inside a kernel access (klock.h). */
#include <pthread.h>
static void stb_check_failed(void) { pthread_exit(NULL); }
#define STBI_ASSERT(x) ((x) ? (void)0 : stb_check_failed())
#define STBTT_assert(x) ((x) ? (void)0 : stb_check_failed())
#endif
#define STB_TRUETYPE_IMPLEMENTATION
#define STBTT_STATIC
#include "stb_truetype.h"
#define STB_IMAGE_IMPLEMENTATION
#define STBI_ONLY_JPEG
#define STBI_ONLY_PNG
#define STBI_NO_STDIO
#define STB_IMAGE_STATIC
#include "stb_image.h"
#include "roboto_ttf.h"             /* build/, made by tools/embed.py from assets/Roboto-Medium.ttf */
#include "../player/radio_version.h"
#include "../player/lang.h"
#include "../player/soundcloud.h"
#ifdef _WIN32                  /* old words of the Windows headers, and names in qr3.h */
#undef near
#undef far
#endif
#include "qr3.h"
#include "../vip/genres.h"
#define GENRES RADIO_GENRES

#define W 512
#define H 1024
#define TILE_TEXELS 16384u
#define ROWS 8                      /* the most list rows a view shows (large 5, classic 7); the player answers with pages of 8 */
#define PIC_MAX 192                 /* the largest picture size pic_load scales to */
/* The now-playing card: its layer's size in pixels and its first tile on the 30 x 17 tiles of the 3840 x 2160 picture
   (centred at the top). It is drawn into the canvas's top left corner. */
#define TOAST_W 512
#define TOAST_H 256
#define TOAST_TX0 13u
#define TOAST_TY0 0u

// ---------------- canvas: premultiplied RGBA8, R in the low byte ----------------
static uint32_t g_canvas[W * H];
typedef struct { uint8_t r, g, b; } rgb;
/* The colours of the two styles; the drawing code names them by what they are in Vice. SOFT: the large view's unmarked
   text, lighter than DIM. PLATE: under the controller's signs. Ember is warm charcoal under a glow, with one
   orange and hard corners. */
typedef struct { rgb night, deep, pink, hot, orange, sun, teal, ink, dim, soft, plate; } palette;
static const palette STYLE[2] = {
    { { 20, 10, 38 }, { 44, 20, 78 }, { 255, 79, 163 }, { 255, 46, 136 }, { 255, 154, 60 }, { 255, 209, 102 }, { 45, 226, 230 },
      { 255, 243, 251 }, { 201, 179, 230 }, { 230, 218, 246 }, { 62, 46, 98 } },
    { { 30, 26, 26 }, { 58, 44, 39 }, { 255, 106, 26 }, { 255, 106, 26 }, { 255, 145, 60 }, { 255, 197, 61 }, { 255, 176, 112 },
      { 242, 240, 236 }, { 190, 181, 175 }, { 222, 214, 207 }, { 74, 60, 54 } },
};
static int g_ember;                                         /* the style; kept in MENU_CONF */
#define NIGHT (STYLE[g_ember].night)
#define DEEP (STYLE[g_ember].deep)
#define PINK (STYLE[g_ember].pink)
#define HOT (STYLE[g_ember].hot)
#define ORANGE (STYLE[g_ember].orange)
#define SUN (STYLE[g_ember].sun)
#define TEAL (STYLE[g_ember].teal)
#define INK (STYLE[g_ember].ink)
#define DIM (STYLE[g_ember].dim)
#define SOFT (STYLE[g_ember].soft)
#define PLATE (STYLE[g_ember].plate)

static void px(int x, int y, rgb c, unsigned a) {            /* source over, a = 0..255 */
    if ((unsigned)x >= W || (unsigned)y >= H || !a) return;
    uint32_t d = g_canvas[y * W + x];
    unsigned ia = 255 - a;
    unsigned r = (c.r * a + (d & 0xFF) * ia + 127) / 255, g = (c.g * a + ((d >> 8) & 0xFF) * ia + 127) / 255,
             b = (c.b * a + ((d >> 16) & 0xFF) * ia + 127) / 255, o = a + ((d >> 24) * ia + 127) / 255;
    g_canvas[y * W + x] = r | g << 8 | b << 16 | (o > 255 ? 255 : o) << 24;
}

/* A filled rectangle with rounded corners (radius 0 = square), edges smoothed over one pixel. */
static void rrect(int x0, int y0, int w, int h, int rad, rgb c, unsigned a) {
    if (g_ember && rad > 3 && !(w == h && 2 * rad >= w)) rad = 3;   /* a circle stays one */
    for (int y = 0; y < h; y++)
        for (int x = 0; x < w; x++) {
            float cov = 1;
            int cx = x < rad ? rad : x >= w - rad ? w - rad - 1 : x, cy = y < rad ? rad : y >= h - rad ? h - rad - 1 : y;
            if (cx != x && cy != y) {
                float d = sqrtf((float)((x - cx) * (x - cx) + (y - cy) * (y - cy)));
                cov = (float)rad + 0.5f - d;
                cov = cov < 0 ? 0 : cov > 1 ? 1 : cov;
            }
            px(x0 + x, y0 + y, c, (unsigned)((float)a * cov));
        }
}
static void frame(int x0, int y0, int w, int h, int rad, int t, rgb c, unsigned a, rgb in, unsigned ia) {
    rrect(x0, y0, w, h, rad, c, a);
    for (int y = t; y < h - t; y++)                         /* cut the inside out again, then fill it */
        for (int x = t; x < w - t; x++) g_canvas[(y0 + y) * W + x0 + x] = 0;
    rrect(x0 + t, y0 + t, w - 2 * t, h - 2 * t, rad > t ? rad - t : 0, in, ia);
}

/* Ember's light over the panel: one glow behind the card and the list, a redder one from the lower right corner. */
static void glow(int in) {
    static const rgb red = { 196, 48, 18 };
    for (int y = in; y < H - in; y++)
        for (int x = in; x < W - in; x++) {
            float dx = (float)(x - W / 2) / 420, dy = (float)(y - 300) / 520, a = 1 - sqrtf(dx * dx + dy * dy);
            float ex = (float)(x - W) / 420, ey = (float)(y - H) / 460, b = 1 - sqrtf(ex * ex + ey * ey);
            if (a > 0) px(x, y, HOT, (unsigned)(78 * a));
            if (b > 0) px(x, y, red, (unsigned)(96 * b));
        }
}

/* A five-pointed star of outer radius r around cx, cy, its edges smoothed by 4 x 4 samples a pixel. Drawn as a shape:
   the menu's font has no star sign. */
static void star(float cx, float cy, float r, rgb c, unsigned a) {
    float vx[10], vy[10];
    for (int i = 0; i < 10; i++) {
        float ang = -1.5707963f + (float)i * 0.62831853f, rr = i % 2 ? r * 0.42f : r;
        vx[i] = cx + rr * cosf(ang);
        vy[i] = cy + rr * sinf(ang);
    }
    for (int y = (int)(cy - r) - 1; y <= (int)(cy + r) + 1; y++)
        for (int x = (int)(cx - r) - 1; x <= (int)(cx + r) + 1; x++) {
            unsigned in = 0;
            for (int s = 0; s < 16; s++) {
                float sx = (float)x + ((float)(s % 4) + 0.5f) / 4, sy = (float)y + ((float)(s / 4) + 0.5f) / 4;
                int odd = 0;
                for (int i = 0, j = 9; i < 10; j = i++)
                    if ((vy[i] > sy) != (vy[j] > sy) && sx < (vx[j] - vx[i]) * (sy - vy[i]) / (vy[j] - vy[i]) + vx[i]) odd ^= 1;
                in += (unsigned)odd;
            }
            if (in) px(x, y, c, a * in / 16);
        }
}

// ---------------- text ----------------
static stbtt_fontinfo g_font;
static unsigned utf8(const char **s) {
    const unsigned char *p = (const unsigned char *)*s;
    unsigned c = *p++;
    if (c >= 0xF0 && p[0] && p[1] && p[2]) { c = (c & 7) << 18 | (p[0] & 63) << 12 | (p[1] & 63) << 6 | (p[2] & 63); p += 3; }
    else if (c >= 0xE0 && p[0] && p[1]) { c = (c & 15) << 12 | (p[0] & 63) << 6 | (p[1] & 63); p += 2; }
    else if (c >= 0xC0 && p[0]) { c = (c & 31) << 6 | (p[0] & 63); p += 1; }
    *s = (const char *)p;
    return c;
}
static float text_width(const char *s, float size) {
    float sc = stbtt_ScaleForPixelHeight(&g_font, size), w = 0;
    while (*s) {
        int adv, lsb;
        stbtt_GetCodepointHMetrics(&g_font, (int)utf8(&s), &adv, &lsb);
        w += (float)adv * sc;
    }
    return w;
}
/* Draws s with its top at y, only the pixels inside x0..x1, y0..y1 (end exclusive). Returns the x after the last
   glyph. */
static int text_clip(const char *s, int x, int y, float size, rgb c, unsigned a, int x0, int y0, int x1, int y1) {
    float sc = stbtt_ScaleForPixelHeight(&g_font, size), pen = (float)x;
    int asc, desc, gap;
    stbtt_GetFontVMetrics(&g_font, &asc, &desc, &gap);
    int base = y + (int)((float)asc * sc);
    while (*s) {
        int cp = (int)utf8(&s), adv, lsb, gw, gh, xo, yo;
        stbtt_GetCodepointHMetrics(&g_font, cp, &adv, &lsb);
        if (pen < (float)x1 && pen + (float)adv * sc + size >= (float)x0) {   /* a glyph wholly outside is skipped */
            unsigned char *bm = stbtt_GetCodepointBitmap(&g_font, sc, sc, cp, &gw, &gh, &xo, &yo);
            if (bm) {
                for (int j = 0; j < gh; j++)
                    for (int i = 0; i < gw; i++) {
                        int qx = (int)pen + xo + i, qy = base + yo + j;
                        if (qx >= x0 && qx < x1 && qy >= y0 && qy < y1) px(qx, qy, c, bm[j * gw + i] * a / 255);
                    }
                stbtt_FreeBitmap(bm, NULL);
            }
        }
        pen += (float)adv * sc;
    }
    return (int)pen;
}
/* Draws s with its top at y. Returns the x after the last glyph. */
static int text(const char *s, int x, int y, float size, rgb c, unsigned a) { return text_clip(s, x, y, size, c, a, 0, 0, W, H); }
/* Copies s into out, cut at a character boundary with "..." when it is wider than maxw. */
static void fit(const char *s, float size, float maxw, char *out, size_t cap) {
    snprintf(out, cap, "%s", s);
    utf8_cut(out);
    if (text_width(out, size) <= maxw) return;
    size_t n = strlen(out);
    while (n > 1) {
        do n--; while (n > 0 && ((unsigned char)out[n] & 0xC0) == 0x80);
        if (n + 4 > cap) continue;
        memcpy(out + n, "...", 4);
        if (text_width(out, size) <= maxw) return;
    }
}

/* The menu's language (src/player/lang.h) and what the settings chose: -1 the PS5's own. */
static int g_lang = L_EN, g_lang_set = -1, g_sys_lang = -1;
#define T(key) tr_in(g_lang, key)
/* Fixed texts the layout had to shorten or let overlap: the host preview checks every language for none. */
static int g_ui_cut;
static const char *g_ui_what;                               /* the last of them */
/* The largest size up to `size`, in half pixels down to `min`, at which s is at most maxw wide. A text that does not
   fit at min counts in g_ui_cut. */
static float fit_size(const char *s, float size, float maxw, float min) {
    while (size > min && text_width(s, size) > maxw) size -= 0.5f;
    if (text_width(s, size) > maxw) { g_ui_cut++; g_ui_what = s; }
    return size;
}
/* The player's answer to an add (src/vip/directory.c writes the English texts of T_ADDED, T_ALREADY, T_FULL and
   T_NOT_WRITTEN) in the menu's language; any other answer (why a station failed its check) as it came. */
static void added_msg(const char *r, char *out, size_t cap) {
    static const int known[] = { T_ADDED, T_ALREADY, T_FULL, T_NOT_WRITTEN };
    for (size_t i = 0; i < sizeof known / sizeof *known; i++) {
        const char *en = tr_in(L_EN, known[i]), *at = strstr(en, "%s");
        size_t pre = at ? (size_t)(at - en) : strlen(en), post = at ? strlen(at + 2) : 0, n = strlen(r);
        if (at ? n <= pre + post || strncmp(r, en, pre) || strcmp(r + n - post, at + 2) : strcmp(r, en)) continue;
        char name[100];
        snprintf(name, sizeof name, "%.*s", at ? (int)(n - pre - post) : 0, r + pre);
        utf8_cut(name);
        tr_fmt(out, cap, T(known[i]), name);
        return;
    }
    tr_fmt(out, cap, "%s", r);
}
/* fit() for a fixed text of the menu: a shortening counts in g_ui_cut. */
static void fit_ui(const char *s, float size, float maxw, char *out, size_t cap) {
    if (text_width(s, size) > maxw) { g_ui_cut++; g_ui_what = s; }
    fit(s, size, maxw, out, cap);
}

/* A text wider than its room moves through it: still at the start, then MQ_STEP_PX to the left every MQ_STEP_MS until
   its end shows, still again, then back to the start. Each step changes only the pixels inside the text's room, so
   the picture sends only the tiles under it; a step sends at most MQ_STEP_TILES colour tiles, a room over more tiles
   steps less often, at most MQ_TILES_S colour tiles a second, and further each time to keep the pace. What moves:
   the marked row's lines, else the on-air card's title; any other text that does not fit ends in "...". The marked
   row's two lines move on the same tick; when both together cover more than MQ_STEP_TILES tiles they take turns, one
   line a step. mq_tick (main loop) moves them; a step waits while a picture is still being sent, since sending one
   blocks the loop. */
#define MQ_STEP_PX 12               /* pixels a step */
#define MQ_STEP_MS 333              /* the shortest time between two steps */
#define MQ_TILES_S 12               /* colour tiles a second the movement may send */
#define MQ_STEP_TILES 4             /* colour tiles a step may send */
#define MQ_PAUSE_MS 1500            /* still at the start and at the end */
enum { MQ_AIR, MQ_ROW, MQ_ROW2, MQ_SLOTS };   /* the card's title; the marked row's first and second line */
#define MQ_ROWS (1 << MQ_ROW | 1 << MQ_ROW2)
static struct {
    uint32_t key[MQ_SLOTS];         /* each slot's text and place; another one starts every line again from the start */
    int off[MQ_SLOTS], over[MQ_SLOTS], tiles[MQ_SLOTS];
    int phase, turn, moved;         /* phase 0: still at the start, 1: moving, 2: still at the end; moved: the last step's tiles */
    int seen, was;                  /* the slots whose text did not fit, in the draw under way and in the last one */
    uint64_t now, next;             /* now: set by the caller before a draw; next: when the next step is due */
} g_mq;
static int mq_every(void) {          /* ms between two steps of the moving text */
    int per = g_mq.moved * 1000 / MQ_TILES_S;
    return per > MQ_STEP_MS ? per : MQ_STEP_MS;
}
static void mq_restart(void) {
    memset(g_mq.off, 0, sizeof g_mq.off);
    g_mq.phase = 0;
    g_mq.next = g_mq.now + MQ_PAUSE_MS;
}
/* Moves the text one step when one is due. Returns 1 when the picture must be drawn again. */
static int mq_tick(uint64_t now) {
    int act = g_mq.seen & (g_mq.seen & MQ_ROWS ? MQ_ROWS : 1 << MQ_AIR), mov = 0, tiles = 0;   /* seen: the last draw's */
    g_mq.now = now;
    if (!act || now < g_mq.next) return 0;
    if (g_mq.phase == 2) { mq_restart(); return 1; }
    for (int s = 0; s < MQ_SLOTS; s++) if (act & 1 << s && g_mq.off[s] < g_mq.over[s]) { mov |= 1 << s; tiles += g_mq.tiles[s]; }
    if (tiles > MQ_STEP_TILES && mov == MQ_ROWS) {      /* both lines would send too much: one of them this step */
        int s = g_mq.turn++ % 2 ? MQ_ROW2 : MQ_ROW;
        mov = 1 << s;
        tiles = g_mq.tiles[s];
    }
    g_mq.moved = tiles;
    int every = mq_every(), done = 1;
    g_mq.phase = 1;
    for (int s = 0; s < MQ_SLOTS; s++) {
        if (mov & 1 << s) g_mq.off[s] += MQ_STEP_PX * every / MQ_STEP_MS;
        if (g_mq.off[s] > g_mq.over[s]) g_mq.off[s] = g_mq.over[s];
        if (act & 1 << s && g_mq.off[s] < g_mq.over[s]) done = 0;
    }
    if (done) { g_mq.phase = 2; g_mq.next = now + MQ_PAUSE_MS; }
    else g_mq.next = now + (uint64_t)every;
    return 1;
}
/* s at x, y in a room maxw wide: whole, moving (slot) or shortened. */
static void scroll_text(int slot, const char *s, int x, int y, float size, int maxw, rgb c, unsigned a) {
    char t[300];
    float w = text_width(s, size);
    if (w <= (float)maxw) { text(s, x, y, size, c, a); return; }
    g_mq.seen |= 1 << slot;
    if (slot == MQ_AIR && (g_mq.was & MQ_ROWS)) { fit(s, size, (float)maxw, t, sizeof t); text(t, x, y, size, c, a); return; }
    uint32_t key = 2166136261u ^ (uint32_t)slot ^ (uint32_t)x << 8 ^ (uint32_t)y << 20;
    for (const char *p = s; *p; p++) key = (key ^ (unsigned char)*p) * 16777619u;
    if (key != g_mq.key[slot]) { g_mq.key[slot] = key; mq_restart(); }
    int y0 = y - 1, y1 = y + (int)size, x1 = x + maxw;   /* the room: a step changes nothing outside it */
    g_mq.over[slot] = (int)ceilf(w) - maxw;
    g_mq.tiles[slot] = ((x1 - 1) / 128 - x / 128 + 1) * ((y1 - 1) / 128 - y0 / 128 + 1);
    text_clip(s, x - g_mq.off[slot], y, size, c, a, x, y0, x1, y1);
}

// ---------------- pictures ----------------
typedef struct { char name[256]; const char *dir; int size, ok; uint32_t *px; } pic;
static char g_covers[256] = RADIO_DATA "/covers", g_icons[256] = RADIO_DATA "/icons";
static char g_xcovers[256] = RADIO_DATA "/xcovers";        /* covers of tracks that are not in the lists: looked at after g_covers */
static char g_mcovers[256] = RADIO_DATA "/mcovers";       /* a music folder's picture, copied for each of its files */
static char g_cache[256] = RADIO_DATA "/dircache";        /* the directory's station logos the player keeps */

static void file_name(char *s) {                            /* the same replacements the player makes for file names */
    for (; *s; s++)
        if (*s == '/' || *s == '\\' || *s == ':' || *s == '*' || *s == '?' || *s == '"' || *s == '<' || *s == '>' || *s == '|') *s = '_';
}
/* Loads <dir>/<name>.jpg (or .png) scaled to size x size into p, unless p already holds it. */
static void pic_load(pic *p, const char *dir, const char *name, int size) {
    /* a picture that was missing is looked for again: a station's may arrive while the menu runs */
    if (p->size == size && p->dir == dir && !strcmp(p->name, name) && p->ok) return;
    p->dir = dir;
    snprintf(p->name, sizeof p->name, "%s", name);
    p->size = size;
    p->ok = 0;
    if (size > PIC_MAX) size = p->size = PIC_MAX;
    if (!p->px && !(p->px = malloc(PIC_MAX * PIC_MAX * 4))) return;
    char safe[256], path[600];
    snprintf(safe, sizeof safe, "%s", name);
    file_name(safe);
    static const char *const ext[] = { ".jpg", ".png" };
    for (int e = 0; name[0] && e < (dir == g_covers ? 3 : 2) && !p->ok; e++) {
        snprintf(path, sizeof path, "%s/%s%s", e < 2 ? dir : g_xcovers, safe, ext[e % 2]);
        FILE *f = fopen(path, "rb");
        if (!f) continue;
        fseek(f, 0, SEEK_END);
        long n = ftell(f);
        fseek(f, 0, SEEK_SET);
        unsigned char *raw = n > 0 && n < (8 << 20) ? malloc((size_t)n) : NULL;
        int w = 0, h = 0, ch = 0;
        unsigned char *img = raw && fread(raw, 1, (size_t)n, f) == (size_t)n ? stbi_load_from_memory(raw, (int)n, &w, &h, &ch, 3) : NULL;
        fclose(f);
        free(raw);
        if (!img) continue;
        int side = w < h ? w : h, ox = (w - side) / 2, oy = (h - side) / 2;   /* centre square, box filter down */
        for (int y = 0; y < size; y++)
            for (int x = 0; x < size; x++) {
                int x0 = ox + x * side / size, x1 = ox + (x + 1) * side / size, y0 = oy + y * side / size, y1 = oy + (y + 1) * side / size;
                if (x1 <= x0) x1 = x0 + 1;
                if (y1 <= y0) y1 = y0 + 1;
                unsigned r = 0, g = 0, b = 0, cnt = 0;
                for (int yy = y0; yy < y1; yy++)
                    for (int xx = x0; xx < x1; xx++) { const unsigned char *q = img + (yy * w + xx) * 3; r += q[0]; g += q[1]; b += q[2]; cnt++; }
                p->px[y * size + x] = (r / cnt) | (g / cnt) << 8 | (b / cnt) << 16;
            }
        stbi_image_free(img);
        p->ok = 1;
    }
}
/* The picture with rounded corners, or a placeholder tile when there is none. */
static void pic_draw(const pic *p, int x0, int y0, int size, int rad, rgb fallback) {
    if (g_ember && rad > 3) rad = 3;
    for (int y = 0; y < size; y++)
        for (int x = 0; x < size; x++) {
            int cx = x < rad ? rad : x >= size - rad ? size - rad - 1 : x, cy = y < rad ? rad : y >= size - rad ? size - rad - 1 : y;
            float cov = 1;
            if (cx != x && cy != y) {
                cov = (float)rad + 0.5f - sqrtf((float)((x - cx) * (x - cx) + (y - cy) * (y - cy)));
                cov = cov < 0 ? 0 : cov > 1 ? 1 : cov;
            }
            rgb c = fallback;
            if (p && p->ok && p->size == size) { uint32_t v = p->px[y * size + x]; c.r = v & 0xFF; c.g = (v >> 8) & 0xFF; c.b = (v >> 16) & 0xFF; }
            px(x0 + x, y0 + y, c, (unsigned)(255.0f * cov));
        }
    if (!p || !p->ok) {                                      /* placeholder: three bars */
        int u = size / 8;
        rrect(x0 + 2 * u, y0 + 4 * u, u, 2 * u, 2, INK, 200);
        rrect(x0 + 7 * u / 2, y0 + 2 * u, u, 4 * u, 2, INK, 200);
        rrect(x0 + 5 * u, y0 + 3 * u, u, 3 * u, 2, INK, 200);
    }
}

// ---------------- what the menu shows ----------------
typedef struct {
    char now[200]; int paused, audible, offline, vol, volfoot, elapsed, dur;   /* vol: the one that counts now; volfoot: it is the on-foot one */
    char cats[RADIO_MAX_STATIONS + 1][48]; int ncat, cat, mus;   /* mus: the player's folder of MP3 files, -1 without one */
    int onrow, tab;                                         /* the tab row has the keys; 0 = SoundCloud, 1 = stations */
    int keys, ksel, kwait; char knote[120];                 /* in them the page of keys (PC); its row, waiting for a key, what came of it */
    int opt, osel, o_vol, o_fvol, o_foot, o_notify, o_shuffle;   /* the settings panel is up; its row; the player's values */
    int web; char addr[64];                                 /* the address panel is up; the web page's address */
    int bview, bsel, boff, bstate;                          /* Browse: 1 = stations (else genres), the genre's row, page offset, 0 asking / 1 there / 2 no answer */
    char btag[40], bmsg[100], rgenre[ROWS][24];             /* its genre, what the last add or listen said, each station's genre */
    char rkey[ROWS][12]; int country, counts[17];           /* each station's logo file; the country picked; stations per genre */
    char names[ROWS][256]; int nnames, first, total, cur;   /* the page of the list that is loaded */
    char sub[ROWS][96];                                     /* the second line: a station's genre, a track's artist */
    char nart[96], nttl[200], nkey[200];                    /* SoundCloud: what plays, artist and title; nkey: whose they are */
    int fresh;                                              /* nothing was added yet: no station, no track, no music */
    int scsrc, nsrc;                                        /* SoundCloud: the source shown (0 all), the sources there are */
    char scname[96];                                        /* its name */
    int ext;                                                /* what plays is in no folder: found on SoundCloud */
    int xview, xsel, xn, xq, xstate; char query[200];       /* Search: 0 its first page, 1 what comes next, 2 played before, 3 what was found; the row
                                                               to go back to; tracks found, waiting; 1 asking, -1 no answer; what for */
    int find, fkey; char ftext[500];                        /* the letters are up; the marked one; what is typed */
    int ooff, o_rep, o_sim, o_bass, o_speed, o_rev, o_fade; /* settings: the first row shown; more of the player's values */
    int qf[ROWS], qn[ROWS];                                 /* the favourites: each row's folder and entry in it */
    int sel;                                                /* selected track, index in the list */
    int mview, mgsel;                                       /* Music: 0 all, 1..4 by MVIEWS; the group's row to go back to */
    char mgroup[128];                                       /* Music: the open group, "" for the list of groups */
    char pkey[ROWS][256];                                   /* Music: each row's picture (a group shows its first entry's) */
    int idx[ROWS];                                          /* Music in a group: each row's entry in the music folder */
    int fav[ROWS], kind[ROWS];                              /* each row is a favourite; in the favourites: 0 SoundCloud, 1 station, 2 music */
    int catfav[RADIO_MAX_STATIONS + 1], infavs;             /* each folder is a favourite; the favourites play */
} view;
/* The tabs in their order on screen: the favourites, then SoundCloud, the stations, Browse and Music. g_v.tab numbers
   them 0 SoundCloud, 1 stations, 2 Browse, 3 Music, 4 the favourites, 5 the search in all of SoundCloud (first on screen). */
enum { TAB_FAV = 4, TAB_FIND = 5, TABS = 6 };
static const int TAB_ORDER[TABS] = { TAB_FIND, TAB_FAV, 0, 1, 2, 3 };
static const char *const XLIST[4] = { "found", "queue", "recent", "found" };   /* the player's names of its lists, by xview */
/* The views of the Music tab; the player calls their kinds folder, artist, album, genre (MKINDS, player.c). */
static const int MVIEWS[6] = { T_ALL, T_FOLDERS, T_ARTISTS, T_ALBUMS, T_GENRES, T_PLAYLISTS };
static view g_v;
/* The search's first page: the search itself, what it found (a list of its own, once there was one), what comes next,
   played before, the pages that add content. A row's id is the xview it opens. */
enum { X_FIND, X_QUEUE, X_RECENT, X_FOUND, X_ADD };
static int found_row(void) { return g_v.query[0] || g_v.xn > 0; }
#define FIND_HEAD (4 + found_row())
static int head_id(int k) { static const char id[] = { X_FIND, X_FOUND, X_QUEUE, X_RECENT, X_ADD }; return id[k && !found_row() ? k + 1 : k]; }
static pic g_now_pic, g_row_pic[ROWS];

/* Where things go in the two views. The classic view has a header and a key legend and shows seven rows; the large
   view drops both and spends the room on five rows with larger type and pictures and a more opaque panel, so the
   menu reads on a television across the room. Sizes are pixels of the 512 x 1024 canvas, shown 1:1 on the 4K
   picture. */
typedef struct {
    unsigned bg_a;                                          /* the panel's opacity */
    int card_x, card_y, card_h, card_rad; unsigned card_a;  /* the on-air card */
    int cpic, cpic_x, cpic_y, cpic_rad, ctx;                /* its picture; where its text starts */
    int clabel, clabel_y, ctitle, ctitle_y, ctitle_lh, ctime, ctime_y;
    int tab_x, tab_y, tab, tab_pad, tab_h;                  /* the tab chips */
    int rows, row_h, list_y, sel_rad, sel_inset;            /* the list; the marked row's plate and its accent */
    int pic, pic_x, pic_dy, pic_rad, tx;                    /* each row's picture, where its text starts */
    int title, title_dy, sub, sub_dy; unsigned sub_a;       /* its two lines */
    int eq, eq_dy, play_pad;                                /* the playing marks (scale in tenths), room kept for them */
    int empty;                                              /* the text of an empty list */
    int ohead, ohead_y, orow_h, oname, oname_dy, obar_dy, obar_h, onote, onote_dy; unsigned onote_a;   /* settings */
} layout;
#ifdef _WIN32
#define OROW_H 72                                           /* the key line is higher there */
#else
#define OROW_H 74
#endif
static const layout CLASSIC = {
    236, 20, 124, 132, 18, 235, 104, 34, 138, 14, 154, 17, 140, 26, 164, 32, 17, 228,
    24, 276, 20, 12, 32, 7, 77, 326, 14, 10, 58, 30, 6, 9, 104, 23, 7, 18, 39, 150, 10, 22, 64, 22,
    20, 284, 67, 21, 8, 43, 6, 15, 36, 200,
}, LARGE = {
    250, 16, 16, 184, 22, 255, 136, 32, 32, 18, 186, 22, 28, 34, 56, 38, 22, 148,
    16, 214, 24, 14, 42, 5, 128, 270, 20, 22, 104, 26, 12, 16, 146, 34, 20, 24, 66, 255, 14, 43, 90, 28,
    26, 220, OROW_H, 28, 10, 48, 10, 20, 44, 255,  /* nine settings rows end above the key line (hint_line) */
};
/* Every text that may move stays inside one row of tiles, so that a step of it sends few tiles (marquee_ok): the
   large on-air card's second line ends at 128 (56 + 38 + 34), the large rows' two lines share one row of tiles, and
   the classic rows (77 apart from 326, lines at 7 and 39) cross no multiple of 128 with either line. */
static int g_large = 1;                                     /* the view the menu shows; kept in MENU_CONF */
static int g_card_small;                                    /* the now-playing card's size; kept in MENU_CONF */
#define LY (g_large ? &LARGE : &CLASSIC)
#define MENU_CONF RADIO_MENU_CONF                           /* the menu's own settings: one key=value per line */
/* The value of `key` ("large=") in a settings file's text, `dflt` when it is missing: 1 unless it starts with 0 or
   with `off` (e.g. "small"). */
static int conf_flag(const char *s, const char *key, const char *off, int dflt) {
    size_t k = strlen(key);
    for (const char *p = s; p && *p; p = strchr(p, '\n') ? strchr(p, '\n') + 1 : NULL)
        if (!strncmp(p, key, k)) return p[k] != '0' && strncmp(p + k, off, strlen(off));
    return dflt;
}
static int conf_large(const char *s) { return conf_flag(s, "large=", "0", 1); }
static int conf_card_small(const char *s) { return !conf_flag(s, "card=", "small", 1); }
#ifdef _WIN32
static int g_phone_look;                                    /* the menu as a phone; in MENU_CONF. Opened from the game's phone it is on that one's screen */
#endif
static int g_as_phone;                                      /* now: the phone has the edges */
static int conf_ember(const char *s) { return !conf_flag(s, "style=", "ember", 1); }

/* A pill with s in it: pad pixels left and right of the text, h tall. */
static void pill(const char *s, int x, int y, float size, int pad, int h, rgb bg, unsigned ba, rgb fg, int *x_after) {
    int w = (int)text_width(s, size) + 2 * pad;
    rrect(x, y, w, h, h / 2, bg, ba);
    text(s, x + pad, y + (h - (int)size) / 2 - 1, size, fg, 255);
    if (x_after) *x_after = x + w + 8;
}
static void chip(const char *s, int x, int y, float size, rgb bg, unsigned ba, rgb fg, int *x_after) {
    pill(s, x, y, size, 12, (int)size + 12, bg, ba, fg, x_after);
}

/* The key legend. A face button is a round plate with its symbol in the colour it has on the pad; every other key
   is a light plate with its name. What the key does stands behind it. Each call moves *x behind its entry. */
static void line(int x0, int y0, int x1, int y1, rgb c) {
    int dx = x1 - x0, dy = y1 - y0, n = abs(dx) > abs(dy) ? abs(dx) : abs(dy);
    for (int i = 0; i <= n; i++) {
        int x = x0 + (n ? dx * i / n : 0), y = y0 + (n ? dy * i / n : 0);
        px(x, y, c, 255); px(x + 1, y, c, 255); px(x, y + 1, c, 255); px(x + 1, y + 1, c, 255);
    }
}
enum { K_CROSS, K_CIRCLE, K_TRIANGLE, K_SQUARE };
/* Whose keys the menu names. Always the PS5's there; on the PC those of what the player used last (src/pc/ingame.h). */
enum { DEV_PS, DEV_XBOX, DEV_KEYS };
static int g_dev;
static int g_no_seek;                                       /* L2 and R2 are gas and brake (PC, in a vehicle) */
static const char *const FACE_KEY[4] = { "Enter", "Esc", "F", "X" };
#if defined(_WIN32) && !defined(HOST)
#include "../pc/phone.h"
#include "../pc/ingame.h"
#elif defined(_WIN32)                                       /* the preview has no keyboard to ask */
enum { KEY_MENU, KEY_BACK, KEY_FORWARD, KEY_SOURCE, KEY_QUIETER, KEY_LOUDER, KEY_COUNT };
static int phone_ready(void) { return 1; }
static const char *ingame_key(int i) { static const char *const k[] = { "POS1", ",", ".", "9", "-", "+" }; return k[i]; }
#endif
#ifdef _WIN32
#define WEB_KEYS "Touchpad", "LS+RS"                        /* the game opens its map with the touchpad and View: both sticks */
#else
#define WEB_KEYS "Touchpad", "View"
#endif
static const char *key_label(const char *key) {
    static const char *const t[][3] = { { "OPT", "Menu", "9" }, { "L1 R1", "LB RB", "Q E" }, { "L2 R2", "LT RT", ", ." },
                                        { "L3 R3", "LS RS", "- +" }, { WEB_KEYS, "P" } };
#ifdef _WIN32
    static char two[120];                                   /* the keys the player may have changed */
    int k = g_dev != DEV_KEYS ? -1 : !strcmp(key, "OPT") ? KEY_SOURCE : !strcmp(key, "L2 R2") ? KEY_BACK : !strcmp(key, "L3 R3") ? KEY_QUIETER : -1;
    if (k == KEY_SOURCE) return ingame_key(k);
    if (k >= 0) { snprintf(two, sizeof two, "%s %s", ingame_key(k), ingame_key(k + 1)); return two; }
#endif
#ifdef _WIN32
    if (g_dev == DEV_PS && !strcmp(key, "Touchpad")) return "L3+R3";
#endif
    for (size_t i = 0; i < sizeof t / sizeof *t; i++) if (!strcmp(key, t[i][0])) return t[i][g_dev];
    return key;
}
static void key_name_at(const char *key, const char *what, int *x, int y, int p, float ts);
/* p: the plate's side (28 in the key legend), ts: the size of the text behind it. */
static void key_face_at(int kind, const char *what, int *x, int y, int p, float ts) {
    if (g_dev == DEV_KEYS) { key_name_at(FACE_KEY[kind], what, x, y, p, ts); return; }
    static const rgb col[4] = { { 124, 178, 232 }, { 255, 102, 102 }, { 64, 226, 160 }, { 255, 105, 248 } };
    const rgb plate = PLATE;
#define KS(v) ((v) * p / 28)
    int cx = *x + p / 2, cy = y + p / 2;
    rgb c = col[kind];
    rrect(*x, y, p, p, p / 2, plate, 255);
    if (g_dev == DEV_XBOX) {
        static const rgb xc[4] = { { 120, 220, 110 }, { 255, 102, 102 }, { 255, 209, 72 }, { 110, 170, 255 } };
        const char *n = &"A\0B\0Y\0X"[2 * kind];
        text(n, cx - (int)(text_width(n, ts) / 2 + 0.5f), cy - (int)ts / 2, ts, xc[kind], 255);
        kind = -1;
    }
    if (kind == K_CROSS) { line(cx - KS(6), cy - KS(6), cx + KS(5), cy + KS(5), c); line(cx - KS(6), cy + KS(5), cx + KS(5), cy - KS(6), c); }
    if (kind == K_CIRCLE) { rrect(cx - KS(8), cy - KS(8), KS(16), KS(16), KS(8), c, 255); rrect(cx - KS(6), cy - KS(6), KS(12), KS(12), KS(6), plate, 255); }
    if (kind == K_SQUARE) { rrect(cx - KS(7), cy - KS(7), KS(14), KS(14), 2, c, 255); rrect(cx - KS(5), cy - KS(5), KS(10), KS(10), 1, plate, 255); }
    if (kind == K_TRIANGLE) {
        line(cx - 1, cy - KS(8), cx - KS(8), cy + KS(5), c); line(cx - 1, cy - KS(8), cx + KS(6), cy + KS(5), c);
        line(cx - KS(8), cy + KS(5), cx + KS(6), cy + KS(5), c);
    }
#undef KS
    *x = text(what, *x + p + 6, y + (p - (int)ts) / 2, ts, INK, 255) + 14;
}
static void key_face(int kind, const char *what, int *x, int y) { key_face_at(kind, what, x, y, 28, 17); }
static void key_name_at(const char *key, const char *what, int *x, int y, int p, float ts) {
    static const rgb plate = { 214, 214, 226 };
    pill(key_label(key), *x, y, ts - 1, p * 3 / 7, p, plate, 255, NIGHT, x);
    *x = text(what, *x - 2, y + (p - (int)ts) / 2, ts, INK, 255) + 14;
}
static void key_name(const char *key, const char *what, int *x, int y) { key_name_at(key, what, x, y, 28, 17); }
/* A named key inside its text: `what` holds %s where the plate goes ("Press %s: Volume", "%s drücken: Lautstärke"). */
static void key_press_at(const char *key, const char *what, int *x, int y, int p, float ts) {
    static const rgb plate = { 214, 214, 226 };
    char before[96];
    const char *at = strstr(what, "%s"), *after = at ? at + 2 : "";
    snprintf(before, sizeof before, "%.*s", at ? (int)(at - what) : (int)strlen(what), what);
    int ty = y + (p - (int)ts) / 2;
    if (before[0]) *x = text(before, *x, ty, ts, INK, 255) + 2;
    pill(key_label(key), *x, y, ts - 1, p * 3 / 7, p, plate, 255, NIGHT, x);
    *x = text(after, *x - 6, ty, ts, INK, 255) + 14;
}
/* One entry of a key legend: a face button (kind >= 0), a named key before its text, or (press) inside it. */
typedef struct { int kind; const char *key, *what; int press; } legend_key;
static int legend_width(const legend_key *k, int p, float ts) {
    int tw = (int)text_width(k->what, ts), pw = (int)text_width(k->kind >= 0 ? FACE_KEY[k->kind] : key_label(k->key), ts - 1) + 2 * (p * 3 / 7);
    if (k->kind >= 0 && g_dev != DEV_KEYS) return p + 6 + tw + 14;
    if (!k->press) return pw + 8 - 2 + tw + 14;
    return (int)text_width(k->what, ts) - (int)text_width("%s", ts) + 2 + pw + 8 - 6 + 14;
}
static void legend_draw(const legend_key *k, int *x, int y, int p, float ts) {
    if (k->kind >= 0) key_face_at(k->kind, k->what, x, y, p, ts);
    else if (k->press) key_press_at(k->key, k->what, x, y, p, ts);
    else key_name_at(k->key, k->what, x, y, p, ts);
}

/* The sixteen genres of the Browse tab and their colours: as far apart as the colour circle allows, every 22.5
   degrees, strong and soft in turn, handed out seven steps at a time (the web page uses the same). Any other genre
   gets a paler colour from its name. */
static rgb hsl(float h, float s, float l) {
    float c = (1 - fabsf(2 * l - 1)) * s, hp = h / 60, x = c * (1 - fabsf(fmodf(hp, 2) - 1)), r = 0, g = 0, b = 0, m = l - c / 2;
    switch ((int)hp % 6) {
    case 0: r = c; g = x; break;
    case 1: r = x; g = c; break;
    case 2: g = c; b = x; break;
    case 3: g = x; b = c; break;
    case 4: r = x; b = c; break;
    default: r = c; b = x;
    }
    rgb o = { (uint8_t)((r + m) * 255), (uint8_t)((g + m) * 255), (uint8_t)((b + m) * 255) };
    return o;
}
static rgb genre_rgb(const char *genre) {
    static const char *const alias[][2] = { { "dnb", "drum and bass" }, { "drum & bass", "drum and bass" }, { "drum'n'bass", "drum and bass" },
                                            { "info", "news" }, { "hiphop", "hip hop" }, { "electro", "electronic" }, { "chill", "chillout" } };
    char t[48];
    size_t n = 0;
    for (; genre[n] && n < sizeof t - 1; n++) t[n] = genre[n] >= 'A' && genre[n] <= 'Z' ? (char)(genre[n] + 32) : genre[n];
    t[n] = 0;
    if (!t[0]) return TEAL;
    const char *g = t;
    for (size_t i = 0; i < sizeof alias / sizeof *alias; i++) if (!strcmp(t, alias[i][0])) g = alias[i][1];
    for (int i = 0; i < 16; i++)
        if (!strcmp(g, GENRES[i])) { int k = i * 7 % 16; return hsl((float)k * 22.5f, k % 2 ? 0.62f : 0.90f, k % 2 ? 0.62f : 0.70f); }
    uint32_t h = 0;
    for (const char *p = g; *p; p++) h = h * 31 + (unsigned char)*p;
    return hsl((float)(h % 360), 0.45f, 0.70f);
}


/* A magnifying glass, r its ring's radius. */
static void glass(float cx, float cy, float r, rgb c) {
    float w = r * 0.32f < 1.3f ? 1.3f : r * 0.32f;
    cx -= r * 0.25f; cy -= r * 0.25f;
    for (int y = (int)(cy - r - 2); y <= (int)(cy + 2 * r + 2); y++)
        for (int x = (int)(cx - r - 2); x <= (int)(cx + 2 * r + 2); x++) {
            float dx = (float)x + 0.5f - cx, dy = (float)y + 0.5f - cy, t = (dx + dy) / 2;
            float ring = fabsf(sqrtf(dx * dx + dy * dy) - r), on = t < r * 0.72f ? r * 0.72f : t > r * 1.35f ? r * 1.35f : t;
            float hand = sqrtf((dx - on) * (dx - on) + (dy - on) * (dy - on)) - w * 0.25f, d = ring < hand ? ring : hand, a = w / 2 + 0.5f - d;
            if (a > 0) px(x, y, c, a > 1 ? 255 : (unsigned)(a * 255));
        }
}

/* s split for two lines into a and b: a as much as fits, broken at a space; b the rest ("" when a holds it all).
   Returns 1 when both lines fit whole. */
static int split2(const char *s, float size, float maxw, char *a, char *b, size_t cap) {
    snprintf(a, cap, "%s", s);
    b[0] = 0;
    if (text_width(a, size) <= maxw) return 1;
    size_t cut = strlen(a);
    while (cut > 0 && (a[cut] != ' ' || text_width((a[cut] = 0, a), size) > maxw)) { a[cut] = s[cut]; cut--; }
    if (cut > 0) snprintf(b, cap, "%s", s + cut + 1); else snprintf(a, cap, "%s", s);
    return text_width(a, size) <= maxw && text_width(b, size) <= maxw;
}
/* s on up to two lines, broken at a space; a line that does not fit is shortened, or with slot >= 0 moves through
   (scroll_text). Returns the number of lines. */
static int two_lines(int slot, const char *s, int x, int y, float size, int lh, float maxw, rgb c) {
    char a[300], b[300], t[300];
    split2(s, size, maxw, a, b, sizeof a);
    for (int i = 0; i < (b[0] ? 2 : 1); i++) {
        const char *l = i ? b : a;
        if (slot >= 0) { scroll_text(slot, l, x, y + i * lh, size, (int)maxw, c, 255); continue; }
        fit(l, size, maxw, t, sizeof t);
        text(t, x, y + i * lh, size, c, 255);
    }
    return b[0] ? 2 : 1;
}

static void clock_text(int s, int hours, char *o, size_t cap) {
    if (hours) snprintf(o, cap, "%d:%02d:%02d", s / 3600, s / 60 % 60, s % 60);
    else snprintf(o, cap, "%d:%02d", s / 60, s % 60);
}
/* The loudness over a SoundCloud track, SC_WAVE values from 0 to 100 (sc_wave): <data>/waves/<name>.json, there a moment
   after the track started. */
static char g_waves[256] = RADIO_DATA "/waves";
static struct { char name[256]; int n; unsigned char v[SC_WAVE]; } g_wave;
static void wave_load(const char *name) {
    if (g_wave.n && !strcmp(g_wave.name, name)) return;
    char safe[256], path[600], t[SC_WAVE * 4 + 8] = "";
    snprintf(g_wave.name, sizeof g_wave.name, "%s", name);
    snprintf(safe, sizeof safe, "%s", name);
    file_name(safe);
    snprintf(path, sizeof path, "%s/%s.json", g_waves, safe);
    g_wave.n = 0;
    FILE *f = fopen(path, "r");
    if (!f) return;
    t[fread(t, 1, sizeof t - 1, f)] = 0;
    fclose(f);
    int n = 0;
    for (char *p = t; n < SC_WAVE && (*p == '[' || *p == ',');) {
        long v = strtol(p + 1, &p, 10);
        g_wave.v[n++] = (unsigned char)(v < 0 ? 0 : v > 100 ? 100 : v);
    }
    g_wave.n = n == SC_WAVE ? n : 0;
}
/* The card's bar on the picture, for the mouse: x0, x1, y0, y1, no width while there is none; the second it points at, or -1. */
static int g_bar[4], g_hover = -1;
/* It in place of the bar, bars of 3 pixels: up from the line 7/10 down, their reflection below it. */
static void wave_draw(int x0, int x1, int y, int h, int el, int dur) {
    int n = (x1 - x0 + 1) / 4, mid = h * 7 / 10, top = 1;
    for (int i = 0; i < SC_WAVE; i++) if (g_wave.v[i] > top) top = g_wave.v[i];
    for (int i = 0; i < n; i++) {
        int on = (2L * i + 1) * dur <= 2L * n * el, way = !on && (2L * i + 1) * dur <= 2L * n * g_hover;   /* way: up to where a click goes */
        float v = powf((float)g_wave.v[(2 * i + 1) * SC_WAVE / (2 * n)] / (float)top, 1.8f);   /* loud music is nearly level: the difference drawn larger */
        int up = (int)(v * (float)mid + 0.5f), down = (int)(v * (float)(h - mid - 1) + 0.5f);
        if (up < 2) up = 2;
        rrect(x0 + i * 4, y + mid - up, 3, up, 0, on ? PINK : way ? SUN : INK, on ? 255 : way ? 200 : 110);
        rrect(x0 + i * 4, y + mid + 1, 3, down, 0, on ? PINK : way ? SUN : INK, on ? 110 : way ? 80 : 45);
    }
}
/* The elapsed time, a bar, the length, from x0 to x1; the text's top at y. The bar starts behind room for the length
   and the digits have one width, so the bar stays in place while the time runs. mark: a small play triangle first.
   wave: so many pixels high, the loudness instead of the bar; 0 the bar. */
static void progress(int x0, int x1, int y, float size, int el, int dur, rgb track, int mark, int wave) {
    char a[16], b[16];
    int hours = dur >= 3600, gap = (int)(size * 0.6f), bh = (int)(size / 3), by = y + (int)(size * 0.5f) - bh / 2;
    el = el < 0 ? 0 : el > dur ? dur : el;
    clock_text(el, hours, a, sizeof a);
    clock_text(dur, hours, b, sizeof b);
    if (mark) {                                             /* pointing right, as tall as the digits */
        int th = (int)(size * 0.62f), mw = th * 3 / 4, cy = y + (int)(size * 0.5f);
        for (int c = 0; c < mw; c++) {
            int half = th / 2 * (mw - c) / mw;
            rrect(x0 + c, cy - half, 1, 2 * half + 1, 0, PINK, 255);
        }
        x0 += mw + gap;
    }
    int tw = (int)text_width(b, size), bx0 = x0 + tw + gap, bx1 = x1 - tw - gap;
    text(a, x0, y, size, INK, 255);
    text(b, x1 - tw, y, size, DIM, 255);
    if (bx1 - bx0 < 2 * bh) return;
    if (!mark) { int half = wave ? wave / 2 + 4 : 14, cy = y + (int)(size * 0.5f); g_bar[0] = bx0; g_bar[1] = bx1; g_bar[2] = cy - half; g_bar[3] = cy + half; }
    if (wave) { wave_draw(bx0, bx1, y + (int)(size * 0.5f) - wave / 2, wave, el, dur); return; }
    rrect(bx0, by, bx1 - bx0, bh, bh / 2, track, 255);
    int w = (int)((long)(bx1 - bx0) * el / dur);
    if (w >= bh) rrect(bx0, by, w, bh, bh / 2, PINK, 255);
}

/* The on-air card: what plays, its picture, its state, the volume and the time. */
static void on_air(const layout *l) {
    char t[64];
    int cw = W - 2 * l->card_x, right = l->card_x + cw - (l->cpic_x - l->card_x), ps = l->cpic;
    rrect(l->card_x, l->card_y, cw, l->card_h, l->card_rad, DEEP, l->card_a);
    if (g_v.cat > 0 && g_v.cat < g_v.ncat) pic_load(&g_now_pic, g_icons, g_v.cats[g_v.cat], ps);   /* a station plays */
    else pic_load(&g_now_pic, g_v.mus > 0 && g_v.cat == g_v.mus ? g_mcovers : g_covers, g_v.now, ps);
    pic_draw(&g_now_pic, l->cpic_x, l->cpic_y, ps, l->cpic_rad, HOT);
    /* the state at the left, the volume at the right of one line: both smaller when they would meet */
    const char *state = T(g_v.offline ? T_NO_INTERNET : g_v.paused ? T_PAUSED : g_v.audible ? T_ON_AIR : T_WAITING);
    char both[160];
    tr_fmt(t, sizeof t, T(g_v.volfoot ? T_VOL_FOOT : T_VOL), g_v.vol);
    snprintf(both, sizeof both, "%s    %s", state, t);
    float ls = fit_size(both, (float)l->clabel, (float)(right - l->ctx), (float)l->clabel - 4);
    text(state, l->ctx, l->clabel_y + ((int)l->clabel - (int)ls) / 2, ls, g_v.offline ? ORANGE : g_v.paused || !g_v.audible ? DIM : PINK, 255);
    text(t, right - (int)text_width(t, ls), l->clabel_y + ((int)l->clabel - (int)ls) / 2, ls, DIM, 255);
    if (g_v.nttl[0]) {                                      /* a SoundCloud track: its title, its artist below */
        char a[120];
        scroll_text(MQ_AIR, g_v.nttl, l->ctx, l->ctitle_y, (float)l->ctitle, right - l->ctx, INK, 255);
        fit(g_v.nart, (float)l->ctitle, (float)(right - l->ctx), a, sizeof a);
        text(a, l->ctx, l->ctitle_y + l->ctitle_lh, (float)l->ctitle, g_large ? SOFT : DIM, 255);
    } else two_lines(MQ_AIR, g_v.now[0] ? g_v.now : T(T_NOTHING), l->ctx, l->ctitle_y, (float)l->ctitle, l->ctitle_lh, (float)(right - l->ctx), INK);
    memset(g_bar, 0, sizeof g_bar);
    if (g_v.offline) {
        const char *dns = T(T_CHECK_DNS);
        text(dns, l->ctx, l->ctime_y, fit_size(dns, (float)l->ctime, (float)(right - l->ctx), (float)l->ctime - 4), ORANGE, 255);
    } else if (g_v.dur > 0) {
        if (!g_v.cat) wave_load(g_v.now);
        progress(l->ctx, right, l->ctime_y, (float)l->ctime, g_v.elapsed, g_v.dur, NIGHT, 0, !g_v.cat && g_wave.n ? g_large ? 44 : 30 : 0);
        if (g_hover >= 0 && g_bar[1] > g_bar[0]) {          /* where the mouse points: a line, its time beside it */
            char at[16];
            float hs = (float)l->ctime * 0.85f;
            clock_text(g_hover < g_v.dur ? g_hover : g_v.dur, g_v.dur >= 3600, at, sizeof at);
            int tw = (int)text_width(at, hs), x = g_bar[0] + (int)((long)(g_bar[1] - g_bar[0]) * g_hover / g_v.dur), tx = x + 6 + tw + 8 > g_bar[1] ? x - 14 - tw : x + 6;
            rrect(x - 1, g_bar[2], 2, g_bar[3] - g_bar[2], 0, INK, 255);
            rrect(tx, g_bar[2], tw + 8, (int)hs + 4, 4, NIGHT, 235);
            text(at, tx + 4, g_bar[2] + 1, hs, INK, 255);
        }
    }
    else text(T(T_LIVE), l->ctx, l->ctime_y, (float)l->ctime, DIM, 255);
}

/* The player's settings, as the web page has them: two volumes, switches and the sound; then the menu's own view, the
   size of its now-playing card, its language and style. OPT_SHOWN rows are on screen, the marked one always. */
enum { O_VOL, O_FVOL, O_FOOT, O_MSG, O_SHUF, O_REP, O_SIM, O_BASS, O_SPEED, O_REV, O_FADE, O_LARGE, O_CARD, O_LANG, O_STYLE, O_WEB,
#ifdef _WIN32
       O_PHONE, O_KEYS,
#endif
       OPT_ROWS };
#define OPT_SHOWN 9
#define VOL_TOP 200                                         /* a volume above 100 makes quiet music louder */
static void opt_panel(void) {
    const layout *l = LY;
    static const int name[OPT_ROWS] = { T_VOL_VEHICLE, T_VOL_ONFOOT, T_GET_OUT, T_PS5_MSG, T_SHUFFLE, T_REPEAT, T_SIMILAR, T_BASS,
                                        T_SPEED, T_REVERB, T_FADE, T_LARGE_VIEW, T_CARD, T_LANGUAGE, T_STYLE, T_WEB_PAGE,
#ifdef _WIN32
                                        T_PHONE_LOOK, T_KEYS_HEAD,
#endif
    };
    const char *v[OPT_ROWS];
    char vol[2][16], fx[4][16];
    rgb soft = g_large ? SOFT : DIM;
    snprintf(vol[0], sizeof vol[0], "%d", g_v.o_vol);
    snprintf(vol[1], sizeof vol[1], "%d", g_v.o_fvol);
    v[0] = vol[0];
    v[1] = vol[1];
    v[O_FOOT] = T(g_v.o_foot ? T_V_PAUSE : T_KEEP_PLAYING);
    v[O_MSG] = T(g_v.o_notify ? T_ON : T_OFF);
    v[O_SHUF] = T(g_v.o_shuffle ? T_ON : T_OFF);
    v[O_REP] = T(g_v.o_rep ? T_ON : T_OFF);
    v[O_SIM] = T(g_v.o_sim ? T_ON : T_OFF);
    snprintf(fx[0], sizeof fx[0], "%d %%", g_v.o_bass);
    snprintf(fx[1], sizeof fx[1], "%d %%", g_v.o_speed);
    snprintf(fx[2], sizeof fx[2], "%d %%", g_v.o_rev);
    snprintf(fx[3], sizeof fx[3], "%d s", g_v.o_fade);
    for (int i = 0; i < 4; i++) v[O_BASS + i] = fx[i];
    v[O_LARGE] = T(g_large ? T_ON : T_OFF);
    v[O_CARD] = T(g_card_small ? T_SMALL : T_LARGE);
    v[O_LANG] = g_lang_set < 0 ? T(T_AUTO) : LANG_NAME[g_lang_set];
    v[O_STYLE] = g_ember ? T(T_EMBER) : "Vice";
    v[O_WEB] = ">";
#ifdef _WIN32
    v[O_PHONE] = T(g_phone_look ? T_ON : T_OFF);
    v[O_KEYS] = ">";
#endif
    /* one size for every row: the largest at which each name and its value fit side by side */
    float ns = (float)l->oname;
    for (int i = 0; i < OPT_ROWS; i++)
        while (ns > (float)l->oname - 4 && text_width(T(name[i]), ns) + 16 + text_width(v[i], ns) > (float)(W - 68)) ns -= 0.5f;
    text(T(T_SETTINGS_HEAD), 30, l->ohead_y, fit_size(T(T_SETTINGS_HEAD), (float)l->ohead, (float)(W - 60), (float)l->ohead - 4), TEAL, 255);
    if (g_v.ooff > g_v.osel) g_v.ooff = g_v.osel;
    if (g_v.ooff < g_v.osel - OPT_SHOWN + 1) g_v.ooff = g_v.osel - OPT_SHOWN + 1;
    for (int i = g_v.ooff; i < g_v.ooff + OPT_SHOWN; i++) {
        int y = l->list_y + (i - g_v.ooff) * l->orow_h, sel = i == g_v.osel, ny = y + l->oname_dy + ((int)l->oname - (int)ns) / 2;
        int on = i == O_FOOT ? g_v.o_foot : i == O_MSG ? g_v.o_notify : i == O_SHUF ? g_v.o_shuffle : i == O_REP ? g_v.o_rep : i == O_SIM ? g_v.o_sim :
                 i == O_BASS ? g_v.o_bass : i == O_SPEED ? g_v.o_speed != 100 : i == O_REV ? g_v.o_rev : i == O_FADE ? g_v.o_fade : i == O_LARGE ? g_large :
#ifdef _WIN32
                 i == O_PHONE ? g_phone_look :
#endif
                 1;
        if (sel) {
            rrect(14, y, W - 28, l->orow_h - 6, l->sel_rad, HOT, g_large ? 96 : 70);
            rrect(14, y + l->sel_inset, 5, l->orow_h - 6 - 2 * l->sel_inset, 2, PINK, 255);
        }
        int vw = (int)text_width(v[i], ns), room = W - 68 - vw - 16;
        if (text_width(T(name[i]), ns) > (float)room) { g_ui_cut++; g_ui_what = T(name[i]); }
        if (sel) scroll_text(MQ_ROW, T(name[i]), 34, ny, ns, room, INK, 255);
        else {
            char t[160];
            fit(T(name[i]), ns, (float)room, t, sizeof t);
            text(t, 34, ny, ns, soft, 255);
        }
        text(v[i], W - 34 - vw, ny, ns, on ? SUN : soft, 255);
        if (i < 2) {                                           /* a volume: its bar */
            int val = i ? g_v.o_fvol : g_v.o_vol, w = (W - 68) * val / VOL_TOP;
            rrect(34, y + l->obar_dy, W - 68, l->obar_h, l->obar_h / 2, DEEP, 255);
            if (w > 5) rrect(34, y + l->obar_dy, w, l->obar_h, l->obar_h / 2, val > 100 ? ORANGE : PINK, 255);
            rrect(34 + (W - 68) / 2, y + l->obar_dy - 2, 2, l->obar_h + 4, 0, SOFT, 200);   /* 100 */
        } else if (i == O_SHUF) {
            const char *note = T(T_SC_NOTE);
            text(note, 34, y + l->onote_dy, fit_size(note, (float)l->onote, (float)(W - 68), (float)l->onote - 3), DIM, l->onote_a);
        }
    }
}
#ifdef _WIN32
/* The page of keys behind the last setting: each with its name, below them the way back to the first choice. */
#define KEY_ROWS (KEY_COUNT + 1)
static void keys_panel(void) {
    const layout *l = LY;
    char t[160];
    float ns = (float)l->oname;
    rgb soft = g_large ? SOFT : DIM;
    for (int i = 0; i < KEY_ROWS; i++)
        while (ns > (float)l->oname - 6 && text_width(T(T_KEY_MENU + i), ns) + 16 + (i < KEY_COUNT ? fmaxf(text_width(ingame_key(i), ns), text_width(T(T_KEY_PRESS), ns)) : 0) > (float)(W - 68)) ns -= 0.5f;
    text(T(T_KEYS_HEAD), 30, l->ohead_y, (float)l->ohead, TEAL, 255);
    for (int i = 0; i < KEY_ROWS; i++) {
        int y = l->list_y + i * l->orow_h, sel = i == g_v.ksel, ny = y + l->oname_dy + ((int)l->oname - (int)ns) / 2, wait = sel && g_v.kwait;
        const char *v = i == KEY_COUNT ? "" : wait ? T(T_KEY_PRESS) : ingame_key(i);
        if (sel) {
            rrect(14, y, W - 28, l->orow_h - 6, l->sel_rad, HOT, g_large ? 96 : 70);
            rrect(14, y + l->sel_inset, 5, l->orow_h - 6 - 2 * l->sel_inset, 2, PINK, 255);
        }
        int vw = (int)text_width(v, ns), room = W - 68 - vw - 16;
        if (text_width(T(T_KEY_MENU + i), ns) > (float)room) { g_ui_cut++; g_ui_what = T(T_KEY_MENU + i); }
        fit(T(T_KEY_MENU + i), ns, (float)room, t, sizeof t);
        text(t, 34, ny, ns, sel ? INK : soft, 255);
        text(v, W - 34 - vw, ny, ns, wait ? PINK : SUN, 255);
    }
    if (g_v.knote[0]) text(g_v.knote, 34, l->list_y + KEY_ROWS * l->orow_h + 14, fit_size(g_v.knote, (float)l->oname, W - 68, 15), ORANGE, 255);
}
#endif
/* The address panel: where the web page is, as text and as a QR code a phone's camera reads. */
#ifdef _WIN32
static int g_phone_ok;                                      /* Windows lets a phone reach the web page */
#endif
static void web_open(void) {
    g_v.web = 1;
#ifdef _WIN32
    g_phone_ok = phone_ready();
#endif
}
static void web_panel(void) {
    static unsigned char m[QR3_SIZE][QR3_SIZE];
    static const rgb white = { 255, 255, 255 }, black = { 0, 0, 0 };
    const int cell = g_large ? 12 : 10, side = (QR3_SIZE + 8) * cell, x0 = (W - side) / 2, y0 = g_large ? 270 : 336;   /* four empty modules around */
    const char *head = T(T_WEB_HEAD);
    const float hs = fit_size(head, g_large ? 28 : 22, W - 40, g_large ? 22 : 18), as = g_large ? 34 : 28;
    char hint[200], two[2][160];
    text(head, (W - (int)text_width(head, hs)) / 2, (g_large ? 222 : 286) + ((g_large ? 28 : 22) - (int)hs) / 2, hs, TEAL, 255);
    rrect(x0, y0, side, side, 16, white, 255);
    if (g_v.addr[0] && !qr3(g_v.addr, m))
        for (int y = 0; y < QR3_SIZE; y++)
            for (int x = 0; x < QR3_SIZE; x++)
                if (m[y][x]) rrect(x0 + (x + 4) * cell, y0 + (y + 4) * cell, cell, cell, 0, black, 255);
    const char *a = g_v.addr[0] ? g_v.addr : T(T_NO_ADDR);
    float s = fit_size(a, as, W - 40, as - 8);
    text(a, (W - (int)text_width(a, s)) / 2, y0 + side + (g_large ? 22 : 26) + ((int)as - (int)s) / 2, s, INK, 255);
    snprintf(hint, sizeof hint, "%s", T(T_WEB_HINT));
#ifdef _WIN32
    if (!g_phone_ok) snprintf(hint, sizeof hint, "%s", tr_phone_first(g_lang));
#endif
    utf8_cut(hint);
    if (!g_large) {                                          /* one line */
        for (char *p = hint; *p; p++) if (*p == '\n') *p = ' ';
        s = fit_size(hint, 16, W - 40, 13);
        text(hint, (W - (int)text_width(hint, s)) / 2, y0 + side + 70, s, DIM, 255);
        return;
    }
    /* two lines, broken where the text has its line break */
    char *nl = strchr(hint, '\n');
    snprintf(two[0], sizeof two[0], "%.*s", nl ? (int)(nl - hint) : (int)strlen(hint), hint);
    snprintf(two[1], sizeof two[1], "%s", nl ? nl + 1 : "");
    s = 24;
    for (int i = 0; i < 2; i++) s = fit_size(two[i], s, W - 40, 19);
    for (int i = 0; i < 2; i++) text(two[i], (W - (int)text_width(two[i], s)) / 2, y0 + side + 76 + i * 32, s, DIM, 255);
}

/* The letters to type a search with: ten to a row, then the wide keys. On the PC the keyboard types too. */
static const char FIND_KEYS[] = "1234567890qwertyuiopasdfghjkl-zxcvbnm._/";
#ifdef _WIN32
enum { F_SPACE = 40, F_BACK, F_PASTE, F_GO, F_CELLS };
#else
enum { F_SPACE = 40, F_BACK, F_GO, F_CELLS, F_PASTE };
#endif
static void find_cell(int i, int *x, int *y, int *w, int *h) {
    int ch = g_large ? 66 : 54, y0 = g_large ? 372 : 426, n = F_CELLS - F_SPACE, r = i < F_SPACE ? i / 10 : 4;
    *y = y0 + r * ch;
    *h = ch - 6;
    *w = i < F_SPACE ? 41 : 460 / n - 5;
    *x = 26 + (i < F_SPACE ? i % 10 * 46 : (i - F_SPACE) * 460 / n);
}
#include "add_view.h"
static const char *const FIND_SET[3] = { FIND_KEYS, "1234567890QWERTYUIOPASDFGHJKL-ZXCVBNM._/", ":/.@-_?=&#!\"$%'()*+,;<>[]\\^{}|`~0123456" };   /* L1 and R1 change them */
static void find_panel(void) {
    char dots[700];
    const char *head = g_add.edit ? AT(g_add.edit - 1 == AF_LINK ? A_LINK : g_add.edit - 1 == AF_NAME ? A_NAME : g_add.edit - 1 == AF_GENRE ? A_GENRE : g_add.edit - 1 == AF_USER || g_add.edit - 1 == AF_JUSER ? A_USER : add_secret(g_add.edit - 1) ? A_PASS : A_ADDR) : T(T_FIND), *s = g_v.ftext;
    if (g_add.edit && add_secret(g_add.edit - 1)) { add_dots(s, dots, sizeof dots); s = dots; }
    const float hs = fit_size(head, g_large ? 28 : 22, W - 52, 15), ts = g_large ? 28 : 24;
    int y = g_large ? 222 : 286, fy = g_large ? 284 : 340, fh = g_large ? 60 : 50, x, w, h;
    text(head, 26, y, hs, TEAL, 255);
    rrect(26, fy, W - 52, fh, 14, DEEP, 255);
    rrect(26, fy + fh - 3, W - 52, 3, 1, PINK, 255);
    while (text_width(s, ts) > W - 100) for (s++; (*s & 0xC0) == 0x80;) s++;   /* its end is what is being typed */
    x = text(s, 42, fy + (fh - (int)ts) / 2 - 1, ts, INK, 255);
    rrect(x + 3, fy + 12, 3, fh - 24, 1, SUN, 255);
    for (int i = 0; i < F_CELLS; i++) {
        char one[2] = { i < F_SPACE ? FIND_SET[g_add.edit ? g_add.set : 0][i] : 0, 0 };
        const char *t = i < F_SPACE ? one : i == F_GO && g_add.edit ? AT(A_DONE) : T(i == F_SPACE ? T_SPACE : i == F_BACK ? T_ERASE : i == F_GO ? T_K_FIND : T_PASTE);
        float z = i < F_SPACE ? 26 : 22;
        int on = i == g_v.fkey;
        find_cell(i, &x, &y, &w, &h);
        if (i >= F_SPACE) z = fit_size(t, z, (float)(w - 8), 12);
        rrect(x, y, w, h, 10, on ? PINK : i == F_GO ? HOT : DEEP, 255);
        text(t, x + (w - (int)text_width(t, z)) / 2, y + (h - (int)z) / 2 - 1, z, on ? NIGHT : INK, 255);
    }
    if (g_add.edit && g_dev != DEV_KEYS) { x = 26; key_name_at("L1 R1", "abc  ABC  #+=", &x, y + h + 24, 28, 20); }
}

/* The tab lists entries that play (not Browse, not the groups of the Music tab) and has some: triangle marks them as
   favourites. */
/* The tabs that list what the player added keep their first place for the way to add more. */
static int top_place(void) { return g_v.tab == 0 || g_v.tab == 1 || g_v.tab == 3; }
static int top_slot(void) { return top_place() && g_v.total > 0 && !g_add.page && !g_v.opt && !g_v.web && !g_v.find; }
static int list_rows(void) { return LY->rows - top_place(); }
static void add_open(int page);
static void top_open(void) {
    if (g_v.tab == 3) { add_open(AP_MENU); g_add.sel = 2; g_add.tabbed = 0; }   /* on the first of the music's sources */
    else { add_open(g_v.tab ? AP_STATION : AP_SC); g_add.tabbed = 1; }
}
static int entry_tab(void) { return g_v.total > 0 && (g_v.tab == 0 || g_v.tab == 1 || g_v.tab == TAB_FAV || (g_v.tab == TAB_FIND && g_v.xview) || (g_v.tab == 3 && (!g_v.mview || g_v.mgroup[0]))); }
/* What cross does on the marked entry: pause the one that plays, else play it (or resume it). */
static int cross_key(void) { return entry_tab() && g_v.cur >= 0 && g_v.sel == g_v.cur && !g_v.paused ? T_K_PAUSE : T_PLAY; }

/* The large view's last two lines: what the keys do where the menu stands, or what the last action said, and where in the
   list at its right end; below, the keys that are the same everywhere. It replaces the classic view's legend. */
enum { HINT_P = 32, HINT_Y = H - 84 };                      /* two lines of the same size */
#define HINT_TS 20.0f
/* What the keys do right here, for both views' key lines and always in this order: cross, square, triangle, then the rest.
   The classic view shows them all, the large one those that have a place in its grid (hint_line). */
static int foot_keys(legend_key *k) {
    const char *cross = NULL, *square = NULL;
    int n = 0, music = g_v.tab == 3, groups = music && g_v.mview && !g_v.mgroup[0], page = g_v.opt || g_v.web || g_v.find || g_add.page, list = 0;
    if (g_v.opt) cross = T(T_CHANGE);
#ifdef _WIN32
    else if (g_v.web) cross = T(T_WEB_HERE);
#else
    else if (g_v.web) ;                                     /* the PS5 opens no browser over the game */
#endif
    else if (g_v.find) { cross = g_dev != DEV_KEYS ? "OK" : g_add.edit ? AT(A_DONE) : T(T_K_FIND); if (g_dev != DEV_KEYS) square = T(T_ERASE); }
    else if (g_add.page) cross = add_cross();
    else if (g_add.top) cross = T(T_OPEN);
    else if (g_v.onrow) k[n++] = (legend_key){ -1, "< >", T(T_TAB), 0 };
    else if (tip_n()) cross = T(T_OPEN);
    else if (g_v.tab == TAB_FIND && !g_v.xview) cross = T(g_v.sel ? T_OPEN : T_K_FIND);
    else if (g_v.tab == 2) { cross = T(g_v.bview ? T_ADD : T_OPEN); if (g_v.bview) square = T(T_LISTEN); }
    else if (g_v.total > 0) {
        list = 1;
        cross = T(groups ? T_OPEN : cross_key());
        if (music || (!g_v.tab && g_v.nsrc > 1)) {
            square = T(music ? T_VIEW : T_SOURCE);          /* which one is shown stands above the list's end */
        } else square = T(g_v.tab == 1 || (g_v.tab == TAB_FIND && g_v.xview == 1) ? T_REMOVE : T_NEXT);
    }
    if (cross) k[n++] = (legend_key){ K_CROSS, NULL, cross, 0 };
    if (square) k[n++] = (legend_key){ K_SQUARE, NULL, square, 0 };
    if (g_v.find && g_dev != DEV_KEYS) k[n++] = (legend_key){ K_TRIANGLE, NULL, T(T_SPACE), 0 };
    if (list && entry_tab()) k[n++] = (legend_key){ K_TRIANGLE, NULL, T(T_FAVORITE), 0 };
    if (g_v.opt) k[n++] = (legend_key){ -1, "< >", T(T_LESS_MORE), 0 };
    if (!page && !g_v.onrow && g_v.dur > 0 && !g_no_seek) k[n++] = (legend_key){ -1, "L2 R2", T(T_SEEK), 0 };
    return n;
}
/* The keys at the foot stand in three columns, the same on every page: what cross, square and triangle do, and below back,
   the web page and the settings. y: the lower line; the upper one (up, NULL without) rh above it. */
static void foot_grid(const legend_key *up, int y, int rh, int p, float ts) {
    const legend_key low[3] = { { K_CIRCLE, NULL, T(T_BACK), 0 }, { -1, "Touchpad", T(T_WEB_SHORT), 0 }, { -1, "OPT", T(T_SETTINGS), 0 } };
    const legend_key usual[3] = { { K_CROSS, NULL, T(T_PLAY), 0 }, { K_SQUARE, NULL, T(T_NEXT), 0 }, { K_TRIANGLE, NULL, T(T_FAVORITE), 0 } };
    const legend_key longer = { K_CROSS, NULL, T(T_ADD), 0 };
    legend_key now[3] = { low[0], low[1], low[2] };
    int x[4], w[3], sum;
    if (g_v.keys || g_v.find) now[1].what = now[2].what = NULL;
    if (g_v.find && g_dev != DEV_KEYS) { now[2] = low[2]; now[2].what = g_add.edit ? AT(A_DONE) : T(T_K_FIND); }
    for (;; ts -= 0.5f) {                                    /* the columns: as wide as their usual texts, whatever stands there now */
        sum = 0;
        for (int i = 0; i < 3; i++) {
            int a = legend_width(&low[i], p, ts), b = legend_width(&usual[i], p, ts), c = i ? 0 : legend_width(&longer, p, ts);
            sum += w[i] = a > b && a > c ? a : b > c ? b : c;
        }
        if (sum <= W - 52 + 14) break;
        if (ts <= 13) { g_ui_cut++; g_ui_what = "the key columns"; break; }
    }
    int gap = sum < W - 38 ? (W - 38 - sum) / 2 : 0;
    x[0] = 26; x[1] = x[0] + w[0] + gap; x[2] = x[1] + w[1] + gap; x[3] = W - 12;
    for (int row = 0; row < 2; row++) {
        const legend_key *k = row ? now : up;
        for (int i = 0; k && i < 3; i++) {
            if (!k[i].what) continue;
            int n = i + 1, at = x[i];
            float z = ts;
            while (n < 3 && !k[n].what) n++;                 /* a longer text may use an empty place beside it, else it is smaller */
            while (legend_width(&k[i], p, z) > x[n] - x[i] && z > 12) z -= 0.5f;
            if (legend_width(&k[i], p, z) > x[n] - x[i]) { g_ui_cut++; g_ui_what = k[i].what; }
            legend_draw(&k[i], &at, row ? y : y - rh, p, z);
        }
    }
}
static void hint_line(void) {
    char t[160], w[300] = "", c[300];
    int right = W - 26, left = 26, ly = HINT_Y - 14;
    int plain = !g_add.page && !g_v.opt && !g_v.web && !g_v.find, head = g_v.tab == TAB_FIND && !g_v.xview ? FIND_HEAD : 0;
    /* the line above the keys: at its left which view or source the list shows, at its right where in it */
    t[0] = 0;
    if (g_v.opt || (plain && g_v.total > 0 && g_v.tab != 2 && g_v.sel >= head))
        snprintf(t, sizeof t, "%d / %d", g_v.keys ? g_v.ksel + 1 : g_v.opt ? g_v.osel + 1 : g_v.sel + 1 - head, g_v.keys ? 7 : g_v.opt ? OPT_ROWS : g_v.total - head);
    if (plain && g_v.total > 0 && g_v.tab == 3 && g_v.mgroup[0]) snprintf(w, sizeof w, "%s", g_v.mgroup);
    else if (plain && g_v.total > 0 && g_v.tab == 3) tr_fmt(w, sizeof w, T(T_VIEW_IS), T(MVIEWS[g_v.mview]));
    else if (plain && g_v.total > 0 && !g_v.tab && g_v.nsrc > 1) tr_fmt(w, sizeof w, T(T_SOURCE_IS), g_v.scsrc ? g_v.scname : T(T_ALL));
    if (t[0]) { int tw = (int)text_width(t, 16); text(t, right - tw, ly - 8, 16, SUN, 255); right -= tw + 12; }
    if (w[0]) { fit(w, 16, (float)(right - left - 40), c, sizeof c); left = text(c, left, ly - 8, 16, TEAL, 255) + 12; }
    rrect(left, ly, right - left, 2, 1, PINK, 120);
    legend_key k[8], up[3] = { { 0 } };
    for (int i = 0, n = foot_keys(k); i < n; i++) {
        int at = k[i].kind == K_CROSS ? 0 : k[i].kind == K_SQUARE ? 1 : k[i].kind == K_TRIANGLE ? 2 : k[i].key[0] == '<' ? g_v.opt : -1;
        if (at >= 0) up[at] = k[i];
    }
    int said = g_v.bmsg[0] && plain;                        /* what the last add, listen or removal said, in place of the upper keys */
    foot_grid(said ? NULL : up, HINT_Y + HINT_P + 7, HINT_P + 7, HINT_P, HINT_TS);
    if (said) {
        int cuts = g_ui_cut;
        float s = fit_size(g_v.bmsg, HINT_TS, W - 52, HINT_TS - 5);
        g_ui_cut = cuts;                                    /* it may hold a long station name: shortened, not counted */
        fit(g_v.bmsg, s, W - 52, t, sizeof t);
        text(t, 26, HINT_Y + (HINT_P - (int)s) / 2, s, SUN, 255);
    }
}

/* The classic view's key legend: the entries in order, as many on a row as fit, at most `rows` rows LEG_ROW_H apart
   from y0; all of them smaller only where they would need more rows, and English and German not below 16 px. */
enum { LEG_X0 = 22, LEG_RIGHT = W - 20, LEG_ROW_H = 34 };
/* The row of each entry in row[] at this size. Returns how many rows they take. */
static int legend_rows(const legend_key *k, int n, int p, float ts, int *row) {
    int r = 0;
    for (int i = 0, used = 0; i < n; i++) {
        int w = legend_width(&k[i], p, ts);
        if (used && LEG_X0 + used + w - 14 > LEG_RIGHT) { r++; used = 0; }
        row[i] = r;
        used += w;
    }
    return r + 1;
}
static void legend(const legend_key *k, int n, int y0, int rows) {
    int p = 28, row[16], need;
    float ts = 17;
    while ((need = legend_rows(k, n, p, ts, row)) > rows && ts > 12.5f) { ts -= 0.5f; p = (int)(28.0f * ts / 17.0f + 0.5f); }
    if (need > rows || (ts < 16 && (g_lang == L_EN || g_lang == L_DE))) { g_ui_cut++; g_ui_what = "the key legend"; }
    if (need < rows) y0 += (rows - need) * LEG_ROW_H / 2;   /* fewer rows than there is room for: in the middle, no empty row below */
    for (int i = 0, x = LEG_X0; i < n; i++) {
        if (i && row[i] != row[i - 1]) x = LEG_X0;
        legend_draw(&k[i], &x, y0 + row[i] * LEG_ROW_H + (28 - p) / 2, p, ts);
    }
}

/* For somebody who has added nothing yet: the browser is the easy way. */
static void new_tip(int y, const char *what) {
    char a[300], b[300];
    float s = g_large ? 26 : 19;
    while (!split2(what, s, W - 92, a, b, sizeof a) && s > 15) s -= 0.5f;
    if (!split2(what, s, W - 92, a, b, sizeof a)) { g_ui_cut++; g_ui_what = what; }
    rrect(20, y, W - 40, g_large ? 100 : 72, 16, DEEP, 255);
    two_lines(-1, what, 46, y + (g_large ? 16 : 12), s, g_large ? 36 : 26, W - 92, SUN);
}

static int g_tab_x[TABS], g_tab_w[TABS];                    /* where the last picture has them, in TAB_ORDER: the PC's mouse */
static void draw(void) {
    const char *tabs[TABS] = { "SoundCloud", T(T_STATIONS), T(T_BROWSE), T(T_MUSIC), "", "" };
    const layout *l = LY;
    char t[300];
    int x;
    g_mq.was = g_mq.seen;                                   /* what did not fit in the last picture; this one starts afresh */
    g_mq.seen = 0;
    memset(g_canvas, 0, sizeof g_canvas);
    if (g_as_phone) rrect(0, 0, W, H, 0, NIGHT, 255);
    else frame(0, 0, W, H, 28, 3, HOT, 255, NIGHT, l->bg_a);
    if (g_ember) glow(g_as_phone ? 0 : 3);

    if (!g_large) {   /* header */
        text("FREE", 28, 26, 22, TEAL, 255);
        char by[64];
        tr_fmt(by, sizeof by, T(T_BY), RADIO_VERSION);
        text(by, W - 28 - (int)text_width(by, 17), 30, 17, DIM, 255);
        x = text("RADIO", 26, 44, 60, INK, 255);
        text("FM", x + 10, 44, 60, SUN, 255);
    }
    on_air(l);

#ifdef _WIN32
    if (g_v.opt && g_v.keys) keys_panel(); else
#endif
    if (g_v.web) web_panel(); else if (g_v.opt) opt_panel(); else if (g_v.find) find_panel(); else if (g_add.page) add_panel(); else {
    /* categories: one size for all, smaller where they would not fit beside the classic view's count; the
       favourites' tab shows a star alone, the search a magnifying glass */
    char where[32] = "";
    if (!g_large && g_v.total > 0 && g_v.tab != 2) snprintf(where, sizeof where, "%d / %d", g_v.sel + 1, g_v.total);
    int tab_room = W - 2 * l->tab_x - (where[0] ? (int)text_width(where, 17) + 8 : 0), tw[TABS];
    float tsz = (float)l->tab;
    int pad = l->tab_pad, gap = 8;                          /* closer together first, then smaller */
    for (;;) {
        int need = (TABS - 1) * gap;
        for (int i = 0; i < TABS; i++) need += (tw[i] = i >= TAB_FAV ? (int)(tsz * 1.2f) : (int)text_width(tabs[i], tsz)) + 2 * pad;
        if (need <= tab_room) break;
        if (pad > 8) { pad--; gap = 6; continue; }
        if (tsz <= (float)l->tab - 8) { g_ui_cut++; g_ui_what = "the tabs"; break; }
        tsz -= 0.5f;
    }
    x = l->tab_x;
    for (int o = 0; o < TABS; o++) {
        int i = TAB_ORDER[o], on = i == g_v.tab, ring = l->tab_h + 6, w = tw[i] + 2 * pad;
        rgb fg = on ? NIGHT : g_large ? SOFT : DIM;
        if (g_v.onrow && on) rrect(x - 3, l->tab_y - 3, w + 6, ring, ring / 2, SUN, 255);
        rrect(x, l->tab_y, w, l->tab_h, l->tab_h / 2, on ? PINK : DEEP, 255);
        if (i == TAB_FAV) star((float)x + (float)w / 2, (float)l->tab_y + (float)l->tab_h / 2, tsz * 0.62f, on ? NIGHT : SUN, 255);
        else if (i == TAB_FIND) glass((float)x + (float)w / 2, (float)l->tab_y + (float)l->tab_h / 2, tsz * 0.36f, on ? NIGHT : TEAL);
        else text(tabs[i], x + pad, l->tab_y + (l->tab_h - (int)tsz) / 2 - 1, tsz, fg, 255);
        g_tab_x[o] = x; g_tab_w[o] = w;
        x += w + gap;
    }

    /* tracks */
    if (top_slot()) {
        int y = l->list_y;
        if (g_add.top) {
            rrect(14, y, W - 28, l->row_h - 6, l->sel_rad, HOT, g_large ? 96 : 70);
            rrect(14, y + l->sel_inset, 5, l->row_h - 6 - 2 * l->sel_inset, 2, PINK, 255);
        }
        rrect(l->pic_x, y + l->pic_dy, l->pic, l->pic, l->pic_rad, DEEP, 255);
        plus_icon(l->pic_x, y + l->pic_dy, l->pic, SUN);
        fit(AT(A_HEAD), (float)l->title, (float)(W - 30 - l->tx), t, sizeof t);
        text(t, l->tx, y + l->title_dy, (float)l->title, g_add.top ? INK : g_large ? SOFT : DIM, 255);
        fit(g_v.tab == 3 ? "SMB, DLNA, Jellyfin" : AT(g_v.tab ? A_STATION_SUB : A_SC_SUB), (float)l->sub, (float)(W - 30 - l->tx), t, sizeof t);
        text(t, l->tx, y + l->sub_dy, (float)l->sub, DIM, l->sub_a);
    }
    int n = g_v.nnames < list_rows() ? g_v.nnames : list_rows(), e = l->eq;
    for (int i = 0; i < n; i++) {
        int idx = g_v.first + i, y = l->list_y + (i + top_place()) * l->row_h, sel = idx == g_v.sel && !g_v.onrow && !g_add.top, playing = idx == g_v.cur;
        if (sel) {
            rrect(14, y, W - 28, l->row_h - 6, l->sel_rad, HOT, g_large ? 96 : 70);
            rrect(14, y + l->sel_inset, 5, l->row_h - 6 - 2 * l->sel_inset, 2, PINK, 255);
        }
        /* its picture: a station's by its name, a track's or music entry's by its own key (pkey) */
        int dir = g_v.tab >= TAB_FAV ? g_v.kind[i] : g_v.tab == 3 ? 2 : g_v.tab ? 1 : 0;
        if (g_v.tab == 2 && g_v.bview && g_v.rkey[i][0]) pic_load(&g_row_pic[i], g_cache, g_v.rkey[i], l->pic);   /* its logo, once the player has it */
        else pic_load(&g_row_pic[i], dir == 2 ? g_mcovers : dir ? g_icons : g_covers, dir != 1 || g_v.tab >= TAB_FAV ? g_v.pkey[i] : g_v.names[i], l->pic);
        rgb tile = playing ? HOT : DEEP;                    /* in Browse: the genre's colour (the first row there is no genre) */
        if (g_v.tab == 2) tile = g_v.bview ? genre_rgb(g_v.rgenre[i]) : idx > 1 ? genre_rgb(g_v.names[i]) : idx ? SUN : TEAL;
        if (g_v.tab == TAB_FIND && !g_v.xview && idx < FIND_HEAD) tile = head_id(idx) == X_QUEUE ? HOT : head_id(idx) == X_RECENT ? ORANGE : DEEP;
        if (g_v.tab == TAB_FIND && !g_v.xview && (!idx || head_id(idx) == X_FOUND)) {
            rrect(l->pic_x, y + l->pic_dy, l->pic, l->pic, l->pic_rad, tile, 255);
            glass((float)l->pic_x + (float)l->pic / 2, (float)(y + l->pic_dy) + (float)l->pic / 2, (float)l->pic * 0.24f, idx ? SUN : TEAL);
        } else if (g_v.tab == TAB_FIND && !g_v.xview && idx == FIND_HEAD - 1) {
            rrect(l->pic_x, y + l->pic_dy, l->pic, l->pic, l->pic_rad, tile, 255);
            plus_icon(l->pic_x, y + l->pic_dy, l->pic, SUN);
        } else pic_draw(&g_row_pic[i], l->pic_x, y + l->pic_dy, l->pic, l->pic_rad, tile);
        /* a favourite's star at the row's right end, left of the playing marks; the text keeps clear of both */
        int sr = g_large ? 11 : 8, fav = g_v.fav[i] && g_v.tab != 2, sx = (playing ? W - 62 * e / 10 : W - 26) - 8 - sr;
        int end = fav ? sx - sr - 8 : playing ? W - l->play_pad : W - 30, room = end - l->tx;
        if (fav) star((float)sx, (float)(y + (l->row_h - 6) / 2), (float)sr, SUN, 255);
        if (sel) scroll_text(MQ_ROW, g_v.names[i], l->tx, y + l->title_dy, (float)l->title, room, INK, 255);
        else {
            fit(g_v.names[i], (float)l->title, (float)room, t, sizeof t);
            text(t, l->tx, y + l->title_dy, (float)l->title, g_large ? SOFT : DIM, 255);
        }
        char s[100];                                        /* the second line: a SoundCloud track's title, a station's genre, ... */
        snprintf(s, sizeof s, "%s", g_v.tab == 1 && !g_v.sub[i][0] ? T(T_STATION) : g_v.sub[i]);
        rgb sc = playing ? SUN : DIM;
        unsigned sa = playing ? 255 : l->sub_a;
        int sroom = room;
        if (sel) scroll_text(MQ_ROW2, s, l->tx, y + l->sub_dy, (float)l->sub, sroom, sc, sa);
        else {
            fit(s, (float)l->sub, (float)sroom, t, sizeof t);
            text(t, l->tx, y + l->sub_dy, (float)l->sub, sc, sa);
        }
        if (playing)
            for (int k = 0; k < 3; k++)
                rrect(W - 62 * e / 10 + k * e, y + l->eq_dy + (k == 1 ? 0 : e), 6 * e / 10, (k == 1 ? 26 : 16) * e / 10, 2, k == 1 ? SUN : ORANGE, 255);
    }
    if (tip_n()) tip_panel();
    else if (!g_v.nnames) {
        const char *none = T(g_v.total ? T_LOADING : g_v.ncat && g_v.tab == TAB_FAV ? T_NO_FAVS : T_NOT_RUNNING);
        if (g_v.tab == TAB_FIND && g_v.ncat && !g_v.total) none = T(g_v.xview == X_QUEUE ? T_NO_QUEUE : g_v.xview != X_FOUND ? T_NOTHING : g_v.xstate > 0 ? T_FINDING : g_v.xstate ? T_FIND_FAILED : T_FOUND_NONE);
        if (g_v.tab == 2) none = T(g_v.bstate == 0 ? T_ASKING : g_v.bstate == 2 ? T_DIR_NO_ANSWER : T_NO_MORE);
        two_lines(-1, none, 34, l->list_y + 20, (float)l->empty, l->empty * 4 / 3, (float)(W - 68), DIM);
    } else if (g_v.tab == TAB_FIND && g_v.fresh && !g_v.xview && !found_row()) new_tip(l->list_y + FIND_HEAD * l->row_h + 14, T(T_WEB_NEW));
    if (!g_large && g_v.tab == 3 && g_v.mview) {            /* Music by groups: the view, and the open group */
        char w[200];
        snprintf(w, sizeof w, "%s%s%s", T(MVIEWS[g_v.mview]), g_v.mgroup[0] ? ": " : "", g_v.mgroup);
        fit(w, 16, 236, t, sizeof t);
        text(t, W - 28 - (int)text_width(t, 16), 76, 16, SUN, 255);
    } else if (!g_large && !g_v.tab && g_v.nsrc > 1) {      /* SoundCloud: the source shown */
        char w[160];
        tr_fmt(w, sizeof w, T(T_SOURCE_IS), g_v.scsrc ? g_v.scname : T(T_ALL));
        fit(w, 16, 236, t, sizeof t);
        text(t, W - 28 - (int)text_width(t, 16), 76, 16, SUN, 255);
    } else if (!g_large && g_v.bmsg[0]) {                   /* what the last add, listen or removal said, right of the title */
        int c = g_ui_cut;
        float s = fit_size(g_v.bmsg, 16, 236, 12);
        g_ui_cut = c;
        fit(g_v.bmsg, s, 236, t, sizeof t);
        text(t, W - 28 - (int)text_width(t, s), 76 + (16 - (int)s) / 2, s, SUN, 255);
    }

    }
    if (g_large) { hint_line(); return; }

    /* footer */
    if (g_v.total > 0 && !g_add.page && !g_v.web && !g_v.opt && !g_v.find && g_v.tab != 2) {        /* where in the list, beside the tabs */
        snprintf(t, sizeof t, "%d / %d", g_v.sel + 1, g_v.total);
        text(t, W - 28 - (int)text_width(t, 17), 284, 17, SUN, 255);
    }
    legend_key k[12];
    int n = foot_keys(k), page = g_v.opt || g_v.find || g_add.page || g_v.web;
    int top = page ? H - 84 : l->list_y + l->rows * l->row_h + 2;   /* the keys: up to three rows below the list, and the fixed one */
    rrect(24, top, W - 48, 2, 1, PINK, 120);
    foot_grid(NULL, H - 42, 0, 28, 17);
    if (!page) {
        k[n++] = (legend_key){ -1, "L1 R1", T(T_TAB), 0 };
        k[n++] = (legend_key){ -1, "L3 R3", T(T_PRESS_VOL), 1 };   /* the sticks are pressed, not moved */
    }
    if (n) legend(k, n, top + 8, page ? 1 : (H - 48 - top - 8 + LEG_ROW_H - 28) / LEG_ROW_H);
}

/* The now-playing card into the canvas's top TOAST_W x toast_h(), in one of two sizes (the setting "Now-playing
   card"): large, a 4 x 2 tile layer whose card keeps to the strip's lower 216 pixels (a television may cut off the
   top of the picture), with the title on up to two lines and the time with a bar; small, a 4 x 1 tile layer with the
   title on one line and a thin bar. The title shrinks in steps before it is shortened. Below it the artist and the
   source, or the source alone. Its picture is <dir>/<name>, the default tile without one. A station has no length
   (dur 0) and no bar. */
#define TOAST_SMALL_H 128
static int toast_h(void) { return g_card_small ? TOAST_SMALL_H : TOAST_H; }
static pic g_toast_pic;
static void draw_toast(const char *title, const char *artist, const char *source, const char *dir, const char *name, int el, int dur) {
    static const float sizes[2][3] = { { 40, 34, 30 }, { 26, 22, 19 } };   /* the title's sizes: large card, small card */
    static const int bar_h[2][4] = { { 11, 20, 15, 24 }, { 18, 32, 24, 38 } };
    const rgb bar_c[4] = { PINK, ORANGE, SUN, TEAL };
    const int sm = g_card_small, CX = 8, CY = sm ? 22 : 30, CW = TOAST_W - 16, CH = sm ? 100 : 216, PS = sm ? 84 : 176, BAR = sm ? 6 : 7,
              GAP = sm ? 4 : 5, LABEL = sm ? 14 : 20, SRC = sm ? 17 : 26, TIME = 22, FT = sm ? 2 : 3, RAD = sm ? 24 : 30;
    char t[300], a[300], b[300];
    for (int y = 0; y < toast_h(); y++) memset(g_canvas + y * W, 0, TOAST_W * sizeof *g_canvas);
    frame(CX, CY, CW, CH, RAD, FT, HOT, sm ? 230 : 235, NIGHT, sm ? 218 : 240);
    rrect(CX + FT, CY + CH / 2, CW - 2 * FT, CH / 2 - FT, RAD - FT, DEEP, sm ? 70 : 80);   /* a touch of the menu's deeper violet below */
    pic_load(&g_toast_pic, dir, name, PS);
    int px0 = CX + (sm ? 8 : 20);
    pic_draw(&g_toast_pic, px0, CY + (CH - PS) / 2, PS, sm ? 16 : 22, HOT);
    int tx = px0 + PS + (sm ? 18 : 22), marks = CX + CW - 22 - 4 * BAR - 3 * GAP, rx = sm ? marks - 18 : CX + CW - 22, maxw = rx - tx;
    /* the title: the first size at which it fits whole (two lines in the large card), else the smallest, shortened */
    float ts = sizes[sm][2];
    for (int i = 0; i < 3; i++)
        if (sm ? text_width(title, sizes[sm][i]) <= (float)maxw : split2(title, sizes[sm][i], (float)maxw, a, b, sizeof a)) { ts = sizes[sm][i]; break; }
    int tlh = (int)ts + 4, lines = sm ? 1 : (split2(title, ts, (float)maxw, a, b, sizeof a), b[0] ? 2 : 1);
    int y = sm ? CY + 13 : CY + (CH - (LABEL + 8 + lines * tlh + SRC + 6 + (dur > 0 ? 14 + TIME : 0))) / 2;   /* the large card: centred */
    const char *label = T(T_NOW_PLAYING);
    float ls = fit_size(label, (float)LABEL, (float)(marks - 12 - tx), (float)LABEL - 5);
    text(label, tx, y + (LABEL - (int)ls) / 2, ls, PINK, 255);
    int bars_y = sm ? CY + CH / 2 + 19 : y + LABEL;            /* the app icon's four bars: beside the text, on the label's line */
    for (int i = 0; i < 4; i++) rrect(marks + i * (BAR + GAP), bars_y - bar_h[sm][i], BAR, bar_h[sm][i], 3, bar_c[i], 255);
    if (sm) {
        fit(title, ts, (float)maxw, t, sizeof t);
        text(t, tx, CY + 32 + (26 - (int)ts) / 2, ts, INK, 255);
        y = CY + 67;
    } else y += LABEL + 8 + two_lines(-1, title, tx, y + LABEL + 8, ts, tlh, (float)maxw, INK) * tlh;
    snprintf(b, sizeof b, "%s \xC2\xB7 %s", artist, source);  /* the artist, and the source when both fit */
    if (artist[0] && text_width(b, (float)SRC) <= (float)maxw) {
        int x = text(artist, tx, y, (float)SRC, SOFT, 255);
        snprintf(b, sizeof b, " \xC2\xB7 %s", source);
        text(b, x, y, (float)SRC, DIM, 255);
    } else {
        fit(artist[0] ? artist : source, (float)SRC, (float)maxw, t, sizeof t);
        text(t, tx, y, (float)SRC, artist[0] ? SOFT : DIM, 255);
    }
    if (dur <= 0) return;
    if (!sm) { progress(tx, rx, y + SRC + 6 + 14, (float)TIME, el, dur, DEEP, 1, 0); return; }   /* the mark keeps the seconds in one tile */
    int bw = maxw * (el < 0 ? 0 : el > dur ? dur : el) / dur;  /* the small card: a thin bar under the text */
    rrect(tx, CY + 88, maxw, 3, 1, DEEP, 255);
    if (bw > 0) rrect(tx, CY + 88, bw, 3, 1, PINK, 255);
}

// ---------------- tile order ----------------
static uint32_t g_dx[128], g_dy[128];
static void tile_init(void) {                               /* the display buffers' 64 KiB tile layout (128 x 128 texels) */
    for (uint32_t i = 0; i < 128; i++) {
        g_dx[i] = ((i << 2) & 0x0Cu) ^ ((i << 5) & 0x380u) ^ ((i << 4) & 0x400u) ^ ((i << 6) & 0x800u) ^ ((i << 9) & 0xA000u);
        g_dy[i] = ((i << 4) & 0x70u) ^ ((i << 5) & 0xF00u) ^ ((i << 9) & 0x1000u) ^ ((i << 8) & 0x4000u);
    }
}
/* A layer w pixels wide: its tiles row by row, each tile 128 x 128 texels in the display's order. */
static uint32_t tile_index(uint32_t x, uint32_t y, uint32_t w) {
    return ((y >> 7) * (w / 128) + (x >> 7)) * TILE_TEXELS + ((g_dx[x & 127] ^ g_dy[y & 127]) >> 2);
}
/* The canvas's top left w x h (multiples of 128, at most W x H) as a layer of that size. */
static void to_tiles(uint32_t *col, uint8_t *alpha, uint32_t w, uint32_t h) {
    for (uint32_t y = 0; y < h; y++)
        for (uint32_t x = 0; x < w; x++) {
            uint32_t v = g_canvas[y * W + x], i = tile_index(x, y, w);
            col[i] = v;
            alpha[i] = (uint8_t)(v >> 24);
        }
}

/* A PNG of the w x h pixels at the canvas's top left, without compression; with `grey`, over a mid-grey "game" (the
   host preview), else opaque as drawn. */
static uint32_t crc_of(const unsigned char *p, size_t n) {
    uint32_t c = ~0u;
    while (n--) { c ^= *p++; for (int k = 0; k < 8; k++) c = c >> 1 ^ (0xEDB88320u & (0u - (c & 1))); }
    return ~c;
}
static size_t png_chunk(unsigned char *o, const char *type, const unsigned char *d, uint32_t n) {
    o[0] = (unsigned char)(n >> 24); o[1] = (unsigned char)(n >> 16); o[2] = (unsigned char)(n >> 8); o[3] = (unsigned char)n;
    memcpy(o + 4, type, 4);
    if (n && d != o + 8) memcpy(o + 8, d, n);              /* the data may already stand in place */
    uint32_t c = crc_of(o + 4, n + 4);
    o[8 + n] = (unsigned char)(c >> 24); o[9 + n] = (unsigned char)(c >> 16); o[10 + n] = (unsigned char)(c >> 8); o[11 + n] = (unsigned char)c;
    return n + 12;
}
static int png_write(const char *path, int w, int h, int grey) {
    size_t rawn = (size_t)h * ((size_t)w * 4 + 1), blocks = rawn / 65535 + 1, zcap = rawn + blocks * 5 + 6;
    unsigned char *raw = malloc(rawn), *png = malloc(zcap + 64), *z = png ? png + 41 : NULL;   /* the IDAT data in place */
    const unsigned char head[13] = { 0, 0, (unsigned char)(w >> 8), (unsigned char)w, 0, 0, (unsigned char)(h >> 8), (unsigned char)h, 8, 6, 0, 0, 0 };
    uint32_t a = 1, b = 0;
    size_t zn = 0, o = 8;
    int ok = 0;
    if (!raw || !png) { free(raw); free(png); return 0; }
    for (int y = 0; y < h; y++) {
        unsigned char *row = raw + (size_t)y * ((size_t)w * 4 + 1);
        row[0] = 0;                                          /* filter: none */
        for (int x = 0; x < w; x++) {
            uint32_t v = g_canvas[y * W + x], ia = grey ? 255 - (v >> 24) : 0;
            row[1 + x * 4] = (unsigned char)((v & 0xFF) + 96 * ia / 255); row[2 + x * 4] = (unsigned char)(((v >> 8) & 0xFF) + 110 * ia / 255);
            row[3 + x * 4] = (unsigned char)(((v >> 16) & 0xFF) + 120 * ia / 255); row[4 + x * 4] = 255;
        }
    }
    z[zn++] = 0x78; z[zn++] = 0x01;                          /* zlib, then stored blocks of at most 65535 bytes */
    for (size_t at = 0; at < rawn; at += 65535) {
        size_t k = rawn - at > 65535 ? 65535 : rawn - at;
        z[zn++] = at + k >= rawn;
        z[zn++] = (unsigned char)k; z[zn++] = (unsigned char)(k >> 8); z[zn++] = (unsigned char)~k; z[zn++] = (unsigned char)(~k >> 8);
        memcpy(z + zn, raw + at, k);
        zn += k;
    }
    for (size_t i = 0; i < rawn; i++) { a = (a + raw[i]) % 65521; b = (b + a) % 65521; }
    z[zn++] = (unsigned char)(b >> 8); z[zn++] = (unsigned char)b; z[zn++] = (unsigned char)(a >> 8); z[zn++] = (unsigned char)a;
    memcpy(png, "\x89PNG\r\n\x1a\n", 8);
    o += png_chunk(png + o, "IHDR", head, sizeof head);    /* 8 + 25 = 33 bytes: IDAT's data starts at 33 + 8 = 41 */
    o += png_chunk(png + o, "IDAT", z, (uint32_t)zn);
    o += png_chunk(png + o, "IEND", NULL, 0);
    FILE *f = fopen(path, "wb");
    if (f) { ok = fwrite(png, 1, o, f) == o; fclose(f); }
    free(raw);
    free(png);
    return ok;
}

/* The folders into the view, asked through `ask` (the player's "cats N"): "playing total", then from folder N on lines
   "name" or, for a station, "name<TAB>1 when a favourite". A long list takes several answers; the view keeps its old
   length until all of them are here. */
static void cats_read(int (*ask)(const char *cmd, char *reply, size_t cap)) {
    char r[4200], c[16];
    for (int got = 0, total = 1; got < total;) {
        int before = got;
        snprintf(c, sizeof c, "cats %d", got);
        if (ask(c, r, sizeof r) <= 0 || sscanf(r, "%d %d", &g_v.cat, &total) != 2) return;
        if (total > RADIO_MAX_STATIONS + 1) total = RADIO_MAX_STATIONS + 1;
        for (char *nl = strchr(r, '\n'); nl && got < total; got++) {
            char *line = nl + 1;
            nl = strchr(line, '\n');
            int len = nl ? (int)(nl - line) : (int)strlen(line), name = (int)strcspn(line, "\t");
            g_v.catfav[got] = name < len && line[name + 1] == '1';
            snprintf(g_v.cats[got], 48, "%.*s", name < len ? name : len, line);
            utf8_cut(g_v.cats[got]);
        }
        if (got == before) return;
        if (got >= total) g_v.ncat = total;
    }
}

/* The first page's rows of the search, as far as the page from `first` shows them. */
static void find_heads(int first) {
    g_v.nnames = 0; g_v.first = first;
    for (int k = first; k < FIND_HEAD && g_v.nnames < LY->rows; k++) {
        int n = g_v.nnames++, id = head_id(k);
        g_v.fav[n] = g_v.kind[n] = 0;
        g_v.pkey[n][0] = g_v.sub[n][0] = 0;
        snprintf(g_v.names[n], 256, "%s", id == X_FOUND ? g_v.query[0] ? g_v.query : "SoundCloud" : T(id == X_FIND ? T_FIND : id == X_QUEUE ? T_QUEUE : id == X_RECENT ? T_RECENT : T_FIND));
        if (id == X_ADD) { snprintf(g_v.names[n], 256, "%s", AT(A_HEAD)); snprintf(g_v.sub[n], sizeof g_v.sub[n], "%s", AT(A_SUB)); }
        else if (id == X_QUEUE) tr_count(g_v.sub[n], sizeof g_v.sub[n], g_lang, T_N_TITLES, g_v.xq);
        else if (!k) snprintf(g_v.sub[n], sizeof g_v.sub[n], "%s", T(T_FIND_LINK));
        else if (id == X_FOUND) {
            if (g_v.xstate) snprintf(g_v.sub[n], sizeof g_v.sub[n], "%s", T(g_v.xstate > 0 ? T_FINDING : T_FIND_FAILED));
            else if (!g_v.xn) snprintf(g_v.sub[n], sizeof g_v.sub[n], "%s", T(T_FOUND_NONE));
            else tr_count(g_v.sub[n], sizeof g_v.sub[n], g_lang, T_N_TITLES, g_v.xn);
        }
    }
}

#ifdef HOST
/* The player's answers to "cats N" for a full list with long names; with g_catcut the second one gets lost. */
static int g_catasks, g_catcut;
static int cats_stub(const char *cmd, char *reply, size_t cap) {
    if (g_catasks++ && g_catcut) return 0;
    int m = snprintf(reply, cap, "128 %d", RADIO_MAX_STATIONS + 1);
    for (int k = atoi(cmd + 5); k <= RADIO_MAX_STATIONS && m < (int)cap - 80; k++)
        m += snprintf(reply + m, cap - (size_t)m, k ? "\nStation %03d with a name of more than fifty signs in all\t%d" : "\nSoundCloud", k, k == 128);
    return m;
}
static int cats_ok(void) {
    view keep = g_v;
    int ok;
    g_v.ncat = 3;
    g_catcut = 1; g_catasks = 0;
    cats_read(cats_stub);
    ok = g_v.ncat == 3;                                     /* half a list does not count */
    g_catcut = g_catasks = 0;
    cats_read(cats_stub);
    ok = ok && g_catasks > 1 && g_v.ncat == RADIO_MAX_STATIONS + 1 && g_v.cat == 128 && !strcmp(g_v.cats[0], "SoundCloud") &&
         !strncmp(g_v.cats[128], "Station 128 with", 16) && g_v.catfav[128] && !g_v.catfav[127];
    for (int k = 1; k <= RADIO_MAX_STATIONS; k++) ok = ok && atoi(g_v.cats[k] + 8) == k;
    g_v = keep;
    return ok;
}
// ---------------- preview on a PC ----------------
/* The canvas's top left w x h over a mid-grey "game"; with busy, once more below it over stripes and colour ramps. */
static int ppm(const char *path, int w, int h, int busy) {
    FILE *f = fopen(path, "wb");
    if (!f) return 0;
    fprintf(f, "P6\n%d %d\n255\n", w, busy ? 2 * h : h);
    for (int r = 0; r < (busy ? 2 * h : h); r++)
        for (int x = 0, y = r % h; x < w; x++) {
            uint32_t v = g_canvas[y * W + x];
            unsigned ia = 255 - (v >> 24), bg[3] = { 96, 110, 120 };
            if (r >= h) { int s = ((x + y) / 14) & 1; bg[0] = s ? 235 : 40 + x / 3; bg[1] = s ? 220 : 160 - y / 2; bg[2] = s ? 200 : 60 + (x ^ y) % 160; }
            fputc((int)((v & 0xFF) + bg[0] * ia / 255), f); fputc((int)(((v >> 8) & 0xFF) + bg[1] * ia / 255), f); fputc((int)(((v >> 16) & 0xFF) + bg[2] * ia / 255), f);
        }
    return fclose(f) == 0;
}
static uint32_t fnv(const void *p, size_t n) {
    uint32_t h = 2166136261u;
    for (const uint8_t *b = p; n--; b++) h = (h ^ *b) * 16777619u;
    return h;
}
/* The card's layer: every texel exactly once, inside its tw x th tiles. */
static int toast_tiles_ok(void) {
    static uint32_t col[TOAST_W * TOAST_H]; static uint8_t alpha[TOAST_W * TOAST_H], seen[TOAST_W * TOAST_H];
    to_tiles(col, alpha, TOAST_W, (uint32_t)toast_h());
    memset(seen, 0, sizeof seen);
    for (uint32_t y = 0; y < (uint32_t)toast_h(); y++)
        for (uint32_t x = 0; x < TOAST_W; x++) {
            uint32_t i = tile_index(x, y, TOAST_W);
            if (i >= TOAST_W * (uint32_t)toast_h() || seen[i]++ || col[i] != g_canvas[y * W + x]) return 0;
        }
    return 1;
}
/* What a tick of the card's bar sends: the most tiles of its eight that differ from the picture the buffer holds, the
   one of two seconds before (the pictures take turns in the two buffers), over a short title and around the hour of
   a long one, for both sizes of the card. Returns 1 when a tick sends at most two tiles, three only where a minute
   turns as the bar crosses into the next tile. */
static int tick_ok(const char *covers) {
    static const struct { const char *title; int from, to, dur; } t[] = {
        { "Demo Artist - First Light", 0, 208, 208 }, { "Late Night Drive Mixes - Part Two", 3500, 3700, 4980 } };
    static uint32_t col[2][TOAST_W * TOAST_H]; static uint8_t alpha[2][TOAST_W * TOAST_H];
    int most = 0, count[9] = { 0 }, keep = g_card_small;
    for (int size = 0; size < 2; size++)
    for (size_t c = 0; c < sizeof t / sizeof *t; c++)
        for (int el = t[c].from; el < t[c].to; el++) {
            g_card_small = size;
            for (int k = 0; k < 2; k++) {
                draw_toast(t[c].title, "Demo Artist", "SoundCloud", covers, "sample-cover", el + 2 * k, t[c].dur);
                to_tiles(col[k], alpha[k], TOAST_W, (uint32_t)toast_h());
            }
            int n = 0;
            for (size_t i = 0; i < TOAST_W * (size_t)toast_h() / TILE_TEXELS; i++)
                n += memcmp(col[0] + i * TILE_TEXELS, col[1] + i * TILE_TEXELS, TILE_TEXELS * 4) ||
                     memcmp(alpha[0] + i * TILE_TEXELS, alpha[1] + i * TILE_TEXELS, TILE_TEXELS) ? 1 : 0;
            if (n > most) most = n;
            count[n]++;
        }
    g_card_small = keep;
    printf("tick tiles: most %d; seconds with 0, 1, 2, 3 tiles: %d %d %d %d\n", most, count[0], count[1], count[2], count[3]);
    return most <= 3 && count[3] * 100 <= count[1] + count[2];
}

/* What the moving text sends (scroll_text): for each row of both views marked with a title that does not fit, and
   for the on-air card's title, the colour tiles each step changes against the picture before it. Fails when a step
   changes a tile outside the moving rooms or more than MQ_STEP_TILES, when a step's tiles at the rate mq_every gives
   exceed MQ_TILES_S a second, when a moving line does not reach its end (both lines of a row included), or when a
   text that fits moves at all. */
static int marquee_ok(const char *covers) {
    static uint32_t col[2][W * H]; static uint8_t alpha[2][W * H];
    static const char *const long_title = "Artist With A Rather Long Name - The Extended Twelve Inch Club Mix (Remastered 2026)";
    view keep = g_v;
    int keep_large = g_large, most = 0, most_s = 0, steps = 0, bad = 0;
    tile_init();
    snprintf(g_covers, sizeof g_covers, "%s", covers);
    for (int v = 0; v < 2; v++) {
        g_large = !v;
        /* below 0: no row marked with a long text, the on-air card's title moves; from 0: the marked row's first line,
           its second line, or both (and a favourite's star) */
        for (int r = -2, lines = 1; r < list_rows(); lines = r < 0 || lines == 3 ? (r++, 1) : lines + 1) {
            memset(&g_v, 0, sizeof g_v);
            g_v.ncat = 1; g_v.audible = 1; g_v.vol = 35; g_v.elapsed = 61; g_v.dur = 298; g_v.total = list_rows(); g_v.cur = -1;
            g_v.nnames = list_rows(); g_v.sel = r < 0 ? 0 : r;
            snprintf(g_v.nttl, sizeof g_v.nttl, "%s", r == -1 ? long_title : r == -2 ? "" : "First Light");
            snprintf(g_v.now, sizeof g_v.now, "%s", long_title);   /* -2: a title on two lines whose second line moves */
            snprintf(g_v.nart, sizeof g_v.nart, "Demo Artist");
            for (int i = 0; i < list_rows(); i++) {
                snprintf(g_v.names[i], 256, "%s", i == r && lines & 1 ? long_title : "Demo Artist");
                snprintf(g_v.sub[i], 96, "%s", i == r && lines & 2 ? long_title : "Night Bus");
                snprintf(g_v.pkey[i], 256, "sample-cover");
                g_v.fav[i] = lines == 3;
            }
            memset(&g_mq, 0, sizeof g_mq);
            uint64_t now = 1000;
            g_mq.now = now; draw(); g_mq.now = now; draw();   /* the second draw knows what the first saw */
            to_tiles(col[0], alpha[0], W, H);
            int moved = 0, ended = 0;
            for (int s = 0; s < 400 && !ended; s++) {
                now = g_mq.next > now ? g_mq.next : now + 1;
                if (!mq_tick(now)) continue;
                ended = g_mq.phase == 2;
                draw();
                to_tiles(col[1], alpha[1], W, H);
                int n = 0, outside = 0;
                for (int i = 0; i < W * H / (int)TILE_TEXELS; i++)
                    if (memcmp(col[0] + (size_t)i * TILE_TEXELS, col[1] + (size_t)i * TILE_TEXELS, TILE_TEXELS * 4)) n++;
                outside = n > g_mq.moved || n > MQ_STEP_TILES;
                int per_s = n * 1000 / mq_every();
                if (n > most) most = n;
                if (per_s > most_s) most_s = per_s;
                if (outside || per_s > MQ_TILES_S) { printf("marquee: %s view, row %d, lines %d: %d tiles a step, %d a second\n", g_large ? "large" : "classic", r, lines, n, per_s); bad = 1; }
                memcpy(col[0], col[1], sizeof col[0]);
                moved++;
                steps++;
            }
            int both = r >= 0 ? (lines & 1 ? g_mq.off[MQ_ROW] == g_mq.over[MQ_ROW] : 1) && (lines & 2 ? g_mq.off[MQ_ROW2] == g_mq.over[MQ_ROW2] : 1) : 1;
            if (!moved || !ended || !both) { printf("marquee: %s view, row %d, lines %d: %s\n", g_large ? "large" : "classic", r, lines, moved ? "did not reach the end" : "nothing moved"); bad = 1; }
        }
        /* nothing cut: nothing moves */
        memset(&g_mq, 0, sizeof g_mq);
        for (int i = 0; i < list_rows(); i++) { snprintf(g_v.names[i], 256, "Night Bus"); snprintf(g_v.sub[i], 96, "Demo Artist"); }
        snprintf(g_v.nttl, sizeof g_v.nttl, "First Light");
        draw(); draw();
        for (uint64_t now = 0; now < 20000; now += 100) if (mq_tick(now)) { puts("marquee: a text that fits moves"); bad = 1; break; }
    }
    printf("marquee: %d steps, most %d colour tiles a step, most %d a second\n", steps, most, most_s);
    g_v = keep;
    g_large = keep_large;
    memset(&g_mq, 0, sizeof g_mq);
    return !bad;
}
/* Every language, both views, every tab, panel and state and both cards: no fixed text of the menu is shortened,
   none overlaps its neighbour (g_ui_cut), and the messages the menu writes fit their line. */
/* A page of add_view.h as it looks in use. */
static void add_sample(int page) {
    static char *const what[][2] = { { "Mira Sol", "dlna" }, { "Night Bus Sessions", "smb" }, { "Kreis Nord", "web" }, { "http://192.0.2.20:8096", "http://192.0.2.20:8096" }, { "Lowend", "jellyfin" } };
    memset(&g_add, 0, sizeof g_add);
    g_add.page = page;
    if (page == AP_NONE || page == AP_MENU || page == AP_STATION || page == AP_JLOGIN || page == AP_SHOST || page == AP_WEBDIR || page == AP_JCODE) g_add.nrow = 0;
    else { g_add.nrow = 5; g_add.rows_of = page; for (int i = 0; i < 5; i++) { g_add.row[i].name = what[i][0]; g_add.row[i].id = what[i][1]; } }
    snprintf(g_add.f[AF_JHOST], 500, "http://192.0.2.20:8096"); snprintf(g_add.f[AF_HOST], 500, "NAS"); snprintf(g_add.f[AF_NAME], 500, "Harbour FM"); snprintf(g_add.f[AF_PASS], 500, "geheim");
    snprintf(g_add.share, sizeof g_add.share, "Music"); snprintf(g_add.server, sizeof g_add.server, "NAS"); snprintf(g_add.code, sizeof g_add.code, "482913");
    g_add.files = 12; g_add.sel = page == AP_SHOST ? 2 : page == AP_SC ? 1 : 0; g_add.sure = page == AP_SC ? 2 : 0;
    if (page == AP_SOURCES) add_count(g_add.msg, sizeof g_add.msg, A_SCANNED, 1234);
}
static int ui_ok_dev(void) {
    view keep = g_v;
    int keep_large = g_large, keep_small = g_card_small, keep_lang = g_lang, keep_set = g_lang_set, bad = 0;
    for (int lang = 0; lang < LANGS; lang++) {
        g_lang = lang;
        for (int v = 0; v < 2; v++)
            for (int s = 0; s < 22 + AP_PAGES; s++) {
                g_large = !v;
                memset(&g_v, 0, sizeof g_v);
                snprintf(g_v.cats[0], 48, "SoundCloud"); snprintf(g_v.cats[1], 48, "Harbour FM");
                g_v.ncat = 2; g_v.mus = -1; g_v.audible = 1; g_v.vol = 100; g_v.volfoot = 1; g_v.elapsed = 3700; g_v.dur = 4980;
                g_v.total = 600; g_v.sel = 598; g_v.first = 595; g_v.cur = -1; g_v.nnames = 4;
                for (int i = 0; i < 4; i++) { snprintf(g_v.names[i], 256, "Night Bus"); snprintf(g_v.sub[i], 96, "Mira Sol"); g_v.fav[i] = i % 2; }
                snprintf(g_v.now, sizeof g_v.now, "Mira Sol - Night Bus");
                g_lang_set = s == 12 ? L_UK : -1;
                add_sample(s < 22 ? 0 : s - 22);
                if (s == 22) { g_v.find = 1; g_add.edit = AF_PASS + 1; g_add.set = 2; snprintf(g_v.ftext, sizeof g_v.ftext, "geheim"); }
                switch (s) {
                case 0: g_v.nsrc = 3; break;
                case 1: g_v.tab = 1; break;
                case 2: g_v.tab = 2; g_v.bstate = 1; break;
                case 3: g_v.tab = 2; g_v.bview = 1; break;
                case 4: g_v.tab = 3; g_v.mview = 5; break;
                case 5: g_v.tab = 3; g_v.mview = 2; snprintf(g_v.mgroup, sizeof g_v.mgroup, "Mira Sol"); break;
                case 6: case 12: g_v.opt = 1; g_v.o_foot = s == 6 ? 0 : 1; g_v.o_notify = g_v.o_shuffle = s == 12; g_card_small = s == 6; break;
                case 7: g_v.web = 1; break;
                case 8: g_v.onrow = 1; break;
                case 9: g_v.offline = 1; break;
                case 10: g_v.paused = 1; g_v.nnames = 0; g_v.tab = 3; g_v.ncat = 2; g_v.total = 0; break;
                case 11: g_v.audible = 0; g_v.now[0] = 0; g_v.nnames = 0; g_v.total = 0; g_v.tab = 1; g_v.volfoot = 0; break;
                case 13: g_v.tab = 2; g_v.bstate = 0; g_v.bview = 1; g_v.nnames = 0; break;
                case 14: g_v.tab = TAB_FAV; g_v.cur = g_v.sel; break;   /* the favourites, cross pauses the one that plays */
                case 15: g_v.tab = TAB_FAV; g_v.nnames = 0; g_v.total = 0; snprintf(g_v.addr, sizeof g_v.addr, "http://192.168.100.100:9180"); break;
                case 16: g_v.tab = TAB_FIND; find_heads(0); g_v.sel = 0; g_v.fresh = 1; g_v.total = FIND_HEAD; break;
                case 17: g_v.tab = TAB_FIND; g_v.xview = X_FOUND; break;
                case 18: g_v.tab = TAB_FIND; g_v.xview = 1; g_v.nnames = g_v.total = 0; break;
                case 19: g_v.find = 1; snprintf(g_v.ftext, sizeof g_v.ftext, "a search that is a good deal longer than its field is wide"); break;
#ifdef _WIN32
                case 21: g_v.opt = g_v.keys = g_v.kwait = 1; g_v.ksel = 3; tr_fmt(g_v.knote, sizeof g_v.knote, T(T_KEY_USED), T(T_KEY_SOURCE)); break;
#endif
                case 20: g_v.opt = 1; g_v.osel = OPT_ROWS - 1; g_v.o_fade = 12; g_v.o_bass = g_v.o_speed = g_v.o_rev = 100; break;
                }
                g_ui_cut = 0;
                draw();
                if (g_ui_cut) { printf("layout: %s, %s view, case %d: %d fixed texts do not fit, the last \"%s\"\n", LANG_CODE[lang],
                                    g_large ? "large" : "classic", s, g_ui_cut, g_ui_what); bad = 1; }
            }
        for (int sm = 0; sm < 2; sm++) {
            g_card_small = sm;
            g_ui_cut = 0;
            draw_toast("First Light", "Demo Artist", "SoundCloud", ".", "none", 95, 262);
            if (g_ui_cut) { printf("layout: %s, %s card: the label does not fit\n", LANG_CODE[lang], sm ? "small" : "large"); bad = 1; }
        }
        for (int v = 0; v < 2; v++)                         /* what the pages that add content say: on two lines at most */
            for (int i = A_SEARCHING; i < A_TEXTS; i++) {
                if (i == A_RESCAN || i == A_RESCAN_SUB) continue;
                g_large = !v; g_ui_cut = 0;
                add_message(AT(i), 0, INK);
                if (g_ui_cut) { printf("layout: %s: \"%s\" is too long\n", LANG_CODE[lang], AT(i)); bad = 1; }
            }
        /* the messages the menu writes itself: whole in the classic view's line (236 px, 12 px at least) and the large
           view's key line (HINT_TS - 5 at least) */
        static const int msg[] = { T_PRESS_AGAIN, T_FULL, T_NOT_WRITTEN, T_FAV_FULL };
        for (size_t i = 0; i < sizeof msg / sizeof *msg; i++) {
            const char *m = tr_in(lang, msg[i]);
            if (text_width(m, 12) > 236 || text_width(m, HINT_TS - 5) > W - 52)
                { printf("layout: %s: \"%s\" does not fit its line\n", LANG_CODE[lang], m); bad = 1; }
        }
    }
    add_sample(0);
    g_v = keep; g_large = keep_large; g_card_small = keep_small; g_lang = keep_lang; g_lang_set = keep_set;
    g_ui_cut = 0;
    printf("layout: %d languages checked\n", LANGS);
    return !bad;
}
static int ui_ok(void) {                                    /* with the names of the PS5's, an Xbox controller's and the keyboard's keys */
    int keep = g_dev, ok = 1;
    const char *only = getenv("CHECK_DEV");                  /* one of them, to check all three at the same time */
    for (g_dev = DEV_PS; g_dev <= DEV_KEYS; g_dev++) if (!only || atoi(only) == g_dev) ok &= ui_ok_dev();
    g_dev = keep;
    return ok;
}

static int toast_preview(const char *covers, const char *out) {
    char p[600];
    static const struct { const char *file, *title, *source, *name; int busy, el, dur; } c[] = {
        { "toast-track", "Demo Artist - First Light", "SoundCloud", "sample-cover", 0, 38, 208 },
        { "toast-station", "Pastel Arcade - Velvet Static 808 / Digital Lagoon", "Moonwave Avenue", "no such picture", 0, 0, 0 },
        { "toast-long", "Artist With A Rather Long Name feat. Another One - The Extended Twelve Inch Club Mix (Remastered 2026)",
          "Late Night Drive Mixes", "sample-cover", 0, 1375, 4980 },
        { "toast-on-bg", "Demo Artist - First Light", "SoundCloud", "sample-cover", 1, 38, 208 },
    };
    tile_init();
    for (size_t k = 0; k < sizeof c / sizeof *c; k++) {
        draw_toast(c[k].title, "", c[k].source, covers, c[k].name, c[k].el, c[k].dur);
        if (!toast_tiles_ok()) return 3;
        snprintf(p, sizeof p, "%s/%s.ppm", out, c[k].file);
        if (!ppm(p, TOAST_W, TOAST_H, c[k].busy)) return 4;
    }
    if (!tick_ok(covers)) return 5;
    puts("ok");
    return 0;
}

/* The Music tab by albums, then one album open; pictures from `covers` by the first entry's name. */
static int music_preview(const char *covers, const char *out) {
    static const struct { const char *album, *first; int n; } al[] = {
        { "Backroom", "Copper Robots - Rotation 707", 16 }, { "Daybreak Lab", "Copper Robots - Once Again Tonight", 14 },
        { "First Light", "Demo Artist - First Light", 1 }, { "Grey Harbour", "Otis Wren - Grey Harbour", 5 },
        { "Rented Electric Moments", "Copper Robots - Give The Night Back To Us", 13 }, { "Shade of Grey", "Rowan Bell - Why Not", 5 },
        { "Sun Caravan", "Breeze - La Dame de Cuivre", 10 }, { "Unknown", "Track 01", 7 },
    };
    static const char *const songs[] = { "Once Again Tonight", "Aeroplane Hum", "Analog Heart", "Louder, Brighter, Quicker, Bolder",
                                         "Chromadolls", "Nightglass", "Sidekicks", "Low Tide" };
    char p[600];
    snprintf(g_mcovers, sizeof g_mcovers, "%s", covers);
    snprintf(g_v.now, sizeof g_v.now, "Copper Robots - Analog Heart");
    g_v.vol = 35; g_v.elapsed = 61; g_v.dur = 298; g_v.audible = 1; g_v.mus = 4; g_v.cat = 4; g_v.ncat = 4;
    g_v.tab = 3; g_v.mview = 3; g_v.total = 23; g_v.first = 0; g_v.cur = 1; g_v.sel = 1; g_v.nnames = ROWS;
    for (int i = 0; i < ROWS; i++) {
        snprintf(g_v.names[i], 256, "%s", al[i].album);
        tr_count(g_v.sub[i], 48, g_lang, T_N_TITLES, al[i].n);
        snprintf(g_v.pkey[i], 256, "%s", al[i].first);
    }
    draw();
    snprintf(p, sizeof p, "%s/music-albums.png", out);
    if (!png_write(p, W, H, 1)) return 4;
    snprintf(g_v.mgroup, sizeof g_v.mgroup, "Daybreak Lab");
    g_v.total = 14; g_v.cur = 2; g_v.sel = 3;
    for (int i = 0; i < ROWS; i++) {
        snprintf(g_v.names[i], 256, "Copper Robots - %s", songs[i]);
        snprintf(g_v.sub[i], 48, "Daybreak Lab");
        snprintf(g_v.pkey[i], 256, "%s", g_v.names[i]);
        g_v.idx[i] = 40 + i;
    }
    draw();
    snprintf(p, sizeof p, "%s/music-album.png", out);
    if (!png_write(p, W, H, 1)) return 4;
    puts("ok");
    return 0;
}

/* The pictures for the README (tools/screenshots.mjs): every tab and panel and the card, with the names of the web
   page's sample data (SAMPLE_SC, SAMPLE_FOUND, SAMPLE_MUSIC in web/index.html), so that both show the same library.
   Pictures come from `pics` (<name>.jpg, the name as the player stores it); each view goes to <out>/<view>.pam, RGBA
   with straight alpha, over nothing. A row or the on-air card without its picture fails the run. */
static int pam(const char *dir, const char *name, int w, int h) {
    char p[600];
    snprintf(p, sizeof p, "%s/%s.pam", dir, name);
    FILE *f = fopen(p, "wb");
    if (!f) return 0;
    fprintf(f, "P7\nWIDTH %d\nHEIGHT %d\nDEPTH 4\nMAXVAL 255\nTUPLTYPE RGB_ALPHA\nENDHDR\n", w, h);
    for (int y = 0; y < h; y++)
        for (int x = 0; x < w; x++) {
            uint32_t v = g_canvas[y * W + x];
            unsigned a = v >> 24;
            for (int k = 0; k < 3; k++) {
                unsigned c = (v >> (8 * k)) & 0xFF;
                c = a ? (c * 255 + a / 2) / a : 0;
                fputc(c > 255 ? 255 : (int)c, f);
            }
            fputc((int)a, f);
        }
    return fclose(f) == 0;
}
static void demo_rows(int n, const char *const *names, const char *const *subs, const char *const *keys) {
    g_v.nnames = n;
    for (int i = 0; i < n; i++) {
        snprintf(g_v.names[i], 256, "%s", names[i]);
        snprintf(g_v.sub[i], sizeof g_v.sub[i], "%s", subs ? subs[i] : "");
        snprintf(g_v.pkey[i], 256, "%s", keys ? keys[i] : names[i]);
        g_v.rgenre[i][0] = g_v.rkey[i][0] = 0;
    }
}
/* One view to <out>/<name>.pam, or <name>-classic.pam for the classic view. The rows are given from the list's start;
   the page with the marked row is shown, as the menu shows it. */
static int demo_shot(const char *out, const char *name) {
    static view keep;
    char file[80];
    int f = g_v.opt || g_v.web ? 0 : g_v.sel - g_v.sel % list_rows();
    keep = g_v;
    if (f > 0 && f < g_v.nnames) {
        for (int i = 0; i + f < g_v.nnames; i++) {
            memcpy(g_v.names[i], g_v.names[i + f], sizeof g_v.names[i]); memcpy(g_v.sub[i], g_v.sub[i + f], sizeof g_v.sub[i]);
            memcpy(g_v.pkey[i], g_v.pkey[i + f], sizeof g_v.pkey[i]); memcpy(g_v.rgenre[i], g_v.rgenre[i + f], sizeof g_v.rgenre[i]);
            memcpy(g_v.rkey[i], g_v.rkey[i + f], sizeof g_v.rkey[i]); g_v.idx[i] = g_v.idx[i + f];
            g_v.fav[i] = g_v.fav[i + f]; g_v.kind[i] = g_v.kind[i + f];
        }
        g_v.nnames -= f; g_v.first = f;
    }
    draw();
    int ok = g_now_pic.ok;                                  /* every picture there */
    if (!ok) printf("demo: %s: no picture for what plays, %s\n", name, g_v.now);
    for (int i = 0; !g_v.opt && !g_v.web && i < g_v.nnames && i < list_rows(); i++)
        if (!g_row_pic[i].ok) { printf("demo: %s: no picture for %s\n", name, g_row_pic[i].name); ok = 0; }
    g_v = keep;
    snprintf(file, sizeof file, "%s%s", name, g_large ? "" : "-classic");
    return pam(out, file, W, H) && ok;
}
static int demo_preview(const char *pics, const char *out) {
    static const char *const sc[14][3] = {                  /* the list's name, artist, title (SAMPLE_SC) */
        { "Horst Haller @ Fusion 2026 _ Der Floor ist Lava auf der Extravaganza", "Horst Haller", "Fusion 2026 | Der Floor ist Lava auf der Extravaganza" },
        { "Avocado - Dave Dinger & Avocado @ Fusion Festival 2026 _ Extravaganza", "Dave Dinger & Avocado", "Fusion Festival 2026 / Extravaganza" },
        { "Rad.Lez - __ Rad.Lez @ Fusion Festival 2026 __ Luftschloss", "Rad.Lez", "Fusion Festival 2026 // Luftschloss" },
        { "Township Rebellion b2b Fab Massimo - Fusion Festival, Turmbühne 2026", "Township Rebellion b2b Fab Massimo", "Fusion Festival, Turmbühne 2026" },
        { "Hidden Empire @ Sonnendeck - Fusion Festival 2026", "Hidden Empire @ Sonnendeck", "Fusion Festival 2026" },
        { "Fabian Krooss I Fusion Festival 2026 _ Sunset @ FKK", "Fabian Krooss", "Fusion Festival 2026 | Sunset @ FKK" },
        { "MIDAS 104 Live @ FUSION 2026  __ TANZWÜSTE __ JUNE 27", "MIDAS 104 Live", "FUSION 2026 // TANZWÜSTE // JUNE 27" },
        { "Toni Haupt I Fusion Festival 2026 I Sonnendeck", "Toni Haupt", "Fusion Festival 2026 I Sonnendeck" },
        { "Mila Stern - Fusion 2026 - ФУЗИОН - Tanzwüste", "Mila Stern", "Fusion 2026 - ФУЗИОН - Tanzwüste" },
        { "LYDIA EISENBLÄTTER [OAM] - Lydia Eisenblätter live at Fusion 2026 Oaky Doaky Stage", "LYDIA EISENBLÄTTER [OAM]", "Lydia Eisenblätter live at Fusion 2026 Oaky Doaky Stage" },
        { "Oliver Koletzki - OliverKoletzki @ Fusion Festival 2026, Sonnendeck", "Oliver Koletzki", "Fusion Festival 2026, Sonnendeck" },
        { "NUAH @ Tanzwüste - Fusion Festival 2026", "NUAH @ Tanzwüste", "Fusion Festival 2026" },
        { "MARIA Die RUHE (LiVE Set & LiVE Vocals ) - Opening TANZWÜSTE @ FUSION Festival 2026", "MARIA Die RUHE", "Opening TANZWÜSTE @ FUSION Festival 2026" },
        { "madmotormiquel fusion festival 2026 - oaky d'oaky", "madmotormiquel", "Fusion Festival 2026 - oaky d'oaky" } };
    static const char *const st[15][3] = {                  /* name, genre, the directory's line (SAMPLE_FOUND); the first twelve in the list */
        { "Bassdrive", "drum and bass", "drum and bass - US - 128 kbit/s" },
        { "Radio Paradise Main Mix (EU) 320k AAC", "eclectic", "eclectic - US - 320 kbit/s" },
        { "SomaFM Groove Salad (128k MP3)", "ambient", "ambient - US - 128 kbit/s" },
        { "SomaFM DEF CON Radio (128k AAC)", "ambient", "ambient - US - 128 kbit/s" },
        { "FluxFM", "alternative", "alternative - DE - 320 kbit/s" },
        { "NTS Radio 1", "community radio", "community radio - GB - 128 kbit/s" },
        { "ByteFM (192k)", "indie", "indie - DE - 192 kbit/s" },
        { "Radio Swiss Jazz", "jazz", "jazz - CH - 96 kbit/s" },
        { "80s80s Radio", "80s", "80s - DE - 192 kbit/s" },
        { "FLUX FM ChillHop – Chill Beats and LoFi HipHop", "chillout", "chillout - DE - 320 kbit/s" },
        { "BBC Radio 1Xtra (128k)", "hip hop", "hip hop - GB - 128 kbit/s" },
        { "WWSU", "college", "college - US - 128 kbit/s" },
        { "Ibiza Global Radio", "dance", "dance - ES - 128 kbit/s" },
        { "Radio FG 98.2", "house", "house - FR - 128 kbit/s" },
        { "UK Bass Radio", "breakbeat hardcore", "breakbeat hardcore - GB - 128 kbit/s" } };
    static const char *const al[7][2] = {                   /* the albums and their first entry (SAMPLE_MUSIC) */
        { "8-bit lagerfeuer", "pornophonique - sad robot" }, { "Curses From Past Times", "ProleteR - April Showers" },
        { "Free 20s Jazz Collection", "Bennie Moten - Kater St. Rag" }, { "Jazz Sampler", "Kevin MacLeod - Night on the Docks - Sax" },
        { "Public Domain", "Tryad - The Final Rewind" }, { "The Open Goldberg Variations", "Kimiko Ishizaka - Aria" },
        { "The Slip", "Nine Inch Nails - Discipline" } };
    static const int al_n[7] = { 3, 3, 3, 2, 3, 3, 2 };
    static const char *const album[] = { "ProleteR - April Showers", "ProleteR - Downtown Irony", "ProleteR - Soul Key" },
        *const album_f[] = { "Curses From Past Times", "Curses From Past Times", "Curses From Past Times" };
    static const int found[6] = { 12, 13, 14, 0, 5, 4 };     /* the most listened of the directory: three new, three in the list */
    static char aln_t[7][48];                               /* the counted texts, in the menu's language */
    const char *aln[7], *alk[7], *aln_k[7], *a[ROWS], *t[ROWS], *k[ROWS];
    for (int i = 0; i < 7; i++) { tr_count(aln_t[i], sizeof aln_t[i], g_lang, T_N_TITLES, al_n[i]); aln[i] = aln_t[i]; alk[i] = al[i][1]; aln_k[i] = al[i][0]; }
    int ok = 1;
    for (int v = 0; v < 2; v++) {                           /* the large view, then the classic one */
        g_large = !v;
        memset(&g_v, 0, sizeof g_v);
        snprintf(g_covers, sizeof g_covers, "%s", pics); snprintf(g_icons, sizeof g_icons, "%s", pics);
        snprintf(g_mcovers, sizeof g_mcovers, "%s", pics); snprintf(g_cache, sizeof g_cache, "%s", pics);
        snprintf(g_v.cats[0], 48, "SoundCloud");
        for (int i = 0; i < 12; i++) snprintf(g_v.cats[i + 1], 48, "%s", st[i][0]);
        snprintf(g_v.cats[13], 48, "Music");
        g_v.ncat = 14; g_v.mus = 13; g_v.cat = 0;               /* a SoundCloud track plays, as on the web page */
        snprintf(g_v.now, sizeof g_v.now, "%s", sc[4][0]);
        snprintf(g_v.nart, sizeof g_v.nart, "%s", sc[4][1]); snprintf(g_v.nttl, sizeof g_v.nttl, "%s", sc[4][2]);
        g_v.nsrc = 1;
        g_v.vol = 35; g_v.elapsed = 2730; g_v.dur = 7260; g_v.audible = 1;
        snprintf(g_v.addr, sizeof g_v.addr, "http://192.168.1.40:9180");

        for (int i = 0; i < ROWS; i++) { a[i] = sc[i][1]; t[i] = sc[i][2]; k[i] = sc[i][0]; }   /* artist above, title below */
        g_v.tab = 0; demo_rows(ROWS, a, t, k); g_v.total = 14; g_v.cur = 4; g_v.sel = 1;
        g_v.fav[4] = 1;                                         /* the web page's sample favourites */
        ok &= demo_shot(out, "menu-soundcloud");
        g_v.fav[4] = 0;
        {   /* the favourites: two tracks, a station, two music files (the /api/favs sample in web/index.html) */
            static char fs[5][96];
            const char *fn[5] = { sc[4][1], st[2][0], "ProleteR - April Showers", sc[8][1], "Nine Inch Nails - Discipline" };
            const char *fk[5] = { sc[4][0], st[2][0], fn[2], sc[8][0], fn[4] }, *fsp[5];
            tr_fmt(fs[0], sizeof fs[0], "%s - SoundCloud", sc[4][2]);
            tr_fmt(fs[1], sizeof fs[1], "%s - %s", st[2][1], T(T_STATION));
            tr_fmt(fs[2], sizeof fs[2], "%s - Net", "Curses From Past Times");
            tr_fmt(fs[3], sizeof fs[3], "%s - SoundCloud", sc[8][2]);
            tr_fmt(fs[4], sizeof fs[4], "%s - Jellyfin", "The Slip");
            for (int i = 0; i < 5; i++) fsp[i] = fs[i];
            g_v.tab = TAB_FAV; demo_rows(5, fn, fsp, fk); g_v.total = 5; g_v.cur = 0; g_v.sel = 1;
            for (int i = 0; i < 5; i++) { g_v.fav[i] = 1; g_v.kind[i] = i == 1 ? 1 : i == 2 || i == 4 ? 2 : 0; }
            ok &= demo_shot(out, "menu-favorites");
            memset(g_v.fav, 0, sizeof g_v.fav); memset(g_v.kind, 0, sizeof g_v.kind);
        }
        g_v.cur = -1;
        for (int i = 0; i < ROWS; i++) { a[i] = st[i][0]; t[i] = st[i][1]; }
        g_v.tab = 1; demo_rows(ROWS, a, t, NULL); g_v.total = 12; g_v.sel = 0;
        ok &= demo_shot(out, "menu-stations");
        g_v.tab = 2; g_v.bstate = 1;                            /* Browse: its genre rows have no pictures, so only the stations */
        for (int i = 0; i < 6; i++) { a[i] = st[found[i]][0]; t[i] = st[found[i]][2]; }
        g_v.bview = 1; demo_rows(6, a, t, NULL); g_v.total = 6; g_v.sel = 0;
        for (int i = 0; i < 6; i++) snprintf(g_v.rgenre[i], 24, "%s", st[found[i]][1]);
        ok &= demo_shot(out, "menu-browse-results");
        g_v.bview = 0; memset(g_v.rgenre, 0, sizeof g_v.rgenre);
        g_v.tab = 3; g_v.mview = 3; demo_rows(7, aln_k, aln, alk); g_v.total = 7; g_v.sel = 1;
        ok &= demo_shot(out, "menu-music-albums");
        snprintf(g_v.mgroup, sizeof g_v.mgroup, "Curses From Past Times"); demo_rows(3, album, album_f, NULL); g_v.total = 3; g_v.sel = 0;
        for (int i = 0; i < 3; i++) g_v.idx[i] = 6 + i;
        ok &= demo_shot(out, "menu-music-album");
        g_v.mgroup[0] = 0; g_v.mview = 0;
        g_v.opt = 1; g_v.osel = 4; g_v.o_speed = 100; g_v.o_fade = 4; g_v.o_vol = 35; g_v.o_fvol = 40; g_v.o_foot = 1; g_v.o_notify = 1; g_v.o_shuffle = 1;
        ok &= demo_shot(out, "menu-settings");
        g_v.opt = 0; g_v.web = 1;
        ok &= demo_shot(out, "menu-phone");
    }
    for (int s = 0; s < 2; s++) {                           /* the now-playing card, large and small */
        g_card_small = s;
        draw_toast(sc[4][2], sc[4][1], "SoundCloud", pics, sc[4][0], 2730, 7260);
        ok &= g_toast_pic.ok && pam(out, s ? "toast-music-small" : "toast-music", TOAST_W, toast_h());
    }
    g_card_small = 0;
    draw_toast("A nicely chilled plate of ambient beats and grooves", "", st[2][0], pics, st[2][0], 0, 0);
    ok &= g_toast_pic.ok && pam(out, "toast-station", TOAST_W, toast_h());
    if (!ok) return 4;
    puts("ok");
    return 0;
}

/* The pictures to judge the moving title, the SoundCloud rows, the settings and both cards by: PNGs over a mid-grey
   "game" into `out`, pictures from `pics` (sample-cover.png). */
static int shots_preview(const char *pics, const char *out) {
    static const char *const sc[][3] = {                    /* list name, artist, title */
        { "Demo Artist - First Light", "Demo Artist", "First Light" },
        { "KORVEN - DuskRoom", "KORVEN And The Late Night Recording Collective", "DuskRoom [30.11.2025] - Extended Late Night Recording With Guests" },
        { "Kreis Nord - NEST", "Kreis Nord", "NEST Lindau Nov 2016" },
        { "tomvelde - Gather16", "tomvelde", "Tom Velde Wiesenpfad Gather16" },
        { "Mira Sol - Night Bus", "Mira Sol", "Night Bus" },
        { "Neon Ferry - Pier 9", "Neon Ferry", "Pier 9" },
        { "Low Tide Club - Harbour Lights", "Low Tide Club", "Harbour Lights (Live Set)" },
        { "The Quiet Hours - Fog Machine", "The Quiet Hours", "Fog Machine" } };
    static const char *const cards[][5] = {                 /* file, title, artist, source, picture name */
        { "short", "First Light", "Demo Artist", "SoundCloud", "sample-cover" },
        { "long", "DuskRoom [30.11.2025] Extended Late Night Recording", "KORVEN", "SoundCloud", "sample-cover" },
        { "verylong", "Artist With A Rather Long Name feat. Another One - The Extended Twelve Inch Club Mix (Remastered 2026)", "",
          "Late Night Drive Mixes On A Very Long Folder Name", "sample-cover" },
        { "station", "Pastel Arcade - Velvet Static 808 / Digital Lagoon", "", "Moonwave Avenue", "no such picture" } };
    char p[600];
    int ok = 1;
    tile_init();
    snprintf(g_covers, sizeof g_covers, "%s", pics); snprintf(g_icons, sizeof g_icons, "%s", pics);
    for (int v = 0; v < 2; v++) {
        g_large = !v;
        const char *suffix = g_large ? "" : "-classic";
        memset(&g_v, 0, sizeof g_v);
        snprintf(g_v.cats[0], 48, "SoundCloud");
        g_v.ncat = 1; g_v.audible = 1; g_v.vol = 35; g_v.elapsed = 95; g_v.dur = 262; g_v.tab = 0;
        snprintf(g_v.now, sizeof g_v.now, "%s", sc[0][0]);
        snprintf(g_v.nart, sizeof g_v.nart, "%s", sc[0][1]); snprintf(g_v.nttl, sizeof g_v.nttl, "%s", sc[0][2]);
        g_v.nsrc = 3; g_v.scsrc = 1; snprintf(g_v.scname, sizeof g_v.scname, "Late Night Mixes");
        g_v.nnames = list_rows(); g_v.total = 42; g_v.cur = 0; g_v.sel = 1;
        for (int i = 0; i < list_rows(); i++) {                /* as the menu shows SoundCloud: the artist above, the title below */
            snprintf(g_v.names[i], 256, "%s", sc[i][1]); snprintf(g_v.sub[i], 96, "%s", sc[i][2]); snprintf(g_v.pkey[i], 256, "sample-cover");
            g_v.fav[i] = i == 1 || i == 2 || i == 5;
        }
        /* the marked row's two lines at the start, half way, at the end of their way */
        memset(&g_mq, 0, sizeof g_mq);
        uint64_t now = 1000;
        g_mq.now = now; draw(); draw();
        snprintf(p, sizeof p, "%s/marquee-start%s.png", out, suffix);
        ok &= png_write(p, W, H, 1);
        int half = 0;
        for (int s = 0; s < 400 && g_mq.phase != 2; s++) {
            now = g_mq.next;
            if (!mq_tick(now)) continue;
            draw();
            if (!half && g_mq.off[MQ_ROW2] * 2 >= g_mq.over[MQ_ROW2]) {
                half = 1;
                snprintf(p, sizeof p, "%s/marquee-middle%s.png", out, suffix);
                ok &= png_write(p, W, H, 1);
            }
        }
        snprintf(p, sizeof p, "%s/marquee-end%s.png", out, suffix);
        ok &= png_write(p, W, H, 1);
        memset(&g_mq, 0, sizeof g_mq);
        g_v.sel = 4;                                        /* the rows, a short title marked */
        draw();
        snprintf(p, sizeof p, "%s/soundcloud%s.png", out, suffix);
        ok &= png_write(p, W, H, 1);
        {   /* the favourites: tracks, a station, a music file; the playing one marked (cross pauses it) */
            static const char *const fn[5][4] = { { "0", "Demo Artist", "First Light - SoundCloud", "sample-cover" },
                { "1", "Harbour FM", "Info", "sample-cover" }, { "2", "Neon Ferry - Pier 9", "Harbour - PS5", "sample-cover" },
                { "0", "Kreis Nord", "NEST Lindau Nov 2016 - SoundCloud", "sample-cover" },
                { "2", "Mira Sol - Glass Garden", "Glass Garden - USB", "sample-cover" } };
            view keep = g_v;
            g_v.tab = TAB_FAV; g_v.nsrc = 0; g_v.nnames = 5; g_v.total = 5; g_v.cur = 0; g_v.sel = 0;
            for (int i = 0; i < 5; i++) {
                g_v.kind[i] = atoi(fn[i][0]); g_v.fav[i] = 1;
                snprintf(g_v.names[i], 256, "%s", fn[i][1]);
                tr_fmt(g_v.sub[i], sizeof g_v.sub[i], i == 1 ? "%s - %s" : "%s%s", fn[i][2], i == 1 ? T(T_STATION) : "");
                snprintf(g_v.pkey[i], 256, "%s", fn[i][3]);
            }
            draw();
            snprintf(p, sizeof p, "%s/favorites%s.png", out, suffix);
            ok &= png_write(p, W, H, 1);
            g_v.nnames = g_v.total = 0;                         /* none yet */
            draw();
            snprintf(p, sizeof p, "%s/favorites-empty%s.png", out, suffix);
            ok &= png_write(p, W, H, 1);
            g_v = keep;
        }
        g_v.opt = 1; g_v.osel = 6; g_v.o_speed = 100; g_v.o_fade = 4; g_v.o_vol = 35; g_v.o_fvol = 40; g_v.o_foot = 1; g_v.o_notify = 1; g_v.o_shuffle = 1;
        draw();
        snprintf(p, sizeof p, "%s/settings%s.png", out, suffix);
        ok &= png_write(p, W, H, 1);
    }
    for (int s = 0; s < 2; s++) {
        g_card_small = s;
        for (size_t c = 0; c < sizeof cards / sizeof *cards; c++) {
            int station = !strcmp(cards[c][0], "station");
            draw_toast(cards[c][1], cards[c][2], cards[c][3], pics, cards[c][4], station ? 0 : 1375, station ? 0 : 4980);
            if (!toast_tiles_ok()) ok = 0;
            snprintf(p, sizeof p, "%s/card-%s-%s.png", out, s ? "small" : "large", cards[c][0]);
            ok &= png_write(p, TOAST_W, toast_h(), 1);
        }
    }
    g_card_small = 0;
    if (!ok) return 4;
    puts("ok");
    return 0;
}

int main(int argc, char **argv) {
    if (argc < 3 || !stbtt_InitFont(&g_font, g_roboto_ttf, 0)) return 2;
    {   /* MENU_LANG=<code>: the pictures in that language, English without it */
        char c[40];
        snprintf(c, sizeof c, "lang=%s", getenv("MENU_LANG") ? getenv("MENU_LANG") : "");
        g_lang_set = lang_conf(c);
        g_lang = lang_pick(c, -1);
    }
    if (getenv("MENU_DEV")) g_dev = atoi(getenv("MENU_DEV"));   /* 1: an Xbox controller's names, 2: the keyboard's */
    if (!strcmp(argv[1], "demo")) return argc < 4 ? 2 : demo_preview(argv[2], argv[3]);
    if (!strcmp(argv[1], "toast")) return argc < 4 ? 2 : toast_preview(argv[2], argv[3]);
    if (!strcmp(argv[1], "music")) return argc < 4 ? 2 : music_preview(argv[2], argv[3]);
    if (!strcmp(argv[1], "shots")) return argc < 4 ? 2 : shots_preview(argv[2], argv[3]);
    if (!conf_large("") || !conf_large("\x01\xff") || !conf_large("large=1\r\n") || conf_large("large=0\n") || conf_large("x=1\nlarge=0") ||
        conf_card_small("") || conf_card_small("large=0\ncard=large\n") || !conf_card_small("large=1\ncard=small\r\n") || conf_large("card=small\nlarge=0") ||
        conf_ember("") || conf_ember("large=1\nstyle=vice\n") || !conf_ember("large=1\nstyle=ember\r\n"))
        return 6;                                           /* the settings file's reading */
    {   /* the player's answers to an add, in German */
        char m[100];
        int keep = g_lang, ok = 1;
        g_lang = L_DE;
        added_msg("Added Subway Bass", m, sizeof m); ok &= !strcmp(m, "Subway Bass hinzugefügt");
        added_msg("Subway Bass is in your list already", m, sizeof m); ok &= !strcmp(m, "Subway Bass ist schon in deiner Liste");
        added_msg("Your list is full: remove a station first", m, sizeof m); ok &= !strcmp(m, "Deine Liste ist voll. Entferne zuerst einen Sender.");
        added_msg("Subway Bass: no MP3 stream", m, sizeof m); ok &= !strcmp(m, "Subway Bass: no MP3 stream");
        g_lang = keep;
        if (!ok) return 6;
    }
    if (!cats_ok()) return 10;                              /* a long station list arrives in parts */
    if (!getenv("QUICK") && !marquee_ok(argv[1])) return 7;                     /* a moving title sends few tiles */
    if (!getenv("QUICK") && !ui_ok()) return 8;   /* QUICK: only the picture */                                 /* every language fits */
    if (g_lang == L_EN) {                                   /* the moving title and the card's bar in the longest language too */
        g_lang = L_DE;
        int ok = marquee_ok(argv[1]) && tick_ok(argv[1]);
        g_lang = L_EN;
        if (!ok) return 9;
    }
    g_large = !getenv("CLASSIC");                           /* CLASSIC=1: the classic view */
    g_ember = !!getenv("EMBER");                            /* EMBER=1: the other style */
    snprintf(g_covers, sizeof g_covers, "%s", argv[1]);
    snprintf(g_waves, sizeof g_waves, "%s", argv[1]);
    snprintf(g_v.now, sizeof g_v.now, "Demo Artist - First Light");
    g_v.vol = 35; g_v.elapsed = 1375; g_v.dur = 4980; g_v.audible = 1;
    const char *cats[] = { "SoundCloud", "Kanal Nordwelle", "Moonwave Avenue", "Lowend Drive DnB" };
    for (int i = 0; i < 4; i++) snprintf(g_v.cats[i], 48, "%s", cats[i]);
    g_v.ncat = 4; g_v.cat = 0;
    snprintf(g_icons, sizeof g_icons, "%s", argv[1]);
    FILE *l = argc > 3 ? fopen(argv[3], "r") : NULL;        /* a soundcloud.list for real names */
    char line[768];
    while (l && g_v.nnames < ROWS && fgets(line, sizeof line, l)) {
        char *eq = strstr(line, "=http");
        if (eq) { *eq = 0; snprintf(g_v.names[g_v.nnames++], 256, "%s", line); }
    }
    if (l) fclose(l);
    if (!g_v.nnames) { snprintf(g_v.names[0], 256, "Demo Artist - First Light"); g_v.nnames = 1; }
    g_v.first = 0; g_v.total = 600; g_v.cur = 2; g_v.sel = 3;
    if (g_v.nnames > 2) snprintf(g_v.now, sizeof g_v.now, "%s", g_v.names[2]);
    for (int i = 0; i < g_v.nnames; i++) {                  /* as the menu shows SoundCloud: the artist above, the title below */
        char *d = strstr(g_v.names[i], " - ");
        snprintf(g_v.pkey[i], 256, "%s", g_v.names[i]);
        if (d) { snprintf(g_v.sub[i], 96, "%s", d + 3); *d = 0; utf8_cut(g_v.sub[i]); }
    }
    snprintf(g_v.addr, sizeof g_v.addr, "http://192.0.2.10:9180");
    g_v.web = argc > 5;                                     /* any sixth argument: the address panel */
    if (getenv("KEYS")) { g_v.keys = 1; g_v.ksel = 2; g_v.kwait = 1; snprintf(g_v.knote, sizeof g_v.knote, "%s", "Schon belegt: Quelle, Einstellungen"); }   /* with OPT=1 */
    if (getenv("PHONE")) g_as_phone = 1;
    if (getenv("TAB")) { g_v.tab = atoi(getenv("TAB")); g_v.sel = 0; g_v.mview = g_v.tab == 3 ? 2 : 0; g_v.nsrc = 3; g_add.top = !!getenv("TOP"); }
    if (getenv("FRESH")) { g_v.ncat = 1; g_v.nnames = g_v.total = 0; g_v.tab = atoi(getenv("FRESH")); if (g_v.tab == TAB_FIND) { g_v.fresh = 1; g_v.xn = 0; g_v.sel = 0; g_v.total = FIND_HEAD; find_heads(0); } }   /* nothing added yet: the tab */
    if (getenv("ADD")) { add_sample(atoi(getenv("ADD"))); if (!g_add.page) { g_v.find = 1; g_v.fkey = 12; g_add.edit = AF_PASS + 1; snprintf(g_v.ftext, sizeof g_v.ftext, "geheim"); } }   /* a page of add_view.h, 0: the letters */
    if (getenv("HOVER")) g_hover = 3000;
    if (getenv("FIND")) {                                    /* FIND=1: the letters, 2: the search with what it found */
        static const char *const fn[4][2] = { { "Demo Artist", "First Light" }, { "KORVEN", "DuskRoom [30.11.2025]" }, { "Kreis Nord", "NEST Lindau" }, { "Mira Sol", "Night Bus" } };
        g_v.tab = TAB_FIND; g_v.xn = 38; g_v.xq = 2; g_v.sel = 0; g_v.cur = -1; g_v.total = 38; g_v.xview = atoi(getenv("FIND")) == 2 ? X_FOUND : 0;   /* 3: its first page */
        snprintf(g_v.query, sizeof g_v.query, "demo artist"); snprintf(g_v.ftext, sizeof g_v.ftext, "demo artist"); g_v.fkey = 14;
        g_v.find = atoi(getenv("FIND")) == 1;
        if (g_v.xview) g_v.nnames = 0; else { find_heads(0); g_v.total = FIND_HEAD; g_v.sel = 1; }
        for (int i = 0; i < 4 && g_v.xview; i++) {
            int n = g_v.nnames++;
            snprintf(g_v.names[n], 256, "%s", fn[i][0]); snprintf(g_v.sub[n], 96, "%s", fn[i][1]); snprintf(g_v.pkey[n], 256, "Demo Artist - First Light");
        }
    }
    if (getenv("OPT")) { g_v.opt = 1; g_v.osel = 9; g_v.o_bass = 40; g_v.o_speed = 100; g_v.o_rev = 20; g_v.o_fade = 4; g_v.o_vol = 130; g_v.o_fvol = 25; g_v.o_foot = 1; g_v.o_shuffle = 1; }   /* OPT=1: the settings panel */
    if (argc > 6) {                                         /* a seventh argument: Browse, its stations; an eighth: its genres */
        const char *nm[] = { "Subway Bass", "Breakline FM", "Junglecart.example" }, *sub[] = { "drum and bass - US - 192 kbit/s", "drum and bass - GB - 128 kbit/s", "jungle - DE - 256 kbit/s" };
        g_v.tab = 2; g_v.bview = argc < 8; g_v.cur = -1; g_v.sel = 1; g_v.bstate = 1; g_v.web = 0;
        g_v.nnames = g_v.bview ? 3 : ROWS; g_v.total = g_v.bview ? 3 : 18;
        for (int i = 0; i < g_v.nnames; i++) {
            if (!g_v.bview && !i) tr_fmt(g_v.names[i], 256, T(T_COUNTRY_IS), T(T_C_ALL));
            else snprintf(g_v.names[i], 256, "%s", g_v.bview ? nm[i] : i > 1 ? GENRES[i - 2] : T(T_MOST_POPULAR));
            if (g_v.bview) snprintf(g_v.sub[i], 48, "%s", sub[i]);
            else if (i) tr_count(g_v.sub[i], 48, g_lang, T_N_STATIONS, 52000 / (i * i));
            else tr_fmt(g_v.sub[i], 48, "%s", T(T_NEXT_COUNTRY));
            snprintf(g_v.rgenre[i], 24, "%s", g_v.bview ? (i < 2 ? "drum and bass" : "jungle") : "");
        }
        if (g_v.bview) tr_fmt(g_v.bmsg, sizeof g_v.bmsg, T(T_ADDED), "Subway Bass");
        draw();
    } else if (argc > 4) {                                  /* any fifth argument: the stations tab */
        const char *genre[] = { "Info", "Synth", "" };
        g_v.tab = 1; g_v.cat = 2; g_v.total = 3; g_v.cur = 1; g_v.sel = 0; g_v.nnames = 3; g_v.dur = 0;
        snprintf(g_v.now, sizeof g_v.now, "PASTEL ARCADE");
        for (int i = 0; i < 3; i++) { snprintf(g_v.names[i], 256, "%s", cats[i + 1]); snprintf(g_v.sub[i], 48, "%s", genre[i]); }
    }
    draw();

    /* the tile conversion must place every pixel exactly once */
    static uint32_t col[W * H]; static uint8_t alpha[W * H], seen[W * H];
    tile_init();
    to_tiles(col, alpha, W, H);
    for (uint32_t y = 0; y < H; y++) for (uint32_t x = 0; x < W; x++) { uint32_t i = tile_index(x, y, W); if (i >= W * H || seen[i]++) return 3; }
    printf("tiles %08x %08x\n", fnv(col, sizeof col), fnv(alpha, sizeof alpha));   /* the bytes the menu sends */
    if (!ppm(argv[2], W, H, 0)) return 4;
    if (!tick_ok(argv[1])) return 5;                        /* the card's bar ticks in one or two tiles */
    puts("ok");
    return 0;
}

#else
// ---------------- on the PS5 ----------------
#include <arpa/inet.h>
#include <netinet/in.h>
#include <stdarg.h>
#include <sys/socket.h>
#include <sys/time.h>
#include <sys/types.h>
#ifdef _WIN32
#define fsync(fd) _commit(fd)
#else
#include <sys/mman.h>
#include <sys/param.h>
#include <sys/sysctl.h>
#include <sys/user.h>
#endif
#include <time.h>
#include <unistd.h>
#include "../player/klock.h"
#include "../player/mvfg_bridge.h"
#include "../player/logs.h"
#include "../player/sysinfo.h"
#include "../player/instance.h"
#include "rm_block.h"
#include "rm_cave.h"

#define BASE 0x400000ULL
#define RB (BASE + RB_RVA)
#define B_L3 0x2u                    /* the stick clicks, ScePad's bits as the frame-generation mod passes them on */
#define B_R3 0x4u
#define B_OPTIONS 0x8u
#define B_UP 0x10u
#define B_RIGHT 0x20u
#define B_DOWN 0x40u
#define B_LEFT 0x80u
#define B_L2 0x100u
#define B_R2 0x200u
#define B_L1 0x400u
#define B_R1 0x800u
#define B_TRIANGLE 0x1000u
#define B_CIRCLE 0x2000u
#define B_CROSS 0x4000u
#define B_SQUARE 0x8000u
#define B_TOUCHPAD 0x100000u         /* as the frame-generation mod reads it (its menu.inc, MB_TOUCHPAD) */
#define TX0 25u   /* the panel's first tile column of 30: right edge, one tile free */
#define TY0 4u    /* and its first tile row of 17 */
_Static_assert(W * H * 5 == MVFG_BUF_BYTES && W * H * 4 == MVFG_COL_BYTES, "the picture fills one buffer of the bridge");
static const char *const MKINDS[6] = { "", "folder", "artist", "album", "genre", "playlist" };   /* by MVIEWS */
int sceSystemServiceParamGetInt(int id, int *value);   /* libSceSystemService */

static pid_t g_pid = -1;
static FILE *g_log;
/* Flushed and synced: the line must be on disk before the step it announces. */
static void say(const char *fmt, ...) {
    if (!g_log) return;
    va_list a;
    va_start(a, fmt);
    fprintf(g_log, "%ld ", (long)time(NULL));
    vfprintf(g_log, fmt, a);
    va_end(a);
    fputc('\n', g_log);
    fflush(g_log);
    fsync(fileno(g_log));
}

#ifdef _WIN32
#include "../pc/menu_glue.h"
#else
static pid_t game_pid(void) {
    int mib[3] = { CTL_KERN, KERN_PROC, KERN_PROC_PROC };
    size_t size = 0;
    if (sysctl(mib, 3, NULL, &size, NULL, 0) != 0 || size == 0) return -1;
    size += size / 4;
    unsigned char *buf = malloc(size);
    if (!buf) return -1;
    pid_t pid = -1;
    if (sysctl(mib, 3, buf, &size, NULL, 0) == 0) {
        size_t stride = (size_t)((const struct kinfo_proc *)buf)->ki_structsize;
        for (size_t at = 0; stride && at + stride <= size; at += stride) {
            const struct kinfo_proc *p = (const struct kinfo_proc *)(buf + at);
            if (strncmp(p->ki_comm, "eboot.bin", COMMLEN) == 0) { pid = p->ki_pid; break; }
        }
    }
    free(buf);
    return pid;
}
static int rd(uint64_t a, void *o, size_t n) { return g_pid > 0 && kx_mdbg_copyout(g_pid, (intptr_t)a, o, n) == 0; }
/* The debugger copy first; on this firmware it refuses writes into the game, then the kernel's process copy. */
static int wr(uint64_t a, const void *i, size_t n) {
    return g_pid > 0 && (kx_mdbg_copyin(g_pid, i, (intptr_t)a, n) == 0 || kx_proc_copyin(g_pid, i, (intptr_t)a, n) == 0);
}
/* A write into code: the page gets write permission first. */
static int wr_prot(uint64_t a, const void *i, size_t n) {
    uint64_t start = a & ~0x3FFFULL, end = (a + n + 0x3FFFULL) & ~0x3FFFULL;
    int cur = kx_get_vmem_protection(g_pid, (intptr_t)start, end - start);
    if (cur < 0 || !(cur & PROT_WRITE)) {
        int rc = kx_mprotect(g_pid, (intptr_t)start, end - start, (cur > 0 ? cur : PROT_READ | PROT_EXEC) | PROT_WRITE);
        if (rc) { say("page %llx not writable (now %x, rc %d)", (unsigned long long)start, cur, rc); return 0; }
    }
    return wr(a, i, n);
}
#endif
static uint64_t now_ms(void) { struct timeval tv; gettimeofday(&tv, NULL); return (uint64_t)tv.tv_sec * 1000 + (uint64_t)tv.tv_usec / 1000; }

static int player(const char *cmd, char *reply, size_t cap) {
    int s = socket(AF_INET, SOCK_DGRAM, 0);
    if (s < 0) return -1;
    struct sockaddr_in to;
    memset(&to, 0, sizeof to);
    to.sin_family = AF_INET;
    to.sin_port = htons(RADIO_CTL_PORT);
    to.sin_addr.s_addr = htonl(INADDR_LOOPBACK);
    sendto(s, cmd, strlen(cmd), 0, (struct sockaddr *)&to, sizeof to);
    int n = 0;
    if (reply && cap > 1) {
        struct timeval tv = { 0, 200 * 1000 };
        setsockopt(s, SOL_SOCKET, SO_RCVTIMEO, &tv, sizeof tv);
        n = (int)recv(s, reply, cap - 1, 0);
        reply[n > 0 ? n : 0] = 0;
    }
    close(s);
    return n;
}

/* The genre of each station, in the order the player numbers its station folders: the lines of stations.txt that
   name a station, "Name|Genre=http...". */
static void load_genres(char g[RADIO_MAX_STATIONS][48]) {
    char l[768];
    int n = 0;
    memset(g, 0, RADIO_MAX_STATIONS * 48);
    FILE *f = fopen(RADIO_DATA "/stations.txt", "r");
    while (f && n < RADIO_MAX_STATIONS && fgets(l, sizeof l, f)) {
        char *u = strstr(l, "=http"), *bar;
        if (l[0] == '#' || !u || u == l) continue;
        *u = 0;
        if ((bar = strchr(l, '|'))) snprintf(g[n], 48, "%s", bar + 1);
        n++;
    }
    if (f) fclose(f);
}

static int g_addwatch;                  /* 1 an add is under way, 2 it went through */
static char g_addname[64], g_addgenre[24];

/* A station that got no picture gets one: its initials on its genre's colour, as the web page makes them. */
static void make_icon(const char *name, const char *genre) {
    static const char *const ext[] = { ".png", ".jpg" };
    char safe[256], path[600], ini[3] = "";
    snprintf(safe, sizeof safe, "%s", name);
    file_name(safe);
    for (int e = 0; e < 2; e++) {
        snprintf(path, sizeof path, "%s/%s%s", g_icons, safe, ext[e]);
        FILE *f = fopen(path, "rb");
        if (f) { fclose(f); return; }                        /* the player fetched its logo */
    }
    for (const char *p = name; *p && !ini[1]; p++) {         /* the first letter or digit of the first two words */
        int al = (*p >= '0' && *p <= '9') || ((*p | 32) >= 'a' && (*p | 32) <= 'z'), start = p == name || p[-1] == ' ';
        if (al && (start || (ini[0] && !ini[1] && !strchr(name, ' ') && p == name + 1))) ini[ini[0] ? 1 : 0] = (char)(*p >= 'a' && *p <= 'z' ? *p - 32 : *p);
    }
    if (!ini[0]) ini[0] = '?';
    rrect(0, 0, 128, 128, 0, genre_rgb(genre), 255);
    text(ini, (128 - (int)text_width(ini, 62)) / 2, 30, 62, NIGHT, 255);
    snprintf(path, sizeof path, "%s/%s.png", g_icons, safe);
    say(png_write(path, 128, 128, 0) ? "made a picture for %s" : "could not write a picture for %s", name);
}

/* line cut at its tabs into up to n fields (the rest NULL). Returns how many there are. */
static int tabs(char *line, char **f, int n) {
    int k = 0;
    for (char *p = line; p && k < n; k++) { f[k] = p; if ((p = strchr(p, '\t'))) *p++ = 0; }
    for (int i = k; i < n; i++) f[i] = NULL;
    return k;
}
/* The first entry of a "list" answer as a SoundCloud row: name, artist, title. Returns 1 when it has all three. */
static int sc_fields(char *r, char **f) {
    char *l = strchr(r, '\n');
    if (!l) return 0;
    l[strcspn(l + 1, "\n") + 1] = 0;
    return tabs(l + 1, f, 3) == 3;
}

/* What plays, from the player: status, time, cats, music into the view. Returns the playing entry's number in its
   folder (from 1), 0 when status found no answer; with stop, nothing more is asked then. */
static int poll_now(int stop) {
    enum { BUSY_MS = 20000 };                   /* the player may be busy this long, reading a slow share or folder */
    static uint64_t heard_at;
    static int last_cur;
    char r[4200], *x[3];
    int cur = 0, up = 0;
    if (player("status", r, sizeof r) > 0) {
        char st[16] = ""; int vol = 0, off = 0, total = 0;
        heard_at = now_ms();
        if (sscanf(r, "%15s %d/%d vol %d %n", st, &cur, &total, &vol, &off) >= 4 && off > 0) {
            snprintf(g_v.now, sizeof g_v.now, "%s", r + off);
            g_v.vol = vol; g_v.paused = !strcmp(st, "paused");
            up = 1;
        } else cur = 0;
    } else if (heard_at && now_ms() - heard_at < BUSY_MS) {
        return last_cur;                        /* busy, not gone: the view keeps what it said last */
    } else {
        g_v.total = 0; g_v.nnames = 0; tr_fmt(g_v.now, sizeof g_v.now, "%s", T(T_NOT_RUNNING));
        if (stop) return 0;
    }
    g_v.elapsed = g_v.dur = 0;
    g_v.audible = 1;
    g_v.offline = g_v.infavs = 0;
    if (player("time", r, sizeof r) > 0) sscanf(r, "%d %d %d %d %d", &g_v.elapsed, &g_v.dur, &g_v.audible, &g_v.offline, &g_v.infavs);
    cats_read(player);
    g_v.mus = -1;
    if (player("music", r, sizeof r) > 0) g_v.mus = atoi(r);
    if (g_v.cat || cur <= 0) g_v.nart[0] = g_v.nttl[0] = g_v.nkey[0] = 0;
    else if (strcmp(g_v.nkey, g_v.now)) {                   /* a SoundCloud track: its artist and title, once per track */
        char c[40], *f[3] = { NULL, NULL, NULL };
        snprintf(c, sizeof c, "list 0 %d", cur - 1);
        g_v.nart[0] = g_v.nttl[0] = 0;
        if (player(c, r, sizeof r) > 0 && sc_fields(r, f) && !strcmp(f[0], g_v.now)) {
            /* the cards show nttl large and nart below it: for SoundCloud the artist comes first */
            if (f[1][0] && f[2][0]) { snprintf(g_v.nttl, sizeof g_v.nttl, "%s", f[1]); snprintf(g_v.nart, sizeof g_v.nart, "%s", f[2]); }
            else snprintf(g_v.nttl, sizeof g_v.nttl, "%s", f[2][0] ? f[2] : f[0]);
            snprintf(g_v.nkey, sizeof g_v.nkey, "%s", g_v.now);
        }
    }
    g_v.ext = up && cur <= 0 && g_v.now[0] && player("xnow", r, sizeof r) > 0 && r[0] == '1' && tabs(r + 2, x, 3) == 3;
    if (g_v.ext) {                                          /* found on SoundCloud: in no folder, shown as that one's */
        int both = x[1][0] && x[2][0];
        g_v.cat = 0;
        snprintf(g_v.nttl, sizeof g_v.nttl, "%s", both ? x[1] : x[2][0] ? x[2] : x[0]);
        snprintf(g_v.nart, sizeof g_v.nart, "%s", both ? x[2] : "");
        snprintf(g_v.nkey, sizeof g_v.nkey, "%s", g_v.now);
    }
    return last_cur = cur;
}

/* Fills the view from the player. Returns 1 when something on screen changed. */
/* The settings as the player holds them, for the panel. */
static void opt_load(void) {
    char r[512] = "", foot[8] = "pause", *v;
    if (player("opts", r, sizeof r) > 0) sscanf(r, "%7s %d %d %d", foot, &g_v.o_notify, &g_v.o_fvol, &g_v.o_shuffle);
    g_v.o_foot = !strcmp(foot, "pause");
    if (player("status", r, sizeof r) > 0 && (v = strstr(r, " vol "))) g_v.o_vol = atoi(v + 5);
    if (player("xopts", r, sizeof r) > 0) sscanf(r, "%d %d %d %d %d %d", &g_v.o_rep, &g_v.o_sim, &g_v.o_bass, &g_v.o_speed, &g_v.o_rev, &g_v.o_fade);
}
/* The marked setting one step on: d -1 less, 1 more, 2 the cross (a switch flips, a volume goes up). */
static void opt_change(int d) {
    char c[40];
    int step = d < 0 ? -5 : 5, *vol = g_v.osel ? &g_v.o_fvol : &g_v.o_vol;
    if (g_v.osel < 2) {
        *vol = *vol + step < 0 ? 0 : *vol + step > VOL_TOP ? VOL_TOP : *vol + step;
        snprintf(c, sizeof c, g_v.osel ? "fvol %d" : "vol %d", *vol);
    } else if (g_v.osel == O_FOOT) snprintf(c, sizeof c, "foot %s", (g_v.o_foot = !g_v.o_foot) ? "pause" : "play");
    else if (g_v.osel == O_MSG) snprintf(c, sizeof c, "notify %s", (g_v.o_notify = !g_v.o_notify) ? "on" : "off");
    else if (g_v.osel == O_SHUF) snprintf(c, sizeof c, "shuffle %s", (g_v.o_shuffle = !g_v.o_shuffle) ? "on" : "off");
    else if (g_v.osel == O_REP) snprintf(c, sizeof c, "repeat %s", (g_v.o_rep = !g_v.o_rep) ? "on" : "off");
    else if (g_v.osel == O_SIM) snprintf(c, sizeof c, "radio %s", (g_v.o_sim = !g_v.o_sim) ? "on" : "off");
    else if (g_v.osel >= O_BASS && g_v.osel <= O_FADE) {    /* cross: up in larger steps, then from the start again */
        static const struct { const char *name; int lo, hi, step; } F[4] = { { "bass", 0, 100, 10 }, { "speed", 50, 150, 5 }, { "reverb", 0, 100, 10 }, { "fade", 0, 12, 1 } };
        int k = g_v.osel - O_BASS, *at[4] = { &g_v.o_bass, &g_v.o_speed, &g_v.o_rev, &g_v.o_fade };
        int to = *at[k] + (d < 0 ? -1 : d == 2 ? 2 : 1) * F[k].step;
        *at[k] = to > F[k].hi ? d == 2 && *at[k] >= F[k].hi ? F[k].lo : F[k].hi : to < F[k].lo ? F[k].lo : to;
        snprintf(c, sizeof c, "fx %s %d", F[k].name, *at[k]);
    }
    else {                                                  /* the menu's own: the view, the card's size, the language, the style */
        if (g_v.osel == O_LARGE) g_large = !g_large;
        else if (g_v.osel == O_CARD) g_card_small = !g_card_small;
        else if (g_v.osel == O_STYLE) g_ember = !g_ember;
        else if (g_v.osel == O_WEB) { if (d > 0) { g_v.opt = 0; web_open(); } return; }
#ifdef _WIN32
        else if (g_v.osel == O_PHONE) g_phone_look = !g_phone_look;
        else if (g_v.osel == O_KEYS) { if (d > 0) { g_v.keys = 1; g_v.ksel = 0; g_v.knote[0] = 0; } return; }
#endif
        else {                                              /* Auto, then each language; left goes back */
            g_lang_set = (g_lang_set + 1 + (d < 0 ? LANGS : 1)) % (LANGS + 1) - 1;
            g_lang = g_lang_set >= 0 ? g_lang_set : lang_pick("", g_sys_lang);
        }
        FILE *f = fopen(MENU_CONF, "w");
        int saved = f && fprintf(f, "large=%d\ncard=%s\nlang=%s\nstyle=%s\n", g_large, g_card_small ? "small" : "large",
                                 g_lang_set >= 0 ? LANG_CODE[g_lang_set] : "auto", g_ember ? "ember" : "vice") > 0;
#ifdef _WIN32
        if (f) saved &= fprintf(f, "phone=%s\n", g_phone_look ? "on" : "off") > 0;
#endif
        if (f && fclose(f)) saved = 0;
        say("large view %s, card %s, language %s (%s)%s", g_large ? "on" : "off", g_card_small ? "small" : "large",
            g_lang_set >= 0 ? LANG_CODE[g_lang_set] : "auto", LANG_CODE[g_lang], saved ? "" : " (not saved)");
        return;
    }
    player(c, NULL, 0);
}
#if defined(_WIN32) && !defined(HOST)
/* The page of keys: cross waits for the new one, which the keyboard hands over instead of pressing it. */
static void keys_step(uint32_t edge, int *dirty) {
    uint32_t vk = g_v.kwait ? ingame_captured() : 0;
    if (g_v.kwait) {
        if (edge & B_CIRCLE || vk == 27) { g_v.kwait = 0; *dirty = 1; ingame_capture(0); }
        else if (vk) {
            int no = ingame_key_set(g_v.ksel, vk);
            g_v.kwait = 0; *dirty = 1;
            g_v.knote[0] = 0;
            if (no >= 2) tr_fmt(g_v.knote, sizeof g_v.knote, T(T_KEY_USED), T(T_KEY_MENU + no - 2));
            else if (no) snprintf(g_v.knote, sizeof g_v.knote, "%s", T(no < 0 ? T_NOT_WRITTEN : T_KEY_BAD));
            say("key %d: %u%s", g_v.ksel, vk, no ? " (not taken)" : "");
        }
        return;
    }
    if (edge) { *dirty = 1; if (edge & (B_CROSS | B_UP | B_DOWN)) g_v.knote[0] = 0; }
    if (edge & (B_CIRCLE | B_OPTIONS)) g_v.keys = 0;
    if (edge & B_DOWN) g_v.ksel = (g_v.ksel + 1) % KEY_ROWS;
    if (edge & B_UP) g_v.ksel = (g_v.ksel + KEY_ROWS - 1) % KEY_ROWS;
    if (!(edge & B_CROSS)) return;
    if (g_v.ksel == KEY_COUNT) ingame_keys_reset();
    else { g_v.kwait = 1; ingame_capture(1); }
}
#endif
/* The marked title behind the one that plays. */
static void queue_marked(void) {
    char c[60], r[16] = "";
    int at = g_v.sel - g_v.first, f = -1, n = -1;
    if (g_v.tab == TAB_FIND) snprintf(c, sizeof c, "xadd %s %d", XLIST[g_v.xview], g_v.sel);
    else {
        if (g_v.tab == TAB_FAV) { f = g_v.qf[at]; n = g_v.qn[at]; } else { f = g_v.tab == 3 ? g_v.mus : 0; n = g_v.idx[at]; }
        snprintf(c, sizeof c, "xadd %d %d", f, n);
    }
    if (player(c, r, sizeof r) > 0 && atoi(r) > 0) tr_fmt(g_v.bmsg, sizeof g_v.bmsg, T(T_QUEUED), g_v.names[at]);
}
#include "add_net.h"
static int find_done;                                       /* the letters went away with this press: it does nothing else */
/* The letters: the pad's buttons, on the PC also what the keyboard types. Returns 1 when something changed. */
static int find_keys(uint32_t edge) {
    size_t n = strlen(g_v.ftext);
    int go = 0, was = g_v.fkey, press = edge & B_CROSS ? g_v.fkey : -1, changed = 0, wide = F_CELLS - F_SPACE;
    const char *keys = FIND_SET[g_add.edit ? g_add.set : 0];
    char add[500] = "";
    if (edge & B_LEFT) g_v.fkey = was < F_SPACE ? was - was % 10 + (was + 9) % 10 : F_SPACE + (was - F_SPACE + wide - 1) % wide;
    if (edge & B_RIGHT) g_v.fkey = was < F_SPACE ? was - was % 10 + (was + 1) % 10 : F_SPACE + (was - F_SPACE + 1) % wide;
    if (edge & B_DOWN) g_v.fkey = was >= F_SPACE ? (was - F_SPACE) * 10 / wide : was >= 30 ? F_SPACE + was % 10 * wide / 10 : was + 10;
    if (edge & B_UP) g_v.fkey = was >= F_SPACE ? 30 + (was - F_SPACE) * 10 / wide : was < 10 ? F_SPACE + was * wide / 10 : was - 10;
    if (g_add.edit && (edge & (B_L1 | B_R1))) g_add.set = (g_add.set + (edge & B_R1 ? 1 : 2)) % 3;
    if (edge & B_SQUARE) press = F_BACK;
    if (edge & B_TRIANGLE) press = F_SPACE;
    if (press >= 0 && press < F_SPACE) snprintf(add, sizeof add, "%c", keys[press]);
    if (press == F_SPACE) snprintf(add, sizeof add, " ");
    if (press == F_GO || (edge & B_OPTIONS)) go = 1;
    if (edge & B_CIRCLE) go = -1;
#ifdef _WIN32
    char typed[8];
    if (press == F_PASTE) ingame_clipboard(add, sizeof add);
    for (int k; !go && (k = ingame_typed(typed)) != 0;) {
        changed = 1;
        if (k == '\r') go = 1;
        else if (k == 27) go = -1;
        else if (k == '\b') { n = strlen(add); if (n) { do n--; while (n && (add[n] & 0xC0) == 0x80); add[n] = 0; } else { press = F_BACK; break; } }
        else if (k == 22) ingame_clipboard(add, sizeof add);
        else if (strlen(add) + 5 < sizeof add) strcat(add, typed);
    }
    n = strlen(g_v.ftext);
#endif
    if (press == F_BACK && n) { do n--; while (n && (g_v.ftext[n] & 0xC0) == 0x80); g_v.ftext[n] = 0; }
    if (n + strlen(add) < sizeof g_v.ftext) strcat(g_v.ftext, add);
    if (go && g_add.edit) add_typed(go > 0);
    else if (go > 0 && g_v.ftext[strspn(g_v.ftext, " ")]) {
        char c[220];
        snprintf(g_v.query, sizeof g_v.query, "%s", g_v.ftext);
        snprintf(c, sizeof c, "sfind %s", g_v.query);
        player(c, NULL, 0);
        g_v.sel = 0; g_v.xn = g_v.nnames = g_v.total = 0; g_v.xstate = 1; g_v.xview = X_FOUND; g_v.xsel = 1;   /* straight to what it finds */
    }
    if (go) { g_v.find = 0; find_done = 1; }
    return edge || changed;
}
/* No station, no track, no music file: somebody who has just installed it. */
static int nothing_yet(void) {
    static char r[4200];
    int n = 0;
    return g_v.ncat == 1 && player("list 0 0", r, sizeof r) > 0 && !atoi(r) && player("music", r, sizeof r) > 0 && sscanf(r, "%*d %d", &n) == 1 && !n;
}
static int refresh(int force_list) {
    static view old;
    char r[4200];
    poll_now(0);
    if (g_add.page) return 1;                               /* no list to be seen: a busy player must not slow these pages down */
    if (player("volstep 0", r, sizeof r) > 0) sscanf(r, "%d %d", &g_v.volfoot, &g_v.vol);
    (void)force_list;
    int first = g_v.sel - g_v.sel % list_rows();
    if (g_v.tab == 2 && !g_v.bview) {                       /* Browse: "Most popular" and the genres */
        g_v.total = 18; g_v.cur = -1;                       /* the country, "Most popular", sixteen genres */
        if (g_v.sel >= g_v.total) g_v.sel = g_v.total - 1;
        g_v.first = first = g_v.sel - g_v.sel % list_rows();
        g_v.nnames = 0;
        if (player("counts", r, sizeof r) > 0) {            /* stations per genre, in the whole directory */
            char *p = r;
            for (int i = 0; i < 17; i++) g_v.counts[i] = (int)strtol(p, &p, 10);
        }
        for (int k = first; k < g_v.total && g_v.nnames < list_rows(); k++, g_v.nnames++) {
            int n = g_v.nnames, count = k ? g_v.counts[k - 1] : 0;
            g_v.sub[n][0] = g_v.rgenre[n][0] = g_v.rkey[n][0] = 0;
            if (!k) {
                tr_fmt(g_v.names[n], 256, T(T_COUNTRY_IS), T(T_C_ALL + g_v.country));   /* RADIO_COUNTRY's order */
                tr_fmt(g_v.sub[n], 48, "%s", T(T_NEXT_COUNTRY));
            } else {
                snprintf(g_v.names[n], 256, "%s", k > 1 ? GENRES[k - 2] : T(T_MOST_POPULAR));
                if (count > 0 && !g_v.country) tr_count(g_v.sub[n], 48, g_lang, T_N_STATIONS, count);   /* the counts are for all countries */
            }
        }
    } else if (g_v.tab == 2) {                              /* Browse: the page of stations the player has from the directory */
        int state = 2, off = -1;
        g_v.nnames = 0; g_v.cur = -1;
        if (player("found", r, sizeof r) > 0) {
            char *nl = strchr(r, '\n');
            sscanf(r, "%d %d", &state, &off);
            if (off != g_v.boff) state = 0;                 /* still the answer for another page */
            for (char *line = nl ? nl + 1 : NULL; state == 1 && line && *line && g_v.nnames < list_rows(); line = nl ? nl + 1 : NULL, g_v.nnames++) {
                nl = strchr(line, '\n');
                if (nl) *nl = 0;
                char *genre = strchr(line, '|'), *cc = genre ? strchr(genre + 1, '|') : NULL, *kbit = cc ? strchr(cc + 1, '|') : NULL;
                char *key = kbit ? strchr(kbit + 1, '|') : NULL;
                if (genre) *genre++ = 0;
                if (cc) *cc++ = 0;
                if (kbit) *kbit++ = 0;
                if (key) *key++ = 0;
                snprintf(g_v.rkey[g_v.nnames], 12, "%s", key ? key : "");
                int k = kbit ? atoi(kbit) : 0, n = g_v.nnames;
                char rate[24] = "";
                if (k > 0) snprintf(rate, sizeof rate, "%d kbit/s", k);
                snprintf(g_v.names[n], 256, "%s", line);
                snprintf(g_v.rgenre[n], 24, "%s", genre ? genre : "");
                snprintf(g_v.sub[n], 48, "%s%s%s%s%s", g_v.rgenre[n], g_v.rgenre[n][0] && cc && cc[0] ? " - " : "", cc ? cc : "",
                         rate[0] && (g_v.rgenre[n][0] || (cc && cc[0])) ? " - " : "", rate);
            }
        }
        g_v.bstate = state;
        g_v.first = g_v.boff; g_v.total = g_v.boff + g_v.nnames;
        if (g_v.sel < g_v.first) g_v.sel = g_v.first;
        if (g_v.nnames && g_v.sel >= g_v.first + g_v.nnames) g_v.sel = g_v.first + g_v.nnames - 1;
        if (g_addwatch && player("added", r, sizeof r) > 1 && r[0] != '0') {   /* the add is through: what came of it */
            added_msg(r + 2, g_v.bmsg, sizeof g_v.bmsg);
            g_addwatch = r[0] == '1' ? 2 : 0;               /* 2: added, its picture may have to be made */
        }
    } else if (g_v.tab == 1) {                              /* the stations: the folders between the first and the music */
        static char genre[RADIO_MAX_STATIONS][48];
        load_genres(genre);
        g_v.total = g_v.ncat > 1 ? g_v.ncat - 1 : 0;
        g_v.cur = g_v.cat - 1;
        if (g_v.sel >= g_v.total) g_v.sel = g_v.total ? g_v.total - 1 : 0;
        g_v.first = first = g_v.sel - g_v.sel % list_rows();
        g_v.nnames = 0;
        for (int k = first; k < g_v.total && g_v.nnames < list_rows(); k++, g_v.nnames++) {
            snprintf(g_v.names[g_v.nnames], 256, "%s", g_v.cats[k + 1]);
            snprintf(g_v.sub[g_v.nnames], 48, "%s", genre[k]);
            g_v.fav[g_v.nnames] = g_v.catfav[k + 1];
        }
    } else if (g_v.tab == TAB_FAV) {                        /* the favourites, from every source */
        char c[40];
        int total = 0, cur = -1, n = 0;
        snprintf(c, sizeof c, "favs %d", first);
        memset(g_v.qf, -1, sizeof g_v.qf);
        if (player(c, r, sizeof r) > 0) {                   /* lines: kind, name, second line, source, picture name, F, N */
            char *nl = strchr(r, '\n');
            sscanf(r, "%d %d", &total, &cur);
            for (char *line = nl ? nl + 1 : NULL; line && *line && n < list_rows(); line = nl ? nl + 1 : NULL) {
                char *f[7];
                if ((nl = strchr(line, '\n'))) *nl = 0;
                if (tabs(line, f, 7) < 5) continue;
                const char *src = f[3][0] ? f[3] : T(T_STATION);
                g_v.kind[n] = atoi(f[0]);
                g_v.fav[n] = 1;
                if (f[5] && f[6]) { g_v.qf[n] = atoi(f[5]); g_v.qn[n] = atoi(f[6]); }
                snprintf(g_v.names[n], 256, "%s", f[1]);
                snprintf(g_v.sub[n], sizeof g_v.sub[n], f[2][0] ? "%s - %s" : "%.0s%s", f[2], src);
                snprintf(g_v.pkey[n], 256, "%s", f[4]);
                n++;
            }
            g_v.total = total; g_v.cur = cur; g_v.first = first; g_v.nnames = n;
        } else g_v.total = g_v.nnames = 0;
        if (g_v.sel >= g_v.total) g_v.sel = g_v.total ? g_v.total - 1 : 0;
    } else if (g_v.tab == TAB_FIND) {                       /* the search: its first page with what it found, what comes next, played before */
        char c[40];
        int total = 0, cur = -1, state = 0;
        if (player("xopts", r, sizeof r) > 0) sscanf(r, "%*d %*d %*d %*d %*d %*d %d", &g_v.xq);
        snprintf(c, sizeof c, "xlist %s %d", XLIST[g_v.xview], g_v.xview ? first : 0);
        int got = player(c, r, sizeof r) > 0 && sscanf(r, "%d %d %d", &total, &cur, &state) == 3;
        if (!g_v.xview || g_v.xview == X_FOUND) { g_v.xn = total; g_v.xstate = state; }
        if (g_v.xview) g_v.nnames = 0; else { find_heads(first); got = 0; total = FIND_HEAD; cur = -1; }
        for (char *nl = strchr(r, '\n'), *line = nl ? nl + 1 : NULL; got && line && *line && g_v.nnames < list_rows(); line = nl ? nl + 1 : NULL) {
            char *f[6];                                      /* name, artist, title, kind, seconds, favourite */
            int n = g_v.nnames;
            if ((nl = strchr(line, '\n'))) *nl = 0;
            if (tabs(line, f, 6) < 6) continue;
            int both = f[1][0] && f[2][0];
            snprintf(g_v.names[n], 256, "%s", both ? f[1] : f[2][0] ? f[2] : f[0]);
            snprintf(g_v.sub[n], sizeof g_v.sub[n], "%s", both ? f[2] : "");
            snprintf(g_v.pkey[n], 256, "%s", f[0]);
            g_v.kind[n] = atoi(f[3]);
            g_v.fav[n] = f[5][0] == '1';
            g_v.nnames++;
        }
        g_v.first = first; g_v.total = total; g_v.cur = cur;
        if (g_v.sel >= g_v.total) g_v.sel = g_v.total ? g_v.total - 1 : 0;
    } else if (g_v.tab == 3 && g_v.mview && g_v.mus >= 0) {   /* Music by groups: the groups, or the entries of one */
        char c[300];
        int total = 0, cur = -1, n = 0;
        if (g_v.mgroup[0]) snprintf(c, sizeof c, "glist %s %d %s", MKINDS[g_v.mview], first, g_v.mgroup);
        else snprintf(c, sizeof c, "groups %s %d", MKINDS[g_v.mview], first);
        if (player(c, r, sizeof r) > 0) {
            char *nl = strchr(r, '\n');
            sscanf(r, "%d %d", &total, &cur);
            for (char *line = nl ? nl + 1 : NULL; line && *line && n < list_rows(); line = nl ? nl + 1 : NULL, n++) {
                char *f[4] = { line, NULL, NULL, NULL };      /* groups: name, entries, first entry; glist: index, name, folder, favourite */
                if ((nl = strchr(line, '\n'))) *nl = 0;
                for (int k = 1; k < 4 && f[k - 1]; k++) if ((f[k] = strchr(f[k - 1], '\t'))) *f[k]++ = 0;
                g_v.fav[n] = g_v.mgroup[0] && f[3] && !strcmp(f[3], "1");
                if (g_v.mgroup[0]) {
                    g_v.idx[n] = atoi(f[0]);
                    snprintf(g_v.names[n], 256, "%s", f[1] ? f[1] : "");
                    snprintf(g_v.sub[n], 48, "%s", f[2] ? f[2] : "");
                    snprintf(g_v.pkey[n], 256, "%s", g_v.names[n]);
                } else {
                    int k = f[1] ? atoi(f[1]) : 0;
                    g_v.idx[n] = -1;
                    snprintf(g_v.names[n], 256, "%s", f[0]);
                    tr_count(g_v.sub[n], 48, g_lang, T_N_TITLES, k);
                    snprintf(g_v.pkey[n], 256, "%s", f[2] ? f[2] : "");
                }
            }
            g_v.total = total; g_v.cur = cur; g_v.first = first; g_v.nnames = n;
        } else g_v.total = g_v.nnames = 0;
        if (g_v.sel >= g_v.total) g_v.sel = g_v.total ? g_v.total - 1 : 0;
    } else {                                                /* the SoundCloud tracks or the music files, whatever plays */
        char c[300];
        int sc = !g_v.tab, by_src = 0;
        if (sc && player("groups 0 source 0", r, sizeof r) > 0) g_v.nsrc = atoi(r);   /* the sources the tracks came from */
        if (g_v.scsrc > g_v.nsrc || g_v.nsrc < 2) g_v.scsrc = 0;
        by_src = sc && g_v.scsrc;
        if (by_src) snprintf(c, sizeof c, "glist 0 source %d %s", first, g_v.scname);   /* lines: index, name, artist, title */
        else snprintf(c, sizeof c, "list %d %d", g_v.tab == 3 ? g_v.mus : 0, first);    /* SoundCloud: name, artist, title */
        if (g_v.tab == 3 && g_v.mus < 0) g_v.total = g_v.nnames = 0;
        else if (player(c, r, sizeof r) > 0) {
            int total = 0, cur = -1;
            char *nl = strchr(r, '\n');
            sscanf(r, "%d %d", &total, &cur);
            g_v.total = total; g_v.cur = cur; g_v.first = first; g_v.nnames = 0;
            for (char *line = nl ? nl + 1 : NULL; line && *line && g_v.nnames < list_rows(); line = nl ? nl + 1 : NULL, g_v.nnames++) {
                char buf[800], *f[4];
                int n = g_v.nnames;
                nl = strchr(line, '\n');
                snprintf(buf, sizeof buf, "%.*s", nl ? (int)(nl - line) : (int)sizeof buf - 1, line);
                g_v.idx[n] = by_src ? atoi(buf) : first + n;
                int nf = tabs(by_src ? strchr(buf, '\t') ? strchr(buf, '\t') + 1 : buf + strlen(buf) : buf, f, 4);
                g_v.fav[n] = nf == (sc ? 4 : 3) && !strcmp(f[nf - 1], "1");   /* the last field: 1 for a favourite */                snprintf(g_v.pkey[n], 256, "%s", f[0]);    /* the name: its picture's */
                if (sc) {                                   /* a SoundCloud track: its artist, its title below */
                    int both = f[1] && f[1][0] && f[2] && f[2][0];
                    snprintf(g_v.names[n], 256, "%s", both ? f[1] : f[2] && f[2][0] ? f[2] : f[0]);
                    snprintf(g_v.sub[n], sizeof g_v.sub[n], "%s", both ? f[2] : "");
                } else {                                    /* a music entry: its folder and source below */
                    snprintf(g_v.names[n], 256, "%s", f[0]);
                    snprintf(g_v.sub[n], sizeof g_v.sub[n], "%s", f[1] ? f[1] : "");
                }
            }
        }
        if (g_v.sel >= g_v.total) g_v.sel = g_v.total ? g_v.total - 1 : 0;
    }
    int changed = memcmp(&old, &g_v, sizeof g_v) != 0;
    old = g_v;
    return changed;
}

#ifndef _WIN32
// ---------------- the copy thread inside the game ----------------
static int g_thr;                   /* 0 not asked for, 1 start requested (our jump is in), 2 runs, -1 off for this game */
static int g_thr_tries;
static uint64_t g_thr_at, g_thr_retry;
static struct rm_block g_rb;

static uint64_t sym(const char *const *libs, int n, const char *name) {
    for (int i = 0; i < n; i++) {
        uint32_t h = 0;
        intptr_t p = 0;
        if (!kx_dynlib_handle(g_pid, libs[i], &h) && h && (p = kx_dynlib_dlsym(g_pid, h, name))) return (uint64_t)p;
    }
    return 0;
}
/* The radio's text capture may sit at the lookup until the radio wheel is opened. Its jump is taken out for our
   moment and put back afterwards (RM_OTHER_JMP[0] is that jump). */
static int g_lent;
static void site_back(void) {       /* only when the jump is ours */
    unsigned char s[8];
    if (rd(BASE + RM_SITE_RVA, s, 8) && !memcmp(s, RM_SITE_JMP, 5) && !wr_prot(BASE + RM_SITE_RVA, g_lent ? RM_OTHER_JMP[0] : RM_SITE_ORIG, 5))
        say("thread: text lookup could not be put back");
}
#define THR_OFF(...) do { say(__VA_ARGS__); g_thr = -1; return 0; } while (0)

/* One step towards a running copy thread, never waiting. Returns 1 once it runs. */
static int thread_step(void) {
    uint64_t now = now_ms();
    if (g_thr == 2) return 1;
    if (g_thr < 0 || now < g_thr_retry || !rd(RB, &g_rb, sizeof g_rb)) return 0;
    if (g_rb.magic == RB_MAGIC && g_rb.stage && g_rb.size) {       /* it runs, perhaps started by an earlier copy of this payload */
        site_back();
        if (g_rb.size < MVFG_BUF_BYTES) THR_OFF("thread: only %llu bytes of staging, the menu needs %u: menu off", (unsigned long long)g_rb.size, (unsigned)MVFG_BUF_BYTES);
        g_thr = 2;
        say("thread: runs, staging %llx (%llu bytes)", (unsigned long long)g_rb.stage, (unsigned long long)g_rb.size);
        return 1;
    }
    unsigned char site[8], cur[RM_CAVE_LEN];
    if (!rd(BASE + RM_SITE_RVA, site, 8) || !rd(BASE + RM_CAVE_RVA, cur, RM_CAVE_LEN)) return 0;
    if (g_thr == 1 || !memcmp(site, RM_SITE_JMP, 5)) {             /* asked for: wait for the game to pass the lookup */
        if (g_thr != 1) { g_thr = 1; g_thr_at = now; }
        if (g_rb.start_state == 4 || g_rb.status == RB_ST_NO_FUNCTIONS || g_rb.status == RB_ST_NO_MEMORY) {
            site_back();
            THR_OFF("thread: did not start (state %u, status %u): menu off", g_rb.start_state, g_rb.status);
        }
        if (g_rb.start_state == 2) site_back();                    /* created: its block follows within moments */
        if (now - g_thr_at > 30000) {
            site_back();
            if (++g_thr_tries >= 12) THR_OFF("thread: no start in ten minutes: menu off");
            g_thr = 0;
            g_thr_retry = now + 20000;
            say("thread: no start in 30 s (state %u): again in 20 s", g_rb.start_state);
        }
        return 0;
    }
    int lent = !memcmp(site, RM_OTHER_JMP[0], 5);
    if (!lent && memcmp(site, RM_SITE_ORIG, 8)) {                  /* another piece holds the lookup for a moment */
        static int said;
        if (!said++) say("thread: the text lookup is in use, waiting");
        g_thr_retry = now + 1000;
        return 0;
    }
    if (memcmp(cur, RM_CAVE, RM_CAVE_LEN)) {
        for (int i = 0; i < RM_CAVE_LEN; i++)
            if (cur[i]) THR_OFF("thread: code padding at %llx is in use by something else: menu off", (unsigned long long)RM_CAVE_RVA);
        if (!wr_prot(BASE + RM_CAVE_RVA, RM_CAVE, RM_CAVE_LEN) || !rd(BASE + RM_CAVE_RVA, cur, RM_CAVE_LEN) || memcmp(cur, RM_CAVE, RM_CAVE_LEN))
            THR_OFF("thread: code write failed: menu off");
    }
    static const char *const kern[] = { "libkernel.sprx", "libkernel_web.sprx", "libkernel_sys.sprx" };
    static const char *const libc[] = { "libSceLibcInternal.sprx", "libc.prx", "libSceLibcInternal.prx" };
    struct rm_block nb;
    memset(&nb, 0, sizeof nb);
    nb.pcreate = sym(kern, 3, "pthread_create");
    nb.sleepfn = sym(kern, 3, "usleep");
    if (!nb.sleepfn) nb.sleepfn = sym(kern, 3, "sceKernelUsleep");
    nb.mallocfn = sym(libc, 3, "malloc");
    if (!nb.pcreate || !nb.sleepfn || !nb.mallocfn)
        THR_OFF("thread: pthread_create %llx, usleep %llx or malloc %llx missing: menu off", (unsigned long long)nb.pcreate,
                (unsigned long long)nb.sleepfn, (unsigned long long)nb.mallocfn);
    /* the block must be unused, or hold an earlier start of ours: never write over something else's data */
    static const struct rm_block none;
    if (memcmp(&g_rb, &none, sizeof g_rb) && (g_rb.pcreate != nb.pcreate || g_rb.mallocfn != nb.mallocfn))
        THR_OFF("thread: its data block is in use by something else: menu off");
    nb.start_req = 1;
    if (!wr(RB, &nb, sizeof nb)) THR_OFF("thread: block write failed: menu off");
    g_lent = lent;
    if (!wr_prot(BASE + RM_SITE_RVA, RM_SITE_JMP, 5)) THR_OFF("thread: jump write at the text lookup failed: menu off");
    g_thr = 1;
    g_thr_at = now;
    say("thread: start requested (pthread_create %llx, usleep %llx, malloc %llx)", (unsigned long long)nb.pcreate,
        (unsigned long long)nb.sleepfn, (unsigned long long)nb.mallocfn);
    return 0;
}

/* len bytes from src into the staging buffer, then the copy thread copies them to dst. len: a multiple of 64. */
static int stage_copy(const uint8_t *src, size_t len, uint64_t dst) {
    static uint64_t req;
    static int logged;
    uint64_t t0 = now_ms(), cur = 0, d[2] = { 0, 0 };
    for (size_t o = 0; o < len; o += 65536) {                       /* small pieces with a breath between: the game goes on */
        size_t k = len - o > 65536 ? 65536 : len - o;
        if (kx_proc_copyin(g_pid, src + o, (intptr_t)(g_rb.stage + o), k) != 0) { say("picture: staging write refused at %zu", o); return 0; }
        if (o + k < len) usleep(1000);
    }
    uint64_t t1 = now_ms();
    rd(RB + __builtin_offsetof(struct rm_block, req), &cur, 8);
    req = (cur > req ? cur : req) + 1;
    uint64_t q[3] = { dst, len, 0 };                                /* dst, len, check; the request number last */
    q[2] = req ^ q[0] ^ q[1] ^ RB_KEY;
    if (!wr(RB + __builtin_offsetof(struct rm_block, dst), q, sizeof q) || !wr(RB + __builtin_offsetof(struct rm_block, req), &req, 8)) {
        say("picture: request write failed");
        return 0;
    }
    for (int i = 0; i < 250 && d[0] != req; i++) { usleep(2000); rd(RB + __builtin_offsetof(struct rm_block, done), d, sizeof d); }
    uint64_t t2 = now_ms();
    if (d[0] != req || d[1] != RB_DONE_COPIED) {
        say("picture: not copied (done %llu of %llu, result %llu)", (unsigned long long)d[0], (unsigned long long)req, (unsigned long long)d[1]);
        return 0;
    }
    if (logged < 5 || t2 - t0 > 400) { logged++; say("picture: staging %llu ms, copy in the game %llu ms", (unsigned long long)(t1 - t0), (unsigned long long)(t2 - t1)); }
    return 1;
}

/* What each of the mod's two buffers holds, as far as this menu wrote it, laid out as `pic` is: a picture of the same
   size then sends only the tiles that differ. Megabytes written into the game in one go make its sound stutter; a
   clock that ticks changes two tiles. g_held_for: the buffer address the copy belongs to, 0 when unknown;
   g_held_tiles: its size in tiles (tiles_w << 8 | tiles_h), since a tile's place depends on the picture's width. */
static uint8_t g_held[2][MVFG_BUF_BYTES];
static uint64_t g_held_for[2];
static uint32_t g_held_tiles[2];

/* A tw x th tile picture into buffer `back` at buf, colours and alpha. With diff, only the tiles that differ from what
   the buffer holds, runs of up to four neighbouring tiles in one copy; without, the colours in one copy and the alpha
   in another. Returns 0 when a copy failed. */
static int stage_picture(const uint8_t *pic, int back, uint64_t buf, uint32_t tw, uint32_t th, int diff) {
    const int tiles = (int)(tw * th);
    const uint32_t geo = tw << 8 | th;
    int known = diff && g_held_for[back] == buf && g_held_tiles[back] == geo;
    g_held_for[back] = 0;                                   /* until every copy went through */
    for (int plane = 0; plane < 2; plane++) {
        size_t base = plane ? MVFG_COL_BYTES : 0, tile = plane ? TILE_TEXELS : TILE_TEXELS * 4;
        if (!diff) {
            if (!stage_copy(pic + base, (size_t)tiles * tile, buf + base)) return 0;
            continue;
        }
        for (int k = 0; k < tiles;) {
            if (known && !memcmp(pic + base + k * tile, g_held[back] + base + k * tile, tile)) { k++; continue; }
            int j = k + 1;
            while (j < tiles && j - k < 4 && (!known || memcmp(pic + base + j * tile, g_held[back] + base + j * tile, tile))) j++;
            if (!stage_copy(pic + base + k * tile, (size_t)(j - k) * tile, buf + base + k * tile)) return 0;
            k = j;
        }
    }
    memcpy(g_held[back], pic, (size_t)tiles * TILE_TEXELS * 4);
    memcpy(g_held[back] + MVFG_COL_BYTES, pic + MVFG_COL_BYTES, (size_t)tiles * TILE_TEXELS);
    g_held_for[back] = buf;
    g_held_tiles[back] = geo;
    return 1;
}

/* A tw x th tile picture into the buffer that is not shown, then the bridge points at it. `pic`: colours from 0,
   alpha from MVFG_COL_BYTES, as in the bridge's buffers. diff: send only what changed (stage_picture). menu_open: 1
   keeps the game's buttons from it. */
static int show(const uint8_t *pic, uint32_t tx0, uint32_t ty0, uint32_t tw, uint32_t th, uint32_t menu_open, int diff,
                struct mvfg_bridge *b, uint64_t bridge, uint64_t *seq) {
    int back = b->col_va == b->buf_va[0] ? 1 : 0;
    if (!stage_picture(pic, back, b->buf_va[back], tw, th, diff)) return 0;
    b->tile_x = tx0; b->tile_y = ty0; b->tiles_w = tw; b->tiles_h = th;
    b->col_va = b->buf_va[back]; b->alpha_va = b->buf_va[back] + MVFG_COL_BYTES;
    b->alpha = 1.0f; b->hdr = 0; b->active = 1; b->menu_open = menu_open; b->layer_magic = MVFG_LAYER_MAGIC; b->seq = ++*seq;
    size_t from = __builtin_offsetof(struct mvfg_bridge, layer_magic);
    if (!wr(bridge + from, &b->layer_magic, sizeof *b - from)) { say("picture: bridge write failed"); return 0; }
    return 1;
}

#endif

// ---------------- the now-playing card ----------------
#define TOAST_MS 7000               /* on screen at full strength */
#define TOAST_FADE_MS 150           /* then three weaker pictures this far apart, then off */
#define TOAST_POLL_MS 1000          /* how often the closed menu asks the player */
_Static_assert(TOAST_W % 128 == 0 && TOAST_H % 128 == 0 && TOAST_W <= W && TOAST_H <= H && TOAST_TX0 + TOAST_W / 128 <= 30 &&
               TOAST_TY0 + TOAST_H / 128 <= 17, "the card is a layer the mod takes");
/* key: what plays ("<folder>|<title>"); next: the key of the card waiting to be shown; shown: the last key a card was
   shown for. sync: the menu was open, what plays then counts as shown. el, dur: the card's title's time and length
   (0 without one), drawn_el: the time its last picture shows. */
static struct {
    int on, step, pending, sync, el, dur, drawn_el;
    uint64_t at, poll_at;
    char key[260], next[260], shown[260], title[200], artist[96], source[64], name[200];
    const char *dir;
} g_t;

/* Asks the player what plays; a new title that is heard gets a card waiting for the copy thread. */
static void toast_poll(uint64_t now) {
    char r[700];
    int cur = poll_now(1);
    g_t.poll_at = now + (cur > 0 ? TOAST_POLL_MS : 3 * TOAST_POLL_MS);   /* no player: each question waits 200 ms */
    if ((cur <= 0 && !g_v.ext) || !g_v.now[0]) return;
    snprintf(g_t.key, sizeof g_t.key, "%d|%s", g_v.cat, g_v.now);
    if (!strcmp(g_t.key, g_t.shown)) g_t.el = g_v.elapsed;  /* the card's title runs on: its bar follows */
    if (g_t.sync) { g_t.sync = 0; snprintf(g_t.shown, sizeof g_t.shown, "%s", g_t.key); return; }
    if (g_v.audible != 1 || !strcmp(g_t.key, g_t.shown) || (g_t.pending && !strcmp(g_t.key, g_t.next))) return;
    snprintf(g_t.next, sizeof g_t.next, "%s", g_t.key);
    g_t.el = g_v.elapsed; g_t.dur = g_v.dur;
    snprintf(g_t.title, sizeof g_t.title, "%s", g_v.nttl[0] ? g_v.nttl : g_v.now);   /* SoundCloud: title and artist apart */
    snprintf(g_t.artist, sizeof g_t.artist, "%s", g_v.nttl[0] ? g_v.nart : "");
    snprintf(g_t.name, sizeof g_t.name, "%s", g_v.now);
    if (g_v.cat > 0 && g_v.cat < g_v.ncat) {                /* a station: its icon and its name */
        g_t.dir = g_icons;
        snprintf(g_t.name, sizeof g_t.name, "%s", g_v.cats[g_v.cat]);
        tr_fmt(g_t.source, sizeof g_t.source, "%s", strcmp(g_v.cats[g_v.cat], g_v.now) ? g_v.cats[g_v.cat] : T(T_STATION));
    } else if (g_v.mus > 0 && g_v.cat == g_v.mus) {         /* a music file: the folder's picture, the folder from its list entry */
        char c[40], *tab, *nl;
        g_t.dir = g_mcovers;
        tr_fmt(g_t.source, sizeof g_t.source, "%s", T(T_MUSIC));
        snprintf(c, sizeof c, "list %d %d", g_v.mus, cur - 1);
        if (player(c, r, sizeof r) > 0 && (nl = strchr(r, '\n')) && (tab = strchr(nl + 1, '\t'))) {
            tab[1 + strcspn(tab + 1, "\t\n")] = 0;              /* the second field: folder and source */
            if (tab[1]) snprintf(g_t.source, sizeof g_t.source, "%s", tab + 1);
        }
    } else {
        g_t.dir = g_covers;
        snprintf(g_t.source, sizeof g_t.source, "SoundCloud");
    }
    g_t.pending = 1;
}

/* The card at strength f (255 full) on screen. Premultiplied colours: every byte, alpha too, scales alike. tick: only
   the bar moved, only the tiles that changed are sent. */
static int toast_show(unsigned f, int tick, uint8_t *pic, struct mvfg_bridge *b, uint64_t bridge, uint64_t *seq) {
    const size_t h = (size_t)toast_h(), texels = TOAST_W * h;
    g_t.drawn_el = g_t.el;
    draw_toast(g_t.title, g_t.artist, g_t.source, g_t.dir, g_t.name, g_t.el, g_t.dur);
    to_tiles((uint32_t *)pic, pic + MVFG_COL_BYTES, TOAST_W, (uint32_t)h);
    for (size_t i = 0; f < 255 && i < texels * 5; i++) {
        uint8_t *p = i < texels * 4 ? pic + i : pic + MVFG_COL_BYTES + (i - texels * 4);
        *p = (uint8_t)((*p * f + 127) / 255);
    }
    return show(pic, TOAST_TX0, TOAST_TY0, TOAST_W / 128, (uint32_t)h / 128, 0, tick, b, bridge, seq);
}

/* One pass while the menu is closed. Returns 1 when the layer must be switched off. */
static int toast_step(uint64_t now, uint8_t *pic, struct mvfg_bridge *b, uint64_t bridge, uint64_t *seq) {
    if (now >= g_t.poll_at) toast_poll(now);
    if (g_t.pending && g_thr < 0) g_t.pending = 0;          /* no copy thread in this game: no card */
    if (g_t.pending && thread_step()) {
        g_t.pending = 0;
        snprintf(g_t.shown, sizeof g_t.shown, "%s", g_t.next);
        if (!toast_show(255, 0, pic, b, bridge, seq)) { say("card: not shown"); g_t.on = 0; return 1; }
        g_t.on = 1; g_t.step = 0; g_t.at = now;
        return 0;
    }
    if (g_t.on && now - g_t.at >= TOAST_MS + (uint64_t)g_t.step * TOAST_FADE_MS) {
        if (++g_t.step < 4 && toast_show(255u * (4u - (unsigned)g_t.step) / 4u, 0, pic, b, bridge, seq)) return 0;
        g_t.on = 0;
        return 1;
    }
    if (g_t.on && !g_t.step && g_t.dur > 0 && g_t.el != g_t.drawn_el && !toast_show(255, 1, pic, b, bridge, seq))
        say("card: its bar not moved");                     /* the card stays as it was */
    return 0;
}

#ifndef _WIN32
#include <sys/syscall.h>
#endif
int main(void) {
#ifndef RADIO_ONE
    (void)syscall(SYS_thr_set_name, -1, "gta6-frfm-menu");   /* its own process name, as the player does */
    {   /* the single file runs its own menu: this payload ends before it touches that one's log (instance.h) */
        char r[64];
        player("build", r, sizeof r);
        if (instance_foreign(RADIO_BUILD, r)) { instance_refused("menu", r); return 1; }
    }
#endif
    remove(RADIO_DATA "/radiomenu.log");          /* the log's name before 0.56 */
    log_rotate(RADIO_DATA, "menu");               /* the last run's log into <data>/logs */
    g_log = fopen(RADIO_DATA "/menu.log", "w");
    if (!stbtt_InitFont(&g_font, g_roboto_ttf, 0)) { say("font failed"); return 1; }
    tile_init();
    static uint8_t pic[MVFG_BUF_BYTES];
    struct mvfg_bridge b;
    uint64_t bridge = BASE + MVFG_BRIDGE_OFF, seq = 0, pid_at = 0, drawn_at = 0, poll_at = 0;
    uint32_t prev = 0;
    int open = 0, want = 0, have = 0, dirty = 0, fails = 0, told = 0;
    uint64_t repeat_at = 0, seek_at = 0, vol_at = 0;
    { FILE *o = fopen(RADIO_DATA "/menu.pid", "w"); if (o) { fprintf(o, "%ld\n", (long)getpid()); fclose(o); } }
    say("Free Radio FM menu " RADIO_VERSION);
    {   /* the menu's own settings */
        char c[256] = "";
        FILE *f = fopen(MENU_CONF, "r");
        if (f) { c[fread(c, 1, sizeof c - 1, f)] = 0; fclose(f); }
        g_large = conf_large(c);
        g_card_small = conf_card_small(c);
        g_ember = conf_ember(c);
#ifdef _WIN32
        g_phone_look = !conf_flag(c, "phone=", "on", 1);
#endif
        if (sceSystemServiceParamGetInt(1, &g_sys_lang)) g_sys_lang = -1;   /* 1: SCE_SYSTEM_SERVICE_PARAM_ID_LANG */
        g_lang_set = lang_conf(c);
        g_lang = lang_pick(c, g_sys_lang);
        say("large view %s, card %s, language %s (system %d%s)", g_large ? "on" : "off", g_card_small ? "small" : "large", LANG_CODE[g_lang],
            g_sys_lang, g_lang_set >= 0 ? ", set in the menu" : "");
    }
    for (;;) {
        uint64_t now = now_ms();
#ifdef _WIN32
        if (pc_off) { say("the plugin is switched off: end"); if (g_log) fclose(g_log); g_log = NULL; return 0; }
#endif
        if (now - pid_at > 3000) {
            pid_at = now;
            pid_t p = game_pid();
            if (p != g_pid) {
                g_pid = p; have = 0; g_held_for[0] = g_held_for[1] = 0; open = want = 0; g_thr = 0; g_thr_tries = 0; g_thr_retry = 0; fails = 0; told = 0; g_t.on = g_t.pending = 0;
                say(p > 0 ? "game found (pid %d)" : "no game", (int)p);
                if (p > 0) {                            /* for a report: which game and version the menu attached to */
                    char id[16], ver[32];
                    sysinfo_game(p, id, sizeof id, ver, sizeof ver);
                    say("sys: Free Radio FM menu " RADIO_VERSION ", game %s version %s", id, ver);
                }
            }
            FILE *o = fopen(RADIO_DATA "/menu.pid", "r");   /* a newer copy took over: end */
            long owner = 0;
            if (o) { if (fscanf(o, "%ld", &owner) != 1) owner = 0; fclose(o); }
            if (owner && owner != (long)getpid()) { say("another copy runs: end"); return 0; }
        }
        /* Without ps5-mvfg, or with a version whose bridge is not exactly the one this menu was built for, nothing is
           written and no key opens the menu: the keys themselves come through the bridge. */
        memset(&b, 0, sizeof b);
        int fits = g_pid > 0 && rd(bridge, &b, sizeof b) && b.magic == MVFG_BRIDGE_MAGIC && b.buf_va[0] && b.buf_va[1] && b.buf_bytes == MVFG_BUF_BYTES;
        if (fits) {                                          /* two buffers that do not overlap */
            uint64_t apart = b.buf_va[0] > b.buf_va[1] ? b.buf_va[0] - b.buf_va[1] : b.buf_va[1] - b.buf_va[0];
            fits = apart >= MVFG_BUF_BYTES;
        }
        if (!fits) {
            if (have) { say("bridge gone"); g_held_for[0] = g_held_for[1] = 0; }
            if (g_pid > 0 && !told++) say("no ps5-mvfg bridge of the expected kind in this game (magic %llx, buffer size %llu): the menu stays closed",
                                          (unsigned long long)b.magic, (unsigned long long)b.buf_bytes);
            have = 0; open = want = 0; g_t.on = g_t.pending = 0;
            usleep(500000);
            continue;
        }
        if (!have) { have = 1; seq = b.seq; say("bridge found (buffers %llx, %llx)", (unsigned long long)b.buf_va[0], (unsigned long long)b.buf_va[1]); }

        /* pad */
        uint32_t btn = b.pad_buttons, edge = btn & ~prev;
        const uint32_t OPEN = B_L1 | B_R1 | B_RIGHT;
        int combo = (btn & OPEN) == OPEN, was = (prev & OPEN) == OPEN;
        if (btn & (B_L1 | B_R1)) edge &= ~B_RIGHT;           /* part of the combo, not a page step */
        if (btn & (B_UP | B_DOWN)) { if (edge & (B_UP | B_DOWN)) repeat_at = now + 350; else if (now > repeat_at) { edge |= btn & (B_UP | B_DOWN); repeat_at = now + 90; } }
        if (btn & (B_L2 | B_R2)) { if (edge & (B_L2 | B_R2)) seek_at = now + 400; else if (now > seek_at) { edge |= btn & (B_L2 | B_R2); seek_at = now + 250; } }   /* held: four seeks a second */
        if (btn & (B_L3 | B_R3)) { if (edge & (B_L3 | B_R3)) vol_at = now + 400; else if (now > vol_at) { edge |= btn & (B_L3 | B_R3); vol_at = now + 250; } }   /* and four volume steps */
        int touch = (edge & B_TOUCHPAD) && !(btn & (B_L1 | B_R1));   /* with L1 + R1 it opens the frame-generation mod's own menu */
#ifdef _WIN32
        if (touch && open && (prev & (B_L3 | B_R3))) player(prev & B_R3 ? "volstep -5" : "volstep 5", NULL, 0);   /* both sticks: the first one alone was a volume step */
#endif
        prev = btn;
        if (add_step(now, open) && open) dirty = 1;
        if (combo && !was && !b.mod_menu_open) {
            want = !(want || open);
            say(want ? "asked to open" : "close");
            if (!want && open) { open = 0; dirty = 1; }
        }
        if (want || open) { g_t.on = g_t.pending = 0; g_t.sync = 1; }   /* the menu has the layer; after it, no old card */
        else if (toast_step(now, pic, &b, bridge, &seq)) dirty = 1;     /* the card is over: off, as the menu closes */
        if (want && !open) {                                 /* opens once the copy thread runs */
            if (thread_step()) {
                open = 1; dirty = 1; g_v.onrow = g_add.top = 0; g_v.web = 0; g_v.opt = 0; g_v.find = 0; g_v.xview = 0; g_v.keys = g_v.kwait = 0;
                {   /* this PS5's address: what a socket towards the outside would send from; nothing is sent */
                    struct sockaddr_in to, me;
                    socklen_t ml = sizeof me;
                    int s = socket(AF_INET, SOCK_DGRAM, 0);
                    memset(&to, 0, sizeof to);
                    to.sin_family = AF_INET; to.sin_port = htons(9); to.sin_addr.s_addr = htonl(0xC0000201u);   /* 192.0.2.1 */
                    g_v.addr[0] = 0;
                    if (s >= 0 && !connect(s, (struct sockaddr *)&to, sizeof to) && !getsockname(s, (struct sockaddr *)&me, &ml) && me.sin_addr.s_addr) {
                        char ip[32];
                        if (inet_ntop(AF_INET, &me.sin_addr, ip, sizeof ip)) snprintf(g_v.addr, sizeof g_v.addr, "http://%s:9180", ip);
                    }
                    if (s >= 0) close(s);
                }
                player("direct", NULL, 0);                  /* on foot: the player goes on through the PS5's own audio output */
                refresh(1); g_v.fresh = nothing_yet(); g_v.tab = g_v.ext || g_v.fresh ? TAB_FIND : g_v.infavs ? TAB_FAV : g_v.cat == g_v.mus ? 3 : g_v.cat > 0; g_v.sel = 0;  /* the tab of what plays, its entry marked; the search while there is nothing to play */
                refresh(1); g_v.sel = g_v.cur > 0 ? g_v.cur : 0; refresh(1);
                say("open");
            }
            else if (g_thr < 0) want = 0;
        } else if (open) {
            char c[300];
#ifdef _WIN32
            int foot = 1;
            edge |= mouse_edges(&dirty);
            game_heard(&foot);
            if (g_dev != ingame_device() || g_no_seek != (!foot && g_dev != DEV_KEYS)) dirty = 1;
            g_dev = ingame_device();
            g_no_seek = !foot && g_dev != DEV_KEYS;
#endif
#ifdef _WIN32
            if (touch && !g_v.keys && !g_v.find) { ingame_browser(); open = want = 0; dirty = 1; edge = 0; }   /* the browser comes to the front: the game gets its keys back */
            if (g_v.opt && g_v.keys) { keys_step(edge, &dirty); edge = 0; } else
#endif
            if (g_v.opt) {                                   /* the settings: up and down choose, left, right and cross change */
                int d = edge & B_RIGHT ? 1 : edge & B_LEFT ? -1 : edge & B_CROSS ? 2 : 0;
                if (edge & (B_CIRCLE | B_OPTIONS)) { g_v.opt = 0; poll_at = 0; }
                if (edge & B_DOWN) g_v.osel = (g_v.osel + 1) % OPT_ROWS;            /* past the last row: the first */
                if (edge & B_UP) g_v.osel = (g_v.osel + OPT_ROWS - 1) % OPT_ROWS;   /* before the first: the last */
                if (d) opt_change(d);
                if (edge) dirty = 1;
                edge = 0;
            } else if ((edge & B_OPTIONS) && !g_v.find) { g_v.web = 0; opt_load(); g_v.opt = 1; g_v.osel = 0; dirty = 1; edge = 0; }
            if (g_v.web) {                                   /* the address panel: touchpad or circle goes back, on the PC cross opens the browser */
                if (touch || (edge & B_CIRCLE)) { g_v.web = 0; dirty = 1; }
#ifdef _WIN32
                else if (edge & B_CROSS) { ingame_browser(); open = want = 0; dirty = 1; }
#endif
                edge = 0;
            } else if (touch && !g_v.opt && !g_v.find && open) {
                web_open(); dirty = 1; edge = 0;
            }
            int tips = tip_n();                              /* an empty tab: what can be added to it */
            if (tips && g_add.tip >= tips) g_add.tip = 0;
            if (tips && !g_v.onrow) {
                if (edge & B_DOWN) g_add.tip += g_add.tip + 1 < tips;
                if (edge & B_UP) { if (g_add.tip) g_add.tip--; else g_v.onrow = 1; }
                if (edge & B_CROSS) { add_open(TIPS[g_v.tab][g_add.tip]); g_add.tabbed = 1; }
                if (edge & (B_UP | B_DOWN | B_CROSS)) dirty = 1;
                edge &= ~(B_UP | B_DOWN | B_CROSS);
            }
            /* the place above the list: from the first entry up, once more up to the tabs */
            if (!top_slot()) { if (!g_add.page) g_add.top = 0; }
            else if (g_add.top) {
                if (edge & (B_UP | B_DOWN | B_L1 | B_R1)) g_add.top = 0;
                if (edge & B_UP) g_v.onrow = 1;
                if (edge & B_CROSS) top_open();
                if (edge) dirty = 1;
                edge &= ~(B_UP | B_DOWN | B_LEFT | B_RIGHT | B_CROSS | B_SQUARE | B_TRIANGLE);
                if (g_add.page) edge = 0;
            } else if (g_v.onrow ? edge & B_DOWN : (edge & B_UP) && !g_v.sel) {
                g_v.onrow = 0; g_add.top = 1; dirty = 1; edge &= ~(B_UP | B_DOWN);
            }
            if (g_v.find && find_keys(edge)) dirty = 1;
            if (g_v.find || find_done) { edge = 0; if (find_done) { poll_at = 0; dirty = 1; } find_done = 0; }
            if (g_add.page && !g_v.web) { if (add_keys(edge)) dirty = 1; if (!g_add.page) poll_at = 0; edge = 0; }
            /* square puts the marked title behind the one that plays; where it has another task already, held down */
            int listed = !g_v.web && !g_v.onrow && !g_add.top && entry_tab() && g_v.sel - g_v.first >= 0 && g_v.sel - g_v.first < g_v.nnames;
            if (g_v.tab == TAB_FIND) {
                if ((edge & B_SQUARE) && listed && g_v.xview == 1) {
                    snprintf(c, sizeof c, "xdel %d", g_v.sel); player(c, NULL, 0);
                    dirty = 1; poll_at = 0;
                } else if ((edge & B_SQUARE) && listed) { queue_marked(); dirty = 1; poll_at = 0; }
                if ((edge & B_CIRCLE) && g_v.xview && !g_v.onrow) {
                    g_v.xview = 0; g_v.sel = g_v.xsel; g_v.nnames = 0; g_v.bmsg[0] = 0;
                    dirty = 1; poll_at = 0; edge &= ~B_CIRCLE;
                }
                if ((edge & B_CROSS) && !g_v.onrow && !g_v.xview && g_v.sel < FIND_HEAD) {
                    int id = head_id(g_v.sel);
                    if (!g_v.sel) { g_v.find = 1; g_v.fkey = 10; snprintf(g_v.ftext, sizeof g_v.ftext, "%s", g_v.query); }
                    else if (id == X_ADD) { add_open(AP_MENU); g_add.tabbed = 0; }
                    else { g_v.xview = id; g_v.xsel = g_v.sel; g_v.sel = 0; g_v.nnames = 0; poll_at = 0; }
                    g_v.bmsg[0] = 0; dirty = 1; edge &= ~B_CROSS;
                }
                edge &= ~B_SQUARE;
            } else if ((g_v.tab == TAB_FAV || (!g_v.tab && g_v.nsrc < 2)) && (edge & B_SQUARE) && listed) { queue_marked(); dirty = 1; }
            else if ((!g_v.tab || g_v.tab == 3) && listed) {
                static uint64_t down;
                if (edge & B_SQUARE) { down = now; edge &= ~B_SQUARE; }
                if (down && !(btn & B_SQUARE)) { if (now - down < 5000) edge |= B_SQUARE; down = 0; }   /* let go: its other task */
                else if (down && now - down > 450) { down = 0; queue_marked(); dirty = 1; }
            }
            if (!g_v.tab && !g_v.web && (edge & B_SQUARE) && g_v.nsrc > 1) {   /* SoundCloud: the next source, after the last all */
                char r[4200], *nl;
                g_v.scsrc = (g_v.scsrc + 1) % (g_v.nsrc + 1);
                g_v.scname[0] = 0;
                snprintf(c, sizeof c, "groups 0 source %d", g_v.scsrc - 1);   /* its name: the first line of that page */
                if (g_v.scsrc && player(c, r, sizeof r) > 0 && (nl = strchr(r, '\n'))) {
                    char *f[3];
                    nl[strcspn(nl + 1, "\n") + 1] = 0;
                    tabs(nl + 1, f, 3);
                    snprintf(g_v.scname, sizeof g_v.scname, "%s", f[0]);
                } else g_v.scsrc = 0;
                g_v.sel = 0; g_v.nnames = 0;
                refresh(1); g_v.sel = g_v.cur > 0 ? g_v.cur : 0;
                dirty = 1; poll_at = 0;
            }
            if (!g_v.tab || g_v.tab == TAB_FAV) edge &= ~B_SQUARE;
            if (g_v.tab == 3 && !g_v.web) {                  /* Music: square the next view, circle out of a group */
                if (edge & B_SQUARE) {
                    do {                                     /* a view with nothing in it (no playlists) would look as if there were no music */
                        g_v.mview = (g_v.mview + 1) % 6; g_v.mgroup[0] = 0; g_v.sel = 0; g_v.nnames = 0;
                        refresh(1);
                    } while (g_v.mview && !g_v.total);
                    g_v.sel = g_v.cur > 0 ? g_v.cur : 0;
                    dirty = 1; poll_at = 0;
                }
                if ((edge & B_CIRCLE) && g_v.mgroup[0] && !g_v.onrow) {
                    g_v.mgroup[0] = 0; g_v.sel = g_v.mgsel; g_v.nnames = 0;
                    dirty = 1; poll_at = 0; edge &= ~B_CIRCLE;
                }
                edge &= ~B_SQUARE;
            }
            if (g_v.tab == 1 && !g_v.onrow && !g_v.web && (edge & B_SQUARE)) {   /* Stations: square, and once more, removes the marked one */
                static int armed = -1;
                static uint64_t armed_at;
                int at = g_v.sel - g_v.first;
                if (at >= 0 && at < g_v.nnames) {
                    if (armed == g_v.sel && now - armed_at < 4000) {
                        snprintf(c, sizeof c, "del %d", g_v.sel); player(c, NULL, 0);
                        tr_fmt(g_v.bmsg, sizeof g_v.bmsg, T(T_REMOVED), g_v.names[at]);
                        armed = -1; g_v.nnames = 0; poll_at = 0;
                        usleep(250000);                      /* the player writes its list */
                    } else {
                        armed = g_v.sel; armed_at = now;
                        tr_fmt(g_v.bmsg, sizeof g_v.bmsg, "%s", T(T_PRESS_AGAIN));
                    }
                    dirty = 1;
                }
                edge &= ~B_SQUARE;
            }
            if (g_v.tab == 2 && !g_v.onrow && !g_v.web) {    /* Browse */
                if (g_v.bview) {                             /* a page of stations */
                    int at = g_v.sel - g_v.first, page = 0, here = at >= 0 && at < g_v.nnames;
                    if (edge & B_CIRCLE) { g_v.bview = 0; g_v.sel = g_v.bsel; g_v.nnames = 0; g_v.bmsg[0] = 0; dirty = 1; poll_at = 0; }
                    if ((edge & B_CROSS) && here) {          /* add: the player tries it first, the answer comes with a later poll */
                        snprintf(c, sizeof c, "add %d", at); player(c, NULL, 0);
                        snprintf(g_addname, sizeof g_addname, "%s", g_v.names[at]);
                        snprintf(g_addgenre, sizeof g_addgenre, "%s", g_v.rgenre[at]);
                        tr_fmt(g_v.bmsg, sizeof g_v.bmsg, T(T_CHECKING), g_addname);
                        g_addwatch = 1; dirty = 1; poll_at = now - 1200;
                    }
                    if ((edge & B_SQUARE) && here) {
                        snprintf(c, sizeof c, "try %d", at); player(c, NULL, 0);
                        tr_fmt(g_v.bmsg, sizeof g_v.bmsg, T(T_LISTENING), g_v.names[at]);
                        dirty = 1; poll_at = 0;
                    }
                    if ((edge & B_RIGHT) && g_v.nnames == LY->rows) page = LY->rows;
                    int back = g_v.boff < LY->rows ? g_v.boff : LY->rows;   /* after a change of view the offset need not be a whole page */
                    if ((edge & B_LEFT) && back) page = -back;
                    int last = 0;                            /* down on the last row, up on the first: the page behind or before */
                    if (edge & B_DOWN) { if (at + 1 < g_v.nnames) { g_v.sel++; dirty = 1; } else if (g_v.nnames == LY->rows) page = LY->rows; }
                    if (edge & B_UP) { if (at > 0) { g_v.sel--; dirty = 1; } else if (back) { page = -back; last = 1; } else { g_v.onrow = 1; dirty = 1; } }
                    if (page) {
                        g_v.boff += page; g_v.sel = g_v.boff + (last ? -page - 1 : 0); g_v.nnames = 0; g_v.bstate = 0;
                        snprintf(c, sizeof c, "find %d %s %s", g_v.boff, g_v.country ? RADIO_COUNTRY[g_v.country][0] : "-", g_v.btag); player(c, NULL, 0);
                        dirty = 1; poll_at = now - 1200;
                    }
                    edge &= ~(B_CIRCLE | B_CROSS | B_SQUARE | B_LEFT | B_RIGHT | B_UP | B_DOWN);
                } else if ((edge & B_CROSS) && g_v.sel == 0) {   /* the first row: the next country */
                    g_v.country = (g_v.country + 1) % RADIO_COUNTRIES;
                    edge &= ~B_CROSS; dirty = 1; poll_at = 0;
                } else if (edge & B_CROSS) {                 /* "Most popular" or a genre: its stations */
                    g_v.bsel = g_v.sel;
                    snprintf(g_v.btag, sizeof g_v.btag, "%s", g_v.sel > 1 ? GENRES[g_v.sel - 2] : "");
                    g_v.bview = 1; g_v.boff = 0; g_v.sel = 0; g_v.nnames = 0; g_v.bstate = 0; g_v.bmsg[0] = 0;
                    snprintf(c, sizeof c, "find 0 %s %s", g_v.country ? RADIO_COUNTRY[g_v.country][0] : "-", g_v.btag); player(c, NULL, 0);
                    edge &= ~B_CROSS; dirty = 1; poll_at = now - 1200;
                }
            }
            if (edge & B_CIRCLE) { open = want = 0; dirty = 1; }
            if (edge & (B_L2 | B_R2)) {                      /* back or on; the card's bar follows at once */
                char r[64], c[24];
                int pos = 0, dur = 0, step = g_v.dur / 60;  /* a sixtieth of the title: 10 s in a song, up to 2 min in a long set */
                step = step < 10 ? 10 : step > 120 ? 120 : step;
                snprintf(c, sizeof c, "seek %c%d", edge & B_R2 ? '+' : '-', step);
                if (player(c, r, sizeof r) > 0 && sscanf(r, "%d %d", &pos, &dur) == 2 && dur > 0) {
                    g_v.elapsed = pos; g_v.dur = dur; dirty = 1;
                }
            }
            if (edge & (B_L3 | B_R3)) {                      /* R3 louder, L3 quieter: the volume that counts where the player stands */
                char r[64];
                if (player(edge & B_R3 ? "volstep 5" : "volstep -5", r, sizeof r) > 0) sscanf(r, "%d %d", &g_v.volfoot, &g_v.vol);
                dirty = 1;
            }
            /* the other tab: one shoulder button alone (both together are the way out), or left / right on the tab row */
            int step = ((edge & B_R1) && !(btn & B_L1)) || (g_v.onrow && (edge & B_RIGHT)) ? 1 :
                       ((edge & B_L1) && !(btn & B_R1)) || (g_v.onrow && (edge & B_LEFT)) ? 2 : 0;   /* R1 the next tab, L1 the one before */
            if (step) {
                int o = 0;
                while (TAB_ORDER[o] != g_v.tab) o++;
                g_v.tab = TAB_ORDER[(o + (step == 1 ? 1 : TABS - 1)) % TABS]; g_v.bview = g_v.xview = 0; g_v.bmsg[0] = 0; g_v.sel = 0; g_v.nnames = 0;
                refresh(1); g_v.sel = g_v.cur > 0 ? g_v.cur : 0;
                dirty = 1; poll_at = 0;
            }
            if (g_v.onrow) {                                 /* the tab row */
                if (edge & B_DOWN) { g_v.onrow = 0; dirty = 1; }
                edge &= ~(B_CROSS | B_UP | B_DOWN | B_LEFT | B_RIGHT);
            }
            if ((edge & B_DOWN) && g_v.sel + 1 < g_v.total) { g_v.sel++; dirty = 1; }
            if (edge & B_UP) {
                if (g_v.sel == 0) g_v.onrow = 1;          /* above the first entry: the tabs */
                else g_v.sel--;
                dirty = 1;
            }
            if (edge & B_RIGHT) { g_v.sel = g_v.sel + list_rows() < g_v.total ? g_v.sel + list_rows() : g_v.total - 1; dirty = 1; }
            if (edge & B_LEFT) { g_v.sel = g_v.sel >= list_rows() ? g_v.sel - list_rows() : 0; dirty = 1; }
            if (g_v.sel < 0) g_v.sel = 0;
            int at = g_v.sel - g_v.first, here = at >= 0 && at < g_v.nnames;
            if ((edge & B_CROSS) && entry_tab() && here && g_v.cur >= 0 && g_v.sel == g_v.cur) {   /* the entry that plays: pause, resume */
                player(g_v.paused ? "resume" : "pause", NULL, 0);
                g_v.paused = !g_v.paused;
                edge &= ~B_CROSS; dirty = 1; poll_at = 0;
            }
            if ((edge & B_TRIANGLE) && entry_tab() && here && !g_v.onrow) {  /* the marked entry in or out of the favourites */
                char r[16] = "";
                if (g_v.tab == TAB_FAV) snprintf(c, sizeof c, "fav fav %d", g_v.sel);
                else if (g_v.tab == TAB_FIND) snprintf(c, sizeof c, "xfav %s %d", XLIST[g_v.xview], g_v.sel);
                else if (g_v.tab == 1) snprintf(c, sizeof c, "fav %d 0", g_v.sel + 1);
                else snprintf(c, sizeof c, "fav %d %d", g_v.tab == 3 ? g_v.mus : 0, g_v.idx[at]);
                if (player(c, r, sizeof r) > 0 && !strcmp(r, "full")) tr_fmt(g_v.bmsg, sizeof g_v.bmsg, "%s", T(T_FAV_FULL));
                dirty = 1; poll_at = 0;
            }
            if ((edge & B_CROSS) && g_v.tab == 3 && g_v.mview && here) {   /* Music by groups: open a group, or play in it */
                if (!g_v.mgroup[0]) {
                    snprintf(g_v.mgroup, sizeof g_v.mgroup, "%s", g_v.names[at]);
                    g_v.mgsel = g_v.sel; g_v.sel = 0; g_v.nnames = 0;
                    refresh(1); g_v.sel = g_v.cur > 0 ? g_v.cur : 0;
                    dirty = 1;
                } else {
                    snprintf(c, sizeof c, "goto %d %d %s %s", g_v.mus, g_v.idx[at], MKINDS[g_v.mview], g_v.mgroup);
                    player(c, NULL, 0);
                }
                poll_at = 0;
                edge &= ~B_CROSS;
            }
            if ((edge & B_CROSS) && g_v.total > 0 && !(g_v.tab == 3 && g_v.mview)) {   /* a station is a folder of its own, a track an entry of the first */
                if (g_v.tab == 1) snprintf(c, sizeof c, "cat %d", g_v.sel + 1);
                else if (g_v.tab == TAB_FAV) snprintf(c, sizeof c, "goto fav %d", g_v.sel);
                else if (g_v.tab == TAB_FIND) snprintf(c, sizeof c, "xplay %s %d", XLIST[g_v.xview], g_v.sel);
                else if (!g_v.tab && g_v.scsrc && here) snprintf(c, sizeof c, "goto 0 %d source %s", g_v.idx[at], g_v.scname);   /* next stays in it */
                else snprintf(c, sizeof c, "goto %d %d", g_v.tab == 3 ? g_v.mus : 0, g_v.sel);
                player(c, NULL, 0);
                poll_at = 0;
            }
            /* while the directory or an add is awaited, the player is asked more often */
            uint64_t every = g_v.tab == 2 && g_v.bview && (g_v.bstate == 0 || g_addwatch == 1) ? 300 : g_v.tab == TAB_FIND && g_v.xstate == 1 ? 400 : 1500;
            if ((dirty && !g_add.page) || now - poll_at > every) { poll_at = now; if (refresh(0)) dirty = 1; }
            if (g_addwatch == 2) { make_icon(g_addname, g_addgenre); g_addwatch = 0; dirty = 1; }
        }

#ifdef _WIN32
        ingame_typing(open && g_v.find);                     /* the keyboard writes instead of pressing buttons */
#endif
        /* picture */
        if (open && !dirty && mq_tick(now)) dirty = 1;      /* a title that does not fit moves one step */
#ifdef _WIN32
        static int held;
        if (open && held != ingame_on_phone()) { held = !held; dirty = 1; }
#endif
        if (open && dirty) {
            g_mq.now = now;
#ifdef _WIN32
            g_as_phone = g_phone_look || ingame_on_phone();
            ingame_look(g_as_phone, !g_v.paused && g_v.audible);
#endif
            draw();
            to_tiles((uint32_t *)pic, pic + MVFG_COL_BYTES, W, H);
            if (show(pic, TX0, TY0, W / 128, H / 128, 1, 1, &b, bridge, &seq)) { drawn_at = now; fails = 0; }
            else if (++fails >= 3) { say("three pictures failed: menu closed"); open = want = 0; fails = 0; continue; }   /* dirty stays: the close below */
            dirty = 0;
        } else if (open && now - drawn_at > 300) {           /* still here: the mod gives the pad back after a second of silence */
            b.seq = ++seq;
            wr(bridge + __builtin_offsetof(struct mvfg_bridge, seq), &b.seq, 8);
            drawn_at = now;
        } else if (!open && dirty) {
            uint32_t off[2] = { 0, 0 };                      /* active, menu_open */
            wr(bridge + __builtin_offsetof(struct mvfg_bridge, active), off, 8);
            b.seq = ++seq;
            wr(bridge + __builtin_offsetof(struct mvfg_bridge, seq), &b.seq, 8);
            dirty = 0;
        }
        usleep(open ? 16000 : 50000);
    }
}
#endif

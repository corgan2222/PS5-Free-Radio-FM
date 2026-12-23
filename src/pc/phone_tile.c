// The radio as an app of the game's phone: a tile on its home screen, put there by VISE. Choosing it opens the menu
// (ingame_ask). Without VISE's phone, or with an older one, there is no tile and nothing else changes.
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <stdint.h>
#include <stddef.h>
#include "../player/web.h"
#include "ingame.h"
#include "phone_tile.h"

/* vise_core.dll's table of the game's UI, version 1, as far as it is used here (game_ui.hpp); it grows at its end only. */
struct phone_ui {
    uint32_t size, version, available, reserved;
    void *ctx, *a[15];
    int (*app_add)(void *ctx, const char *name, const char *label, uint64_t icon, uint32_t *id);
    int (*app_remove)(void *ctx, uint32_t id);
    void *b[17];
    int (*release)(void *ctx, uint64_t key);
    void *c[4];
    void *d[6];                             /* phone_screen_rect among them: not where the phone in the hand is seen */
    int (*app_poll)(void *ctx, uint32_t id, uint32_t *opened);
    void *e[25];
    int (*picture)(void *ctx, const char *name, uint32_t w, uint32_t h, const uint8_t *rgba, size_t bytes, uint64_t *key);
};
_Static_assert(offsetof(struct phone_ui, app_add) == 144 && offsetof(struct phone_ui, release) == 296 &&
               offsetof(struct phone_ui, app_poll) == 384 && offsetof(struct phone_ui, picture) == 592, "VISE's table");
enum { UNAVAILABLE = 7 };                   /* not now: the game still loads */
#define SIDE 256

static struct phone_ui g_p;
static uint64_t g_icon;
static uint32_t g_id;
static int g_state;                         /* 0 not looked for, 1 there, -1 never */

/* The same picture as assets/icon.png (make_icon.py). */
static int round_box(int x, int y, int x0, int y0, int x1, int y1, int r) {
    if (x < x0 || x >= x1 || y < y0 || y >= y1) return 0;
    int cx = x < x0 + r ? x0 + r : x > x1 - 1 - r ? x1 - 1 - r : x, cy = y < y0 + r ? y0 + r : y > y1 - 1 - r ? y1 - 1 - r : y;
    return (x - cx) * (x - cx) + (y - cy) * (y - cy) <= r * r;
}
static void draw_icon(uint8_t *px) {
    static const uint8_t night[3] = { 20, 10, 38 }, bar[4][3] = { { 255, 79, 163 }, { 255, 154, 60 }, { 255, 209, 102 }, { 45, 226, 230 } };
    static const int high[4] = { 83, 152, 114, 60 };
    for (int y = 0; y < SIDE; y++)
        for (int x = 0; x < SIDE; x++, px += 4) {
            const uint8_t *c = night;
            for (int i = 0; i < 4; i++) if (round_box(x, y, 52 + i * 41, 204 - high[i], 79 + i * 41, 204, 10)) c = bar[i];
            px[0] = c[0]; px[1] = c[1]; px[2] = c[2];
            px[3] = round_box(x, y, 0, 0, SIDE, SIDE, 48) ? 255 : 0;
        }
}

static int never(const char *why, int rc) {
    g_state = -1;
    if (web_log) web_log("phone: no app on the game's phone: %s (%d)", why, rc);
    return 0;
}
static int tile_there(void) {
    static uint8_t px[SIDE * SIDE * 4];
    HMODULE m = GetModuleHandleW(L"vise_core.dll");
    int (*get)(void *, uint32_t) = m ? (void *)GetProcAddress(m, "vise_core_get_gameui_api") : NULL, rc;
    if (g_state) return g_state > 0;
    if (!get) return never("this loader has none", 0);
    if (!g_p.size && !get(&g_p, sizeof g_p)) return 0;       /* not there yet */
    if (g_p.version != 1 || g_p.size < sizeof g_p || !g_p.app_add || !g_p.app_remove || !g_p.app_poll || !g_p.picture || !g_p.release) return never("this VISE is too old", (int)g_p.size);
    if (!g_icon) {
        draw_icon(px);
        rc = g_p.picture(g_p.ctx, "freeradio_app", SIDE, SIDE, px, sizeof px, &g_icon);
        if (rc == UNAVAILABLE) return g_icon = 0;
        if (rc || !g_icon) return never("its picture was refused", rc);
    }
    /* with the phone put away the tile waits for it: "not now", but with its number */
    rc = g_p.app_add(g_p.ctx, "free_radio_fm", "Free Radio FM", g_icon, &g_id);
    if (!g_id) return rc == UNAVAILABLE ? 0 : never("its tile was refused", rc);
    if (web_log) web_log("phone: the radio is an app of the game's phone (%d)", rc);
    return g_state = 1;
}

void phone_tile_tick(void) {
    static ULONGLONG next;
    ULONGLONG now = GetTickCount64();
    uint32_t opened = 0;
    if (now < next || !ingame_ready()) return;               /* no menu, no app */
    next = now + (g_state > 0 ? 100 : 1000);
    if (g_state < 0 || !tile_there()) return;
    if (!g_p.app_poll(g_p.ctx, g_id, &opened) && opened) ingame_ask();
}
void phone_tile_stop(void) {
    if (g_id) g_p.app_remove(g_p.ctx, g_id);
    if (g_icon) g_p.release(g_p.ctx, g_icon);                /* refused while the phone shows it; the next one replaces it */
    g_id = 0; g_icon = 0; g_state = 0;
}

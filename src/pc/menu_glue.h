/* In src/menu/menu.c on the PC, in place of the frame-generation mod's block, the kernel and the copy thread: the same
 * main loop finds a bridge that always fits, and its pictures go to ingame.c. */
#pragma once
#include "game.h"
#include "../vip/game_hook.h"
#include "ingame.h"
#include "phone.h"

static int player(const char *cmd, char *out, size_t cap);   /* menu.c, further down */
static int g_thr = 2, g_thr_tries;
static uint64_t g_thr_retry, g_held_for[2], g_seq;
static int thread_step(void) { return 1; }
static pid_t game_pid(void) { return game_running() ? 1 : -1; }
static void sysinfo_game(int pid, char *id, size_t idcap, char *ver, size_t vcap) { snprintf(id, idcap, "GTA VI"); snprintf(ver, vcap, "PC"); }

static int rd(uint64_t a, void *o, size_t n) {
    struct mvfg_bridge b = { .magic = MVFG_BRIDGE_MAGIC, .buf_va = { 1, 1 + MVFG_BUF_BYTES }, .buf_bytes = MVFG_BUF_BYTES, .seq = g_seq };
    if (!ingame_ready()) { ingame_hide(); return 0; }        /* a picture may have come just after the end */
    b.pad_buttons = ingame_buttons();
    b.mod_menu_open = (uint32_t)ingame_other_menu();
    memcpy(o, &b, n);
    return 1;
}
/* Two writes are left: the layer off, and "still here". */
static int wr(uint64_t a, const void *i, size_t n) {
    if (a == BASE + MVFG_BRIDGE_OFF + __builtin_offsetof(struct mvfg_bridge, active)) ingame_hide(); else ingame_alive();
    return 1;
}

/* The canvas row by row instead of in the PS5's tiles. */
static void to_rows(uint32_t *col, uint32_t w, uint32_t h) { for (uint32_t y = 0; y < h; y++) memcpy(col + y * w, g_canvas + y * W, w * 4); }
#define to_tiles(col, alpha, w, h) to_rows(col, w, h)
static int show(const uint8_t *pic, uint32_t tx0, uint32_t ty0, uint32_t tw, uint32_t th, uint32_t menu_open, int diff,
                struct mvfg_bridge *b, uint64_t bridge, uint64_t *seq) {
    g_seq = ++*seq;
    ingame_picture((const uint32_t *)pic, (int)tw * 128, (int)th * 128, (int)menu_open);
    return 1;
}

/* The mouse, as buttons: pointing marks an entry, a click is cross on it, the right button circle, the wheel up and
   down. On a volume the left half is less, the right half more. */
static uint32_t mouse_edges(int *dirty) {
    static int notches;
    struct ingame_mouse m;
    const layout *l = LY;
    if (!ingame_mouse(&m) && !notches) return 0;
    uint32_t e = m.right ? B_CIRCLE : 0;
    int in = m.x >= 0 && m.x < W && m.y >= 0 && m.y < H, was = g_v.keys ? g_v.ksel : g_v.opt ? g_v.osel : g_v.onrow ? -1 : g_v.sel;
    notches += m.wheel;
    notches = notches > 5 ? 5 : notches < -5 ? -5 : notches;
    if (notches > 0) { notches--; if (g_v.opt || g_add.page || (!g_v.onrow && !g_add.top && (tip_n() ? g_add.tip : g_v.sel + top_slot()) > 0)) e |= B_UP; else notches = 0; }   /* not up to the tabs */
    else if (notches < 0) { notches++; e |= B_DOWN; }
    if (m.moved || m.left) {                                 /* the card's bar: a click plays on from there */
        int over = in && !g_v.web && g_v.dur > 0 && m.x >= g_bar[0] && m.x < g_bar[1] && m.y >= g_bar[2] && m.y < g_bar[3], was_at = g_hover;
        g_hover = over ? (int)((long long)(m.x - g_bar[0]) * g_v.dur / (g_bar[1] - g_bar[0])) : -1;
        if (over && m.left) {
            char c[24], r[64];
            int pos = 0, dur = 0;
            snprintf(c, sizeof c, "seek =%d", g_hover);
            if (player(c, r, sizeof r) > 0 && sscanf(r, "%d %d", &pos, &dur) == 2 && dur > 0) { g_v.elapsed = pos; g_v.dur = dur; }
        }
        if (g_hover != was_at || (over && m.left)) *dirty = 1;
        if (over) return e;
    }
    if (g_v.find) {                                          /* the letters: pointed at, clicked */
        int on = g_v.fkey, x, y, w, h;
        notches = 0;
        e &= ~(uint32_t)(B_UP | B_DOWN);
        for (int i = 0; in && (m.moved || m.left) && i < F_CELLS; i++) {
            find_cell(i, &x, &y, &w, &h);
            if (m.x < x || m.x >= x + w || m.y < y || m.y >= y + h) continue;
            g_v.fkey = i;
            if (m.left) e |= B_CROSS;
        }
        if (g_v.fkey != on) *dirty = 1;
        return e;
    }
    if (g_v.web) { notches = 0; return (e & B_CIRCLE) | (m.left ? B_CROSS : 0); }
    if (!in || !(m.moved || m.left)) return e;
    if (g_v.opt && g_v.keys) {
        int row = m.y >= l->list_y ? (m.y - l->list_y) / l->orow_h : -1;
        if (row >= 0 && row < KEY_ROWS && !g_v.kwait) { g_v.ksel = row; if (m.left) e |= B_CROSS; if (row != was) *dirty = 1; }
        return e;
    }
    if (g_v.opt) {
        int row = m.y >= l->list_y ? (m.y - l->list_y) / l->orow_h : -1;
        if (row >= 0 && row < OPT_SHOWN) {
            g_v.osel = row += g_v.ooff;
            if (m.left) e |= row > O_FVOL && (row < O_BASS || row > O_FADE) ? B_CROSS : m.x < W / 2 ? B_LEFT : B_RIGHT;
        }
        if (row != was) *dirty = 1;
        return e;
    }
    if (g_add.page) {
        int row = add_row_at(m.y);
        if (row >= 0) { if (row != g_add.sel) *dirty = 1; g_add.sel = row; if (m.left) e |= B_CROSS; }
        return e;
    }
    if (m.left && m.y >= l->tab_y - 4 && m.y < l->tab_y + l->tab_h + 4) {
        for (int o = 0; o < TABS; o++)
            if (m.x >= g_tab_x[o] && m.x < g_tab_x[o] + g_tab_w[o] && TAB_ORDER[o] != g_v.tab) {
                g_v.tab = TAB_ORDER[(o + TABS - 1) % TABS];      /* the tab before it, and one step on */
                e |= B_R1;
            }
        return e;
    }
    if (tip_n()) {
        int row = tip_at(m.y);
        if (row >= 0) { if (row != g_add.tip || g_v.onrow) *dirty = 1; g_add.tip = row; g_v.onrow = 0; if (m.left) e |= B_CROSS; }
        return e;
    }
    int row = m.y >= l->list_y ? (m.y - l->list_y) / l->row_h : -1;
    if (row == 0 && top_slot()) {
        if (!g_add.top || g_v.onrow) *dirty = 1;
        g_v.onrow = 0; g_add.top = 1;
        return m.left ? e | B_CROSS : e;
    }
    row -= top_place();
    if (row >= 0 && row < g_v.nnames && row < list_rows()) {
        if (g_add.top) *dirty = 1;
        g_v.onrow = g_add.top = 0;
        g_v.sel = g_v.first + row;
        if (g_v.sel != was) *dirty = 1;
        if (m.left) e |= B_CROSS;
    }
    return e;
}

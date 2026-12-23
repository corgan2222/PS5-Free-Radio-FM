// The radio's app on the game's phone (src/pc/phone_tile.c) against a stand-in for the loader. From the repository's root:
//   gcc -D_WIN32_WINNT=0x0A00 -include src/pc/compat/posix.h -Isrc/pc/compat -o build/pc/t/tile.exe tests/pc_phone_tile_test.c && build/pc/t/tile.exe
#include <windows.h>
#include <stdio.h>
#include <string.h>
#define GetModuleHandleW(n) ((HMODULE)1)
#define GetProcAddress(m, n) ((FARPROC)fake_get)
#define GetTickCount64() (g_now)
static ULONGLONG g_now = 1000;
static int fake_get(void *out, uint32_t size);
#include "../src/pc/phone_tile.c"
#define CHECK(c) do { if (!(c)) { printf("FAILED line %d: %s\n", __LINE__, #c); return 1; } } while (0)
static int g_there, g_menu, g_busy, g_out, g_chosen, g_added, g_removed, g_freed, g_asked;
static uint32_t g_ver = 1;
static int pic(void *c, const char *n, uint32_t w, uint32_t h, const uint8_t *p, size_t b, uint64_t *k) {
    if (g_busy) return UNAVAILABLE;
    if (w != 256 || h != 256 || b != 256 * 256 * 4 || p[3] || !p[128 * 1024 + 3]) return 1;   /* round corners */
    *k = 5; return 0;
}
static int add(void *c, const char *n, const char *l, uint64_t i, uint32_t *id) { if (i != 5) return 1; *id = 9; g_added++; return g_out ? 0 : UNAVAILABLE; }
static int del(void *c, uint32_t id) { g_removed += id == 9; return 0; }
static int freed(void *c, uint64_t k) { g_freed += k == 5; return 0; }
static int polled(void *c, uint32_t id, uint32_t *o) { *o = id == 9 && g_chosen; g_chosen = 0; return 0; }
static int fake_get(void *out, uint32_t size) {
    struct phone_ui *u = out;
    if (!g_there) return 0;
    u->size = size; u->version = g_ver; u->app_add = add; u->app_remove = del; u->release = freed; u->app_poll = polled; u->picture = pic;
    return 1;
}
void (*web_log)(const char *, ...);
int ingame_ready(void) { return g_menu; }
void ingame_ask(void) { g_asked++; }
static void later(int ms) { for (int i = 0; i < ms; i += 50) { g_now += 50; phone_tile_tick(); } }
int main(void) {
    later(3000); g_there = 1; later(3000); CHECK(!g_added);          /* no loader's table, then no menu */
    g_menu = g_busy = 1; later(3000); CHECK(!g_added);
    g_busy = 0; later(3000); CHECK(g_added == 1 && !g_asked);   /* the phone is put away: once, not again and again */
    g_out = 1; later(500); CHECK(!g_asked);
    g_chosen = 1; later(200); CHECK(g_asked == 1);
    later(1000); CHECK(g_asked == 1); g_out = 0; later(200);
    phone_tile_stop(); CHECK(g_removed == 1 && g_freed == 1); phone_tile_stop(); CHECK(g_removed == 1);
    memset(&g_p, 0, sizeof g_p); g_ver = 2; later(5000); CHECK(g_added == 1 && g_state == -1);      /* a table of another kind */
    puts("pc_phone_tile: ok");
    return 0;
}

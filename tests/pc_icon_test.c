// The station's picture in the wheel (src/pc/icon.c) against a stand-in for the loader. From the repository's root:
//   gcc -D_WIN32_WINNT=0x0A00 -include src/pc/compat/posix.h -Isrc/pc/compat -o build/pc/t/icon.exe tests/pc_icon_test.c && build/pc/t/icon.exe
#include <windows.h>
#include <string.h>
#define GetModuleHandleW(n) ((HMODULE)1)
#define GetProcAddress(m, n) ((FARPROC)fake_get)
#define GetTickCount64() (g_now)
#define GetModuleFileNameW(m, p, n) ((DWORD)wcslen(wcscpy(p, L"build\\pc\\t\\vise_core.dll")))
static ULONGLONG g_now = 1000;
static int fake_get(void *out, uint32_t size);
#include "../src/pc/icon.c"
#define CHECK(c) do { if (!(c)) { printf("FAILED line %d: %s\n", __LINE__, #c); return 1; } } while (0)
static uint64_t g_bound, g_entry, g_next = 100;
static int g_loads, g_releases, g_busy, g_there, g_bad;
static char g_names[8][64], g_paths[8][200];                 /* what it loaded; the path "" once released */
static uint64_t g_keys[8];
static int load(void *c, const char *path, const char *name, uint64_t *key) {
    if (g_busy) return UNAVAILABLE;
    if (g_bad) return 5;
    if (strncmp(path, "build\\pc\\t\\scripts\\FreeRadioFM\\", 31) || GetFileAttributesA(path) == INVALID_FILE_ATTRIBUTES) return 1;   /* from its scripts folder only */
    for (int i = 0; i < g_loads; i++) if (!strcmp(name, g_names[i]) || !strcmp(path, g_paths[i])) return 1;   /* nor a file it holds already */
    strcpy(g_paths[g_loads], path);
    g_keys[g_loads] = g_next;
    strcpy(g_names[g_loads++], name);
    *key = g_next++;
    return 0;
}
static int release(void *c, uint64_t key) { if (key == g_bound) { puts("FAILED: released while shown"); exit(1); }
    for (int i = 0; i < g_loads; i++) if (g_keys[i] == key) g_paths[i][0] = 0;
    g_releases++; return 0; }
static int bind_(void *c, uint64_t a, uint64_t key) { if (a != ICON_KEY) return 1; g_bound = key; return 0; }
static int fake_get(void *out, uint32_t size) {
    struct ui u = { sizeof u, 1, 1, 0, NULL, { 0 }, load, release, bind_ };
    if (!g_there) return 0;
    memcpy(out, &u, size);
    return 1;
}
static void log_(const char *f, ...) {}
uint64_t game_station(void) { return 5; }
int game_icon(uint64_t key) { g_entry = key; return 1; }
#undef fopen
FILE *pc_fopen(const char *p, const char *m) { return NULL; }
int pic_png(const char *p, const unsigned char *rgb, int w, int h) { FILE *f = fopen(p, "wb"); return w == PIC_SIDE && h == PIC_SIDE && f && !fclose(f); }
static void step(void) { g_now += 2500; icon_tick(); }

int main(void) {
    static unsigned char pic[PIC_BYTES];
#define NEW(v) (pic[0] = 40 * (v), pic[3] = 255, wheel_icon_tick(1, 5, pic, v))
    CHECK(offsetof(struct ui, load) == 0x120 && sizeof(struct ui) == 0x138);
    wheel_icon_init(log_);
    step(); wheel_icon_tick(1, 5, NULL, 1); CHECK(!g_file);      /* no picture yet */
    CreateDirectoryA("build\\pc\\t\\scripts", NULL); CreateDirectoryA("build\\pc\\t\\scripts\\FreeRadioFM", NULL);
    fclose(fopen("build\\pc\\t\\scripts\\FreeRadioFM\\wheel_1_0.png", "wb"));   /* left by a crash: must be gone at the end */
    NEW(1); step(); CHECK(!g_loads);      /* the loader's table is not there yet */
    g_there = g_busy = 1; step(); CHECK(!g_loads && g_file);     /* there, but busy: asked again */
    g_busy = 0; step(); CHECK(g_loads == 1 && g_bound == 100 && g_entry == ICON_KEY && !g_file);
    wheel_icon_tick(1, 5, pic, 1); step(); CHECK(g_loads == 1);  /* the same picture is not loaded again */
    for (unsigned v = 2; v < 6; v++) { NEW(v); step(); CHECK(g_loads == (int)v && g_bound == 99 + v); }
    wheel_icon_tick(1, 5, pic, 6); CHECK(!g_file && g_loads == 5);   /* a new version with the same pixels */
    step(); CHECK(g_releases == 4);                              /* only the one shown is left */
    g_bad = 1; pic[0] = 7; wheel_icon_tick(1, 5, pic, 7);
    step(); step(); CHECK(g_bound == 104);                       /* tried again, three times in all */
    step(); step(); CHECK(!g_bound && !g_entry && g_releases == 5 && !g_file);   /* then not the logo of the station before */
    g_bad = 0; wheel_icon_tick(1, 5, pic, 8); step(); CHECK(g_bound == 105 && g_entry == ICON_KEY);
    icon_stop(); CHECK(!g_bound && !g_entry && g_releases == 6);
    CHECK(GetFileAttributesA("build\\pc\\t\\scripts\\FreeRadioFM") == INVALID_FILE_ATTRIBUTES);   /* nothing left behind */
    puts("pc_icon: ok");
    return 0;
}

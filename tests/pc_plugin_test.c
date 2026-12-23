// Runs the finished PC plugin (build/pc/FreeRadioFM.asi) without the game: the game's own program file is laid out in
// memory at its address, so that the plugin's checks meet the real bytes; the radio's station list and one wave player
// are made up; this program plays loader and mixer. What the mixer would hear is written to build/pc/heard.wav.
//   plugin_test <game_scarlett_master.exe>      needs the internet (the default station)
//   plugin_test <game_scarlett_master.exe> <n>  then stays for n seconds as a game with its radio on, for tests/pc_web_test.py
// The data folder is build/pc/home.
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <math.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "../src/pc/vise.h"

#ifndef OUT
#define OUT "build/pc"
#endif
#define BASE 0x140000000ull
#define Q(a) (*(uint64_t *)(a))
#define D(a) (*(uint32_t *)(a))
#define W(a) (*(uint16_t *)(a))
#define CHECK(c) do { if (!(c)) { printf("FAILED line %d: %s\n", __LINE__, #c); exit(1); } } while (0)

static void (*g_tick)(void *, double);
static void log_line(void *ctx, int level, struct vise_text t) { (void)ctx; (void)level; printf("loader: %.*s\n", (int)t.len, t.data); }
static int reg(void *ctx, void (*fn)(void *, double), void *user, struct vise_handle *h) { (void)ctx; (void)user; g_tick = fn; h->id = 1; return 0; }
static void (*g_hud)(void *, const struct vise_draw *);
static int g_texts, g_pictures;                             /* drawn by the notice */
static int hud(void *ctx, void (*fn)(void *, const struct vise_draw *), void *user, struct vise_handle *h) { (void)ctx; (void)user; g_hud = fn; h->id = 2; return 0; }
static void rect(void *c, float x, float y, float w, float h, float r, float g, float b, float a, float o) { (void)c; (void)r; (void)g; (void)b; (void)a; (void)o; CHECK(x > 0 && y > 0 && w > 0 && x + w < 1920 && y + h < 1080); }
static void text_px(void *c, float x, float y, struct vise_text t, float px, int w, float r, float g, float b, float a, int al) { (void)c; (void)x; (void)y; (void)px; (void)w; (void)r; (void)g; (void)b; (void)a; (void)al; g_texts += t.len > 0; }
static void measure(void *c, struct vise_text t, float px, int weight, float *w, float *h) { (void)c; (void)weight; *w = t.len * px / 2; *h = px; }
static void clip(void *c, float x, float y, float w, float h) { (void)c; (void)x; (void)y; (void)w; (void)h; }
static void unclip(void *c) { (void)c; }
static uint32_t canvas(void *c, uint32_t w, uint32_t h) { static uint32_t n; (void)c; CHECK(w && h); return ++n; }
static int update(void *c, uint32_t id, const uint8_t *p, size_t n, uint32_t stride) { (void)c; (void)stride; CHECK(id && p && n); return 1; }
static int draw(void *c, uint32_t id, float x, float y, float w, float h, float r, float g, float b, float a) { (void)c; (void)x; (void)y; (void)w; (void)h; (void)r; (void)g; (void)b; (void)a; CHECK(id); g_pictures++; return 1; }
static void gone(void *c, uint32_t id) { (void)c; CHECK(id); }
static const struct vise_draw DRAW = { .size = sizeof DRAW, .width = 1920, .height = 1080, .rect = rect, .text_px = text_px, .measure_px = measure,
                                       .clip = clip, .unclip = unclip, .create_canvas = canvas, .update_canvas = update, .draw_canvas = draw, .destroy_canvas = gone };
static int unreg(void *c, struct vise_handle h) { (void)c; CHECK(h.id); return 0; }
static int has(void *c, struct vise_text t, int *out) { (void)c; (void)t; *out = 1; return 0; }
static int menu_open(void *c, int *out) { (void)c; *out = 0; return 0; }
static int image(void *ctx, struct vise_image *o) { (void)ctx; o->base = BASE; o->build = (struct vise_text){ "test", 4 }; return 0; }

static void load(const char *path) {
    FILE *f = fopen(path, "rb");
    static uint8_t h[0x1000];
    CHECK(f && fread(h, 1, sizeof h, f) == sizeof h);
    uint8_t *pe = h + D(h + 0x3C);
    CHECK(Q(pe + 48) == BASE);
    CHECK(VirtualAlloc((void *)BASE, D(pe + 80), MEM_RESERVE | MEM_COMMIT, PAGE_EXECUTE_READWRITE) == (void *)BASE);
    for (int i = 0; i < W(pe + 6); i++) {
        uint8_t *s = pe + 24 + W(pe + 20) + 40 * i;
        _fseeki64(f, D(s + 20), SEEK_SET);
        CHECK(fread((void *)(BASE + D(s + 12)), 1, D(s + 16), f) == D(s + 16));
    }
    fclose(f);
}

int main(int argc, char **argv) {
    static uint8_t radio[0x2000], station[256][0x400], asset[256][0x80], entries[2 * 0x18], globals[0x2000], out[0x40], wp[0x120], other[0x120];
    static float buffers[8][256];
    static int16_t heard[48000 * 12][2];
    CHECK(argc >= 2);
    setvbuf(stdout, NULL, _IONBF, 0);
    CreateDirectoryA(OUT "/home", NULL);
    static char home[MAX_PATH];
    GetFullPathNameA(OUT "/home", sizeof home, home, NULL);
    SetEnvironmentVariableA("FREE_RADIO_FM_HOME", home);
    FILE *st = fopen(OUT "/home/stations.txt", "w");
    CHECK(st && fputs("Groove Salad|Ambient=https://ice2.somafm.com/groovesalad-128-mp3\n", st) >= 0 && !fclose(st));
    load(argv[1]);
    /* 141 stations, 22 on the wheel, the hidden one at 100 with sound id 0x1234 */
    Q(BASE + 0xAB5CDF8) = (uint64_t)radio;
    D(radio + 0x840) = 141;
    D(radio + 0x964) = 22;
    for (int i = 0; i < 141; i++) {
        Q(radio + 0x40 + 8 * i) = (uint64_t)station[i];
        Q(station[i] + 0x360) = (uint64_t)asset[i];
        W(station[i] + 8) = (uint16_t)(0x2000 + i);
        D(asset[i] + 8) = i == 100 ? 0xFD094486u : 0x1000u + i;
        D(asset[i] + 1) = i < 22 ? 0 : 0x10;
        D(asset[i] + 0xC) = 10u * i;
    }
    W(station[100] + 8) = 0x1234;
    D(asset[100] + 0xC) = 5;
    D(asset[100] + 0x2C) = 0x0020283C;
    Q(radio + 8) = (uint64_t)entries;
    W(radio + 0x10) = 2;
    D(entries) = 0xFD094486u;
    D(entries + 0x18) = 0x914C61B6u;
    Q(entries + 0x20) = 77;
    /* the mixer: two channels of our station's wave player, one of another's */
    Q(BASE + 0xA924088) = (uint64_t)globals;
    Q(BASE + 0xA923120) = (uint64_t)out;
    Q(out + 0x28) = (uint64_t)buffers;
    W(wp + 8) = 2; W(wp + 10) = 5; W(wp + 0x34) = 0x1234; W(wp + 0x78) = 2;
    W(other + 8) = 7; W(other + 0x34) = 0x999; W(other + 0x78) = 1;

    HMODULE m = LoadLibraryA(OUT "/FreeRadioFM.asi");
    CHECK(m);
    int (*init)(const struct vise_host *, struct vise_info *) = (void *)GetProcAddress(m, "vise_plugin_init");
    void (*done)(const struct vise_host *) = (void *)GetProcAddress(m, "vise_plugin_shutdown");
    struct vise_host host = { sizeof host, 1, 10, NULL, log_line, reg, unreg, has, { 0 }, NULL, NULL, NULL, menu_open, image, { 0 }, hud, unreg };
    struct vise_info info = { 0 };           /* as the loader hands it over; it refuses a size under 56 */
    CHECK(init && done && init(&host, &info) == VISE_OK && info.size == 56 && g_tick);
    g_tick(NULL, 0);
    uint8_t (**slot)(void *) = (void *)(BASE + 0x65F4E20);
    CHECK(Q(slot) == BASE + 0x34EB0);                       /* the checks passed on the real file, nothing changed yet */
    for (int i = 0; i < 250 && Q(slot) == BASE + 0x34EB0; i++) Sleep(100);
    CHECK(Q(slot) != BASE + 0x34EB0);
    CHECK(D(asset[100] + 1) == 0 && D(asset[100] + 0xC) == 210 + 1000 && radio[0x978] == 1 && Q(entries + 8) == 77);
    CHECK(D(asset[100] + 0x2C) == 0xFFFFFFFFu && D(asset[50] + 1) == 0x10);
    uint8_t *volatile frame = (uint8_t *)(BASE + 0x34EB0);
    frame[0] = 0xB0; frame[1] = 1; frame[2] = 0xC3;           /* the game's own frame function: "made a frame", nothing else */
    Q(radio + 0xF90) = (uint64_t)out;                        /* in a vehicle, its radio on, tuned to our station */
    Q(radio + 0xF60) = (uint64_t)station[100];
    radio[0x1000] = 1;
    Sleep(8000);                                            /* the stream opens and fills the ring */

    LARGE_INTEGER hz, start, now;
    QueryPerformanceFrequency(&hz);
    QueryPerformanceCounter(&start);
    double left = 0, right = 0;
    int silent = 0, ticks = 48000 * 12 / 256;
    for (int t = 0; t < ticks; t++) {
        do { QueryPerformanceCounter(&now); if ((now.QuadPart - start.QuadPart) * 48000 / hz.QuadPart < 256ll * t) Sleep(1); else break; } while (1);
        D(globals + 0x1548)++;
        for (int i = 0; i < 256; i++) buffers[7][i] = 0.25f;
        CHECK((*slot)(wp) == 1 && (*slot)(other) == 1 && buffers[7][9] == 0.25f);
        double sum = 0;
        for (int i = 0; i < 256; i++) {
            float l = buffers[2][i], r = buffers[5][i];
            CHECK(fabsf(l) <= 1 && fabsf(r) <= 1);
            left += l * l; right += r * r; sum += fabsf(l) + fabsf(r);
            heard[t * 256 + i][0] = (int16_t)(l * 32767); heard[t * 256 + i][1] = (int16_t)(r * 32767);
        }
        silent += sum == 0;
    }
    int n = ticks * 256;
    printf("heard %d s: left %.4f, right %.4f, silent ticks %d of %d\n", n / 48000, sqrt(left / n), sqrt(right / n), silent, ticks);
    uint32_t wav[11] = { 0x46464952, 36 + n * 4, 0x45564157, 0x20746D66, 16, 0x20001, 48000, 192000, 0x100004, 0x61746164, n * 4 };
    FILE *f = fopen(OUT "/heard.wav", "wb");
    CHECK(f && fwrite(wav, 44, 1, f) == 1 && fwrite(heard, 4, n, f) == (size_t)n);
    fclose(f);
    if (argc > 2) {
        puts("pc_plugin: serving");
        for (ULONGLONG end = GetTickCount64() + 1000ull * strtoul(argv[2], NULL, 10); GetTickCount64() < end && GetFileAttributesA(OUT "/stop") == INVALID_FILE_ATTRIBUTES;) {
            static uint64_t t;
            QueryPerformanceCounter(&now);
            if ((now.QuadPart - start.QuadPart) * 48000 / hz.QuadPart < 256ll * (long long)(ticks + t)) { Sleep(1); continue; }
            if (t++ % 8 == 0) {                             /* the overlay's frame; the file "foot" lets the player get out */
                g_hud(NULL, &DRAW);
                Q(radio + 0xF90) = GetFileAttributesA(OUT "/foot") == INVALID_FILE_ATTRIBUTES ? (uint64_t)out : 0;
            }
            D(globals + 0x1548)++;
            if (Q(radio + 0xF90)) (*slot)(wp);              /* on foot no radio plays */
        }
    }
    done(&host);
    CHECK(Q(slot) == BASE + 0x34EB0);                       /* the game's own slot is back */
    CHECK(sqrt(left / n) > 0.001 && sqrt(right / n) > 0.001 && silent < ticks / 20);
    if (argc > 2) printf("notices: %d texts, %d pictures\n", g_texts, g_pictures);
    puts("pc_plugin: ok");
    fflush(stdout);
    TerminateProcess(GetCurrentProcess(), 0);
}

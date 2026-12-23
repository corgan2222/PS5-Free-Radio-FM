// A new build of the PC's plugin while the game runs, as the loader does it: the old copy's vise_plugin_shutdown, then
// vise_plugin_init of the new one, both in one process. The new copy must take over the page, the ports and the logs,
// and nothing of the old one may go on. (That the slot is given back: pc_plugin_test.c.) Run: sh src/pc/build.sh reload (no game may run, or see OUT)
#include <winsock2.h>
#include <windows.h>
#include <tlhelp32.h>
#include <stdio.h>
#include <string.h>
#include "../src/pc/vise.h"
#ifndef OUT                                    /* the build beside a running game: OUT=build/pcside sh src/pc/build.sh reload */
#define OUT "build/pc"
#define WEB 9180
#endif
#define WIDE_(s) L##s
#define WIDE(s) WIDE_(s)
#define LOUT WIDE(OUT)
#define TEXT_(n) #n
#define TEXT_OF(n) TEXT_(n)
#define PAGE "web: page on port " TEXT_OF(WEB)
#define CHECK(x) do { if (!(x)) { printf("failed, line %d: %s\n", __LINE__, #x); TerminateProcess(GetCurrentProcess(), 1); } } while (0)

static void (*g_tick)(void *, double);
static void (*g_hud)(void *, const struct vise_draw *);
static int t_tick(void *c, void (*f)(void *, double), void *u, struct vise_handle *h) { g_tick = f; h->id = 1; return 0; }
static int t_hud(void *c, void (*f)(void *, const struct vise_draw *), void *u, struct vise_handle *h) { g_hud = f; h->id = 2; return 0; }
static int t_unreg(void *c, struct vise_handle h) { if (h.id == 1) g_tick = NULL; else g_hud = NULL; return 0; }
static void t_log(void *c, int l, struct vise_text t) { printf("%.*s\n", (int)t.len, t.data); }
static int t_has(void *c, struct vise_text t, int *o) { *o = 1; return 0; }
static int t_open(void *c, int *o) { *o = 0; return 0; }
static int t_name(void *c, struct vise_text t, uint64_t *o) { return 1; }
static int t_native(void *c, uint64_t h, struct vise_native *n) { return 1; }
static int t_image(void *c, struct vise_image *o) { static char none[4096]; o->base = (uint64_t)none; return 0; }
static const struct vise_host host = { sizeof host, 1, 10, NULL, t_log, t_tick, t_unreg, t_has, { 0 }, t_native, NULL, t_name, t_open, t_image, { 0 }, t_hud, t_unreg };

static int threads(void) {
    THREADENTRY32 e = { .dwSize = sizeof e };
    HANDLE s = CreateToolhelp32Snapshot(TH32CS_SNAPTHREAD, 0);
    int n = 0;
    for (BOOL ok = Thread32First(s, &e); ok; ok = Thread32Next(s, &e)) n += e.th32OwnerProcessID == GetCurrentProcessId();
    CloseHandle(s);
    return n;
}
/* Which module each thread began in, and what name it has: a thread of ours that goes on is seen here. */
static int ours(void) {
    LONG (WINAPI *ask)(HANDLE, int, void *, ULONG, ULONG *) = (void *)GetProcAddress(GetModuleHandleA("ntdll"), "NtQueryInformationThread");
    THREADENTRY32 e = { .dwSize = sizeof e };
    HANDLE s = CreateToolhelp32Snapshot(TH32CS_SNAPTHREAD, 0);
    int n = 0;
    for (BOOL ok = Thread32First(s, &e); ok; ok = Thread32Next(s, &e)) {
        char name[MAX_PATH] = "?";
        void *start = NULL;
        HMODULE m;
        if (e.th32OwnerProcessID != GetCurrentProcessId() || e.th32ThreadID == GetCurrentThreadId()) continue;
        HANDLE t = OpenThread(THREAD_QUERY_INFORMATION, FALSE, e.th32ThreadID);
        ask(t, 9, &start, sizeof start, NULL);
        CloseHandle(t);
        if (GetModuleHandleExA(6, start, &m)) GetModuleFileNameA(m, name, sizeof name);
        char *file = strrchr(name, '\\') ? strrchr(name, '\\') + 1 : name;
        printf("  thread %lu began in %s\n", e.th32ThreadID, file);
        n += strstr(name, "reload.") || !_stricmp(file, "msvcrt.dll");   /* a thread of the C runtime's is ours too; the others are Windows' */
    }
    CloseHandle(s);
    return n;
}
static int page(void) {                                      /* 1 when the web page answers */
    struct sockaddr_in a = { .sin_family = AF_INET, .sin_port = htons(WEB), .sin_addr.s_addr = htonl(INADDR_LOOPBACK) };
    SOCKET s = socket(AF_INET, SOCK_STREAM, 0);
    char b[16] = "";
    int ok = !connect(s, (struct sockaddr *)&a, sizeof a) && send(s, "GET / HTTP/1.0\r\n\r\n", 18, 0) == 18 && recv(s, b, 12, 0) > 8 && !strncmp(b + 9, "200", 3);
    closesocket(s);
    return ok;
}
static int has_line(const char *file, const char *want) {
    static char b[65536];
    FILE *f = fopen(file, "rb");
    size_t n = f ? fread(b, 1, sizeof b - 1, f) : 0;
    if (f) fclose(f);
    b[n] = 0;
    return strstr(b, want) != NULL;
}
static void run(int ms) { for (ULONGLONG e = GetTickCount64() + ms; GetTickCount64() < e; Sleep(10)) if (g_tick) g_tick(NULL, 0); }

int main(void) {
    static wchar_t home[MAX_PATH];
    WSADATA w;
    setvbuf(stdout, NULL, _IONBF, 0);
    WSAStartup(0x202, &w);
    CHECK(!page());                                          /* a radio that runs already would be stopped by this test */
    GetFullPathNameW(LOUT L"/reloadhome", MAX_PATH, home, NULL);
    CreateDirectoryW(home, NULL);
    SetEnvironmentVariableW(L"FREE_RADIO_FM_HOME", home);
    int before = threads();
    void (*done)(const struct vise_host *) = NULL;
    for (int i = 0; i < 6; i++) {
        char copy[80];
        snprintf(copy, sizeof copy, OUT "/reload.%d.asi", i);
        CHECK(CopyFileA(OUT "/FreeRadioFM.asi", copy, FALSE));
        HMODULE m = LoadLibraryA(copy);
        CHECK(m);
        int (*init)(const struct vise_host *, struct vise_info *) = (void *)GetProcAddress(m, "vise_plugin_init");
        struct vise_info info = { 0 };
        ULONGLONG a = GetTickCount64();
        if (done) {
            done(&host);
            ULONGLONG t = GetTickCount64() - a;
            printf("copy %d off, the game waited %llu ms\n", i - 1, t);
            CHECK(t < 100 && !g_tick && !g_hud);
        }
        done = (void *)GetProcAddress(m, "vise_plugin_shutdown");
        CHECK(!init(&host, &info) && info.size == 56 && g_tick && g_hud);
        if (i == 2 || i == 3) { run(i * 100 - 150); continue; }  /* the next one comes while this one still waits for the lock */
        if (i) run(1000);                                    /* the old copy's page may still answer for a moment */
        while (!page()) { run(50); CHECK(GetTickCount64() - a < 12000); }
        printf("copy %d: page there after %llu ms, %d threads\n", i, GetTickCount64() - a, threads());
        run(i == 1 ? 300 : 3500);                            /* and once changed at once, while it still starts */
        CHECK(has_line(OUT "/reloadhome/player.log", PAGE) && !has_line(OUT "/reloadhome/player.log", "stopped") && page());
        CHECK(!has_line(OUT "/reloadhome/player.log", "control port busy"));
        CHECK(!has_line(OUT "/reloadhome/menu.log", "switched off"));
    }
    done(&host);
    Sleep(4000);
    printf("all off: %d threads, %d before\n", threads(), before);
    CHECK(!page() && has_line(OUT "/reloadhome/player.log", "stopped") && has_line(OUT "/reloadhome/menu.log", "switched off"));
    CHECK(!ours());
    puts("pc_reload: ok");
    TerminateProcess(GetCurrentProcess(), 0);
}

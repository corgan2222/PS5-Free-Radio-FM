// The picture of our station in the radio wheel on the PC. The player hands over what it has for the entry that plays
// (a station's logo, a track's cover: wheel_icon.h); VISE loads it as a picture of the game's UI and answers the hidden
// station's own icon with it. A new one is bound before the one it replaces is given back.
// ponytail: a wheel that is open may keep the picture it began with, as it does with the text.
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include "../vip/picture.h"
#include "../vip/wheel_icon.h"
#include "game.h"
#include "icon.h"

#define ICON_KEY 0x4565E7460CD71E92ull      /* the UI store's key of "radio_mudclub", the hidden station's own icon */
enum { OK = 0, UNAVAILABLE = 7 };           /* VISE's status numbers */
#define OLD 12                              /* the game may hold a replaced picture until the wheel opens again */

/* vise_core.dll's table of the game's UI, version 1; it grows at its end only. */
struct ui {
    uint32_t size, version, available, reserved;
    void *ctx, *unused[33];
    int (*load)(void *ctx, const char *path, const char *name, uint64_t *key);
    int (*release)(void *ctx, uint64_t key);
    int (*bind)(void *ctx, uint64_t asset, uint64_t key);    /* key 0: the game's own again */
};

static log_fn L;
static volatile LONG g_file;                /* 0 the player may write the file, 1 it waits for the game's thread */
static struct ui g_ui;
static uint64_t g_cur, g_old[OLD];          /* the picture shown; those still to be given back */

static wchar_t g_dir[MAX_PATH + 80];         /* <VISE's scripts folder>\FreeRadioFM: VISE reads pictures from in there only */
static char g_folder[3 * MAX_PATH + 240];   /* the same as UTF-8 */
/* The file in it, there only until VISE has read it. Another name for each picture: VISE refuses a path it holds a
   picture of already. */
static wchar_t g_name[40];
static char g_path[sizeof g_folder + 40];
static volatile LONG g_again;               /* VISE did not take it: the same pixels count as new */

static int find_folder(void) {
    wchar_t ini[MAX_PATH + 80], sub[64];
    HMODULE m = GetModuleHandleW(L"vise_core.dll");
    DWORD n = m ? GetModuleFileNameW(m, g_dir, MAX_PATH) : 0;
    if (!n || n >= MAX_PATH) return 0;
    while (n && g_dir[n - 1] != L'\\') n--;
    g_dir[n] = 0;
    _snwprintf(ini, MAX_PATH + 80, L"%lsvise.ini", g_dir);
    GetPrivateProfileStringW(L"luau", L"scripts_dir", L"scripts", sub, 64, ini);
    GetPrivateProfileStringW(L"vise", L"scripts_dir", sub, sub, 64, ini);
    wcscat(g_dir, sub);
    CreateDirectoryW(g_dir, NULL);
    wcscat(g_dir, L"\\FreeRadioFM");
    n = (DWORD)WideCharToMultiByte(CP_UTF8, 0, g_dir, -1, g_folder, sizeof g_folder, NULL, NULL);
    if (!n) { g_folder[0] = 0; return 0; }
    /* what a game that crashed left there */
    wchar_t old[MAX_PATH + 340];
    WIN32_FIND_DATAW d;
    _snwprintf(old, MAX_PATH + 340, L"%ls\\wheel_*.png", g_dir);
    HANDLE h = FindFirstFileW(old, &d);
    if (h != INVALID_HANDLE_VALUE) {
        do { _snwprintf(old, MAX_PATH + 340, L"%ls\\%ls", g_dir, d.cFileName); DeleteFileW(old); } while (FindNextFileW(h, &d));
        FindClose(h);
    }
    return 1;
}
static void file_done(void) {
    wchar_t p[MAX_PATH + 130];
    _snwprintf(p, MAX_PATH + 130, L"%ls\\%ls", g_dir, g_name);
    DeleteFileW(p);
    RemoveDirectoryW(g_dir);
    InterlockedExchange(&g_file, 0);
}

/* The player's thread: only files here. */
void wheel_icon_init(log_fn log) { L = log; }
void wheel_icon_tick(pid_t pid, uint64_t station, const unsigned char *rgba, unsigned version) {
    static unsigned done;
    static unsigned char rgb[PIC_SIDE * PIC_SIDE * 3], was[sizeof rgb];
    static const unsigned char night[3] = { 20, 10, 38 };    /* behind a transparent logo, as on the web page */
    static time_t failed;
    if (pid <= 0 || !station || !rgba || version == done || g_file || time(NULL) - failed < 5) return;
    for (int i = 0; i < PIC_SIDE * PIC_SIDE; i++)
        for (int c = 0; c < 3; c++) rgb[i * 3 + c] = (unsigned char)((rgba[i * 4 + c] * rgba[i * 4 + 3] + night[c] * (255 - rgba[i * 4 + 3])) / 255);
    if (InterlockedExchange(&g_again, 0)) memset(was, 0, sizeof was);
    if (memcmp(rgb, was, sizeof rgb)) {                      /* a stream that came back has the picture it had */
        static unsigned n;
        _snwprintf(g_name, 40, L"wheel_%llx_%u.png", (unsigned long long)GetTickCount64(), n++);
        if ((!g_folder[0] && !find_folder()) || (!CreateDirectoryW(g_dir, NULL) && GetLastError() != ERROR_ALREADY_EXISTS) ||
            snprintf(g_path, sizeof g_path, "%s\\%ls", g_folder, g_name) < 0 || !pic_png(g_path, rgb, PIC_SIDE, PIC_SIDE)) { failed = time(NULL); L("icon: the picture could not be written"); return; }
        memcpy(was, rgb, sizeof was);
        InterlockedExchange(&g_file, 1);
    }
    done = version;
}

static int ui_ready(void) {
    static int state;                       /* 1 there, -1 not in this loader */
    if (state) return state > 0;
    HMODULE m = GetModuleHandleW(L"vise_core.dll");
    int (*get)(void *, uint32_t) = m ? (void *)GetProcAddress(m, "vise_core_get_gameui_api") : NULL;
    if (get && !get(&g_ui, sizeof g_ui)) {                   /* not there yet */
        static int asked;
        if (++asked == 60) L("icon: VISE's pictures are not there yet");
        return 0;
    }
    state = get && g_ui.version == 1 && g_ui.size >= sizeof g_ui && g_ui.load && g_ui.release && g_ui.bind ? 1 : -1;
    if (state < 0) L("icon: this VISE shows no pictures of plugins, the wheel keeps the borrowed one");
    return state > 0;
}

static void give_back(void) {
    for (int i = 0; i < OLD; i++) if (g_old[i] && g_ui.release(g_ui.ctx, g_old[i]) != UNAVAILABLE) g_old[i] = 0;
}

/* The borrowed picture again, not the logo of another station. 0 when VISE is busy. */
static int take_off(int place) {
    int rc = g_ui.bind(g_ui.ctx, ICON_KEY, 0);
    if (rc != OK) { L("icon: the picture cannot be taken off (%d)", rc); return 0; }
    game_icon(0);
    g_old[place] = g_cur;
    g_cur = 0;
    return 1;
}

/* The game's script thread. */
void icon_tick(void) {
    static ULONGLONG next;
    static unsigned n, tries;
    ULONGLONG now = GetTickCount64();
    char name[48];
    uint64_t key = 0;
    int place = -1, rc;
    if (now < next || !L || !game_station()) return;
    next = now + 500;
    if (!ui_ready()) return;
    give_back();
    if (g_cur) game_icon(ICON_KEY);                          /* the game may have built the wheel's list again */
    for (int i = 0; i < OLD; i++) if (!g_old[i]) place = i;
    if (!g_file || place < 0) return;
    /* a name of its own each time: the one shown still has the last one, and so may a build before this one */
    snprintf(name, sizeof name, "freeradio_%llx_%u", (unsigned long long)now, n++);
    rc = g_ui.load(g_ui.ctx, g_path, name, &key);
    if (rc == UNAVAILABLE) return;                           /* again in half a second */
    if (rc == OK && key && (rc = g_ui.bind(g_ui.ctx, ICON_KEY, key)) == OK) {
        g_old[place] = g_cur;
        g_cur = key;
        L("icon: picture %u given to the wheel in %u ms, %s", n, (unsigned)(GetTickCount64() - now), game_icon(ICON_KEY) ? "on our entry" : "our entry follows");
    } else {
        if (rc == OK) rc = -1;
        if (key) { g_old[place] = key; if (rc == UNAVAILABLE) return; }
        L("icon: VISE did not take the picture (%d)", rc);
        next = now + 2000;
        if (++tries < 3) return;
        if (g_cur) {
            for (place = 0; place < OLD && g_old[place]; place++) {}
            if (place == OLD || !take_off(place)) return;
        }
        InterlockedExchange(&g_again, 1);
    }
    tries = 0;
    file_done();
}

void icon_stop(void) {
    if (g_file) file_done();
    if (!g_ui.release) return;
    give_back();
    for (int i = 0; i < OLD && g_cur; i++) if (!g_old[i] && !take_off(i)) break;
    give_back();
    for (int i = 0; i < OLD; i++) if (g_old[i]) L("icon: the game still holds picture %llx, it stays loaded", (unsigned long long)g_old[i]);
}

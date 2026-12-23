// Free Radio FM on the PC: a VISE plugin. The PS5's player with its web page (src/vip/player.c, src/player/web.c) runs
// as a thread of the game; what the PS5 did for it is in posix.c, system.c, notice.c and game.c.
//
// Everything it keeps is in %APPDATA%\FreeRadioFM (what the PS5 has in /data/gta6-free-radio-fm). Music files come from
// Windows' Music folder; pc.ini there names another:   [radio]  music=D:\Music
// The loader can put a new build in while the game runs ([vise] enable_plugin_watch=true in vise.ini): it calls
// vise_plugin_shutdown here and vise_plugin_init in the new copy, whose player waits for this one's lock.
// The environment variable FREE_RADIO_FM_HOME names another data folder, for tests; its folder "music" is the music then.
#include <process.h>
#include <initguid.h>
#include <knownfolders.h>
#include <shlobj.h>
#include <mmsystem.h>
#include "../player/radio_version.h"
#include "game.h"
#include "../player/web.h"
#include "icon.h"
#include "ingame.h"
#include "notice.h"
#include "phone.h"
#include "phone_tile.h"
#include "vise.h"

int player_main(void);

static struct vise_host g_host;
static struct vise_handle g_tick, g_hud;

static void utf8(const wchar_t *w, char *out, int cap) { if (!WideCharToMultiByte(CP_UTF8, 0, w, -1, out, cap, NULL, NULL)) out[0] = 0; }
static void known(const KNOWNFOLDERID *id, wchar_t *out) {
    PWSTR p = NULL;
    out[0] = 0;
    if (!SHGetKnownFolderPath(id, 0, NULL, &p)) lstrcpynW(out, p, MAX_PATH);
    CoTaskMemFree(p);
}

static int pc_op(const char *op, int here, char *out, size_t cap) {
    return strncmp(op, "key", 3) ? phone_op(op, here, out, cap) : ingame_key_op(op, here, out, cap);
}

static unsigned __stdcall player_thread(void *arg) {
    wchar_t data[MAX_PATH + 40], music[MAX_PATH + 40], ini[MAX_PATH + 60], usual[MAX_PATH + 40];
    char d[1200], m[1200];
    if (arg) { WaitForSingleObject((HANDLE)arg, INFINITE); CloseHandle((HANDLE)arg); pc_off = 0; }   /* switched off and on: after the player before this one */
    if (GetEnvironmentVariableW(L"FREE_RADIO_FM_HOME", data, MAX_PATH)) _snwprintf(usual, MAX_PATH + 40, L"%ls\\music", data);
    else {
        known(&FOLDERID_RoamingAppData, data);
        wcscat(data, L"\\FreeRadioFM");
        known(&FOLDERID_Music, usual);
    }
    _wmkdir(data);
    _snwprintf(ini, MAX_PATH + 60, L"%ls\\pc.ini", data);
    GetPrivateProfileStringW(L"radio", L"music", usual, music, MAX_PATH, ini);
    utf8(data, d, sizeof d);
    utf8(music, m, sizeof m);
    pc_folders(d, m);
    ingame_config(ini);
    web_pc = pc_op;
    timeBeginPeriod(1);                      /* the player waits in steps of a few milliseconds, Windows else in steps of 16 */
    player_main();
    timeEndPeriod(1);
    return 0;
}

/* The loader's tick, on the game's script thread. */
static void on_tick(void *user, double dt) {
    struct vise_image image = { .size = sizeof image };
    (void)user; (void)dt;
    if (!game_running() && !g_host.target_image(g_host.ctx, &image) && image.base) game_image(image.base);
    ingame_tick();
    icon_tick();
    phone_tile_tick();
}
static void on_draw(void *user, const struct vise_draw *d) { pictures_begin(d); ingame_wheel_draw(d); ingame_draw(d); notice_draw(user, d); }

static struct vise_text text(const char *t) { return (struct vise_text){ t, strlen(t) }; }

__declspec(dllexport) int vise_plugin_init(const struct vise_host *host, struct vise_info *info) {
    static uintptr_t player;
    HMODULE self;
    int overlay = 0;
    if (!host || !info) return VISE_INVALID_ARG;
    if (host->major != 1 || host->minor < 10 || host->size < sizeof *host) return VISE_ABI_MISMATCH;
    g_host = *host;
    /* Pinned: the player's threads and an audio thread inside the hook outlive the loader's hold on the plugin. */
    if (!GetModuleHandleExA(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS | GET_MODULE_HANDLE_EX_FLAG_PIN, (const char *)on_tick, &self)) return VISE_INVALID_ARG;
    player = _beginthreadex(NULL, 8 << 20, player_thread, (void *)player, 0, NULL);
    *info = (struct vise_info){ sizeof *info, 1, 10, text("Free Radio FM"), text(RADIO_VERSION), text("corgan2222") };
    if (g_host.register_hud(g_host.ctx, on_draw, NULL, &g_hud)) g_hud.id = 0;
    /* no menu that cannot be seen: it would take the game's keys all the same */
    if (g_hud.id && !g_host.has(g_host.ctx, text("overlay_draw"), &overlay) && overlay) ingame_start(host);
    else g_host.log(g_host.ctx, 2, text("Free Radio FM: no overlay here, so no menu in the game; the web page works"));
    return g_host.register_tick(g_host.ctx, on_tick, NULL, &g_tick);
}

__declspec(dllexport) void vise_plugin_shutdown(const struct vise_host *host) {
    (void)host;
    ingame_stop();
    phone_tile_stop();
    if (g_hud.id) g_host.unregister_hud(g_host.ctx, g_hud);
    if (g_tick.id) g_host.unregister_tick(g_host.ctx, g_tick);
    g_hud.id = g_tick.id = 0;
    icon_stop();
    game_uninstall();
    pc_off = 1;                              /* the threads end by themselves; the game does not wait for them */
}

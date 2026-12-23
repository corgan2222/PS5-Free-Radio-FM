// The menu in the game, without the game: the plugin's own objects with this program as loader, ViceHook and Windows.
// Opens the menu by key and by controller, walks through it by keys and mouse, and writes what the overlay would show
// to build/pc/t/menu_*.ppm. The real mouse and keyboard are not touched.   sh src/pc/build.sh menu
#include <windows.h>
#include <shellapi.h>
#include <stdio.h>
#define GetModuleHandleW(n) ((HMODULE)1)
#define GetProcAddress(m, n) ((FARPROC)vicehook(n))
static int g_away;
static DWORD owner(DWORD *p) { if (p) *p = g_away ? 0 : GetCurrentProcessId(); return 0; }
#define GetWindowThreadProcessId(w, p) owner(p)
static HHOOK real_hook(int a, HOOKPROC b, HINSTANCE c, DWORD d) { return SetWindowsHookExW(a, b, GetModuleHandleA(NULL), d); }
#define SetWindowsHookExW(a, b, c, d) (g_away ? real_hook(a, b, c, d) : NULL)   /* in the background it lets everything pass */
#define GetCursorPos(p) ((p)->x = 100, (p)->y = 100, 1)
#define GetClientRect(w, r) ((r)->right = 1920, (r)->bottom = 1080, 1)
#define CallNextHookEx(a, b, c, d) 0
#define GetLastInputInfo(p) ((p)->dwTime = GetTickCount() - 60000, 1)   /* nobody at the desk, whoever runs this */
static void *vicehook(const char *name);
static int g_browser;
#define ShellExecuteW(a, b, url, c, d, e) (g_browser += !wcsncmp(url, L"http://127.0.0.1:", 17), (HINSTANCE)42)   /* no browser comes up here */
#define phone_screen_ready t_ready                            /* the phone in the hand, which this program has not */
#define phone_screen_show t_show
#define phone_screen_count t_count
#define phone_screen_report t_report
#define ingame_clipboard real_clipboard
#include "../src/pc/ingame.c"
#undef ingame_clipboard
static char g_clip[300];
void ingame_clipboard(char *utf8, size_t cap) { snprintf(utf8, cap, "%s", g_clip); }   /* what the test has copied, not the owner of this computer */
static int g_hand, g_shows; static uint32_t g_hand_px[PW * PH], g_hand_n;   /* g_hand: 0 its screen is not to be had, 1 it is, 2 it is put away */
int t_ready(void) { return 1; }
void t_show(const uint32_t *px) { g_shows = px != NULL; if (px) memcpy(g_hand_px, px, sizeof g_hand_px); }
uint32_t t_count(void) { return g_hand_n += g_hand == 1 && g_shows; }
void t_report(char *t, size_t cap) { snprintf(t, cap, "test"); }
static uint32_t hand_sum(void) { uint32_t h = 1; for (int i = 0; i < PW * PH; i++) h = h * 16777619 ^ g_hand_px[i]; return h; }
#define text plugin_text
#define g_host plugin_host
#define g_tick plugin_tick
#define g_hud plugin_hud
#include "../src/pc/plugin.c"

#undef g_tick
#undef g_hud
#undef CHECK
#define CHECK(c) do { if (!(c)) { printf("FAILED line %d: %s\n", __LINE__, #c); fflush(stdout); TerminateProcess(GetCurrentProcess(), 1); } } while (0)
static key_fn g_fn;
static struct xpad g_xpad;
static int g_kind = 1, g_blocks, g_natives, g_drawn;
static float g_box[4];
static uint32_t g_canvases, g_seen[PW * PH], g_want, g_shell, g_shell2, g_seen_body[BW * BH];
static float g_shell_at[4];
static void (*g_tick)(void *, double);
static void (*g_hud)(void *, const struct vise_draw *);
static void t_reg(key_fn f) { g_fn = f; }
static void t_unreg(key_fn f) { CHECK(f == g_fn); g_fn = NULL; }
static void t_block(uint32_t w) { CHECK(w == 3); g_blocks++; }
static int t_pad(struct xpad *p) { *p = g_xpad; return 1; }
static int t_kind(void) { return g_kind; }
static void *vicehook(const char *n) {
    return !strcmp(n, "keyboardHandlerRegister") ? (void *)t_reg : !strcmp(n, "keyboardHandlerUnregister") ? (void *)t_unreg :
           !strcmp(n, "blockGameInput") ? (void *)t_block : !strcmp(n, "getPadState") ? (void *)t_pad : (void *)t_kind;
}
static void t_log(void *c, int l, struct vise_text t) { printf("%.*s\n", (int)t.len, t.data); }
static int t_tick(void *c, void (*f)(void *, double), void *u, struct vise_handle *h) { g_tick = f; h->id = 1; return 0; }
static int t_hud(void *c, void (*f)(void *, const struct vise_draw *), void *u, struct vise_handle *h) { g_hud = f; h->id = 2; return 0; }
static int t_unreg_(void *c, struct vise_handle h) { CHECK(h.id); return 0; }
static int t_has(void *c, struct vise_text t, int *o) { *o = 1; return 0; }
static int t_open(void *c, int *o) { *o = 0; return 0; }
static int t_name(void *c, struct vise_text t, uint64_t *o) { *o = 77; return 0; }
static int t_native(void *c, uint64_t h, struct vise_native *n) { CHECK(h == 77 && n->argc == 3 && n->args[1]); g_natives++; return 0; }
static int t_image(void *c, struct vise_image *o) { static char none[4096]; o->base = (uint64_t)none; return 0; }   /* not the game: no hook goes in */
static int g_live = 11, g_left;                               /* canvases there: 11 are other mods' and two an earlier copy's */
static void t_destroy(void *c, uint32_t id) { CHECK(id); g_live--; g_left += id == 9001 || id == 9002; }
static uint32_t t_create(void *c, uint32_t w, uint32_t h) { if (w > 1024 || h > 1024 || g_live >= 16) return 0; g_live++; g_canvases++;   /* as the loader does */
    if (w == PW) g_want = g_canvases; if (w == BW) { if (g_shell) g_shell2 = g_canvases; else g_shell = g_canvases; } return g_canvases; }
static int t_update(void *c, uint32_t id, const uint8_t *p, size_t n, uint32_t s) { if (id == g_want) { CHECK(n == sizeof g_seen && s == PW * 4); memcpy(g_seen, p, n); } if (id == g_shell || (id == g_shell2 && id)) { CHECK(n == sizeof g_seen_body / 2); memcpy(g_seen_body + (id == g_shell ? 0 : BW * BH / 2), p, n); } return 1; }
static int g_pointer, g_broken;
static int t_draw(void *c, uint32_t id, float x, float y, float w, float h, float r, float g, float b, float a) {
    if (g_broken) return 0;
    if (id == g_want) { g_drawn = 1; g_box[0] = x; g_box[1] = y; g_box[2] = w; g_box[3] = h; } else if (id == g_shell) { g_shell_at[0] = x; g_shell_at[1] = y; g_shell_at[2] = w; g_shell_at[3] = 2 * h; } else if (id == g_shell2) CHECK(x == g_shell_at[0] && fabsf(y - g_shell_at[1] - h) < .01f); else g_pointer++;
    return 1;
}
static void t_rect(void *c, float x, float y, float w, float h, float r, float g, float b, float a, float o) {}
static void t_text(void *c, float x, float y, struct vise_text t, float px, int w, float r, float g, float b, float a, int al) { }
static void t_measure(void *c, struct vise_text t, float px, int wt, float *w, float *h) { *w = *h = px; }
static void t_clip(void *c, float x, float y, float w, float h) {}
static void t_unclip(void *c) {}
static struct vise_draw g_d = { .size = sizeof g_d, .width = 1920, .height = 1080, .rect = t_rect, .text_px = t_text, .measure_px = t_measure, .clip = t_clip,
                                .unclip = t_unclip, .create_canvas = t_create, .update_canvas = t_update, .draw_canvas = t_draw, .destroy_canvas = t_destroy };

static void frames(int ms) { for (ULONGLONG e = GetTickCount64() + ms; GetTickCount64() < e; Sleep(8)) { g_tick(NULL, 0); g_drawn = g_pointer = 0; g_hud(NULL, &g_d); } }
static void key(int vk) { CHECK(g_fn); g_fn(vk, 1, 0, 0, 0, 0, 0); frames(40); g_fn(vk, 1, 0, 0, 0, 1, 1); frames(400); }
static void pad(int buttons) { g_xpad.buttons = buttons; frames(90); g_xpad.buttons = 0; frames(400); }
static int shown(int want) { ULONGLONG a = GetTickCount64(); while (g_drawn != want && GetTickCount64() - a < 4000) frames(10); if (g_drawn == want && want) { frames(200); } printf("  %s after %llu ms\n", want ? "open" : "closed", GetTickCount64() - a); return g_drawn == want; }
static int changed(uint32_t from);
static void mouse(WPARAM what, int x, int y, int data) { MSLLHOOKSTRUCT m = { .pt = { 100 + x, 100 + y }, .mouseData = (DWORD)data << 16 }; CHECK(on_mouse(HC_ACTION, what, (LPARAM)&m) == 1); }
static void shot(const char *name) {
    char p[80];
    snprintf(p, sizeof p, "build/pc/t/menu_%s.ppm", name);
    FILE *f = fopen(p, "wb");
    CHECK(f);
    fprintf(f, "P6 %d %d 255\n", PW, PH);
    for (int i = 0; i < PW * PH; i++) { uint32_t c = g_seen[i], a = c >> 24; for (int k = 0; k < 24; k += 8) fputc((int)((c >> k & 255) * a + 90 * (255 - a)) / 255, f); }
    fclose(f);
}
static void shot_phone(const char *name) {                     /* the body with the menu in it, as the overlay lays them */
    char p[80];
    snprintf(p, sizeof p, "build/pc/t/menu_%s.ppm", name);
    FILE *f = fopen(p, "wb");
    CHECK(f);
    fprintf(f, "P6 %d %d 255\n", BW, BH);
    for (int y = 0; y < BH; y++) for (int x = 0; x < BW; x++) {
        int mx = x - SX, my = y - SY - TOP, in = mx >= 0 && mx < PW && my >= 0 && my < PH;
        uint32_t b = g_seen_body[y * BW + x], m = in ? g_seen[my * PW + mx] : 0, ba = b >> 24, ma = m >> 24;
        for (int k = 0; k < 24; k += 8) { uint32_t c = ((b >> k & 255) * ba + 90 * (255 - ba)) / 255; fputc((int)((m >> k & 255) * ma + c * (255 - ma)) / 255, f); }
    }
    fclose(f);
}
#ifndef CTL
#define CTL 9181
#endif
static int ask(const char *cmd, char *out) {                  /* the player, as the menu asks it */
    struct sockaddr_in a = { .sin_family = AF_INET, .sin_port = htons(CTL), .sin_addr.s_addr = htonl(INADDR_LOOPBACK) };
    SOCKET s = (socket)(AF_INET, SOCK_DGRAM, 0);
    DWORD wait = 1000;
    (setsockopt)(s, SOL_SOCKET, SO_RCVTIMEO, (char *)&wait, sizeof wait);
    (sendto)(s, cmd, (int)strlen(cmd), 0, (struct sockaddr *)&a, sizeof a);
    int n = (recv)(s, out, 4199, 0);
    out[n > 0 ? n : 0] = 0;
    (closesocket)(s);
    return n;
}
static uint32_t sum(void) { uint32_t h = 1; for (int i = 0; i < PW * PH; i++) h = h * 16777619 ^ g_seen[i]; return h; }

static int changed(uint32_t from) { for (int i = 0; i < 40 && sum() == from; i++) frames(50); frames(150); return sum() != from; }

/* A web folder with two files and a Jellyfin server with one song. */
enum { FAKE = 9288 };
static volatile LONG g_polls;                                /* how often Quick Connect was asked about */
static DWORD WINAPI fake(void *arg) {
    SOCKET l = (SOCKET)arg, c;
    static char q[8192], a[2000];
    while ((c = (accept)(l, NULL, NULL)) != INVALID_SOCKET) {
        const char *b = NULL;
        int n = (recv)(c, q, sizeof q - 1, 0);
        if (n > 5 && !memcmp(q, "POST", 4)) { Sleep(150); u_long w = 0; (ioctlsocket)(c, FIONREAD, &w); if (w) n += (recv)(c, q + n, (int)sizeof q - 1 - n, 0); }   /* its body comes behind */
        q[n > 0 ? n : 0] = 0;
        if (strstr(q, "GET /music/ ")) b = "<a href=\"Harbour%20-%20One.mp3\">1</a><a href=\"Harbour%20-%20Two.mp3\">2</a>";
        else if (strstr(q, "/QuickConnect/Initiate")) b = "{\"Code\":\"482913\",\"Secret\":\"abc123\",\"Authenticated\":false}";
        else if (strstr(q, "/QuickConnect/Connect")) b = InterlockedIncrement(&g_polls) > 1 ? "{\"Authenticated\":true}" : "{\"Authenticated\":false}";
        else if (strstr(q, "/AuthenticateWithQuickConnect")) b = "{\"User\":{\"Id\":\"u1\",\"Name\":\"tester\"},\"AccessToken\":\"t1\"}";
        else if (strstr(q, "/AuthenticateByName")) b = strstr(q, "\"tester\"") && strstr(q, "\"geheim\"") ? "{\"User\":{\"Id\":\"u1\",\"Name\":\"tester\"},\"AccessToken\":\"t2\"}" : NULL;
        else if (strstr(q, "/Users/u1/Items")) b = strstr(q, "StartIndex=0") ? "{\"Items\":[{\"Id\":\"a1\",\"Name\":\"Night Bus\",\"AlbumArtist\":\"Mira Sol\",\"RunTimeTicks\":1800000000}],\"TotalRecordCount\":1}" : "{\"Items\":[],\"TotalRecordCount\":1}";
        n = snprintf(a, sizeof a, "HTTP/1.1 %s\r\nContent-Type: %s\r\nContent-Length: %d\r\nConnection: close\r\n\r\n%s", b ? "200 OK" : "404 Not Found", b && *b == '{' ? "application/json" : "text/html", b ? (int)strlen(b) : 0, b ? b : "");
        (send)(c, a, n, 0);
        (shutdown)(c, 1);
        (closesocket)(c);
    }
    return 0;
}
/* A file of the player's holds this text, within a while. */
static int in_file(const char *name, const char *want, int there) {
    static char t[70000];
    char p[200];
    snprintf(p, sizeof p, "build/pc/t/addhome/%s", name);
    for (int i = 0; i < 200; i++) {
        FILE *f = fopen(p, "rb");
        t[f ? fread(t, 1, sizeof t - 1, f) : 0] = 0;
        if (f) fclose(f);
        if (!strstr(t, want) == !there) return 1;
        frames(100);
    }
    printf("%s: %.300s\n", name, t);
    return 0;
}
static void typed(const char *text) {                         /* the letters come up with what was copied; Enter takes it */
    snprintf(g_clip, sizeof g_clip, "%s", text);
    key(VK_RETURN); for (int i = 0; i < 40 && !g_typing; i++) frames(50); CHECK(g_typing);
}
static void done(void) { key(VK_RETURN); for (int i = 0; i < 40 && g_typing; i++) frames(50); CHECK(!g_typing); g_clip[0] = 0; }
static void keys(const char *s) { while (*s) key(*s++); }
static void down(int n) { while (n--) key(VK_DOWN); }
static void to_menu(int row) { down(3); key(VK_RETURN); down(row); key(VK_RETURN); }   /* from the search's first page */
/* The pages that add content, against the player, the internet and the servers above. */
static void add_pages(int part) {
    struct sockaddr_in a = { .sin_family = AF_INET, .sin_port = htons(FAKE), .sin_addr.s_addr = htonl(INADDR_LOOPBACK) };
    SOCKET l = (socket)(AF_INET, SOCK_STREAM, 0);
    CHECK(!(bind)(l, (struct sockaddr *)&a, sizeof a) && !(listen)(l, 9));
    CloseHandle(CreateThread(NULL, 0, fake, (void *)l, 0, NULL));
    key(VK_HOME); CHECK(shown(1)); frames(300);
    if (part == 1) {
    /* Jellyfin by its address and a code; the search for servers may still run */
    to_menu(3); shot("a_jf"); for (int i = 0; i < 60; i++) frames(100); shot("a_jf2"); key(VK_UP);
    typed("http://127.0.0.1:9288");
    shot("a_jf3"); done(); shot("a_login"); key(VK_RETURN); frames(1500); shot("a_code");
    CHECK(in_file("network.list", "Night Bus", 1) && g_polls == 2); frames(2500); shot("a_sources2");
    /* removed, and the same with a user and a password: shown as dots */
    down(1); key(VK_RETURN); key(VK_RETURN); CHECK(in_file("network.txt", "jellyfin", 0)); frames(1500);
    key(VK_ESCAPE); key(VK_UP); key(VK_UP); key(VK_UP); key(VK_RETURN); frames(4000); key(VK_UP); typed("http://127.0.0.1:9288"); done(); down(1);
    typed(""); keys("TESTER"); done(); typed(""); keys("GEHEIM"); shot("a_dots"); done(); shot("a_login2"); key(VK_RETURN);
    CHECK(in_file("network.txt", ":t2", 1)); frames(1500); shot("a_sources3");
    key(VK_ESCAPE); key(VK_UP);
    /* a web folder */
    key(VK_RETURN); shot("a_web"); typed("http://127.0.0.1:9288/music/"); shot("a_letters"); done(); shot("a_web2"); key(VK_RETURN);
    CHECK(in_file("network.list", "Two.mp3", 1)); frames(2500); shot("a_sources");
    /* removed again: the second press does it */
    down(2); key(VK_RETURN); frames(200); CHECK(in_file("network.txt", "/music", 1)); shot("a_sure"); key(VK_RETURN); CHECK(in_file("network.txt", "/music", 0)); frames(2500); shot("a_gone");
    key(VK_ESCAPE); key(VK_ESCAPE); CHECK(shown(1));
    /* Music has entries now: above them stays the way to add more; to its pages and back, down to the entry, up to the tabs */
    key('Q'); frames(2000); shot("m_list"); uint32_t list = sum(), top; key(VK_UP); CHECK(changed(list)); top = sum(); shot("m_top");
    key(VK_RETURN); CHECK(changed(top)); shot("m_menu"); down(2); key(VK_RETURN); shot("m_smb"); key(VK_ESCAPE); key(VK_ESCAPE); CHECK(shown(1)); frames(300); CHECK(sum() == top);
    key(VK_DOWN); frames(300); CHECK(sum() == list); key(VK_UP); key(VK_UP); frames(300); CHECK(sum() != top && sum() != list); shot("m_tabs"); key(VK_DOWN); frames(300); CHECK(sum() == top);
    /* its views, all but the empty one (no playlists): five steps lead back to the first, and none shows the list of an empty tab */
    { key(VK_DOWN); frames(300); CHECK(sum() == list); uint32_t v[5], was = list; for (int i = 0; i < 5; i++) { key('X'); CHECK(changed(was)); frames(600); was = v[i] = sum(); char n[8]; snprintf(n, sizeof n, "v%d", i); shot(n); }
      CHECK(v[4] == list); for (int i = 0; i < 4; i++) CHECK(v[i] != list); }
    puts("pc_menu add: ok"); TerminateProcess(GetCurrentProcess(), 0); }
    /* SoundCloud: what a shared link carries behind the address goes; twice is once; removed */
    to_menu(0); typed("https://soundcloud.com/ben-klock?ref=clipboard&p=i"); done(); CHECK(in_file("soundcloud.txt", "https://soundcloud.com/ben-klock\n", 1)); frames(800); shot("a_sc");
    typed("https://soundcloud.com/ben-klock"); done(); frames(500); shot("a_there");
    typed("https://example.com/x"); shot("a_noclip"); key('X'); done(); frames(300); shot("a_bad"); CHECK(in_file("soundcloud.txt", "example", 0));
    down(1); key(VK_RETURN); key(VK_RETURN); CHECK(in_file("soundcloud.txt", "ben-klock", 0)); frames(500); key(VK_ESCAPE);
    /* a station: one that does not answer is not taken, one that plays is */
    key(VK_DOWN); key(VK_RETURN); typed(""); key('N'); key('O'); done(); typed("http://127.0.0.1:9288/none.mp3"); done(); down(1); key(VK_RETURN); frames(6000); shot("a_station"); CHECK(in_file("stations.txt", "none.mp3", 0));
    key(VK_UP); key(VK_UP); key(VK_RETURN); for (int i = 0; i < 40; i++) { g_fn(VK_BACK, 1, 0, 0, 0, 0, 0); frames(20); g_fn(VK_BACK, 1, 0, 0, 0, 1, 1); frames(20); } snprintf(g_clip, sizeof g_clip, "http://ice1.somafm.com/groovesalad-128-mp3"); g_fn(VK_CONTROL, 1, 0, 0, 0, 0, 0); key('V'); g_fn(VK_CONTROL, 1, 0, 0, 0, 1, 1); shot("a_url"); done();
    down(1); key(VK_RETURN); CHECK(in_file("stations.txt", "=http://ice1.somafm.com/groovesalad-128-mp3", 1)); frames(800); shot("a_station2"); key(VK_ESCAPE);
    /* DLNA: looked for in the real network */
    key(VK_DOWN); key(VK_RETURN); frames(300); shot("a_dlna"); frames(5000); shot("a_dlna2"); key(VK_ESCAPE);
    /* left while a search runs: closed and opened again, the menu works as ever */
    key(VK_RETURN); key(VK_HOME); CHECK(shown(0)); key(VK_HOME); CHECK(shown(1)); frames(300); key('9'); key(VK_ESCAPE); CHECK(shown(1));
    puts("pc_menu add2: ok");
    TerminateProcess(GetCurrentProcess(), 0);
}

int main(int argc, char **argv) {
    int adding = argc < 2 ? 0 : !strcmp(argv[1], "add") ? 1 : 2;
    static wchar_t home[MAX_PATH];
    static const struct vise_host host = { sizeof host, 1, 10, NULL, t_log, t_tick, t_unreg_, t_has, { 0 }, t_native, NULL, t_name, t_open, t_image, { 0 }, t_hud, t_unreg_ };
    struct vise_info info = { 0 };           /* as the loader hands it over */
    setvbuf(stdout, NULL, _IONBF, 0);
    GetFullPathNameW(adding ? L"build/pc/t/addhome" : L"build/pc/t/menuhome", MAX_PATH, home, NULL);
    if (adding) { static const wchar_t *const f[] = { L"menu.txt", L"stations.txt", L"soundcloud.txt", L"soundcloud.list", L"network.txt", L"network.list" };   /* a new player */
        for (int i = 0; i < 6; i++) { wchar_t p[MAX_PATH]; _snwprintf(p, MAX_PATH, L"%ls\\%ls", home, f[i]); DeleteFileW(p); } }
    _wmkdir(home);
    SetEnvironmentVariableW(L"FREE_RADIO_FM_HOME", home);
    wcscat(home, L"\\pc.ini"); DeleteFileW(home);
    DeleteFileW(L"build/pc/t/menuhome/menu.txt");
    DeleteFileW(L"build/pc/t/menuhome/stations.txt");        /* as a new player finds it: nothing in the list */
    { char left[40]; snprintf(left, sizeof left, "%lu 9001 9002 ", GetCurrentProcessId()); SetEnvironmentVariableA("FREE_RADIO_FM_PICTURES", left); g_live += 2; }
    CHECK(!vise_plugin_init(&host, &info) && info.size == 56 && g_tick && g_hud);
    frames(5000);                                            /* the player and the menu start; the menu looks for the game every 3 s */
    CHECK(!g_drawn && !g_natives && !g_blocks);
    key(VK_DOWN);                                            /* closed: no key but its own */
    CHECK(!g_drawn);
    if (adding) add_pages(adding);
    key(VK_HOME); shown(1);
    printf("drawn %d, natives %d, blocks %d, device %ld, pointer %d\n", g_drawn, g_natives, g_blocks, g_device, g_pointer);
    CHECK(shown(1) && g_natives > 50 && g_blocks && g_device == INGAME_KEYS && !g_pointer);
    printf("menu at %.0f %.0f, %.0f x %.0f\n", g_box[0], g_box[1], g_box[2], g_box[3]);
    CHECK(g_box[0] > 0 && g_box[1] >= 0 && g_box[0] + g_box[2] < 1920 && g_box[1] + g_box[3] <= 1080);
    shot("keys");
    uint32_t a = sum();
    shot("new"); key('E'); CHECK(changed(a)); a = sum(); key('Q'); CHECK(changed(a)); a = sum();                  /* the first tab, the search: its list is never empty */
    key(VK_DOWN); CHECK(changed(a)); key(VK_UP); a = sum(); shot("find");
    key(VK_RETURN); CHECK(changed(a)); CHECK(g_typing); a = sum();   /* the letters: every key writes now, those of the menu too */
    key('Q'); CHECK(changed(a)); a = sum(); key('E'); CHECK(changed(a) && !g_keys); shot("letters");
    uint32_t two = sum(); key(VK_SPACE); CHECK(changed(two)); key(VK_BACK); for (int i = 0; i < 40 && sum() != two; i++) frames(50); CHECK(sum() == two);
    key(VK_RIGHT); CHECK(changed(two)); key(VK_ESCAPE); CHECK(shown(1)); for (int i = 0; i < 40 && g_typing; i++) frames(50); CHECK(!g_typing);
    a = sum(); key(VK_DOWN); CHECK(changed(a)); a = sum();
    key('9'); CHECK(changed(a)); shot("settings"); key(VK_ESCAPE); CHECK(shown(1)); a = sum();
    /* the keys: another one for the source, one that is taken, one that is none, and the first choice again */
    key('9'); key(VK_UP); CHECK(changed(a)); key(VK_RETURN); frames(200); shot("keypage");
    key(VK_DOWN); key(VK_DOWN); key(VK_DOWN); key(VK_RETURN); shot("keywait"); key(VK_F6); CHECK(g_bind[KEY_SOURCE] == VK_F6 && !strcmp(ingame_key(KEY_SOURCE), "F6"));
    key(VK_RETURN); key(VK_HOME); CHECK(shown(1) && g_bind[KEY_SOURCE] == VK_F6 && g_bind[KEY_MENU] == VK_HOME); shot("keytaken");
    key(VK_RETURN); key(VK_LWIN); CHECK(g_bind[KEY_SOURCE] == VK_F6);
    key(VK_RETURN); key(VK_ESCAPE); CHECK(shown(1) && g_bind[KEY_SOURCE] == VK_F6 && !g_capture);
    key(VK_ESCAPE); key(VK_ESCAPE); CHECK(shown(1)); frames(300); a = sum(); key('9'); CHECK(sum() == a); key(VK_F6); CHECK(changed(a));   /* it opens the settings now */
    { wchar_t ini[MAX_PATH]; lstrcpynW(ini, g_ini, MAX_PATH); ingame_config(ini); } CHECK(g_bind[KEY_SOURCE] == VK_F6);       /* kept */
    key(VK_UP); key(VK_RETURN); key(VK_UP); key(VK_RETURN); CHECK(g_bind[KEY_SOURCE] == '9'); key(VK_ESCAPE);
    /* the look of a phone, switched on; its body is drawn and the menu stands in it */
    CHECK(!g_shell); key(VK_UP); key(VK_RIGHT); frames(800); CHECK(g_shell && g_drawn && g_look); shot_phone("phone");
    CHECK(g_box[0] > g_shell_at[0] && g_box[1] > g_shell_at[1] && g_box[0] + g_box[2] < g_shell_at[0] + g_shell_at[2] && g_box[1] + g_box[3] < g_shell_at[1] + g_shell_at[3]);
    CHECK(g_shell_at[0] >= 0 && g_shell_at[1] >= 0 && g_shell_at[1] + g_shell_at[3] <= 1080);
    key(VK_LEFT); frames(300); CHECK(!g_look);
    key(VK_ESCAPE); CHECK(shown(1)); a = sum();
    key('P'); CHECK(shown(0) && g_browser == 1); key(VK_HOME); CHECK(shown(1)); frames(300);   /* the web page, from anywhere */
    key('9'); key('P'); CHECK(shown(0) && g_browser == 2); key(VK_HOME); CHECK(shown(1)); frames(300); a = sum();
    /* Music, with none yet: what can be added is listed right there; the web folder opened, and back on the tab */
    key('Q'); shot("music"); a = sum(); key(VK_DOWN); CHECK(changed(a)); a = sum(); key(VK_RETURN); shot("music2"); CHECK(g_browser == 2);
    key(VK_ESCAPE); CHECK(shown(1)); CHECK(sum() == a); shot("music3");   /* the same row is marked */ key(VK_ESCAPE); CHECK(shown(0)); key(VK_HOME); CHECK(shown(1)); frames(300); a = sum();
    /* the same page from the settings, and from there to Windows' browser: the menu is closed then */
    key('9'); key(VK_UP); key(VK_UP); key(VK_UP); a = sum(); key(VK_RETURN); CHECK(changed(a) && g_browser == 2); shot("qr"); key(VK_RETURN); CHECK(shown(0) && g_browser == 3); key(VK_HOME); CHECK(shown(1)); frames(500); a = sum(); shot("find2");
    /* the mouse: from the middle of the menu up to the tabs, a click on the second one; then an entry */
    mouse(WM_MOUSEMOVE, 1, 0, 0); frames(100); CHECK(g_pointer);
    mouse(WM_MOUSEMOVE, (int)(-g_at[0] * g_box[2] / PW) + 60, 0, 0); frames(100);
    printf("pointer on the picture at %ld %ld\n", g_at[0], g_at[1]);
    CHECK(g_at[0] > 60 && g_at[0] < 100 && g_at[1] > 480 && g_at[1] < 540);
    a = sum();
    for (int y = 0; y < 80 && sum() == a; y++) { mouse(WM_MOUSEMOVE, 0, -8, 0); frames(40); }   /* over the entries: one is marked */
    CHECK(changed(a));
    /* the bar of what plays: a click in its middle goes on from there (needs the internet) */
    static char ans[4200];
    int at = 0, len = 0;
    ask("sfind https://soundcloud.com/ben-klock", ans);
    for (int i = 0; i < 40 && (ask("xlist found 0", ans), atoi(ans) < 1); i++) frames(300);
    ask("xplay found 0", ans);
    for (int i = 0; i < 40 && len < 60; i++) { frames(300); ask("time", ans); sscanf(ans, "%d %d", &at, &len); }
    CHECK(len > 60); frames(2500);
    mouse(WM_MOUSEMOVE, (int)((331 - g_at[0]) * g_box[2] / PW), (int)((158 - g_at[1]) * g_box[3] / PH), 0); frames(400); shot("bar");
    mouse(WM_LBUTTONDOWN, 0, 0, 0); mouse(WM_LBUTTONUP, 0, 0, 0); frames(2500);
    ask("time", ans); sscanf(ans, "%d", &at); printf("clicked in the bar: %d of %d s\n", at, len);
    CHECK(at > len * 3 / 10 && at < len * 7 / 10); shot("seek");
    /* a search: what it finds fills the list at once, circle goes back to the first page, cross in again */
    key('E'); key('Q'); key(VK_RETURN); for (int i = 0; i < 20 && !g_typing; i++) frames(50); CHECK(g_typing); key('B'); key('E'); key('N'); key(VK_RETURN);
    for (int i = 0; i < 40 && (ask("xlist found 0", ans), atoi(ans) < 6); i++) frames(300);
    frames(1500); printf("found: %.60s\n", ans); shot("results"); CHECK(atoi(ans) > 5); key(VK_RETURN);
    for (int i = 0; i < 40 && (ask("xlist found 0", ans), sscanf(ans, "%*d %d", &at), at != 0); i++) frames(300);
    CHECK(!at); for (int i = 0; i < 40 && (len < 1 || len > 8000); i++) { frames(300); ask("time", ans); sscanf(ans, "%*d %d", &len); }   /* the menu is slow while the player opens a track */
    CHECK(len > 0 && len < 8000); frames(2500); a = sum(); key(VK_ESCAPE); CHECK(shown(1) && changed(a)); shot("find3");
    a = sum(); key(VK_RETURN); CHECK(changed(a) && !g_typing); key(VK_ESCAPE); CHECK(shown(1)); key('E'); key('Q');
    /* a key pressed is seen soon, though the menu asks the player ten things for it */
    { uint32_t q = sum(); ULONGLONG t = GetTickCount64(); g_fn('9', 1, 0, 0, 0, 0, 0); while (sum() == q && GetTickCount64() - t < 3000) frames(5); t = GetTickCount64() - t; g_fn('9', 1, 0, 0, 0, 1, 1); printf("a key is seen after %llu ms\n", t); CHECK(t < 350); frames(400); key(VK_ESCAPE); CHECK(shown(1)); }
    /* the phone in the other style, with what plays: its body takes the menu's colours */
    { unsigned v = g_body_version; key('9'); key(VK_UP); key(VK_UP); key(VK_RIGHT); key(VK_UP); key(VK_UP); key(VK_RIGHT); key(VK_ESCAPE); frames(600);
      CHECK(g_look && g_body_version > v); v = g_body_version; key(VK_DOWN); key(VK_DOWN); CHECK(g_body_version == v); key('E'); frames(1500); key(VK_HOME); CHECK(shown(0)); ULONGLONG t = GetTickCount64(); key(VK_HOME); CHECK(shown(1)); printf("the phone is up after %llu ms\n", GetTickCount64() - t);
      shot_phone("phone2"); key('9'); key(VK_UP); key(VK_UP); key(VK_LEFT); key(VK_UP); key(VK_UP); key(VK_LEFT); key(VK_ESCAPE); CHECK(!g_look); shot("list"); }
    mouse(WM_MOUSEMOVE, 0, (int)((400 - g_at[1]) * g_box[3] / PH), 0); frames(400);
    a = sum(); mouse(WM_MOUSEWHEEL, 0, 0, -120); frames(200); CHECK(changed(a)); shot("mouse");
    mouse(WM_RBUTTONDOWN, 0, 0, 0); mouse(WM_RBUTTONUP, 0, 0, 0); frames(300); CHECK(shown(0));      /* right: closed */
    frames(HOLD_MS + 50);                                    /* the press that closed it is not the game's either */
    int n = g_natives, b = g_blocks;
    frames(300); CHECK(g_natives == n && g_blocks == b);     /* and the game has everything back */
    /* the controller, an Xbox one, then a PlayStation's */
    pad(0x100 | 0x200 | 0x8); CHECK(shown(1) && g_device == INGAME_XBOX); shot("xbox");
    pad(0x2000); CHECK(shown(0));
    g_kind = 2; pad(0x100 | 0x200 | 0x8); CHECK(shown(1) && g_device == INGAME_PS); shot("ps");
    /* the touchpad is the game's; both sticks open the web page, one after the other and let go one by one, and the volume stays */
    static char v0[4200], v1[4200];
    LONG web = g_browser;
    pad(0x20); CHECK(shown(1) && g_browser == web); ask("volstep 0", v0);
    g_xpad.buttons = 0x40; frames(120); g_xpad.buttons = 0xC0; frames(120); g_xpad.buttons = 0x80; frames(120); g_xpad.buttons = 0; CHECK(shown(0) && g_browser == web + 1);
    ask("volstep 0", v1); printf("volume %s, then %s\n", v0, v1); CHECK(!strcmp(v0, v1));
    pad(0x100 | 0x200 | 0x8); CHECK(shown(1));
    /* a key held while the window loses the focus is not held for ever */
    g_fn(VK_DOWN, 1, 0, 0, 0, 0, 0); g_away = 1; frames(400); CHECK(!g_keys); g_away = 0;
    /* the overlay fails: nothing to be seen, so the game has its keys; it comes back: the menu too */
    g_broken = 1; frames(1300); n = g_natives; frames(200); CHECK(g_natives == n && g_open);
    g_broken = 0; frames(5200); CHECK(g_drawn && g_natives > n);
    /* the game's scripts stand still (its pause screen) */
    Sleep(1200); CHECK(!holding()); frames(50); CHECK(holding());
    key(VK_HOME); CHECK(shown(0)); frames(2500);
    /* the camera's raw mouse goes while the menu is open and comes back as it was */
    RAWINPUTDEVICE raw = { 1, 2, RIDEV_INPUTSINK, CreateWindowExW(0, L"STATIC", L"", 0, 0, 0, 0, 0, HWND_MESSAGE, NULL, NULL, NULL) }, now = { 0 };
    CHECK(raw.hwndTarget && RegisterRawInputDevices(&raw, 1, sizeof raw) && raw_mouse(&now));
    g_away = 1; key(VK_HOME); CHECK(shown(1)); CHECK(!raw_mouse(&now));
    key(VK_HOME); CHECK(shown(0)); frames(500);
    CHECK(raw_mouse(&now) && now.hwndTarget == raw.hwndTarget && now.dwFlags == raw.dwFlags); g_away = 0;
    key(VK_HOME); CHECK(shown(1));
    /* another key */
    char out[200];
    CHECK(ingame_key_op("key/27", 1, out, sizeof out) < 0 && ingame_key_op("key/34", 0, out, sizeof out) < 0 && ingame_key_op("key/34", 1, out, sizeof out) > 0);
    puts(out);
    CHECK(ingame_key_set(KEY_BACK, VK_OEM_PERIOD) == 2 + KEY_FORWARD && ingame_key_set(KEY_BACK, 'W') == 1 && ingame_key_set(KEY_BACK, 'F') == 1 && ingame_key_set(KEY_BACK, VK_NUMPAD4) == 0);
    CHECK(!strcmp(ingame_key(KEY_BACK), "Num 4") && ingame_key_set(KEY_FORWARD, VK_OEM_COMMA) == 0 && ingame_key_set(KEY_BACK, VK_OEM_PERIOD) == 0);
    { wchar_t ini[MAX_PATH]; lstrcpynW(ini, g_ini, MAX_PATH); ingame_config(ini); CHECK(g_bind[KEY_FORWARD] == VK_OEM_COMMA && g_bind[KEY_BACK] == VK_OEM_PERIOD);   /* changed places: kept */
      WritePrivateProfileStringW(L"menu", L"louder", L"188", ini); ingame_config(ini); for (int i = 0; i < KEY_COUNT; i++) CHECK(g_bind[i] && bind_of((uint32_t)g_bind[i]) == i);
      LONG menu = g_bind[KEY_MENU]; ingame_keys_reset(); CHECK(ingame_key_set(KEY_MENU, (uint32_t)menu) == 0); }
    CHECK( ingame_key_set(KEY_MENU, VK_SUBTRACT) == 2 + KEY_QUIETER);
    key(VK_HOME); CHECK(shown(1)); key(VK_NEXT); CHECK(shown(0)); key(VK_NEXT); CHECK(shown(1));
    /* chosen on the game's phone: on its screen, with the pointer, and closed with it */
    { key(VK_NEXT); CHECK(shown(0)); g_hand = 1; ingame_ask(); for (int i = 0; i < 40 && g_app != 2; i++) frames(100); frames(300); CHECK(g_open && g_app == 2 && g_shows && !g_drawn && holding());
      for (int i = 0; i < PW * PH; i++) CHECK(g_hand_px[i] >> 24 == 255);
      uint32_t h = hand_sum(); key(VK_DOWN); CHECK(hand_sum() != h); h = hand_sum(); mouse(WM_MOUSEMOVE, 9, 40, 0); frames(300); CHECK(hand_sum() != h && !g_drawn && g_at[0] > 256 && g_at[1] > 512);
      mouse(WM_MOUSEMOVE, 5000, 5000, 0); frames(200); CHECK(g_at[0] >= PW - 3 && g_at[0] < PW && g_at[1] >= PH - 3 && g_at[1] < PH);   /* it stays on the phone */
      key(VK_ESCAPE); frames(300); CHECK(!g_open && !g_shows && !ingame_on_phone());
      ingame_ask(); for (int i = 0; i < 40 && g_app != 2; i++) frames(100); CHECK(g_open && g_app == 2); g_hand = 2; for (int i = 0; i < 40 && g_open; i++) frames(100); CHECK(!g_open && !g_shows);
      /* its screen is not to be had: beside it, as ever */
      frames(300); g_hand = 0; ingame_ask(); CHECK(shown(1)); frames(500); printf("beside: app %ld, shows %d, look %ld, open %ld\n", g_app, g_shows, g_look, g_open); CHECK(g_drawn && !ingame_on_phone() && !g_shows && !g_look); key(VK_ESCAPE); CHECK(shown(0)); key(VK_NEXT); CHECK(shown(1)); }
    /* off while open, and on again */
    vise_plugin_shutdown(&host);
    CHECK(!g_fn);
    n = g_natives; frames(700); CHECK(shown(0) && g_natives == n);
    int live = g_live;
    CHECK(!vise_plugin_init(&host, &info)); frames(1000); CHECK(g_live == 11);   /* all of the copy before are given back */
    key(VK_NEXT); CHECK(shown(1)); printf("canvases: %d before, %d now, %d left by an earlier copy\n", live, g_live, g_left); CHECK(g_left == 2 && g_live <= 16);
    puts("pc_menu: ok");
    TerminateProcess(GetCurrentProcess(), 0);
}

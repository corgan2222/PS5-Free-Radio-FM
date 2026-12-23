// The menu in the game: its picture on the loader's overlay, and keyboard, controller and mouse for it, kept from the
// game while it is open. How each of these is done was found with Vice Lights in the running game (its vicehook.rs,
// hold.rs and mouse.rs):
//   - keys and controller come from ViceHook's events, where ViceHook is there. Windows itself is asked only without it:
//     while a key is kept from the game, GetAsyncKeyState reads it as up;
//   - ViceHook's block does not stop a controller the runner reads itself, so the game's actions are switched off too;
//   - ViceHook's mouse is wrong when Windows is scaled, so the mouse has a hook of its own, and the camera, which
//     turns by raw input, loses that while the menu is open.
#include <pthread.h>
#include <math.h>
#include <shellapi.h>
#include "../player/radio_version.h"
#include "../vip/game_hook.h"
#include "game.h"
#include "ingame.h"
#include "phone_screen.h"
#include "vise.h"
#include "../player/web.h"

#define PW 512                          /* the menu's picture */
#define PH 1024
#define HOLD_MS 250                     /* after closing: the press that closed it is not the game's */
#define SILENT_MS 4000                  /* the menu's thread hangs: the game gets its keys back */
enum { L3 = 0x2, R3 = 0x4, OPTIONS = 0x8, UP = 0x10, RIGHT = 0x20, DOWN = 0x40, LEFT = 0x80, L2 = 0x100, R2 = 0x200, L1 = 0x400, R1 = 0x800,
       TRIANGLE = 0x1000, CIRCLE = 0x2000, CROSS = 0x4000, SQUARE = 0x8000, TOUCHPAD = 0x100000, OPENER = L1 | R1 | RIGHT };

static struct vise_host g_host;
static volatile LONG g_ready, g_open, g_device = INGAME_KEYS, g_other;
static volatile LONG g_keys, g_pad, g_tap;                   /* held on the keyboard, on the controller; went down since the last look */
static volatile LONG64 g_alive, g_closed, g_key_at, g_drawn_at, g_ticked;   /* g_drawn_at: the menu was seen on the screen, or opened */
/* The keys the player may change, in the order of KEY_MENU ... KEY_LOUDER; what each is in the menu and in the radio wheel. */
static const uint8_t KEY_FIRST[KEY_COUNT] = { VK_HOME, VK_OEM_COMMA, VK_OEM_PERIOD, '9', VK_OEM_MINUS, VK_OEM_PLUS };
static volatile LONG g_bind[KEY_COUNT] = { VK_HOME, VK_OEM_COMMA, VK_OEM_PERIOD, '9', VK_OEM_MINUS, VK_OEM_PLUS };
static const uint32_t KEY_IS[KEY_COUNT] = { OPENER, L2, R2, OPTIONS, L3, R3 };
static const uint8_t KEY_WHEEL[KEY_COUNT] = { 0, PAD_PREV, PAD_NEXT, PAD_FOLDER, PAD_VOL_DOWN, PAD_VOL_UP };
static volatile LONG g_capture, g_captured;                  /* the next key is a new choice; that key */
static volatile LONG g_look, g_playing;                      /* drawn as a phone; music plays */
static volatile LONG g_app;                                  /* opened from the game's phone: 1 its screen is tried, 2 it is there, 0 not */
static volatile LONG g_held, g_wheel_key;                    /* buttons down since the player's last look; the key pressed in the radio wheel */
static volatile LONG64 g_wheel_at;                           /* the radio wheel was seen open */
static volatile LONG g_ask, g_asked;                         /* the app on the game's phone was chosen; the last look at the buttons told so */
static wchar_t g_ini[MAX_PATH + 60];

/* What went well or not, for the log: written by the mouse's thread, never on the game's. */
enum { N_HOOKED = 1, N_NATIVE = 2, N_NO_NATIVE = 4, N_NO_CANVAS = 8, N_CANVAS = 16, N_DEAF = 32, N_NO_BODY = 64, N_ON_PHONE = 128, N_NOT_ON_PHONE = 256 };
static volatile LONG g_news;
static void news(LONG what) { static volatile LONG told; if (!(InterlockedOr(&told, what) & what)) InterlockedOr(&g_news, what); }
static void write_news(void) {
    static const char *const t[] = { "ViceHook found: keys and controller come from it", "the game's actions can be switched off",
                                     "the game's actions cannot be switched off (no natives yet)", "the overlay takes no picture", "first picture on the overlay",
                                     "open but not on the screen: the game keeps its keys",
                                     "the overlay does not take the phone around the menu",
                                     "on the screen of the phone in the hand", "not on the screen of the phone in the hand, so beside it" };
    if (!web_log) return;
    static int wheel;
    if (ingame_wheel() != wheel) web_log("menu: the radio wheel is %s", (wheel = !wheel) ? "open" : "closed");
    LONG n = InterlockedExchange(&g_news, 0);
    for (size_t i = 0; i < sizeof t / sizeof *t; i++) if (n >> i & 1) web_log("menu: %s", t[i]);
    if (n & (N_ON_PHONE | N_NOT_ON_PHONE)) { char r[240]; phone_screen_report(r, sizeof r); web_log("phone: %s", r); }
}

static int alive(void) { return g_open && (LONG64)GetTickCount64() - g_alive < SILENT_MS; }
/* The game gives up its input only for a menu that can be seen, and only while its scripts run (not in its pause screen). */
static int holding(void) {
    LONG64 now = (LONG64)GetTickCount64();
    if (now - g_ticked > 1000) return 0;
    if (!g_open) return g_closed && now - g_closed < HOLD_MS;
    if (now - g_drawn_at > 1000) { news(N_DEAF); return 0; }
    return alive();
}
static int in_front(void) {
    DWORD p = 0;
    GetWindowThreadProcessId(GetForegroundWindow(), &p);
    return p == GetCurrentProcessId();
}

// ---------------- keys and controller ----------------
struct xpad { uint16_t buttons; uint8_t lt, rt; int16_t lx, ly, rx, ry; };
static const struct { uint8_t vk; uint32_t bit; } KEYS[] = {
    { VK_UP, UP }, { VK_DOWN, DOWN }, { VK_LEFT, LEFT }, { VK_RIGHT, RIGHT }, { VK_RETURN, CROSS }, { VK_ESCAPE, CIRCLE }, { VK_BACK, CIRCLE },
    { 'F', TRIANGLE }, { 'X', SQUARE }, { 'Q', L1 }, { 'E', R1 }, { 'P', TOUCHPAD } };
static const struct { uint16_t x; uint32_t bit; } PAD[] = {
    { 0x1, UP }, { 0x2, DOWN }, { 0x4, LEFT }, { 0x8, RIGHT }, { 0x10, OPTIONS }, { 0x40, L3 }, { 0x80, R3 }, { 0x100, L1 },
    { 0x200, R1 }, { 0x1000, CROSS }, { 0x2000, CIRCLE }, { 0x4000, SQUARE }, { 0x8000, TRIANGLE } };
/* The controller's buttons as keys, from VK_GAMEPAD_A (0xC3) on. */
static const uint32_t PAD_KEY[16] = { CROSS, CIRCLE, SQUARE, TRIANGLE, R1, L1, L2, R2, UP, DOWN, LEFT, RIGHT, OPTIONS, 0, L3, R3 };

typedef void (*key_fn)(uint32_t key, uint16_t repeats, uint8_t scan, int extended, int alt, int was_down, int is_up);
static struct {
    void (*reg)(key_fn), (*unreg)(key_fn);
    void (*block)(uint32_t what);
    int (*pad)(struct xpad *);
    int (*kind)(void);                  /* 1 Xbox, 2 PlayStation, 3 another one */
} g_vh;
static volatile LONG g_hooked;

static uint32_t fixed_bit(uint32_t vk) {
    for (size_t i = 0; i < sizeof KEYS / sizeof *KEYS; i++) if (KEYS[i].vk == vk) return KEYS[i].bit;
    return 0;
}
/* Which of the changeable keys it is, or -1. The number pad's minus and plus belong to the other two while those are the first choice. */
static int bind_of(uint32_t vk) {
    for (int i = 0; i < KEY_COUNT; i++) if ((uint32_t)g_bind[i] == vk) return i;
    if (vk == VK_SUBTRACT && g_bind[KEY_QUIETER] == VK_OEM_MINUS) return KEY_QUIETER;
    if (vk == VK_ADD && g_bind[KEY_LOUDER] == VK_OEM_PLUS) return KEY_LOUDER;
    return -1;
}
static uint32_t key_bit(uint32_t vk) { int i = bind_of(vk); return i > 0 ? KEY_IS[i] : i ? fixed_bit(vk) : 0; }
static uint32_t pad_bits(const struct xpad *p) {
    uint32_t b = (p->lt > 100 ? L2 : 0) | (p->rt > 100 ? R2 : 0);
    for (size_t i = 0; i < sizeof PAD / sizeof *PAD; i++) if (p->buttons & PAD[i].x) b |= PAD[i].bit;
    return b;
}
/* Milliseconds since the last key or mouse event; Windows counts no controller there. */
static DWORD desk_idle(void) {
    LASTINPUTINFO i = { sizeof i, 0 };
    return GetLastInputInfo(&i) ? GetTickCount() - i.dwTime : MAXDWORD;
}
/* The controller now. Some mods report the keyboard and mouse as a controller as well: what goes down together with a key is
   the key, not a button, until it is up again. */
static void pad_now(uint32_t bits, int kind) {
    static uint32_t raw, muted;                               /* the script thread's, or without ViceHook the menu's */
    if (bits && !in_front()) bits = 0;                        /* it plays another program */
    /* Both sticks pressed are the web page's button: the game opens its map with the touchpad. Until both are up neither counts alone. */
    static int both;
    if ((bits & (L3 | R3)) == (L3 | R3)) both = 1; else if (!(bits & (L3 | R3))) both = 0;
    if (both) bits = (bits & ~(uint32_t)(L3 | R3)) | ((bits & (L3 | R3)) == (L3 | R3) ? TOUCHPAD : 0);
    uint32_t fresh = bits & ~raw;
    /* outside the menu: such a mod also presses buttons by itself, a while after the key, and tells the game it is one */
    if (fresh && ((LONG64)GetTickCount64() - g_key_at < 150 || (!g_open && desk_idle() < 5000))) muted |= fresh;
    raw = bits;
    muted &= bits;
    bits &= ~muted;
    fresh &= bits;
    InterlockedExchange(&g_pad, (LONG)bits);
    InterlockedOr(&g_held, (LONG)bits);
    if (!fresh) return;
    InterlockedExchange(&g_device, kind == 2 ? INGAME_PS : INGAME_XBOX);
    if (g_open) InterlockedOr(&g_tap, (LONG)fresh);
}
/* The typed signs from the thread that has the keys to the menu's: one writes, one reads. */
static volatile LONG g_typing, g_in, g_out;
static wchar_t g_text[64];
static void put_sign(wchar_t c) { if (g_in - g_out < 64) { g_text[g_in & 63] = c; InterlockedIncrement(&g_in); } }
static uint8_t g_down[256];                                   /* the keys held, for text; Windows' own table is another thread's */
/* 1 when the key typed, or was one that only helps typing. */
static int type_key(uint32_t vk, uint32_t scan, int up) {
    uint8_t *held = g_down;
    wchar_t w[8];
    vk &= 255;
    held[vk] = up ? 0 : 0x80;
    if (!g_typing || (vk >= VK_LEFT && vk <= VK_DOWN)) return 0;
    if (up || vk == VK_SHIFT || vk == VK_CONTROL || vk == VK_MENU || (vk >= VK_LSHIFT && vk <= VK_RMENU) || vk == VK_CAPITAL) return 1;
    if (vk == VK_RETURN || vk == VK_ESCAPE || vk == VK_BACK) { put_sign(vk == VK_RETURN ? '\r' : vk == VK_ESCAPE ? 27 : '\b'); return 1; }
    int ctrl = held[VK_CONTROL] | held[VK_LCONTROL] | held[VK_RCONTROL], alt = held[VK_MENU] | held[VK_LMENU] | held[VK_RMENU];
    if (ctrl && !alt) { if (vk == 'V') put_sign(22); return vk != (uint32_t)g_bind[KEY_MENU]; }
    uint8_t st[256] = { 0 };
    st[VK_SHIFT] = held[VK_SHIFT] | held[VK_LSHIFT] | held[VK_RSHIFT];
    st[VK_CAPITAL] = (uint8_t)(GetKeyState(VK_CAPITAL) & 1);
    if (alt) st[VK_CONTROL] = st[VK_MENU] = 0x80;             /* AltGr */
    HKL lay = GetKeyboardLayout(GetWindowThreadProcessId(GetForegroundWindow(), NULL));
    int n = ToUnicodeEx(vk, scan ? scan : MapVirtualKeyExW(vk, MAPVK_VK_TO_VSC, lay), st, w, 8, 4, lay), some = 0;   /* 4: no dead key is left behind */
    for (int i = 0; i < n; i++) if (w[i] >= 32) { put_sign(w[i]); some = 1; }
    return some || vk != (uint32_t)g_bind[KEY_MENU];
}
void ingame_typing(int on) {
    if (on && !g_typing) InterlockedExchange(&g_out, g_in);
    if (InterlockedExchange(&g_typing, on) != on) InterlockedExchange(&g_keys, 0);
}
int ingame_typed(char utf8[8]) {
    wchar_t w[2];
    if (g_out == g_in) return 0;
    w[0] = g_text[g_out & 63];
    InterlockedIncrement(&g_out);
    if (w[0] < 32) return w[0];
    int n = 1;
    if (IS_HIGH_SURROGATE(w[0]) && g_out != g_in) { w[1] = g_text[g_out & 63]; InterlockedIncrement(&g_out); n = 2; }
    n = WideCharToMultiByte(CP_UTF8, 0, w, n, utf8, 7, NULL, NULL);
    utf8[n > 0 ? n : 0] = 0;
    return 1;
}
void ingame_clipboard(char *utf8, size_t cap) {
    utf8[0] = 0;
    if (!OpenClipboard(NULL)) return;
    HANDLE h = GetClipboardData(CF_UNICODETEXT);
    const wchar_t *t = h ? GlobalLock(h) : NULL;
    if (t) {
        size_t most = GlobalSize(h) / 2, n = 0, o = 0;
        while (n < most && t[n] && (t[n] == '\r' || t[n] == '\n' || t[n] == ' ')) n++;
        for (; n < most && t[n] && t[n] != '\r' && t[n] != '\n'; n++) {
            char u[8];
            wchar_t c = t[n] < 32 ? ' ' : t[n];
            int two = IS_HIGH_SURROGATE(c) && n + 1 < most, k = WideCharToMultiByte(CP_UTF8, 0, two ? t + n : &c, 1 + two, u, 8, NULL, NULL);
            n += (size_t)two;
            if (k <= 0 || o + (size_t)k >= cap) break;
            memcpy(utf8 + o, u, (size_t)k);
            o += (size_t)k;
        }
        utf8[o] = 0;
        GlobalUnlock(h);
    }
    CloseClipboard();
}

/* The key goes to the settings, as somebody's new one; 27 leaves them. */
static int capture_key(uint32_t vk) {
    if (!InterlockedExchange(&g_capture, 0)) return 0;
    InterlockedExchange(&g_captured, (LONG)vk);
    return 1;
}
void ingame_capture(int on) { if (on) InterlockedExchange(&g_captured, 0); InterlockedExchange(&g_capture, on); }
uint32_t ingame_captured(void) { return (uint32_t)InterlockedExchange(&g_captured, 0); }

static void key_down(uint32_t vk) {
    int which = bind_of(vk);
    uint32_t bit = which == KEY_MENU ? OPENER : key_bit(vk);  /* the menu's key stands for the three buttons */
    if (which != KEY_MENU && !g_open) {
        if (which >= 0 && ingame_wheel()) {
            InterlockedExchange(&g_wheel_key, KEY_WHEEL[which]);
            InterlockedExchange(&g_device, INGAME_KEYS);
        }
        return;
    }
    if (!bit) return;
    InterlockedExchange(&g_device, INGAME_KEYS);
    InterlockedOr(&g_tap, (LONG)bit);
    if (bit != OPENER) InterlockedOr(&g_keys, (LONG)bit);
}

/* On the game's script thread: never waits. */
static void on_key(uint32_t key, uint16_t repeats, uint8_t scan, int extended, int alt, int was_down, int is_up) {
    (void)repeats; (void)scan; (void)extended; (void)alt;
    if (key >= 0xC3 && key < 0xD3) {
        struct xpad p = { 0 };
        static uint32_t held;                                 /* without the controller's own state: from its keys */
        uint32_t bit = PAD_KEY[key - 0xC3];
        held = is_up ? held & ~bit : held | bit;
        pad_now(g_vh.pad && g_vh.pad(&p) ? pad_bits(&p) : held, g_vh.kind ? g_vh.kind() : 1);
        return;
    }
    if (key >= 0xC3 && key <= 0xDA) return;                   /* its sticks */
    InterlockedExchange64(&g_key_at, (LONG64)GetTickCount64());
    if (type_key(key, scan, is_up)) return;
    if (!is_up && !was_down && capture_key(key)) return;
    if (is_up) InterlockedAnd(&g_keys, ~(LONG)key_bit(key));
    else if (!was_down) key_down(key);
}

static void find_vicehook(void) {
    HMODULE m = GetModuleHandleW(L"ViceHook.dll");
    if (g_hooked || !m) return;
    g_vh.reg = (void *)GetProcAddress(m, "keyboardHandlerRegister");
    g_vh.unreg = (void *)GetProcAddress(m, "keyboardHandlerUnregister");
    g_vh.block = (void *)GetProcAddress(m, "blockGameInput");
    g_vh.pad = (void *)GetProcAddress(m, "getPadState");
    g_vh.kind = (void *)GetProcAddress(m, "getPadKind");
    if (!g_vh.reg || !g_vh.unreg) return;
    InterlockedExchange(&g_hooked, 1);
    g_vh.reg(on_key);
    news(N_HOOKED);
}

/* Without ViceHook, on the menu's thread: Windows' own keys and controller. */
static void ask_windows(void) {
    static DWORD (WINAPI *state)(DWORD, void *);
    static uint8_t typed[256];                                /* keys that wrote: no buttons until they are let go */
    static int looked;
    struct { DWORD packet; struct xpad pad; } x;
    if (!looked++) {
        HMODULE m = LoadLibraryW(L"xinput1_4.dll");
        state = m ? (void *)GetProcAddress(m, "XInputGetState") : NULL;
    }
    int front = in_front();
    for (uint32_t vk = 8; vk < 255; vk++) {
        static uint8_t was[256];
        int down = front && GetAsyncKeyState((int)vk) < 0, ours = bind_of(vk) >= 0 || fixed_bit(vk);
        if (down && ours) InterlockedExchange64(&g_key_at, (LONG64)GetTickCount64());
        if (down == was[vk]) continue;
        was[vk] = (uint8_t)down;
        typed[vk] = (uint8_t)((type_key(vk, 0, !down) || (down && capture_key(vk))) && down);
        if (ours && down && !typed[vk]) key_down(vk);
        if (ours && !down) InterlockedAnd(&g_keys, ~(LONG)key_bit(vk));
    }
    uint32_t bits = 0;
    static ULONGLONG again;                                   /* an empty slot takes Windows long to look at */
    if (front && state && GetTickCount64() >= again) {
        if (!state(0, &x)) bits = pad_bits(&x.pad);
        else again = GetTickCount64() + 2000;
    }
    pad_now(bits, 1);
}

uint32_t ingame_buttons(void) {
    int foot = 0;
    if (!g_hooked) ask_windows();
    if (!in_front()) { InterlockedExchange(&g_keys, 0); memset(g_down, 0, sizeof g_down); }   /* the release went to another window */
    InterlockedExchange(&g_asked, InterlockedExchange(&g_ask, 0) && !g_open);
    if (g_asked) { InterlockedExchange(&g_app, phone_screen_ready() >= 0); return OPENER | (uint32_t)g_pad; }   /* what is held chose the app: no new press */
    uint32_t tap = (uint32_t)InterlockedExchange(&g_tap, 0), pad = (uint32_t)g_pad;
    if ((tap & OPENER) == OPENER) { if (!g_open) InterlockedExchange(&g_app, 0); return OPENER; }   /* the key: not on the phone */
    if (pad & (L2 | R2) || tap & (L2 | R2)) {                 /* gas and brake, in a vehicle; the keyboard's comma and point seek there too */
        game_heard(&foot);
        if (!foot) { pad &= ~(uint32_t)(L2 | R2); if (g_device != INGAME_KEYS) tap &= ~(uint32_t)(L2 | R2); }
    }
    return pad | tap | (g_open ? (uint32_t)g_keys : 0);
}
int ingame_device(void) { return g_device; }

// ---------------- the radio wheel ----------------
int ingame_wheel(void) { return !g_open && g_wheel_at && (LONG64)GetTickCount64() - g_wheel_at < 300; }
uint32_t ingame_held(void) {
    static const struct { uint32_t is, ps3; } M[] = { { L2, 1 }, { R2, 2 }, { L3, 0x200 }, { R3, 0x400 }, { SQUARE, 0x80 }, { CIRCLE, 0x20 },
                                                      { RIGHT, 0x2000 }, { DOWN, 0x4000 }, { LEFT, 0x8000 } };
    static ULONGLONG asked;
    ULONGLONG now = GetTickCount64();
    uint32_t taps = (uint32_t)InterlockedExchange(&g_held, 0), b = (uint32_t)g_pad, h = 0;
    if (now - asked < 200) b |= taps;                         /* after a longer rest they are old, and were not held together */
    asked = now;
    for (size_t i = 0; !g_open && i < sizeof M / sizeof *M; i++) if (b & M[i].is) h |= M[i].ps3;
    return h;
}
int ingame_wheel_key(void) { return (int)InterlockedExchange(&g_wheel_key, 0); }
int ingame_other_menu(void) { return g_other && !g_ask && !g_asked && !g_open; }    /* the phone may count as a menu: its app opens ours all the same */
void ingame_ask(void) { InterlockedExchange(&g_ask, 1); }

/* A bar with the time and the length. The wheel's own text ends above 3/4 of the screen (4K pictures of it): below that. */
void player_progress(int *at, int *length);
static void clock_of(char *t, size_t cap, int s, int hours) {
    if (hours) snprintf(t, cap, "%d:%02d:%02d", s / 3600, s / 60 % 60, s % 60); else snprintf(t, cap, "%d:%02d", s / 60, s % 60);
}
static struct vise_text text(const char *t);
void ingame_wheel_draw(const struct vise_draw *d) {
    int at = 0, len = 0;
    char a[24], b[24];
    if (d->size < sizeof *d || !g_ready || !ingame_wheel()) return;
    player_progress(&at, &len);
    if (len <= 0) return;                                    /* a station has no end */
    at = at < 0 ? 0 : at > len ? len : at;
    clock_of(a, sizeof a, at, len >= 3600);
    clock_of(b, sizeof b, len, len >= 3600);
    float s = d->height / 2160, w = 700 * s, x = (d->width - w) / 2, y = d->height * 0.79f, room = 210 * s;
    d->rect(d->ctx, x - room, y - 34 * s, w + 2 * room, 68 * s, 0, 0, 0, 0.5f, 34 * s);
    d->rect(d->ctx, x, y - 6 * s, w, 12 * s, 1, 1, 1, 0.3f, 6 * s);
    if ((w * (float)at) / (float)len >= 12 * s) d->rect(d->ctx, x, y - 6 * s, w * (float)at / (float)len, 12 * s, 1, 1, 1, 1, 6 * s);
    d->text_px(d->ctx, x - room + 34 * s, y - 20 * s, text(a), 36 * s, 1, 1, 1, 1, 1, 0);
    d->text_px(d->ctx, x + w + 34 * s, y - 20 * s, text(b), 36 * s, 1, 1, 1, 1, 0.8f, 0);
}

// ---------------- the game keeps still ----------------
/* The actions of the game's buttons, by the names the game has for them. Walking and driving with the controller stay: a
   car must not lose its driver because a menu is open. (The keyboard is kept whole, W, A, S and D too.) */
static const char *const ACTIONS[] = {
    "INPUT_LOOK_LR", "INPUT_LOOK_UD", "INPUT_LOOK_LEFT_ONLY", "INPUT_LOOK_RIGHT_ONLY", "INPUT_LOOK_UP_ONLY", "INPUT_LOOK_DOWN_ONLY",
    "INPUT_FRONTEND_PAUSE", "INPUT_FRONTEND_PAUSE_ALTERNATE", "INPUT_FRONTEND_CANCEL",
    "INPUT_PHONE", "INPUT_PHONE_CAMERA", "INPUT_TOGGLE_HOLSTER", "INPUT_OPEN_WHEEL_MENU", "INPUT_OPEN_SATCHEL_MENU", "INPUT_SELECT_WEAPON",
    "INPUT_SELECT_NEXT_WEAPON", "INPUT_SELECT_PREV_WEAPON", "INPUT_WEAPON_WHEEL_NEXT", "INPUT_WEAPON_WHEEL_PREV", "INPUT_WEAPON_SPECIAL",
    "INPUT_WEAPON_SPECIAL_TWO", "INPUT_ATTACK", "INPUT_ATTACK2", "INPUT_AIM", "INPUT_MELEE_ATTACK", "INPUT_MELEE_ATTACK_LIGHT",
    "INPUT_MELEE_ATTACK_HEAVY", "INPUT_MELEE_ATTACK_ALTERNATE", "INPUT_MELEE_BLOCK", "INPUT_JUMP", "INPUT_SPRINT", "INPUT_DUCK", "INPUT_DIVE",
    "INPUT_COVER", "INPUT_RELOAD", "INPUT_ENTER", "INPUT_CONTEXT", "INPUT_CONTEXT_SECONDARY", "INPUT_TALK", "INPUT_DETONATE",
    "INPUT_THROW_GRENADE", "INPUT_INTERACTION_MENU", "INPUT_CHARACTER_WHEEL", "INPUT_SPECIAL_ABILITY", "INPUT_LOOK_BEHIND", "INPUT_HUD_SPECIAL",
    "INPUT_MAP_POI", "INPUT_INTERACT_LOCKON", "INPUT_INTERACT_OPTION1", "INPUT_INTERACT_OPTION2", "INPUT_LOOT", "INPUT_PICKUP",
    "INPUT_QUICK_USE_ITEM", "INPUT_REVEAL_HUD", "INPUT_PLAYER_MENU", "INPUT_EMOTE_ACTION", "INPUT_EMOTE_GREET", "INPUT_WHISTLE",
    "INPUT_CAMERA_SWITCH", "INPUT_SWITCH_SHOULDER", "INPUT_NEXT_CAMERA", "INPUT_PHOTO_MODE", "INPUT_ON_FOOT_RADIO_ON_OFF", "INPUT_ON_FOOT_NEXT_RADIO",
    "INPUT_QUICK_THROW_AIM", "INPUT_ACCURATE_AIM", "INPUT_MELEE_ATTACK_COMBO", "INPUT_MELEE_GRAPPLE", "INPUT_MELEE_COUNTER",
    "INPUT_VEH_AIM", "INPUT_VEH_ATTACK", "INPUT_VEH_ATTACK2", "INPUT_VEH_ROOF", "INPUT_VEH_GRAPPLING_HOOK", "INPUT_VEH_SHUFFLE",
    "INPUT_VEH_DROP_PROJECTILE", "INPUT_VEH_HEADLIGHT", "INPUT_VEH_PASSENGER_AIM", "INPUT_VEH_PASSENGER_ATTACK", "INPUT_VEH_LOOK_BEHIND",
    "INPUT_VEH_EXIT", "INPUT_VEH_HORN", "INPUT_VEH_RADIO_WHEEL", "INPUT_VEH_NEXT_RADIO", "INPUT_VEH_PREV_RADIO", "INPUT_VEH_CIN_CAM",
    "INPUT_GAME_MENU_ACCEPT", "INPUT_GAME_MENU_CANCEL", "INPUT_GAME_MENU_UP", "INPUT_GAME_MENU_DOWN", "INPUT_GAME_MENU_LEFT", "INPUT_GAME_MENU_RIGHT",   /* the phone */
    "INPUT_GAME_MENU_LEFT_AXIS_X", "INPUT_GAME_MENU_LEFT_AXIS_Y", "INPUT_GAME_MENU_STICK_UP", "INPUT_GAME_MENU_STICK_DOWN", "INPUT_GAME_MENU_STICK_LEFT",
    "INPUT_GAME_MENU_STICK_RIGHT", "INPUT_GAME_MENU_OPTION", "INPUT_GAME_MENU_EXTRA_OPTION", "INPUT_GAME_MENU_SELECT", "INPUT_GAME_MENU_TAB_LEFT",
    "INPUT_GAME_MENU_TAB_RIGHT",
    "INPUT_VEH_SELECT_NEXT_WEAPON", "INPUT_VEH_SELECT_PREV_WEAPON", "INPUT_VEH_DUCK", "INPUT_VEH_HANDBRAKE",
    "INPUT_MOVE_LR", "INPUT_MOVE_UD", "INPUT_VEH_MOVE_LR", "INPUT_VEH_ACCELERATE", "INPUT_VEH_BRAKE",   /* the last MOVES: only while a keyboard types that nothing else blocks */
};
#define MOVES 5
static uint32_t joaat(const char *s) {                        /* the game's hash of a name */
    uint32_t h = 0;
    for (; *s; s++) { h += (uint8_t)(*s >= 'A' && *s <= 'Z' ? *s + 32 : *s); h += h << 10; h ^= h >> 6; }
    h += h << 3; h ^= h >> 11;
    return h + (h << 15);
}
static struct vise_text text(const char *t) { return (struct vise_text){ t, strlen(t) }; }

static void hold_game(void) {
    static uint64_t disable;                                  /* PAD::DISABLE_CONTROL_ACTION, for this frame */
    static unsigned n;
    int can = 0;
    if (g_vh.block) g_vh.block(1 | 2);                        /* the keyboard; the controller's cross and A, B */
    if (!disable && n++ % 60 == 0) {
        if (g_host.has(g_host.ctx, text("natives"), &can) || !can || g_host.native_name(g_host.ctx, text("PAD::DISABLE_CONTROL_ACTION"), &disable)) disable = 0;
        news(disable ? N_NATIVE : N_NO_NATIVE);
    }
    for (size_t i = 0; disable && i < sizeof ACTIONS / sizeof *ACTIONS - (g_typing && !g_vh.block ? 0 : MOVES); i++) {
        struct vise_native c = { .size = sizeof c, .argc = 3, .args = { 0, joaat(ACTIONS[i]), 0 } };
        g_host.native(g_host.ctx, disable, &c);
    }
}

/* The wheel's script listens to the radio's stations while the wheel is up, and nothing else was seen to. Not asked for the
   button: the PC opens the wheel through the vehicle menu, by more than one. */
static void look_for_wheel(void) {
    int foot = 0;
    if (!g_open && game_heard(&foot) == 1 && game_wheel_listens()) InterlockedExchange64(&g_wheel_at, (LONG64)GetTickCount64());
}

void ingame_tick(void) {
    static unsigned n;
    int other = 0, hold;
    if (!g_ready) return;
    InterlockedExchange64(&g_ticked, (LONG64)GetTickCount64());
    hold = holding();
    if (n++ % 60 == 0) find_vicehook();
    if (g_hooked && g_vh.pad && (hold || ingame_wheel() || n % 4 == 0)) {       /* closed, it only waits for the three buttons */
        struct xpad p = { 0 };
        if (g_vh.pad(&p)) pad_now(pad_bits(&p), g_vh.kind ? g_vh.kind() : 1);
    }
    if (n % 3 == 0) look_for_wheel();
    if (hold) hold_game();                                    /* our own block counts as an open menu too: not asked then */
    else if (n % 4 == 0 && !g_host.menu_open(g_host.ctx, &other)) InterlockedExchange(&g_other, other);
}

// ---------------- the mouse ----------------
static volatile LONG g_way[2], g_wheel, g_click, g_kept, g_size[2] = { 1, 1 };   /* clicks, kept: 1 left, 2 right */
static volatile LONG g_at[2], g_moved;                       /* the pointer on the menu's picture */
static HANDLE g_wake;
static volatile LONG g_mouse_runs;

static LRESULT CALLBACK on_mouse(int code, WPARAM what, LPARAM data) {
    const MSLLHOOKSTRUCT *m = (const void *)data;
    LONG button = what == WM_LBUTTONDOWN || what == WM_LBUTTONUP ? 1 : what == WM_RBUTTONDOWN || what == WM_RBUTTONUP ? 2 : 0;
    if (code != HC_ACTION) return CallNextHookEx(NULL, code, what, data);
    if (what == WM_LBUTTONUP || what == WM_RBUTTONUP)        /* the release of a press the game never saw */
        return InterlockedAnd(&g_kept, ~button) & button ? 1 : CallNextHookEx(NULL, code, what, data);
    if (!in_front()) return CallNextHookEx(NULL, code, what, data);
    if (what == WM_MOUSEMOVE) {
        POINT c;
        /* Windows calls a hook in the program's own kind of pixels but tells the move in real ones */
        SetThreadDpiAwarenessContext(DPI_AWARENESS_CONTEXT_PER_MONITOR_AWARE_V2);
        if (m->flags & LLMHF_INJECTED || !GetCursorPos(&c)) return CallNextHookEx(NULL, code, what, data);
        InterlockedAdd(&g_way[0], m->pt.x - c.x);            /* the cursor stays where it is: each move tells its way from there */
        InterlockedAdd(&g_way[1], m->pt.y - c.y);
    } else if (what == WM_MOUSEWHEEL) InterlockedAdd(&g_wheel, (short)HIWORD(m->mouseData));
    else if (button) { InterlockedOr(&g_click, button); InterlockedOr(&g_kept, button); }
    else return CallNextHookEx(NULL, code, what, data);
    return 1;
}
/* The mouse as this process asked Windows for its raw data. Returns 1 when it did. */
static int raw_mouse(RAWINPUTDEVICE *out) {
    RAWINPUTDEVICE all[32];
    UINT n = 32, got = GetRegisteredRawInputDevices(all, &n, sizeof *all);
    for (UINT i = 0; got != (UINT)-1 && i < got; i++) if (all[i].usUsagePage == 1 && all[i].usUsage == 2) { *out = all[i]; return 1; }
    return 0;
}
static void *mouse_thread(void *arg) {
    (void)arg;
    SetThreadDpiAwarenessContext(DPI_AWARENESS_CONTEXT_PER_MONITOR_AWARE_V2);
    for (;;) {
        RAWINPUTDEVICE taken = { 0 }, now;
        RECT r;
        MSG msg;
        WaitForSingleObject(g_wake, 100);                    /* and by itself: the game may have had its input back meanwhile */
        write_news();
        if (!g_ready) {                                      /* switched off: the thread ends, unless it is on again right now */
            InterlockedExchange(&g_mouse_runs, 0);
            if (!g_ready || InterlockedExchange(&g_mouse_runs, 1)) return NULL;
        }
        if (!g_open || !holding()) continue;
        if (GetClientRect(GetForegroundWindow(), &r) && r.right > 0 && r.bottom > 0) { g_size[0] = r.right; g_size[1] = r.bottom; }
        HHOOK hook = SetWindowsHookExW(WH_MOUSE_LL, on_mouse, GetModuleHandleW(NULL), 0);
        if (web_log) web_log(hook ? "menu: has the mouse" : "menu: no mouse, Windows refuses its hook (%lu)", GetLastError());
        if (!hook) Sleep(2000);
        while (hook && g_ready && holding()) {               /* Windows calls the hook on this thread, while it waits for messages */
            if (raw_mouse(&now)) {                           /* again and again: the runner may ask anew */
                taken = now;
                now.dwFlags = RIDEV_REMOVE;
                now.hwndTarget = NULL;
                RegisterRawInputDevices(&now, 1, sizeof now);
            }
            MsgWaitForMultipleObjectsEx(0, NULL, 15, QS_ALLINPUT, 0);
            while (PeekMessageW(&msg, NULL, 0, 0, PM_REMOVE)) ;
        }
        if (hook) UnhookWindowsHookEx(hook);
        InterlockedExchange(&g_kept, 0);
        if (taken.usUsagePage && !raw_mouse(&now)) {         /* as it was, unless somebody asked anew */
            int back = RegisterRawInputDevices(&taken, 1, sizeof taken);
            if (web_log) web_log(back ? "menu: the game has the mouse again" : "menu: the game's mouse did not come back (%lu)", GetLastError());
        } else if (hook && web_log) web_log("menu: the game has the mouse again (it had %s raw data)", taken.usUsagePage ? "asked anew for its" : "no");
    }
    return NULL;
}
int ingame_mouse(struct ingame_mouse *m) {
    LONG click = InterlockedExchange(&g_click, 0), wheel = g_wheel / 120;
    InterlockedAdd(&g_wheel, -wheel * 120);
    *m = (struct ingame_mouse){ g_at[0], g_at[1], InterlockedExchange(&g_moved, 0), wheel, click & 1, click >> 1 & 1 };
    if (m->moved || m->wheel || click) InterlockedExchange(&g_device, INGAME_KEYS);
    return m->moved || m->wheel || click;
}

// ---------------- the picture ----------------
static SRWLOCK g_mx = SRWLOCK_INIT;
static struct { uint32_t px[PW * PH]; int w, h, menu, on, phone; unsigned version; } g_pic;
static uint32_t g_body[(PW + 44) * (PH + 120)];              /* the phone around it, below */
static unsigned g_body_version;
static volatile LONG64 g_opened;
/* Which canvases are ours stands in the process' environment: there the next copy of the plugin finds them, however this one ended. */
#define PICTURES "FREE_RADIO_FM_PICTURES"
static uint32_t g_pictures[16];
static volatile LONG g_pictures_old = 1;
static void pictures_note(void) {
    char b[17 * 11 + 1];
    int n = snprintf(b, sizeof b, "%lu ", GetCurrentProcessId());   /* a process started from here inherits it: not its own */
    for (int i = 0; i < 16; i++) if (g_pictures[i]) n += snprintf(b + n, sizeof b - (size_t)n, "%u ", g_pictures[i]);
    SetEnvironmentVariableA(PICTURES, b);
}
void pictures_begin(const struct vise_draw *d) {
    char b[17 * 11 + 1], *p = b, *end;
    if (d->size < sizeof *d || !InterlockedExchange(&g_pictures_old, 0)) return;
    DWORD n = GetEnvironmentVariableA(PICTURES, b, sizeof b);
    if (n && n < sizeof b && strtoul(p, &p, 10) == GetCurrentProcessId()) for (unsigned long id; (id = strtoul(p, &end, 10)) && end != p; p = end) d->destroy_canvas(d->ctx, (uint32_t)id);
    memset(g_pictures, 0, sizeof g_pictures);
    pictures_note();
}
uint32_t picture_new(const struct vise_draw *d, uint32_t w, uint32_t h) {
    uint32_t id = d->create_canvas(d->ctx, w, h);
    for (int i = 0; id && i < 16; i++) if (!g_pictures[i]) { g_pictures[i] = id; pictures_note(); break; }
    return id;
}
void picture_free(const struct vise_draw *d, uint32_t *id) {
    if (!*id) return;
    d->destroy_canvas(d->ctx, *id);
    for (int i = 0; i < 16; i++) if (g_pictures[i] == *id) g_pictures[i] = 0;
    pictures_note();
    *id = 0;
}
int picture_has(uint32_t id) { for (int i = 0; i < 16; i++) if (id && g_pictures[i] == id) return 1; return 0; }

static int g_fresh_host;                                     /* the loader's canvases are gone with the last start */

void ingame_look(int phone, int playing) { InterlockedExchange(&g_look, phone); InterlockedExchange(&g_playing, playing); }
int ingame_on_phone(void) { return g_app != 0; }
void ingame_browser(void) {
    wchar_t url[40];
    _snwprintf(url, 40, L"http://127.0.0.1:%d", RADIO_WEB_PORT);
    INT_PTR rc = (INT_PTR)ShellExecuteW(NULL, L"open", url, NULL, NULL, SW_SHOWNORMAL);
    if (web_log) web_log("menu: the web page in the browser (%d)", (int)rc);
}
static uint32_t arrow_at(int i, int j) {                     /* the pointer: a white triangle with a dark rim */
    int in = i <= j * 2 / 3 && i + j <= 40 && j < 30, deep = i > 1 && i < j * 2 / 3 - 2 && i + j < 37;
    return deep ? 0xFFFFFFFFu : in ? 0xFF26140Au : 0;
}
/* The menu on the screen of the phone in the hand, by the overlay's frames. 0: that does not work, the menu stands beside. */
#define PHONE_WAIT 900                                       /* ms for the first picture there; as long without one, and the phone is away */
static float g_pointer_x, g_pointer_y;
static int on_phone(const struct vise_draw *d, int pointer) {
    static uint32_t count, px[PW * PH];
    static ULONGLONG at;                                     /* the last new picture there, or the start */
    static unsigned version, frames;
    static float x, y;
    ULONGLONG now = GetTickCount64();
    uint32_t c = phone_screen_count();
    if (at < (ULONGLONG)g_opened || (!phone_screen_ready() && now - (ULONGLONG)g_opened < 3000)) { at = now; frames = 0; version = g_pic.version - 1; count = c; }   /* just opened; Direct3D is still being looked at */
    if (c != count) { count = c; at = now; frames = 0; if (InterlockedExchange(&g_app, 2) != 2) news(N_ON_PHONE); }
    if (phone_screen_ready() < 0 || (now - at > PHONE_WAIT && ++frames > 20)) {
        phone_screen_show(NULL);
        if (g_app == 2) { InterlockedOr(&g_tap, OPENER); at = now; frames = 0; return 1; }   /* put away: the menu goes with it */
        InterlockedExchange(&g_app, 0);
        news(N_NOT_ON_PHONE);
        return 0;
    }
    if (version != g_pic.version || (pointer && (x != g_pointer_x || y != g_pointer_y))) {
        version = g_pic.version; x = g_pointer_x; y = g_pointer_y;
        memcpy(px, g_pic.px, sizeof px);
        for (int j = 0; pointer && j < 32; j++) for (int i = 0; i < 32; i++) {
            int ax = (int)x + i, ay = (int)y + j;
            uint32_t a = arrow_at(i, j);
            if (a && ax < PW && ay < PH) px[ay * PW + ax] = a;
        }
        phone_screen_show(px);
    }
    InterlockedExchange64(&g_drawn_at, (LONG64)now);         /* seen, or about to be */
    return 1;
}

/* A phone around the menu: the menu's picture is its screen, with a line for the time above and one for the bar below. The
   body is a canvas of its own, drawn anew only when the menu's edges have another colour. */
#define BW (PW + 44)                                         /* 8 beside it for the buttons, 14 of rim and black */
#define BH (PH + 120)
#define SX 22                                                /* the screen on the canvas */
#define SY 18
#define SH (PH + 84)
#define TOP 56                                               /* the menu on the screen */
static float box(float x, float y, float x0, float y0, float w, float h, float r) {   /* how much of a pixel a round box covers */
    float dx = fabsf(x + 0.5f - x0 - w / 2) - w / 2 + r, dy = fabsf(y + 0.5f - y0 - h / 2) - h / 2 + r;
    float d = sqrtf((dx > 0 ? dx * dx : 0) + (dy > 0 ? dy * dy : 0)) + fminf(fmaxf(dx, dy), 0) - r;
    return d < -0.5f ? 1 : d > 0.5f ? 0 : 0.5f - d;
}
static uint32_t mix(uint32_t to, uint32_t c, float a) {      /* c over an opaque colour, or into nothing */
    uint32_t o = 0;
    if (a <= 0) return to;
    if (!(to >> 24)) return (c & 0xFFFFFF) | (uint32_t)(a * 255 + 0.5f) << 24;
    for (int k = 0; k < 24; k += 8) o |= (uint32_t)((float)(to >> k & 255) * (1 - a) + (float)(c >> k & 255) * a + 0.5f) << k;
    return o | (to & 0xFF000000u);
}
static float screen_at(int x, int y) { return box((float)x, (float)y, 0, 0, PW, SH, 66); }   /* its round corners */
static void draw_body(uint32_t *o, const uint32_t *menu) {
    const uint32_t white = 0xFFFFFFFFu;
    for (int y = 0; y < BH; y++)
        for (int x = 0; x < BW; x++) {
            float fx = (float)x, fy = (float)y, light = 0.5f + 0.5f * cosf((fx / BW * 1.3f + fy / BH * 2.2f) * 3.1416f), a;
            uint32_t c = 0, metal = 0xFF000000u | (uint32_t)(96 + 96 * light) | (uint32_t)(94 + 94 * light) << 8 | (uint32_t)(98 + 92 * light) << 16;
            c = mix(c, 0xFF56545Au, fmaxf(fmaxf(box(fx, fy, 4, 226, 12, 44, 3), box(fx, fy, 4, 300, 12, 82, 3)),
                                          fmaxf(box(fx, fy, 4, 398, 12, 82, 3), box(fx, fy, BW - 16, 330, 12, 128, 3))));
            a = box(fx, fy, 8, 4, BW - 16, BH - 8, 80);
            c = a >= 1 ? metal : mix(c, metal, a);
            c = mix(c, 0xFF1C1B1Eu, box(fx, fy, 11, 7, BW - 22, BH - 14, 77));
            c = mix(c, 0xFF000000u, box(fx, fy, 13, 9, BW - 26, BH - 18, 75));
            int sx = x - SX, sy = y - SY;
            if (sx >= 0 && sx < PW && sy >= 0 && sy < SH) {   /* the menu's first and last row go on above and below it */
                c = mix(c, 0xFF000000u | menu[(sy < TOP + PH / 2 ? 0 : PH - 1) * PW + sx], screen_at(sx, sy));
                float px = (float)sx, py = (float)sy, d = hypotf(px - 424, py - 41);
                c = mix(c, 0xFF000000u, box(px, py, 184, 13, 144, 34, 17));                             /* the island, its lens */
                c = mix(c, 0xFF3A2A1Eu, box(px, py, 300, 22, 16, 16, 8));
                c = mix(c, 0xFF8A5A3Au, box(px, py, 305, 27, 5, 5, 2.5f));
                for (int i = 0; i < 4; i++) c = mix(c, white, box(px, py, (float)(378 + i * 6), (float)(36 - i * 4), 4, (float)(5 + i * 4), 1));   /* signal */
                if (px >= 412 && px < 437 && py < 42 && fabsf(px + 0.5f - 424) <= (41 - py) * 0.85f)      /* wireless */
                    c = mix(c, white, d < 4.5f ? 1 : (d > 7 && d < 10.5f) || (d > 13 && d < 16.5f) ? 1 : 0);
                float edge = box(px, py, 445, 24, 30, 16, 5) - box(px, py, 447, 26, 26, 12, 3);           /* battery */
                c = mix(c, white, edge * 0.7f);
                c = mix(c, white, fmaxf(box(px, py, 448.5f, 27.5f, 20, 9, 2), 0.7f * box(px, py, 476.5f, 29, 2, 6, 1)));
                c = mix(c, white, 0.9f * box(px, py, PW / 2 - 76, SH - 16, 152, 5, 2.5f));                 /* the bar at the bottom */
            }
            o[y * BW + x] = c;
        }
}
/* Rounds the menu's own corners off where the screen has its. */
static void round_menu(uint32_t *px) {
    for (int y = 0; y < PH; y++) for (int x = 0; x < PW; x++) {
        if (x == 66) x = PW - 66;
        uint32_t *c = px + y * PW + x;
        *c = (*c & 0xFFFFFF) | (uint32_t)((float)(*c >> 24) * screen_at(x, y + TOP) + 0.5f) << 24;
    }
}
/* What moves on the body: the time, and bars in the island while music plays. x, y: the screen's corner. */
static void draw_status(const struct vise_draw *d, float x, float y, float s) {
    char t[8];
    SYSTEMTIME now;
    GetLocalTime(&now);
    snprintf(t, sizeof t, "%02d:%02d", now.wHour, now.wMinute);
    d->text_px(d->ctx, x + 46 * s, y + 17 * s, text(t), 24 * s, 1, 1, 1, 1, 1, 0);
    for (int i = 0; i < 4 && g_playing; i++) {
        float h = (6 + 12 * fabsf(sinf((float)(GetTickCount64() % 100000) * (0.0042f + 0.0011f * (float)i) + (float)i * 1.9f))) * s;
        d->rect(d->ctx, x + (float)(200 + i * 7) * s, y + 30 * s - h / 2, 4 * s, h, 1, 0.42f + 0.12f * (float)i, 0.1f, 1, 2 * s);
    }
}

void ingame_picture(const uint32_t *px, int w, int h, int menu) {
    static uint32_t own[PW * PH], body[BW * BH], edge[2 * PW];   /* made ready outside the lock: the overlay does not wait for it */
    int phone = menu && g_look && !g_app, new_body = 0;
    if (!g_ready) return;
    memset(own, 0, sizeof own);
    for (int y = 0; y < h && y < PH; y++)
        for (int x = 0; x < w && x < PW; x++) {              /* the overlay wants colours that are not multiplied */
            uint32_t c = px[y * w + x], a = c >> 24;
            if (a && a < 255) {
                uint32_t r = (c & 255) * 255 / a, g = (c >> 8 & 255) * 255 / a, b = (c >> 16 & 255) * 255 / a;
                c = (r > 255 ? 255 : r) | (g > 255 ? 255 : g) << 8 | (b > 255 ? 255 : b) << 16 | a << 24;
            }
            own[y * PW + x] = c;
        }
    if (phone) {
        if (!body[BW * (BH / 2) + BW / 2] || memcmp(edge, own, PW * 4) || memcmp(edge + PW, own + (PH - 1) * PW, PW * 4)) {
            memcpy(edge, own, PW * 4);
            memcpy(edge + PW, own + (PH - 1) * PW, PW * 4);
            draw_body(body, own);
            new_body = 1;
        }
        round_menu(own);
    }
    if (menu && !g_open) InterlockedExchange64(&g_opened, (LONG64)GetTickCount64());   /* before the overlay sees it */
    AcquireSRWLockExclusive(&g_mx);
    if (new_body) { memcpy(g_body, body, sizeof body); g_body_version++; }
    g_pic.phone = phone;
    memcpy(g_pic.px, own, sizeof own);
    g_pic.w = w; g_pic.h = h; g_pic.menu = menu; g_pic.on = 1; g_pic.version++;
    ReleaseSRWLockExclusive(&g_mx);
    ingame_alive();
    if (menu && !g_open) {
        InterlockedExchange64(&g_drawn_at, (LONG64)GetTickCount64());
        InterlockedExchange(&g_open, 1);
        g_way[0] = g_way[1] = g_wheel = g_click = g_moved = g_keys = 0;
        g_at[0] = g_at[1] = -1;                               /* no entry is pointed at yet */
        SetEvent(g_wake);
    }
}
void ingame_alive(void) { InterlockedExchange64(&g_alive, (LONG64)GetTickCount64()); }
void ingame_hide(void) {
    AcquireSRWLockExclusive(&g_mx);
    g_pic.on = 0;
    ReleaseSRWLockExclusive(&g_mx);
    InterlockedExchange(&g_keys, 0);
    InterlockedExchange(&g_capture, 0);
    if (InterlockedExchange(&g_open, 0)) { InterlockedAnd(&g_tap, ~(LONG)OPENER); InterlockedExchange(&g_app, 0); InterlockedExchange64(&g_closed, (LONG64)GetTickCount64()); }
}

/* The PS5 shows the picture dot for dot on 3840 x 2160: the menu one tile (128) from the right edge, a little above the
   middle, the card at the top centre. The same share of the screen here, but never below 3/4: a 1080p screen would show
   type of ten pixels. */
void ingame_draw(const struct vise_draw *d) {
    static uint32_t canvas, arrow, body[2];
    static unsigned drawn, body_drawn[2];
    static float px, py;
    static int pointer;
    int held;
    static ULONGLONG again, body_again[2];                     /* a canvas failed: not a new one with every frame */
    if (d->size < sizeof *d) return;
    AcquireSRWLockExclusive(&g_mx);                          /* held elsewhere for one copy of the picture at most */
    if (g_fresh_host) { canvas = arrow = body[0] = body[1] = 0; body_again[0] = body_again[1] = 0; g_fresh_host = 0; }
    if (!g_ready || !g_pic.on || (g_pic.menu && !alive())) { pointer = 0; ReleaseSRWLockExclusive(&g_mx); phone_screen_show(NULL); return; }
    held = g_pic.menu && g_app && on_phone(d, pointer && g_device == INGAME_KEYS);
    if (!held) phone_screen_show(NULL);
    if (!held && !canvas && GetTickCount64() >= again) { again = GetTickCount64() + 5000; canvas = picture_new(d, PW, PH); drawn = g_pic.version - 1; }
    if (canvas && drawn != g_pic.version && d->update_canvas(d->ctx, canvas, (const uint8_t *)g_pic.px, sizeof g_pic.px, PW * 4)) drawn = g_pic.version;
    float s = d->height / 2160, x, y;
    if (s < 0.75f) s = 0.75f;
    if (PH * s > d->height) s = d->height / PH;
    x = g_pic.menu ? d->width - (PW + 128) * s : (d->width - PW * s) / 2;
    y = g_pic.menu ? d->height * 1024 / 2160 - PH * s / 2 : 0;
    if (y < 0) y = 0;
    if (!held && g_pic.phone) {                              /* where the menu stands */
        float up = (float)(GetTickCount64() - (ULONGLONG)g_opened) / 260, bx, by;
        s = d->height / 2160 < 0.75f ? 0.75f : d->height / 2160;
        if (BH * s > d->height) s = d->height / BH;
        bx = d->width - (BW + 106) * s;
        by = (d->height - BH * s) / 2;
        by += up > 1 ? 0 : (1 - up) * (1 - up) * (1 - up) * (d->height - by);   /* it comes up from below */
        for (int i = 0; i < 2; i++) {                        /* in two halves: the loader takes no canvas with a side above 1024 */
            if (!body[i] && GetTickCount64() >= body_again[i]) { body_again[i] = GetTickCount64() + 5000; body[i] = picture_new(d, BW, BH / 2); body_drawn[i] = g_body_version - 1; }
            if (body[i] && body_drawn[i] != g_body_version && d->update_canvas(d->ctx, body[i], (const uint8_t *)(g_body + i * BW * (BH / 2)), sizeof g_body / 2, BW * 4)) body_drawn[i] = g_body_version;
            if (!body[i] || !d->draw_canvas(d->ctx, body[i], bx, by + (float)i * BH / 2 * s, BW * s, BH / 2 * s, 1, 1, 1, 1)) { picture_free(d, &body[i]); news(N_NO_BODY); }
        }
        x = bx + SX * s;
        y = by + (SY + TOP) * s;
    }
    int menu = g_pic.menu, phone = g_pic.phone;
    if (held) { s = d->height * 0.65f / PH; x = y = 0; }      /* the pointer's way: that phone is about so high */
    else if (canvas && d->draw_canvas(d->ctx, canvas, x, y, PW * s, PH * s, 1, 1, 1, 1)) {
        if (drawn == g_pic.version) { InterlockedExchange64(&g_drawn_at, (LONG64)GetTickCount64()); news(N_CANVAS); }
    } else { picture_free(d, &canvas); news(N_NO_CANVAS); }
    ReleaseSRWLockExclusive(&g_mx);
    if (!menu) { pointer = 0; return; }
    if (phone) draw_status(d, x, y - TOP * s, s);
    /* the pointer: it comes with the first move, in the middle of the menu */
    LONG wx = InterlockedExchange(&g_way[0], 0), wy = InterlockedExchange(&g_way[1], 0);
    if (wx || wy) {
        if (!pointer) { pointer = 1; px = x + PW * s / 2; py = y + PH * s / 2; }
        px += (float)wx * d->width / (float)g_size[0];
        py += (float)wy * d->height / (float)g_size[1];
        float right = held ? PW * s : d->width, low = held ? PH * s : d->height;
        px = px < 0 ? 0 : px > right - 1 ? right - 1 : px;
        py = py < 0 ? 0 : py > low - 1 ? low - 1 : py;
        g_pointer_x = px / s; g_pointer_y = py / s;
        InterlockedExchange(&g_at[0], (LONG)floorf((px - x) / s));
        InterlockedExchange(&g_at[1], (LONG)floorf((py - y) / s));
        InterlockedExchange(&g_moved, 1);
    }
    if (held || !pointer || g_device != INGAME_KEYS) return;
    if (!arrow && (arrow = picture_new(d, 32, 32))) {
        static uint32_t a[32 * 32];
        for (int j = 0; j < 32; j++) for (int i = 0; i < 32; i++) a[j * 32 + i] = arrow_at(i, j);
        d->update_canvas(d->ctx, arrow, (const uint8_t *)a, sizeof a, 32 * 4);
    }
    if (arrow) d->draw_canvas(d->ctx, arrow, px, py, 40 * s, 40 * s, 1, 1, 1, 1);
}

// ---------------- the keys the player may change ----------------
static const wchar_t *const KEY_INI[KEY_COUNT] = { L"key", L"back", L"forward", L"source", L"quieter", L"louder" };
static char g_names[KEY_COUNT][48];
static int key_ok(int which, long vk) {
    /* not the ones the menu itself or walking needs, nor ViceHook's (Insert) */
    if (vk <= 0 || vk > 255 || fixed_bit((uint32_t)vk) || strchr("WASD", (int)vk)) return 1;
    if (!(vk == VK_PAUSE || (vk >= VK_PRIOR && vk <= VK_HOME) || vk == VK_DELETE || (vk >= '0' && vk <= '9') || (vk >= 'A' && vk <= 'Z') ||
          (vk >= VK_NUMPAD0 && vk <= VK_F24) || vk == VK_SCROLL || (vk >= VK_OEM_1 && vk <= VK_OEM_3) || (vk >= VK_OEM_4 && vk <= VK_OEM_8) || vk == VK_OEM_102)) return 1;
    int has = bind_of((uint32_t)vk);
    return has >= 0 && has != which ? 2 + has : 0;
}
static void key_put(int which, long vk) {
    wchar_t w[32] = L"?";
    char *name = g_names[which];
    LONG ext = (vk >= VK_PRIOR && vk <= VK_DELETE) || vk == VK_DIVIDE;
    InterlockedExchange(&g_bind[which], (LONG)vk);
    InterlockedExchange(&g_keys, 0);                          /* the old one may be held: its release means nothing now */
    GetKeyNameTextW((LONG)(MapVirtualKeyW((UINT)vk, MAPVK_VK_TO_VSC) << 16) | ext << 24, w, 32);
    if (vk == VK_PAUSE) wcscpy(w, L"Pause");                  /* Windows names another key by its scan code */
    if (vk == VK_OEM_MINUS || vk == VK_OEM_PLUS) wcscpy(w, vk == VK_OEM_PLUS ? L"+" : L"-");
    if (vk >= VK_NUMPAD0 && vk <= VK_DIVIDE) _snwprintf(w, 32, L"Num %lc", L"0123456789*+,-./"[vk - VK_NUMPAD0]);   /* Windows' own name is a long one */
    WideCharToMultiByte(CP_UTF8, 0, w, -1, name, sizeof *g_names, NULL, NULL);
}
const char *ingame_key(int which) { return g_names[which]; }
void ingame_config(const wchar_t *ini) {
    lstrcpynW(g_ini, ini, MAX_PATH + 60);
    for (int i = 0; i < KEY_COUNT; i++) InterlockedExchange(&g_bind[i], 0);   /* none is taken yet: two may have changed places */
    for (int i = 0; i < KEY_COUNT; i++) {
        long vk = (long)GetPrivateProfileIntW(L"menu", KEY_INI[i], KEY_FIRST[i], g_ini);
        if (!key_ok(i, vk)) key_put(i, vk);
    }
    for (int i = 0; i < KEY_COUNT; i++)                       /* a file written by hand: the first choice, or one that is free */
        for (int k = 0; !g_bind[i] && k <= KEY_COUNT; k++) { int vk = KEY_FIRST[(i + k) % KEY_COUNT]; if (!key_ok(i, vk)) key_put(i, vk); }
}
int ingame_key_set(int which, uint32_t vk) {
    wchar_t w[16];
    int no = key_ok(which, (long)vk);
    if (no) return no;
    _snwprintf(w, 16, L"%u", vk);
    if (!WritePrivateProfileStringW(L"menu", KEY_INI[which], w, g_ini)) return -1;
    key_put(which, (long)vk);
    return 0;
}
void ingame_keys_reset(void) {
    for (int i = 0; i < KEY_COUNT; i++) { WritePrivateProfileStringW(L"menu", KEY_INI[i], NULL, g_ini); key_put(i, KEY_FIRST[i]); }
}
static int quoted(char *o, size_t cap, const char *s) {       /* a key may be the quote or the backslash itself */
    size_t n = 0;
    o[n++] = '"';
    for (; *s && n + 4 < cap; s++) { if (*s == '"' || *s == '\\') o[n++] = '\\'; o[n++] = *s; }
    o[n++] = '"'; o[n] = 0;
    return (int)n;
}
int ingame_key_op(const char *op, int here, char *out, size_t cap) {
    char q[KEY_COUNT][100];
    if (op[3] == '/') {
        int no = here ? ingame_key_set(KEY_MENU, (uint32_t)strtoul(op + 4, NULL, 10)) : 1;
        if (no) return -snprintf(out, cap, "{\"error\":\"%s\"}", no < 0 ? "not saved" : "not this key");
    }
    for (int i = 0; i < KEY_COUNT; i++) quoted(q[i], sizeof q[i], g_names[i]);
    return snprintf(out, cap, "{\"here\":%s,\"name\":%s,\"keys\":[%s,%s,%s,%s,%s,%s]}", here ? "true" : "false", q[0], q[0], q[1], q[2], q[3], q[4], q[5]);
}

// ---------------- start and end ----------------
int ingame_ready(void) { return g_ready; }
void ingame_start(const struct vise_host *host) {
    pthread_t t;
    g_host = *host;
    g_fresh_host = 1;
    g_pictures_old = 1;
    if (!g_wake) g_wake = CreateEventW(NULL, FALSE, FALSE, NULL);
    InterlockedExchange(&g_ready, 1);
    if (!InterlockedExchange(&g_mouse_runs, 1)) { if (pthread_create(&t, NULL, mouse_thread, NULL)) g_mouse_runs = 0; else pthread_detach(t); }
}
void ingame_stop(void) {
    InterlockedExchange(&g_ready, 0);                         /* the menu closes itself, the mouse thread gives the mouse back */
    ingame_hide();
    phone_screen_show(NULL);                                  /* after it: no picture is being drawn any more */
    if (InterlockedExchange(&g_hooked, 0)) g_vh.unreg(on_key);
}

/* The menu's thread, as src/one/main.c starts it on the PS5. */
int menu_main(void);
static volatile LONG g_menu_runs;
static void *menu_thread(void *arg) { (void)arg; menu_main(); g_menu_runs = 0; return NULL; }
void radio_one_wait(void) { for (int i = 0; i < 300 && g_menu_runs; i++) Sleep(10); }
int radio_one_started(void) {
    pthread_attr_t a;
    pthread_t t;
    pthread_attr_init(&a);
    pthread_attr_setstacksize(&a, 4 << 20);
    g_menu_runs = 1;
    int r = pthread_create(&t, &a, menu_thread, NULL);
    pthread_attr_destroy(&a);
    if (!r) pthread_detach(t); else g_menu_runs = 0;
    return r;
}

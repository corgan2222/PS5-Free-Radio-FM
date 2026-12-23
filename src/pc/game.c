// The game side of the radio on the PC. The same way as on the PS5 (src/vip/game_hook.c), found again in the Xbox
// Series build of 1.0.2.1:
//   1. slot 0 of the wave player's vtable leads to radio_hook_frame, the very code the PS5 build runs in its cave
//      (src/vip/cave/radio_hook.c). It lets the game make its frame and, for one station, replaces the result with ours;
//   2. the hidden station 0xFD094486 is put on the radio wheel; its sound id is what the hook looks for.
// Wave player, mixer tick and output buffers lie at the same offsets as on the PS5; only a station's settings pointer
// is 8 bytes lower. Nothing is written to disk. If any place looks different, nothing is touched.
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "game.h"
#include "../vip/game_hook.h"
#include "../vip/cave/radio_hook.c"
#include "../vip/label.h"
#include "../vip/pad_events.h"
#include "ingame.h"
#include "../player/web.h"

#define WAVE_VT 0x65F4E20u              /* the wave player's vtable; its destructor (0x5026A80) stores this address */
#define GENERATE 0x34EB0u               /* GenerateFrame, what slot 0 holds */
#define AUDIO_GLOBALS 0xA924088u        /* pointer; the mixer tick is at +0x1548 */
#define MIXER_OUT 0xA923120u            /* pointer; the channel buffers are at +0x28 */
#define WHEEL_BUILD 0x245D970u          /* counts the stations that are not hidden and sorts them when +0x978 is set */
#define RADIO_OBJ 0xAB5CDF8u            /* pointer to the radio object */
#define O_ENTRIES 0x8                   /* the wheel's entries {hash, text key, icon keys} of 0x18 bytes, count +0x10 */
#define O_LIST 0x40
#define O_COUNT 0x840
#define O_WHEEL 0x964
#define O_CHANGED 0x978
#define O_LISTENERS 0xD80               /* the scripts' station callbacks: {u32 room, u32 count, u64 entries}, 8 below the PS5's too */
#define LISTENER_VT 0x66829E0u          /* such an entry: {vtable, i32 1, u32 thread, function, id}; seen with the wheel open, none without */
#define O_CURRENT 0xF60
#define O_VEHICLE 0xF90                 /* the vehicle the player sits in, 0 on foot; set in the radio's update, 0xAD8590 */
#define O_RADIO_ON 0x1000               /* the vehicle's radio is on; set there too */
#define ST_SOUND_ID 0x8
#define ST_ASSET 0x360
#define HIDDEN_HASH 0xFD094486u
#define ICON_DONOR 0x914C61B6u
#define FX_REF 0x0020283Cu              /* the hidden station's effect, which plays the left input on both sides */

struct hook_state hook_state;           /* radio_hook.c's three names; the wrapper below fills the two pointers */
u64 audio_globals, mixer_out;
static u8 (*g_generate)(void *);
u8 game_generate_frame(void *wave_player) { return g_generate(wave_player); }

static uintptr_t g_base;
static log_fn L;
static volatile int g_on, g_in;         /* a game is there; our hook is in its slot */
static int g_state;                     /* 0 waiting, 1 done, -1 refused */
static char g_text[WHEEL_CAP];          /* what the wheel shows */
static SRWLOCK g_mx = SRWLOCK_INIT;     /* the player's tick against the plugin's end: no hook goes in after it was taken out */
static uint64_t g_station, g_donor;     /* our station; the icon it borrows */
static struct { float block[MIX_BLOCK_BYTES / 4]; uint32_t frames[RING_FRAMES]; } g_ring;
static volatile LONG g_seen[0x10000 / 32];   /* the sound ids of all wave players that ran: tells a wrong id apart from silence */

/* Slot 0: called by the game's audio threads for every wave player. */
static u8 on_frame(u8 *wp) {
    u16 id = rd16(wp, WP_SOUND_ID);
    if (!(g_seen[id / 32] >> id % 32 & 1)) InterlockedOr(&g_seen[id / 32], 1L << id % 32);
    audio_globals = *(volatile u64 *)(g_base + AUDIO_GLOBALS);
    mixer_out = *(volatile u64 *)(g_base + MIXER_OUT);
    return radio_hook_frame(wp);
}

/* Reads and writes that fail instead of crashing when an address is not there. */
static int rd(uint64_t a, void *o, size_t n) {
    SIZE_T got = 0;
    return ReadProcessMemory(GetCurrentProcess(), (void *)a, o, n, &got) && got == n;
}
static int wr(uint64_t a, const void *i, size_t n) {
    SIZE_T got = 0;
    return WriteProcessMemory(GetCurrentProcess(), (void *)a, i, n, &got) && got == n;
}
static int slot_set(uint64_t from, uint64_t to) {
    void **slot = (void **)(g_base + WAVE_VT);
    DWORD old;
    if (!VirtualProtect(slot, 8, PAGE_READWRITE, &old)) return 0;
    void *was = InterlockedCompareExchangePointer(slot, (void *)to, (void *)from);
    VirtualProtect(slot, 8, old, &old);
    return was == (void *)from;
}

static int check(void) {
    static const struct { uint32_t rva; const char *name; uint8_t n, b[12]; } places[] = {
        { GENERATE, "wave player", 12, { 0x55, 0x41, 0x57, 0x41, 0x56, 0x41, 0x55, 0x41, 0x54, 0x56, 0x57, 0x53 } },
        { 0x34F51, "mixer output", 11, { 0x48, 0x8B, 0x05, 0xC8, 0xE1, 0x8E, 0x0A, 0x48, 0x8B, 0x48, 0x28 } },
        { 0x35870, "mixer tick", 12, { 0x48, 0x8B, 0x05, 0x11, 0xE8, 0x8E, 0x0A, 0x8B, 0x90, 0x48, 0x15, 0x00 } },
        { WHEEL_BUILD, "wheel list", 12, { 0x41, 0x57, 0x41, 0x56, 0x41, 0x55, 0x41, 0x54, 0x56, 0x57, 0x55, 0x53 } },
        { 0x245DB04, "wheel count", 6, { 0x3B, 0xAE, 0x64, 0x09, 0x00, 0x00 } },
    };
    uint64_t slot = 0, base = g_base;
    for (unsigned i = 0; i < sizeof places / sizeof *places; i++) {
        uint8_t now[12];
        if (rd(base + places[i].rva, now, places[i].n) && !memcmp(now, places[i].b, places[i].n)) continue;
        L("game: the %s at %x is not what 1.0.2.1 has: another version or another mod, radio off", places[i].name, places[i].rva);
        return 0;
    }
    if (!rd(base + WAVE_VT, &slot, 8) || slot != base + GENERATE) {
        L("game: the wave player's slot reads %llx: another mod, radio off", (unsigned long long)slot);
        return 0;
    }
    return 1;
}

static int install(void) {
    hook_state.ring = (u64)&g_ring;
    hook_state.alloc_claimed = 1;                /* the ring is ours: the hook never allocates one */
    hook_state.station = NO_SLOT;
    hook_state.magic = STATE_MAGIC;
    g_generate = (u8 (*)(void *))(g_base + GENERATE);
    MemoryBarrier();
    if (!slot_set(g_base + GENERATE, (uint64_t)on_frame)) { L("game: the wave player's slot could not be set, radio off"); return 0; }
    g_in = 1;
    L("game: radio hook in");
    return 1;
}

void game_uninstall(void) {
    AcquireSRWLockExclusive(&g_mx);
    if (g_in) L(slot_set((uint64_t)on_frame, g_base + GENERATE) ? "game: radio hook out" : "game: the slot was changed after us and stays");
    g_on = g_in = 0;                             /* g_base and g_generate stay: an audio thread may be in on_frame right now */
    g_station = 0;
    g_state = 0;
    g_text[0] = 0;
    HMODULE vh = GetModuleHandleW(L"ViceHook.dll");
    void (*clear)(uint32_t) = vh ? (void *)GetProcAddress(vh, "textLabelClear") : NULL;
    if (clear) clear(HIDDEN_HASH);
    ReleaseSRWLockExclusive(&g_mx);
}

/* Puts the hidden station on the wheel, as unlock() in game_hook.c. Returns the station, 0 when it is not there. */
static uint64_t unlock(uint64_t obj, uint32_t count, uint32_t wheel) {
    static uint64_t list[256];
    uint64_t st = 0, as = 0, entries = 0, donor = 0, own = 0;
    uint32_t max = 0, flags = 0, order = 0, fx = 0;
    uint16_t n = 0;
    int mine = -1;
    if (!rd(obj + O_LIST, list, 8ull * count)) return 0;
    for (uint32_t i = 0; i < count; i++) {
        uint64_t a = 0;
        uint32_t h = 0, o = 0;
        if (!list[i] || !rd(list[i] + ST_ASSET, &a, 8) || !a || !rd(a + 8, &h, 4)) continue;
        if (i < wheel && h != HIDDEN_HASH && rd(a + 0xC, &o, 4) && o > max && o < 1000000) max = o;
        if (h == HIDDEN_HASH) { st = list[i]; as = a; }
    }
    if (!st) return 0;
    if (!rd(as + 1, &flags, 4) || !rd(as + 0xC, &order, 4)) return 0;
    uint32_t shown = flags & ~0x30u, last = order > max ? order : max + 1000, none = 0xFFFFFFFFu;
    unsigned char one = 1;
    /* the wheel's entry for the station: the icon of the donor */
    rd(obj + O_ENTRIES, &entries, 8);
    rd(obj + O_ENTRIES + 8, &n, 2);
    for (int i = 0; entries && i < n && i < 256; i++) {
        uint32_t h = 0;
        if (!rd(entries + i * 0x18ull, &h, 4)) continue;
        if (h == HIDDEN_HASH) { mine = i; rd(entries + i * 0x18ull + 8, &own, 8); }
        else if (h == ICON_DONOR) rd(entries + i * 0x18ull + 8, &donor, 8);
    }
    g_donor = donor;
    if (mine >= 0 && donor) wr(entries + mine * 0x18ull + 8, &donor, 8);
    if (rd(as + 0x2C, &fx, 4) && fx == FX_REF) wr(as + 0x2C, &none, 4);   /* stereo: without the effect that sums to mono */
    if (!wr(as + 0xC, &last, 4) || !wr(as + 1, &shown, 4) || !wr(obj + O_CHANGED, &one, 1)) { L("game: the station's settings cannot be written"); return 0; }
    L("game: hidden station on the wheel (%u stations, %u on the wheel, flags %x -> %x, order %u -> %u, effect %x, entry %d of %u, icon %s, its own %llx)",
      count, wheel, flags, shown, order, last, fx, mine, n, mine >= 0 && donor ? "borrowed" : "none", (unsigned long long)own);
    return st;
}

static void status(char *out, unsigned cap) {
    uint64_t obj = 0, cur = 0;
    unsigned ids = 0;
    for (unsigned i = 0; i < sizeof g_seen / sizeof *g_seen; i++) ids += (unsigned)__builtin_popcount((unsigned)g_seen[i]);
    rd(g_base + RADIO_OBJ, &obj, 8);
    rd(obj + O_CURRENT, &cur, 8);
    uint32_t id = hook_state.station & 0xFFFF;
    snprintf(out, cap, "tuned to our station %s, its sound %x %s, frames %u, ours %u in %u channels, blocks %u, empty %u, sound ids %u",
             g_station && cur == g_station ? "yes" : "no", id, g_seen[id / 32] >> id % 32 & 1 ? "played" : "not played yet",
             hook_state.n_calls, hook_state.n_hits, hook_state.last_channels, hook_state.n_blocks, hook_state.n_underruns, ids);
}

void game_init(log_fn log) { L = log; }
void game_image(uintptr_t base) { g_base = base; g_on = 1; }
int game_running(void) { return g_on; }

static void tick(double now) {
    static uint64_t stable_obj;
    static uint32_t stable_count;
    static double since;
    uint64_t obj = 0;
    uint32_t count = 0, wheel = 0;
    uint16_t id = NO_SLOT;
    if (!g_on || g_state < 0) return;
    if (!g_state) g_state = check() ? 1 : -1;
    if (g_state < 0) return;
    if (!g_station) {                            /* wait until the game has built its radio: unchanged for 10 s */
        if (!rd(g_base + RADIO_OBJ, &obj, 8) || !obj || !rd(obj + O_COUNT, &count, 4) || !rd(obj + O_WHEEL, &wheel, 4)) return;
        if (count < 100 || count > 256 || wheel < 10 || wheel > count || obj != stable_obj || count != stable_count) {
            stable_obj = obj; stable_count = count; since = now;
            return;
        }
        if (now - since < 10) return;
        g_station = unlock(obj, count, wheel);
        if (!g_station) L("game: the hidden station is not among the game's %u stations, radio off", count);
        if (!g_station || !install()) { g_station = 0; g_state = -1; return; }
    }
    if (rd(g_station + ST_SOUND_ID, &id, 2) && hook_state.station != id) {   /* the hook follows the station's sound id */
        hook_state.station = id;
        L("game: target sound id %x", id);
    }
    static double said_at;                       /* what the hook sees, for a report: when it changed, every ten seconds */
    static char said[400];
    char t[400];
    if (now - said_at < 10) return;
    said_at = now;
    status(t, sizeof t);
    if (strcmp(t, said)) L("game: %s", t);
    memcpy(said, t, sizeof said);
}

void game_tick(pid_t pid, double now) {
    if (pid <= 0) return;
    AcquireSRWLockExclusive(&g_mx);
    tick(now);
    ReleaseSRWLockExclusive(&g_mx);
}

uint64_t game_station(void) { return g_station; }

int game_heard(int *on_foot) {
    uint64_t obj = 0, vehicle = 0, cur = 0;
    unsigned char on = 0;
    *on_foot = 0;
    if (!g_station || !rd(g_base + RADIO_OBJ, &obj, 8) || !obj) return -1;
    if (!rd(obj + O_VEHICLE, &vehicle, 8) || !rd(obj + O_CURRENT, &cur, 8) || !rd(obj + O_RADIO_ON, &on, 1)) return -1;
    *on_foot = !vehicle;
    return vehicle && cur == g_station && on == 1;
}

/* The hook itself knows whether the game plays our station anywhere: 1 while it takes frames.
   ponytail: not how many radios do, as on the PS5; a second radio beside the parked car's starts nothing. */
int game_room(void) {
    static uint32_t last;
    static ULONGLONG at;
    uint32_t now = *(volatile u32 *)&hook_state.n_blocks + *(volatile u32 *)&hook_state.n_underruns;
    if (!g_station) return -1;
    if (now != last) { last = now; at = GetTickCount64(); }
    return at && GetTickCount64() - at < 500;
}

/* The station's name in the wheel is the text of the label with the station's own hash; ViceHook answers it with ours,
   a wheel that is open keeps the text it began with. The buttons are written out: the
   keyboard mod draws the game's button signs in here as mouse buttons, with a controller in the hand too. */
static HMODULE g_vicehook;
static void label_set(const char *t) {
    int (*set)(uint32_t, const char *) = (void *)GetProcAddress(g_vicehook, "textLabelSet");
    int (*get)(uint32_t, char *, int) = (void *)GetProcAddress(g_vicehook, "textLabelGet");
    static int said;
    char was[80] = "";
    if (!said++ && get && get(HIDDEN_HASH, was, sizeof was)) L("game: the station's name in the wheel is \"%s\"", was);
    int ok = set && set(HIDDEN_HASH, t);
    if (ok || said < 3) L("game: wheel text \"%s\"%s", t, ok ? "" : ": not taken");
}
void game_label(const char *label, int sources, int volume, int lang) {
    char t[WHEEL_CAP];
    if (!g_station || (!g_vicehook && !(g_vicehook = GetModuleHandleW(L"ViceHook.dll")))) return;
    wheel_text(t, label, -1, -1, lang);
    if (sources >= 0) {
        int l = lang_for_game(lang), n = (int)strlen(t), keys = ingame_device() == INGAME_KEYS;
        char v[48], skip[112] = "[ LT ] [ RT ]", source[64] = "[ RS ]", vol[112] = "[ X ] [ B ]";
        if (keys) {
            snprintf(skip, sizeof skip, "[ %s ] [ %s ]", ingame_key(KEY_BACK), ingame_key(KEY_FORWARD));
            snprintf(source, sizeof source, "[ %s ]", ingame_key(KEY_SOURCE));
            snprintf(vol, sizeof vol, "[ %s ] [ %s ]", ingame_key(KEY_QUIETER), ingame_key(KEY_LOUDER));
        }
        n += snprintf(t + n, sizeof t - (size_t)n, "~n~%s %s", skip, tr_in(l, T_SKIP));
        if (sources > 1) n += snprintf(t + n, sizeof t - (size_t)n, "  %s %s", source, tr_in(l, T_SOURCE));
        tr_fmt(v, sizeof v, tr_in(l, T_W_VOLUME), volume);
        if (volume >= 0) snprintf(t + n, sizeof t - (size_t)n, "~n~%s %s", vol, v);
    }
    if (sources >= 0 && volume >= 0)                          /* the volume stands last: without its number, an open wheel would keep the old one */
        for (size_t n = strlen(t); n && (t[n - 1] == ' ' || (t[n - 1] >= '0' && t[n - 1] <= '9')); ) t[--n] = 0;
    AcquireSRWLockExclusive(&g_mx);
    if (g_station && strcmp(t, g_text)) { strcpy(g_text, t); label_set(t); }
    ReleaseSRWLockExclusive(&g_mx);
}

int game_icon(uint64_t key) {
    uint64_t obj = 0, entries = 0, was = 0;
    uint16_t n = 0;
    int ok = 0;
    if (!key) AcquireSRWLockExclusive(&g_mx);                /* the last word at the end; else the game does not wait */
    else if (!TryAcquireSRWLockExclusive(&g_mx)) return 0;
    if (!key) key = g_donor;
    if (key && g_station && rd(g_base + RADIO_OBJ, &obj, 8) && obj && rd(obj + O_ENTRIES, &entries, 8) && entries && rd(obj + O_ENTRIES + 8, &n, 2))
        for (int i = 0; i < n && i < 256; i++) {
            uint32_t h = 0;
            if (!rd(entries + i * 0x18ull, &h, 4) || h != HIDDEN_HASH) continue;
            ok = rd(entries + i * 0x18ull + 8, &was, 8) && (was == key || wr(entries + i * 0x18ull + 8, &key, 8));
            if (ok && was != key) L("game: the wheel entry's icon %llx -> %llx", (unsigned long long)was, (unsigned long long)key);
            break;
        }
    ReleaseSRWLockExclusive(&g_mx);
    return ok;
}

/* Not found in the PC's game yet: the pause screen. */
uint32_t game_flags(void) { return 0; }
int game_wheel_listens(void) {
    uint64_t obj = 0;
    struct { uint32_t room, count; uint64_t entries; } l = { 0 };
    struct { uint64_t vt; int32_t kind; uint32_t thread, fn, id; } e;
    if (!g_station || !rd(g_base + RADIO_OBJ, &obj, 8) || !obj || !rd(obj + O_LISTENERS, &l, sizeof l) || l.count > 16 || l.count > l.room) return 0;
    for (uint32_t i = 0; l.entries && i < l.count; i++) {
        uint64_t at = 0;
        if (rd(l.entries + 8ull * i, &at, 8) && at && rd(at, &e, sizeof e) && e.vt == g_base + LISTENER_VT && e.kind == 1 && e.id) return 1;
    }
    return 0;
}
int pad_poll(pid_t pid, uint64_t station, int heard, long long now_ms) {
    static uint32_t last;
    uint32_t h = ingame_held();
    int wheel = ingame_wheel(), key = ingame_wheel_key(), ev;
    (void)pid;
    if (!heard || !station) { last = 0; return PAD_NONE; }
    ev = pad_events(h, last, wheel, now_ms);
    last = h;
    if (key) ev = key;
    if (ev != PAD_NONE && web_log) web_log("game: button %d, %s", ev, wheel ? "in the wheel" : "outside the wheel");
    return ev;
}

// ---------------- the player's way to the ring ----------------
/* On the PS5 the player reads and writes another process; the state block and the title lie at fixed places there
   (RI_STATE, RI_TITLE in player.c). Here the block is the variable above. The ring's own address is a real one. */
#define PS5_BASE 0x400000ull
#define PS5_STATE (PS5_BASE + 0xE7C6E00ull)
#define PS5_END (PS5_BASE + 0xEB5B000ull)
static void *place(intptr_t addr, size_t len) {
    uint64_t a = (uint64_t)addr;
    if (a >= PS5_STATE && a + len <= PS5_STATE + sizeof hook_state) return (char *)&hook_state + (a - PS5_STATE);
    return a >= PS5_BASE && a < PS5_END ? NULL : (void *)a;
}
int kx_mdbg_copyout(pid_t pid, intptr_t addr, void *buf, size_t len) {
    void *p = place(addr, len);
    (void)pid;
    return p && rd((uint64_t)p, buf, len) ? 0 : -1;
}
int kx_mdbg_copyin(pid_t pid, const void *buf, intptr_t addr, size_t len) {
    void *p = place(addr, len);
    (void)pid;
    return p && wr((uint64_t)p, buf, len) ? 0 : -1;
}
int kx_proc_copyin(pid_t pid, const void *buf, intptr_t addr, size_t len) { (void)pid; (void)buf; (void)addr; (void)len; return -1; }

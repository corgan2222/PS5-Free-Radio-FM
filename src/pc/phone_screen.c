// The menu on the screen of the phone the player holds. That screen is a picture of 512 x 1024 which the game's UI draws
// each frame and the phone's model shows later in the same frame, so the overlay comes too late for it. The way is
// ViceHook's (docs/research/phone-screen.md there, build 1.0.2.1), made simpler: the menu covers the whole screen, so it
// is copied in and not drawn. Three functions of Direct3D 12 are listened to:
//   Barrier, ResourceBarrier   a command list says that the screen is drawn: the list is remembered;
//   ExecuteCommandLists        it is handed to the graphics card: a short list of ours goes in right behind it.
// The game's lists and data are never changed. The functions stay hooked until the game ends (this module does too) and
// do nothing while no picture is shown.
#define WIN32_LEAN_AND_MEAN
#define COBJMACROS
#include <windows.h>
#include <initguid.h>
#include <d3d12.h>
#include <dxgi1_4.h>
#include <stdio.h>
#include "../third_party/minhook/include/MinHook.h"
#include "../player/web.h"
#include "phone_screen.h"

/* Newer than mingw's header: ID3D12GraphicsCommandList7 and its barriers. */
DEFINE_GUID(IID_List7, 0xdd171223, 0x8b61, 0x4769, 0x90, 0xe3, 0x16, 0x0c, 0xcd, 0xe4, 0xe2, 0xc1);
enum { SYNC_COPY = 0x200, ACCESS_COPY_DEST = 0x400, LAYOUT_TARGET = 2, LAYOUT_COPY_DEST = 8, OF_TEXTURES = 1, BARRIER_SLOT = 80 };
struct tex_barrier { uint32_t sync, sync2, access, access2, layout, layout2; ID3D12Resource *res; uint32_t part[6], flags; };
struct barriers { uint32_t type, n; const struct tex_barrier *tex; };
_Static_assert(sizeof(struct tex_barrier) == 64 && sizeof(struct barriers) == 16, "Direct3D's");
typedef void (STDMETHODCALLTYPE *barrier_fn)(ID3D12GraphicsCommandList *, UINT32, const struct barriers *);
typedef void (STDMETHODCALLTYPE *old_barrier_fn)(ID3D12GraphicsCommandList *, UINT, const D3D12_RESOURCE_BARRIER *);
typedef void (STDMETHODCALLTYPE *execute_fn)(ID3D12CommandQueue *, UINT, ID3D12CommandList *const *);
static barrier_fn g_barrier;
static old_barrier_fn g_old_barrier;
static execute_fn g_execute;

/* A list in which the screen was finished, and how that left it. */
struct mark { ID3D12CommandList *list; ID3D12Resource *res; ULONGLONG at; struct tex_barrier how; D3D12_RESOURCE_STATES state; int old; };
static struct mark g_marks[32];
static SRWLOCK g_marks_mx = SRWLOCK_INIT, g_px_mx = SRWLOCK_INIT, g_mx = SRWLOCK_INIT;
#define OLD_MS 500                                           /* a list not handed in by then never was, or was begun anew */
static volatile LONG g_state, g_starting, g_on, g_count, g_seen[2], g_other, g_failed;
static uint32_t g_px[SCREEN_W * SCREEN_H];                   /* the picture, under g_px_mx: the overlay never waits for the card's side */
static unsigned g_version;
/* Under g_mx: six lists of ours, each with a copy of the picture that the card may still read. */
static struct { ID3D12CommandAllocator *alloc; ID3D12Resource *up; void *map; UINT64 until; unsigned version; } g_ring[6];
static ID3D12Device *g_dev;
static ID3D12GraphicsCommandList *g_list;
static ID3D12Fence *g_fence;
static UINT64 g_fence_at;
static unsigned g_next;

static int is_screen(ID3D12Resource *r) {
    D3D12_RESOURCE_DESC d;
    r->lpVtbl->GetDesc(r, &d);
    if (d.Dimension != D3D12_RESOURCE_DIMENSION_TEXTURE2D || d.Height != 2 * d.Width) return 0;
    if (d.Width == SCREEN_W && d.MipLevels == 1 && d.DepthOrArraySize == 1 && d.SampleDesc.Count == 1 &&
        d.Format >= DXGI_FORMAT_R8G8B8A8_TYPELESS && d.Format <= DXGI_FORMAT_R8G8B8A8_UNORM_SRGB) return 1;
    InterlockedExchange(&g_other, (LONG)(d.Width << 16 | (UINT)d.Format << 8 | d.MipLevels));
    return 0;
}
static void drop_mark(int i) { ID3D12Resource_Release(g_marks[i].res); g_marks[i].list = NULL; }
static void mark(ID3D12GraphicsCommandList *l, struct mark m) {
    int at = -1;
    m.list = (ID3D12CommandList *)l; m.at = GetTickCount64();
    ID3D12Resource_AddRef(m.res);
    AcquireSRWLockExclusive(&g_marks_mx);
    for (int i = 0; i < 32; i++) {
        if (g_marks[i].list && (m.at - g_marks[i].at > OLD_MS || (g_marks[i].list == m.list && g_marks[i].res == m.res))) drop_mark(i);
        if (!g_marks[i].list) at = i;
    }
    if (at >= 0) g_marks[at] = m; else ID3D12Resource_Release(m.res);
    ReleaseSRWLockExclusive(&g_marks_mx);
    InterlockedIncrement(&g_seen[m.old]);
}
static void STDMETHODCALLTYPE on_barrier(ID3D12GraphicsCommandList *l, UINT32 n, const struct barriers *g) {
    if (g_on) for (UINT32 i = 0; i < n; i++) for (UINT32 k = 0; g[i].type == OF_TEXTURES && k < g[i].n; k++) {
        const struct tex_barrier *t = g[i].tex + k;
        if (t->res && t->layout == LAYOUT_TARGET && t->layout2 != LAYOUT_TARGET && t->layout2 != ~0u && is_screen(t->res)) mark(l, (struct mark){ .res = t->res, .how = *t });
    }
    g_barrier(l, n, g);
}
static void STDMETHODCALLTYPE on_old_barrier(ID3D12GraphicsCommandList *l, UINT n, const D3D12_RESOURCE_BARRIER *b) {
    if (g_on) for (UINT i = 0; i < n; i++)
        if (b[i].Type == D3D12_RESOURCE_BARRIER_TYPE_TRANSITION && !(b[i].Flags & D3D12_RESOURCE_BARRIER_FLAG_BEGIN_ONLY) && b[i].Transition.pResource &&
            b[i].Transition.StateBefore == D3D12_RESOURCE_STATE_RENDER_TARGET && is_screen(b[i].Transition.pResource))
            mark(l, (struct mark){ .res = b[i].Transition.pResource, .state = b[i].Transition.StateAfter, .old = 1 });
    g_old_barrier(l, n, b);
}

static void turn(const struct mark *m, int back) {           /* the screen becomes the copy's aim, and what it was */
    if (m->old) {
        D3D12_RESOURCE_BARRIER b = { .Type = D3D12_RESOURCE_BARRIER_TYPE_TRANSITION };
        b.Transition.pResource = m->res;
        b.Transition.Subresource = D3D12_RESOURCE_BARRIER_ALL_SUBRESOURCES;
        b.Transition.StateBefore = back ? D3D12_RESOURCE_STATE_COPY_DEST : m->state;
        b.Transition.StateAfter = back ? m->state : D3D12_RESOURCE_STATE_COPY_DEST;
        g_old_barrier(g_list, 1, &b);
        return;
    }
    struct tex_barrier t = { m->how.sync2, SYNC_COPY, m->how.access2, ACCESS_COPY_DEST, m->how.layout2, LAYOUT_COPY_DEST, m->res, { ~0u }, 0 };
    if (back) t = (struct tex_barrier){ SYNC_COPY, m->how.sync2, ACCESS_COPY_DEST, m->how.access2, LAYOUT_COPY_DEST, m->how.layout2, m->res, { ~0u }, 0 };
    struct barriers g = { OF_TEXTURES, 1, &t };
    g_barrier(g_list, 1, &g);
}
static HRESULT make(ID3D12Device *d) {                       /* once, with the first picture */
    D3D12_HEAP_PROPERTIES hp = { .Type = D3D12_HEAP_TYPE_UPLOAD };
    D3D12_RESOURCE_DESC bd = { D3D12_RESOURCE_DIMENSION_BUFFER, 0, sizeof g_px, 1, 1, 1, DXGI_FORMAT_UNKNOWN, { 1, 0 }, D3D12_TEXTURE_LAYOUT_ROW_MAJOR, 0 };
    D3D12_RANGE none = { 0, 0 };
    HRESULT h = ID3D12Device_CreateFence(d, 0, 0, &IID_ID3D12Fence, (void **)&g_fence);
    for (int i = 0; i < 6 && !FAILED(h); i++)
        if (!FAILED(h = ID3D12Device_CreateCommandAllocator(d, D3D12_COMMAND_LIST_TYPE_DIRECT, &IID_ID3D12CommandAllocator, (void **)&g_ring[i].alloc)) &&
            !FAILED(h = ID3D12Device_CreateCommittedResource(d, &hp, 0, &bd, D3D12_RESOURCE_STATE_GENERIC_READ, NULL, &IID_ID3D12Resource, (void **)&g_ring[i].up)))
            h = ID3D12Resource_Map(g_ring[i].up, 0, &none, &g_ring[i].map);
    if (!FAILED(h)) h = ID3D12Device_CreateCommandList(d, 0, D3D12_COMMAND_LIST_TYPE_DIRECT, g_ring[0].alloc, NULL, &IID_ID3D12GraphicsCommandList, (void **)&g_list);
    if (!FAILED(h)) h = ID3D12GraphicsCommandList_Close(g_list);
    return h;
}
static void copy_in(ID3D12CommandQueue *q, const struct mark *m) {
    ID3D12Device *d = NULL;
    HRESULT h = S_OK;
    D3D12_COMMAND_QUEUE_DESC qd;
    q->lpVtbl->GetDesc(q, &qd);
    if (qd.Type != D3D12_COMMAND_LIST_TYPE_DIRECT || FAILED(ID3D12Resource_GetDevice(m->res, &IID_ID3D12Device, (void **)&d))) return;
    AcquireSRWLockExclusive(&g_mx);
    if (g_on && !g_failed && !g_dev) { ID3D12Device_AddRef(d); g_dev = d; h = make(d); }
    int i = (int)(g_next % 6);
    if (g_on && !g_failed && !FAILED(h) && d == g_dev && ID3D12Fence_GetCompletedValue(g_fence) >= g_ring[i].until) {
        g_next++;
        AcquireSRWLockShared(&g_px_mx);
        if (g_ring[i].version != g_version) { memcpy(g_ring[i].map, g_px, sizeof g_px); g_ring[i].version = g_version; }
        ReleaseSRWLockShared(&g_px_mx);
        if (!FAILED(h = ID3D12CommandAllocator_Reset(g_ring[i].alloc)) && !FAILED(h = ID3D12GraphicsCommandList_Reset(g_list, g_ring[i].alloc, NULL))) {
            D3D12_TEXTURE_COPY_LOCATION to = { .pResource = m->res, .Type = D3D12_TEXTURE_COPY_TYPE_SUBRESOURCE_INDEX }, from = { .pResource = g_ring[i].up, .Type = D3D12_TEXTURE_COPY_TYPE_PLACED_FOOTPRINT };
            from.PlacedFootprint.Footprint = (D3D12_SUBRESOURCE_FOOTPRINT){ DXGI_FORMAT_R8G8B8A8_UNORM_SRGB, SCREEN_W, SCREEN_H, 1, SCREEN_W * 4 };
            turn(m, 0);
            ID3D12GraphicsCommandList_CopyTextureRegion(g_list, &to, 0, 0, 0, &from, NULL);
            turn(m, 1);
            if (!FAILED(h = ID3D12GraphicsCommandList_Close(g_list))) {
                ID3D12CommandList *one = (ID3D12CommandList *)g_list;
                g_execute(q, 1, &one);
                if (!FAILED(h = ID3D12CommandQueue_Signal(q, g_fence, ++g_fence_at))) { g_ring[i].until = g_fence_at; InterlockedIncrement(&g_count); }
            }
        }
    }
    if (FAILED(h)) InterlockedExchange(&g_failed, (LONG)h);  /* never again: the menu stands beside the phone then */
    ReleaseSRWLockExclusive(&g_mx);
    ID3D12Device_Release(d);
}
static void STDMETHODCALLTYPE on_execute(ID3D12CommandQueue *q, UINT n, ID3D12CommandList *const *lists) {
    UINT done = 0;
    for (UINT i = 0; g_on && i < n; i++) {
        struct mark mine[4];
        int got = 0;
        AcquireSRWLockExclusive(&g_marks_mx);
        for (int k = 0; k < 32 && got < 4; k++) if (g_marks[k].list == lists[i]) { mine[got++] = g_marks[k]; g_marks[k].list = NULL; }
        ReleaseSRWLockExclusive(&g_marks_mx);
        if (!got) continue;
        g_execute(q, i + 1 - done, lists + done);            /* up to the one that finished the screen, then ours, then the rest */
        done = i + 1;
        for (int k = 0; k < got; k++) { if (GetTickCount64() - mine[k].at <= OLD_MS) copy_in(q, &mine[k]); ID3D12Resource_Release(mine[k].res); }
    }
    if (done < n || !n) g_execute(q, n - done, lists + done);
}

static int hook(void *at, void *to, void *orig) { return MH_CreateHook(at, to, orig) == MH_OK && MH_EnableHook(at) == MH_OK; }
static DWORD WINAPI start(void *arg) {                       /* where the functions are: from a device of our own, in software */
    HMODULE m12 = GetModuleHandleW(L"d3d12.dll"), mx = GetModuleHandleW(L"dxgi.dll");
    HRESULT (WINAPI *factory)(REFIID, void **) = mx ? (void *)GetProcAddress(mx, "CreateDXGIFactory1") : NULL;
    PFN_D3D12_CREATE_DEVICE device = m12 ? (void *)GetProcAddress(m12, "D3D12CreateDevice") : NULL;
    D3D12_COMMAND_QUEUE_DESC qd = { .Type = D3D12_COMMAND_LIST_TYPE_DIRECT };
    IDXGIFactory4 *f = NULL; IDXGIAdapter *warp = NULL; ID3D12Device *d = NULL; ID3D12CommandQueue *q = NULL;
    ID3D12CommandAllocator *a = NULL; ID3D12GraphicsCommandList *l = NULL, *l7 = NULL;
    const char *why = "no Direct3D 12";
    int ok = 0;
    if (factory && device && !FAILED(factory(&IID_IDXGIFactory4, (void **)&f)) && !FAILED(IDXGIFactory4_EnumWarpAdapter(f, &IID_IDXGIAdapter, (void **)&warp)) &&
        !FAILED(device((IUnknown *)warp, D3D_FEATURE_LEVEL_11_0, &IID_ID3D12Device, (void **)&d)) && !FAILED(ID3D12Device_CreateCommandQueue(d, &qd, &IID_ID3D12CommandQueue, (void **)&q)) &&
        !FAILED(ID3D12Device_CreateCommandAllocator(d, qd.Type, &IID_ID3D12CommandAllocator, (void **)&a)) &&
        !FAILED(ID3D12Device_CreateCommandList(d, 0, qd.Type, a, NULL, &IID_ID3D12GraphicsCommandList, (void **)&l))) {
        MH_STATUS s = MH_Initialize();
        why = "its functions could not be hooked";
        /* the new barriers first: without them the old ones do */
        ID3D12GraphicsCommandList_QueryInterface(l, &IID_List7, (void **)&l7);
        ok = (s == MH_OK || s == MH_ERROR_ALREADY_INITIALIZED) && hook((void *)q->lpVtbl->ExecuteCommandLists, on_execute, &g_execute) &&
             hook((void *)l->lpVtbl->ResourceBarrier, on_old_barrier, &g_old_barrier) && (!l7 || hook((*(void ***)l7)[BARRIER_SLOT], on_barrier, &g_barrier));
    }
    if (web_log) web_log("phone: %s", ok ? "its screen can be drawn on" : why);
    if (l7) ID3D12GraphicsCommandList_Release(l7);
    if (l) ID3D12GraphicsCommandList_Release(l);
    if (a) ID3D12CommandAllocator_Release(a);
    if (q) ID3D12CommandQueue_Release(q);
    if (d) ID3D12Device_Release(d);
    if (warp) IDXGIAdapter_Release(warp);
    if (f) IDXGIFactory4_Release(f);
    InterlockedExchange(&g_state, ok ? 1 : -1);
    return 0;
}

int phone_screen_ready(void) {
    if (!InterlockedExchange(&g_starting, 1)) {
        HANDLE t = CreateThread(NULL, 0, start, NULL, 0, NULL);
        if (t) CloseHandle(t); else InterlockedExchange(&g_state, -1);
    }
    return g_failed ? -1 : (int)g_state;
}
void phone_screen_show(const uint32_t *px) {
    if (px) {
        AcquireSRWLockExclusive(&g_px_mx);
        memcpy(g_px, px, sizeof g_px);
        g_version++;
        ReleaseSRWLockExclusive(&g_px_mx);
    }
    if (InterlockedExchange(&g_on, px != NULL) == (px != NULL)) return;
    AcquireSRWLockExclusive(&g_marks_mx);                    /* what was noted before means nothing now */
    for (int i = 0; i < 32; i++) if (g_marks[i].list) drop_mark(i);
    ReleaseSRWLockExclusive(&g_marks_mx);
}
uint32_t phone_screen_count(void) { return (uint32_t)g_count; }
void phone_screen_report(char *t, size_t cap) {
    snprintf(t, cap, "drawn on %ld times; the game finished it %ld times (%ld the old way), another picture of that shape %08lx, error %08lx",
             g_count, g_seen[0] + g_seen[1], g_seen[1], g_other, g_failed);
}

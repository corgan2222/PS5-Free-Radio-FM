// src/pc/phone_screen.c on this PC's graphics card (Windows 10's software device has no new barriers), without a window: a "phone's screen" is made blue as the game does it, with new and with old
// barriers, and read back. Direct3D's own checker (the runner's D3D12 folder, copied beside the program) must find nothing.
#include "../src/pc/phone_screen.c"
#include <d3d12sdklayers.h>
__declspec(dllexport) const UINT D3D12SDKVersion = 620;
__declspec(dllexport) const char *D3D12SDKPath = ".\\D3D12\\";
static ID3D12InfoQueue *iq;
static int complaints(void) {                                /* of Direct3D's checker */
    int bad = 0;
    for (UINT64 i = 0, n = iq ? ID3D12InfoQueue_GetNumStoredMessages(iq) : 0; i < n; i++) {
        SIZE_T s = 0; ID3D12InfoQueue_GetMessage(iq, i, NULL, &s);
        D3D12_MESSAGE *m = malloc(s); ID3D12InfoQueue_GetMessage(iq, i, m, &s);
        if (m->Severity <= D3D12_MESSAGE_SEVERITY_WARNING && !strstr(m->pDescription, "clear value") && bad++ < 6) puts(m->pDescription);
        free(m);
    }
    return bad;
}
void (*web_log)(const char *, ...);
static void say(const char *f, ...) { va_list a; va_start(a, f); vprintf(f, a); va_end(a); puts(""); }
#define CHECK(c) do { if (!(c)) { complaints(); printf("FAILED line %d: %s\n", __LINE__, #c); fflush(stdout); TerminateProcess(GetCurrentProcess(), 1); } } while (0)
#define OK(c) CHECK(!FAILED(c))
static ID3D12Device *d;
static ID3D12CommandQueue *q;
static ID3D12Fence *f;
static ID3D12Resource *rt, *back;
static ID3D12DescriptorHeap *heap;
static UINT64 at;
static D3D12_CPU_DESCRIPTOR_HANDLE rtv(void) { D3D12_CPU_DESCRIPTOR_HANDLE h; heap->lpVtbl->GetCPUDescriptorHandleForHeapStart(heap, &h); return h; }
static ID3D12GraphicsCommandList *list(void) {
    ID3D12CommandAllocator *a; ID3D12GraphicsCommandList *l;
    OK(ID3D12Device_CreateCommandAllocator(d, 0, &IID_ID3D12CommandAllocator, (void **)&a));
    OK(ID3D12Device_CreateCommandList(d, 0, 0, a, NULL, &IID_ID3D12GraphicsCommandList, (void **)&l));
    return l;
}
static void enh(ID3D12GraphicsCommandList *l, uint32_t s, uint32_t s2, uint32_t a, uint32_t a2, uint32_t y, uint32_t y2) {
    struct tex_barrier t = { s, s2, a, a2, y, y2, rt, { ~0u }, 0 };
    struct barriers g = { OF_TEXTURES, 1, &t };
    (*(void (STDMETHODCALLTYPE ***)(ID3D12GraphicsCommandList *, UINT32, const struct barriers *))l)[BARRIER_SLOT](l, 1, &g);
}
static void old(ID3D12GraphicsCommandList *l, int a, int b) {
    D3D12_RESOURCE_BARRIER t = { .Type = 0 };
    t.Transition.pResource = rt; t.Transition.Subresource = ~0u; t.Transition.StateBefore = a; t.Transition.StateAfter = b;
    ID3D12GraphicsCommandList_ResourceBarrier(l, 1, &t);
}
static uint32_t frame(int is_old, int x, int y) {            /* one frame of the game; the pixel the phone's model sees */
    static uint32_t px;
    const float blue[4] = { 0, 0, 1, 1 };
    ID3D12GraphicsCommandList *l[3] = { list(), list(), list() };
    if (is_old) old(l[1], 0, 4); else enh(l[1], 0, 0x40, 0x80000000u, 8, 0, 2);
    ID3D12GraphicsCommandList_ClearRenderTargetView(l[1], rtv(), blue, 0, NULL);
    if (is_old) old(l[1], 4, 0x800 | 0x80); else enh(l[1], 0x40, 0x1200, 8, 0x880, 2, 1);
    D3D12_TEXTURE_COPY_LOCATION from = { .pResource = rt, .Type = 0 }, to = { .pResource = back, .Type = 1 };
    to.PlacedFootprint.Footprint = (D3D12_SUBRESOURCE_FOOTPRINT){ DXGI_FORMAT_R8G8B8A8_UNORM_SRGB, 512, 1024, 1, 2048 };
    ID3D12GraphicsCommandList_CopyTextureRegion(l[2], &to, 0, 0, 0, &from, NULL);
    if (is_old) old(l[2], 0x800 | 0x80, 0); else enh(l[2], 0x1200, 0, 0x880, 0x80000000u, 1, 0);
    for (int i = 0; i < 3; i++) OK(ID3D12GraphicsCommandList_Close(l[i]));
    ID3D12CommandQueue_ExecuteCommandLists(q, 3, (ID3D12CommandList **)l);
    OK(ID3D12CommandQueue_Signal(q, f, ++at));
    while (ID3D12Fence_GetCompletedValue(f) < at) Sleep(1);
    uint32_t *p;
    OK(ID3D12Resource_Map(back, 0, NULL, (void **)&p)); px = p[y * 512 + x]; ID3D12Resource_Unmap(back, 0, NULL);
    return px;
}
int main(void) {
    static uint32_t px[512 * 1024];
    ID3D12Debug *dbg;
    D3D12_COMMAND_QUEUE_DESC qd = { 0 };
    D3D12_DESCRIPTOR_HEAP_DESC hd = { D3D12_DESCRIPTOR_HEAP_TYPE_RTV, 1, 0, 0 };
    D3D12_HEAP_PROPERTIES hp = { .Type = D3D12_HEAP_TYPE_DEFAULT }, hb = { .Type = D3D12_HEAP_TYPE_READBACK };
    D3D12_RESOURCE_DESC td = { D3D12_RESOURCE_DIMENSION_TEXTURE2D, 0, 512, 1024, 1, 1, DXGI_FORMAT_R8G8B8A8_UNORM_SRGB, { 1, 0 }, 0, D3D12_RESOURCE_FLAG_ALLOW_RENDER_TARGET };
    D3D12_RESOURCE_DESC bd = { D3D12_RESOURCE_DIMENSION_BUFFER, 0, 2 << 20, 1, 1, 1, 0, { 1, 0 }, D3D12_TEXTURE_LAYOUT_ROW_MAJOR, 0 };
    setvbuf(stdout, NULL, _IONBF, 0);
    web_log = say;
    if (!FAILED(D3D12GetDebugInterface(&IID_ID3D12Debug, (void **)&dbg))) ID3D12Debug_EnableDebugLayer(dbg);
    OK(D3D12CreateDevice(NULL, D3D_FEATURE_LEVEL_11_0, &IID_ID3D12Device, (void **)&d));
    ID3D12Device_QueryInterface(d, &IID_ID3D12InfoQueue, (void **)&iq);
    OK(ID3D12Device_CreateCommandQueue(d, &qd, &IID_ID3D12CommandQueue, (void **)&q)); OK(ID3D12Device_CreateFence(d, 0, 0, &IID_ID3D12Fence, (void **)&f));
    OK(ID3D12Device_CreateCommittedResource(d, &hp, 0, &td, 0, NULL, &IID_ID3D12Resource, (void **)&rt));
    OK(ID3D12Device_CreateCommittedResource(d, &hb, 0, &bd, D3D12_RESOURCE_STATE_COPY_DEST, NULL, &IID_ID3D12Resource, (void **)&back));
    OK(ID3D12Device_CreateDescriptorHeap(d, &hd, &IID_ID3D12DescriptorHeap, (void **)&heap));
    ID3D12Device_CreateRenderTargetView(d, rt, NULL, rtv());
    ID3D12GraphicsCommandList *l7 = NULL, *t = list(); ID3D12GraphicsCommandList_QueryInterface(t, &IID_List7, (void **)&l7);
    printf("checker %s, new barriers %s\n", iq ? "on" : "off", l7 ? "there" : "missing");
    CHECK(iq && l7 && frame(0, 3, 3) == 0xFFFF0000);
    for (int i = 0; i < 3000 && !phone_screen_ready(); i++) Sleep(5);
    CHECK(phone_screen_ready() == 1);
    for (int i = 0; i < 512 * 1024; i++) px[i] = 0xFF000000u | (uint32_t)i;
    for (int o = 0; o < 2; o++) {
        CHECK(frame(o, 3, 3) == 0xFFFF0000);                 /* nothing shown: the game's own */
        phone_screen_show(px);
        for (int i = 0; i < 20; i++) { int x = i * 25, y = i * 51; CHECK(frame(o, x, y) == (0xFF000000u | (uint32_t)(y * 512 + x))); }
        px[0] = 0xFF112233 + o; phone_screen_show(px); CHECK(frame(o, 0, 0) == 0xFF112233u + (uint32_t)o); px[0] = 0xFF000000;
        phone_screen_show(NULL); CHECK(frame(o, 3, 3) == 0xFFFF0000);
    }
    char r[300]; phone_screen_report(r, sizeof r); puts(r);
    CHECK(phone_screen_count() == 42 && !g_failed);
    CHECK(!complaints());
    puts("pc_phone_screen: ok");
    TerminateProcess(GetCurrentProcess(), 0);
}

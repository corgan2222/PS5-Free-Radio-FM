// The page on the phone. Windows' firewall drops what comes from another device without a word, so the page shows a
// card on the PC itself (web/pc_phone.html): one button, Windows' own question for permission, then a QR code.
// Whether the way is open is read without any rights; only the button's click changes something, through netsh.
#define COBJMACROS
#undef far                      /* old words of the Windows headers, and names in qr3.h */
#undef near
#include "../menu/qr3.h"
#include <objbase.h>
#include <initguid.h>
#include <iphlpapi.h>
#include <netfw.h>
#include <netlistmgr.h>
#include <shellapi.h>
#include "../player/web.h"
#include "phone.h"

#define PORT "9180"
#define RULES L"SYSTEM\\CurrentControlSet\\Services\\SharedAccess\\Parameters\\FirewallPolicy\\FirewallRules"
enum { P_DOMAIN = 1, P_PRIVATE = 2, P_PUBLIC = 4 };          /* NET_FW_PROFILE_TYPE2 */
enum { IDLE, ASKING, REFUSED, FAILED };
static const char *const STEP[] = { "idle", "asking", "refused", "failed" };
static volatile LONG g_step;

/* The firewall profile of the network that address `ip` is in. Private when Windows does not say. */
static int profile_of(unsigned ip) {
    static IP_ADAPTER_ADDRESSES all[256];                     /* only the web page's thread comes here */
    ULONG size = sizeof all;
    INetworkListManager *m = NULL;
    IEnumNetworkConnections *e = NULL;
    INetworkConnection *c;
    GUID want;
    int found = P_PRIVATE, have = 0;
    if (GetAdaptersAddresses(AF_INET, GAA_FLAG_SKIP_ANYCAST | GAA_FLAG_SKIP_MULTICAST | GAA_FLAG_SKIP_DNS_SERVER, NULL, all, &size)) return found;
    for (IP_ADAPTER_ADDRESSES *a = all; a && !have; a = a->Next)
        for (IP_ADAPTER_UNICAST_ADDRESS *u = a->FirstUnicastAddress; u && !have; u = u->Next)
            if (((struct sockaddr_in *)u->Address.lpSockaddr)->sin_addr.s_addr == ip) {
                wchar_t w[64];
                _snwprintf(w, 64, L"%hs", a->AdapterName);
                have = !CLSIDFromString(w, &want);
            }
    if (!have || CoCreateInstance(&CLSID_NetworkListManager, NULL, CLSCTX_ALL, &IID_INetworkListManager, (void **)&m)) return found;
    if (!INetworkListManager_GetNetworkConnections(m, &e)) {
        for (ULONG got; !IEnumNetworkConnections_Next(e, 1, &c, &got) && got;) {
            GUID id;
            INetwork *n = NULL;
            NLM_NETWORK_CATEGORY cat;
            if (!INetworkConnection_GetAdapterId(c, &id) && IsEqualGUID(&id, &want) && !INetworkConnection_GetNetwork(c, &n)) {
                if (!INetwork_GetCategory(n, &cat)) found = cat == NLM_NETWORK_CATEGORY_PUBLIC ? P_PUBLIC : cat == NLM_NETWORK_CATEGORY_PRIVATE ? P_PRIVATE : P_DOMAIN;
                INetwork_Release(n);
            }
            INetworkConnection_Release(c);
        }
        IEnumNetworkConnections_Release(e);
    }
    INetworkListManager_Release(m);
    return found;
}

static int firewall_on(int profile) {
    INetFwPolicy2 *p = NULL;
    VARIANT_BOOL on = VARIANT_TRUE;
    NET_FW_ACTION in = NET_FW_ACTION_BLOCK;
    if (CoCreateInstance(&CLSID_NetFwPolicy2, NULL, CLSCTX_INPROC_SERVER, &IID_INetFwPolicy2, (void **)&p)) return 1;
    INetFwPolicy2_get_FirewallEnabled(p, profile, &on);
    INetFwPolicy2_get_DefaultInboundAction(p, profile, &in);
    INetFwPolicy2_Release(p);
    return on != VARIANT_FALSE && in == NET_FW_ACTION_BLOCK;
}

/* What one stored rule, "v2.30|Action=Allow|Active=TRUE|Dir=In|Protocol=6|Profile=Private|LPort=9180|App=C:\x.exe|...",
   does to the page: 1 lets it through, -1 blocks it, 0 is about something else. A field that is missing means all. */
int phone_rule(const wchar_t *rule, int profile, const wchar_t *exe) {
    static const wchar_t *const NAME[] = { L"Domain", L"Private", L"Public" };
    wchar_t t[4096], *next = NULL;
    int allow = 0, block = 0, active = 0, in = 0, tcp = 1, port = 0, ports = 0, app = 0, apps = 0, prof = 0, profs = 0;
    wcsncpy(t, rule, 4095);
    t[4095] = 0;
    for (wchar_t *f = wcstok_s(t, L"|", &next); f; f = wcstok_s(NULL, L"|", &next)) {
        wchar_t *v = wcschr(f, L'=');
        if (!v) continue;
        *v++ = 0;
        if (!wcscmp(f, L"Action")) { allow = !wcscmp(v, L"Allow"); block = !wcscmp(v, L"Block"); }
        else if (!wcscmp(f, L"Active")) active = !wcscmp(v, L"TRUE");
        else if (!wcscmp(f, L"Dir")) in = !wcscmp(v, L"In");
        else if (!wcscmp(f, L"Protocol")) tcp = _wtoi(v) == 6;
        else if (!wcsncmp(f, L"LPort", 5)) { ports = 1; port |= !wcscmp(v, L"" PORT); }
        else if (!wcscmp(f, L"App")) { apps = 1; app = !_wcsicmp(v, exe); }
        else if (!wcscmp(f, L"Profile")) { profs = 1; for (int i = 0; i < 3; i++) prof |= !wcscmp(v, NAME[i]) && profile == 1 << i; }
        else if (!wcscmp(f, L"Svc") || !wcscmp(f, L"AppPkgId")) return 0;      /* a service's or a store app's */
    }
    if (!active || !in || !tcp || (profs && !prof) || (apps && !app) || (ports && !port) || (!apps && !ports)) return 0;
    return block ? -1 : allow;
}

/* 1 when a phone reaches the page, 0 when no rule lets it, -1 when one blocks this program (Windows writes such a rule
   when its own question about the network is answered with "Cancel"). */
static int way(int profile) {
    static wchar_t name[16384], v[4096];
    wchar_t exe[MAX_PATH];
    HKEY k;
    int r = 0;
    if (!firewall_on(profile)) return 1;
    GetModuleFileNameW(NULL, exe, MAX_PATH);
    if (RegOpenKeyExW(HKEY_LOCAL_MACHINE, RULES, 0, KEY_READ, &k)) return 0;
    for (DWORD i = 0;; i++) {
        DWORD n = 16384, size = sizeof v - 2, type;
        LONG e = RegEnumValueW(k, i, name, &n, NULL, &type, (BYTE *)v, &size);
        if (e == ERROR_MORE_DATA) continue;
        if (e) break;
        v[size / 2] = 0;
        int one = type == REG_SZ ? phone_rule(v, profile, exe) : 0;
        if (one < 0) { r = -1; break; }
        if (one) r = 1;
    }
    RegCloseKey(k);
    return r;
}

/* Windows shows its question in front only for the program in front, which is the browser: else it is a flashing symbol
   in the taskbar. So a window of nothing comes to the front first. */
static HWND to_front(void) {
    HWND w = CreateWindowExW(WS_EX_TOPMOST | WS_EX_TOOLWINDOW, L"STATIC", L"Free Radio FM", WS_POPUP | WS_VISIBLE,
                             GetSystemMetrics(SM_CXSCREEN) / 2, GetSystemMetrics(SM_CYSCREEN) / 2, 1, 1, NULL, NULL, NULL, NULL);
    DWORD me = GetCurrentThreadId(), front = GetWindowThreadProcessId(GetForegroundWindow(), NULL);
    AttachThreadInput(me, front, TRUE);
    SetForegroundWindow(w);
    AttachThreadInput(me, front, FALSE);
    return w;
}

struct job { int profile, blocked; };
static void *ask(void *arg) {
    struct job j = *(struct job *)arg;
    wchar_t dir[MAX_PATH], file[MAX_PATH + 20], exe[MAX_PATH], add[400], args[2000];
    free(arg);
    CoInitializeEx(NULL, COINIT_APARTMENTTHREADED);
    GetSystemDirectoryW(dir, MAX_PATH);
    /* only this port, only from the own network; a public one only when the home network is marked so */
    _snwprintf(add, 400, L"advfirewall firewall add rule name=\"Free Radio FM\" dir=in action=allow protocol=TCP localport=" PORT
               L" remoteip=localsubnet profile=private,domain%ls", j.profile == P_PUBLIC ? L",public" : L"");
    _snwprintf(file, MAX_PATH + 20, L"%ls\\netsh.exe", dir);
    lstrcpynW(args, add, 2000);
    if (j.blocked) {                                        /* a block wins over any permission: this program's rules go first */
        GetModuleFileNameW(NULL, exe, MAX_PATH);
        _snwprintf(args, 2000, L"/d /s /c \"\"%ls\" advfirewall firewall delete rule name=all dir=in program=\"%ls\" & \"%ls\" %ls\"", file, exe, file, add);
        _snwprintf(file, MAX_PATH + 20, L"%ls\\cmd.exe", dir);
    }
    HWND w = to_front();
    SHELLEXECUTEINFOW s = { .cbSize = sizeof s, .fMask = SEE_MASK_NOCLOSEPROCESS | SEE_MASK_NOASYNC, .hwnd = w, .lpVerb = L"runas",
                            .lpFile = file, .lpParameters = args, .nShow = SW_HIDE };
    LONG end = FAILED;
    if (ShellExecuteExW(&s)) {
        DWORD code = 1;
        if (s.hProcess) { WaitForSingleObject(s.hProcess, 30000); GetExitCodeProcess(s.hProcess, &code); CloseHandle(s.hProcess); }
        if (!code) end = IDLE;
    } else if (GetLastError() == ERROR_CANCELLED) end = REFUSED;
    if (w) DestroyWindow(w);
    CoUninitialize();
    InterlockedExchange(&g_step, end);
    return NULL;
}

static pthread_mutex_t g_mx = PTHREAD_MUTEX_INITIALIZER;      /* the web page and the menu both ask */
static int phone_way(int *profile) {
    pthread_mutex_lock(&g_mx);
    int co = SUCCEEDED(CoInitializeEx(NULL, COINIT_MULTITHREADED)), w = way(*profile = profile_of(web_own_ip()));
    if (co) CoUninitialize();
    pthread_mutex_unlock(&g_mx);
    return w;
}
int phone_ready(void) { int p; return phone_way(&p) > 0; }

int phone_op(const char *op, int here, char *out, size_t cap) {
    static unsigned char m[QR3_SIZE][QR3_SIZE];
    unsigned ip = web_own_ip();
    char url[64] = "", qr[QR3_SIZE * QR3_SIZE + 1] = "";
    int profile, w = phone_way(&profile);
    if (!strcmp(op, "allow")) {
        struct job *j;
        pthread_t t;
        if (!here) return -snprintf(out, cap, "{\"error\":\"only on the PC itself\"}");
        if (w <= 0 && InterlockedExchange(&g_step, ASKING) != ASKING) {
            if ((j = malloc(sizeof *j))) *j = (struct job){ profile, w < 0 };
            if (!j || pthread_create(&t, NULL, ask, j)) { free(j); InterlockedExchange(&g_step, FAILED); }
            else pthread_detach(t);
        }
    } else if (strcmp(op, "state")) return -snprintf(out, cap, "{\"error\":\"unknown operation\"}");
    if (ip) {
        struct in_addr a;
        char t[32];
        a.s_addr = ip;
        inet_ntop(AF_INET, &a, t, sizeof t);
        snprintf(url, sizeof url, "http://%s:" PORT, t);
        if (!qr3(url, m)) for (int i = 0; i < QR3_SIZE * QR3_SIZE; i++) qr[i] = (char)('0' + m[i / QR3_SIZE][i % QR3_SIZE]);
    }
    return snprintf(out, cap, "{\"here\":%s,\"open\":%s,\"step\":\"%s\",\"url\":\"%s\",\"qr\":\"%s\"}", here ? "true" : "false",
                    w > 0 ? "true" : "false", STEP[g_step], url, qr);
}

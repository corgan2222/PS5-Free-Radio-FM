// The firewall rules as the PC plugin reads them, and what it makes of this PC. Changes nothing, asks nothing.
//   built by: gcc -include src/pc/compat/posix.h -Isrc/pc/compat -Isrc/player tests/pc_phone_test.c src/pc/posix.c
#include "../src/pc/phone.c"
#undef NDEBUG
#include <assert.h>
#include <ifaddrs.h>
static unsigned g_ip;
static unsigned own(void) { return g_ip; }
unsigned (*web_own_ip)(void) = own;

int main(void) {
    const wchar_t *E = L"C:\\g\\game.exe";
#define R(t, p) phone_rule(L"v2.30|" t L"|", p, E)
    assert(R(L"Action=Allow|Active=TRUE|Dir=In|Protocol=6|Profile=Domain|Profile=Private|LPort=9180|RA4=LocalSubnet|Name=Free Radio FM", 2) == 1);
    assert(R(L"Action=Allow|Active=TRUE|Dir=In|Protocol=6|Profile=Domain|Profile=Private|LPort=9180|Name=x", 4) == 0);   /* the home network is public */
    assert(R(L"Action=Allow|Active=FALSE|Dir=In|Protocol=6|LPort=9180|Name=x", 2) == 0);
    assert(R(L"Action=Allow|Active=TRUE|Dir=Out|Protocol=6|LPort=9180|Name=x", 2) == 0);
    assert(R(L"Action=Allow|Active=TRUE|Dir=In|Protocol=17|LPort=9180|Name=x", 2) == 0);
    assert(R(L"Action=Allow|Active=TRUE|Dir=In|Protocol=6|LPort=8770|Name=x", 2) == 0);
    assert(R(L"Action=Allow|Active=TRUE|Dir=In|Protocol=6|LPort=80|LPort=9180|Name=x", 2) == 1);
    assert(R(L"Action=Allow|Active=TRUE|Dir=In|Protocol=6|App=c:\\G\\Game.exe|Name=x", 2) == 1);
    assert(R(L"Action=Block|Active=TRUE|Dir=In|Protocol=6|Profile=Public|App=C:\\g\\game.exe|Name=x", 4) == -1);
    assert(R(L"Action=Block|Active=TRUE|Dir=In|Protocol=6|Profile=Public|App=C:\\g\\game.exe|Name=x", 2) == 0);
    assert(R(L"Action=Block|Active=TRUE|Dir=In|App=C:\\other.exe|Name=x", 2) == 0);
    assert(R(L"Action=Allow|Active=TRUE|Dir=In|Name=x|AppPkgId=S-1-15", 2) == 0);
    struct ifaddrs *i;
    if (!getifaddrs(&i) && i) g_ip = ((struct sockaddr_in *)i->ifa_addr)->sin_addr.s_addr;
    char out[2000];
    ULONGLONG t = GetTickCount64();
    assert(phone_op("state", 1, out, sizeof out) > 0);
    printf("%llu ms: %.110s\n", GetTickCount64() - t, out);
    CoInitializeEx(NULL, COINIT_MULTITHREADED);
    printf("profile of the home network: %d, firewall on: %d\n", profile_of(g_ip), firewall_on(profile_of(g_ip)));
    assert(phone_op("allow", 0, out, sizeof out) < 0 && g_step == IDLE);      /* a phone cannot ask for it */
    puts("ok");
}

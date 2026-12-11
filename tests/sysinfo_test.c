// The pure parts of the facts at the top of the logs (sysinfo.h): firmware, model series, language, the payload
// filter, the names a report asks about, and the version in a param.json.
#include <assert.h>
#define SYSINFO_PURE
#include "sysinfo.h"

int main(void) {
    char s[32];
    sysinfo_fw(0x12200000u, s, sizeof s);
    assert(!strcmp(s, "12.20"));
    sysinfo_fw(0x09600007u, s, sizeof s);                               /* the revision byte is not part of it */
    assert(!strcmp(s, "9.60"));
    sysinfo_fw(0, s, sizeof s);
    assert(!strcmp(s, "unknown"));

    assert(!strcmp(sysinfo_series("CFI-7216"), "Pro") && !strcmp(sysinfo_series("CFI-2016"), "Slim"));
    assert(!strcmp(sysinfo_series("CFI-1216A"), "first model"));
    assert(!strcmp(sysinfo_series("CFI-9000"), "") && !strcmp(sysinfo_series("unknown"), ""));

    assert(!strcmp(sysinfo_lang(1), "en-US") && !strcmp(sysinfo_lang(4), "de") && !strcmp(sysinfo_lang(30), "uk"));
    assert(!strcmp(sysinfo_lang(-1), "unknown") && !strcmp(sysinfo_lang(31), "unknown"));

    /* payloads: a file name ending in .elf, or a known one; system processes and the game are none */
    assert(sysinfo_is_payload("pldmgr.elf") && sysinfo_is_payload("gta6-free-radio-fm-player.elf"));
    assert(sysinfo_is_payload("PAYLOAD.ELF") && sysinfo_is_payload("elfldr") && sysinfo_is_payload("etaHEN"));
    assert(sysinfo_is_payload("websrv") && sysinfo_is_payload("ftpsrv.elf"));
    assert(!sysinfo_is_payload("SceShellCore") && !sysinfo_is_payload("SceSysCore.elf") && !sysinfo_is_payload("mini-syscore.elf"));
    assert(!sysinfo_is_payload("kernel") && !sysinfo_is_payload("idle") && !sysinfo_is_payload("init"));
    assert(!sysinfo_is_payload("eboot.bin") && !sysinfo_is_payload("") && !sysinfo_is_payload(".elf"));

    assert(sysinfo_seen("ps5-mvfg.elf") == 1u && sysinfo_seen("kstuff.elf") == 2u && sysinfo_seen("websrv.elf") == 4u);
    assert(sysinfo_seen("ftpsrv.elf") == 8u && sysinfo_seen("etaHEN.elf") == 16u && sysinfo_seen("PS5Debug") == 32u);
    assert(sysinfo_seen("SceShellUI") == 0);

    assert(sysinfo_app_version("{\"titleId\": \"PPSA00000\",\n  \"contentVersion\" : \"01.002.001\",\n}", s, sizeof s) && !strcmp(s, "01.002.001"));
    assert(!sysinfo_app_version("{\"contentVersion\": 1}", s, sizeof s) && !sysinfo_app_version("{}", s, sizeof s));
    puts("ok: firmware, model, language, payload filter, names, app version");
    return 0;
}

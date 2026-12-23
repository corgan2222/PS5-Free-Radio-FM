// Facts about the PS5 at the top of a log, for bug reports: model, firmware, language, free space, uptime, the game
// and the payloads that run beside the radio.
//
// Left out on purpose, because they identify the user or the unit: the serial number, the PSN account (id and name),
// MAC and IP addresses, IDPS and PSID, the user's name. Nothing here reads them.
//
// Everything is read-only and in this process: sysctl, libkernel and a file of the system. The firmware version comes
// through klock.h like every SDK helper. A call that fails gives "unknown". The pure parts above SYSINFO_PURE are
// tested on the host.
#pragma once
#include <stdint.h>
#include <stdio.h>
#include <string.h>
#include <strings.h>

/* The kernel's firmware version, packed BCD (0x12200000), as users know it: "12.20". */
static void sysinfo_fw(uint32_t raw, char *out, size_t cap) {
    if (!raw) snprintf(out, cap, "unknown");
    else snprintf(out, cap, "%x.%02x", (unsigned)(raw >> 24) & 0xFF, (unsigned)(raw >> 16) & 0xFF);
}

/* What the model string says about the series: CFI-1xxx the first model, CFI-2xxx Slim, CFI-7xxx Pro; "" otherwise. */
static const char *sysinfo_series(const char *model) {
    if (strncmp(model, "CFI-", 4)) return "";
    return model[4] == '1' ? "first model" : model[4] == '2' ? "Slim" : model[4] == '7' ? "Pro" : "";
}

/* SCE_SYSTEM_SERVICE_PARAM_ID_LANG as a language code, "unknown" for one outside the table. */
static const char *sysinfo_lang(int sce) {
    static const char *const code[31] = { "ja", "en-US", "fr", "es", "de", "it", "nl", "pt-PT", "ru", "ko", "zh-TW", "zh-CN",
                                          "fi", "sv", "da", "no", "pl", "pt-BR", "en-GB", "tr", "es-419", "ar", "fr-CA", "cs",
                                          "hu", "el", "ro", "th", "vi", "id", "uk" };
    return sce >= 0 && sce < 31 ? code[sce] : "unknown";
}

/* 1 for a process name that is a homebrew payload, as Payload Manager counts them: a file name ending in .elf that
   is no system file, or a payload known to name its process otherwise. */
static int sysinfo_is_payload(const char *name) {
    static const char *const known[] = { "elfldr", "kstuff", "etaHEN", "ps5debug", "websrv", "ftpsrv", "shsrv", "klogsrv", NULL };
    size_t n = strlen(name);
    if (!n || !strncmp(name, "Sce", 3) || !strcmp(name, "mini-syscore.elf") || !strcmp(name, "eboot.bin")) return 0;
    if (n > 4 && !strcasecmp(name + n - 4, ".elf")) return 1;
    for (int i = 0; known[i]; i++) if (!strncasecmp(name, known[i], strlen(known[i]))) return 1;
    return 0;
}

/* The payloads a report asks about first, by a part of the process name. */
#define SYSINFO_SEEN 6
static const char *const SYSINFO_SEEN_NAME[SYSINFO_SEEN] = { "ps5-mvfg", "kstuff", "web server", "FTP server", "etaHEN", "ps5debug" };
/* The bits of SYSINFO_SEEN_NAME a process name matches. */
static unsigned sysinfo_seen(const char *name) {
    static const char *const part[SYSINFO_SEEN] = { "mvfg", "kstuff", "websrv", "ftp", "etahen", "ps5debug" };
    unsigned bits = 0;
    char low[64];
    size_t i = 0;
    for (; name[i] && i < sizeof low - 1; i++) low[i] = (char)(name[i] >= 'A' && name[i] <= 'Z' ? name[i] + 32 : name[i]);
    low[i] = 0;
    for (int k = 0; k < SYSINFO_SEEN; k++) if (strstr(low, part[k])) bits |= 1u << k;
    return bits;
}

/* "contentVersion" of a param.json text ("01.002.001"), 0 when it has none. */
static int sysinfo_app_version(const char *json, char *out, size_t cap) {
    const char *p = strstr(json, "\"contentVersion\"");
    if (!p || !(p = strchr(p + 16, ':')) || !(p = strchr(p, '"'))) return 0;
    size_t n = strcspn(p + 1, "\"\r\n");
    if (!n || p[1 + n] != '"') return 0;
    snprintf(out, cap, "%.*s", (int)n, p + 1);
    return 1;
}

#if !defined SYSINFO_PURE && defined _WIN32
void sysinfo_log(void (*say)(const char *fmt, ...), const char *data, int game_pid);   /* src/pc/system.c */
#elif !defined SYSINFO_PURE
// ---------------- on the PS5 ----------------
#include <stdlib.h>
#include <sys/mount.h>
#include <sys/param.h>
#include <sys/sysctl.h>
#include <sys/time.h>
#include <sys/types.h>
#include <sys/user.h>
#include <time.h>
#include "klock.h"
#include "radio_version.h"

int sceKernelGetHwModelName(char *out);           /* libkernel_sys */
int sceKernelGetSystemSwVersion(void *out);       /* libkernel: 0x28 bytes, the size first, the version text at 8 */
int sceKernelGetAppInfo(int pid, void *out);      /* libkernel: the title id at 0x10 */
int sceSystemServiceParamGetInt(int id, int *value);

/* The game of process pid: its title id ("PPSA38500") and the version its param.json names ("01.002.001"); each
   "unknown" when it cannot be read. */
static void sysinfo_game(int pid, char *id, size_t idcap, char *ver, size_t vcap) {
    static const char *const paths[] = { "/user/appmeta/%s/param.json", "/system_ex/app/%s/sce_sys/param.json" };
    unsigned char app[128];
    memset(app, 0, sizeof app);
    snprintf(id, idcap, "unknown");
    snprintf(ver, vcap, "unknown");
    if (pid <= 0 || sceKernelGetAppInfo(pid, app)) return;
    char t[10];
    memcpy(t, app + 0x10, 9);
    t[9] = 0;
    for (int i = 0; t[i]; i++) if (!((t[i] >= 'A' && t[i] <= 'Z') || (t[i] >= '0' && t[i] <= '9'))) return;
    if (strlen(t) < 4) return;
    snprintf(id, idcap, "%s", t);
    for (int i = 0; i < 2; i++) {
        char path[96];
        snprintf(path, sizeof path, paths[i], t);
        FILE *f = fopen(path, "r");
        char *text = f ? malloc(65536) : NULL;
        size_t n = text ? fread(text, 1, 65535, f) : 0;
        if (f) fclose(f);
        if (text) { text[n] = 0; i += sysinfo_app_version(text, ver, vcap) ? 2 : 0; free(text); }
    }
}

/* The block at the top of the player's log; again with the game's pid once it is found (game_pid > 0), since
   payloads may have been started after the radio. */
static void sysinfo_log(void (*say)(const char *fmt, ...), const char *data, int game_pid) {
    char fw[16], model[128] = "", sw[32] = "unknown";
    if (game_pid <= 0) {
        uint32_t raw = kx_get_fw_version();
        unsigned char v[0x28];
        unsigned int size = sizeof v;
        int lang = -1;
        memset(v, 0, sizeof v);
        memcpy(v, &size, sizeof size);
        if (!sceKernelGetSystemSwVersion(v) && v[8]) snprintf(sw, sizeof sw, "%.*s", 24, (const char *)v + 8);
        if (sceKernelGetHwModelName(model) || !model[0]) snprintf(model, sizeof model, "unknown");
        model[sizeof model - 1] = 0;
        if (sceSystemServiceParamGetInt(1, &lang)) lang = -1;   /* 1: SCE_SYSTEM_SERVICE_PARAM_ID_LANG */
        sysinfo_fw(raw, fw, sizeof fw);
        const char *series = sysinfo_series(model);
        say("sys: Free Radio FM " RADIO_VERSION ", built " __DATE__);
        say("sys: PS5 model %s%s%s%s", model, series[0] ? " (" : "", series, series[0] ? ")" : "");
        say("sys: firmware %s (kernel value 0x%08x), system software %s", fw, (unsigned)raw, sw);
        say("sys: system language %d (%s)", lang, sysinfo_lang(lang));
        struct statfs s;
        if (!statfs(data, &s)) say("sys: data folder %s: %llu MB free of %llu MB", data,
                                   (unsigned long long)(s.f_bavail < 0 ? 0 : s.f_bavail) * s.f_bsize >> 20,
                                   (unsigned long long)s.f_blocks * s.f_bsize >> 20);
        else say("sys: data folder %s: free space unknown", data);
        struct timeval boot;
        size_t bl = sizeof boot;
        int mib[2] = { CTL_KERN, KERN_BOOTTIME };
        long up = !sysctl(mib, 2, &boot, &bl, NULL, 0) && boot.tv_sec > 0 ? (long)(time(NULL) - boot.tv_sec) : -1;
        if (up >= 0) say("sys: uptime %ld h %02ld min", up / 3600, up / 60 % 60);
        else say("sys: uptime unknown");
    } else {
        char id[16], ver[32];
        sysinfo_game(game_pid, id, sizeof id, ver, sizeof ver);
        say("sys: game %s version %s (pid %d)", id, ver, game_pid);
    }
    /* the running payloads: the process table, read once (as game_pid in player.c reads it) */
    int mib[3] = { CTL_KERN, KERN_PROC, KERN_PROC_PROC };
    size_t size = 0;
    unsigned char *buf = NULL;
    if (!sysctl(mib, 3, NULL, &size, NULL, 0) && size) { size += size / 4; buf = malloc(size); }
    if (!buf || sysctl(mib, 3, buf, &size, NULL, 0)) { free(buf); say("sys: payloads unknown"); return; }
    char line[1200];
    int n = 0, o = 0;
    unsigned seen = 0;
    size_t stride = (size_t)((const struct kinfo_proc *)buf)->ki_structsize;
    if (stride < offsetof(struct kinfo_proc, ki_comm) + COMMLEN + 1) stride = 0;
    for (size_t at = 0; stride && at + stride <= size; at += stride) {
        const struct kinfo_proc *p = (const struct kinfo_proc *)(buf + at);
        char name[COMMLEN + 2];
        snprintf(name, sizeof name, "%.*s", COMMLEN, p->ki_comm);
        seen |= sysinfo_seen(name);
        unsigned char app[128];
        memset(app, 0, sizeof app);
        if (!sysinfo_is_payload(name) || (!sceKernelGetAppInfo(p->ki_pid, app) && *(const uint32_t *)app)) continue;   /* an app has an app id */
        if (n++ < 40 && o < (int)sizeof line - 40) o += snprintf(line + o, sizeof line - (size_t)o, "%s%s %d", n > 1 ? ", " : "", name, (int)p->ki_pid);
    }
    free(buf);
    say("sys: payloads (%d%s): %s", n, n > 40 ? ", the first 40" : "", n ? line : "none");
    o = 0;
    for (int k = 0; k < SYSINFO_SEEN; k++) o += snprintf(line + o, sizeof line - (size_t)o, "%s%s %s", k ? ", " : "", SYSINFO_SEEN_NAME[k], seen >> k & 1 ? "yes" : "no");
    say("sys: seen by name: %s", line);
}
#endif

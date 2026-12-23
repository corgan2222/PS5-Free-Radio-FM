// What the player asks the PS5's system for, answered by Windows: the language, the facts at the top of the log, sound
// past the game (on foot), and the parts that have no PC side yet.
#include <mmsystem.h>
#include "../vip/foot_audio.h"
#include "../player/klock.h"
#include "../player/radio_version.h"
#include "../player/sysinfo.h"

void *kx_dlopen(const char *name, int flags) { (void)name; (void)flags; return NULL; }

/* Only the language is asked for (1): Windows' display language as the PS5 numbers them. */
int sceSystemServiceParamGetInt(int id, int *value) {
    wchar_t w[LOCALE_NAME_MAX_LENGTH];
    char mine[LOCALE_NAME_MAX_LENGTH];
    if (id != 1 || !LCIDToLocaleName(GetUserDefaultUILanguage(), w, LOCALE_NAME_MAX_LENGTH, 0)) return -1;
    snprintf(mine, sizeof mine, "%ls", w);
    for (int whole = 1; whole >= 0; whole--)     /* "pt-BR" itself first, then any "pt" */
        for (int i = 0; i < 31; i++) {
            const char *c = sysinfo_lang(i);
            size_t n = strcspn(c, "-");
            if (whole ? !strcasecmp(c, mine) : !strncasecmp(c, mine, n) && (mine[n] == '-' || !mine[n])) { *value = i; return 0; }
        }
    return -1;
}

void sysinfo_log(void (*say)(const char *fmt, ...), const char *data, int game_pid) {
    LONG (WINAPI *version)(OSVERSIONINFOW *) = (void *)GetProcAddress(GetModuleHandleA("ntdll"), "RtlGetVersion");
    OSVERSIONINFOW v = { .dwOSVersionInfoSize = sizeof v };
    int lang = -1;
    (void)data;
    if (game_pid > 0) return;                    /* the player logs the running game itself */
    if (version) version(&v);
    sceSystemServiceParamGetInt(1, &lang);
    say("sys: Free Radio FM " RADIO_VERSION " for PC, built " __DATE__);
    say("sys: Windows %lu.%lu.%lu, language %s", v.dwMajorVersion, v.dwMinorVersion, v.dwBuildNumber, sysinfo_lang(lang));
}

// ---------------- on foot: Windows' own sound output ----------------
#define PACKETS 24
#define PACKET 512
static log_fn L;
static HWAVEOUT g_out;
static WAVEHDR g_head[PACKETS];
static int16_t g_pcm[PACKETS][PACKET * 2];

void foot_audio_init(log_fn log) { L = log; }
int foot_audio_ready(pid_t pid) {
    WAVEFORMATEX f = { WAVE_FORMAT_PCM, 2, 48000, 192000, 4, 16, 0 };
    (void)pid;
    if (g_out) return 1;
    MMRESULT r = waveOutOpen(&g_out, WAVE_MAPPER, &f, 0, 0, CALLBACK_NULL);
    if (r) { g_out = NULL; L("out: Windows gave no sound output (%u): no sound on foot", r); return -1; }
    for (int i = 0; i < PACKETS; i++) {
        g_head[i] = (WAVEHDR){ .lpData = (char *)g_pcm[i], .dwBufferLength = sizeof g_pcm[i] };
        waveOutPrepareHeader(g_out, &g_head[i], sizeof g_head[i]);
        g_head[i].dwFlags |= WHDR_DONE;
    }
    L("out: sound output open");
    return 1;
}
long foot_audio_fill(void) {
    long n = 0;
    if (!g_out) return -1;
    for (int i = 0; i < PACKETS; i++) if (!(*(volatile DWORD *)&g_head[i].dwFlags & WHDR_DONE)) n += (long)g_head[i].dwBufferLength / 4;
    return n;
}
void foot_audio_write(const int16_t *frames, uint32_t n) {
    for (int i = 0; i < PACKETS && n && n <= PACKET; i++) {
        if (!(*(volatile DWORD *)&g_head[i].dwFlags & WHDR_DONE)) continue;
        memcpy(g_pcm[i], frames, n * 4);
        g_head[i].dwBufferLength = n * 4;
        g_head[i].dwFlags &= ~(DWORD)WHDR_DONE;
        if (!waveOutWrite(g_out, &g_head[i], sizeof g_head[i])) return;
        L("out: the sound output is gone, opened again");      /* another device became the default, or it was unplugged */
        waveOutReset(g_out);
        waveOutClose(g_out);
        g_out = NULL;
        return;
    }
}

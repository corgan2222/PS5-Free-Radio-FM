// A notification of the PS5's own kind: a title, a line under it and a picture (the system's
// InteractiveToastTemplateB, shape from the payload SDK's notify sample). libSceNotification is opened on first use;
// where it is missing nothing is shown.
#pragma once
#ifdef _WIN32
int notify_send(const char *title, const char *body, const char *icon);   /* src/pc/notice.c */
#else
#include <dlfcn.h>
#include <stdbool.h>
#include <stdio.h>
#include <time.h>
#include "../player/klock.h"

static size_t notify_json_text(char *out, size_t o, size_t cap, const char *s) {
    for (; *s && o + 3 < cap; s++) {
        unsigned char c = (unsigned char)*s;
        if (c == '"' || c == '\\') { out[o++] = '\\'; out[o++] = (char)c; }
        else if (c >= 0x20) out[o++] = (char)c;
    }
    out[o] = 0;
    return o;
}

/* `icon`: a picture as the system UI names it (/user/data/..., readable by all), or "" for none. Returns 0 when sent. */
static int notify_send(const char *title, const char *body, const char *icon) {
    typedef int (*send_fn)(int user, bool logged, const char *payload);
    static send_fn send;
    static int tried;
    static char p[2048];
    if (!tried) {
        tried = 1;
        void *lib = kx_dlopen("libSceNotification.sprx", RTLD_LAZY);   /* dlopen reads kernel memory (klock.h) */
        if (lib) send = (send_fn)dlsym(lib, "sceNotificationSend");
    }
    if (!send) return -1;
    size_t o = (size_t)snprintf(p, sizeof p, "{\"rawData\":{\"viewTemplateType\":\"InteractiveToastTemplateB\",\"channelType\":\"Downloads\","
                                "\"useCaseId\":\"IDC\",\"toastOverwriteType\":\"No\",\"isImmediate\":true,\"priority\":100,\"viewData\":{");
    if (icon[0]) {
        o += (size_t)snprintf(p + o, sizeof p - o, "\"icon\":{\"type\":\"Url\",\"parameters\":{\"url\":\"");
        o = notify_json_text(p, o, sizeof p - 400, icon);
        o += (size_t)snprintf(p + o, sizeof p - o, "\"}},");
    }
    o += (size_t)snprintf(p + o, sizeof p - o, "\"message\":{\"body\":\"");
    o = notify_json_text(p, o, sizeof p - 300, title);
    o += (size_t)snprintf(p + o, sizeof p - o, "\"},\"subMessage\":{\"body\":\"");
    o = notify_json_text(p, o, sizeof p - 200, body);
    o += (size_t)snprintf(p + o, sizeof p - o, "\"}},\"platformViews\":{\"previewDisabled\":{\"viewData\":{\"message\":{\"body\":\"");
    o = notify_json_text(p, o, sizeof p - 60, title);
    snprintf(p + o, sizeof p - o, "\"}}}}},\"localNotificationId\":\"%ld\"}", (long)time(NULL));
    return send(0xFE, true, p);
}
#endif

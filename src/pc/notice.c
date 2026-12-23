// The radio's messages on the PC: a card at the top right for a few seconds, in place of the PS5's own. The player asks
// for them with the PS5's two calls, notify_send (a new title, with its picture) and sceKernelSendNotificationRequest.
#include "notice.h"
#include "ingame.h"
#include "../vip/notify.h"
#include "../vip/picture.h"

#define SHOW_MS 6000                         /* a track */
#define READ_MS 20000                        /* a message, such as the page's address at the start */
#define FADE_MS 300

static SRWLOCK g_mx = SRWLOCK_INIT;
static struct { char head[256], second[256]; int pic; unsigned version, ms; int fresh; ULONGLONG at; } g_n;
static unsigned char g_pic[PIC_BYTES];

static void show(const char *head, const char *second, const char *icon, unsigned ms) {
    static unsigned char pic[PIC_BYTES];         /* only the player's thread comes here */
    int have = icon[0] && pic_load(icon, pic);
    AcquireSRWLockExclusive(&g_mx);
    snprintf(g_n.head, sizeof g_n.head, "%s", head);
    snprintf(g_n.second, sizeof g_n.second, "%s", second);
    g_n.pic = have;
    if (have) { memcpy(g_pic, pic, sizeof g_pic); g_n.version++; }
    g_n.ms = ms;
    g_n.fresh = 1;                               /* its time starts when it is first drawn: the game may still be loading */
    ReleaseSRWLockExclusive(&g_mx);
}

int notify_send(const char *title, const char *body, const char *icon) {
    show(title, body, strncmp(icon, "/user/", 6) ? icon : icon + 5, SHOW_MS);   /* the PS5's system names /data as /user/data */
    return 0;
}
int sceKernelSendNotificationRequest(int device, void *req, size_t size, int blocking) {
    char head[256], *nl;
    (void)device; (void)size; (void)blocking;
    snprintf(head, sizeof head, "%s", (const char *)req + 45);
    if ((nl = strchr(head, '\n'))) *nl++ = 0;
    show(head, nl ? nl : "", "", READ_MS);
    return 0;
}

static struct vise_text text(const char *t) { return (struct vise_text){ t, strlen(t) }; }

void notice_draw(void *user, const struct vise_draw *d) {
    static uint32_t canvas;
    static unsigned drawn;
    (void)user;
    if (!TryAcquireSRWLockExclusive(&g_mx)) return;
    if (g_n.fresh) { g_n.at = GetTickCount64(); g_n.fresh = 0; }
    ULONGLONG age = GetTickCount64() - g_n.at;
    if (!g_n.at || age >= g_n.ms || d->size < sizeof *d) { ReleaseSRWLockExclusive(&g_mx); return; }
    float s = d->height / 1080, a = 1, w1 = 0, w2 = 0, h;
    if (age < FADE_MS) a = (float)age / FADE_MS;
    if (g_n.ms - age < FADE_MS) a = (float)(g_n.ms - age) / FADE_MS;
    int pic = g_n.pic;
    if (!picture_has(canvas)) canvas = 0;                    /* switched off and on: given back */
    if (pic && !canvas) { canvas = picture_new(d, PIC_SIDE, PIC_SIDE); drawn = g_n.version - 1; }
    if (pic && canvas && drawn != g_n.version && d->update_canvas(d->ctx, canvas, g_pic, sizeof g_pic, PIC_SIDE * 4)) drawn = g_n.version;
    pic = pic && canvas && drawn == g_n.version;
    d->measure_px(d->ctx, text(g_n.head), 24 * s, 1, &w1, &h);
    d->measure_px(d->ctx, text(g_n.second), 19 * s, 0, &w2, &h);
    float left = pic ? 100 * s : 20 * s, tw = w1 > w2 ? w1 : w2;
    if (tw > 460 * s) tw = 460 * s;
    float w = left + tw + 20 * s, x = d->width - w - 40 * s, y = 40 * s;
    d->rect(d->ctx, x, y, w, 88 * s, 0.05f, 0.04f, 0.09f, 0.88f * a, 12 * s);
    if (pic) d->draw_canvas(d->ctx, canvas, x + 12 * s, y + 12 * s, 64 * s, 64 * s, 1, 1, 1, a);
    d->clip(d->ctx, x + left, y, tw, 88 * s);
    d->text_px(d->ctx, x + left, y + (g_n.second[0] ? 16 : 30) * s, text(g_n.head), 24 * s, 1, 1, 1, 1, a, 0);
    d->text_px(d->ctx, x + left, y + 48 * s, text(g_n.second), 19 * s, 0, 0.78f, 0.76f, 0.85f, a, 0);
    d->unclip(d->ctx);
    ReleaseSRWLockExclusive(&g_mx);
}

/* What this plugin uses of the VISE loader's plugin interface (ABI 1.10), declared here by its published layout. Slots
 * it does not use are plain pointers. */
#pragma once
#include <stddef.h>
#include <stdint.h>

struct vise_text { const char *data; size_t len; };
struct vise_handle { uint32_t id, generation; };
struct vise_image { uint32_t size, timestamp; uint64_t base, bytes; struct vise_text build; };
/* Handed to a HUD callback, valid during it only. Pixels from the top left, colours 0..1. */
struct vise_draw {
    uint32_t size;
    void *ctx;
    float width, height;
    void (*rect)(void *ctx, float x, float y, float w, float h, float r, float g, float b, float a, float rounding);
    void *unused1[4];                   /* draw_rect_outline to measure_text */
    void (*text_px)(void *ctx, float x, float y, struct vise_text t, float px, int weight, float r, float g, float b, float a, int align);
    void (*measure_px)(void *ctx, struct vise_text t, float px, int weight, float *w, float *h);
    void *unused2;                      /* draw_rect_gradient */
    void (*clip)(void *ctx, float x, float y, float w, float h);
    void (*unclip)(void *ctx);
    uint32_t (*create_canvas)(void *ctx, uint32_t w, uint32_t h);
    int (*update_canvas)(void *ctx, uint32_t id, const uint8_t *rgba, size_t bytes, uint32_t stride);
    int (*draw_canvas)(void *ctx, uint32_t id, float x, float y, float w, float h, float r, float g, float b, float a);
    void (*destroy_canvas)(void *ctx, uint32_t id);
};
struct vise_native { uint32_t size, argc, retc, flags; uint64_t args[32], rets[4]; };
struct vise_host {
    uint32_t size;
    uint16_t major, minor;
    void *ctx;
    void (*log)(void *ctx, int level, struct vise_text t);
    int (*register_tick)(void *ctx, void (*fn)(void *user, double dt), void *user, struct vise_handle *out);
    int (*unregister_tick)(void *ctx, struct vise_handle h);
    int (*has)(void *ctx, struct vise_text capability, int *out);
    void *unused2[2];                   /* register_ui, unregister_ui */
    int (*native)(void *ctx, uint64_t hash, struct vise_native *call);   /* on the tick's thread only */
    void *unused3;                      /* invoke_interface */
    int (*native_name)(void *ctx, struct vise_text name, uint64_t *out);
    int (*menu_open)(void *ctx, int *out);   /* a menu that takes the keys is open */
    int (*target_image)(void *ctx, struct vise_image *out);
    void *unused4[6];                   /* subscribe_event to script_wait */
    int (*register_hud)(void *ctx, void (*fn)(void *user, const struct vise_draw *d), void *user, struct vise_handle *out);
    int (*unregister_hud)(void *ctx, struct vise_handle h);
};
struct vise_info { uint32_t size; uint16_t major, minor; struct vise_text name, version, author; };
enum { VISE_OK = 0, VISE_INVALID_ARG = 1, VISE_ABI_MISMATCH = 2 };

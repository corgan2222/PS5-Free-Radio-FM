/* The block that the frame-generation mod ps5-mvfg (native/m3b3/fmradio.inc) shares with this radio inside the game.
 *
 * The mod sets the block up at bring-up, only when the folder MVFG_RADIO_DIR exists. It lies in free .bss of the
 * game at a fixed offset from the executable's base. The mod fills in two picture buffers in game memory and writes
 * the pad's buttons on every read. The radio writes the layer part: which buffer holds its picture, where on the
 * screen it goes, and whether its menu is open (then the game gets no buttons).
 *
 * A picture is up to MVFG_TILES_W x MVFG_TILES_H tiles of 128 x 128 texels in the display buffers' tile order:
 * first the colour words (RGBA8 or 2:10:10:10), then one alpha byte per texel. The mod accepts a layer only when
 * col_va names one of its buffers, alpha_va = col_va + MVFG_COL_BYTES, and the tiles fit on the 30 x 17 tile screen. */
#pragma once
#include <stddef.h>
#include <stdint.h>

#define MVFG_BRIDGE_OFF 0xe7c5800u                         /* from the game executable's base */
#define MVFG_RADIO_DIR "/data/gta6-fm"                     /* the mod builds the block only when this folder exists */
#define MVFG_BRIDGE_MAGIC UINT64_C(0x4742444d46365347)     /* the block is set up */
#define MVFG_LAYER_MAGIC UINT64_C(0x5259414c4d465347)      /* the layer fields are valid */

#define MVFG_TILE 128u                                     /* texels per tile side */
#define MVFG_TILE_TEXELS (MVFG_TILE * MVFG_TILE)
#define MVFG_TILES_W 4u                                    /* largest picture: 512 x 1024 texels */
#define MVFG_TILES_H 8u
#define MVFG_SCREEN_TW 30u                                 /* the display buffer in tiles */
#define MVFG_SCREEN_TH 17u
#define MVFG_COL_BYTES (MVFG_TILES_W * MVFG_TILES_H * MVFG_TILE_TEXELS * 4u)
#define MVFG_ALPHA_BYTES (MVFG_TILES_W * MVFG_TILES_H * MVFG_TILE_TEXELS)
#define MVFG_BUF_BYTES (MVFG_COL_BYTES + MVFG_ALPHA_BYTES)  /* one picture buffer: colour, then alpha */

struct mvfg_bridge {
    /* written by the mod */
    uint64_t magic;            /* MVFG_BRIDGE_MAGIC, stored last */
    uint32_t mod_menu_open;    /* 1 while the mod's own menu shows */
    uint32_t pad_buttons;      /* the buttons of all pad handles */
    uint64_t pad_seq;          /* counts the pad reads */
    uint64_t buf_va[2];        /* the two picture buffers, game-process addresses */
    uint64_t buf_bytes;        /* MVFG_BUF_BYTES */
    /* written by the radio */
    uint64_t layer_magic;      /* MVFG_LAYER_MAGIC when the fields below are valid */
    uint32_t tile_x, tile_y;   /* the picture's first tile on the screen */
    uint32_t tiles_w, tiles_h; /* its size in tiles */
    uint64_t col_va;           /* buf_va[0] or buf_va[1] */
    uint64_t alpha_va;         /* col_va + MVFG_COL_BYTES */
    float alpha;               /* not read by the mod; 1.0 */
    uint32_t hdr;              /* 1: 2:10:10:10 words, 0: RGBA8 */
    uint32_t active;           /* 1: blend the layer */
    uint32_t menu_open;        /* 1: the game gets no buttons */
    uint64_t seq;              /* +1 per picture; the mod gives the pad back after a second without a change */
};

/* The mod asserts the size and two offsets; a mismatch here means the two builds no longer agree. */
_Static_assert(sizeof(struct mvfg_bridge) == 112, "mvfg_bridge size");
_Static_assert(offsetof(struct mvfg_bridge, buf_va) == 24 && offsetof(struct mvfg_bridge, buf_bytes) == 40, "mvfg_bridge buffers");
_Static_assert(offsetof(struct mvfg_bridge, layer_magic) == 48, "mvfg_bridge layer start");
_Static_assert(offsetof(struct mvfg_bridge, col_va) == 72 && offsetof(struct mvfg_bridge, active) == 96, "mvfg_bridge layer fields");
_Static_assert(offsetof(struct mvfg_bridge, seq) == 104, "mvfg_bridge seq");
_Static_assert(MVFG_BUF_BYTES == 2621440u, "mvfg_bridge buffer size");

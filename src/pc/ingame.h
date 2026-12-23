/* The menu's way to the game's screen, keys, controller and mouse (ingame.c). The menu itself is the PS5's,
 * src/menu/menu.c; menu_glue.h ties the two together. Buttons are the PS5's bits, as menu.c reads them. */
#pragma once
#include <stddef.h>
#include <stdint.h>
struct vise_host;
struct vise_draw;

/* The plugin's side. */
void ingame_config(const wchar_t *ini);                      /* pc.ini, [menu] key=<Windows' number of the key> */
void ingame_start(const struct vise_host *host);
void ingame_stop(void);                                      /* gives everything back; may be called twice */
void ingame_tick(void);                                      /* the loader's tick */
void ingame_draw(const struct vise_draw *d);
/* The loader has 16 canvases for all plugins together and keeps those of a copy it has replaced, so every one is made and
   given back here. In the HUD callback only. pictures_begin first in it: gives back what an earlier copy left. */
void pictures_begin(const struct vise_draw *d);
uint32_t picture_new(const struct vise_draw *d, uint32_t w, uint32_t h);
void picture_free(const struct vise_draw *d, uint32_t *id);
int picture_has(uint32_t id);                 /* the loader's overlay */
/* The keys the player may change; ingame_key: such a key as the keyboard names it. */
enum { KEY_MENU, KEY_BACK, KEY_FORWARD, KEY_SOURCE, KEY_QUIETER, KEY_LOUDER, KEY_COUNT };
const char *ingame_key(int which);
/* Another key for it, kept in pc.ini: 0 done, 1 this one does not work, 2 + n taken by n, -1 not saved. */
int ingame_key_set(int which, uint32_t vk);
void ingame_keys_reset(void);
/* While on, the next key goes to nobody: ingame_captured tells it once, 0 none yet. */
void ingame_capture(int on);
uint32_t ingame_captured(void);
int ingame_key_op(const char *op, int here, char *out, size_t cap);   /* the web page: "key", "key/<number>" */

/* The radio wheel: open on the player's vehicle (seen within the last 300 ms); the buttons held or tapped since the last
 * call, as pad_events.h wants them; the key pressed in the wheel, as PAD_*. Nothing while the menu is open. */
int ingame_wheel(void);
uint32_t ingame_held(void);
int ingame_wheel_key(void);
void ingame_wheel_draw(const struct vise_draw *d);           /* how far the title is, below the wheel's text */
/* The radio's app on the game's phone was chosen (phone_tile.c, on the tick's thread): the menu shall open. */
void ingame_ask(void);

/* The menu's side. */
enum { INGAME_PS, INGAME_XBOX, INGAME_KEYS };                /* what the player used last */
int ingame_ready(void);
int ingame_device(void);
int ingame_other_menu(void);
uint32_t ingame_buttons(void);
void ingame_picture(const uint32_t *rgba, int w, int h, int menu);   /* premultiplied */
/* The menu wants text: while on, the keyboard types instead of pressing buttons, all but the arrows and the menu's key.
 * What it typed since, one by one: 0 nothing, '\r', '\b', 27 leave, 22 paste, else 1 and the sign in `utf8`. */
void ingame_typing(int on);
int ingame_typed(char utf8[8]);
void ingame_clipboard(char *utf8, size_t cap);               /* one line, control signs as blanks */
void ingame_alive(void);                                     /* the menu still runs: without it the game gets its keys back */
void ingame_hide(void);
/* The menu as a phone of its own, or not; music plays. */
void ingame_look(int phone, int playing);
/* It was opened from the game's phone and stands on that one's screen, as far as is known: then it fills the picture. */
int ingame_on_phone(void);
void ingame_browser(void);                                   /* the web page in Windows' own browser */
/* What the mouse did since the last call; x, y on the menu's picture. 0 when nothing. */
struct ingame_mouse { int x, y, moved, wheel, left, right; };
int ingame_mouse(struct ingame_mouse *m);

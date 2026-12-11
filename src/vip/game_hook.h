#pragma once
#include <sys/types.h>
typedef void (*log_fn)(const char *fmt, ...);
void game_init(log_fn log);
/* Call a few times a second with the game's pid (-1 = no game): installs the radio hook once the game has built its
   radio and keeps the hook pointed at the station. Does nothing when another mod already provides the ring. */
void game_tick(pid_t pid, double now);
/* Where the player stands: 1 = in a vehicle whose radio is on and tuned to our station, 0 = not, -1 = unknown
   (no game, station not set up yet). `on_foot` gets 1 when there is no vehicle. */
int game_heard(int *on_foot);
/* The radios in the world (a car's, a room's) that are switched on and tuned to our station: their addresses into
   `out`, at most `cap`; returns how many, -1 when the game's table cannot be read. Reads only. */
int game_emitters(uint64_t *out, int cap);
void game_emitters_log(void);
#include <stdint.h>
/* Shows `label` ("<folder>~n~<title>") under our station in the radio wheel. Call a few times a second: it writes
   only when the text changed. The wheel reads the text when its selection moves onto the station. */
void game_label(const char *label, int sources, int volume, int lang);   /* sources: how many the wheel can switch between; volume: 0..100; lang: lang.h */
/* Our station in the game's memory, 0 while it is not set up. */
uint64_t game_station(void);
enum { PAD_NONE, PAD_NEXT, PAD_PREV, PAD_FOLDER, PAD_PAUSE, PAD_VOL_DOWN, PAD_VOL_UP };
/* The game's time flags: byte 0 bit 0x04 = slow time (a wheel is open), byte 1 = the game is paused. 0 = unreadable. */
uint32_t game_flags(void);
/* The pad in the radio wheel (pad.c): call every 50 ms; returns PAD_*. */
int pad_poll(pid_t pid, uint64_t station, int heard, long long now_ms);

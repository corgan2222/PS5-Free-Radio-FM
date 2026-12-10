#pragma once
#include <stdint.h>
#include <sys/types.h>
#include "game_hook.h"
void wheel_icon_init(log_fn log);
/* Call about four times a second. pid: the game (<=0 none; a new pid resets everything). station: our station
   object (0 = not set up yet, do nothing). rgba: 128*128*4 bytes, R,G,B,A per pixel, or NULL for "no picture yet".
   version: changes whenever rgba's content changed. Does nothing harmful when called before the game is ready. */
void wheel_icon_tick(pid_t pid, uint64_t station, const unsigned char *rgba, unsigned version);

#pragma once
#include <sys/types.h>
typedef void (*vip_log_fn)(const char *fmt, ...);
void vip_game_init(vip_log_fn log);
/* Call a few times a second with the game's pid (-1 = no game): installs the radio hook once the game has built its
   radio and keeps the hook pointed at the station. Does nothing when another mod already provides the ring. */
void vip_game_tick(pid_t pid, double now);

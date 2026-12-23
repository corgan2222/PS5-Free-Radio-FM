/* The PC's own side of the game code (game.c); what the player calls is declared in src/vip/game_hook.h. */
#pragma once
#include <stdint.h>

/* The game's image is loaded at `base`: from now on the player finds a running game. */
void game_image(uintptr_t base);
int game_running(void);
/* A script listens to the radio's stations, as the radio wheel's does while it is open. */
int game_wheel_listens(void);
/* The station's object, 0 as long as it is not on the wheel. */
uint64_t game_station(void);
/* The wheel's entry of our station shows the UI picture with this key, with 0 the borrowed one. Returns 0 when it is busy or there is no such entry. */
int game_icon(uint64_t key);
/* The wave player's slot as the game made it, and no game any more. */
void game_uninstall(void);

/* The menu on the screen of the phone the player holds (phone_screen.c). The picture is 512 x 1024, opaque RGBA. */
#pragma once
#include <stdint.h>
#define SCREEN_W 512
#define SCREEN_H 1024
int phone_screen_ready(void);                                /* 1 yes, 0 not yet (the first call starts it), -1 never here */
void phone_screen_show(const uint32_t *px);                  /* from now on; NULL: the phone's own again */
uint32_t phone_screen_count(void);                           /* how many pictures of the phone had ours */
void phone_screen_report(char *t, size_t cap);               /* what was seen, for the log */

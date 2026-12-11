// gta6-free-radio-fm.elf: the radio's player and its in-game menu as two threads of one process, the web page built in.
//
// The same sources as the two payloads, each compiled once more as its own translation unit (Makefile, target $(ONE)):
// src/vip/player.c with main renamed player_main, src/menu/menu.c with main renamed menu_main. Both keep talking over
// the player's loopback control port as the two payloads do.
//
//   main thread   the player, as in its own payload. It takes the one-radio lock first (instance.h); once it holds it,
//                 it starts the menu's thread (radio_one_started). When the player ends (a "stop" from a newer copy,
//                 or the lock not won), the process ends and the menu with it.
//   menu thread   the menu, as in its own payload. When it ends (no font, or a newer menu took over through
//                 menu.pid), only that thread ends: the radio plays on without a menu.
//
// Both threads read and write the game's memory, and the SDK's kernel helpers they use for it must never run twice at
// once: every such call takes the lock in src/player/klock.c. Before the process ends, main takes that lock for good,
// so that the menu's thread is not inside such a call when the process goes away.
#include <pthread.h>
#include "klock.h"

int player_main(void);
int menu_main(void);

/* The menu's deepest calls (a cover through stb_image under the list's refresh) need about 35 KB of stack, measured
   with -fstack-usage on 0.68; its picture buffers are static. 1 MB leaves a wide margin and does not rely on the
   PS5's default for a new thread. */
#define MENU_STACK (1024 * 1024)

static void *menu_thread(void *arg) {
    (void)arg;
    menu_main();
    return NULL;
}

/* Called by the player once it holds the one-radio lock and its log is open. Returns 0 when the menu's thread runs. */
int radio_one_started(void) {
    pthread_attr_t at;
    pthread_t t;
    if (pthread_attr_init(&at)) return -1;
    int rc = pthread_attr_setstacksize(&at, MENU_STACK) || pthread_attr_setdetachstate(&at, PTHREAD_CREATE_DETACHED) ||
             pthread_create(&t, &at, menu_thread, NULL);
    pthread_attr_destroy(&at);
    return rc ? -1 : 0;
}

int main(void) {
    int rc = player_main();
    klock_hold();
    return rc;
}

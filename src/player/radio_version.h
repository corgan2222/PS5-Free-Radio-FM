// One version number for the radio player, its web page and the in-game menu.
#pragma once
#define RADIO_VERSION "0.87"
#define RADIO_MAX_STATIONS 128             /* lines of stations.txt: the player, its menu, the directory and the page */
#define RADIO_DATA "/data/gta6-free-radio-fm"   /* everything the radio keeps on the PS5 */
#define RADIO_MENU_CONF RADIO_DATA "/menu.txt"   /* the menu's settings; the player reads its lang= line too */
#ifdef _WIN32
#define RADIO_HOME "PC"                    /* the machine the radio runs on, as texts and the music's sources name it */
#else
#define RADIO_HOME "PS5"
#endif
#ifndef RADIO_CTL_PORT                     /* a test build takes others, to run beside a radio (src/pc/build.sh) */
#define RADIO_WEB_PORT 9180                /* TCP: the web page */
#define RADIO_CTL_PORT 9181                /* UDP, loopback: the player's commands */
#define RADIO_LOCK_PORT 9182               /* UDP, loopback: one player at a time */
#endif
#ifdef RADIO_ONE
#define RADIO_BUILD "one"                  /* gta6-free-radio-fm.elf: player and menu as two threads of one process */
#else
#define RADIO_BUILD "two"                  /* the player and the menu as two payloads */
#endif

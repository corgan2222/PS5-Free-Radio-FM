// One version number for the radio player, its web page and the in-game menu.
#pragma once
#define RADIO_VERSION "0.64"
#define RADIO_MAX_STATIONS 15              /* lines of stations.txt: the player, its menu, the directory and the page */
#define RADIO_DATA "/data/gta6-free-radio-fm"   /* everything the radio keeps on the PS5 */
#define RADIO_MENU_CONF RADIO_DATA "/menu.txt"   /* the menu's settings; the player reads its lang= line too */
#define RADIO_CTL_PORT 9181                /* UDP, loopback: the player's commands */
#define RADIO_LOCK_PORT 9182               /* UDP, loopback: one player at a time */

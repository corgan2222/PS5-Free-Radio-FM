// One version number for the radio player, its web page and the in-game menu.
#pragma once
#define RADIO_VERSION "0.48"
#define RADIO_DATA "/data/gta6-free-radio-fm"   /* everything the radio keeps on the PS5 */
#define RADIO_CTL_PORT 9181                /* UDP: the player's commands */
#define RADIO_LOCK_PORT 9182               /* UDP, loopback: one player at a time */

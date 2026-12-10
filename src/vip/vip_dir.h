// The station directory for the in-game menu: the free community directory radio-browser.info, asked by the player
// (the menu has no network), eight stations a page, most listened first. Adding a station tries it first, as the web
// page's check does, then writes it to <data>/stations.txt and fetches its picture.
#pragma once
#include <stddef.h>
#include "vip_game.h"

#define DIR_PAGE 8
struct dir_row { char name[64], genre[24], cc[4], url[512], icon[512]; int bitrate; };

/* Reads the directory's answer (a JSON array of flat objects) into rows. Returns how many usable stations it held:
   those with an http address and a name. Names are made fit for stations.txt (no leading sign, no = or |). */
int vip_dir_parse(const char *json, struct dir_row *rows, int max);

#ifndef VIP_DIR_NO_NET
/* check: 0 when the address plays, else the reason in why. icon: stores the picture at an address as the station's. */
void vip_dir_init(const char *data_dir, int (*check)(const char *url, char *why, size_t cap),
                  int (*icon)(const char *name, const char *url), vip_log_fn log);
/* Asks for a page in the background: stations with this tag ("" = all) from this offset. */
void vip_dir_find(const char *tag, int offset);
/* "<state> <offset>" and a line "name|genre|country|kbit" per station. State 0 = still asking, 1 = here they are,
   2 = the directory did not answer. Returns the length. */
int vip_dir_found(char *out, size_t cap);
/* Adds station n of the page in the background. */
void vip_dir_add(int n);
/* "0 Checking <name>", "1 Added <name>" or "2 <why not>"; empty before the first add. Returns the length. */
int vip_dir_added(char *out, size_t cap);
/* Station n of the page as an entry "Name=address" to play without adding it. Returns 0 when there is none. */
int vip_dir_entry(int n, char *out, size_t cap);
/* 1 once after stations.txt changed: the player reads its list again. */
int vip_dir_changed(void);
#endif

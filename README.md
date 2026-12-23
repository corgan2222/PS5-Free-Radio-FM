
# GTA VI - Free Radio FM

Your own music on the radio of GTA VI on a jailbroken PS5.<br>
Easy setup without text files, with its own configuration web page and an in-game menu.


<p align="center">
  <a href="https://github.com/corgan2222/PS5-Free-Radio-FM/releases/latest"><img src="https://img.shields.io/badge/Download-ff2d87?style=for-the-badge" alt="Download"></a>
  <a href="https://corgan2222.github.io/PS5-Free-Radio-FM/"><img src="https://img.shields.io/badge/Web%20page%20demo-35e0d0?style=for-the-badge" alt="Web page demo"></a>
  <a href="docs/MANUAL.md"><img src="https://img.shields.io/badge/Manual-ffcf5c?style=for-the-badge" alt="Manual"></a>
  <a href="https://github.com/corgan2222/ps5-payload-manager"><img src="https://img.shields.io/badge/Payload%20Manager%20NG-261a3a?style=for-the-badge" alt="Payload Manager NG"></a>
</p>
<p align="center">
  <a href="https://github.com/corgan2222/PS5-Free-Radio-FM/releases/latest">Download</a> ·
  <a href="https://corgan2222.github.io/PS5-Free-Radio-FM/">Web page demo</a> ·
  <a href="docs/MANUAL.md">Manual</a> ·
  <a href="https://github.com/corgan2222/ps5-payload-manager">Payload Manager NG</a>
</p>

Deutsch: [README_DE.md](README_DE.md)

**Playing on the PC?** The PC version has its own page and downloads: [pc-free-radio-fm](https://github.com/corgan2222/pc-free-radio-fm). Its source code is here, in `src/pc`.

<p align="center">
  <img src="docs/img/menu-strip.png" width="100%" alt="Four views of the in-game menu: SoundCloud, Stations, Music by album, Settings">
</p>

Web page demo: <https://corgan2222.github.io/PS5-Free-Radio-FM/>. It runs with sample data, plays nothing and controls no PS5.

**Contents:** [What it is](#what-it-is) · [Features](#features) · [Requirements](#requirements) · [Installation](#installation) · [More in the manual](#more-in-the-manual) · [Differences from GTA6-FM](#differences-from-gta6-fm) · [Contributors and thanks](#contributors-and-thanks) · [License](#license)

## What it is

Free Radio FM is a payload for a jailbroken PS5. It adds a station of its own to the radio wheel of GTA VI. The station shows the current track and a picture for it. In a vehicle you hear it through the game's radio, on foot through the PS5's audio output.

The music comes from SoundCloud, internet radio, MP3 files on the PS5 or a USB drive, and servers in your network. You set everything up on a web page that the PS5 serves on port 9180. In the game you control the radio with a menu, an overlay and controller buttons.

<p align="center">
  <img src="docs/img/wheel.png" width="60%" alt="The Free Radio FM station in the radio wheel of GTA VI">
</p>

## Features

<table>
<tr>
<td width="50%" valign="top"><b>Sources</b>
<ul><li>SoundCloud <li>Internet radio </li><li>Station directory radio-browser.info</li><li>MP3 from the PS5 and from USB</li> <li>SMB shares</li> <li>Web folders</li> <li>Jellyfin</li> <li>DLNA <li>M3U playlists</li><li>Every source has a browser; you set it up in the game or on the web page</li></ul>
<a href="docs/MANUAL.md#sources">More in the manual</a></td>
<td width="50%" valign="top"><img src="docs/img/web-sources.png" width="100%" alt="The web page: music sources from the PS5, USB, network, web folder, DLNA and Jellyfin"></td>
</tr>
<tr>
<td width="50%" valign="top"><b>In-game menu</b>
<ul><li>L1 + R1 + right opens it over the game</li><li>Tabs Favorites, SoundCloud, Stations, Browse and Music</li><li>Large view with five rows or classic view with seven</li><li>Settings behind OPTIONS</li></ul>
<a href="docs/MANUAL.md#in-the-game">More in the manual</a></td>
<td width="50%" valign="top" align="center"><img src="docs/img/menu-soundcloud.png" width="48%" alt="Menu, large view: SoundCloud"> <img src="docs/img/menu-stations.png" width="48%" alt="Menu, large view: Stations"></td>
</tr>
<tr>
<td width="50%" valign="top"><b>Overlay</b>
<ul><li>When a new track starts, the radio shows the now-playing card</li><li>It stays for seven seconds, large or small</li><li>It takes no buttons away from the game</li></ul>
<a href="docs/MANUAL.md#in-the-game">More in the manual</a></td>
<td width="50%" valign="top"><img src="docs/img/now-playing.png" width="100%" alt="The now-playing card with a SoundCloud track"></td>
</tr>
<tr>
<td width="50%" valign="top"><b>Web page</b>
<ul><li>Runs on the PS5 at <code>http://&lt;PS5-IP&gt;:9180</code></li><li>On air, SoundCloud, Internet radio, Music, Favorites and Logs</li><li>Your own picture for any station, title, album or folder</li><li>20 languages, on a phone too</li></ul>
<a href="docs/MANUAL.md#web-page">More in the manual</a></td>
<td width="50%" valign="top"><img src="docs/img/web-top.png" width="100%" alt="The web page: header and On air"></td>
</tr>
<tr>
<td width="50%" valign="top"><b>Favorites</b>
<ul><li>Tracks and stations from all sources, 500 at most</li><li>Triangle in the menu or the star on the web page</li><li>A source of its own in the radio wheel</li></ul>
<a href="docs/MANUAL.md#favorites">More in the manual</a></td>
<td width="50%" valign="top"><img src="docs/img/web-favorites.png" width="100%" alt="The web page: favorites from all sources"></td>
</tr>
<tr>
<td width="50%" valign="top"><b>Logs</b>
<ul><li>The logs of the last ten starts</li><li>Read, download and copy them on the web page</li><li>The radio replaces passwords and tokens with <code>***</code></li></ul>
<a href="docs/MANUAL.md#logs">More in the manual</a></td>
<td width="50%" valign="top"><img src="docs/img/web-logs.png" width="100%" alt="The web page: Logs"></td>
</tr>
<tr>
<td width="50%" valign="top"><b>Radio wheel</b>
<ul><li>A station of its own with track, source and picture</li><li>R3 changes the source, L2 and R2 the track</li></ul>
<a href="docs/MANUAL.md#in-the-game">More in the manual</a></td>
<td width="50%" valign="top"><b>Radios in rooms</b>
<ul><li>On foot, a radio nearby plays the station</li><li>"When you get out" picks "Pause" or "Keep playing"</li></ul>
<a href="docs/MANUAL.md#radios-in-rooms-and-the-parked-vehicle">More in the manual</a></td>
</tr>
<tr>
<td colspan="2" valign="top"><b>Languages</b>: menu, overlay, radio wheel and notifications in 13 languages, the web page in 20. <a href="docs/MANUAL.md#languages">More in the manual</a></td>
</tr>
</table>

## Requirements

- A jailbroken PS5 with an ELF loader on port 9021. Tested on firmware 12.20.
- GTA VI, `PPSA38500`, game version 01.002.001.
- [ps5-mvfg](https://github.com/Swordpdf/ps5-mvfg) V0.10 or later for the menu and the overlay. Every release contains a build of it. Start it before GTA VI.
- Internet for SoundCloud, internet radio and the station directory, with [nanoDNS](https://github.com/drakmor/nanoDNS) to keep Sony's servers out. Music from the PS5, from USB and from the home network plays without it.

Details: [Requirements in detail](docs/MANUAL.md#requirements-in-detail) and [Internet and nanoDNS](docs/MANUAL.md#internet-and-nanodns).

## Installation

Every release contains these files:

| File | Purpose |
|---|---|
| `gta6-free-radio-fm.elf` | The radio: player, menu and web page in one file |
| `auto-mvfg120_custom_0.10.elf` | ps5-mvfg V0.10 with its auto-launcher, for the menu and the overlay; starts before GTA VI and stays ready for every game start |
| `SHA256SUMS.txt` | The checksums of all files |

For normal use you need `gta6-free-radio-fm.elf` and `auto-mvfg120_custom_0.10.elf`. The web page is built in; you copy nothing else to the PS5.

### With Payload Manager NG

[Payload Manager NG](https://github.com/corgan2222/ps5-payload-manager) runs on the PS5 on port 8084. You download and upload nothing: the radio is in its payload list.


1. Open Payload Manager NG in a browser at `http://<PS5-IP>:8084`.
2. Pick the starter pack "GTAVI - Free Radio FM". It loads ps5-mvfg and the radio and creates the autoload group.
3. Start the group, or let it load when the PS5 starts.
4. Start GTA VI whenever you like. ps5-mvfg waits for the game.

Without the starter pack: install the radio and ps5-mvfg from the group "GTAVI" in the payload list. Then create a group under "Groups" in the "Autoload" tab, ps5-mvfg first, then the radio.

### With itsPLK's Payload Manager

The original [PS5 Payload Manager](https://github.com/itsPLK/ps5-payload-manager) has an autoload list, but no groups.

1. Put `auto-mvfg120_custom_0.10.elf` and `gta6-free-radio-fm.elf` on a USB drive.
2. In the Payload Manager, import both files from the USB drive to the PS5 ("Import Payloads").
3. Open the "Autoload" tab. Add `auto-mvfg120_custom_0.10.elf` first, then `gta6-free-radio-fm.elf`.
4. If ps5-mvfg needs time to start, put a pause between the two entries with "Add Delay".
5. Restart the Payload Manager or the PS5. The list runs every time the Payload Manager starts.
6. Start GTA VI whenever you like. ps5-mvfg waits for the game.

### By hand

1. Send `auto-mvfg120_custom_0.10.elf` to the ELF loader on port 9021, then `gta6-free-radio-fm.elf`, for example with `nc`:

   ```sh
   nc -q 0 192.168.1.50 9021 < auto-mvfg120_custom_0.10.elf
   nc -q 0 192.168.1.50 9021 < gta6-free-radio-fm.elf
   ```

   Replace `192.168.1.50` with the IP address of your PS5. Some versions of `nc` take `-N` instead of `-q 0`. Any other tool that sends payloads works the same way.
2. Start GTA VI whenever you like. ps5-mvfg waits for the game.

### First start

1. The PS5 shows "Free Radio FM … loaded" and "In GTA VI: L1 + R1 + right opens the menu".
2. Open `http://<PS5-IP>:9180` in a browser in the same network. The menu shows the address and a QR code when you press the touchpad. Use the IP address: the page refuses names with a dot such as `ps5.fritz.box` (see [Security](docs/MANUAL.md#security)).
3. Add a SoundCloud profile, a station or a music source.
4. In GTA VI, get into a vehicle and turn the radio wheel to Free Radio FM.

### Update

You send a new release the same way as at installation; Payload Manager NG loads it by itself. More under [Update and stop](docs/MANUAL.md#update-and-stop).

## More in the manual

- [Controls](docs/MANUAL.md#controls): all buttons in a vehicle, at a radio in a room, in the menu and on the web page
- [Files on the PS5](docs/MANUAL.md#files-on-the-ps5), with editing the lists by hand and ports
- [How it works](docs/MANUAL.md#how-it-works)
- [Security](docs/MANUAL.md#security)
- [Logs and troubleshooting](docs/MANUAL.md#logs-and-troubleshooting)
- [Building](docs/MANUAL.md#building)

## Differences from GTA6-FM

[GTA6-FM](https://github.com/mastersword64/GTA6-FM) by mastersword64 has the same goal. Both projects started at the same time, in December 2026.

This code base began in December 2026 as a clone of GTA6-FM v3.0. Before the first release every part taken from it was rewritten: the stream reader, the resampler, the description of the bridge to ps5-mvfg and the in-game audio hook. Unused code was removed. This project contains no code and no text from GTA6-FM. What both share are the facts of the game, such as addresses and memory layout, and the idea.


| | Free Radio FM | GTA6-FM |
|---|---|---|
| Game restart | Keeps running and finds the new game | Ends with the game, must be sent again |
| SceShellUI | Not touched | Injects into it |
| Menu drawing | A copy thread inside the game copies the picture | Writes the picture through the kernel's direct map |
| Station in the radio wheel | Own station with track and picture | Own station |
| Setup | Web page on port 9180 in 20 languages; settings also in the menu | Files in the data folder |
| Network sources | SoundCloud, HTTP and HTTPS streams, SMB, web folders, Jellyfin, DLNA | HTTP streams, M3U |
| Library | Views by folder, artist, album, genre and M3U playlist; shuffle inside a group | Folders and tracks |
| File formats | MP3; AAC only for SoundCloud's HLS streams; Jellyfin converts other formats to MP3 | MP3, FLAC, WAV, OGG |
| Favorites | Yes | Yes |
| Menu languages | 13 ||

Both projects share many ideas, and GTA6-FM can do several things this project cannot. Free Radio FM puts its weight on network sources, on setup in the browser and on surviving game restarts. Pick the project that fits the way you listen.

## Contributors and thanks

- [mastersword64](https://github.com/mastersword64) for [GTA6-FM](https://github.com/mastersword64/GTA6-FM), the starting point of this code base.
- [Swordpdf](https://github.com/Swordpdf) for [ps5-mvfg](https://github.com/Swordpdf/ps5-mvfg) and the memory block it shares with the radio. Every release contains a build of ps5-mvfg V0.10 from its repository.
- John Törnblom for the [PS5 Payload SDK](https://github.com/ps5-payload-dev/sdk).
- ZiZc3 for [VI-Patch](https://github.com/ZiZc3/VI-Patch). Its radio work showed the way to the station in the radio wheel.
- [radio-browser.info](https://www.radio-browser.info/) for the free station directory.
- [gtaradio.net](https://gtaradio.net/) for the streams of the GTA radio stations.
- The authors of the libraries below.

## License

Free Radio FM is licensed under GPL-3.0-or-later. The text is in [LICENSE](LICENSE).

Third-party parts:

| Part | License | Author | Where |
|---|---|---|---|
| dr_mp3 | Public domain (Unlicense) or MIT-0 | David Reid | `src/third_party/dr_mp3.h` |
| stb_image, stb_truetype | MIT or public domain (Unlicense) | Sean Barrett | `src/third_party/stb_image.h`, `src/third_party/stb_truetype.h` |
| FAAD2 | GPL-2.0-or-later | FAAD2 authors | `src/third_party/faad2`, license in `COPYING` |
| libsmb2 | LGPL-2.1-or-later | Ronnie Sahlberg | `src/third_party/libsmb2`, license in `COPYING` and `LICENCE-LGPL-2.1.txt` |
| MinHook 1.3.3 (PC) | BSD-2-Clause | Tsuda Kageyu, Vyacheslav Patkov | `src/third_party/minhook`, license in `LICENSE.txt` |
| CA certificates | MPL-2.0 | Mozilla, as provided by curl | `src/player/cacert_pem.h` |
| Roboto Medium | Apache-2.0 | Google | `assets/Roboto-Medium.ttf`, notice in `assets/Roboto-LICENSE.txt`; embedded into the menu at build time |
| libcurl | curl license | Daniel Stenberg and contributors | linked from the SDK |
| mbedTLS | Apache-2.0 or GPL-2.0-or-later | The Mbed TLS contributors | linked from the SDK |
| PS5 Payload SDK | GPL-3.0-or-later, BSD for `include/freebsd` | John Törnblom | linked runtime and headers |

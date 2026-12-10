# Free Radio FM

Your own music on the in-game radio of GTA VI on a jailbroken PS5.

<p align="center">
  <img src="docs/img/wheel.png" width="32%" alt="The Free Radio FM station in the radio wheel">
  <img src="docs/img/menu-music.png" width="32%" alt="The Music tab of the in-game menu">
  <img src="docs/img/now-playing.png" width="32%" alt="The now-playing card">
</p>
<p align="center">
  <img src="docs/img/web-on-air.png" width="32%" alt="The web page: on air">
  <img src="docs/img/web-music.png" width="32%" alt="The web page: music sources">
  <img src="docs/img/menu-settings.png" width="32%" alt="The settings in the in-game menu">
</p>

Live demo of the web page: <https://corgan2222.github.io/ps5-GTA6-free-radio-FM/> (demo with sample data, it does not control a PS5).

## What it is

Free Radio FM is a payload for a jailbroken PS5. It adds a station of its own to the radio wheel of GTA VI. The station shows the title that plays and a cover picture. In a vehicle you hear it through the game's own radio. On foot it plays through the PS5's audio output.

The music comes from SoundCloud profiles, internet radio, MP3 files on the PS5 or a USB drive, and servers in your network. You set it up on a web page that the PS5 serves on port 9180. In the game an overlay menu, a now-playing card and controller shortcuts control it.

Tested with GTA VI PPSA38500, game version 01.002.001, on firmware 12.20.

## Features

### Sources

| Source | What it plays |
|---|---|
| SoundCloud | A profile's tracks, reposts and playlists |
| Internet radio | MP3 streams, `.m3u` and `.pls` addresses |
| Station directory | Stations from radio-browser.info, by 16 genres and by country |
| Local files | MP3 files in `/data/gta6-free-radio-fm/music` and `/mnt/usb0..7/music` |
| SMB | Network shares, with a share browser on the web page, user and password |
| Web folder | The MP3 files linked from a server's index page |
| Jellyfin | Sign-in with user and password or with Quick Connect; only a token is stored |
| DLNA | UPnP media servers in the LAN |
| Playlists | `.m3u` files in the music folders |

### Library

- Views: All, Folders, Artists, Albums, Genres, Playlists. They come from Jellyfin and DLNA metadata and from ID3 tags.
- Covers: the picture inside an MP3, a picture in its folder, album pictures from the server.
- Shuffle stays inside the group you started from, for example one album.
- After a restart it starts with what played last.

### Control

- Web page on port 9180. The in-game menu shows its address as a QR code.
- In-game menu: L1 + R1 + right. Tabs SoundCloud, Stations, Browse and Music. Settings behind OPTIONS.
- A now-playing card when a new title starts.
- Controller shortcuts in the game, see the table below.
- An optional PS5 notification for every new title.

| Keys | Where | Action |
|---|---|---|
| L1 + R1 + right | anywhere | Open or close the menu |
| R3 or L3 + D-pad right | while our station plays | Next title |
| R3 or L3 + D-pad left | while our station plays | Previous title |
| R3 or L3 + D-pad down | while our station plays | Pause or resume |
| R2 / L2 | radio wheel on our station | Next or previous entry |
| L3 | radio wheel on our station | Next folder |

Inside the menu: up and down move, left and right turn a page, L1 and R1 switch tabs, cross plays, triangle pauses, L2 and R2 change the volume, square shows the QR code, circle closes.

## Free Radio FM and GTA6-FM

[GTA6-FM](https://github.com/mastersword64/GTA6-FM) by mastersword64 has the same goal. Both projects grew at the same time, in December 2026.

This code base started from a clone of GTA6-FM v3.0 and was then rebuilt. The player, the station in the radio wheel, the audio path on foot, the menu, the web page and all network sources are new code. Parts of GTA6-FM remain: parts of the HTTP and MP3 stream reader (`src/player/stream.c`, largely rewritten), the layout of the shared bridge header (`fm_bridge.h`), the resampler header (`resample.h`) and the embedded Roboto font.

<!-- PROVENANCE: exact file list and share to be filled in from the review -->

| | Free Radio FM | GTA6-FM |
|---|---|---|
| Game restart | Keeps running and finds the new game | Ends with the game, must be sent again |
| SceShellUI | Not touched | Injects into it |
| Menu drawing | A copy thread inside the game copies the picture | Writes the picture through the kernel's direct map |
| Station in the wheel | Own station with title and picture, next to ps5-mvfg | Custom station |
| Setup | Web page on port 9180 | Files in the data folder |
| Network sources | SoundCloud, HTTPS, SMB, web folders, Jellyfin, DLNA, M3U | HTTP streams, M3U |
| Library | Categories, shuffle scope | Folders and tracks |
| File formats | MP3; Jellyfin transcodes other formats to MP3 | MP3, FLAC, WAV, OGG |
| Themes for the overlay | No | Yes |
| Favourites | No | Yes |
| Configurable button map | No | Yes |
| Loudness normalisation | No | Yes |
| Menu without ps5-mvfg | No | Text menu |

Both projects share many ideas, and GTA6-FM does several things this project does not. Free Radio FM puts its weight on network sources, on setup through a browser and on staying alive across game restarts. Pick the one that fits how you listen.

## Install

### Requirements

- A jailbroken PS5 with an ELF loader. Tested on firmware 12.20.
- GTA VI, PPSA38500, game version 01.002.001.
- For the in-game menu and the now-playing card: [ps5-mvfg](https://github.com/Swordpdf/ps5-mvfg) V0.10 or later. It provides a shared block, the `fm_bridge`, into which a guest may draw one layer. ps5-mvfg has requirements of its own, such as `Lossless.dll`; see its README. Without ps5-mvfg the player, the station in the wheel and the web page still work.

### Option A: one file

> Planned for the first release. Today the radio is two payloads, `gta6-free-radio-fm-player.elf` and `gta6-free-radio-fm-menu.elf`, sent one after the other. The release joins them into one file.

1. Start ps5-mvfg.
2. Start GTA VI within two minutes.
3. Send `gta6-free-radio-fm.elf` to the ELF loader on port 9021, or start it from a payload manager.

The radio may start before or after the game. It waits for the game and for ps5-mvfg, and it finds a restarted game by itself.

### Option B: autoload group

> Planned as the recommended setup.

Put ps5-mvfg's resident auto-launcher and `gta6-free-radio-fm.elf` into one autoload group of a payload manager. The auto-launcher removes the two-minute window, so you can start the game whenever you like.

### First steps

1. Open `http://<your-PS5>:9180` in a browser in the same network. The menu shows the address and a QR code behind square.
2. Add a SoundCloud profile, a station, or a music source.
3. Get into a vehicle in GTA VI and turn the radio wheel to Free Radio FM.

### Where files live

Everything lives under `/data/gta6-free-radio-fm/` on the PS5.

| Path | Content |
|---|---|
| `stations.txt` | Stations, one per line: `Name|Genre=address` |
| `soundcloud.txt` | SoundCloud profile addresses |
| `soundcloud.list`, `covers/` | The synced SoundCloud tracks and their pictures |
| `icons/` | Station pictures |
| `music/` | Your MP3 files; `/mnt/usb0..7/music` on USB drives is read too |
| `network.txt` | Network sources with user and password, or the Jellyfin token |
| `network.list`, `mcovers/`, `tags.cache` | The result of the last network scan |
| `vipradio.txt` | Settings, volume and what played last |
| `vipradio.log`, `radiomenu.log` | Logs |

The player also creates the empty folder `/data/gta6-fm`. ps5-mvfg builds its `fm_bridge` only when that folder exists.

| Port | Protocol | Use |
|---|---|---|
| 9180 | TCP | Web page |
| 9181 | UDP | Control port of the player |
| 9182 | UDP, loopback | Lock: one player at a time |

## How it works

```mermaid
flowchart LR
    subgraph Sources
        SC[SoundCloud]
        RAD[Internet radio]
        LOC[MP3 on PS5 / USB]
        NET[SMB, web folder,<br/>Jellyfin, DLNA]
    end
    subgraph Payload["Payload process on the PS5"]
        PL[Player<br/>decode MP3 / AAC<br/>resample to 48 kHz]
        CTL[Control port<br/>UDP 9181]
        WEB[Web page<br/>TCP 9180]
        MENU[Menu]
    end
    subgraph Game["GTA VI process"]
        RING[Radio ring<br/>played by the game's mixer]
        OUT[Audio thread<br/>sound on foot]
        COPY[Copy thread]
        LAYER[ps5-mvfg layer]
    end
    SC --> PL
    RAD --> PL
    LOC --> PL
    NET --> PL
    PL --> RING
    PL --> OUT
    WEB --> CTL
    MENU --> CTL
    CTL --> PL
    MENU --> COPY
    COPY --> LAYER
```

The payload runs as its own process on the PS5. It reads and writes the game's memory with the kernel primitives of the jailbreak.

It places small pieces of code in unused padding of the game's code. With them it turns a hidden radio station of the game into its own:

- an audio ring that the game's own mixer plays,
- the text that the wheel shows under the station,
- the picture of the station in the wheel,
- an audio thread inside the game that plays through the PS5's output while you are on foot,
- a copy thread that copies the menu picture into ps5-mvfg's layer.

The payload decodes MP3 itself with dr_mp3, and AAC with FAAD2. It resamples to 48 kHz and fills the ring. libcurl with mbedTLS fetches HTTP and HTTPS. libsmb2 reads SMB shares. The web server and the control port are plain sockets.

The menu never writes through the kernel's direct map. It writes its picture into a buffer on the game's heap. The copy thread inside the game moves it into the graphics buffer of ps5-mvfg.

## Security notes

What the payload does to the PS5 and the game:

- It reads and writes the memory of the game process through the jailbreak's kernel access.
- It writes code into unused padding of the game's code in memory.
- It writes nothing to the game's files on disk. After a restart of the game or the PS5 the changes are gone.

The network side:

- The web page (TCP 9180) and the control port (UDP 9181) have no authentication. They listen on the whole LAN. Anyone in your network can control the radio and add sources.
- SMB user names and passwords and the Jellyfin token are stored in plain text in `/data/gta6-free-radio-fm/network.txt`. Anything with file access to the PS5 can read them, for example an FTP payload. Use a read-only account for your shares.

Online play: the payload changes the running game. Using it online is at your own risk, as with any jailbreak tool.

<!-- SECURITY: add findings from the review -->

## Logs and troubleshooting

<!-- LOGNAMES -->

The player writes `/data/gta6-free-radio-fm/vipradio.log`. The menu writes `/data/gta6-free-radio-fm/radiomenu.log`. Both are rewritten on every start, one line per step.

| Line | Meaning |
|---|---|
| `no ps5-mvfg bridge of the expected kind in this game ... the menu stays closed` | ps5-mvfg is not running, is older than V0.10, or did not build its bridge. The player and the station still work. |
| `game: ps5-mvfg is still loading, the radio waits for it (five minutes at most)` | ps5-mvfg and the radio use the same free code area. The radio waits until ps5-mvfg has loaded its module. |
| `web: could not start` | The web page could not open TCP port 9180. |

Common problems:

- **The menu does not open.** ps5-mvfg is missing, too old, or was started after the game. Start ps5-mvfg first, then the game within two minutes, or use its auto-launcher.
- **No internet sources play.** Many jailbreak setups block the PS5's DNS to keep it offline. The player resolves names itself through DNS over HTTPS. If your network blocks that too, internet sources fail while local files still play.
- **SMB access denied.** Check user, password and share name on the web page. Test the account from another computer first.

## Building

You need the [PS5 Payload SDK](https://github.com/ps5-payload-dev/sdk). A Docker image with the SDK installed is the easiest way. Set `PS5_PAYLOAD_SDK` to its folder.

```sh
docker run --rm -v "$PWD:/src" -w /src -e PS5_PAYLOAD_SDK=/opt/ps5-payload-sdk <sdk-image> \
    make gta6-free-radio-fm-player.elf gta6-free-radio-fm-menu.elf
```

The host tests are small C programs and Python checks in `tests/`. Each file names its build line at the top. Examples, from the repository root:

```sh
cc -Isrc/player -o shuffle_test tests/shuffle_test.c && ./shuffle_test
cc -Isrc/player -o m3u_test tests/m3u_test.c && ./m3u_test
cc -Isrc/player -o music_test tests/music_test.c && ./music_test
cc -Isrc/player -o web_test tests/web_test.c src/player/web.c tests/sc_stub.c -lpthread && ./web_test "$(mktemp -d)"
python3 tests/rm_cave_check.py      # needs objdump from binutils
```

`tests/host.sh` builds the stream test with AddressSanitizer and UndefinedBehaviorSanitizer. It needs clang and the libcurl headers.

## Credits

- [mastersword64](https://github.com/mastersword64) for [GTA6-FM](https://github.com/mastersword64/GTA6-FM), the starting point of this code base.
- [Swordpdf](https://github.com/Swordpdf) for [ps5-mvfg](https://github.com/Swordpdf/ps5-mvfg) and its `fm_bridge`.
- John Törnblom for the [PS5 Payload SDK](https://github.com/ps5-payload-dev/sdk).
- ZiZc3 for [VI-Patch](https://github.com/ZiZc3/VI-Patch). Its radio work showed the way for the station in the wheel.
- [radio-browser.info](https://www.radio-browser.info/) for the free station directory.
- The authors of the libraries listed below.

## License

The license of this project is not decided yet.


GTA6-FM, the project this code base started from, states only "Provided as-is for educational and personal use on jailbroken PS5 consoles". It names no open-source license.

Third-party parts:

| Part | License | Author | Where |
|---|---|---|---|
| dr_mp3 | Public domain or MIT-0 | David Reid | `src/third_party/dr_mp3.h` |
| stb_image, stb_truetype | Public domain or MIT | Sean Barrett | `src/third_party/` |
| FAAD2 | GPL-2.0-or-later | FAAD2 authors | `src/third_party/faad2` |
| libsmb2 | LGPL-2.1-or-later | Ronnie Sahlberg | `src/third_party/libsmb2` |
| libcurl | curl license | Daniel Stenberg and contributors | linked from the SDK |
| mbedTLS | Apache-2.0 or GPL-2.0-or-later | The Mbed TLS contributors | linked from the SDK |
| PS5 Payload SDK | GPL-3.0-or-later, BSD for `include/freebsd` | John Törnblom | linked runtime and headers |
| Roboto font | Apache-2.0 | Google | `src/player/font_roboto.h` |

FAAD2 is linked into the player. A binary that links FAAD2 must be distributed under GPL terms. The PS5 Payload SDK states GPL-3.0-or-later for its own files unless a file says otherwise. Both affect the license of the released ELF.

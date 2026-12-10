# Free Radio FM

Your own music on the in-game radio of GTA VI on a jailbroken PS5.

<p align="center">
  <img src="docs/img/menu-strip.png" width="100%" alt="Four panels of the in-game menu: SoundCloud, stations, Music by album, settings">
</p>
<p align="center">
  <img src="docs/img/now-playing.png" width="49%" alt="The now-playing card">
  <img src="docs/img/web-on-air.png" width="49%" alt="The web page: on air">
</p>


Demo of the web page: <https://corgan2222.github.io/ps5-GTA6-free-radio-FM/>. It runs with sample data, plays nothing and controls no PS5.

## What it is

Free Radio FM is a payload for a jailbroken PS5. It adds a station of its own to the radio wheel of GTA VI. The station shows the title that plays and a cover picture. In a vehicle you hear it through the game's own radio. On foot it plays through the PS5's audio output.

The music comes from SoundCloud profiles, internet radio, MP3 files on the PS5 or a USB drive, and servers in your network. You set it up on a web page that the PS5 serves on port 9180. In the game an overlay menu, a now-playing card and controller shortcuts control it.

Tested with GTA VI PPSA38500, game version 01.002.001, on firmware 12.20.

## Features

### Sources

| Source | What it plays |
|---|---|
| SoundCloud | A profile's tracks, reposts and playlists |
| Internet radio | MP3 streams, also behind `.m3u` and `.pls` addresses |
| Station directory | Stations from radio-browser.info, by 16 genres and by country |
| Local files | MP3 files in `/data/gta6-free-radio-fm/music` and `/mnt/usb0..7/music` |
| SMB | Network shares, with a share browser on the web page, user and password |
| Web folder | The MP3 files linked from a server's index page |
| Jellyfin | Sign-in with user and password or with Quick Connect; only a token is stored |
| DLNA | UPnP media servers in the LAN |
| Playlists | `.m3u` files in the music folders |

### Library

- Views: All, Folders, Artists, Albums, Genres, Playlists. They come from Jellyfin and DLNA metadata, from ID3 tags and from `.m3u` files.
- Covers: the picture inside an MP3, a picture in its folder, album pictures from the server.
- Shuffle for SoundCloud and Music. It stays inside the group you started from, for example one album.
- After a restart it starts with what played last.

### Control

- Web page on port 9180, in 20 languages. The in-game menu shows its address as a QR code.
- In-game menu: L1 + R1 + right. Tabs SoundCloud, Stations, Browse and Music. Settings behind OPTIONS: both volumes, what happens when you get out, the PS5 notification, shuffle.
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

Inside the menu:

| Key | Action |
|---|---|
| Up, down | Move; up on the first entry reaches the tab row |
| Left, right | Turn a page |
| L1, R1 | Other tab |
| Cross | Play; in Browse open a genre or add a station; in a grouped Music view open a group |
| Triangle | Pause or resume |
| Circle | Close, or back from a group or a directory page |
| Square | The web page's address as a QR code. Stations: press twice to remove the marked station. Browse: listen to a station without adding it. Music: the next view |
| L2, R2 | Volume down, up |
| OPTIONS | Settings |

## Screenshots

| | |
|---|---|
| ![SoundCloud tab](docs/img/menu-soundcloud.png) | ![Browse: stations of one genre](docs/img/menu-browse-results.png) |
| ![Music by album, one album open](docs/img/menu-music-album.png) | ![The web page's address as a QR code](docs/img/menu-phone.png) |

| | |
|---|---|
| ![The web page: internet radio and the directory](docs/img/web-stations.png) | ![The web page: music sources and a reading in progress](docs/img/web-sources.png) |
| ![The web page: Jellyfin Quick Connect](docs/img/web-add-jellyfin.png) | ![The web page in Arabic](docs/img/web-lang-ar-phone.png) |

All pictures, with what each shows: [docs/SCREENSHOTS.md](docs/SCREENSHOTS.md). They are made with sample data, see [Building](#building).

## Free Radio FM and GTA6-FM

[GTA6-FM](https://github.com/mastersword64/GTA6-FM) by mastersword64 has the same goal. Both projects grew at the same time, in December 2026.

This code base was started from a clone of GTA6-FM v3.0 in December 2026. Before the first public release every part taken from it was written anew: the stream reader, the resampler, the description of the mod's bridge and the in-game audio hook. Its unused code was removed. A check in the repository, `tools/check_no_foreign.py`, runs in CI. It compares every file with the clone's starting commit. It fails when a file path of that commit is still present, apart from `README.md`, `.gitignore`, `Makefile` and the third-party libraries. It also fails when a non-trivial line of the old stream reader, resampler or bridge header appears in any file.

What the two still have in common are facts of the game, such as addresses and memory layouts, and the idea.

| | Free Radio FM | GTA6-FM |
|---|---|---|
| Game restart | Keeps running and finds the new game | Ends with the game, must be sent again |
| SceShellUI | Not touched | Injects into it |
| Menu drawing | A copy thread inside the game copies the picture | Writes the picture through the kernel's direct map |
| Station in the wheel | Own station with title and picture, next to ps5-mvfg | Custom station |
| Setup | Web page on port 9180 in 20 languages; settings also in the in-game menu | Files in the data folder |
| Network sources | SoundCloud, HTTP and HTTPS streams, SMB, web folders, Jellyfin, DLNA | HTTP streams, M3U |
| Library | Views by folder, artist, album, genre and M3U playlist; shuffle inside a group | Folders and tracks |
| File formats | MP3; AAC only for SoundCloud's HLS streams; Jellyfin transcodes other formats to MP3 | MP3, FLAC, WAV, OGG |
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
- For the in-game menu and the now-playing card: [ps5-mvfg](https://github.com/Swordpdf/ps5-mvfg) V0.10 or later. It shares a block in the game's memory into which a guest may draw one layer. ps5-mvfg has requirements of its own, such as `Lossless.dll`; see its README. Without ps5-mvfg the player, the station in the wheel and the web page still work.

### Today: two payloads and the page

The radio is two payloads today: `gta6-free-radio-fm-player.elf` and `gta6-free-radio-fm-menu.elf`. The web page is a file of its own.

1. Copy `web/index.html` to `/data/gta6-free-radio-fm/web/index.html` on the PS5, for example with an FTP payload. Without it the page answers "page file missing".
2. Start ps5-mvfg.
3. Start GTA VI within two minutes.
4. Send `gta6-free-radio-fm-player.elf`, then `gta6-free-radio-fm-menu.elf` to the ELF loader on port 9021, or start them from a payload manager.

The radio may start before or after the game. It waits for the game and for ps5-mvfg, and it finds a restarted game by itself.

### Option A: one file

> Planned for the first release. The release joins the two payloads into one file, `gta6-free-radio-fm.elf`. It is not built yet.

1. Start ps5-mvfg.
2. Start GTA VI within two minutes.
3. Send `gta6-free-radio-fm.elf` to the ELF loader on port 9021, or start it from a payload manager.

### Option B: autoload group

> Planned as the recommended setup.

Put ps5-mvfg's resident auto-launcher and `gta6-free-radio-fm.elf` into one autoload group of a payload manager. The auto-launcher removes the two-minute window, so you can start the game whenever you like.

### First steps

1. Open `http://<IP address of your PS5>:9180` in a browser in the same network. The menu shows the address and a QR code behind square. Use the IP address: the page refuses names with a dot, such as `ps5.fritz.box` (see [Security notes](#security-notes)).
2. Add a SoundCloud profile, a station, or a music source.
3. Get into a vehicle in GTA VI and turn the radio wheel to Free Radio FM.

### Where files live

Everything lives under `/data/gta6-free-radio-fm/` on the PS5.

| Path | Content |
|---|---|
| `web/index.html` | The web page |
| `stations.txt` | Stations, one per line: `Name|Genre=address` |
| `soundcloud.txt` | SoundCloud profile addresses |
| `soundcloud.list`, `soundcloud.dates`, `covers/` | The synced SoundCloud tracks, their dates and pictures |
| `icons/`, `dircache/` | Station pictures; the logos of the directory page the menu shows |
| `music/` | Your MP3 files and `.m3u` playlists; `/mnt/usb0..7/music` on USB drives is read too |
| `music.list` | The music library as the web page reads it |
| `network.txt` | Network sources with user and password, or the Jellyfin token |
| `network.list`, `mcovers/`, `tags.cache` | The result of the last network scan |
| `settings.txt` | Settings, volume and what played last |
| `player.log`, `menu.log` | Logs |

The player also creates the empty folder `/data/gta6-fm`. ps5-mvfg sets up its shared block only when that folder exists.

| Port | Protocol | Listens on | Use |
|---|---|---|---|
| 9180 | TCP | all interfaces | Web page |
| 9181 | UDP | 127.0.0.1 | Control port of the player |
| 9182 | UDP | 127.0.0.1 | Lock: one player at a time |

## How it works

```mermaid
flowchart LR
    subgraph Sources
        SC[SoundCloud]
        RAD[Internet radio]
        LOC[MP3 on PS5 / USB]
        NET[SMB, web folder,<br/>Jellyfin, DLNA]
    end
    BROWSER[Browser in the LAN]
    subgraph Player["Player payload"]
        OPEN[Opener thread<br/>playlist, SoundCloud, TLS]
        PL[Player<br/>decode MP3 / AAC<br/>resample to 48 kHz]
        CTL[Control port<br/>UDP 127.0.0.1:9181]
        WEB[Web server<br/>TCP 9180]
    end
    subgraph Menu["Menu payload"]
        MENU[Menu<br/>draws the picture]
    end
    subgraph Game["GTA VI process"]
        RING[Radio ring<br/>played by the game's mixer]
        OUT[Audio thread<br/>sound on foot]
        COPY[Copy thread]
        LAYER[ps5-mvfg layer]
    end
    SC --> OPEN
    RAD --> OPEN
    LOC --> OPEN
    NET --> OPEN
    OPEN --> PL
    PL --> RING
    PL --> OUT
    BROWSER --> WEB
    WEB --> CTL
    MENU --> CTL
    CTL --> PL
    MENU --> COPY
    COPY --> LAYER
```

The player and the menu are two payloads, each a process of its own on the PS5. They read and write the game's memory with the kernel primitives of the jailbreak.

The player places small pieces of code in unused padding of the game's code. With them it turns a hidden radio station of the game into its own:

- an audio ring that the game's own mixer plays,
- the text that the wheel shows under the station,
- the picture of the station in the wheel,
- an audio thread inside the game that plays through the PS5's output while you are on foot.

Opening an address can take up to a minute: a playlist, SoundCloud, TLS, the first audio. A thread of its own does it, so the player keeps answering commands, reading the pad and following the game meanwhile. The player decodes MP3 itself with dr_mp3, and SoundCloud's AAC streams with FAAD2. It resamples to 48 kHz and fills the ring. libcurl with mbedTLS fetches HTTP and HTTPS. libsmb2 reads SMB shares. The web server and the control port are plain sockets; the web server asks the player over the control port like the menu does.

The menu never writes through the kernel's direct map. It writes its picture into a buffer on the game's heap. A copy thread inside the game moves it into the graphics buffer of ps5-mvfg.

## Security notes

What the payloads do to the PS5 and the game:

- They read and write the memory of the game process through the jailbreak's kernel access.
- The player writes code into unused padding of the game's code in memory.
- They write nothing to the game's files on disk. After a restart of the game or the PS5 the changes are gone.

The network side:

- The control port UDP 9181 is bound to 127.0.0.1, so only programs on the PS5 itself (the web server and the in-game menu) can send it commands.
- The web page on TCP 9180 answers only requests whose Host header is an IP address, a name without a dot, `localhost` or a name under `.local`. This stops a foreign web site from reading answers through DNS rebinding.
- Every POST must carry the header `X-Free-Radio: 1`. A page of another site cannot add it without a CORS preflight, and this server never answers one.

The web page has no sign-in. Anyone on the same LAN who can reach port 9180 can:

- read everything the page shows: what plays, the stations, the SoundCloud profiles, the music library and the added sources (without their passwords),
- replace the stations and the SoundCloud profiles,
- add network sources, remove them and start a scan,
- store pictures for stations,
- make the PS5 fetch addresses it is given, including addresses inside the LAN: a new station is tried, a station picture is fetched, a web folder is read, a share or a Jellyfin or DLNA server is asked,
- control playback: play, pause, skip, volume, settings.

SMB user names and passwords and the Jellyfin token lie in plain text on the PS5: in `network.txt`, and the token also in the stream addresses in `network.list`. Anything with file access to the PS5 can read them, for example an FTP payload.

Use the radio in a trusted home network only. Give your shares a read-only account. Open the page by the PS5's IP address: a router name with a dot such as `ps5.fritz.box` is refused.

Online play: the payloads change the running game. Using them online is at your own risk, as with any jailbreak tool.

## Logs and troubleshooting

The player writes `/data/gta6-free-radio-fm/player.log`. The menu writes `/data/gta6-free-radio-fm/menu.log`. Both are rewritten on every start, one line per step.

| Line | Meaning |
|---|---|
| `no ps5-mvfg bridge of the expected kind in this game ... the menu stays closed` (`menu.log`) | ps5-mvfg is not running, is older than V0.10, or did not set up its shared block. The player and the station still work. |
| `game: ps5-mvfg is still loading, the radio waits for it (five minutes at most)` (`player.log`) | ps5-mvfg and the radio use the same free code area. The radio waits until ps5-mvfg has loaded its module. |
| `web: could not start` (`player.log`) | The web page could not open TCP port 9180. |

Common problems:

- **The menu does not open.** ps5-mvfg is missing, too old, or was started after the game. Start ps5-mvfg first, then the game within two minutes, or use its auto-launcher.
- **The web page says "unknown host name".** You opened it by a name with a dot. Use the PS5's IP address.
- **The web page says "page file missing".** `web/index.html` is not in the data folder, see [Install](#install).
- **No internet sources play.** Many jailbreak setups block the PS5's DNS to keep it offline. The player looks up public names itself through DNS over HTTPS at 1.1.1.1. Names of the home network (no dot, or ending in `.local`, `.lan`, `.home`, `.internal`, `.localdomain`, `.home.arpa`) and IP addresses go to the PS5's own resolver. If your network blocks 1.1.1.1 too, internet sources fail while local files still play; the menu then shows "NO INTERNET".
- **A server in your network is not found by name.** Its name must go to the PS5's own resolver, see above. Use its IP address, or a name without a dot.
- **SMB access denied.** Check user, password and share name on the web page. Test the account from another computer first.

## Building

You need the [PS5 Payload SDK](https://github.com/ps5-payload-dev/sdk) with libcurl and mbedTLS in its `target/lib`. A Docker image with that SDK installed is the easiest way. `PS5_PAYLOAD_SDK` must point to the SDK's folder.

| Command | What it does | Needs |
|---|---|---|
| `make` | Both payloads | `PS5_PAYLOAD_SDK`, python3 |
| `make test` | The host tests: C tests with AddressSanitizer and UndefinedBehaviorSanitizer, the cave checks, the translation check, the menu preview, the check against foreign code | clang or cc, python3, objdump, node, git history |
| `make preview` | `build/menu-preview`, the menu drawn on a PC | clang or cc, python3 |
| `node tools/screenshots.mjs` | The pictures in `docs/img` and the list in `docs/SCREENSHOTS.md` | see below |

```sh
docker run --rm -v "$PWD:/src" -w /src -e PS5_PAYLOAD_SDK=/opt/ps5-payload-sdk <image with the SDK> make
```

`node tests/i18n_check.js` checks the translations of the web page alone. CI runs `make test` and that check on every push.

### Screenshots

`node tools/screenshots.mjs` makes every picture with sample data:

- the web page in its preview mode, at 1280 and 420 pixels wide, in English, German, Japanese and Arabic,
- every tab and panel of the in-game menu and the now-playing card, through the menu's host preview (`build/menu-preview demo`),
- the strip at the top of this README and the now-playing pictures.

It needs Node.js 22 or later and Chrome, Chromium or Edge; no npm packages. For the menu it needs make, python3 and a C compiler. Without a compiler, `--image <name>` builds and runs the preview in a Docker image that has them. `--browser <path>` names the browser, `--only web` or `--only menu` makes one half. The same sources give the same pictures on the same system.

The radio wheel is the game's own picture and cannot be rendered: `docs/img/wheel.png` is a photo added by hand.

## Credits

- [mastersword64](https://github.com/mastersword64) for [GTA6-FM](https://github.com/mastersword64/GTA6-FM), the starting point of this code base.
- [Swordpdf](https://github.com/Swordpdf) for [ps5-mvfg](https://github.com/Swordpdf/ps5-mvfg) and the block it shares with the radio.
- John Törnblom for the [PS5 Payload SDK](https://github.com/ps5-payload-dev/sdk).
- ZiZc3 for [VI-Patch](https://github.com/ZiZc3/VI-Patch). Its radio work showed the way for the station in the wheel.
- [radio-browser.info](https://www.radio-browser.info/) for the free station directory.
- The authors of the libraries listed below.

## License

The license of this project is not decided yet.


GTA6-FM, the project this code base started from, states only "Provided as-is for educational and personal use on jailbroken PS5 consoles". It names no open-source license.

Both payloads link the PS5 Payload SDK, which states GPL-3.0-or-later for its own files unless a file says otherwise. The player also links FAAD2 (GPL-2.0-or-later). Distributed binaries therefore fall under GPL-3.0-or-later.

Third-party parts:

| Part | License | Author | Where |
|---|---|---|---|
| dr_mp3 | Public domain (Unlicense) or MIT-0 | David Reid | `src/third_party/dr_mp3.h` |
| stb_image, stb_truetype | MIT or public domain (Unlicense) | Sean Barrett | `src/third_party/stb_image.h`, `src/third_party/stb_truetype.h` |
| FAAD2 | GPL-2.0-or-later | FAAD2 authors | `src/third_party/faad2`, licence in `COPYING` |
| libsmb2 | LGPL-2.1-or-later | Ronnie Sahlberg | `src/third_party/libsmb2`, licence in `COPYING` and `LICENCE-LGPL-2.1.txt` |
| CA certificates | MPL-2.0 | Mozilla, as extracted by curl | `src/player/cacert_pem.h` |
| Roboto Medium | Apache-2.0 | Google | `assets/Roboto-Medium.ttf`, notice in `assets/Roboto-LICENSE.txt`; embedded into the menu at build time |
| libcurl | curl license | Daniel Stenberg and contributors | linked from the SDK |
| mbedTLS | Apache-2.0 or GPL-2.0-or-later | The Mbed TLS contributors | linked from the SDK |
| PS5 Payload SDK | GPL-3.0-or-later, BSD for `include/freebsd` | John Törnblom | linked runtime and headers |

# Free Radio FM: Manual

All the details of Free Radio FM. The short version with installation is in the [overview](../README.md).

## Contents

- [Features](#features): [Sources](#sources), [In the game](#in-the-game), [Radios in rooms](#radios-in-rooms-and-the-parked-vehicle), [Web page](#web-page), [Languages](#languages), [Favorites](#favorites), [Logs](#logs), [Station directory](#station-directory), [Internet check](#internet-check)
- [Requirements in detail](#requirements-in-detail)
- [Internet and nanoDNS](#internet-and-nanodns)
- [Update and stop](#update-and-stop)
- [Controls](#controls)
- [Files on the PS5](#files-on-the-ps5)
- [How it works](#how-it-works)
- [Security](#security)
- [Logs and troubleshooting](#logs-and-troubleshooting)
- [Differences from GTA6-FM](../README.md#differences-from-gta6-fm)
- [Building](#building)
- [Contributors and thanks](../README.md#contributors-and-thanks)
- [License](../README.md#license)

## Features

### Sources

Every source has a browser. No fiddling with text files. You do most of the setup in the game or on the web page.

<p align="center">
  <img src="img/web-sources.png" width="70%" alt="The web page: music sources from the PS5, USB, network share, web folder, DLNA and Jellyfin">
</p>

| Source | What it plays |
|---|---|
| SoundCloud | Profiles and playlists. Every line in `soundcloud.txt` is a source of its own: a profile with its tracks, reposts and playlists, or a single playlist (`…/sets/…`) |
| Internet radio | MP3 streams, also behind `.m3u` and `.pls` addresses; 128 stations at most |
| Station directory | Stations from radio-browser.info, by 16 genres and by country |
| GTA radio | The radio stations of the GTA games that gtaradio.net streams, on the web page one by one or a whole game at once |
| Local files | MP3 files in `/data/gta6-free-radio-fm/music` and `/mnt/usb0..7/music` |
| Network share | SMB shares, with user and password and a search for computers in the network |
| Web folder | The MP3 files that a web server's folder page links to |
| Jellyfin | Sign-in with user and password or with Quick Connect; only a sign-in token is stored |
| DLNA | UPnP media servers in the network |
| Playlists | `.m3u` files in the music folders |

SoundCloud limits: 600 tracks per source and 2400 tracks in total at most. When a limit cuts a source short, the web page says "Limit reached, not all tracks listed".

You can sort the music by All, Folders, Artists, Albums, Genres and Playlists. The data comes from Jellyfin and DLNA, from ID3 tags and from `.m3u` files. The picture is the one inside the MP3, a picture in the same folder or the server's album picture.

Shuffle works for SoundCloud and Music, not for stations. It stays in the group you started from, such as an album or a SoundCloud source. After a restart the radio plays what played last.

You add a network share on the web page and pick a folder in it:

<p align="center">
  <img src="img/web-add-smb.png" width="55%" alt="The web page: Add a source, network share with the folders of a share">
</p>

The web page finds Jellyfin in the network. You sign in with user and password or with a Quick Connect code:

<p align="center">
  <img src="img/web-add-jellyfin.png" width="65%" alt="The web page: Add a source, Jellyfin with sign-in or Quick Connect code">
</p>

### In the game

Radio wheel. Free Radio FM is a station of its own in the game's radio wheel. Under the name you see the track, the source and hints for the buttons. The picture shows the track's cover or the station's logo. R3 in the radio wheel changes the source: SoundCloud, the stations, each kind of music source (PS5, USB, network, web folder, DLNA, Jellyfin, M3U) and the favorites. Only sources that contain something appear.

<p align="center">
  <img src="img/wheel.png" width="80%" alt="The Free Radio FM station in the radio wheel of GTA VI">
</p>

Menu. L1 + R1 + right opens a menu over the game. It has the tabs Favorites (a star), SoundCloud, Stations, Browse and Music.

- Two views: the large view with five rows (the default) and the classic view with seven rows, a header and a button legend. Switch under "Large view".
- Long titles scroll through the row.
- L2 and R2 seek back and forward in the current track. One step is a sixtieth of the track's length, 10 seconds at least, 2 minutes at most. Holding the button repeats the step four times a second.
- In SoundCloud, Square changes the source: All, then each profile and each playlist.
- Under Browse you find stations from the directory, by country and genre. Cross adds a station, Square plays it as a preview.
- The touchpad shows the web page's address and a QR code for it.

The SoundCloud and Stations tabs, each in the large and in the classic view:

<p align="center">
  <img src="img/menu-soundcloud.png" width="24%" alt="Menu, large view: SoundCloud">
  <img src="img/menu-soundcloud-classic.png" width="24%" alt="Menu, classic view: SoundCloud">
  <img src="img/menu-stations.png" width="24%" alt="Menu, large view: Stations">
  <img src="img/menu-stations-classic.png" width="24%" alt="Menu, classic view: Stations">
</p>

The Browse tab with the directory's most listened stations, next to it the Music tab by album and an open album:

<p align="center">
  <img src="img/menu-browse-results.png" width="24%" alt="Menu, large view: Browse in the station directory">
  <img src="img/menu-browse-results-classic.png" width="24%" alt="Menu, classic view: Browse in the station directory">
  <img src="img/menu-music-albums.png" width="24%" alt="Menu, large view: Music by album">
  <img src="img/menu-music-album.png" width="24%" alt="Menu, large view: an open album">
</p>

Settings behind OPTIONS:

| Setting | Meaning |
|---|---|
| Radio volume | The station's volume on the game's radio: in a vehicle and at a radio nearby |
| Volume on foot | The volume at which the radio plays on foot, directly through the PS5's audio output |
| When you get out | "Pause" or "Keep playing", see [Radios in rooms and the parked vehicle](#radios-in-rooms-and-the-parked-vehicle) |
| PS5 message on a new track | "On" or "Off": a PS5 notification for every new track |
| Shuffle | "On" or "Off", for SoundCloud and Music, not for stations |
| Large view | "On": five rows; "Off": the classic view with seven rows |
| Now-playing card | "Large" or "Small" |
| Language | "Auto" follows the PS5's system language, or one of the 13 languages |

<p align="center">
  <img src="img/menu-settings-classic.png" width="24%" alt="Menu, classic view: the settings">
</p>

Overlay. When a new track starts that you can hear, the radio shows the now-playing card at the top center. It stays for seven seconds, then fades out. Both sizes show the progress in the track as a bar. The card takes no buttons away from the game.

<p align="center">
  <img src="img/now-playing.png" width="49%" alt="The large now-playing card with a SoundCloud track">
  <img src="img/now-playing-station.png" width="49%" alt="The large now-playing card with a station and its logo">
</p>
<p align="center">
  <img src="img/now-playing-small.png" width="49%" alt="The small now-playing card">
</p>

On foot. When you get out, the station goes quiet at first. If you open the menu or start something on the web page, the radio plays directly through the PS5's audio output, at "Volume on foot". This lasts until you get into a vehicle again.

### Radios in rooms and the parked vehicle

On foot you also hear the station through a radio nearby that plays Free Radio FM: a radio in a room or the radio of a parked vehicle. "Radio volume" applies there. The "When you get out" setting decides when this happens.

"Keep playing": the music goes on after you get out. You hear it as long as a radio nearby plays the station. That can be the vehicle you just got out of. Without such a radio you hear nothing.

"Pause": after you get out, a track waits at its position; an internet radio station keeps running silently so it stays live. The music starts again as soon as a radio starts the station while you are on foot: when you switch a radio in a room to Free Radio FM or walk up to a radio that plays it. What was already playing when you got out does not count. So the vehicle's radio, which the game keeps audible for a few seconds, does not start the music. A pause also ends at that moment.

In both cases: when no radio nearby plays the station any more, it goes quiet. When you get into a vehicle, its radio applies again.

At a radio in a room the radio wheel shows only the station's name, without sources and volume. L2 and R2 change the track there, and the game's button controls the volume.

### Web page

The web page runs on the PS5 at `http://<PS5-IP>:9180` and is built into the payload.

- On air: track, position, radio volume, volume on foot and the switches. A click on the progress bar jumps to that point in the track.
- SoundCloud: add profiles and playlists, "Sync now", show the tracks by source. When a track from a source plays, "Next" and "Previous" stay in that source.
- Internet radio: your stations, stations from the directory, a preview in the browser with ▶ and your own addresses. The PS5 checks a new station before it is saved.
- Music: your music in all views, the sources and "Add a source" for network share, web folder, Jellyfin and DLNA.
- Favorites: a tab of its own and a star on every row.
- Own pictures: the pencil over a station's picture or a music title's picture opens a window for a picture of your own. Choose or drop a file, or give an address. The page cuts any picture square to 256 × 256 pixels. A music title's picture can go to its whole album or folder. "Use the initials" gives a station its drawn picture back, "Use its own picture" gives a title the picture of its file or server back the next time its source is read.
- Logs: read, download and copy the logs.
- Controls on the PS5: an overview of the buttons.

On air, at the top of the page:

<p align="center">
  <img src="img/web-top.png" width="100%" alt="The web page: header and On air with track, volumes and switches">
</p>

SoundCloud by source, with a playlist open:

<p align="center">
  <img src="img/web-soundcloud.png" width="40%" alt="The web page: SoundCloud by source">
</p>

Internet radio: your stations, then the station directory radio-browser and the GTA radio stations, each folded until you open it.

<p align="center">
  <img src="img/web-stations.png" width="50%" alt="The web page: your own stations with logos and genres">
</p>
<p align="center">
  <img src="img/web-station-search.png" width="40%" alt="The web page: the station directory with Add">
</p>

Music by album and an open album:

<p align="center">
  <img src="img/web-music-albums.png" width="60%" alt="The web page: Music by album">
</p>
<p align="center">
  <img src="img/web-music-album.png" width="70%" alt="The web page: an open album">
</p>

On a phone:

<p align="center">
  <img src="img/web-top-phone.png" height="560" alt="The web page on a phone: On air">
  <img src="img/web-soundcloud-phone.png" height="560" alt="The web page on a phone: the SoundCloud list">
</p>

### Languages

The menu, the overlay, the radio wheel and the PS5 notifications come in 13 languages: English, German, Spanish, French, Italian, Portuguese, Dutch, Polish, Romanian, Hungarian, Turkish, Russian and Ukrainian. They follow the PS5's system language. Under "Language" in the menu you can pick a fixed language. For languages whose characters the menu's font lacks, such as Japanese or Arabic, the menu stays in English.

The web page comes in 20 languages. It follows the browser's language and has a selector of its own.

### Favorites

Favorites collect tracks and stations from all sources, 500 at most.

- In the menu, Triangle marks the selected row as a favorite or removes it. Marked rows end with a star.
- The first tab, a star, lists all favorites. Cross plays an entry; on the entry that plays, Cross pauses or resumes.
- On the web page, the star on every row turns the favorite on or off.
- In the radio wheel the favorites are a source of their own, reached with R3.

While the favorites play, "Next", "Previous" and shuffle stay in the favorites. When an entry disappears from its source, the favorite stays saved and shows up again as soon as the entry is back.

<p align="center">
  <img src="img/menu-favorites.png" width="24%" alt="Menu, large view: the favorites">
  <img src="img/menu-favorites-classic.png" width="24%" alt="Menu, classic view: the favorites">
</p>
<p align="center">
  <img src="img/web-favorites.png" width="70%" alt="The web page: favorites from all sources">
</p>

### Logs

- The radio writes `player.log` and `menu.log` anew on every start, one line per step.
- The logs of the last ten starts are in `logs/`, named after the time, such as `player_2026.12.01_20_15_00.log`.
- On the web page, the "Logs" section shows all logs. You can read, download and copy them.
- User and password in addresses and tokens are replaced with `***` as the log is written. Host names and track names stay. Read a log before you show it in public.
- Every log starts with details about the PS5 for a bug report, see [Security](#security).

<p align="center">
  <img src="img/web-logs.png" width="70%" alt="The web page: Logs, the player's log to copy or download">
</p>

### Station directory

The radio queries the radio-browser.info directory for the menu itself. It keeps answers for a day in `dircache/` and shows them at once; it asks again in the background for an older answer. When a server does not answer, it tries the other servers with a growing pause. Once a day it preloads what the Browse tab offers while idle. The preload waits while a track opens, a source is read or there is no internet.

### Internet check

The radio checks at start whether it reaches the internet. If not, it checks again every minute. More on this in [Internet and nanoDNS](#internet-and-nanodns).

## Requirements in detail

- A jailbroken PS5 with an ELF loader on port 9021. Tested on firmware 12.20.
- GTA VI, `PPSA38500`, game version 01.002.001. During setup the radio checks a known place in the game's code. If it does not match, the radio writes nothing and logs `another game version or another mod, radio off`.
- For the menu and the now-playing card: [ps5-mvfg](https://github.com/Swordpdf/ps5-mvfg) V0.10 or later. ps5-mvfg provides a memory block in the game into which the radio draws a layer. Every release of this project contains, next to `gta6-free-radio-fm.elf`, a build of ps5-mvfg V0.10: `auto-mvfg120_custom_0.10.elf`.Start it before GTA VI. ps5-mvfg has requirements of its own, such as `Lossless.dll` for one of its kinds of frame generation; see its README.
- Without ps5-mvfg, the station in the radio wheel, the buttons in the radio wheel and the web page work. The menu and the overlay are missing then.

Order: start ps5-mvfg, then GTA VI. The shipped build is ps5-mvfg's auto-launcher: it keeps running and waits for every game start without a time limit. A ps5-mvfg without the auto-launcher waits only about two minutes. The radio may start before or after the game. It waits for the game and finds a restarted game by itself. While ps5-mvfg runs, the radio waits five minutes at most until ps5-mvfg has loaded its module; both use the same free place in the code.


## Internet and nanoDNS

SoundCloud, internet radio and the station directory need internet. A jailbroken PS5 should still not reach Sony's servers. Use [nanoDNS](https://github.com/drakmor/nanoDNS) for this: it blocks Sony's names and lets everything else through.

- Music on the PS5, on USB and from the home network plays without internet.
- Enter servers in the home network by their IP address, such as `smb://192.168.1.50/music`. nanoDNS knows names from the home network only if you enter them there.
- Without internet, the PS5 shows "Free Radio FM: NO INTERNET" once. The menu and the web page show the notice until it is back.

## Update and stop

### Update

With Payload Manager NG a new release arrives by itself: it shows the update in its payload list and loads it. Otherwise you send the new `gta6-free-radio-fm.elf` the same way as at installation. The new radio asks the running one to quit and takes over. Your lists and settings stay.

### Stop

The radio stops when a new radio takes over or the PS5 restarts. A payload manager that can stop running payloads stops it too; Payload Manager NG does this on its dashboard. The menu stops along with it.

## Controls

### In a vehicle, in the radio wheel

These buttons work while the radio wheel is open and set to Free Radio FM.

| Button | Effect |
|---|---|
| <img src="img/buttons/r2.svg" height="22" alt="R2"> | Next track or station |
| <img src="img/buttons/l2.svg" height="22" alt="L2"> | Previous track or station |
| <img src="img/buttons/r3.svg" height="22" alt="R3"> | Next source: SoundCloud, stations, each kind of music source, favorites |
| <img src="img/buttons/square.svg" height="22" alt="Square"> | Quieter, in steps of 5 (radio volume) |
| <img src="img/buttons/circle.svg" height="22" alt="Circle"> | Louder, in steps of 5 (radio volume) |

Anywhere, while the radio's music plays or is paused:

| Button | Effect |
|---|---|
| <img src="img/buttons/r3.svg" height="22" alt="R3"> or <img src="img/buttons/l3.svg" height="22" alt="L3"> + <img src="img/buttons/right.svg" height="22" alt="D-pad right"> | Next track |
| <img src="img/buttons/r3.svg" height="22" alt="R3"> or <img src="img/buttons/l3.svg" height="22" alt="L3"> + <img src="img/buttons/left.svg" height="22" alt="D-pad left"> | Previous track |
| <img src="img/buttons/r3.svg" height="22" alt="R3"> or <img src="img/buttons/l3.svg" height="22" alt="L3"> + <img src="img/buttons/down.svg" height="22" alt="D-pad down"> | Pause or resume |

### At a radio in a room

A radio in a room has no radio wheel. It shows source and track and plays as soon as it is set to Free Radio FM.

| Button | Effect |
|---|---|
| <img src="img/buttons/r3.svg" height="22" alt="R3"> + <img src="img/buttons/right.svg" height="22" alt="D-pad right"> | Next track |
| <img src="img/buttons/r3.svg" height="22" alt="R3"> + <img src="img/buttons/left.svg" height="22" alt="D-pad left"> | Previous track |
| <img src="img/buttons/r3.svg" height="22" alt="R3"> + <img src="img/buttons/down.svg" height="22" alt="D-pad down"> | Pause or resume |
| Volume | The game's button at the radio controls it |

### In the menu

| Button | Effect |
|---|---|
| <img src="img/buttons/l1.svg" height="22" alt="L1"> + <img src="img/buttons/r1.svg" height="22" alt="R1"> + <img src="img/buttons/right.svg" height="22" alt="D-pad right"> | Open or close the menu |
| <img src="img/buttons/up.svg" height="22" alt="D-pad up">, <img src="img/buttons/down.svg" height="22" alt="D-pad down"> | Select a row; up on the first row reaches the tab bar |
| <img src="img/buttons/left.svg" height="22" alt="D-pad left">, <img src="img/buttons/right.svg" height="22" alt="D-pad right"> | Page back, forward |
| <img src="img/buttons/l1.svg" height="22" alt="L1">, <img src="img/buttons/r1.svg" height="22" alt="R1"> | Other tab |
| <img src="img/buttons/cross.svg" height="22" alt="Cross"> | Play; on the entry that plays, pause or resume. Under Browse: open a genre, change the country (first row) or add a station. In a grouped Music view: open a group |
| <img src="img/buttons/triangle.svg" height="22" alt="Triangle"> | Favorite on or off |
| <img src="img/buttons/square.svg" height="22" alt="Square"> | SoundCloud: next source. Stations: pressing twice removes the station. Browse: listen to a station without adding it. Music: next view |
| <img src="img/buttons/circle.svg" height="22" alt="Circle"> | Close, or back from a group or a page of the directory |
| <img src="img/buttons/l2.svg" height="22" alt="L2">, <img src="img/buttons/r2.svg" height="22" alt="R2"> | Seek back, forward; holding repeats |
| <img src="img/buttons/l3.svg" height="22" alt="L3">, <img src="img/buttons/r3.svg" height="22" alt="R3"> | Quieter, louder: the volume that applies now (the radio volume in a vehicle, otherwise the volume on foot); holding repeats |
| <img src="img/buttons/touchpad.svg" height="22" alt="Touchpad"> | URL & QR: the web page's address; touchpad or Circle goes back |
| <img src="img/buttons/options.svg" height="22" alt="OPTIONS"> | Settings; up and down select, left, right and Cross change, Circle or OPTIONS closes |

On the left the settings behind OPTIONS, on the right the web page's address as a QR code after the touchpad:

<p align="center">
  <img src="img/menu-settings.png" width="30%" alt="Menu, large view: the settings">
  <img src="img/menu-phone.png" width="30%" alt="Menu, large view: the web page's address as a QR code">
</p>

Both views have the same buttons. The large view shows five rows, the classic view seven plus a button legend.

L1 + R1 + touchpad opens the menu of ps5-mvfg, not the radio's.

### On the web page

| Element | Effect |
|---|---|
| Previous, Pause or resume, Next | Control what plays |
| Progress bar | A click jumps to that point in the track |
| Radio volume, Volume on foot | The two volumes |
| When you get out | "Pause the set" or "Keep it running"; the same setting as "Pause" and "Keep playing" in the menu |
| Star on a row | Favorite on or off |
| Pencil over a picture | A picture of your own for the station, the title, its album or its folder |
| "Sync now" | Read the SoundCloud sources again; this takes a minute or two |
| "Look for new files" | Read the music sources again |
| ▶ in the directory | Listen to the station in the browser, not on the PS5 |
| Language | The page's language |

## Files on the PS5

Everything is under `/data/gta6-free-radio-fm/`.

| Path | Content |
|---|---|
| `stations.txt` | Your stations, 15 at most |
| `soundcloud.txt` | Your SoundCloud sources, one address per line |
| `soundcloud.list`, `soundcloud.dates`, `soundcloud.parts`, `soundcloud.sources` | The result of the last sync: tracks, dates, artist and title per source, state per source |
| `sc_client_id.txt` | SoundCloud's public client ID, cached |
| `covers/` | The covers of the SoundCloud tracks |
| `favorites.txt` | Your favorites |
| `settings.txt` | Player settings, both volumes and what played last |
| `menu.txt` | Menu settings: view, card, language |
| `music/` | Your MP3 files and `.m3u` playlists; `/mnt/usb0..7/music` on USB drives is read too |
| `music.list` | The music library as the web page reads it |
| `network.txt` | Your network sources with user and password, or the Jellyfin token |
| `network.list`, `mcovers/`, `tags.cache` | The result of the last read of the network sources: addresses, pictures, tags |
| `icons/` | The pictures of your stations; your own pictures of music titles are in `mcovers/` |
| `dircache/` | Answers and logos of the station directory, `preload.time` for the daily preload |
| `player.log`, `menu.log` | The logs of the current start |
| `logs/` | The logs of the last ten starts, for player and menu |
| `start.log` | Why a start was refused, such as the menu of the development payloads next to the single file |
| `menu.pid` | The process ID of the running menu; a newer menu takes over through it |
| `web/index.html` | Optional: your own version of the web page, see below |

The radio also creates the empty folder `/data/gta6-fm`. ps5-mvfg sets up its memory block only if this folder exists.

The web page is built into the file. If your own version is at `web/index.html`, the radio uses it only if its version is at least as new as the built-in one. The version is in the page's head: `<meta name="free-radio-version" content="0.79">`. So an old copy from an earlier version does no harm.

### Editing the lists by hand

The web page and the menu write these files themselves. Edit them by hand only if you know what you are doing. The player reads most files at start and rewrites them on every change. So change them while the radio is not running, and start it afterwards.

`stations.txt`, one line per station, `Name|Genre=address`; the genre may be missing. The player reads the file at start and when the web page or the menu saves it.

```text
Example FM|Pop=https://stream.example.org/pop.mp3
```

`soundcloud.txt`, one address per line: a profile or a playlist. Read at sync time, so at start and with "Sync now".

```text
https://soundcloud.com/exampleprofile
```

`favorites.txt`, one line per favorite, the fields separated by tabs: kind (`soundcloud`, `station` or `music`), key, name, second line. The key is a SoundCloud track's page, a station's address or a music file's path. Read at start.

```text
station	https://stream.example.org/pop.mp3	Example FM	Pop
```

`settings.txt`, one setting per line. `foot_pause=1` means "Pause" when you get out, `0` means "Keep playing". Read at start.

```text
foot_pause=1
notify=0
shuffle=0
volume=80
foot_volume=70
last_folder=SoundCloud
last_track=Example - Title
```

`menu.txt`, one setting per line: `large=1` the large view, `card=large` or `card=small`, `lang=auto` or a language code such as `lang=de`. The menu reads the file at start; the player reads the `lang=` line as soon as it changes.

```text
large=1
card=small
lang=auto
```

`network.txt`, one source per line, the fields separated by tabs: address, user, password and a display name; the name may be missing. Read when the sources are read.

```text
smb://192.168.1.50/music	guest	secret	NAS
```

### Ports

| Port | Protocol | Listens on | Purpose |
|---|---|---|---|
| 9180 | TCP | all interfaces | The web page |
| 9181 | UDP | 127.0.0.1 | The player's control port, for the web page and the menu |
| 9182 | UDP | 127.0.0.1 | Lock: one radio at a time |

## How it works

```mermaid
flowchart LR
    subgraph Sources
        SC[SoundCloud]
        RAD[Internet radio]
        LOC[MP3 on PS5 / USB]
        NET[SMB, web folder,<br/>Jellyfin, DLNA]
    end
    BROWSER[Browser in the home network]
    subgraph ELF["gta6-free-radio-fm.elf"]
        OPEN[Opener thread<br/>playlist, SoundCloud, TLS]
        PL[Player, main thread<br/>decode MP3 / AAC<br/>resample to 48 kHz]
        CTL[Control port<br/>UDP 127.0.0.1:9181]
        WEB[Web server<br/>TCP 9180]
        MENU[Menu thread<br/>draws the picture]
        LOCK[One lock for<br/>access to the game]
    end
    subgraph Game["GTA VI process"]
        RING[Radio buffer<br/>played by the game's mixer]
        OUT[Audio thread<br/>sound on foot]
        COPY[Copy thread]
        LAYER[ps5-mvfg layer]
    end
    SC --> OPEN
    RAD --> OPEN
    LOC --> OPEN
    NET --> OPEN
    OPEN --> PL
    PL --> LOCK
    MENU --> LOCK
    LOCK --> RING
    LOCK --> OUT
    LOCK --> COPY
    BROWSER --> WEB
    WEB --> CTL
    MENU --> CTL
    CTL --> PL
    COPY --> LAYER
```

The radio is one process on the PS5 with two main parts: the player in the main thread and the menu in a thread of its own. Both read and write the game's memory through the jailbreak's kernel access. Every such access goes through a shared lock, so two never run at the same time. When the player ends, the menu ends with it. When only the menu ends, the radio keeps playing without a menu.

The player puts small pieces of code into unused gaps in the game's code. With them it turns a hidden station of the game into its own:

- an audio buffer that the game's mixer plays,
- the text that the radio wheel shows under the station,
- the station's picture in the radio wheel,
- an audio thread inside the game that plays through the PS5's output on foot.

Opening an address takes up to a minute: playlist, SoundCloud, TLS, the first audio. A thread of its own does this, so the player keeps taking commands, reading the controller and following the game. The player decodes MP3 with dr_mp3 and SoundCloud's AAC streams with FAAD2. It resamples to 48 kHz and fills the buffer. libcurl with mbedTLS fetches HTTP and HTTPS, libsmb2 reads SMB shares. The web server and the menu ask the player through the control port.

The menu writes its picture into a buffer on the game's heap. A copy thread inside the game moves it into the graphics buffer of ps5-mvfg. The menu never writes through the kernel's direct map.

## Security

What the radio does to the PS5 and the game:

- It reads and writes the memory of the game process through the jailbreak's kernel access.
- It writes code into unused gaps in the game's code and sets up a status block, an audio buffer, a text and a picture for its station. If it finds the data of another mod or another game version there, it writes nothing.
- The menu writes its picture into a buffer of its own on the game's heap. It reaches the graphics buffer of ps5-mvfg only through the memory block that ps5-mvfg provides for this.
- It changes nothing in the game's files. After a restart of the game or the PS5 all changes are gone.

The network side:

- The control port UDP 9181 listens only on 127.0.0.1. Only programs on the PS5 itself can send it commands, that is the web server and the menu.
- The web page on TCP 9180 answers only requests whose Host header names an IP address, a name without a dot, `localhost` or a name under `.local`. This keeps a foreign web site from reading answers through DNS rebinding.
- Every POST must carry the header `X-Free-Radio: 1`. A foreign page cannot set it without a CORS preflight, and this server answers none.

The web page has no sign-in. Anyone in the same network who reaches port 9180 can:

- read everything the page shows: what plays, the stations, the SoundCloud sources, the music library, the sources without their passwords and the logs,
- replace stations and SoundCloud sources,
- add and remove network sources and have them read again,
- save pictures for stations and music titles,
- make the PS5 fetch addresses, including addresses in the home network: a new station is tried, a picture fetched, a web folder read, a share, a Jellyfin or DLNA server asked,
- control playback: play, pause, skip, volume, settings.

SMB users and passwords and the Jellyfin token are stored in plain text on the PS5: in `network.txt`, and the token also in the stream addresses in `network.list`. Anything with file access to the PS5 can read them, such as an FTP payload. For the same reason, someone with file access can put their own `web/index.html` there.

In the logs the radio replaces user and password in addresses and tokens with `***`, as it writes them. This covers `api_key`, `ApiKey`, `X-Emby-Token`, `token`, `sid` and `client_id`. Host names and track names stay.

Every log starts with details for a bug report: the radio's version and build time, PS5 model, firmware and system software, system language, free space in the data folder, uptime since power-on, the game's title ID and version, and the running payloads with name and process ID. Not in the log: serial number, PSN account, MAC and IP addresses, IDPS, PSID and the user's name. The radio does not read them.

Use the radio only in a home network you trust. Give your shares an account that can only read. Open the page by the PS5's IP address: the page refuses a name with a dot such as `ps5.fritz.box`.

Online play: the radio changes the running game. Using it online is at your own risk, as with any jailbreak tool.

## Logs and troubleshooting

The easiest way to read the logs is the "Logs" section on the web page. On the PS5 they are under `/data/gta6-free-radio-fm/`: `player.log` and `menu.log` for the current start, the last ten starts in `logs/`.

| What you see | Cause | What to do |
|---|---|---|
| The menu does not open; `menu.log`: `no ps5-mvfg bridge of the expected kind in this game … the menu stays closed` | ps5-mvfg is not running, is older than V0.10 or has not set up its memory block | Start ps5-mvfg first, then GTA VI within about two minutes. The station and the web page also work without the menu |
| The station is missing for a while; `player.log`: `game: ps5-mvfg is still loading, the radio waits for it (five minutes at most)` | ps5-mvfg loads its module into the same free place | Wait. After five minutes at most the radio sets up its station |
| No station in the radio wheel; `player.log`: `another game version or another mod, radio off` or `the data the radio needs is in use … radio off` | Another game version, or another mod uses the place | Use game version 01.002.001; leave out the other mod |
| "NO INTERNET" in the menu, PS5 notification "Check nanoDNS on your PS5" | The PS5 does not reach `1.1.1.1`, or its DNS does not resolve `soundcloud.com` or `all.api.radio-browser.info` | See [Internet and nanoDNS](#internet-and-nanodns) |
| A server in the home network is not found by its name | The radio asks the PS5's DNS for names in the home network; nanoDNS does not know them | Enter the IP address, or add the name to nanoDNS under `[overrides]` |
| The web page says "unknown host name" | You opened it by a name with a dot | Use the PS5's IP address |
| The web page does not open; `player.log`: `web: could not start` | Port 9180 is in use | Stop the other payload on port 9180, then send the radio again |
| The menu of the development payloads does not start; `start.log`: `not started: a single-file build runs` | The single file already runs and has its own menu | Use only one build; `gta6-free-radio-fm.elf` is enough |
| On foot, a radio in a room stays silent although it plays Free Radio FM | With "Pause" on getting out, the music starts only when a radio starts the station while you are on foot | Switch the radio to Free Radio FM or walk up to it again, or pick "Keep playing" |
| After getting out you still hear the parked vehicle | "Keep playing" is set; the vehicle's radio is a radio nearby | Pick "Pause", or walk away |
| On foot you hear nothing | On foot the radio plays directly only once you open the menu or start something on the web page | Open the menu, or start a track on the page; check "Volume on foot" |
| A SoundCloud source is incomplete; the page says "Limit reached, not all tracks listed" | More than 600 tracks in the source, or more than 2400 in total | Add fewer or smaller sources, such as single playlists |
| "Favorites are full: remove one first" | 500 favorites | Remove a favorite |
| "Your list is full: remove a station first" | 128 stations | Remove a station |
| SMB: access denied | User, password or share is wrong | Check on the web page; test the account from another computer first |

## Building

You need the [PS5 Payload SDK](https://github.com/ps5-payload-dev/sdk) with libcurl and mbedTLS in its `target/lib` folder. A Docker image with this SDK is the easiest way. `PS5_PAYLOAD_SDK` points to the SDK's folder. How the release files are built is in `.github/workflows/release.yml`, the release process in [`docs/RELEASE.md`](RELEASE.md).

```sh
git clone https://github.com/corgan2222/PS5-Free-Radio-FM.git
```

| Command | What it does | Needs |
|---|---|---|
| `make` | All three files: `gta6-free-radio-fm.elf` and the two development payloads | `PS5_PAYLOAD_SDK`, python3 |
| `make one` | Only `gta6-free-radio-fm.elf` | `PS5_PAYLOAD_SDK`, python3 |
| `make test` | The tests on the host: C tests with AddressSanitizer and UndefinedBehaviorSanitizer, the checks of the code pieces, the translation check, the menu preview, the kernel lock check | clang or cc, python3, objdump, node |
| `make preview` | `build/menu-preview`, the menu drawn on a PC | clang or cc, python3 |
| `sh src/pc/build.sh` | `build/pc/FreeRadioFM.asi`, the PC version | Windows, MSYS2 with gcc and python |
| `node tests/i18n_check.js` | Only the web page's translations | node |
| `node tools/screenshots.mjs` | The pictures in `docs/img` and the list in `docs/SCREENSHOTS.md` | see [`docs/SCREENSHOTS.md`](SCREENSHOTS.md) |

```sh
docker run --rm -v "$PWD:/src" -w /src -e PS5_PAYLOAD_SDK=/opt/ps5-payload-sdk <image with the SDK> make
```

CI runs `make test` and the translation check on every push.

The radio wheel is a picture of the game and cannot be rendered: `docs/img/wheel.png` is a photo, added by hand.

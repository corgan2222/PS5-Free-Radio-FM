# Screenshots

Made by `node tools/screenshots.mjs` from the web page's demo data: real stations, a public SoundCloud playlist and
albums, each with its own picture from `web/demo/`. The network addresses are made up.

| Picture | What it shows |
|---|---|
| [web-top.png](img/web-top.png) | The start: the page's top with the SoundCloud track that plays |
| [web-on-air.png](img/web-on-air.png) | On air: cover, title, position, the volumes and the settings (shuffle on) |
| [web-soundcloud.png](img/web-soundcloud.png) | SoundCloud by source: the playlist open, artist above and title below, the playing one marked |
| [web-favorites.png](img/web-favorites.png) | Favorites from every source: tracks, a station, music files |
| [web-stations.png](img/web-stations.png) | Internet radio: the stations in the list with their logos and genres |
| [web-station-search.png](img/web-station-search.png) | Internet radio: the station directory, most listened first, with logos and Add |
| [web-music-albums.png](img/web-music-albums.png) | Music by album: one album from each kind of source |
| [web-music-album.png](img/web-music-album.png) | Music: one album open |
| [web-sources.png](img/web-sources.png) | Music, sources: the PS5 folder, USB, a network share, a web folder, DLNA and Jellyfin, a reading in progress |
| [web-add-smb.png](img/web-add-smb.png) | Add a source, network share: the folders inside a share |
| [web-add-jellyfin.png](img/web-add-jellyfin.png) | Add a source, Jellyfin: the server found, sign-in or a Quick Connect code |
| [web-logs.png](img/web-logs.png) | Logs: the player's log, to copy or download for a report |
| [web-top-phone.png](img/web-top-phone.png) | The start: on air with the track's cover, the volumes and switches, phone width |
| [web-soundcloud-phone.png](img/web-soundcloud-phone.png) | The SoundCloud list below it, phone width |
| [menu-favorites.png](img/menu-favorites.png) | Menu, large view: the favorites from every source |
| [menu-soundcloud.png](img/menu-soundcloud.png) | Menu, large view: the SoundCloud tab, artist above and title below |
| [menu-stations.png](img/menu-stations.png) | Menu, large view: the stations with their logos |
| [menu-browse-results.png](img/menu-browse-results.png) | Menu, large view: Browse, the most listened stations of the directory |
| [menu-music-albums.png](img/menu-music-albums.png) | Menu, large view: Music by album |
| [menu-music-album.png](img/menu-music-album.png) | Menu, large view: Music, one album open |
| [menu-settings.png](img/menu-settings.png) | Menu, large view: the settings panel |
| [menu-phone.png](img/menu-phone.png) | Menu, large view: the web page's address as a QR code |
| [menu-favorites-classic.png](img/menu-favorites-classic.png) | Menu, classic view: the favorites from every source |
| [menu-soundcloud-classic.png](img/menu-soundcloud-classic.png) | Menu, classic view: the SoundCloud tab, artist above and title below |
| [menu-stations-classic.png](img/menu-stations-classic.png) | Menu, classic view: the stations with their logos |
| [menu-browse-results-classic.png](img/menu-browse-results-classic.png) | Menu, classic view: Browse, the most listened stations of the directory |
| [menu-music-albums-classic.png](img/menu-music-albums-classic.png) | Menu, classic view: Music by album |
| [menu-music-album-classic.png](img/menu-music-album-classic.png) | Menu, classic view: Music, one album open |
| [menu-settings-classic.png](img/menu-settings-classic.png) | Menu, classic view: the settings panel |
| [menu-phone-classic.png](img/menu-phone-classic.png) | Menu, classic view: the web page's address as a QR code |
| [menu-strip.png](img/menu-strip.png) | Menu panels side by side: SoundCloud, stations, Music by album, settings |
| [now-playing.png](img/now-playing.png) | The now-playing card over a stand-in for the game: a SoundCloud track with its cover |
| [now-playing-small.png](img/now-playing-small.png) | The small now-playing card |
| [now-playing-station.png](img/now-playing-station.png) | The now-playing card for a station, with its logo |
| `wheel.png` | The station in the game's radio wheel: a photo, not made by the script |

## Smaller files

The tool writes the PNGs as the browser and the preview give them. Before a commit, shrink them:

```sh
docker run --rm -v "$PWD/docs/img:/img" alpine sh -c 'apk add -q --no-cache pngquant oxipng; cd /img; for f in *.png; do pngquant --quality=70-92 --speed 1 --strip --skip-if-larger --ext .png --force "$f"; done; oxipng -q -o 4 --strip safe *.png'
```

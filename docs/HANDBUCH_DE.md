# Free Radio FM: Handbuch

Alle Einzelheiten zu Free Radio FM. Die Kurzfassung mit Installation steht in der [Übersicht](../README_DE.md).

## Inhalt

- [Funktionen](#funktionen): [Quellen](#quellen), [Im Spiel](#im-spiel), [Radios in Räumen](#radios-in-räumen-und-das-geparkte-fahrzeug), [Webseite](#webseite), [Sprachen](#sprachen), [Favoriten](#favoriten), [Logs](#logs), [Senderverzeichnis](#senderverzeichnis), [Internetprüfung](#internetprüfung)
- [Voraussetzungen im Detail](#voraussetzungen-im-detail)
- [Internet und nanoDNS](#internet-und-nanodns)
- [Update und Beenden](#update-und-beenden)
- [Bedienung](#bedienung)
- [Dateien auf der PS5](#dateien-auf-der-ps5)
- [So funktioniert es](#so-funktioniert-es)
- [Sicherheit](#sicherheit)
- [Logs und Fehlersuche](#logs-und-fehlersuche)
- [Unterschiede zu GTA6-FM](#unterschiede-zu-gta6-fm)
- [Selbst bauen](#selbst-bauen)
- [Mitwirkende und Dank](#mitwirkende-und-dank)
- [Lizenz](#lizenz)

## Funktionen

### Quellen

Jede Quelle hat dabei einen Browser. Kein fummeln mit Text Dateien. Den größten Teil der Konfiguration erfolgt ingame oder über die Webseite.

<p align="center">
  <img src="img/web-sources.png" width="70%" alt="Die Webseite: Musikquellen von PS5, USB, Netzwerkfreigabe, Webordner, DLNA und Jellyfin">
</p>

| Quelle | Was sie spielt |
|---|---|
| SoundCloud | Profile und Playlists. Jede Zeile in `soundcloud.txt` ist eine eigene Quelle: ein Profil mit seinen Titeln, Reposts und Playlists, oder eine einzelne Playlist (`…/sets/…`) |
| Internetradio | MP3-Streams, auch hinter `.m3u`- und `.pls`-Adressen; höchstens 15 Sender |
| Senderverzeichnis | Sender aus radio-browser.info, nach 16 Genres und nach Land |
| Lokale Dateien | MP3-Dateien in `/data/gta6-free-radio-fm/music` und `/mnt/usb0..7/music` |
| Netzwerkfreigabe | SMB-Freigaben, mit Benutzer und Passwort und einer Suche nach Computern im Netzwerk |
| Webordner | Die MP3-Dateien, die die Ordnerseite eines Webservers verlinkt |
| Jellyfin | Anmeldung mit Benutzer und Passwort oder mit Quick Connect; gespeichert wird nur ein Anmelde-Token |
| DLNA | UPnP-Medienserver im Netzwerk |
| Wiedergabelisten | `.m3u`-Dateien in den Musikordnern |

Grenzen bei SoundCloud: höchstens 600 Titel je Quelle und 2400 Titel insgesamt. Schneidet eine Grenze eine Quelle ab, meldet die Webseite „Grenze erreicht, nicht alle Titel gelistet“.

Die Musik lässt sich ordnen nach Alle, Ordner, Interpreten, Alben, Genres und Wiedergabelisten. Die Angaben kommen aus Jellyfin und DLNA, aus ID3-Tags und aus `.m3u`-Dateien. Als Bild dient das Bild in der MP3, ein Bild im selben Ordner oder das Albumbild des Servers.

Zufallswiedergabe gilt für SoundCloud und Musik, nicht für Sender. Sie bleibt in der Gruppe, in der du gestartet hast, etwa in einem Album oder einer SoundCloud-Quelle. Nach einem Neustart spielt das Radio das, was zuletzt lief.

Eine Netzwerkfreigabe fügst du auf der Webseite hinzu und wählst darin einen Ordner:

<p align="center">
  <img src="img/web-add-smb.png" width="55%" alt="Die Webseite: Quelle hinzufügen, Netzwerkfreigabe mit den Ordnern einer Freigabe">
</p>

Jellyfin findet die Webseite im Netzwerk. Du meldest dich mit Benutzer und Passwort an oder mit einem Code für Quick Connect:

<p align="center">
  <img src="img/web-add-jellyfin.png" width="65%" alt="Die Webseite: Quelle hinzufügen, Jellyfin mit Anmeldung oder Quick-Connect-Code">
</p>

### Im Spiel

Senderrad. Free Radio FM steht als eigener Sender im Senderrad des Spiels. Unter dem Namen stehen der Titel, die Quelle und Hinweise auf die Tasten. Das Bild zeigt das Cover des Titels oder das Logo des Senders. R3 im Senderrad wechselt die Quelle: SoundCloud, die Sender, jede Art von Musikquelle (PS5, USB, Netzwerk, Webordner, DLNA, Jellyfin, M3U) und die Favoriten. Es erscheinen nur Quellen, die etwas enthalten.

<p align="center">
  <img src="img/wheel.png" width="80%" alt="Der Sender Free Radio FM im Senderrad von GTA VI">
</p>

Menü. L1 + R1 + rechts öffnet ein Menü über dem Spiel. Es hat die Tabs Favoriten (ein Stern), SoundCloud, Sender, Suchen und Musik.

- Zwei Ansichten: die große Ansicht mit fünf Zeilen (Grundeinstellung) und die klassische mit sieben Zeilen, Kopfzeile und Tastenlegende. Umschalten unter „Große Ansicht“.
- Lange Titel laufen als Lauftext durch die Zeile.
- L2 und R2 spulen im laufenden Titel zurück und vor. Ein Schritt ist ein Sechzigstel der Titellänge, mindestens 10 Sekunden, höchstens 2 Minuten. Gedrückt halten wiederholt den Schritt viermal pro Sekunde.
- In SoundCloud wechselt Quadrat die Quelle: Alle, dann jedes Profil und jede Playlist.
- Unter Suchen findest du Sender aus dem Verzeichnis, nach Land und Genre. Kreuz fügt einen Sender hinzu, Quadrat spielt ihn zur Probe.
- Das Touchpad zeigt die Adresse der Webseite und einen QR-Code dazu.

Die Tabs SoundCloud und Sender, jeweils in der großen und in der klassischen Ansicht:

<p align="center">
  <img src="img/menu-soundcloud.png" width="24%" alt="Menü, große Ansicht: SoundCloud">
  <img src="img/menu-soundcloud-classic.png" width="24%" alt="Menü, klassische Ansicht: SoundCloud">
  <img src="img/menu-stations.png" width="24%" alt="Menü, große Ansicht: Sender">
  <img src="img/menu-stations-classic.png" width="24%" alt="Menü, klassische Ansicht: Sender">
</p>

Der Tab Suchen mit den meistgehörten Sendern des Verzeichnisses, daneben der Tab Musik nach Album und ein geöffnetes Album:

<p align="center">
  <img src="img/menu-browse-results.png" width="24%" alt="Menü, große Ansicht: Suchen im Senderverzeichnis">
  <img src="img/menu-browse-results-classic.png" width="24%" alt="Menü, klassische Ansicht: Suchen im Senderverzeichnis">
  <img src="img/menu-music-albums.png" width="24%" alt="Menü, große Ansicht: Musik nach Album">
  <img src="img/menu-music-album.png" width="24%" alt="Menü, große Ansicht: ein geöffnetes Album">
</p>

Einstellungen hinter OPTIONS:

| Einstellung | Bedeutung |
|---|---|
| Radio-Lautstärke | Die Lautstärke des Senders im Radio des Spiels: im Fahrzeug und bei einem Radio in der Nähe |
| Lautstärke zu Fuß | Die Lautstärke, mit der das Radio zu Fuß direkt über den Audioausgang der PS5 spielt |
| Beim Aussteigen | „Pause“ oder „Weiterspielen“, siehe [Radios in Räumen und das geparkte Fahrzeug](#radios-in-räumen-und-das-geparkte-fahrzeug) |
| PS5-Meldung bei neuem Titel | „An“ oder „Aus“: eine Meldung der PS5 bei jedem neuen Titel |
| Zufallswiedergabe | „An“ oder „Aus“, für SoundCloud und Musik, nicht für Sender |
| Große Ansicht | „An“: fünf Zeilen; „Aus“: die klassische Ansicht mit sieben Zeilen |
| Karte „Läuft gerade“ | „Groß“ oder „Klein“ |
| Sprache | „Automatisch“ folgt der Systemsprache der PS5, oder eine der 13 Sprachen |

<p align="center">
  <img src="img/menu-settings-classic.png" width="24%" alt="Menü, klassische Ansicht: die Einstellungen">
</p>

Einblendung. Startet ein neuer Titel, den du hörst, zeigt das Radio oben in der Mitte die Karte „Läuft gerade“. Sie bleibt sieben Sekunden und blendet dann aus. Beide Größen zeigen den Fortschritt im Titel als Balken. Die Karte nimmt dem Spiel keine Tasten weg.

<p align="center">
  <img src="img/now-playing.png" width="49%" alt="Die große Karte „Läuft gerade“ mit einem SoundCloud-Titel">
  <img src="img/now-playing-station.png" width="49%" alt="Die große Karte „Läuft gerade“ mit einem Sender und seinem Logo">
</p>
<p align="center">
  <img src="img/now-playing-small.png" width="49%" alt="Die kleine Karte „Läuft gerade“">
</p>

Zu Fuß. Steigst du aus, schweigt der Sender zunächst. Öffnest du das Menü oder startest du auf der Webseite etwas, spielt das Radio direkt über den Audioausgang der PS5, mit der „Lautstärke zu Fuß“. Das gilt, bis du wieder in ein Fahrzeug steigst.

### Radios in Räumen und das geparkte Fahrzeug

Zu Fuß hörst du den Sender auch über ein Radio in der Nähe, wenn es Free Radio FM spielt: ein Radio in einem Raum oder das Radio eines geparkten Fahrzeugs. Dafür gilt die „Radio-Lautstärke“. Was „Beim Aussteigen“ einstellt, entscheidet, wann das passiert.

„Weiterspielen“: Die Musik läuft nach dem Aussteigen weiter. Hörbar ist sie, solange ein Radio in der Nähe den Sender spielt. Das kann auch das Fahrzeug sein, aus dem du gerade gestiegen bist. Ohne ein solches Radio ist nichts zu hören.

„Pause“: Nach dem Aussteigen wartet ein Titel an seiner Stelle; ein Internetradio-Sender läuft stumm weiter, damit er live bleibt. Die Musik setzt wieder ein, sobald zu Fuß ein Radio den Sender startet: wenn du ein Radio in einem Raum auf Free Radio FM schaltest oder zu einem Radio gehst, das ihn spielt. Was beim Aussteigen schon lief, zählt nicht. Das Radio des Fahrzeugs, das das Spiel noch einige Sekunden hörbar hält, startet die Musik also nicht. Eine Pause endet in diesem Moment auch.

In beiden Fällen gilt: Spielt kein Radio in der Nähe mehr den Sender, schweigt er. Steigst du in ein Fahrzeug, gilt wieder dessen Radio.

An einem Radio in einem Raum zeigt das Senderrad nur den Namen des Senders, ohne Quellen und Lautstärke. L2 und R2 wechseln dort den Titel, die Lautstärke regelt die Taste des Spiels.

### Webseite

Die Webseite läuft auf der PS5 unter `http://<PS5-IP>:9180` und ist in den Payload eingebaut.

- Jetzt läuft: Titel, Position, Radio-Lautstärke, Lautstärke zu Fuß und die Schalter. Ein Klick auf den Fortschrittsbalken springt an diese Stelle im Titel.
- SoundCloud: Profile und Playlists hinzufügen, „Jetzt abgleichen“, die Titel nach Quelle anzeigen. Spielt ein Titel aus einer Quelle, bleiben „Nächster“ und „Vorheriger“ in dieser Quelle.
- Internetradio: deine Sender, Sender aus dem Verzeichnis, eine Probe im Browser mit ▶ und eigene Adressen. Ein neuer Sender wird auf der PS5 geprüft, bevor er gespeichert wird.
- Musik: deine Musik in allen Ansichten, die Quellen und „Quelle hinzufügen“ für Netzwerkfreigabe, Webordner, Jellyfin und DLNA.
- Favoriten: ein eigener Tab und ein Stern an jeder Zeile.
- Protokolle: die Logs lesen, herunterladen und kopieren.
- Steuerung auf der PS5: die Tasten im Überblick.

Jetzt läuft, oben auf der Seite:

<p align="center">
  <img src="img/web-top.png" width="100%" alt="Die Webseite: Kopf und Jetzt läuft mit Titel, Lautstärken und Schaltern">
</p>

SoundCloud nach Quelle, eine Playlist geöffnet:

<p align="center">
  <img src="img/web-soundcloud.png" width="40%" alt="Die Webseite: SoundCloud nach Quelle">
</p>

Internetradio: deine Sender und das Senderverzeichnis.

<p align="center">
  <img src="img/web-stations.png" width="50%" alt="Die Webseite: die eigenen Sender mit Logos und Genres">
</p>
<p align="center">
  <img src="img/web-station-search.png" width="40%" alt="Die Webseite: das Senderverzeichnis mit Hinzufügen">
</p>

Musik nach Album und ein geöffnetes Album:

<p align="center">
  <img src="img/web-music-albums.png" width="60%" alt="Die Webseite: Musik nach Album">
</p>
<p align="center">
  <img src="img/web-music-album.png" width="70%" alt="Die Webseite: ein geöffnetes Album">
</p>

Auf dem Telefon:

<p align="center">
  <img src="img/web-top-phone.png" height="560" alt="Die Webseite auf dem Telefon: Jetzt läuft">
  <img src="img/web-soundcloud-phone.png" height="560" alt="Die Webseite auf dem Telefon: die SoundCloud-Liste">
</p>

### Sprachen

Das Menü, die Einblendung, das Senderrad und die Meldungen der PS5 gibt es in 13 Sprachen: Englisch, Deutsch, Spanisch, Französisch, Italienisch, Portugiesisch, Niederländisch, Polnisch, Rumänisch, Ungarisch, Türkisch, Russisch und Ukrainisch. Sie folgen der Systemsprache der PS5. Unter „Sprache“ im Menü lässt sich eine feste Sprache wählen. Für Sprachen, deren Schriftzeichen die Schrift des Menüs nicht enthält, etwa Japanisch oder Arabisch, bleibt das Menü englisch.

Die Webseite gibt es in 20 Sprachen. Sie folgt der Sprache des Browsers und hat eine eigene Auswahl.

### Favoriten

Favoriten sammeln Titel und Sender aus allen Quellen, höchstens 500.

- Im Menü markiert Dreieck die gewählte Zeile als Favorit oder nimmt sie heraus. Markierte Zeilen enden mit einem Stern.
- Der erste Tab, ein Stern, listet alle Favoriten. Kreuz spielt einen Eintrag; auf dem laufenden Eintrag pausiert Kreuz oder spielt weiter.
- Auf der Webseite schaltet der Stern an jeder Zeile den Favoriten an oder aus.
- Im Senderrad sind die Favoriten eine eigene Quelle, erreichbar mit R3.

Spielen die Favoriten, bleiben „Nächster“, „Vorheriger“ und die Zufallswiedergabe in den Favoriten. Verschwindet ein Eintrag aus seiner Quelle, bleibt der Favorit gespeichert und erscheint wieder, sobald der Eintrag zurück ist.

<p align="center">
  <img src="img/menu-favorites.png" width="24%" alt="Menü, große Ansicht: die Favoriten">
  <img src="img/menu-favorites-classic.png" width="24%" alt="Menü, klassische Ansicht: die Favoriten">
</p>
<p align="center">
  <img src="img/web-favorites.png" width="70%" alt="Die Webseite: Favoriten aus allen Quellen">
</p>

### Logs

- Das Radio schreibt `player.log` und `menu.log` neu bei jedem Start, eine Zeile je Schritt.
- Die Logs der letzten zehn Starts liegen in `logs/`, benannt nach der Zeit, etwa `player_2026.12.01_20_15_00.log`.
- Auf der Webseite zeigt der Abschnitt „Protokolle“ alle Logs. Du kannst sie lesen, herunterladen und kopieren.
- Benutzer und Passwort in Adressen sowie Token werden schon beim Schreiben durch `***` ersetzt. Rechnernamen und Titelnamen bleiben stehen. Lies ein Log, bevor du es öffentlich zeigst.
- Am Anfang jedes Logs stehen Angaben zur PS5 für einen Fehlerbericht, siehe [Sicherheit](#sicherheit).

<p align="center">
  <img src="img/web-logs.png" width="70%" alt="Die Webseite: Protokolle, das Log des Players zum Kopieren oder Herunterladen">
</p>

### Senderverzeichnis

Das Verzeichnis radio-browser.info fragt das Radio für das Menü selbst ab. Antworten behält es einen Tag in `dircache/` und zeigt sie sofort; eine ältere Antwort fragt es im Hintergrund neu ab. Antwortet ein Server nicht, versucht es die anderen Server mit wachsender Pause. Einmal am Tag lädt es im Leerlauf vor, was der Tab Suchen anbietet. Das Vorladen wartet, solange ein Titel geöffnet wird, eine Quelle gelesen wird oder kein Internet da ist.

### Internetprüfung

Das Radio prüft beim Start, ob es das Internet erreicht. Fehlt es, prüft es jede Minute erneut. Mehr dazu im Abschnitt [Internet und nanoDNS](#internet-und-nanodns).

## Voraussetzungen im Detail

- Eine PS5 mit Jailbreak und einem ELF-Loader auf Port 9021. Getestet auf Firmware 12.20.
- GTA VI, `PPSA38500`, Spielversion 01.002.001. Das Radio prüft beim Einrichten eine bekannte Stelle im Code des Spiels. Passt sie nicht, schreibt es nichts und meldet im Log `another game version or another mod, radio off`.
- Für das Menü und die Karte „Läuft gerade“: [ps5-mvfg](https://github.com/Swordpdf/ps5-mvfg) V0.10 oder neuer. ps5-mvfg stellt einen Speicherblock im Spiel bereit, in den das Radio eine Ebene zeichnet. Jedes Release dieses Projekts enthält neben `gta6-free-radio-fm.elf` einen Build von ps5-mvfg V0.10: `ps5-mvfg-v0.10.elf`.Starte ihn vor GTA VI. ps5-mvfg hat eigene Voraussetzungen, etwa `Lossless.dll` für eine seiner Arten der Bilderzeugung; siehe dessen README.
- Ohne ps5-mvfg funktionieren der Sender im Senderrad, die Tasten im Senderrad und die Webseite. Menü und Einblendung fehlen dann.

Reihenfolge: Starte ps5-mvfg, dann GTA VI innerhalb von etwa zwei Minuten. Das Radio darf vor oder nach dem Spiel starten. Es wartet auf das Spiel und findet ein neu gestartetes Spiel selbst. Läuft ps5-mvfg, wartet das Radio höchstens fünf Minuten, bis ps5-mvfg sein Modul geladen hat; beide nutzen dieselbe freie Stelle im Code.


## Internet und nanoDNS

SoundCloud, Internetradio und das Senderverzeichnis brauchen Internet. Eine PS5 mit Jailbreak soll dabei Sonys Server nicht erreichen. Nimm dafür [nanoDNS](https://github.com/drakmor/nanoDNS): Es sperrt Sonys Namen und lässt alles andere durch.

- Musik auf der PS5, auf USB und aus dem Heimnetz spielt ohne Internet.
- Trage Server im Heimnetz mit ihrer IP-Adresse ein, etwa `smb://192.168.1.50/musik`. Namen aus dem Heimnetz kennt nanoDNS nur, wenn du sie dort einträgst.
- Fehlt das Internet, meldet die PS5 einmal „Free Radio FM: KEIN INTERNET“. Menü und Webseite zeigen den Hinweis, bis es wieder da ist.

## Update und Beenden

### Update

Mit Payload Manager NG kommt ein neues Release von selbst: Er zeigt das Update in seiner Payload-Liste an und lädt es. Sonst sendest du die neue `gta6-free-radio-fm.elf` wie bei der Installation. Das neue Radio bittet das laufende, sich zu beenden, und übernimmt. Deine Listen und Einstellungen bleiben.

### Beenden

Das Radio endet, wenn ein neues Radio übernimmt oder die PS5 neu startet. Ein Payload Manager, der laufende Payloads beenden kann, beendet es auch; Payload Manager NG tut das auf dem Dashboard. Beim Beenden endet das Menü mit.

## Bedienung

### Im Fahrzeug im Senderrad

Diese Tasten gelten, wenn das Senderrad offen ist und auf Free Radio FM steht.

| Taste | Wirkung |
|---|---|
| <img src="img/buttons/r2.svg" height="22" alt="R2"> | Nächster Titel oder Sender |
| <img src="img/buttons/l2.svg" height="22" alt="L2"> | Vorheriger Titel oder Sender |
| <img src="img/buttons/r3.svg" height="22" alt="R3"> | Nächste Quelle: SoundCloud, Sender, jede Art von Musikquelle, Favoriten |
| <img src="img/buttons/square.svg" height="22" alt="Quadrat"> | Leiser, in Schritten von 5 (Radio-Lautstärke) |
| <img src="img/buttons/circle.svg" height="22" alt="Kreis"> | Lauter, in Schritten von 5 (Radio-Lautstärke) |

Überall, solange die Musik des Radios läuft oder pausiert:

| Taste | Wirkung |
|---|---|
| <img src="img/buttons/r3.svg" height="22" alt="R3"> oder <img src="img/buttons/l3.svg" height="22" alt="L3"> + <img src="img/buttons/right.svg" height="22" alt="rechts"> | Nächster Titel |
| <img src="img/buttons/r3.svg" height="22" alt="R3"> oder <img src="img/buttons/l3.svg" height="22" alt="L3"> + <img src="img/buttons/left.svg" height="22" alt="links"> | Vorheriger Titel |
| <img src="img/buttons/r3.svg" height="22" alt="R3"> oder <img src="img/buttons/l3.svg" height="22" alt="L3"> + <img src="img/buttons/down.svg" height="22" alt="unten"> | Pause oder weiter |

### An einem Radio in einem Raum

Ein Radio in einem Raum hat kein Senderrad. Es zeigt Quelle und Titel und spielt, sobald es auf Free Radio FM steht.

| Taste | Wirkung |
|---|---|
| <img src="img/buttons/r3.svg" height="22" alt="R3"> + <img src="img/buttons/right.svg" height="22" alt="rechts"> | Nächster Titel |
| <img src="img/buttons/r3.svg" height="22" alt="R3"> + <img src="img/buttons/left.svg" height="22" alt="links"> | Vorheriger Titel |
| <img src="img/buttons/r3.svg" height="22" alt="R3"> + <img src="img/buttons/down.svg" height="22" alt="unten"> | Pause oder weiter |
| Lautstärke | Die Taste des Spiels am Radio regelt sie |

### Im Menü

| Taste | Wirkung |
|---|---|
| <img src="img/buttons/l1.svg" height="22" alt="L1"> + <img src="img/buttons/r1.svg" height="22" alt="R1"> + <img src="img/buttons/right.svg" height="22" alt="rechts"> | Menü öffnen oder schließen |
| <img src="img/buttons/up.svg" height="22" alt="Oben">, <img src="img/buttons/down.svg" height="22" alt="unten"> | Zeile wählen; oben auf der ersten Zeile erreicht die Tab-Leiste |
| <img src="img/buttons/left.svg" height="22" alt="Links">, <img src="img/buttons/right.svg" height="22" alt="rechts"> | Seite zurück, vor |
| <img src="img/buttons/l1.svg" height="22" alt="L1">, <img src="img/buttons/r1.svg" height="22" alt="R1"> | Anderer Tab |
| <img src="img/buttons/cross.svg" height="22" alt="Kreuz"> | Abspielen; auf dem laufenden Eintrag Pause oder weiter. Unter Suchen: Genre öffnen, Land wechseln (erste Zeile) oder Sender hinzufügen. In einer gruppierten Musik-Ansicht: Gruppe öffnen |
| <img src="img/buttons/triangle.svg" height="22" alt="Dreieck"> | Favorit an oder aus |
| <img src="img/buttons/square.svg" height="22" alt="Quadrat"> | SoundCloud: nächste Quelle. Sender: zweimal drücken entfernt den Sender. Suchen: Sender anhören, ohne ihn hinzuzufügen. Musik: nächste Ansicht |
| <img src="img/buttons/circle.svg" height="22" alt="Kreis"> | Schließen, oder zurück aus einer Gruppe oder einer Seite des Verzeichnisses |
| <img src="img/buttons/l2.svg" height="22" alt="L2">, <img src="img/buttons/r2.svg" height="22" alt="R2"> | Zurück-, vorspulen; halten wiederholt |
| <img src="img/buttons/l3.svg" height="22" alt="L3">, <img src="img/buttons/r3.svg" height="22" alt="R3"> | Leiser, lauter: die Lautstärke, die gerade gilt (im Fahrzeug die Radio-Lautstärke, zu Fuß die Lautstärke zu Fuß); halten wiederholt |
| <img src="img/buttons/touchpad.svg" height="22" alt="Touchpad"> | URL & QR: die Adresse der Webseite; Touchpad oder Kreis führt zurück |
| <img src="img/buttons/options.svg" height="22" alt="OPTIONS"> | Einstellungen; oben und unten wählen, links, rechts und Kreuz ändern, Kreis oder OPTIONS schließt |

Links die Einstellungen hinter OPTIONS, rechts die Adresse der Webseite als QR-Code nach dem Touchpad:

<p align="center">
  <img src="img/menu-settings.png" width="30%" alt="Menü, große Ansicht: die Einstellungen">
  <img src="img/menu-phone.png" width="30%" alt="Menü, große Ansicht: die Adresse der Webseite als QR-Code">
</p>

Beide Ansichten haben dieselben Tasten. Die große Ansicht zeigt fünf Zeilen, die klassische sieben und dazu eine Tastenlegende.

L1 + R1 + Touchpad öffnet das Menü von ps5-mvfg, nicht das des Radios.

### Auf der Webseite

| Element | Wirkung |
|---|---|
| Vorheriger, Pause oder weiter, Nächster | Steuern, was läuft |
| Fortschrittsbalken | Ein Klick springt an diese Stelle im Titel |
| Radio-Lautstärke, Lautstärke zu Fuß | Die beiden Lautstärken |
| Beim Aussteigen | „Pausieren“ oder „Weiterlaufen lassen“; dieselbe Einstellung wie „Pause“ und „Weiterspielen“ im Menü |
| Stern an einer Zeile | Favorit an oder aus |
| „Jetzt abgleichen“ | SoundCloud-Quellen neu lesen; das dauert ein, zwei Minuten |
| „Nach neuen Dateien suchen“ | Die Musikquellen neu lesen |
| ▶ im Verzeichnis | Den Sender im Browser anhören, nicht auf der PS5 |
| Sprache | Die Sprache der Seite |

## Dateien auf der PS5

Alles liegt unter `/data/gta6-free-radio-fm/`.

| Pfad | Inhalt |
|---|---|
| `stations.txt` | Deine Sender, höchstens 15 |
| `soundcloud.txt` | Deine SoundCloud-Quellen, eine Adresse je Zeile |
| `soundcloud.list`, `soundcloud.dates`, `soundcloud.parts`, `soundcloud.sources` | Das Ergebnis des letzten Abgleichs: Titel, Datum, Interpret und Titel je Quelle, Stand je Quelle |
| `sc_client_id.txt` | Die öffentliche Client-ID von SoundCloud, zwischengespeichert |
| `covers/` | Die Cover der SoundCloud-Titel |
| `favorites.txt` | Deine Favoriten |
| `settings.txt` | Einstellungen des Players, beide Lautstärken und was zuletzt lief |
| `menu.txt` | Einstellungen des Menüs: Ansicht, Karte, Sprache |
| `music/` | Deine MP3-Dateien und `.m3u`-Listen; `/mnt/usb0..7/music` auf USB-Laufwerken wird auch gelesen |
| `music.list` | Die Musikbibliothek, so wie die Webseite sie liest |
| `network.txt` | Deine Netzwerkquellen mit Benutzer und Passwort, oder das Jellyfin-Token |
| `network.list`, `mcovers/`, `tags.cache` | Das Ergebnis des letzten Lesens der Netzwerkquellen: Adressen, Bilder, Tags |
| `icons/` | Die Bilder deiner Sender |
| `dircache/` | Antworten und Logos des Senderverzeichnisses, `preload.time` für das tägliche Vorladen |
| `player.log`, `menu.log` | Die Logs des laufenden Starts |
| `logs/` | Die Logs der letzten zehn Starts, je Player und Menü |
| `start.log` | Warum ein Start abgelehnt wurde, etwa das Menü der Entwicklungs-Payloads neben der einen Datei |
| `menu.pid` | Die Prozessnummer des laufenden Menüs; ein neueres Menü übernimmt darüber |
| `web/index.html` | Optional: eine eigene Fassung der Webseite, siehe unten |

Das Radio legt außerdem den leeren Ordner `/data/gta6-fm` an. ps5-mvfg richtet seinen Speicherblock nur ein, wenn dieser Ordner existiert.

Die Webseite ist in die Datei eingebaut. Liegt unter `web/index.html` eine eigene Fassung, nimmt das Radio sie nur, wenn deren Versionsangabe mindestens so neu ist wie die eingebaute. Die Angabe steht im Kopf der Seite: `<meta name="free-radio-version" content="0.79">`. Eine alte Kopie aus einer früheren Version stört deshalb nicht.

### Listen von Hand bearbeiten

Die Webseite und das Menü schreiben diese Dateien selbst. Bearbeite sie von Hand nur, wenn du weißt, was du tust. Der Player liest die meisten Dateien beim Start und schreibt sie bei jeder Änderung neu. Ändere sie deshalb, während das Radio nicht läuft, und starte es danach.

`stations.txt`, eine Zeile je Sender, `Name|Genre=Adresse`; das Genre darf fehlen. Der Player liest die Datei beim Start und wenn die Webseite oder das Menü sie speichert.

```text
Beispiel FM|Pop=https://stream.example.org/pop.mp3
```

`soundcloud.txt`, eine Adresse je Zeile: ein Profil oder eine Playlist. Gelesen beim Abgleich, also beim Start und mit „Jetzt abgleichen“.

```text
https://soundcloud.com/beispielprofil
```

`favorites.txt`, eine Zeile je Favorit, die Felder durch Tabulatoren getrennt: Art (`soundcloud`, `station` oder `music`), Schlüssel, Name, zweite Zeile. Der Schlüssel ist die Seite eines SoundCloud-Titels, die Adresse eines Senders oder der Pfad einer Musikdatei. Gelesen beim Start.

```text
station	https://stream.example.org/pop.mp3	Beispiel FM	Pop
```

`settings.txt`, eine Einstellung je Zeile. `foot_pause=1` heißt „Pause“ beim Aussteigen, `0` heißt „Weiterspielen“. Gelesen beim Start.

```text
foot_pause=1
notify=0
shuffle=0
volume=80
foot_volume=70
last_folder=SoundCloud
last_track=Beispiel - Titel
```

`menu.txt`, eine Einstellung je Zeile: `large=1` die große Ansicht, `card=large` oder `card=small`, `lang=auto` oder ein Sprachcode wie `lang=de`. Das Menü liest die Datei beim Start; die Zeile `lang=` liest der Player, sobald sie sich ändert.

```text
large=1
card=small
lang=auto
```

`network.txt`, eine Quelle je Zeile, die Felder durch Tabulatoren getrennt: Adresse, Benutzer, Passwort und ein Name zum Anzeigen; der Name darf fehlen. Gelesen, wenn die Quellen gelesen werden.

```text
smb://192.168.1.50/musik	gast	geheim	NAS
```

### Ports

| Port | Protokoll | Lauscht auf | Wofür |
|---|---|---|---|
| 9180 | TCP | allen Schnittstellen | Die Webseite |
| 9181 | UDP | 127.0.0.1 | Steuerport des Players, für Webseite und Menü |
| 9182 | UDP | 127.0.0.1 | Sperre: ein Radio zur selben Zeit |

## So funktioniert es

```mermaid
flowchart LR
    subgraph Quellen
        SC[SoundCloud]
        RAD[Internetradio]
        LOC[MP3 auf PS5 / USB]
        NET[SMB, Webordner,<br/>Jellyfin, DLNA]
    end
    BROWSER[Browser im Heimnetz]
    subgraph ELF["gta6-free-radio-fm.elf"]
        OPEN[Öffner-Thread<br/>Playlist, SoundCloud, TLS]
        PL[Player, Haupt-Thread<br/>MP3 / AAC dekodieren<br/>auf 48 kHz umrechnen]
        CTL[Steuerport<br/>UDP 127.0.0.1:9181]
        WEB[Webserver<br/>TCP 9180]
        MENU[Menü-Thread<br/>zeichnet das Bild]
        LOCK[Eine Sperre für<br/>Zugriffe aufs Spiel]
    end
    subgraph Spiel["Prozess von GTA VI"]
        RING[Radio-Puffer<br/>spielt der Mixer des Spiels]
        OUT[Audio-Thread<br/>Ton zu Fuß]
        COPY[Kopier-Thread]
        LAYER[Ebene von ps5-mvfg]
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

Das Radio ist ein Prozess auf der PS5 mit zwei Hauptteilen: dem Player im Haupt-Thread und dem Menü in einem eigenen Thread. Beide lesen und schreiben den Speicher des Spiels über den Kernel-Zugang des Jailbreaks. Jeder dieser Zugriffe geht durch eine gemeinsame Sperre, damit nie zwei gleichzeitig laufen. Endet der Player, endet das Menü mit. Endet nur das Menü, spielt das Radio ohne Menü weiter.

Der Player legt kleine Code-Stücke in ungenutzte Lücken im Code des Spiels. Damit macht er einen versteckten Sender des Spiels zu seinem eigenen:

- einen Audio-Puffer, den der Mixer des Spiels abspielt,
- den Text, den das Senderrad unter dem Sender zeigt,
- das Bild des Senders im Senderrad,
- einen Audio-Thread im Spiel, der zu Fuß über den Ausgang der PS5 spielt.

Eine Adresse zu öffnen dauert bis zu einer Minute: Playlist, SoundCloud, TLS, der erste Ton. Das übernimmt ein eigener Thread, damit der Player weiter Befehle annimmt, den Controller liest und dem Spiel folgt. MP3 dekodiert der Player mit dr_mp3, die AAC-Streams von SoundCloud mit FAAD2. Er rechnet auf 48 kHz um und füllt den Puffer. HTTP und HTTPS holt libcurl mit mbedTLS, SMB-Freigaben liest libsmb2. Webserver und Menü fragen den Player über den Steuerport.

Das Menü schreibt sein Bild in einen Puffer auf dem Heap des Spiels. Ein Kopier-Thread im Spiel bringt es in den Grafikpuffer von ps5-mvfg. Über die Direct Map des Kernels schreibt das Menü nie.

## Sicherheit

Was das Radio mit der PS5 und dem Spiel macht:

- Es liest und schreibt den Speicher des Spielprozesses über den Kernel-Zugang des Jailbreaks.
- Es schreibt Code in ungenutzte Lücken im Code des Spiels und richtet einen Statusblock, einen Audio-Puffer, einen Text und ein Bild für seinen Sender ein. Findet es dort die Daten eines anderen Mods oder einer anderen Spielversion, schreibt es nichts.
- Das Menü schreibt sein Bild in einen eigenen Puffer auf dem Heap des Spiels. In den Grafikpuffer von ps5-mvfg gelangt es nur über den Speicherblock, den ps5-mvfg dafür bereitstellt.
- An den Dateien des Spiels ändert es nichts. Nach einem Neustart des Spiels oder der PS5 sind alle Änderungen weg.

Die Netzwerkseite:

- Der Steuerport UDP 9181 hört nur auf 127.0.0.1. Befehle schicken können ihm nur Programme auf der PS5 selbst, also Webserver und Menü.
- Die Webseite auf TCP 9180 beantwortet nur Anfragen, deren Host-Header eine IP-Adresse, einen Namen ohne Punkt, `localhost` oder einen Namen unter `.local` nennt. Das verhindert, dass eine fremde Webseite über DNS-Rebinding Antworten liest.
- Jeder POST muss den Header `X-Free-Radio: 1` tragen. Eine fremde Seite kann ihn nicht ohne eine CORS-Vorabfrage setzen, und dieser Server beantwortet keine.

Die Webseite hat keine Anmeldung. Wer im selben Netzwerk Port 9180 erreicht, kann:

- alles lesen, was die Seite zeigt: was läuft, die Sender, die SoundCloud-Quellen, die Musikbibliothek, die Quellen ohne ihre Passwörter und die Logs,
- Sender und SoundCloud-Quellen ersetzen,
- Netzwerkquellen hinzufügen, entfernen und neu lesen lassen,
- Bilder für Sender speichern,
- die PS5 Adressen abrufen lassen, auch Adressen im Heimnetz: Ein neuer Sender wird ausprobiert, ein Senderbild geholt, ein Webordner gelesen, eine Freigabe, ein Jellyfin- oder DLNA-Server gefragt,
- die Wiedergabe steuern: abspielen, pausieren, wechseln, Lautstärke, Einstellungen.

SMB-Benutzer und -Passwörter und das Jellyfin-Token liegen im Klartext auf der PS5: in `network.txt`, das Token auch in den Stream-Adressen in `network.list`. Alles mit Dateizugriff auf die PS5 kann sie lesen, etwa ein FTP-Payload. Aus demselben Grund kann jemand mit Dateizugriff eine eigene `web/index.html` ablegen.

In den Logs ersetzt das Radio Benutzer und Passwort in Adressen sowie Token durch `***`, schon beim Schreiben. Betroffen sind `api_key`, `ApiKey`, `X-Emby-Token`, `token`, `sid` und `client_id`. Rechnernamen und Titelnamen bleiben stehen.

Am Anfang jedes Logs stehen Angaben für einen Fehlerbericht: Version und Bauzeit des Radios, Modell der PS5, Firmware und Systemsoftware, Systemsprache, freier Platz im Datenordner, Laufzeit seit dem Einschalten, Titel-ID und Version des Spiels sowie die laufenden Payloads mit Namen und Prozessnummer. Nicht im Log stehen Seriennummer, PSN-Konto, MAC- und IP-Adressen, IDPS, PSID und der Name des Benutzers. Das Radio liest sie nicht.

Nutze das Radio nur in einem Heimnetz, dem du vertraust. Gib deinen Freigaben ein Konto, das nur lesen darf. Öffne die Seite über die IP-Adresse der PS5: Einen Namen mit Punkt wie `ps5.fritz.box` lehnt die Seite ab.

Online spielen: Das Radio verändert das laufende Spiel. Es online zu nutzen geschieht auf eigenes Risiko, wie bei jedem Jailbreak-Werkzeug.

## Logs und Fehlersuche

Die Logs liest du am einfachsten auf der Webseite im Abschnitt „Protokolle“. Auf der PS5 liegen sie unter `/data/gta6-free-radio-fm/`: `player.log` und `menu.log` für den laufenden Start, die letzten zehn Starts in `logs/`.

| Was du siehst | Ursache | Was du tust |
|---|---|---|
| Das Menü öffnet nicht; `menu.log`: `no ps5-mvfg bridge of the expected kind in this game … the menu stays closed` | ps5-mvfg läuft nicht, ist älter als V0.10 oder hat seinen Speicherblock nicht eingerichtet | Erst ps5-mvfg starten, dann GTA VI innerhalb von etwa zwei Minuten. Sender und Webseite laufen auch ohne Menü |
| Der Sender fehlt eine Weile; `player.log`: `game: ps5-mvfg is still loading, the radio waits for it (five minutes at most)` | ps5-mvfg lädt sein Modul an dieselbe freie Stelle | Warten. Nach höchstens fünf Minuten richtet das Radio seinen Sender ein |
| Kein Sender im Senderrad; `player.log`: `another game version or another mod, radio off` oder `the data the radio needs is in use … radio off` | Eine andere Spielversion, oder ein anderer Mod belegt die Stelle | Spielversion 01.002.001 nutzen; den anderen Mod weglassen |
| „KEIN INTERNET“ im Menü, Meldung der PS5 „Prüfe nanoDNS auf deiner PS5“ | Die PS5 erreicht `1.1.1.1` nicht, oder ihr DNS löst `soundcloud.com` oder `all.api.radio-browser.info` nicht auf | Siehe [Internet und nanoDNS](#internet-und-nanodns) |
| Ein Server im Heimnetz wird über seinen Namen nicht gefunden | Namen aus dem Heimnetz fragt das Radio beim DNS der PS5; nanoDNS kennt sie nicht | IP-Adresse eintragen, oder den Namen in nanoDNS unter `[overrides]` eintragen |
| Die Webseite sagt „unknown host name“ | Du hast sie über einen Namen mit Punkt geöffnet | Die IP-Adresse der PS5 nehmen |
| Die Webseite öffnet nicht; `player.log`: `web: could not start` | Port 9180 ist belegt | Den anderen Payload auf Port 9180 beenden, dann das Radio neu senden |
| Das Menü der Entwicklungs-Payloads startet nicht; `start.log`: `not started: a single-file build runs` | Die eine Datei läuft schon und hat ihr eigenes Menü | Nur eine Ausgabe nutzen; `gta6-free-radio-fm.elf` genügt |
| Zu Fuß bleibt ein Radio in einem Raum stumm, obwohl es Free Radio FM spielt | Mit „Pause“ beim Aussteigen setzt die Musik erst ein, wenn zu Fuß ein Radio den Sender startet | Das Radio auf Free Radio FM schalten oder neu hingehen, oder „Weiterspielen“ wählen |
| Nach dem Aussteigen hörst du das geparkte Fahrzeug weiter | „Weiterspielen“ ist eingestellt; das Radio des Fahrzeugs ist ein Radio in der Nähe | „Pause“ wählen, oder weggehen |
| Zu Fuß ist nichts zu hören | Zu Fuß spielt das Radio direkt erst, wenn du das Menü öffnest oder auf der Webseite etwas startest | Menü öffnen, oder auf der Seite einen Titel starten; Lautstärke zu Fuß prüfen |
| Eine SoundCloud-Quelle ist unvollständig; die Seite sagt „Grenze erreicht, nicht alle Titel gelistet“ | Mehr als 600 Titel in der Quelle, oder mehr als 2400 insgesamt | Weniger oder kleinere Quellen eintragen, etwa einzelne Playlists |
| „Favoriten sind voll. Entferne zuerst einen.“ | 500 Favoriten | Einen Favoriten entfernen |
| „Deine Liste ist voll. Entferne zuerst einen Sender.“ | 15 Sender | Einen Sender entfernen |
| SMB: Zugriff verweigert | Benutzer, Passwort oder Freigabe stimmen nicht | Auf der Webseite prüfen; das Konto erst von einem anderen Rechner testen |

## Unterschiede zu GTA6-FM

[GTA6-FM](https://github.com/mastersword64/GTA6-FM) von mastersword64 hat dasselbe Ziel. Beide Projekte sind zur selben Zeit entstanden, im Dezember 2026.

Diese Codebasis begann im Dezember 2026 als Klon von GTA6-FM v3.0. Vor der ersten Veröffentlichung wurde jeder übernommene Teil neu geschrieben: der Stream-Leser, der Resampler, die Beschreibung der Brücke zu ps5-mvfg und der Audio-Hook im Spiel. Unbenutzter Code wurde entfernt. Dieses Projekt enthält keinen Code und keinen Text von GTA6-FM. Gemeinsam sind beiden die Fakten des Spiels, etwa Adressen und Speicheraufbau, und die Idee.


| | Free Radio FM | GTA6-FM |
|---|---|---|
| Neustart des Spiels | Läuft weiter und findet das neue Spiel | Endet mit dem Spiel, muss neu gesendet werden |
| SceShellUI | Wird nicht angefasst | Injiziert hinein |
| Menü zeichnen | Ein Kopier-Thread im Spiel kopiert das Bild | Schreibt das Bild über die Direct Map des Kernels |
| Sender im Senderrad | Eigener Sender mit Titel und Bild | Eigener Sender |
| Einrichtung | Webseite auf Port 9180 in 20 Sprachen; Einstellungen auch im Menü | Dateien im Datenordner |
| Netzwerkquellen | SoundCloud, HTTP- und HTTPS-Streams, SMB, Webordner, Jellyfin, DLNA | HTTP-Streams, M3U |
| Bibliothek | Ansichten nach Ordner, Interpret, Album, Genre und M3U-Liste; Zufall innerhalb einer Gruppe | Ordner und Titel |
| Dateiformate | MP3; AAC nur für die HLS-Streams von SoundCloud; Jellyfin wandelt andere Formate in MP3 | MP3, FLAC, WAV, OGG |
| Favoriten | Ja | Ja |
| Sprachen im Menü | 13 ||

Beide Projekte teilen viele Ideen, und GTA6-FM kann einiges, was dieses Projekt nicht kann. Free Radio FM legt sein Gewicht auf Quellen im Netzwerk, auf die Einrichtung im Browser und darauf, Neustarts des Spiels zu überstehen. Nimm das Projekt, das zu deiner Art zu hören passt.

## Selbst bauen

Du brauchst das [PS5 Payload SDK](https://github.com/ps5-payload-dev/sdk) mit libcurl und mbedTLS in seinem Ordner `target/lib`. Am einfachsten ist ein Docker-Image mit diesem SDK. `PS5_PAYLOAD_SDK` zeigt auf den Ordner des SDK. Wie die Release-Dateien gebaut werden, steht in `.github/workflows/release.yml`, der Ablauf eines Releases in [`docs/RELEASE.md`](RELEASE.md).

```sh
git clone https://github.com/corgan2222/PS5-Free-Radio-FM.git
```

| Befehl | Was er tut | Braucht |
|---|---|---|
| `make` | Alle drei Dateien: `gta6-free-radio-fm.elf` und die zwei Entwicklungs-Payloads | `PS5_PAYLOAD_SDK`, python3 |
| `make one` | Nur `gta6-free-radio-fm.elf` | `PS5_PAYLOAD_SDK`, python3 |
| `make test` | Die Tests auf dem Rechner: C-Tests mit AddressSanitizer und UndefinedBehaviorSanitizer, die Prüfungen der Code-Stücke, die Prüfung der Übersetzungen, die Menü-Vorschau, die Prüfung der Kernel-Sperre | clang oder cc, python3, objdump, node |
| `make preview` | `build/menu-preview`, das Menü auf dem PC gezeichnet | clang oder cc, python3 |
| `node tests/i18n_check.js` | Nur die Übersetzungen der Webseite | node |
| `node tools/screenshots.mjs` | Die Bilder in `docs/img` und die Liste in `docs/SCREENSHOTS.md` | siehe [`docs/SCREENSHOTS.md`](SCREENSHOTS.md) |

```sh
docker run --rm -v "$PWD:/src" -w /src -e PS5_PAYLOAD_SDK=/opt/ps5-payload-sdk <Image mit dem SDK> make
```

Die CI führt `make test` und die Prüfung der Übersetzungen bei jedem Push aus.

Das Senderrad ist ein Bild des Spiels und lässt sich nicht nachbauen: `docs/img/wheel.png` ist ein Foto, von Hand hinzugefügt.

## Mitwirkende und Dank

- [mastersword64](https://github.com/mastersword64) für [GTA6-FM](https://github.com/mastersword64/GTA6-FM), den Ausgangspunkt dieser Codebasis.
- [Swordpdf](https://github.com/Swordpdf) für [ps5-mvfg](https://github.com/Swordpdf/ps5-mvfg) und den Speicherblock, den es mit dem Radio teilt. Jedes Release enthält einen Build von ps5-mvfg V0.10 aus dessen Repository.
- John Törnblom für das [PS5 Payload SDK](https://github.com/ps5-payload-dev/sdk).
- ZiZc3 für [VI-Patch](https://github.com/ZiZc3/VI-Patch). Dessen Radio-Arbeit hat den Weg zum Sender im Senderrad gezeigt.
- [radio-browser.info](https://www.radio-browser.info/) für das freie Senderverzeichnis.
- Die Autoren der Bibliotheken unten.

## Lizenz

Die Lizenz dieses Projekts steht noch nicht fest.


GTA6-FM, das Projekt, mit dem diese Codebasis begann, erlaubt laut eigener Angabe nur die Nutzung „as-is“ zu Lernzwecken und privat auf einer PS5 mit Jailbreak. Es nennt keine Open-Source-Lizenz.

Alle Dateien linken das PS5 Payload SDK, das für seine eigenen Dateien GPL-3.0-or-later angibt, sofern eine Datei nichts anderes sagt. Der Player linkt außerdem FAAD2 (GPL-2.0-or-later). Verteilte Binärdateien fallen deshalb unter GPL-3.0-or-later.

Fremde Teile:

| Teil | Lizenz | Autor | Wo |
|---|---|---|---|
| dr_mp3 | Public Domain (Unlicense) oder MIT-0 | David Reid | `src/third_party/dr_mp3.h` |
| stb_image, stb_truetype | MIT oder Public Domain (Unlicense) | Sean Barrett | `src/third_party/stb_image.h`, `src/third_party/stb_truetype.h` |
| FAAD2 | GPL-2.0-or-later | FAAD2-Autoren | `src/third_party/faad2`, Lizenz in `COPYING` |
| libsmb2 | LGPL-2.1-or-later | Ronnie Sahlberg | `src/third_party/libsmb2`, Lizenz in `COPYING` und `LICENCE-LGPL-2.1.txt` |
| CA-Zertifikate | MPL-2.0 | Mozilla, wie curl sie bereitstellt | `src/player/cacert_pem.h` |
| Roboto Medium | Apache-2.0 | Google | `assets/Roboto-Medium.ttf`, Hinweis in `assets/Roboto-LICENSE.txt`; beim Bauen ins Menü eingebettet |
| libcurl | curl-Lizenz | Daniel Stenberg und Mitwirkende | aus dem SDK gelinkt |
| mbedTLS | Apache-2.0 oder GPL-2.0-or-later | Die Mbed-TLS-Mitwirkenden | aus dem SDK gelinkt |
| PS5 Payload SDK | GPL-3.0-or-later, BSD für `include/freebsd` | John Törnblom | gelinkte Laufzeit und Header |

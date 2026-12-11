
# Free Radio FM

Eigene Musik im Radio von GTA VI auf einer PS5 mit Jailbreak.

<p align="center">
  <img src="docs/img/menu-strip.png" width="100%" alt="Vier Ansichten des Menüs im Spiel: SoundCloud, Sender, Musik nach Album, Einstellungen">
</p>
<p align="center">
  <img src="docs/img/now-playing.png" width="49%" alt="Die Karte „Läuft gerade“">
  <img src="docs/img/web-on-air.png" width="49%" alt="Die Webseite: Jetzt läuft">
</p>


Demo der Webseite: <https://corgan2222.github.io/PS5-GTAVI-Free-Radio-FM/>. Sie läuft mit Beispieldaten, spielt nichts ab und steuert keine PS5.

## Was es ist

Free Radio FM ist ein Payload für eine PS5 mit Jailbreak. Es legt einen eigenen Sender ins Senderrad von GTA VI. Der Sender zeigt den laufenden Titel und ein Bild dazu. Im Fahrzeug hörst du ihn über das Radio des Spiels, zu Fuß über den Audioausgang der PS5.

Die Musik kommt von SoundCloud, aus dem Internetradio, als MP3 von der PS5 oder einem USB-Laufwerk und von Servern in deinem Netzwerk. Eingerichtet wird alles auf einer Webseite, die die PS5 auf Port 9180 anbietet. Im Spiel steuerst du das Radio über ein Menü, eine Einblendung und Tasten am Controller.

## Funktionen

### Quellen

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

### Im Spiel

Senderrad. Free Radio FM steht als eigener Sender im Senderrad, neben dem Sender von ps5-mvfg. Unter dem Namen stehen der Titel, die Quelle und Hinweise auf die Tasten. Das Bild zeigt das Cover des Titels oder das Logo des Senders. R3 im Senderrad wechselt die Quelle: SoundCloud, die Sender, jede Art von Musikquelle (PS5, USB, Netzwerk, Webordner, DLNA, Jellyfin, M3U) und die Favoriten. Es erscheinen nur Quellen, die etwas enthalten.

Menü. L1 + R1 + rechts öffnet ein Menü über dem Spiel. Es hat die Tabs Favoriten (ein Stern), SoundCloud, Sender, Suchen und Musik.

- Zwei Ansichten: die große Ansicht mit fünf Zeilen (Grundeinstellung) und die klassische mit sieben Zeilen, Kopfzeile und Tastenlegende. Umschalten unter „Große Ansicht“.
- Lange Titel laufen als Lauftext durch die Zeile.
- L2 und R2 spulen im laufenden Titel zurück und vor. Ein Schritt ist ein Sechzigstel der Titellänge, mindestens 10 Sekunden, höchstens 2 Minuten. Gedrückt halten wiederholt den Schritt viermal pro Sekunde.
- In SoundCloud wechselt Quadrat die Quelle: Alle, dann jedes Profil und jede Playlist.
- Unter Suchen findest du Sender aus dem Verzeichnis, nach Land und Genre. Kreuz fügt einen Sender hinzu, Quadrat spielt ihn zur Probe.
- Das Touchpad zeigt die Adresse der Webseite und einen QR-Code dazu.

Einstellungen hinter OPTIONS:

| Einstellung | Bedeutung |
|---|---|
| Radio-Lautstärke | Die Lautstärke des Senders im Radio des Spiels: im Fahrzeug und bei einem Radio in der Nähe |
| Lautstärke zu Fuß | Die Lautstärke, mit der das Radio zu Fuß direkt über den Audioausgang der PS5 spielt |
| Beim Aussteigen | „Pause“ oder „Weiterspielen“, siehe „Radios in Räumen und das geparkte Fahrzeug“ |
| PS5-Meldung bei neuem Titel | „An“ oder „Aus“: eine Meldung der PS5 bei jedem neuen Titel |
| Zufallswiedergabe | „An“ oder „Aus“, für SoundCloud und Musik, nicht für Sender |
| Große Ansicht | „An“: fünf Zeilen; „Aus“: die klassische Ansicht mit sieben Zeilen |
| Karte „Läuft gerade“ | „Groß“ oder „Klein“ |
| Sprache | „Automatisch“ folgt der Systemsprache der PS5, oder eine der 13 Sprachen |

Einblendung. Startet ein neuer Titel, den du hörst, zeigt das Radio oben in der Mitte die Karte „Läuft gerade“. Sie bleibt sieben Sekunden und blendet dann aus. Beide Größen zeigen den Fortschritt im Titel als Balken. Die Karte nimmt dem Spiel keine Tasten weg.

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

### Logs

- Das Radio schreibt `player.log` und `menu.log` neu bei jedem Start, eine Zeile je Schritt.
- Die Logs der letzten zehn Starts liegen in `logs/`, benannt nach der Zeit, etwa `player_2026.12.01_20_15_00.log`.
- Auf der Webseite zeigt der Abschnitt „Protokolle“ alle Logs. Du kannst sie lesen, herunterladen und kopieren.
- Benutzer und Passwort in Adressen sowie Token werden schon beim Schreiben durch `***` ersetzt. Rechnernamen und Titelnamen bleiben stehen. Lies ein Log, bevor du es öffentlich zeigst.
- Am Anfang jedes Logs stehen Angaben zur PS5 für einen Fehlerbericht, siehe „Sicherheit“.

### Senderverzeichnis

Das Verzeichnis radio-browser.info fragt das Radio für das Menü selbst ab. Antworten behält es einen Tag in `dircache/` und zeigt sie sofort; eine ältere Antwort fragt es im Hintergrund neu ab. Antwortet ein Server nicht, versucht es die anderen Server mit wachsender Pause. Einmal am Tag lädt es im Leerlauf vor, was der Tab Suchen anbietet. Das Vorladen wartet, solange ein Titel geöffnet wird, eine Quelle gelesen wird oder kein Internet da ist.

### Internetprüfung

Das Radio prüft beim Start, ob es das Internet erreicht. Fehlt es, prüft es jede Minute erneut. Wie die Prüfung läuft und was du tun kannst, steht im Abschnitt „Internet auf einer PS5 mit Jailbreak und nanoDNS“.

## Unterschiede zu GTA6-FM

[GTA6-FM](https://github.com/mastersword64/GTA6-FM) von mastersword64 hat dasselbe Ziel. Beide Projekte sind zur selben Zeit entstanden, im Dezember 2026.

Diese Codebasis begann im Dezember 2026 als Klon von GTA6-FM v3.0. Vor der ersten Veröffentlichung wurde jeder übernommene Teil neu geschrieben: der Stream-Leser, der Resampler, die Beschreibung der Brücke zu ps5-mvfg und der Audio-Hook im Spiel. Unbenutzter Code wurde entfernt. Dieses Projekt enthält keinen Code und keinen Text von GTA6-FM. Gemeinsam sind beiden die Fakten des Spiels, etwa Adressen und Speicheraufbau, und die Idee.


| | Free Radio FM | GTA6-FM |
|---|---|---|
| Neustart des Spiels | Läuft weiter und findet das neue Spiel | Endet mit dem Spiel, muss neu gesendet werden |
| SceShellUI | Wird nicht angefasst | Injiziert hinein |
| Menü zeichnen | Ein Kopier-Thread im Spiel kopiert das Bild | Schreibt das Bild über die Direct Map des Kernels |
| Sender im Senderrad | Eigener Sender mit Titel und Bild, neben ps5-mvfg | Eigener Sender |
| Einrichtung | Webseite auf Port 9180 in 20 Sprachen; Einstellungen auch im Menü | Dateien im Datenordner |
| Netzwerkquellen | SoundCloud, HTTP- und HTTPS-Streams, SMB, Webordner, Jellyfin, DLNA | HTTP-Streams, M3U |
| Bibliothek | Ansichten nach Ordner, Interpret, Album, Genre und M3U-Liste; Zufall innerhalb einer Gruppe | Ordner und Titel |
| Dateiformate | MP3; AAC nur für die HLS-Streams von SoundCloud; Jellyfin wandelt andere Formate in MP3 | MP3, FLAC, WAV, OGG |
| Favoriten | Ja | Ja |
| Sprachen im Menü | 13 ||
| Designs für das Overlay | Nein | Ja |
| Frei belegbare Tasten | Nein | Ja |
| Lautheitsausgleich | Nein | Ja |
| Menü ohne ps5-mvfg | Nein | Textmenü |

Beide Projekte teilen viele Ideen, und GTA6-FM kann einiges, was dieses Projekt nicht kann. Free Radio FM legt sein Gewicht auf Quellen im Netzwerk, auf die Einrichtung im Browser und darauf, Neustarts des Spiels zu überstehen. Nimm das Projekt, das zu deiner Art zu hören passt.

## Voraussetzungen

- Eine PS5 mit Jailbreak und einem ELF-Loader auf Port 9021. Getestet auf Firmware 12.20.
- GTA VI, `PPSA38500`, Spielversion 01.002.001. Das Radio prüft beim Einrichten eine bekannte Stelle im Code des Spiels. Passt sie nicht, schreibt es nichts und meldet im Log `another game version or another mod, radio off`.
- Für das Menü und die Karte „Läuft gerade“: [ps5-mvfg](https://github.com/Swordpdf/ps5-mvfg) V0.10 oder neuer. ps5-mvfg stellt einen Speicherblock im Spiel bereit, in den das Radio eine Ebene zeichnet. Jedes Release dieses Projekts enthält neben `gta6-free-radio-fm.elf` einen Build von ps5-mvfg V0.10: `ps5-mvfg-v0.10.elf`.Starte ihn vor GTA VI. ps5-mvfg hat eigene Voraussetzungen, etwa `Lossless.dll` für eine seiner Arten der Bilderzeugung; siehe dessen README.
- Ohne ps5-mvfg funktionieren der Sender im Senderrad, die Tasten im Senderrad und die Webseite. Menü und Einblendung fehlen dann.

Reihenfolge: Starte ps5-mvfg, dann GTA VI innerhalb von etwa zwei Minuten. Das Radio darf vor oder nach dem Spiel starten. Es wartet auf das Spiel und findet ein neu gestartetes Spiel selbst. Läuft ps5-mvfg, wartet das Radio höchstens fünf Minuten, bis ps5-mvfg sein Modul geladen hat; beide nutzen dieselbe freie Stelle im Code.


## Internet auf einer PS5 mit Jailbreak und nanoDNS

Eine PS5 mit Jailbreak soll Sonys Server nicht erreichen. Dafür läuft meist ein DNS-Blocker wie [nanoDNS](https://github.com/drakmor/nanoDNS) als Payload auf der PS5. Er beantwortet Namen von Sony mit einer leeren Adresse und reicht alle anderen Namen an öffentliche DNS-Server weiter.

### Was das Radio vom Internet braucht

Ohne Internet spielen Dateien auf der PS5 und auf USB. Quellen im Heimnetz, die du mit ihrer IP-Adresse eingetragen hast, spielen ebenfalls.

Das Internet brauchen SoundCloud, das Senderverzeichnis, Internetradio und jeder Server, den du mit einem öffentlichen Namen eingetragen hast, auch ein Jellyfin-Server.

Öffentliche Namen löst das Radio nicht über den DNS der PS5 auf. Es fragt per DNS über HTTPS bei `1.1.1.1`. Ein DNS-Blocker auf der PS5 hält das Radio deshalb nicht auf, solange `1.1.1.1` über HTTPS erreichbar ist.

Namen aus dem Heimnetz gehen dagegen an den DNS der PS5. Dazu zählen Namen ohne Punkt, `localhost` und Namen, die auf `.local`, `.lan`, `.home`, `.internal`, `.localdomain` oder `.home.arpa` enden. Fragt die PS5 nanoDNS, kennt nanoDNS diese Namen nur, wenn du sie dort einträgst. Seine öffentlichen DNS-Server kennen sie nicht.

### Wie das Radio fehlendes Internet meldet

Die Prüfung hat zwei Schritte:

1. Das Radio ruft `https://1.1.1.1/cdn-cgi/trace` auf. Diese Adresse braucht keinen Namen.
2. Antwortet sie, fragt das Radio den DNS der PS5 nach `soundcloud.com` und `all.api.radio-browser.info`.

Scheitert einer der beiden Schritte, gilt das Internet als fehlend:

- Die PS5 zeigt einmal je Ausfall die Meldung „Free Radio FM: KEIN INTERNET“ mit „Prüfe nanoDNS auf deiner PS5“.
- Das Menü zeigt „KEIN INTERNET“ und darunter „Prüfe nanoDNS auf deiner PS5“.
- Die Webseite zeigt „Kein Internetzugang. Läuft nanoDNS auf deiner PS5, prüfe dessen Einstellungen.“
- Das Log nennt den Grund: `net: no internet access` für Schritt 1, `net: addresses answer, names do not resolve` für Schritt 2.

Fehlt das Internet, prüft das Radio jede Minute erneut, sonst alle zehn Minuten.


### Was du tun kannst

- Prüfe, ob die PS5 überhaupt online ist, etwa in den Netzwerkeinstellungen der PS5.
- Prüfe, ob nanoDNS läuft. Fragt die PS5 ihre Namen bei nanoDNS und läuft es nicht, löst sie gar keinen Namen auf.
- Sieh in die Einstellungen von nanoDNS, bei nanoDNS die Datei `/data/nanodns/nanodns.ini`. Ab Werk sperrt sie nur Namen unter `playstation.com`, `playstation.net` und `psndl.net`. Trifft ein Eintrag unter `[overrides]` auch einen der Namen aus der Tabelle unten, nimm ihn heraus oder trage den Namen unter `[exceptions]` ein.
- Schalte den DNS-Blocker nicht ab, und nimm keine Einträge für Sonys Namen heraus. Das Radio braucht keinen Dienst von Sony.
- Trage Server im Heimnetz mit ihrer IP-Adresse ein, etwa `smb://192.168.1.50/musik`. Wer einen Namen nutzen will, trägt ihn in nanoDNS unter `[overrides]` ein, etwa `nas.lan=192.168.1.50`.
- Blockiert ein anderer Teil deines Netzes `1.1.1.1`, etwa ein Router, scheitern alle Quellen aus dem Internet. Dateien auf der PS5 und Quellen per IP-Adresse spielen weiter.

### Welche Namen das Radio ansteuert

| Adresse | Wofür |
|---|---|
| `1.1.1.1` | Die Internetprüfung (`/cdn-cgi/trace`) und DNS über HTTPS (`/dns-query`) für alle öffentlichen Namen |
| `soundcloud.com` | Die Startseite von SoundCloud, die Seiten der Profile, Playlists und Titel; Schritt 2 der Prüfung |
| `api-v2.soundcloud.com` | Die Programmschnittstelle von SoundCloud: Titel, Profile, Playlists, Audio-Adressen |
| `a-v2.sndcdn.com` | Die Skriptdateien von SoundCloud, aus denen das Radio die öffentliche Client-ID liest |
| Adressen, die SoundCloud nennt | Audio und Cover der Titel |
| `de1.api.radio-browser.info`, `de2.api.radio-browser.info`, `all.api.radio-browser.info` | Das Senderverzeichnis, in dieser Reihenfolge; `all.api.radio-browser.info` auch für Schritt 2 der Prüfung |
| Adressen der Sender | Die Streams deiner Sender und ihre Logos |
| Deine Server | Netzwerkfreigaben, Webordner, Jellyfin und DLNA, so wie du sie eingetragen hast |

## Installation

Jedes Release enthält diese Dateien:

| Datei | Wofür |
|---|---|
| `gta6-free-radio-fm.elf` | Das Radio: Player, Menü und Webseite in einer Datei |
| `ps5-mvfg-v0.10.elf` | ps5-mvfg V0.10, für Menü und Einblendung; startet vor GTA VI |
| `gta6-free-radio-fm-player.elf`, `gta6-free-radio-fm-menu.elf` | Dasselbe Radio als zwei getrennte Payloads, für die Entwicklung |
| `SHA256SUMS.txt` | Die Prüfsummen aller Dateien |

Für die normale Nutzung brauchst du `gta6-free-radio-fm.elf` und `ps5-mvfg-v0.10.elf`. Die Webseite ist eingebaut; mehr musst du nicht auf die PS5 kopieren. Die beiden Entwicklungs-Payloads und die eine Datei laufen nie gleichzeitig.

### Mit Payload Manager NG und einer Autoload-Gruppe

[Payload Manager NG](https://github.com/corgan2222/ps5-payload-manager) läuft auf der PS5 auf Port 8084. Eine Autoload-Gruppe startet ps5-mvfg und das Radio zusammen.

1. Öffne Payload Manager NG im Browser unter `http://<PS5-IP>:8084`.
2. Lade `ps5-mvfg-v0.10.elf` hoch: in „Payload-Verwaltung“ (englisch „Get Payloads“) mit „Payload hochladen“ (englisch „Upload ELF Payload“). Wähle die Datei auf deinem Rechner oder Handy.
3. Lade genauso `gta6-free-radio-fm.elf` hoch.
4. Öffne den Tab „Autoload“ und dort „Gruppen“.
5. Gib einen Namen ein, etwa „GTA VI Radio“, und klicke „Gruppe anlegen“.
6. Füge mit „Payload hinzufügen …“ zuerst `ps5-mvfg-v0.10.elf` hinzu, dann `gta6-free-radio-fm.elf`.
7. Schalte „Beim Start laden“ ein, wenn die Gruppe bei jedem Start von Payload Manager NG laufen soll. Sonst startest du sie mit „Jetzt laden“.
8. Starte GTA VI innerhalb von etwa zwei Minuten nach ps5-mvfg.

### Mit dem Payload Manager von itsPLK

Der ursprüngliche [PS5 Payload Manager](https://github.com/itsPLK/ps5-payload-manager) kennt eine Autoload-Liste, aber keine Gruppen.

1. Lege `ps5-mvfg-v0.10.elf` und `gta6-free-radio-fm.elf` auf ein USB-Laufwerk.
2. Importiere beide Dateien im Payload Manager vom USB-Laufwerk auf die PS5 („Import Payloads“).
3. Öffne den Tab „Autoload“. Trage zuerst `ps5-mvfg-v0.10.elf` ein, dann `gta6-free-radio-fm.elf`.
4. Braucht ps5-mvfg Zeit zum Starten, setze mit „Add Delay“ eine Pause zwischen beide Einträge.
5. Starte den Payload Manager neu oder die PS5. Die Liste läuft bei jedem Start des Payload Managers.
6. Starte GTA VI innerhalb von etwa zwei Minuten nach ps5-mvfg.

### Von Hand

1. Sende `ps5-mvfg-v0.10.elf` an den ELF-Loader auf Port 9021, dann `gta6-free-radio-fm.elf`, zum Beispiel mit `nc`:

   ```sh
   nc -q 0 192.168.1.50 9021 < ps5-mvfg-v0.10.elf
   nc -q 0 192.168.1.50 9021 < gta6-free-radio-fm.elf
   ```

   Ersetze `192.168.1.50` durch die IP-Adresse deiner PS5. Manche Ausgaben von `nc` kennen `-N` statt `-q 0`. Ein anderes Werkzeug zum Senden von Payloads geht genauso.
2. Starte GTA VI innerhalb von etwa zwei Minuten nach ps5-mvfg.

### Erster Start

1. Die PS5 meldet „Free Radio FM 0.79 geladen“ und „In GTA VI: L1 + R1 + rechts öffnet das Menü“.
2. Öffne `http://<PS5-IP>:9180` in einem Browser im selben Netzwerk. Das Menü zeigt die Adresse und einen QR-Code, wenn du das Touchpad drückst. Nimm die IP-Adresse: Namen mit Punkt wie `ps5.fritz.box` lehnt die Seite ab (siehe „Sicherheit“).
3. Füge ein SoundCloud-Profil, einen Sender oder eine Musikquelle hinzu.
4. Steig in GTA VI in ein Fahrzeug und dreh das Senderrad auf Free Radio FM.

### Update

Sende die neue `gta6-free-radio-fm.elf` wie bei der Installation. Das neue Radio bittet das laufende, sich zu beenden, und übernimmt. Das gilt auch, wenn vorher die zwei Entwicklungs-Payloads liefen. Deine Listen und Einstellungen bleiben.

Startest du das Menü der zwei Entwicklungs-Payloads, während die eine Datei läuft, beendet es sich und schreibt den Grund in `start.log`.

### Beenden

Das Radio endet, wenn ein neues Radio übernimmt oder die PS5 neu startet. Ein Payload Manager, der laufende Payloads beenden kann, beendet es auch; Payload Manager NG tut das auf dem Dashboard. Beim Beenden endet das Menü mit.

## Bedienung

### Im Fahrzeug im Senderrad

Diese Tasten gelten, wenn das Senderrad offen ist und auf Free Radio FM steht.

| Taste | Wirkung |
|---|---|
| R2 | Nächster Titel oder Sender |
| L2 | Vorheriger Titel oder Sender |
| R3 | Nächste Quelle: SoundCloud, Sender, jede Art von Musikquelle, Favoriten |
| Quadrat | Leiser, in Schritten von 5 (Radio-Lautstärke) |
| Kreis | Lauter, in Schritten von 5 (Radio-Lautstärke) |

Überall, solange die Musik des Radios läuft oder pausiert:

| Taste | Wirkung |
|---|---|
| R3 oder L3 + rechts | Nächster Titel |
| R3 oder L3 + links | Vorheriger Titel |
| R3 oder L3 + unten | Pause oder weiter |

### An einem Radio in einem Raum

| Taste | Wirkung |
|---|---|
| R2 | Nächster Titel oder Sender |
| L2 | Vorheriger Titel oder Sender |
| R3 | Nächste Quelle |
| Lautstärke | Die Taste des Spiels regelt sie; Quadrat und Kreis tun hier nichts |

### Im Menü

| Taste | Wirkung |
|---|---|
| L1 + R1 + rechts | Menü öffnen oder schließen |
| Oben, unten | Zeile wählen; oben auf der ersten Zeile erreicht die Tab-Leiste |
| Links, rechts | Seite zurück, vor |
| L1, R1 | Anderer Tab |
| Kreuz | Abspielen; auf dem laufenden Eintrag Pause oder weiter. Unter Suchen: Genre öffnen, Land wechseln (erste Zeile) oder Sender hinzufügen. In einer gruppierten Musik-Ansicht: Gruppe öffnen |
| Dreieck | Favorit an oder aus |
| Quadrat | SoundCloud: nächste Quelle. Sender: zweimal drücken entfernt den Sender. Suchen: Sender anhören, ohne ihn hinzuzufügen. Musik: nächste Ansicht |
| Kreis | Schließen, oder zurück aus einer Gruppe oder einer Seite des Verzeichnisses |
| L2, R2 | Zurück-, vorspulen; halten wiederholt |
| L3, R3 | Leiser, lauter: die Lautstärke, die gerade gilt (im Fahrzeug die Radio-Lautstärke, zu Fuß die Lautstärke zu Fuß); halten wiederholt |
| Touchpad | URL & QR: die Adresse der Webseite; Touchpad oder Kreis führt zurück |
| OPTIONS | Einstellungen; oben und unten wählen, links, rechts und Kreuz ändern, Kreis oder OPTIONS schließt |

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
| „KEIN INTERNET“ im Menü, Meldung der PS5 „Prüfe nanoDNS auf deiner PS5“ | Die PS5 erreicht `1.1.1.1` nicht, oder ihr DNS löst `soundcloud.com` oder `all.api.radio-browser.info` nicht auf | Siehe „Internet auf einer PS5 mit Jailbreak und nanoDNS“ |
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

## Selbst bauen

Du brauchst das [PS5 Payload SDK](https://github.com/ps5-payload-dev/sdk) mit libcurl und mbedTLS in seinem Ordner `target/lib`. Am einfachsten ist ein Docker-Image mit diesem SDK. `PS5_PAYLOAD_SDK` zeigt auf den Ordner des SDK. Wie die Release-Dateien gebaut werden, steht in `.github/workflows/release.yml`, der Ablauf eines Releases in `docs/RELEASE.md`.

```sh
git clone https://github.com/corgan2222/PS5-GTAVI-Free-Radio-FM.git
```

| Befehl | Was er tut | Braucht |
|---|---|---|
| `make` | Alle drei Dateien: `gta6-free-radio-fm.elf` und die zwei Entwicklungs-Payloads | `PS5_PAYLOAD_SDK`, python3 |
| `make one` | Nur `gta6-free-radio-fm.elf` | `PS5_PAYLOAD_SDK`, python3 |
| `make test` | Die Tests auf dem Rechner: C-Tests mit AddressSanitizer und UndefinedBehaviorSanitizer, die Prüfungen der Code-Stücke, die Prüfung der Übersetzungen, die Menü-Vorschau, die Prüfung der Kernel-Sperre | clang oder cc, python3, objdump, node |
| `make preview` | `build/menu-preview`, das Menü auf dem PC gezeichnet | clang oder cc, python3 |
| `node tests/i18n_check.js` | Nur die Übersetzungen der Webseite | node |
| `node tools/screenshots.mjs` | Die Bilder in `docs/img` und die Liste in `docs/SCREENSHOTS.md` | siehe `docs/SCREENSHOTS.md` |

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

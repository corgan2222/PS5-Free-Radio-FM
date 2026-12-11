
# GTA VI - Free Radio FM

Eigene Musik im Radio von GTA VI auf einer PS5 mit Jailbreak.<br>
Einfache Einrichtung ohne Textfiles mit eigener Konfigurations Webseite und Ingame Menu.


<p align="center">
  <a href="https://github.com/corgan2222/PS5-Free-Radio-FM/releases/latest"><img src="https://img.shields.io/badge/Download-ff2d87?style=for-the-badge" alt="Download"></a>
  <a href="https://corgan2222.github.io/PS5-Free-Radio-FM/"><img src="https://img.shields.io/badge/Demo%20der%20Webseite-35e0d0?style=for-the-badge" alt="Demo der Webseite"></a>
  <a href="docs/HANDBUCH_DE.md"><img src="https://img.shields.io/badge/Handbuch-ffcf5c?style=for-the-badge" alt="Handbuch"></a>
  <a href="https://github.com/corgan2222/ps5-payload-manager"><img src="https://img.shields.io/badge/Payload%20Manager%20NG-261a3a?style=for-the-badge" alt="Payload Manager NG"></a>
</p>
<p align="center">
  <a href="https://github.com/corgan2222/PS5-Free-Radio-FM/releases/latest">Download</a> ·
  <a href="https://corgan2222.github.io/PS5-Free-Radio-FM/">Demo der Webseite</a> ·
  <a href="docs/HANDBUCH_DE.md">Handbuch</a> ·
  <a href="https://github.com/corgan2222/ps5-payload-manager">Payload Manager NG</a>
</p>

<p align="center">
  <img src="docs/img/menu-strip.png" width="100%" alt="Vier Ansichten des Menüs im Spiel: SoundCloud, Sender, Musik nach Album, Einstellungen">
</p>

Demo der Webseite: <https://corgan2222.github.io/PS5-Free-Radio-FM/>. Sie läuft mit Beispieldaten, spielt nichts ab und steuert keine PS5.

**Inhalt:** [Was es ist](#was-es-ist) · [Funktionen](#funktionen) · [Voraussetzungen](#voraussetzungen) · [Installation](#installation) · [Weiter im Handbuch](#weiter-im-handbuch)

## Was es ist

Free Radio FM ist ein Payload für eine PS5 mit Jailbreak. Es legt einen eigenen Sender ins Senderrad von GTA VI. Der Sender zeigt den laufenden Titel und ein Bild dazu. Im Fahrzeug hörst du ihn über das Radio des Spiels, zu Fuß über den Audioausgang der PS5.

Die Musik kommt von SoundCloud, aus dem Internetradio, als MP3 von der PS5 oder einem USB-Laufwerk und von Servern in deinem Netzwerk. Eingerichtet wird alles auf einer Webseite, die die PS5 auf Port 9180 anbietet. Im Spiel steuerst du das Radio über ein Menü, eine Einblendung und Tasten am Controller.

<p align="center">
  <img src="docs/img/wheel.png" width="60%" alt="Der Sender Free Radio FM im Senderrad von GTA VI">
</p>

## Funktionen

<table>
<tr>
<td width="50%" valign="top"><b>Quellen</b>
<ul><li>SoundCloud <li>Internetradio </li><li>Senderverzeichnis radio-browser.info</li><li>MP3 von der PS5 und von USB</li> <li>SMB-Freigaben</li> <li>Webordner</li> <li>Jellyfin</li> <li>DLNA <li>M3U-Listen</li><li>Jede Quelle hat einen Browser; eingerichtet wird im Spiel oder auf der Webseite</li></ul>
<a href="docs/HANDBUCH_DE.md#quellen">Mehr im Handbuch</a></td>
<td width="50%" valign="top"><img src="docs/img/web-sources.png" width="100%" alt="Die Webseite: Musikquellen von PS5, USB, Netzwerk, Webordner, DLNA und Jellyfin"></td>
</tr>
<tr>
<td width="50%" valign="top"><b>Menü im Spiel</b>
<ul><li>L1 + R1 + rechts öffnet es über dem Spiel</li><li>Tabs Favoriten, SoundCloud, Sender, Suchen und Musik</li><li>Große Ansicht mit fünf Zeilen oder klassische mit sieben</li><li>Einstellungen hinter OPTIONS</li></ul>
<a href="docs/HANDBUCH_DE.md#im-spiel">Mehr im Handbuch</a></td>
<td width="50%" valign="top" align="center"><img src="docs/img/menu-soundcloud.png" width="48%" alt="Menü, große Ansicht: SoundCloud"> <img src="docs/img/menu-stations.png" width="48%" alt="Menü, große Ansicht: Sender"></td>
</tr>
<tr>
<td width="50%" valign="top"><b>Einblendung</b>
<ul><li>Startet ein neuer Titel, zeigt das Radio die Karte „Läuft gerade“</li><li>Sie bleibt sieben Sekunden, groß oder klein</li><li>Sie nimmt dem Spiel keine Tasten weg</li></ul>
<a href="docs/HANDBUCH_DE.md#im-spiel">Mehr im Handbuch</a></td>
<td width="50%" valign="top"><img src="docs/img/now-playing.png" width="100%" alt="Die Karte „Läuft gerade“ mit einem SoundCloud-Titel"></td>
</tr>
<tr>
<td width="50%" valign="top"><b>Webseite</b>
<ul><li>Läuft auf der PS5 unter <code>http://&lt;PS5-IP&gt;:9180</code></li><li>Jetzt läuft, SoundCloud, Internetradio, Musik, Favoriten und Protokolle</li><li>20 Sprachen, auch auf dem Telefon</li></ul>
<a href="docs/HANDBUCH_DE.md#webseite">Mehr im Handbuch</a></td>
<td width="50%" valign="top"><img src="docs/img/web-top.png" width="100%" alt="Die Webseite: Kopf und Jetzt läuft"></td>
</tr>
<tr>
<td width="50%" valign="top"><b>Favoriten</b>
<ul><li>Titel und Sender aus allen Quellen, höchstens 500</li><li>Dreieck im Menü oder der Stern auf der Webseite</li><li>Im Senderrad eine eigene Quelle</li></ul>
<a href="docs/HANDBUCH_DE.md#favoriten">Mehr im Handbuch</a></td>
<td width="50%" valign="top"><img src="docs/img/web-favorites.png" width="100%" alt="Die Webseite: Favoriten aus allen Quellen"></td>
</tr>
<tr>
<td width="50%" valign="top"><b>Logs</b>
<ul><li>Die Logs der letzten zehn Starts</li><li>Auf der Webseite lesen, herunterladen und kopieren</li><li>Passwörter und Token ersetzt das Radio durch <code>***</code></li></ul>
<a href="docs/HANDBUCH_DE.md#logs">Mehr im Handbuch</a></td>
<td width="50%" valign="top"><img src="docs/img/web-logs.png" width="100%" alt="Die Webseite: Protokolle"></td>
</tr>
<tr>
<td width="50%" valign="top"><b>Senderrad</b>
<ul><li>Ein eigener Sender mit Titel, Quelle und Bild</li><li>R3 wechselt die Quelle, L2 und R2 den Titel</li></ul>
<a href="docs/HANDBUCH_DE.md#im-spiel">Mehr im Handbuch</a></td>
<td width="50%" valign="top"><b>Radios in Räumen</b>
<ul><li>Zu Fuß spielt ein Radio in der Nähe den Sender</li><li>„Beim Aussteigen“ wählt Pause oder Weiterspielen</li></ul>
<a href="docs/HANDBUCH_DE.md#radios-in-räumen-und-das-geparkte-fahrzeug">Mehr im Handbuch</a></td>
</tr>
<tr>
<td colspan="2" valign="top"><b>Sprachen</b>: Menü, Einblendung, Senderrad und Meldungen in 13 Sprachen, die Webseite in 20. <a href="docs/HANDBUCH_DE.md#sprachen">Mehr im Handbuch</a></td>
</tr>
</table>

## Voraussetzungen

- Eine PS5 mit Jailbreak und einem ELF-Loader auf Port 9021. Getestet auf Firmware 12.20.
- GTA VI, `PPSA38500`, Spielversion 01.002.001.
- [ps5-mvfg](https://github.com/Swordpdf/ps5-mvfg) V0.10 oder neuer für Menü und Einblendung. Jedes Release enthält einen Build davon. Starte ihn vor GTA VI.
- Internet für SoundCloud, Internetradio und das Senderverzeichnis, mit [nanoDNS](https://github.com/drakmor/nanoDNS) gegen Sonys Server. Musik von der PS5, von USB und aus dem Heimnetz spielt auch ohne.

Einzelheiten: [Voraussetzungen im Detail](docs/HANDBUCH_DE.md#voraussetzungen-im-detail) und [Internet und nanoDNS](docs/HANDBUCH_DE.md#internet-und-nanodns).

## Installation

Jedes Release enthält diese Dateien:

| Datei | Wofür |
|---|---|
| `gta6-free-radio-fm.elf` | Das Radio: Player, Menü und Webseite in einer Datei |
| `ps5-mvfg-v0.10.elf` | ps5-mvfg V0.10, für Menü und Einblendung; startet vor GTA VI |
| `SHA256SUMS.txt` | Die Prüfsummen aller Dateien |

Für die normale Nutzung brauchst du `gta6-free-radio-fm.elf` und `ps5-mvfg-v0.10.elf`. Die Webseite ist eingebaut; mehr musst du nicht auf die PS5 kopieren.

### Mit Payload Manager NG

[Payload Manager NG](https://github.com/corgan2222/ps5-payload-manager) läuft auf der PS5 auf Port 8084. Du musst nichts herunterladen oder hochladen: Das Radio steht in seiner Payload-Liste.


1. Öffne Payload Manager NG im Browser unter `http://<PS5-IP>:8084`.
2. Wähle das Starter-Paket „GTAVI - Free Radio FM“. Es lädt ps5-mvfg und das Radio und legt die Autoload-Gruppe an.
3. Starte die Gruppe, oder lass sie beim Start der PS5 laden.
4. Starte GTA VI innerhalb von etwa zwei Minuten nach ps5-mvfg.

Ohne Starter-Paket: Installiere das Radio und ps5-mvfg aus der Gruppe „GTAVI“ der Payload-Liste und lege im Tab „Autoload“ unter „Gruppen“ eine Gruppe an, erst ps5-mvfg, dann das Radio.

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

1. Die PS5 meldet „Free Radio FM … geladen“ und „In GTA VI: L1 + R1 + rechts öffnet das Menü“.
2. Öffne `http://<PS5-IP>:9180` in einem Browser im selben Netzwerk. Das Menü zeigt die Adresse und einen QR-Code, wenn du das Touchpad drückst. Nimm die IP-Adresse: Namen mit Punkt wie `ps5.fritz.box` lehnt die Seite ab (siehe [Sicherheit](docs/HANDBUCH_DE.md#sicherheit)).
3. Füge ein SoundCloud-Profil, einen Sender oder eine Musikquelle hinzu.
4. Steig in GTA VI in ein Fahrzeug und dreh das Senderrad auf Free Radio FM.

### Update

Ein neues Release sendest du wie bei der Installation; Payload Manager NG lädt es von selbst. Mehr unter [Update und Beenden](docs/HANDBUCH_DE.md#update-und-beenden).

## Weiter im Handbuch

- [Bedienung](docs/HANDBUCH_DE.md#bedienung): alle Tasten im Fahrzeug, am Radio im Raum, im Menü und auf der Webseite
- [Dateien auf der PS5](docs/HANDBUCH_DE.md#dateien-auf-der-ps5), mit Listen von Hand bearbeiten und Ports
- [So funktioniert es](docs/HANDBUCH_DE.md#so-funktioniert-es)
- [Sicherheit](docs/HANDBUCH_DE.md#sicherheit)
- [Logs und Fehlersuche](docs/HANDBUCH_DE.md#logs-und-fehlersuche)
- [Unterschiede zu GTA6-FM](docs/HANDBUCH_DE.md#unterschiede-zu-gta6-fm)
- [Selbst bauen](docs/HANDBUCH_DE.md#selbst-bauen)
- [Mitwirkende und Dank](docs/HANDBUCH_DE.md#mitwirkende-und-dank)
- [Lizenz](docs/HANDBUCH_DE.md#lizenz)

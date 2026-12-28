<p align="center">
  <img src="docs/bilder/titel.png" alt="Land der Hoffnung" width="100%">
</p>

<p align="center">
  <b>Das Aufbaustrategiespiel von Innonics (1999) – wieder spielbar auf Windows 10/11, macOS und Linux.</b><br>
  <sub>Fenster oder Vollbild · CD-Musik ohne CD-Laufwerk · Intro und Videos · kein Absturz unter Rosetta 2</sub>
</p>

<p align="center">
  <a href="#installation">Installation</a> ·
  <a href="#stand-der-tests--rückmeldungen-willkommen">Stand der Tests</a> ·
  <a href="#fehler-melden">Fehler melden</a> ·
  <a href="#rechtliches">Rechtliches</a> ·
  <a href="#english">English</a>
</p>

---

**Land der Hoffnung** ist ein deutsches Aufbaustrategiespiel aus dem Jahr 1999: Als junger Prinz besiedelt der Spieler ein neues
Land, baut Städte, Handel und Armeen auf und führt sein Volk durch eine Geschichte über viele Kapitel. Auf heutigen Rechnern
lief das Spiel seit vielen Jahren nicht mehr – auf 64-Bit-Windows lässt es sich nicht einmal installieren
([warum](#warum-das-spiel-nicht-mehr-lief)).

Dieses Fanprojekt macht es wieder spielbar.

> [!NOTE]
> Dieses Projekt enthält **kein** Spiel. Benötigt wird die Original-CD oder ein Abbild davon.
> Ein Abbild der deutschen CD (BIN/CUE, mit Musik) liegt im Internet Archive:
> [TOP OF THE GAMES CD6 (German)](https://archive.org/details/ldh_20201223).
> Zur Rechtelage siehe [Rechtliches](#rechtliches).

<p align="center">
  <img src="docs/bilder/landschaft.jpg" alt="Landschaft aus dem Intro" width="100%"><br>
  <sub><i>Aus dem Intro: der Weg nach Breehn.</i></sub>
</p>

## Bilder

Alle Bilder stammen aus dem Spiel, aufgenommen mit diesem Patch auf einem Mac mit Apple Silicon und unter Windows 11.

<table>
  <tr>
    <td width="50%"><img src="docs/bilder/intro.jpg" alt="Intro"><br><sub>Das Intro läuft wieder, mit Bild und Ton.</sub></td>
    <td width="50%"><img src="docs/bilder/hauptmenue.jpg" alt="Hauptmenü"><br><sub>Das Hauptmenü im Fenster, ohne schwarzen Vollbildschirm.</sub></td>
  </tr>
  <tr>
    <td><img src="docs/bilder/einzelspieler.jpg" alt="Einzelspieler-Auswahl"><br><sub>Die Geschichte in Kapiteln, dazu freie Spiele.</sub></td>
    <td><img src="docs/bilder/mission.png" alt="Erste Mission"><br><sub>Erste Mission: „Ihre ersten Regierungsjahre als Prinz“.</sub></td>
  </tr>
  <tr>
    <td><img src="docs/bilder/baumenue.png" alt="Baumenü"><br><sub>Baumenü und Wälder.</sub></td>
    <td><img src="docs/bilder/kueste.png" alt="Küste und Übersichtskarte"><br><sub>Küste und Übersichtskarte (Minimap) werden richtig gezeichnet.</sub></td>
  </tr>
  <tr>
    <td><img src="docs/bilder/haupthaus.png" alt="Das Haupthaus im Herbst"><br><sub>Das Haupthaus: Steuern, Sonderabgaben, Beliebtheit.</sub></td>
    <td><img src="docs/bilder/winter.png" alt="Burg im Winter"><br><sub>Jahreszeiten: die erste Burg im Schnee.</sub></td>
  </tr>
  <tr>
    <td><img src="docs/bilder/spaeter-buergerhaus.png" alt="Spätes Szenario mit Bürgerhaus"><br><sub>„Der Ruf nach Wohlstand“: Haupthaus und Bürgerhaus (Windows 11).</sub></td>
    <td><img src="docs/bilder/spaeter-wald.png" alt="Letztes Szenario im Wald"><br><sub>„Die Hoffnung und das Gold“: eine neue Karte mit dichtem Wald (Windows 11).</sub></td>
  </tr>
</table>

## Was der Patch macht

- **Fenster oder Vollbild** (angepasstes [cnc-ddraw](https://github.com/FunkyFr3sh/cnc-ddraw)),
  inklusive Karte, Minimap und Abspann; im Spiel umschalten mit **Alt+Enter** (Mac: **⌥+Enter**)
- **Größe wählbar:** Das Spiel wird scharf auf 150 %, 200 % … oder bildschirmfüllend vergrößert
  (Mac/Linux: Knopf „Anzeige …“ im Startfenster; Windows: `Anzeige.exe` im Spielordner, Vollbild in 800 × 600)
- **CD-Musik ohne CD-Laufwerk:** Die Audiospuren werden als WAV-Dateien abgespielt
- **Videos:** werden in ein Format umgewandelt, das Windows und Wine heute abspielen
- **Portabel:** Einstellungen (`LOH.INI`) und CD-Daten liegen im Spielordner, kein Schreibzugriff auf `C:\Windows`
- **Stabil:** kein schwarzer Vollbildschirm beim Wechsel zwischen Menü und Spiel, zwei alte Absturzursachen behoben,
  deutlich weniger Prozessorlast
- **macOS:** fertige App mit Wine Staging 11.23, inklusive Fix für Abstürze unter Rosetta 2
- **Installer**, der direkt von CD, ISO oder BIN/CUE installiert und jede Datei prüft

## Installation

### macOS (11 oder neuer): über das Terminal

Programm „Terminal“ öffnen, diese Zeile einfügen und Enter drücken:

```sh
curl -fsSL https://raw.githubusercontent.com/Poridur/Land-der-Hoffnung/main/install/mac.sh | sh
```

Das Skript lädt die neueste Version, legt die App in „Programme“ und startet sie. Beim ersten Start fragt die App
nach der CD oder dem CD-Abbild. Derselbe Befehl aktualisiert später auf eine neue Version, Spielstände bleiben
erhalten. Was das Skript genau tut: [`install/mac.sh`](install/mac.sh).

> [!TIP]
> Warum das Terminal? Die App ist nicht von Apple beglaubigt. Über den Browser geladen, blockiert macOS sie deshalb
> beim ersten Start („… wurde nicht geöffnet“). Über das Terminal geladen, startet sie ohne diesen Umweg.

### Windows 10/11

Unter [Releases](../../releases) `LdH-Patch-…-Windows.zip` laden, entpacken und `Setup.exe` starten. Setup findet
die CD oder öffnet ein Fenster zur Auswahl des Abbilds, legt eine Verknüpfung auf dem Desktop an und kann das Spiel
gleich starten.

Alternativ über PowerShell, ohne SmartScreen-Warnung (installiert nach `%USERPROFILE%\Spiele\LandDerHoffnung`):

```powershell
irm https://raw.githubusercontent.com/Poridur/Land-der-Hoffnung/main/install/windows.ps1 | iex
```

### Linux

Wine installieren (siehe `LIESMICH.txt` im Paket), dann unter [Releases](../../releases)
`LdH-Patch-…-Linux.tar.gz` laden und entpacken, oder im Terminal (installiert nach `~/Spiele/Land-der-Hoffnung`):

```sh
curl -fsSL https://raw.githubusercontent.com/Poridur/Land-der-Hoffnung/main/install/linux.sh | sh
```

Starten mit `./ldh.sh /pfad/zu/LDH.cue`.

### Pakete aus dem Browser

Alle Pakete liegen auch zum direkten Download unter [Releases](../../releases), Details in der `LIESMICH.txt` im
jeweiligen Paket. Weil die Programme nicht kostenpflichtig signiert sind, warnt das System bei Dateien aus dem
Browser beim ersten Start:
- **macOS** 15 und neuer („… wurde nicht geöffnet“): Meldung mit „Fertig“ schließen, dann Systemeinstellungen →
  Datenschutz & Sicherheit → ganz unten „Dennoch öffnen“. Bis macOS 14 genügt Rechtsklick auf die App → „Öffnen“.
  Der Weg über das Terminal (oben) erspart das.
- **Windows** („Der Computer wurde durch Windows geschützt“): „Weitere Informationen“ → „Trotzdem ausführen“.

**Musik:** Ein Abbild im Format **BIN/CUE** enthält die CD-Musik und wird mit Musik installiert.
ISO-Abbilder und kopierte Ordner enthalten keine Audiospuren. Unter Windows spielt das Spiel die
Musik dann von der eingelegten CD.

**Videos:** Die Videos liegen auf der CD im Format Indeo 5 vor, das heutige Systeme nicht mehr abspielen.
Unter Windows bietet `Setup.exe` drei Möglichkeiten an: umwandeln in MS Video 1 (empfohlen, ein mitgelieferter
Umwandler teilt die Arbeit auf alle Prozessorkerne auf – auf einem aktuellen PC etwa 1–2 Minuten), den alten
Indeo-Codec von der CD installieren (nicht empfohlen) oder überspringen. Auf Mac und Linux wandelt der Starter die
Videos mit `ffmpeg` um (Mac: `brew install ffmpeg`). Das Spiel läuft auch ohne Videos.

Unterstützte Version: deutsche Original-CD. Das Datenspur-Abbild hat das Volume-Label `LDH`.

## Stand der Tests – Rückmeldungen willkommen

> [!IMPORTANT]
> Der Patch ist **noch nicht auf allen Systemen vollständig getestet**. Fällt etwas auf – ein Absturz, ein
> Grafikfehler, fehlende Musik, ein unklarer Hinweis oder auch nur „bei mir läuft alles“ – dann
> bitte [ein Issue anlegen](../../issues/new/choose). Jede Rückmeldung hilft.

| System | Geprüft | Noch offen |
|---|---|---|
| **Linux** (Wine 10) | Installation, Intro, Menü, erste Mission der Geschichte, Speichern und Laden, 60 Minuten Mission ohne Fehler | andere Distributionen und Wine-Versionen |
| **macOS** (Apple Silicon) | Installation aus dem Patch-Paket von BIN/CUE, Intro, Menü, Credits, Missionen, Bauen, Speichern und Laden, Videos, Fenster und Vollbild, EXIT | längeres Spiel, Intel-Macs |
| **Windows 11** | Installation von BIN/CUE mit Videoumwandlung, Intro, Menü, Missionen, Bauen, Speichern und Laden, Fenster und Vollbild (Alt+Enter), EXIT | Ton, längeres Spiel, Windows 10 |

Prüflisten zum Mitmachen: [`docs/WINDOWS-TEST.md`](docs/WINDOWS-TEST.md) und [`docs/MAC-TEST.md`](docs/MAC-TEST.md).

## Fehler melden

1. Leere Datei `debug.on` in den Spielordner legen und das Spiel starten.
2. Den Fehler nachstellen.
3. Die Dateien `ldhmm_*.log` aus dem Spielordner an das [Issue](../../issues/new/choose) hängen,
   dazu System, Paket und die Schritte bis zum Fehler.

Auf dem Mac geht das auch mit dem Befehl
`LDH_DEBUG=1 "/Applications/Land der Hoffnung.app/Contents/MacOS/LandDerHoffnung"`; das Protokoll des Starters liegt in
`~/Library/Application Support/Land der Hoffnung/launcher.log`.

## Selbst bauen (macOS oder Linux)

- **Linux** (Windows- und Linux-Paket): `sudo apt install mingw-w64 make gcc zip ffmpeg`
- **macOS** (alle Pakete): Homebrew mit `mingw-w64` und `ffmpeg`, Xcode Command Line Tools,
  [Gcenx Wine Staging 11.23](https://github.com/Gcenx/macOS_Wine_builds/releases), dessen Pfad in `WINE_APP` steht

```sh
./build.sh                   # Patch-Pakete -> dist/
./build.sh --full LDH.CUE    # zusätzlich Komplettpakete (nur privat!)
```

Tests ohne Spieldaten: `python3 tests/test_setup.py` (Installer), `tests/test_ldhmm.sh` (Musik, unter Wine),
`tests/test_ddraw.sh` (Bildausgabe, unter Wine), `tests/test_tonverlust.sh` (Tongerät fällt aus, unter Wine),
`tests/test_starter.sh` (Starter für Linux und Mac mit nachgemachten Systembefehlen).

## Aufbau

| Pfad | Inhalt |
|---|---|
| `src/ldhmm/` | `ldhmm.dll`: CD-Audio-Emulation, portable Pfade, Fensterfixes (wird statt `winmm.dll` geladen) |
| `src/setup/` | Installer `ldhsetup` (Windows und macOS), entpackt das TG-Byte-Setup-Archiv selbst |
| `src/video/` | `ffmpeg-win.sh`: baut den Video-Umwandler für Setup (minimales ffmpeg); `cinepak.sh`: Videos der Komplettpakete |
| `third_party/cnc-ddraw/` | angepasstes cnc-ddraw, Änderungen in `LDH-CHANGES.md` |
| `third_party/wine-wow64fix/` | Rosetta-2-Fix für Wine (nur Mac) |
| `data/` | `ddraw.ini`, Vorlage für `LOH.INI` |
| `platform/` | Starter und Anleitungen für Windows, macOS und Linux |
| `install/` | Installation über das Terminal (macOS, Linux) und PowerShell (Windows) |
| `tests/` | Tests ohne Spieldaten |
| `docs/` | Prüflisten für Mac und Windows, Bilder |

Änderungen an den Spiel-EXEs (als Byte-Patch mit CRC-Prüfung im Installer):
- `START.exe`, `MENU.exe`, `Ldh.exe`, `Server.exe`: Import `winmm.dll` → `ldhmm.dll`
- `Ldh.exe`: kein `SetBounds` auf Bildschirmgröße beim Aktivieren (verhindert schwarzes Vollbild)
- `MENU.exe`, `Ldh.exe`: Delphi-4-Fehler in `TThread` behoben (`Finished` wurde vor `DoTerminate` gesetzt → gelegentlicher Absturz beim Menüstart)
- `MENU.exe`: EXIT beendet sofort (kein Warten auf das Ende des Abschieds-Sounds, kürzeres Ausblenden der Musik)

## Warum das Spiel nicht mehr lief

Das größte Hindernis steckt schon im Installer: Das Setup auf der CD (`INSTALL\DISK1\SETUP.EXE`) ist ein
**16-Bit-Programm für Windows 3.x**. 64-Bit-Windows kann solche Programme grundsätzlich nicht ausführen – das Spiel lässt
sich auf Windows 10/11 also gar nicht erst installieren. Dazu kommen weitere Altlasten aus dem Jahr 1999:

| Problem im Original | Lösung im Patch |
|---|---|
| Installer ist ein 16-Bit-Programm, startet auf 64-Bit-Windows nicht | eigener Installer `ldhsetup` entpackt das Setup-Archiv selbst, direkt von CD, ISO oder BIN/CUE, und prüft jede Datei |
| Videos im Format Indeo 5 – der Codec gehört seit Jahren nicht mehr zu Windows und läuft unter Wine nicht | Windows: Setup wandelt die Videos auf Wunsch in MS Video 1 um (nutzt alle Prozessorkerne); Mac/Linux: Umwandlung durch den Starter |
| Musik als CD-Audiospuren, abgespielt über das CD-Laufwerk – ohne Laufwerk keine Musik | `ldhmm.dll` spielt die Spuren als WAV-Dateien von der Festplatte |
| Einstellungen in `C:\Windows` – heute nur mit Administratorrechten | Einstellungen und CD-Daten im Spielordner |
| Exklusiver DirectDraw-Vollbildmodus und ein schwarzes, bildschirmfüllendes Hilfsfenster bei jedem Programmwechsel | Fenster oder Vollbild über angepasstes cnc-ddraw, Hilfsfenster unsichtbar |
| Fehler in der Thread-Verwaltung von Delphi 4 – auf schnellen Mehrkern-Rechnern gelegentlicher Absturz beim Menüstart | Byte-Patch in `MENU.exe` und `Ldh.exe` (Reihenfolge wie ab Delphi 5) |
| Leerlauf-Schleife hält einen Prozessorkern dauerhaft unter Volllast | kurze Pausen, wenn keine Nachrichten anliegen |
| Auf Rechnern mit viel Arbeitsspeicher meldet das Menü „You have only -1 K of page memory!“ und bleibt hängen | Speicherabfrage wird abgefangen und auf knapp 2 GB begrenzt |

## Rechtliches

Der Code dieses Projekts steht unter der MIT-Lizenz (`LICENSE`), Fremdkomponenten siehe `THIRD-PARTY.md`. Die Lizenz gilt nur für diesen Code, nicht für das Spiel selbst.

„Land der Hoffnung“ erschien 1999 bei der Innonics GmbH aus Hannover. Über die Firma wurde 2002 das Insolvenzverfahren
eröffnet. Wer die Rechte am Spiel heute hält, konnten wir nicht herausfinden; einen Rechteinhaber haben wir nicht ermittelt.
Das Spiel wird seit vielen Jahren nicht mehr verkauft und lief auf heutigen Rechnern nicht mehr.

Dies ist ein reines Fanprojekt ohne Gewinnabsicht. Es soll ein Stück deutscher Spielegeschichte wieder spielbar machen.
Es verteilt keine Spieldaten: Der Patch enthält nur eigenen Code und freie Fremdkomponenten. Das Abbild im Internet Archive
stammt nicht von uns, wir verlinken es nur.

**Rechteinhaber gesucht:** Wer die Rechte an „Land der Hoffnung“ hält oder weiß, wer sie hat, meldet sich bitte über
ein Issue in diesem Repository. Wir arbeiten gern zusammen, etwa an einer offiziellen Neuveröffentlichung, und nehmen den
Link oder das Projekt auf Wunsch sofort herunter.

Dieses Projekt steht in keiner Verbindung zur Innonics GmbH oder heutigen Rechteinhabern.

---

## English

**Land der Hoffnung** ("Land of Hope", Innonics, 1999) is a German city-building and strategy game. It has not run on
modern computers for many years – its installer is a 16-bit Windows 3.x program that 64-bit Windows cannot run at all. This fan project makes it playable again on **Windows 10/11**, **macOS** (Intel and
Apple Silicon) and **Linux**: windowed or fullscreen with sharp scaling, CD music without a CD drive, working intro
videos, no black screens between menu and game, and a fix for crashes under Rosetta 2 on Apple Silicon.

- The game itself is **in German only**; this patch does not translate it.
- The patch contains **no game data**. You need the original German CD or an image of it. A BIN/CUE image (with music)
  is available on the Internet Archive: [TOP OF THE GAMES CD6 (German)](https://archive.org/details/ldh_20201223).
- **macOS:** open Terminal and run
  `curl -fsSL https://raw.githubusercontent.com/Poridur/Land-der-Hoffnung/main/install/mac.sh | sh`.
  It installs the app to Applications and starts it. The app is not notarized by Apple, so a copy downloaded with a
  browser is blocked on first launch (macOS 15+: allow it under System Settings → Privacy & Security → "Open Anyway").
- **Windows:** download the zip from [Releases](../../releases), unzip and run `Setup.exe`; it finds the CD or asks
  for the image and creates a desktop shortcut. Or in PowerShell:
  `irm https://raw.githubusercontent.com/Poridur/Land-der-Hoffnung/main/install/windows.ps1 | iex`.
- **Linux:** install Wine, then download from [Releases](../../releases) or run
  `curl -fsSL https://raw.githubusercontent.com/Poridur/Land-der-Hoffnung/main/install/linux.sh | sh`,
  and start with `./ldh.sh /path/to/LDH.cue`.
- **Not fully tested yet** (Windows: tested briefly on Windows 11 only). Please report anything you notice – crashes, graphics glitches,
  missing music, or simply "works for me" – in an [issue](../../issues/new/choose). English is fine.

**Rights:** The game was published in 1999 by Innonics GmbH (Hanover, Germany); insolvency proceedings were opened in
2002. We could not find out who holds the rights today. This is a non-commercial fan project and distributes no game
data. If you hold the rights or know who does, please open an issue – we are happy to cooperate and will take down the
link or the project on request.

The code of this project is MIT-licensed (see `LICENSE`); third-party components are listed in `THIRD-PARTY.md`.

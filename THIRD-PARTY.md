# Fremdkomponenten

| Komponente | Lizenz | Quelle |
|---|---|---|
| cnc-ddraw 7.1.0.0 (angepasst, `ddraw.dll`) | MIT, © FunkyFr3sh | https://github.com/FunkyFr3sh/cnc-ddraw – Änderungen: `third_party/cnc-ddraw/LDH-CHANGES.md` |
| Wine Staging 11.23 (nur Mac-Pakete) | LGPL 2.1+ | https://gitlab.winehq.org/wine/wine, macOS-Build: https://github.com/Gcenx/macOS_Wine_builds |
| `wow64cpu.dll` mit Rosetta-2-Fix (nur Mac-Pakete) | LGPL 2.1+ | Wine 11.23 + `third_party/wine-wow64fix/rosetta.patch` |
| Bibliotheken im Wine-Paket (GStreamer, MoltenVK, SDL2, GnuTLS u. a.) | jeweilige Lizenzen (LGPL/Apache/zlib/…) | siehe Gcenx-Build |
| FFmpeg 7.1, minimal gebaut (`ffmpeg-ldh.exe`, nur Windows-Paket: Indeo 5 lesen, MS Video 1 schreiben) | LGPL 2.1+ (Text: `files/ffmpeg-LGPL.txt`) | https://ffmpeg.org/releases/ffmpeg-7.1.tar.xz, unverändert; Bauanleitung und Einstellungen: `src/video/ffmpeg-win.sh` |
| Deflate-Dekoder in `src/setup/inflate.c` | eigene Umsetzung nach dem Vorbild von puff.c (zlib-Lizenz, Mark Adler) | https://github.com/madler/zlib/tree/develop/contrib/puff |

„Land der Hoffnung“ © 1999 Innonics GmbH bzw. heutige Rechteinhaber.

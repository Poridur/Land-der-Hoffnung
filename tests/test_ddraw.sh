#!/usr/bin/env bash
# Prüft ddraw.dll unter Wine ohne Spieldaten: Bild im Kindfenster, Speicher bleibt gleich. Vorher ./build.sh.
#   WINEPREFIX=/pfad/zu/testprefix tests/test_ddraw.sh NEUER_ARBEITSORDNER [Sekunden]
set -euo pipefail
ROOT="$(cd "$(dirname "$0")/.." && pwd)"
[ -n "${1:-}" ] && [ ! -e "$1" ] || { echo "Aufruf: $0 NEUER_ARBEITSORDNER [Sekunden]"; exit 2; }
mkdir -p "$1"; cp "$ROOT/third_party/cnc-ddraw/ddraw.dll" "$ROOT/data/ddraw.ini" "$1/"
i686-w64-mingw32-gcc -O2 -Wall -static -s -o "$1/ddtest.exe" "$ROOT/tests/ddtest.c" -L "$ROOT/third_party/cnc-ddraw" -lddraw -lgdi32
cd "$1"; WINEDLLOVERRIDES="mscoree,mshtml=;ddraw=n,b" exec wine ddtest.exe "${2:-20}"

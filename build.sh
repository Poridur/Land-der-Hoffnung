#!/usr/bin/env bash
# Baut alle Pakete von ldh-port (macOS oder Linux; läuft auch mit der alten bash 3.2 des Mac).
#
#   ./build.sh                       nur Patch-Pakete
#   ./build.sh --full /pfad/LDH.cue  zusätzlich Komplettpakete (enthalten das Spiel, nur privat!)
#
# Benötigt: mingw-w64 (i686), make, zip, für --full auch ffmpeg.
#   macOS: brew install mingw-w64 ffmpeg     Debian/Ubuntu: apt install mingw-w64 make zip ffmpeg gcc
# Die Mac-Pakete entstehen nur auf einem Mac (Wine-App, universelles Programm, Symbol).
#
# Umgebungsvariablen:
#   WINE_APP   Gcenx "Wine Staging.app" 11.23 (Standard: ../tools/wine-staging-11.23/Wine Staging.app)
#   JOBS       parallele Übersetzungen (Standard: 4)
set -euo pipefail
cd "$(dirname "$0")"
ROOT="$PWD"
VERSION="$(cat VERSION)"
B="$ROOT/build"; DIST="$ROOT/dist"
JOBS="${JOBS:-4}"
WINE_APP="${WINE_APP:-$ROOT/../tools/wine-staging-11.23/Wine Staging.app}"
MAC=0; [ "$(uname -s)" = Darwin ] && MAC=1

step() { printf '==> %s\n' "$*"; }
die() { echo "FEHLER: $*" >&2; exit 1; }

FULL=""
while [ $# -gt 0 ]; do
  case "$1" in
    --full)
      [ -f "${2:-}" ] || die "--full braucht eine vorhandene .cue-Datei"
      FULL="$(cd "$(dirname "$2")" && pwd)/$(basename "$2")"; shift 2 ;;
    *) die "unbekannt: $1" ;;
  esac
done

for t in i686-w64-mingw32-gcc x86_64-w64-mingw32-gcc make zip curl; do command -v "$t" >/dev/null || die "$t fehlt"; done
[ -z "$FULL" ] || command -v ffmpeg >/dev/null || die "ffmpeg fehlt (für --full)"
[ $MAC = 0 ] || [ -d "$WINE_APP" ] || die "Wine-App nicht gefunden: $WINE_APP (WINE_APP setzen)"

# Pakete ohne Benutzernamen und ohne Mac-Zusatzdaten ($DIST ist leer, wird unten neu angelegt)
zipdir() {   # zipdir ORDNER ZIEL.zip
  if [ $MAC = 1 ]; then (cd "$(dirname "$1")" && ditto -c -k --norsrc --noextattr --keepParent "$(basename "$1")" "$2")
  else (cd "$(dirname "$1")" && zip -qrX "$2" "$(basename "$1")"); fi
}
tardir() {   # tardir ORDNER ZIEL.tar.gz
  if [ $MAC = 1 ]; then (cd "$(dirname "$1")" && COPYFILE_DISABLE=1 tar --no-xattrs --uid 0 --gid 0 --uname root --gname root -czf "$2" "$(basename "$1")")
  else tar --owner=root:0 --group=root:0 -C "$(dirname "$1")" -czf "$2" "$(basename "$1")"; fi
}
md5of() { if [ $MAC = 1 ]; then md5 -q "$1"; else md5sum "$1" | cut -d' ' -f1; fi; }

rm -rf "${ROOT:?}/build/stage" "${ROOT:?}/build/files" "${ROOT:?}/dist"
mkdir -p "$B/stage" "$DIST" "$B/cache"

# ---------------------------------------------------------------- Programme
step "ldhmm.dll"
make -s -C src/ldhmm -B
step "ddraw.dll (cnc-ddraw)"
make -s -C third_party/cnc-ddraw -j"$JOBS" >"$B/cnc-ddraw.log" 2>&1 || { tail -40 "$B/cnc-ddraw.log"; die "cnc-ddraw"; }
step "Setup.exe, Anzeige.exe"
make -s -C src/setup -B
make -s -C src/anzeige -B
step "ldhsetup für dieses System"
if [ $MAC = 1 ]; then
  clang -O2 -Wall -arch arm64 -arch x86_64 -mmacosx-version-min=11.0 -o "$B/ldhsetup" src/setup/ldhsetup.c src/setup/inflate.c
else
  cc -O2 -Wall -Wno-format-truncation -o "$B/ldhsetup" src/setup/ldhsetup.c src/setup/inflate.c
fi

FILES="$B/files"; mkdir -p "$FILES"
cp src/ldhmm/ldhmm.dll third_party/cnc-ddraw/ddraw.dll data/ddraw.ini data/LOH.INI "$FILES/"

docs() { cp LICENSE THIRD-PARTY.md "$1/"; }

# ---------------------------------------------------------------- Mac-App
make_app() {   # make_app ZIEL.app [Spielordner]
  local app="$1" game="${2:-}" c="$1/Contents"
  mkdir -p "$c/MacOS" "$c/Resources/ldh"
  sed "s/@VERSION@/$VERSION/" platform/mac/Info.plist > "$c/Info.plist"
  cp platform/mac/launcher.zsh "$c/MacOS/LandDerHoffnung"; chmod +x "$c/MacOS/LandDerHoffnung"
  # Wine ohne Mono/Gecko, mit Rosetta-Fix
  # ditto statt rsync (openrsync stuerzt an den Symlinks im GStreamer.framework ab)
  ditto "$WINE_APP/Contents/Resources/wine" "$c/Resources/wine"
  rm -rf "${app:?}/Contents/Resources/wine/share/wine/mono" "${app:?}/Contents/Resources/wine/share/wine/gecko"
  local w64="$c/Resources/wine/lib/wine/x86_64-windows"
  rm -f "${w64:?}/wow64cpu.dll.orig"; cp third_party/wine-wow64fix/wow64cpu.dll "$w64/wow64cpu.dll"
  if [ -n "$game" ]; then
    ditto "$game" "$c/Resources/game"
    if [ -f "$B/cache/LDH.icns" ]; then cp "$B/cache/LDH.icns" "$c/Resources/LDH.icns"; fi
  else
    cp "$B/ldhsetup" "$c/Resources/ldh/"; cp -R "$FILES" "$c/Resources/ldh/files"
  fi
}

# ---------------------------------------------------------------- Patch-Pakete
step "Video-Umwandler für Setup (minimales ffmpeg, Windows 64 Bit)"
src/video/ffmpeg-win.sh "$B/ffmpeg-ldh.exe" "$B/cache/ffmpeg"
step "Patch Windows"
P="$B/stage/LdH-Patch-$VERSION-Windows"; mkdir -p "$P"
cp src/setup/ldhsetup.exe "$P/Setup.exe"; cp -R "$FILES" "$P/files"; cp src/anzeige/Anzeige.exe "$P/files/"
cp "$B/ffmpeg-ldh.exe" "$B/ffmpeg-LGPL.txt" "$P/files/"
cp platform/windows/LIESMICH-Patch.txt "$P/LIESMICH.txt"; docs "$P"
zipdir "$P" "$DIST/${P##*/}.zip"

step "Patch Linux"
P="$B/stage/LdH-Patch-$VERSION-Linux"; mkdir -p "$P"
cp platform/linux/ldh.sh src/setup/ldhsetup.exe "$P/"; chmod +x "$P/ldh.sh"; cp -R "$FILES" "$P/files"
cp platform/linux/LIESMICH.txt "$P/LIESMICH.txt"; docs "$P"
tardir "$P" "$DIST/${P##*/}.tar.gz"

if [ $MAC = 1 ]; then
  step "Patch macOS"
  P="$B/stage/LdH-Patch-$VERSION-macOS"; mkdir -p "$P"
  make_app "$P/Land der Hoffnung.app"
  cp platform/mac/LIESMICH.txt "$P/LIESMICH.txt"; docs "$P"
  zipdir "$P" "$DIST/${P##*/}.zip"
else
  step "Patch macOS: übersprungen (geht nur auf einem Mac)"
fi

# ---------------------------------------------------------------- Komplettpakete
if [ -n "$FULL" ]; then
  step "Spiel installieren aus $FULL"
  G="$B/game"; rm -rf "${ROOT:?}/build/game"
  "$B/ldhsetup" --yes --files "$FILES" "$FULL" "$G" >"$B/setup.log" || { tail -5 "$B/setup.log"; die "Installation"; }

  # Cinepak kann Windows (iccvid.dll) und Wine von Haus aus; das Bild ist deutlich besser als mit MS Video 1.
  # Das dauert beim ersten Mal über eine Stunde, danach kommt alles aus build/cache.
  step "Videos umwandeln (Indeo 5 -> Cinepak, mit Zwischenspeicher; Intro beim ersten Mal über eine Stunde)"
  while IFS= read -r v; do
    key="$(md5of "$v")"
    if [ ! -f "$B/cache/$key.avi" ]; then
      echo "  ${v##*/} ..."
      src/video/cinepak.sh "$v" "$B/cache/$key.avi" "$B/cache/$key.teile" </dev/null
    fi
    cp "$B/cache/$key.avi" "$v"
  done < <(find "$G/VIDEO" "$G/CD/DATA/VIDEO" -maxdepth 1 -type f -iname '*.avi')
  touch "$G/.videos-ok"
  rm -f "${G:?}"/*.orig

  if [ $MAC = 1 ] && [ ! -f "$B/cache/LDH.icns" ]; then
    I="$B/cache/LDH.iconset"; mkdir -p "$I"
    sips -s format png -c 460 460 --cropOffset 120 170 "$G/GRAPH/load600.bmp" --out "$B/cache/icon.png" >/dev/null && sips -z 512 512 "$B/cache/icon.png" >/dev/null || true
    for s in 16 32 128 256 512; do
      sips -z $s $s "$B/cache/icon.png" --out "$I/icon_${s}x${s}.png" >/dev/null || true
      sips -z $((s*2)) $((s*2)) "$B/cache/icon.png" --out "$I/icon_${s}x${s}@2x.png" >/dev/null || true
    done
    iconutil -c icns "$I" -o "$B/cache/LDH.icns" || true
  fi

  step "Komplett Windows"
  P="$B/stage/LdH-Komplett-$VERSION-Windows"; mkdir -p "$P"
  cp -Rp "$G" "$P/Land der Hoffnung"; cp src/anzeige/Anzeige.exe "$P/Land der Hoffnung/"
  cp platform/windows/LIESMICH-Komplett.txt "$P/LIESMICH.txt"; docs "$P"
  zipdir "$P" "$DIST/${P##*/}.zip"

  step "Komplett Linux"
  P="$B/stage/LdH-Komplett-$VERSION-Linux"; mkdir -p "$P"
  cp platform/linux/ldh.sh "$P/"; chmod +x "$P/ldh.sh"; cp -Rp "$G" "$P/LDH"
  cp platform/linux/LIESMICH.txt "$P/LIESMICH.txt"; docs "$P"
  tardir "$P" "$DIST/${P##*/}.tar.gz"

  if [ $MAC = 1 ]; then
    step "Komplett macOS"
    P="$B/stage/LdH-Komplett-$VERSION-macOS"; mkdir -p "$P"
    make_app "$P/Land der Hoffnung.app" "$G"
    cp platform/mac/LIESMICH.txt "$P/LIESMICH.txt"; docs "$P"
    zipdir "$P" "$DIST/${P##*/}.zip"
  fi
fi

step "Fertig"
rm -rf "${ROOT:?}/build/stage" "${ROOT:?}/build/game"   # Zwischenstände aufräumen (Cache bleibt)
ls -lh "$DIST"

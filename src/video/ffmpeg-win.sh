#!/usr/bin/env bash
# Baut den Video-Umwandler für Setup.exe (Windows, 64 Bit): ein minimales ffmpeg, das nur Indeo 5 lesen und
# MS Video 1 schreiben kann (beides kann jedes Windows abspielen, Indeo 5 nicht). LGPL 2.1, ohne GPL-Teile.
#   src/video/ffmpeg-win.sh ZIELDATEI.exe [ZWISCHENORDNER]
# Der Quellcode wird von ffmpeg.org geladen und über die Prüfsumme kontrolliert; das Ergebnis bleibt im
# Zwischenordner und wird nur neu gebaut, wenn sich Version oder Einstellungen ändern.
set -euo pipefail
[ $# -ge 1 ] || { echo "Aufruf: $0 ZIEL.exe [ZWISCHENORDNER]" >&2; exit 2; }
OUT="$1"; C="${2:-$(dirname "$0")/../../build/ffmpeg}"
V=7.1
SHA=40973d44970dbc83ef302b0609f2e74982be2d85916dd2ee7472d30678a7abe6
CFG=(--target-os=mingw32 --arch=x86_64 --cross-prefix=x86_64-w64-mingw32- --enable-cross-compile
     --disable-x86asm --disable-everything --disable-doc --disable-network --disable-autodetect
     --disable-ffplay --disable-ffprobe --enable-static --disable-shared --disable-debug --enable-swscale
     --enable-decoder=indeo5 --enable-encoder=msvideo1 --enable-demuxer=avi,concat --enable-muxer=avi
     --enable-protocol=file --enable-filter=scale,format,null,anull,trim,setpts
     --extra-cflags=-O3 --extra-ldflags=-static)
KEY="$(printf '%s ' "$V" "${CFG[@]}" | (md5 -q 2>/dev/null || md5sum | cut -d' ' -f1))"
mkdir -p "$C"
if [ ! -f "$C/ffmpeg-$KEY.exe" ]; then
  command -v x86_64-w64-mingw32-gcc >/dev/null || { echo "FEHLER: x86_64-w64-mingw32-gcc fehlt (mingw-w64)" >&2; exit 1; }
  T="$C/ffmpeg-$V.tar.xz"
  if [ ! -f "$T" ]; then curl -sSfL -o "$T.neu" "https://ffmpeg.org/releases/ffmpeg-$V.tar.xz"; mv "$T.neu" "$T"; fi
  got="$( (shasum -a 256 "$T" 2>/dev/null || sha256sum "$T") | cut -d' ' -f1)"
  [ "$got" = "$SHA" ] || { rm -f "$T"; echo "FEHLER: Prüfsumme von ffmpeg-$V.tar.xz falsch" >&2; exit 1; }
  W="$(mktemp -d)"; trap 'rm -rf "$W"' EXIT    # ffmpeg baut nicht in Pfaden mit Leerzeichen
  mkdir -p "$W/bau"; tar -xJf "$T" -C "$W"
  ( cd "$W/bau" && "../ffmpeg-$V/configure" "${CFG[@]}" >configure.log 2>&1 && make -j"${JOBS:-4}" ffmpeg.exe >make.log 2>&1 ) \
    || { tail -20 "$W/bau/configure.log" "$W/bau/make.log" 2>/dev/null; echo "FEHLER: ffmpeg-Bau" >&2; exit 1; }
  x86_64-w64-mingw32-strip -o "$C/ffmpeg-$KEY.exe" "$W/bau/ffmpeg.exe"
  cp "$W/ffmpeg-$V/COPYING.LGPLv2.1" "$C/COPYING.LGPLv2.1"
fi
cp "$C/ffmpeg-$KEY.exe" "$OUT"
cp "$C/COPYING.LGPLv2.1" "$(dirname "$OUT")/ffmpeg-LGPL.txt"

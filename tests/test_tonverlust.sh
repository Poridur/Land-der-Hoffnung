#!/usr/bin/env bash
# Prüft ldhmm.dll, wenn die Tonausgabe während der Musik verschwindet und wiederkommt. Eigener stummer Tonserver, nichts zu hören.
#   WINEPREFIX=/pfad/zu/testprefix tests/test_tonverlust.sh NEUER_ARBEITSORDNER     braucht pulseaudio und wine
set -euo pipefail
ROOT="$(cd "$(dirname "$0")/.." && pwd)"
[ -n "${1:-}" ] && [ ! -e "$1" ] || { echo "Aufruf: $0 NEUER_ARBEITSORDNER"; exit 2; }
mkdir -p "$1/MUSIC" "$1/ton"; cd "$1"; W="$PWD"
cp "$ROOT/src/ldhmm/ldhmm.dll" .; touch debug.on
i686-w64-mingw32-gcc -O2 -Wall -static -s -o mcitest.exe "$ROOT/tests/mcitest.c" -luser32
ffmpeg -nostdin -v error -f lavfi -i sine=440:d=30 -ac 2 -ar 44100 -c:a pcm_s16le -bitexact MUSIC/Track02.wav
printf '1 0 150 300\n2 1 450 2250\n' > MUSIC/cdtoc.txt
S="$(mktemp -u /tmp/ldh-ton-XXXX)"
server() { env -u PULSE_SERVER HOME="$W/ton" XDG_RUNTIME_DIR="$W/ton" pulseaudio -n --daemonize=no --exit-idle-time=-1 --use-pid-file=no \
  --load="module-null-sink sink_name=stumm" --load="module-native-protocol-unix socket=$S auth-anonymous=1" >/dev/null 2>&1 & P=$!; }
trap 'kill $P 2>/dev/null || true; rm -f "$S"' EXIT
"${WINESERVER:-/usr/lib/x86_64-linux-gnu/wine/wineserver}" -k 2>/dev/null || true
server; sleep 2; export PULSE_SERVER="unix:$S"
wine mcitest.exe lang & M=$!
sleep 14; echo "-- Tonserver aus"; kill -9 $P; rm -f "$S"; sleep 9; echo "-- Tonserver an"; server
r=0; wait $M || r=$?
tr -d '\r' < "$(ls ldhmm_*.log)" | grep -iE 'ton|waveout'
grep -q 'Tonausgabe wieder da' ldhmm_*.log && echo "ok     Ton kam während des Stücks wieder" || { echo "FEHLER Ton kam nicht wieder"; r=1; }
exit $r

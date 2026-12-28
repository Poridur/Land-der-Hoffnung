#!/usr/bin/env bash
# Wandelt ein AVI nach Cinepak um. Der Cinepak-Encoder von ffmpeg schafft bei 640x480 nur etwa ein halbes Bild je Sekunde
# und nutzt nur einen Kern; deshalb Stücke gleichzeitig umwandeln und ohne neue Kodierung zusammensetzen.
#   src/video/cinepak.sh EINGABE.avi AUSGABE.avi [ZWISCHENORDNER]
# Fertige Stücke bleiben im Zwischenordner, bis das Ergebnis geprüft ist: ein abgebrochener Lauf geht dort weiter.
# VIDEO_JOBS: gleichzeitige Stücke (Standard 3).
set -euo pipefail
[ $# -ge 2 ] || { echo "Aufruf: $0 EINGABE.avi AUSGABE.avi [ZWISCHENORDNER]" >&2; exit 2; }
IN="$1"; OUT="$2"; T="${3:-$2.teile}"
N=250                                   # Bilder je Stück
frames() { ffprobe -v error -count_packets -select_streams v:0 -show_entries stream=nb_read_packets -of csv=p=0 "$1" | tr -dc 0-9; }
total="$(frames "$IN")"; [ "${total:-0}" -gt 0 ] || { echo "FEHLER: kein Bild in $IN" >&2; exit 1; }
mkdir -p "$T"
export IN T N

part() {   # part NUMMER: ein Stück; erst unter anderem Namen, damit kein halbes liegen bleibt
  local o; o="$T/$(printf %04d "$1").avi"
  [ ! -f "$o" ] || return 0
  # vom Anfang dekodieren und abzählen (schnell): Springen träfe bei Indeo 5 nicht immer das richtige Bild
  ffmpeg -nostdin -y -v error -i "$IN" -map 0:v:0 -an -vf "select=gte(n\,$(($1 * N))),setpts=N/FRAME_RATE/TB" -frames:v "$N" \
    -c:v cinepak -q:v 8 -f avi "$o.neu" && mv "$o.neu" "$o"
}
export -f part
i=0; while [ $((i * N)) -lt "$total" ]; do echo $i; i=$((i + 1)); done | xargs -P "${VIDEO_JOBS:-3}" -n 1 bash -c 'part "$0"'

i=0; : > "$T/liste.txt"
while [ $((i * N)) -lt "$total" ]; do printf "file '%04d.avi'\n" $i >> "$T/liste.txt"; i=$((i + 1)); done
ffmpeg -nostdin -y -v error -f concat -i "$T/liste.txt" -i "$IN" -map 0:v:0 -map "1:a?" -c copy -f avi "$OUT.neu"
got="$(frames "$OUT.neu")"
[ "$got" = "$total" ] || { echo "FEHLER: $OUT hat $got statt $total Bilder" >&2; exit 1; }
mv "$OUT.neu" "$OUT"
rm -rf "${T:?}"

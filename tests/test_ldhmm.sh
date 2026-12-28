#!/usr/bin/env bash
# Prüft ldhmm.dll unter Wine ohne Spieldaten (Musik, portable Pfade). Vorher bauen: make -C src/ldhmm
#   WINEPREFIX=/pfad/zu/testprefix tests/test_ldhmm.sh ARBEITSORDNER
# ARBEITSORDNER muss neu sein; er bleibt zum Nachsehen liegen.
set -euo pipefail
ROOT="$(cd "$(dirname "$0")/.." && pwd)"
[ -n "${1:-}" ] && [ ! -e "$1" ] || { echo "Aufruf: $0 NEUER_ARBEITSORDNER"; exit 2; }
G="$1/Spiel mit ä/LDH"; mkdir -p "$G/MUSIC" "$G/CD/DATA"
cp "$ROOT/src/ldhmm/ldhmm.dll" "$ROOT/data/LOH.INI" "$G/"; touch "$G/debug.on"; echo x > "$G/CD/DATA/probe.txt"
i686-w64-mingw32-gcc -O2 -Wall -static -s -o "$G/mcitest.exe" "$ROOT/tests/mcitest.c" -luser32
python3 - "$G/MUSIC" <<'Y'
import math, struct, sys, wave
start = 150; toc = [f"1 0 {start} 300"]; start += 300
for t, sec, hz in ((2, 2, 440), (3, 2, 880), (4, 1, 1320)):
    w = wave.open(f"{sys.argv[1]}/Track{t:02d}.wav", "wb"); w.setnchannels(2); w.setsampwidth(2); w.setframerate(44100)
    w.writeframes(b"".join(struct.pack("<hh", v, v) for v in (int(8000 * math.sin(2 * math.pi * hz * i / 44100)) for i in range(44100 * sec)))); w.close()
    toc.append(f"{t} 1 {start} {75 * sec}"); start += 75 * sec
open(f"{sys.argv[1]}/cdtoc.txt", "w").write("\n".join(toc) + "\n")
Y
ln -sfn "$(cd "$G/CD" && pwd)" "$WINEPREFIX/dosdevices/l:"
cd "$G"; exec wine mcitest.exe

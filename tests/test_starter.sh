#!/usr/bin/env bash
# Prüft die Starter ldh.sh (Linux) und launcher.zsh (Mac) mit nachgemachtem Wine und macOS (kein Spiel, kein Wine nötig).
#   tests/test_starter.sh        braucht zsh für den Mac-Teil
set -uo pipefail
ROOT="$(cd "$(dirname "$0")/.." && pwd)"
T="$(mktemp -d)"; trap 'rm -rf "$T"' EXIT
bad=0; ok() { if eval "$2"; then echo "ok     $1"; else echo "FEHLER $1"; bad=1; fi; }
B="$T/bin"; mkdir -p "$B"
stub() { printf '#!/bin/bash\n%s\n' "$2" > "$1"; chmod +x "$1"; }
export PROT="$T/aufrufe.txt" T
stub "$B/wine" 'echo "wine $*" >> "$PROT"'
stub "$B/wineboot" 'echo wineboot >> "$PROT"; mkdir -p "$WINEPREFIX/dosdevices" "$WINEPREFIX/drive_c"; echo "#arch=win32" > "$WINEPREFIX/system.reg"'
stub "$B/wineserver" 'echo "wineserver $*" >> "$PROT"'
stub "$B/pgrep" 'n=$(cat "$T/pgrep.n" 2>/dev/null || echo 0); echo $((n+1)) > "$T/pgrep.n"; [ -s "$T/pgrep.$n" ] && cat "$T/pgrep.$n"'   # Antwort des n-ten Aufrufs
stub "$B/notify-send" ''; stub "$B/zenity" 'echo "zenity $*" >> "$PROT"; exit 5'
export PATH="$B:$PATH"; unset WINEPREFIX DISPLAY WAYLAND_DISPLAY LDH_DEBUG LDH_SOURCE
neu() { rm -f "$T"/pgrep.* "$PROT"; touch "$PROT"; }
spiel() {   # spiel ORDNER: fertige Installation ohne Spieldaten
  mkdir -p "$1/CD"; echo exe > "$1/START.exe"; touch "$1/.videos-ok"; echo alt > "$1/ldhmm.dll"; echo alt > "$1/ddraw.dll"
  printf 'windowed=true\r\nldh_scale=150\r\n' > "$1/ddraw.ini"
}

echo "== Linux"
L="$T/Spiele mit Ä/Paket"; mkdir -p "$L/files"; cp "$ROOT/platform/linux/ldh.sh" "$L/"; spiel "$L/LDH"
echo neu > "$L/files/ldhmm.dll"; echo neu > "$L/files/ddraw.dll"
neu; echo '7 START.exe' > "$T/pgrep.1"; ( cd "$T" && bash "$L/ldh.sh" >"$T/aus.txt" 2>&1 )
ok "Spiel gestartet, eigene Wine-Umgebung danach beendet" 'grep -q "^wine START.exe" "$PROT" && grep -q "^wineserver -k" "$PROT"'
ok "Laufwerk L: zeigt auf den CD-Ordner" '[ "$(readlink "$L/prefix/dosdevices/l:")" = "$L/LDH/CD" ]'
ok "neue Programmdateien übernommen, Einstellungen bleiben" 'cmp -s "$L/files/ldhmm.dll" "$L/LDH/ldhmm.dll" && grep -q "ldh_scale=150" "$L/LDH/ddraw.ini"'
neu; echo '7 LDH.EXE' > "$T/pgrep.0"; bash "$L/ldh.sh" >"$T/aus.txt" 2>&1
ok "zweiter Start wird erkannt" 'grep -q "läuft bereits" "$T/aus.txt" && ! grep -q "^wine " "$PROT"'
neu; echo '7 C:\windows\system32\start.exe /exec anderes.exe' > "$T/pgrep.0"; bash "$L/ldh.sh" >"$T/aus.txt" 2>&1
ok "fremdes start.exe von Wine gilt nicht als Spiel" 'grep -q "^wine START.exe" "$PROT"'
neu; echo '7 MENU.EXE' > "$T/pgrep.1"; WINEPREFIX="$T/fremd" bash "$L/ldh.sh" >"$T/aus.txt" 2>&1
ok "fremde Wine-Umgebung wird nicht beendet" 'grep -q "^wine START.exe" "$PROT" && ! grep -q "^wineserver -k" "$PROT"'
X="$T/Игры"; mkdir -p "$X"; cp "$L/ldh.sh" "$X/"; spiel "$X/LDH"; neu; bash "$X/ldh.sh" >"$T/aus.txt" 2>&1
ok "Ordner mit fremden Zeichen: Meldung" 'grep -q "nicht umgehen kann" "$T/aus.txt" && ! grep -q "^wine " "$PROT"'
if [ "$(id -u)" != 0 ]; then
  chmod 555 "$L"; neu; bash "$L/ldh.sh" >"$T/aus.txt" 2>&1; chmod 755 "$L"
  ok "Ordner ohne Schreibrecht: Meldung" 'grep -q "nicht beschreibbar" "$T/aus.txt" && ! grep -q "^wine " "$PROT"'
fi

echo "== Mac"
if ! command -v zsh >/dev/null; then echo "übersprungen: zsh fehlt"; exit $bad; fi
A="$T/Apps mit Ä/Land der Hoffnung.app/Contents"; R="$A/Resources"; mkdir -p "$A/MacOS" "$R/wine/bin" "$R/game" "$R/ldh"
cp "$ROOT/platform/mac/launcher.zsh" "$A/MacOS/LandDerHoffnung"; mv "$B/wine" "$B/wineboot" "$B/wineserver" "$R/wine/bin/"
spiel "$R/game"; echo neu > "$R/game/ldhmm.dll"
stub "$B/osascript" 'printf "osascript %s\n" "$*" >> "$PROT"; case "$*" in *"choose from list"*) echo "Vollbild – 200 %" ;; *Programme*) echo Beenden ;; esac'
stub "$B/ditto" 'cp -R "$1" "$2"'; stub "$B/uname" 'echo x86_64'; stub "$B/softwareupdate" ''
stub "$B/xattr" '[ "$1" = -p ] && [ -e "$T/quarantaene" ]'
stub "$B/sed" 'if [ "$1" = -i ]; then shift 2; exec /usr/bin/sed -i "$@"; fi; exec /usr/bin/sed "$@"'   # BSD: sed -i ""
export HOME="$T/heim ä"; mkdir -p "$HOME"; S="$HOME/Library/Application Support/Land der Hoffnung"; G="$S/prefix/drive_c/LDH"
start() { ( cd "$T/arbeit" && zsh "$A/MacOS/LandDerHoffnung" ); }
mkdir -p "$T/arbeit"; for i in $(seq 60); do echo wichtig > "$T/arbeit/datei$i"; done
neu; echo '7 MENU.EXE' > "$T/pgrep.1"; start
ok "Komplettpaket eingerichtet und gestartet" '[ -f "$G/START.exe" ] && grep -q "^wine START.exe" "$PROT" && grep -q "^wineserver -k" "$PROT"'
ok "Anzeige übernommen (Vollbild, 200 %)" 'grep -q "^windowed=false" "$G/ddraw.ini" && grep -q "^ldh_scale=200" "$G/ddraw.ini"'
ok "aktueller Ordner bleibt unberührt" '[ "$(ls "$T/arbeit" | wc -l)" -eq 60 ]'
for i in $(seq 40); do echo x > "$G/ldhmm_$i.log"; touch -t "$(printf "2001010100%02d" "$i")" "$G/ldhmm_$i.log"; done
mkdir -p "$G/GAMES"; echo stand > "$G/GAMES/SAVED1.gam"; echo neuer > "$R/game/ldhmm.dll"; neu; start
ok "nur die neuesten 30 Protokolle bleiben" '[ "$(ls "$G"/ldhmm_*.log | wc -l)" -eq 30 ] && [ -f "$G/ldhmm_40.log" ] && [ ! -f "$G/ldhmm_10.log" ]'
ok "neue App-Version erneuert die DLL, Spielstand und Anzeige bleiben" 'grep -q neuer "$G/ldhmm.dll" && [ -f "$G/GAMES/SAVED1.gam" ] && grep -q "ldh_scale=200" "$G/ddraw.ini"'
touch "$T/quarantaene"; neu; start; rm "$T/quarantaene"
ok "Quarantäne lässt sich nicht entfernen: Hinweis statt Start" 'grep -q "Programme" "$PROT" && ! grep -q "^wine START" "$PROT"'
neu; echo '7 LDH.EXE' > "$T/pgrep.0"; start
ok "zweiter Start wird erkannt" '! grep -q "^wine " "$PROT"'
[ $bad = 0 ] && echo "ALLES OK"; exit $bad

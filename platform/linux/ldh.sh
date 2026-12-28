#!/bin/sh
# Land der Hoffnung – Starter für Linux (braucht Wine mit 32-Bit-Unterstützung)
#   ./ldh.sh            Spiel starten (beim ersten Mal wird installiert)
#   ./ldh.sh QUELLE     von QUELLE installieren: CD-Ordner, .cue (mit Musik) oder .iso
#   ./ldh.sh --anzeige [fenster|vollbild] [auto|100|150|200]
#                       Anzeige wählen (ohne Angaben: Auswahl mit zenity), danach Start.
#                       Im Spiel schaltet Alt+Enter zwischen Fenster und Vollbild.
DIR=$(cd "$(dirname "$0")" && pwd)
OWN_PREFIX=0; [ -n "${WINEPREFIX:-}" ] || { OWN_PREFIX=1; WINEPREFIX="$DIR/prefix"; }
export WINEPREFIX
export WINEDEBUG=-all WINEDLLOVERRIDES="mscoree,mshtml=;ddraw=n,b${LDH_DLLOVERRIDES:+;$LDH_DLLOVERRIDES}"
# deutsches Datumsformat (Spielstandnamen), falls die Locale installiert ist
if locale -a 2>/dev/null | grep -qi '^de_DE\.utf-*8$'; then export LC_ALL=de_DE.UTF-8
# ohne UTF-8 kann Wine Dateinamen mit Umlauten (auch im Spiel vorhanden) nicht anlegen
elif [ "$(locale charmap 2>/dev/null)" != UTF-8 ]; then export LC_ALL=C.UTF-8; fi
GAME="$DIR/LDH"
# Prozesse des Spiels (für pgrep -if)
GAME_RE='(^|[\\/])(START|MENU|LDH|SERVER)\.EXE( |$)'
# ohne C:\windows\system32\start.exe, das andere Wine-Programme benutzen
running() { pgrep -u "$(id -u)" -aif "$GAME_RE" 2>/dev/null | grep -qvi '[\\/]\(system32\|syswow64\|command\)[\\/]start\.exe'; }

# Debian/Ubuntu legen wineserver nicht in den Suchpfad
WSERVER=$(command -v wineserver || command -v wineserver-stable || ls -d /usr/lib/*/wine/wineserver /usr/lib/wine/wineserver 2>/dev/null | head -n1)
wserver() { [ -n "$WSERVER" ] && "$WSERVER" "$@"; }

say() { echo "$*"; command -v notify-send >/dev/null && notify-send "Land der Hoffnung" "$*"; }
fail() { echo "FEHLER: $*" >&2; command -v zenity >/dev/null && zenity --error --text="$*" 2>/dev/null; exit 1; }

ANZEIGE=0
if [ "$1" = "--anzeige" ]; then ANZEIGE=1; shift; fi

[ -w "$DIR" ] || fail "Der Ordner $DIR ist nicht beschreibbar. Bitte an einen anderen Ort entpacken, z. B. ins Heimverzeichnis."
command -v wine >/dev/null || fail "Wine ist nicht installiert (z. B. sudo apt install wine oder sudo dnf install wine)."

if [ -f "$GAME/START.exe" ] && running; then
  say "Das Spiel läuft bereits."; exit 0
fi

# Das Spiel (1999) kennt nur westeuropäische Zeichen und kurze Pfade
if command -v iconv >/dev/null && ! printf %s "$GAME" | iconv -f UTF-8 -t CP1252 >/dev/null 2>&1; then
  fail "Der Ordner $DIR enthält Zeichen, mit denen das Spiel nicht umgehen kann. Bitte in einen Ordner mit einfachem Namen entpacken."
fi
[ ${#GAME} -le 200 ] || fail "Der Pfad $GAME ist zu lang (höchstens 200 Zeichen)."

if [ ! -f "$WINEPREFIX/system.reg" ]; then
  say "Ersteinrichtung der Wine-Umgebung ..."
  wineboot -i || fail "Wine-Umgebung konnte nicht angelegt werden."
  wserver -w
fi

# 64-Bit-Wine ohne wine32: das Spiel ist ein 32-Bit-Programm
if grep -q '^#arch=win64' "$WINEPREFIX/system.reg" && [ ! -e "$WINEPREFIX/drive_c/windows/syswow64/ntdll.dll" ]; then
  fail "Diesem Wine fehlt die 32-Bit-Unterstützung (Debian/Ubuntu: sudo dpkg --add-architecture i386 && sudo apt update && sudo apt install wine32)."
fi

# .unvollstaendig: legt der Installer an und entfernt es erst am Ende, nach einem Abbruch also neu installieren
if [ ! -f "$GAME/START.exe" ] || [ -f "$GAME/.unvollstaendig" ]; then
  if [ ! -f "$DIR/ldhsetup.exe" ]; then
    fail "Das Spiel fehlt im Ordner $GAME. Bitte das Paket neu entpacken."
  else                                              # Patch-Paket: Original-CD nötig
    [ $ANZEIGE = 1 ] && SRC="" || SRC="$1"
    if [ -z "$SRC" ]; then
      for m in /media/"$USER"/* /run/media/"$USER"/* /media/* /mnt/*; do
        [ -d "$m" ] || continue
        if [ -n "$(find "$m" -maxdepth 3 -ipath '*/install/disk1/setup.exe' 2>/dev/null | head -n1)" ]; then SRC="$m"; break; fi
      done
    fi
    if [ -z "$SRC" ] && command -v zenity >/dev/null; then
      SRC=$(zenity --file-selection --title="CD-Abbild von Land der Hoffnung wählen (.cue, .iso oder .bin)" 2>/dev/null)
    fi
    [ -z "$SRC" ] || [ -e "$SRC" ] || fail "Nicht gefunden: $SRC"
    [ -n "$SRC" ] || fail "Keine Quelle gefunden. Aufruf: $0 /pfad/zur/LDH.cue (oder CD-Ordner, .iso)"
    say "Installation von $SRC ..."
    wine "$DIR/ldhsetup.exe" --yes --no-indeo --files "$(winepath -w "$DIR/files")" \
      "$(winepath -w "$SRC")" "$(winepath -w "$GAME")" 2>&1 | tee "$DIR/installation.log"
    if [ ! -f "$GAME/START.exe" ] || [ -f "$GAME/.unvollstaendig" ]; then
      fail "Installation fehlgeschlagen. $(tr -d '\r' < "$DIR/installation.log" | sed -n 's/^FEHLER: //p' | head -n1) (Protokoll: $DIR/installation.log)"
    fi
  fi
fi

# neueres Patch-Paket über ein altes entpackt: Programmdateien des Patches erneuern, Einstellungen behalten
for f in ldhmm.dll ddraw.dll; do
  [ ! -f "$DIR/files/$f" ] || cmp -s "$DIR/files/$f" "$GAME/$f" || cp -f "$DIR/files/$f" "$GAME/$f" || fail "$GAME/$f ist nicht beschreibbar."
done

# Videos: Indeo 5 -> MS Video 1 (Wine hat keinen vollwertigen Indeo-Decoder)
if [ ! -f "$GAME/.videos-ok" ]; then
  if command -v ffmpeg >/dev/null; then
    say "Videos werden umgewandelt – das dauert einige Minuten."
    ok=1
    for v in "$GAME"/VIDEO/*.[aA][vV][iI] "$GAME"/CD/DATA/VIDEO/*.[aA][vV][iI]; do
      [ -f "$v" ] || continue
      case "$v" in *.tmp.avi) continue ;; esac
      case "$(ffprobe -v error -select_streams v:0 -show_entries stream=codec_name -of csv=p=0 "$v" 2>/dev/null)" in cinepak|msvideo1) continue ;; esac
      ffmpeg -nostdin -y -v error -i "$v" -c:v msvideo1 -c:a copy "$v.tmp.avi" && mv -f "$v.tmp.avi" "$v" || { rm -f "$v.tmp.avi"; ok=0; }
    done
    [ $ok = 1 ] && touch "$GAME/.videos-ok"
  else
    echo "Hinweis: Für die Videos wird ffmpeg benötigt (sudo apt install ffmpeg). Das Spiel läuft auch ohne."
  fi
fi

# Startfenster (mit zenity): "Spielen" oder "Anzeige …", spielt nach 5 s von selbst
if [ $ANZEIGE = 0 ] && [ -z "$1" ] && command -v zenity >/dev/null && [ -n "$DISPLAY$WAYLAND_DISPLAY" ] && [ -f "$GAME/ddraw.ini" ]; then
  if grep -q '^windowed=false' "$GAME/ddraw.ini"; then CUR="Vollbild"; else CUR="Fenster"; fi
  zenity --question --title="Land der Hoffnung" --timeout=5 --ok-label="Spielen" --cancel-label="Anzeige …" \
    --text="Anzeige: $CUR\n\nIm Spiel schaltet Alt+Enter zwischen Fenster und Vollbild um." 2>/dev/null
  [ $? = 1 ] && ANZEIGE=1
fi

# Anzeige: ddraw.ini windowed=true/false, ldh_scale=auto|Prozent
ini_set() { sed -i -E "s/^$1=[^[:space:]]*/$1=$2/" "$GAME/ddraw.ini"; }
if [ $ANZEIGE = 1 ] && [ -f "$GAME/ddraw.ini" ]; then
  grep -q '^ldh_scale=' "$GAME/ddraw.ini" || printf 'ldh_scale=auto\r\n' >> "$GAME/ddraw.ini"
  MODE="$1"; SCALE="${2:-auto}"
  if [ -z "$MODE" ] && command -v zenity >/dev/null; then
    CHOICE=$(zenity --list --title="Land der Hoffnung" --text="Wie soll das Spiel angezeigt werden?" \
      --column="Anzeige" "Fenster – automatische Größe" "Fenster – 100 %" "Fenster – 150 %" "Fenster – 200 %" \
      "Vollbild – Bildschirm füllen" "Vollbild – 100 %" "Vollbild – 150 %" "Vollbild – 200 %" 2>/dev/null) || CHOICE=""
    case "$CHOICE" in Vollbild*) MODE=vollbild ;; Fenster*) MODE=fenster ;; esac
    SCALE=$(echo "$CHOICE" | sed -n 's/.* \([0-9][0-9]*\) %.*/\1/p'); SCALE="${SCALE:-auto}"
  fi
  case "$MODE" in
    vollbild) ini_set windowed false ;;
    fenster) ini_set windowed true ;;
    "") echo "Aufruf: $0 --anzeige fenster|vollbild [auto|100|150|200]" ;;
    *) fail "Unbekannte Anzeige: $MODE (fenster oder vollbild)" ;;
  esac
  case "$SCALE" in auto|[0-9]*) [ -n "$MODE" ] && ini_set ldh_scale "$SCALE" ;; *) fail "Unbekannte Größe: $SCALE" ;; esac
  [ -n "$MODE" ] && echo "Anzeige: $MODE, Größe $SCALE"
fi

# Fehlersuche: LDH_DEBUG=1 -> Protokolle ldhmm_*.log im Spielordner
[ -n "$LDH_DEBUG" ] && touch "$GAME/debug.on"

# CD-Ordner als Laufwerk L: (die EXEs verlangen einen Laufwerksbuchstaben)
[ -d "$GAME/CD" ] && ln -sfn "$GAME/CD" "$WINEPREFIX/dosdevices/l:"

cd "$GAME" || fail "Spielordner fehlt."
wine START.exe
# Das Spiel läuft nach START.exe in MENU/SERVER/LDH weiter; danach Wine gleich beenden
# (von selbst wartet der wineserver noch einige Sekunden).
# Erst nach 3 s ganz ohne Spielprozess: beim Wechsel zwischen Menü und Spiel kann kurz keiner laufen.
# Nur beenden, wenn die Spielprozesse vorher auch gefunden wurden (seen=1), sonst nur normal warten.
seen=0; quiet=0
while [ $quiet -lt 6 ]; do
  if running; then seen=1; quiet=0
  elif [ $seen = 0 ]; then break
  else quiet=$((quiet + 1)); fi
  sleep 0.5
done
# In einer selbst gewählten Wine-Umgebung (WINEPREFIX) können andere Programme laufen: dort nichts beenden.
[ $OWN_PREFIX = 1 ] || exit 0
[ $seen = 1 ] && wserver -k 2>/dev/null
wserver -w

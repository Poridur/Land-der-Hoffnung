#!/bin/zsh
# Land der Hoffnung – Starter für macOS
# Spiel, Wine-Umgebung und Protokoll liegen in ~/Library/Application Support/Land der Hoffnung
setopt null_glob

CONTENTS="${0:A:h:h}"
RES="$CONTENTS/Resources"
BUNDLE="${CONTENTS:h}"
SUPPORT="$HOME/Library/Application Support/Land der Hoffnung"
export WINEPREFIX="$SUPPORT/prefix"
GAME="$WINEPREFIX/drive_c/LDH"
LOG="$SUPPORT/launcher.log"
if ! mkdir -p "$SUPPORT" || ! touch "$LOG"; then
  osascript -e "display dialog \"Der Ordner $SUPPORT ist nicht beschreibbar.\" buttons {\"OK\"} with title \"Land der Hoffnung\""; exit 1
fi 2>/dev/null
exec >>"$LOG" 2>&1
echo "=== Start $(date)"

export PATH="$RES/wine/bin:$PATH"
export WINEDEBUG=-all WINEDLLOVERRIDES="mscoree,mshtml=;ddraw=n,b${LDH_DLLOVERRIDES:+;$LDH_DLLOVERRIDES}" MVK_CONFIG_LOG_LEVEL=0
export LC_ALL=de_DE.UTF-8   # deutsches Datumsformat (Spielstandnamen), deutsche Wine-Meldungen

TITLE="Land der Hoffnung"
dialog() {   # dialog "Text" [Knopf ...] -> gewählter Knopf
  local text="$1"; shift
  local buttons=("${@:-OK}") list=""
  for b in $buttons; do list+="\"$b\","; done
  osascript -e "button returned of (display dialog \"$text\" buttons {${list%,}} default button ${#buttons} with title \"$TITLE\")" 2>/dev/null
}
note() { osascript -e "display notification \"$1\" with title \"$TITLE\"" 2>/dev/null }
fail() { echo "FEHLER: $1"; dialog "$1\n\nProtokoll: $LOG"; exit 1 }

# Läuft das Spiel schon?
GAME_RE='C:\\LDH\\START\.EXE|(^|\\)(MENU|LDH|SERVER)\.EXE( |$)'   # Prozesse des Spiels
if pgrep -if "$GAME_RE" >/dev/null; then echo "läuft bereits"; exit 0; fi

# Apple Silicon: Wine braucht Rosetta 2
if [[ "$(uname -m)" == arm64 ]] && ! arch -x86_64 /usr/bin/true 2>/dev/null; then
  [[ "$(dialog "Für das Spiel wird Rosetta 2 von Apple benötigt. Jetzt installieren?" "Abbrechen" "Installieren")" == Installieren ]] || exit 0
  softwareupdate --install-rosetta --agree-to-license || fail "Rosetta konnte nicht installiert werden."
fi

# Quarantäne-Markierung entfernen (sonst blockiert Gatekeeper die Wine-Bibliotheken einzeln)
xattr -dr com.apple.quarantine "$BUNDLE" 2>/dev/null
# Aus "Downloads" gestartet liegt die App auf einem schreibgeschützten Abbild (App Translocation), die Markierung bleibt dann
if xattr -p com.apple.quarantine "$RES/wine/bin/wine" >/dev/null 2>&1; then
  [[ "$(dialog "Bitte die App zuerst in den Ordner „Programme“ ziehen und dort starten. An diesem Ort blockiert macOS Teile des Spiels." "Trotzdem starten" "Beenden")" == "Trotzdem starten" ]] || exit 0
fi

# Wine-Umgebung anlegen
if [[ ! -f "$WINEPREFIX/system.reg" ]]; then
  note "Ersteinrichtung – das dauert beim ersten Start etwa eine Minute."
  wineboot -i || fail "Die Wine-Umgebung konnte nicht angelegt werden."
  wineserver -w
fi

find_ffmpeg() {
  for f in "$(command -v ffmpeg)" /opt/homebrew/bin/ffmpeg /usr/local/bin/ffmpeg; do
    [[ -x "$f" ]] && { echo "$f"; return 0 }
  done
  return 1
}

# Videos: Indeo 5 kann Wine nicht abspielen -> nach MS Video 1 umwandeln (schnell, Wine kann es)
convert_videos() {
  local ff; ff="$(find_ffmpeg)" || return 1
  note "Videos werden umgewandelt – das dauert einige Minuten."
  local v
  for v in "$GAME"/VIDEO/*.[aA][vV][iI](N) "$GAME"/CD/DATA/VIDEO/*.[aA][vV][iI](N); do
    [[ "$v" == *.tmp.avi ]] && continue
    [[ -x "${ff%ffmpeg}ffprobe" && "$("${ff%ffmpeg}ffprobe" -v error -select_streams v:0 -show_entries stream=codec_name -of csv=p=0 "$v")" == (cinepak|msvideo1) ]] && continue
    "$ff" -nostdin -y -v error -i "$v" -c:v msvideo1 -c:a copy "$v.tmp.avi" && mv -f "$v.tmp.avi" "$v" || { rm -f "$v.tmp.avi"; return 1 }
  done
  touch "$GAME/.videos-ok"
}

install_game() {
  if [[ -d "$RES/game" ]]; then              # Komplettpaket
    note "Spiel wird eingerichtet ..."
    # erst vollständig kopieren, dann umbenennen: ein Abbruch hinterlässt kein halbes Spiel
    [[ -e "$GAME" ]] && mv "$GAME" "$GAME.alt-$(date +%s)"
    ditto "$RES/game" "$GAME.neu" && mv "$GAME.neu" "$GAME" || fail "Kopieren fehlgeschlagen."
    return
  fi
  # Patch-Paket: Original-CD nötig
  local src="${LDH_SOURCE:-}" audio="" v      # LDH_SOURCE: Quelle ohne Dialog (z. B. /pfad/LDH.cue)
  [[ -z "$src" ]] && for v in /Volumes/*; do [[ -f "$v/INSTALL/DISK1/SETUP.EXE" ]] && { src="$v"; break } done
  for v in /Volumes/*; do local t=("$v"/*.(aif|aiff)(N)); (( ${#t} >= 15 )) && { audio="$v"; break } done   # 15 Musikstücke
  if [[ -z "$src" ]]; then
    local b
    b="$(dialog "Land der Hoffnung wird jetzt von der Original-CD installiert.\n\nBitte die CD einlegen oder ein CD-Abbild wählen (.cue mit .bin – nur damit gibt es Musik – oder .iso) bzw. einen Ordner mit dem CD-Inhalt." "Abbrechen" "Ordner …" "Abbild-Datei …")"
    case "$b" in
      "Abbild-Datei …") src="$(osascript -e 'POSIX path of (choose file with prompt "CD-Abbild von Land der Hoffnung wählen (.cue, .iso oder .bin)")' 2>/dev/null)" ;;
      "Ordner …") src="$(osascript -e 'POSIX path of (choose folder with prompt "Ordner mit dem Inhalt der Land-der-Hoffnung-CD wählen")' 2>/dev/null)" ;;
      *) exit 0 ;;
    esac
    [[ -n "$src" ]] || exit 0
  fi
  note "Installation läuft ..."
  local args=(--yes --files "$RES/ldh/files")
  [[ -n "$audio" ]] && args+=(--audio "$audio")
  "$RES/ldh/ldhsetup" $args "$src" "$GAME" || fail "Die Installation ist fehlgeschlagen."
}

# .unvollstaendig: legt der Installer an und entfernt es erst am Ende, nach einem Abbruch also neu installieren
if [[ ! -f "$GAME/START.exe" || -f "$GAME/.unvollstaendig" ]]; then
  install_game
  [[ -f "$GAME/START.exe" ]] || fail "Spiel nicht gefunden."
fi

# neuere App-Version: Programmdateien des Patches erneuern, Spielstände und Einstellungen bleiben
for f in ldhmm.dll ddraw.dll; do
  for v in "$RES/ldh/files/$f" "$RES/game/$f"; do
    [[ ! -f "$v" ]] || cmp -s "$v" "$GAME/$f" || cp -f "$v" "$GAME/$f" || fail "$GAME/$f ist nicht beschreibbar."
  done
done

if [[ ! -f "$GAME/.videos-ok" ]]; then
  if ! convert_videos; then
    if [[ ! -f "$SUPPORT/.ffmpeg-hinweis" ]]; then
      dialog "Hinweis: Für die Videosequenzen wird ffmpeg benötigt (z. B. mit Homebrew: brew install ffmpeg). Das Spiel läuft auch ohne Videos; sie werden beim nächsten Start umgewandelt, sobald ffmpeg installiert ist." >/dev/null
      touch "$SUPPORT/.ffmpeg-hinweis"
    fi
  fi
fi

# Anzeige: Fenster/Vollbild und Größe (ddraw.ini: windowed, ldh_scale). Im Spiel: ⌥+Enter schaltet um.
OPTS=("Fenster – automatische Größe" "Fenster – 100 % (800 × 600)" "Fenster – 150 %" "Fenster – 200 %"
      "Vollbild – Bildschirm füllen" "Vollbild – 100 %" "Vollbild – 150 %" "Vollbild – 200 %")
ini_get() { sed -n "s/^$1=\([^[:space:]]*\).*/\1/p" "$GAME/ddraw.ini" | head -1 }
ini_set() { sed -i '' -E "s/^$1=[^[:space:]]*/$1=$2/" "$GAME/ddraw.ini" }
settings() {
  [[ -f "$GAME/ddraw.ini" ]] || return
  grep -q '^ldh_scale=' "$GAME/ddraw.ini" || printf 'ldh_scale=auto\r\n' >> "$GAME/ddraw.ini"
  local w="$(ini_get windowed)" sc="$(ini_get ldh_scale)" cur mode pct item list=""
  [[ "$w" == false ]] && mode=Vollbild || mode=Fenster
  for item in $OPTS; do
    list+="\"$item\","
    [[ "$item" == $mode* ]] || continue
    if [[ "$sc" == auto ]]; then [[ "$item" == *(automatisch|füllen)* ]] && cur="$item"
    else [[ "$item" == *" $sc %"* ]] && cur="$item"; fi
  done
  [[ -n "$cur" ]] || cur="$OPTS[1]"
  item="$(osascript -e "choose from list {${list%,}} with title \"$TITLE\" with prompt \"Wie soll das Spiel angezeigt werden?\n(Später ändern: im Startfenster „Anzeige …“. Im Spiel schaltet ⌥+Enter zwischen Fenster und Vollbild.)\" default items {\"$cur\"} OK button name \"Übernehmen\" cancel button name \"Abbrechen\"" 2>/dev/null)"
  [[ -z "$item" || "$item" == false ]] && return
  [[ "$item" == Vollbild* ]] && ini_set windowed false || ini_set windowed true
  pct="${${item#* – }%% %*}"
  [[ "$pct" == <-> ]] && ini_set ldh_scale "$pct" || ini_set ldh_scale auto
  echo "Anzeige: $item"
}
anzeige_text() {
  local sc="$(ini_get ldh_scale)"
  [[ "$(ini_get windowed)" == false ]] && printf "Vollbild" || printf "Fenster"
  [[ "$sc" == <-> ]] && printf ", %s %%" "$sc" || printf ", automatische Größe"
}
if [[ ! -f "$SUPPORT/.anzeige-gewaehlt" ]]; then
  settings                                   # erster Start: gleich fragen
  touch "$SUPPORT/.anzeige-gewaehlt"
elif [[ -z "$LDH_SOURCE" ]]; then            # sonst kurzes Startfenster (spielt nach 5 s von selbst)
  b="$(osascript -e "button returned of (display dialog \"Anzeige: $(anzeige_text)\n\nIm Spiel schaltet ⌥+Enter zwischen Fenster und Vollbild um.\" buttons {\"Beenden\", \"Anzeige …\", \"Spielen\"} default button \"Spielen\" cancel button \"Beenden\" with title \"$TITLE\" giving up after 5)" 2>&1)"
  [[ "$b" == *"(-128)"* ]] && exit 0          # Beenden
  [[ "$b" == "Anzeige …" ]] && settings
fi

# Protokolle der Diagnose aufräumen (die neuesten 30 bleiben)
# (nicht mit "ls": ohne Protokolle würde es den aktuellen Ordner auflisten)
logs=("$GAME"/ldhmm_*.log(Nom))
(( $#logs > 30 )) && rm -f -- "${(@)logs[31,-1]}"

# Fehlersuche: LDH_DEBUG=1 -> Protokolle ldhmm_*.log im Spielordner
[[ -n "$LDH_DEBUG" ]] && touch "$GAME/debug.on"

# CD-Ordner als Laufwerk L: (die EXEs verlangen einen Laufwerksbuchstaben)
[[ -d "$GAME/CD" ]] && ln -sfn ../drive_c/LDH/CD "$WINEPREFIX/dosdevices/l:"

cd "$GAME" || fail "Spielordner fehlt."
wine START.exe
# START.exe endet sofort nach dem Intro, das Spiel läuft in MENU/SERVER/LDH weiter. Danach Wine gleich
# beenden - von selbst wartet der wineserver noch einige Sekunden (App bliebe so lange im Dock).
# Erst nach 3 s ganz ohne Spielprozess: beim Wechsel zwischen Menü und Spiel kann kurz keiner laufen.
seen=0 quiet=0
while (( quiet < 6 )); do
  if pgrep -if "$GAME_RE" >/dev/null; then seen=1 quiet=0
  elif (( ! seen )); then break
  else (( quiet++ )); fi
  sleep 0.5
done
(( seen )) && wineserver -k 2>/dev/null     # nur wenn die Spielprozesse auch gefunden wurden
wineserver -w
echo "=== Ende $(date)"

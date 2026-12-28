#!/bin/sh
# Land der Hoffnung: installiert den Patch für macOS über das Terminal.
#   curl -fsSL https://raw.githubusercontent.com/Poridur/Land-der-Hoffnung/main/install/mac.sh | sh
# Über das Terminal geladene Dateien tragen keinen Download-Vermerk, deshalb öffnet sich die App
# ohne den Umweg über „Datenschutz & Sicherheit“. Spielstände bleiben bei einer Aktualisierung erhalten
# (sie liegen in ~/Library/Application Support/Land der Hoffnung).
# Bereits geladenes Paket statt Download: LDH_PAKET=/pfad/zu/LdH-Patch-…-macOS.zip sh mac.sh
set -eu
REPO=Poridur/Land-der-Hoffnung
APP=${LDH_APP:-"/Applications/Land der Hoffnung.app"}   # LDH_APP, LDH_NICHT_STARTEN: nur für Tests
fail() { echo "FEHLER: $*" >&2; exit 1; }

T=$(mktemp -d); trap 'rm -rf "$T"' EXIT
if [ -n "${LDH_PAKET:-}" ]; then
  [ -f "$LDH_PAKET" ] || fail "$LDH_PAKET nicht gefunden"
  cp "$LDH_PAKET" "$T/ldh.zip"
else
  echo "Suche die neueste Version …"
  URL=$(curl -fsSL "https://api.github.com/repos/$REPO/releases" \
        | grep -o '"browser_download_url": *"[^"]*-macOS\.zip"' | head -n 1 | sed 's/.*"\(https:[^"]*\)"/\1/') \
    || fail "GitHub ist nicht erreichbar."
  [ -n "$URL" ] || fail "Kein macOS-Paket gefunden."
  echo "Lade ${URL##*/} …"
  curl -fL --progress-bar "$URL" -o "$T/ldh.zip" || fail "Download fehlgeschlagen."
fi

echo "Entpacke …"
ditto -x -k "$T/ldh.zip" "$T/x" || fail "Paket beschädigt."
NEU=$(find "$T/x" -maxdepth 3 -type d -name "Land der Hoffnung.app" | head -n 1)
[ -n "$NEU" ] || fail "Im Paket fehlt die App."

if [ -d "$APP" ]; then
  pkill -f "$APP/Contents/MacOS/" 2>/dev/null || true
  rm -rf "$APP" || fail "Die alte App in „Programme“ lässt sich nicht ersetzen."
fi
ditto "$NEU" "$APP" || fail "Keine Schreibrechte in „Programme“ (/Applications)."
xattr -dr com.apple.quarantine "$APP" 2>/dev/null || true

[ -n "${LDH_NICHT_STARTEN:-}" ] && { echo "Fertig: $APP"; exit 0; }
echo "Fertig: Land der Hoffnung liegt in „Programme“. Die App startet jetzt."
open "$APP"

#!/bin/sh
# Land der Hoffnung: lädt den Patch für Linux und entpackt ihn nach ~/Spiele/Land-der-Hoffnung.
#   curl -fsSL https://raw.githubusercontent.com/Poridur/Land-der-Hoffnung/main/install/linux.sh | sh
# Eine vorhandene Installation wird aktualisiert, Spiel und Spielstände bleiben erhalten.
# Anderer Ordner: LDH_ZIEL=/pfad sh linux.sh   Bereits geladenes Paket: LDH_PAKET=/pfad/zu/…-Linux.tar.gz
set -eu
REPO=Poridur/Land-der-Hoffnung
ZIEL=${LDH_ZIEL:-$HOME/Spiele/Land-der-Hoffnung}
fail() { echo "FEHLER: $*" >&2; exit 1; }

T=$(mktemp -d); trap 'rm -rf "$T"' EXIT
if [ -n "${LDH_PAKET:-}" ]; then
  [ -f "$LDH_PAKET" ] || fail "$LDH_PAKET nicht gefunden"
  cp "$LDH_PAKET" "$T/ldh.tar.gz"
else
  echo "Suche die neueste Version …"
  URL=$(curl -fsSL "https://api.github.com/repos/$REPO/releases" \
        | grep -o '"browser_download_url": *"[^"]*-Linux\.tar\.gz"' | head -n 1 | sed 's/.*"\(https:[^"]*\)"/\1/') \
    || fail "GitHub ist nicht erreichbar."
  [ -n "$URL" ] || fail "Kein Linux-Paket gefunden."
  echo "Lade ${URL##*/} …"
  curl -fL --progress-bar "$URL" -o "$T/ldh.tar.gz" || fail "Download fehlgeschlagen."
fi

mkdir -p "$ZIEL" || fail "$ZIEL lässt sich nicht anlegen."
tar -xzf "$T/ldh.tar.gz" -C "$ZIEL" --strip-components=1 || fail "Paket beschädigt."
chmod +x "$ZIEL/ldh.sh"

echo "Fertig: $ZIEL"
command -v wine >/dev/null 2>&1 || echo "Hinweis: Wine fehlt noch, siehe $ZIEL/LIESMICH.txt"
echo "Starten (beim ersten Mal mit dem CD-Abbild):"
echo "  \"$ZIEL/ldh.sh\" /pfad/zu/LDH.cue"

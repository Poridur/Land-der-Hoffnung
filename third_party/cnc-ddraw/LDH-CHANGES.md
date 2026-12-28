# Änderungen für Land der Hoffnung

Basis: cnc-ddraw v7.1.0.0 von FunkyFr3sh (MIT-Lizenz, siehe LICENSE),
https://github.com/FunkyFr3sh/cnc-ddraw

- `src/ddsurface.c`: GDI-Handle-Grenze 60000 statt 9000; CreateCompatibleDC mit Wiederholung,
  fehlender DC wird in GetDC nachträglich angelegt (behebt „Leinwand/Bild erlaubt kein Zeichnen“ unter Wine).
  Fehlschläge werden in `ddraw_getdc.log` protokolliert.
- `src/utils.c`: neuer Modus `fixchilds=5` für Land der Hoffnung (DelphiX): kopiert die Primary-Surface
  in das TDXDraw-Kindfenster und in das Minimap-Loch des Panels (behebt die schwarze Karte).
- `src/utils.c`, `src/ddsurface.c`: Modus `fixchilds=6` (für MENU.exe): wie 5, zusätzlich wird der Abspann
  wie im Original dargestellt. Das Menü verdunkelt die Hauptseite per GDI und zeichnet den Text mit Farbschlüssel
  in eine Offscreen-Surface. Jeder solche Text-Blit wird zusätzlich transparent auf die sichtbare Hauptmenü-Seite
  (TPage "Start") gezeichnet, auch nach jedem WM_PAINT dieser Seite (Fensterprozedur unterklassiert).
  Nur solange das Menü den Abspann als laufend markiert (sonst bliebe nach Abbruch per Klick der letzte Text stehen).
- `src/render_gdi.c`: Diagnose – mit Datei `debug.on` im Spielordner erzeugt `ddshot.req` ein Bild der Primary.
  Wird die Seite zerstört, vergisst der Modus sie (das Fensterhandle kann wiederverwendet werden).
- `src/ddsurface.c`: Der nachträglich angelegte DC entsteht auch bei zwei gleichzeitigen Threads nur einmal;
  höchstens 50 Zeilen `CreateCompatibleDC failed` je Start im Protokoll.

# Windows-Test in zehn Minuten

Auf Windows 11 ist der Patch bisher nur kurz getestet. Hilfe ist willkommen: die Liste durchgehen und das Ergebnis
in einen [Testbericht](../../../issues/new/choose), auch wenn alles klappt. Am besten in einem eigenen Ordner wie
`C:\Spiele\LDH-Test` ausprobieren.

## Spiel
1. [ ] `Setup.exe` per Doppelklick: Ohne CD öffnet sich ein Fenster zur Auswahl des Abbilds. Videos umwandeln
   (Auswahl 1). Wie lange dauert es, wie viele Prozessorkerne hat der PC?
1. [ ] Am Ende: Verknüpfung „Land der Hoffnung“ auf dem Desktop, „Jetzt spielen?“ startet das Spiel.
1. [ ] `START.exe`: Das Intro läuft mit Bild und Ton, ohne Zusatzprogramm. Ein Klick überspringt es.
2. [ ] Hauptmenü → Einzelspieler → ZURÜCK: Das Hauptmenü kommt nach höchstens 3 Sekunden wieder.
3. [ ] Erste Mission starten: Karte und Minimap sind zu sehen, die Musik spielt, kein schwarzer Bildschirm beim Wechsel.
4. [ ] Alt+Enter: Vollbild 800 x 600 und zurück, einmal im Menü und einmal in der Mission. Alt+Tab aus dem Vollbild.
5. [ ] Speichern, Spiel beenden, Spiel laden, EXIT: Das Fenster ist nach etwa 3 Sekunden weg.
6. [ ] `Anzeige.exe`: Vollbild wählen, `START.exe` starten.
7. [ ] Ordner umbenennen, noch einmal starten: Das Spiel findet seine Daten.

## Patch-Paket (`LdH-Patch-…-Windows`)
8. [ ] `LDH.CUE` auf `Setup.exe` ziehen: keine Frage nach Administratorrechten, am Ende „Fertig!“.
9. [ ] Falls SmartScreen oder der Virenschutz etwas meldet: Text notieren.

Bei Fehlern: leere Datei `debug.on` in den Spielordner, noch einmal starten, `ldhmm_*.log` aufheben.

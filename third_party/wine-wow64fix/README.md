# Rosetta-2-Fix für Wine (wow64cpu.dll)

Wine im WoW64-Modus stürzt unter Rosetta 2 (Apple Silicon) zufällig ab, wenn 32-Bit-Code
in 64-Bit-Systemaufrufe wechselt (WineHQ-Bug 60034, Gcenx macOS_Wine_builds Issue #172).
`rosetta.patch` ist der Workaround aus CrossOver 26.3 (WineHQ-Anhang 81767), angepasst an Wine 11.23.

`wow64cpu.dll` ist daraus gebaut (Quelle: Wine 11.23 + `rosetta.patch`, `dlls/wow64cpu`, mit
`entry.c` und `wow64cpu.def` als x86_64-PE-DLL) und ersetzt in Wine Staging 11.23 (Gcenx-Build)
die Datei `lib/wine/x86_64-windows/wow64cpu.dll`.

Lizenz: LGPL 2.1 oder später (wie Wine). Quelltext: https://gitlab.winehq.org/wine/wine (Tag wine-11.23) + Patch hier.

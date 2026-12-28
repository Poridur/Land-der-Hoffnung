CC = i686-w64-mingw32-gcc
WINDRES = i686-w64-mingw32-windres
Anzeige.exe: anzeige.c anzeige.rc anzeige.manifest
	$(WINDRES) anzeige.rc -o anzeige_rc.o
	$(CC) -O2 -Wall -Wextra -mwindows -static -s -o $@ anzeige.c anzeige_rc.o
clean:
	rm -f Anzeige.exe anzeige_rc.o

CC = i686-w64-mingw32-gcc
WINDRES = i686-w64-mingw32-windres
CFLAGS = -O2 -Wall -Wextra -Wno-format-truncation -Wno-unused-parameter
ldhsetup.exe: ldhsetup.c inflate.c inflate.h setup.rc setup.manifest
	$(WINDRES) setup.rc -o setup_rc.o
	$(CC) $(CFLAGS) -static -s -o $@ ldhsetup.c inflate.c setup_rc.o -lcomdlg32 -lole32 -luuid
clean:
	rm -f ldhsetup.exe setup_rc.o

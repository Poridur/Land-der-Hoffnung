CC = i686-w64-mingw32-gcc
CFLAGS = -O2 -Wall -Wextra -Wno-cast-function-type -Wno-format-truncation -static-libgcc
ldhmm.dll: ldhmm.c ldhmm.def
	$(CC) $(CFLAGS) -shared -o $@ ldhmm.c ldhmm.def -lwinmm -lgdi32 -ladvapi32 -Wl,--enable-stdcall-fixup -s
clean:
	rm -f ldhmm.dll

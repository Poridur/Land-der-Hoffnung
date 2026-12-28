/* Prueft, dass jede Meldungsvideo-Datei (VIDEO\MSG*.avi) unter Wine mit MCI (AVIVideo) geoeffnet,
   gespielt und beendet werden kann, wie es das Spiel mit TMediaPlayer tut.
   Aufruf: avitest.exe Datei.avi ...   Ergebnis: Rueckgabewert 0 = alle gut. */
#include <windows.h>
#include <mmsystem.h>
#include <stdio.h>

int main(int argc, char **argv)
{
    int bad = 0;
    HWND w = CreateWindowA("STATIC", "avitest", WS_OVERLAPPEDWINDOW | WS_VISIBLE, 0, 0, 200, 220, NULL, NULL, NULL, NULL);
    for (int i = 1; i < argc; i++) {
        char cmd[600], ret[128] = "";
        MCIERROR e; DWORD t0, took;
        snprintf(cmd, sizeof cmd, "open \"%s\" type avivideo alias v style child parent %lu", argv[i], (unsigned long)(UINT_PTR)w);
        e = mciSendStringA(cmd, ret, sizeof ret, NULL);
        if (e) { mciGetErrorStringA(e, ret, sizeof ret); printf("FEHLER %s: open: %s\n", argv[i], ret); bad++; continue; }
        mciSendStringA("status v length", ret, sizeof ret, NULL);
        long len = atol(ret);
        mciSendStringA("put v window at 0 0 180 180", NULL, 0, NULL);
        t0 = GetTickCount();
        e = mciSendStringA("play v wait", ret, sizeof ret, NULL);
        took = GetTickCount() - t0;
        if (e) { mciGetErrorStringA(e, ret, sizeof ret); printf("FEHLER %s: play: %s\n", argv[i], ret); bad++; }
        else if (len < 100 || took < 3000) { printf("FEHLER %s: Laenge %ld Bilder, Spielzeit %lu ms\n", argv[i], len, (unsigned long)took); bad++; }
        else printf("ok     %s: %ld Bilder, gespielt in %lu ms\n", argv[i], len, (unsigned long)took);
        fflush(stdout);
        mciSendStringA("close v", NULL, 0, NULL);
    }
    return bad != 0;
}

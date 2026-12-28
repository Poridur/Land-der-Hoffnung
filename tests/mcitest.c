/* Prueft ldhmm.dll ohne das Spiel: CD-Musik ueber MCI, portable Pfade, CD-Laufwerk.
   Liegt im Test in einem Spielordner mit MUSIC\ und CD\ (siehe test_ldhmm.sh). */
#include <windows.h>
#include <mmsystem.h>
#include <stdio.h>

static MCIERROR (WINAPI *mci)(MCIDEVICEID, UINT, DWORD_PTR, DWORD_PTR);
static int bad;
#define CHECK(c, ...) do { int ok_ = !!(c); if (!ok_) bad++; printf("%s ", ok_ ? "ok    " : "FEHLER"); printf(__VA_ARGS__); printf("\n"); fflush(stdout); } while (0)

static MCIDEVICEID id;
static DWORD st(DWORD item, DWORD track)
{
    MCI_STATUS_PARMS s = {0}; s.dwItem = item; s.dwTrack = track;
    MCIERROR e = mci(id, MCI_STATUS, MCI_STATUS_ITEM | (track ? MCI_TRACK : 0), (DWORD_PTR)&s);
    return e ? 0xffffffff : (DWORD)s.dwReturn;
}
static MCIERROR play(HWND h, DWORD from, DWORD to)
{
    MCI_PLAY_PARMS p = {0}; p.dwCallback = (DWORD_PTR)h; p.dwFrom = from; p.dwTo = to;
    return mci(id, MCI_PLAY, MCI_NOTIFY | (from ? MCI_FROM : 0) | (to ? MCI_TO : 0), (DWORD_PTR)&p);
}
/* wartet auf MM_MCINOTIFY; liefert Code oder -1 */
static int wait_note(DWORD ms, DWORD *took)
{
    DWORD t = GetTickCount(); MSG m;
    while (GetTickCount() - t < ms) {
        while (PeekMessageA(&m, NULL, 0, 0, PM_REMOVE)) {
            if (m.message == MM_MCINOTIFY) { if (took) *took = GetTickCount() - t; return (int)m.wParam; }
            DispatchMessageA(&m);
        }
        Sleep(5);
    }
    return -1;
}

/* "mcitest lang": Track 2 bis zum Ende spielen, waehrend von aussen der Tonserver stirbt (test_tonverlust.sh) */
static int lang(void)
{
    HMODULE l = LoadLibraryA("ldhmm.dll"); DWORD took = 0;
    CHECK(l, "ldhmm.dll geladen"); if (!l) return 1;
    mci = (void *)GetProcAddress(l, "mciSendCommandA");
    HWND h = CreateWindowA("STATIC", "t", 0, 0, 0, 9, 9, HWND_MESSAGE, NULL, NULL, NULL);
    MCI_OPEN_PARMSA op = {0}; op.lpstrDeviceType = "cdaudio"; mci(0, MCI_OPEN, MCI_OPEN_TYPE, (DWORD_PTR)&op); id = op.wDeviceID;
    MCI_SET_PARMS sp = {0}; sp.dwTimeFormat = MCI_FORMAT_TMSF; mci(id, MCI_SET, MCI_SET_TIME_FORMAT, (DWORD_PTR)&sp);
    Sleep(3000); CHECK(!play(h, MCI_MAKE_TMSF(2, 0, 0, 0), 0), "Track 2 spielen");
    int r = wait_note(60000, &took); CHECK(r == MCI_NOTIFY_SUCCESSFUL, "Ende gemeldet nach %lu ms (%d)", took, r);
    CHECK(took > 28000 && took < 42000, "Dauer passt trotz Ausfall");
    puts(bad ? "FEHLER" : "ALLES OK"); return bad != 0;
}

int main(int argc, char **argv)
{
    if (argc > 1 && !strcmp(argv[1], "lang")) return lang();
    char dir[MAX_PATH], b[MAX_PATH]; DWORD took = 0, p1, p2;
    HMODULE l = LoadLibraryA("ldhmm.dll");
    CHECK(l, "ldhmm.dll geladen (%lu)", GetLastError()); if (!l) return 1;
    mci = (void *)GetProcAddress(l, "mciSendCommandA");
    GetModuleFileNameA(NULL, dir, MAX_PATH); *strrchr(dir, '\\') = 0;

    /* portable Pfade */
    GetWindowsDirectoryA(b, sizeof b); CHECK(!strcmp(b, dir), "Windows-Ordner -> Spielordner (%s)", b);
    CHECK(GetWindowsDirectoryA(b, 3) == strlen(dir) + 1, "zu kleiner Puffer");
    char ini[MAX_PATH]; snprintf(ini, sizeof ini, "%s\\LOH.INI", dir);
    GetPrivateProfileStringA("STARTUP", "INSTALLDIR", "", b, sizeof b, ini); CHECK(!strcmp(b, dir), "INSTALLDIR (%s)", b);
    GetPrivateProfileStringA("STARTUP", "SOUNDVOLUME", "", b, sizeof b, ini); CHECK(!strcmp(b, "8"), "SOUNDVOLUME (%s)", b);
    GetPrivateProfileStringA("STARTUP", "SOURCEDRV", "", b, sizeof b, ini); CHECK(b[0] >= 'D' && b[1] == ':', "SOURCEDRV (%s)", b);
    char f[MAX_PATH + 32]; snprintf(f, sizeof f, "%s\\DATA\\probe.txt", b);
    CHECK(GetFileAttributesA(f) != INVALID_FILE_ATTRIBUTES, "CD-Datei %s", f);
    snprintf(f, sizeof f, "%s\\", b); CHECK(GetDriveTypeA(f) == DRIVE_CDROM, "Laufwerk gilt als CD");

    /* Musik: Track 2 und 3 je 2 s, Track 4 1 s */
    HWND h = CreateWindowA("STATIC", "t", 0, 0, 0, 9, 9, HWND_MESSAGE, NULL, NULL, NULL);
    MCI_OPEN_PARMSA op = {0}; op.lpstrDeviceType = "cdaudio";
    CHECK(!mci(0, MCI_OPEN, MCI_OPEN_TYPE, (DWORD_PTR)&op), "cdaudio oeffnen"); id = op.wDeviceID;
    MCI_SET_PARMS sp = {0}; sp.dwTimeFormat = MCI_FORMAT_TMSF;
    CHECK(!mci(id, MCI_SET, MCI_SET_TIME_FORMAT, (DWORD_PTR)&sp), "Zeitformat TMSF");
    CHECK(st(MCI_STATUS_NUMBER_OF_TRACKS, 0) == 4, "4 Tracks");
    CHECK(st(MCI_STATUS_LENGTH, 2) == MCI_MAKE_MSF(0, 2, 0), "Laenge Track 2");
    CHECK(st(MCI_STATUS_LENGTH, 9) == 0xffffffff, "Track 9 gibt es nicht");

    Sleep(3000);   /* Tongeraet wird beim Laden geoeffnet, das dauert beim ersten Mal */
    CHECK(!play(h, MCI_MAKE_TMSF(2, 0, 0, 0), MCI_MAKE_TMSF(3, 0, 0, 0)), "Track 2 spielen");
    CHECK(st(MCI_STATUS_MODE, 0) == MCI_MODE_PLAY, "Modus: spielt");
    int r = wait_note(4000, &took); CHECK(r == MCI_NOTIFY_SUCCESSFUL && took > 1500 && took < 3000, "Ende gemeldet nach %lu ms (%d)", took, r);
    CHECK(st(MCI_STATUS_MODE, 0) == MCI_MODE_STOP, "Modus: steht");

    play(h, MCI_MAKE_TMSF(3, 0, 0, 0), MCI_MAKE_TMSF(4, 0, 0, 0)); Sleep(700);
    mci(id, MCI_PAUSE, 0, 0); Sleep(300); p1 = st(MCI_STATUS_POSITION, 0); Sleep(1500); p2 = st(MCI_STATUS_POSITION, 0);
    CHECK(p1 == p2 && st(MCI_STATUS_MODE, 0) == MCI_MODE_PAUSE, "Pause haelt an (%lx %lx)", p1, p2);
    mci(id, MCI_RESUME, 0, 0); r = wait_note(4000, &took); CHECK(r == MCI_NOTIFY_SUCCESSFUL, "nach Pause fertig nach %lu ms (%d)", took, r);

    play(h, MCI_MAKE_TMSF(2, 0, 0, 0), 0); Sleep(300); mci(id, MCI_PAUSE, 0, 0); Sleep(200);
    play(h, MCI_MAKE_TMSF(4, 0, 0, 0), 0);
    r = wait_note(1000, NULL); CHECK(r == MCI_NOTIFY_SUPERSEDED, "altes Stueck abgeloest (%d)", r);
    r = wait_note(3000, &took); CHECK(r == MCI_NOTIFY_SUCCESSFUL && took > 600, "neues Stueck nach Pause spielt (%d, %lu ms)", r, took);

    play(h, MCI_MAKE_TMSF(2, 0, 0, 0), 0); Sleep(200); mci(id, MCI_STOP, 0, 0);
    r = wait_note(500, NULL); CHECK(r == MCI_NOTIFY_ABORTED, "Stopp meldet Abbruch (%d)", r);
    CHECK(play(h, MCI_MAKE_TMSF(4, 0, 9, 0), 0) == MCIERR_OUTOFRANGE, "hinter dem Ende: Fehler");
    p1 = GetTickCount();
    for (int i = 0; i < 200; i++) play(h, MCI_MAKE_TMSF(2 + i % 3, 0, 0, 0), 0);
    CHECK(GetTickCount() - p1 < 20000, "200 schnelle Wechsel in %lu ms", GetTickCount() - p1);
    CHECK(!mci(id, MCI_CLOSE, 0, 0), "schliessen");
    printf(bad ? "%d FEHLER\n" : "ALLES OK\n", bad);
    return bad != 0;
}

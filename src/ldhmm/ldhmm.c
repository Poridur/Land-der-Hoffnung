/*
 * ldhmm.dll - Kompatibilitaets-DLL fuer "Land der Hoffnung" (Innonics, 1999)
 *
 * Wird statt winmm.dll von START.exe, MENU.exe, Ldh.exe und Server.exe geladen
 * (Importname in den EXEs gepatcht). Aufgaben:
 *   1. CD-Audio: emuliert das MCI-Geraet "cdaudio" und spielt MUSIC\TrackNN.wav
 *      (Layout aus MUSIC\cdtoc.txt). Ohne cdtoc.txt geht alles an das echte Laufwerk.
 *   2. Portabel: LOH.INI liegt im Spielordner statt in C:\Windows, die CD-Daten
 *      im Unterordner CD\ (kein CD-Laufwerk noetig, Ordner frei verschiebbar).
 *   3. Fensterfixes fuer den Fenstermodus (cnc-ddraw): kein schwarzes Vollbild durch
 *      Server.exe/Ldh.exe, Mausklicks im Menue (Wine), CPU-Last im Leerlauf.
 *   4. Diagnose nur mit Datei debug.on im Spielordner (ldhmm_<pid>.log).
 *
 * Lizenz: MIT (siehe LICENSE)
 */
#include <windows.h>
#include <mmsystem.h>
#include <stdio.h>
#include <string.h>
#include <ctype.h>

#define FAKE_ID     0x4C44   /* "LD" */
#define MAXTRK      99
#define CHUNK_FR    15       /* 15 Frames = 0,2 s pro Puffer */
#define NBUF        4
#define FRAMEBYTES  2352

typedef struct { int audio; DWORD start, len; char file[MAX_PATH]; } TRACK;

static TRACK trk[MAXTRK + 1];
static int ntrk = 0;
static DWORD disc_end = 0;
static char basedir[MAX_PATH];

static CRITICAL_SECTION cs;
static int opened = 0;
static DWORD tfmt = MCI_FORMAT_MSF;
static DWORD cur_pos = 150;           /* absolute Frames (inkl. 2s Offset) */
static volatile int mode = MCI_MODE_STOP;
static volatile LONG stop_req = 0;
static volatile LONG pause_req = 0;
static DWORD play_from, play_to;
static HWND notify_hwnd = NULL;       /* offene Notification des laufenden PLAY */
static FILE *logf = NULL;

static void lg(const char *fmt, ...)
{
    if (!logf) return;
    va_list ap; va_start(ap, fmt); vfprintf(logf, fmt, ap); va_end(ap);
    fputc('\n', logf); fflush(logf);
}

/* ---------- Zeitformate ---------- */
static int track_of(DWORD abs)
{
    for (int t = 1; t <= ntrk; t++)
        if (abs >= trk[t].start && abs < trk[t].start + trk[t].len) return t;
    return ntrk;
}

static DWORD to_frames(DWORD v)
{
    switch (tfmt) {
    case MCI_FORMAT_MILLISECONDS: return v * 75 / 1000;
    case MCI_FORMAT_FRAMES: return v;
    case MCI_FORMAT_TMSF: {
        int t = MCI_TMSF_TRACK(v);
        if (t < 1) t = 1;
        if (t > ntrk) return disc_end;
        return trk[t].start + MCI_TMSF_MINUTE(v) * 4500 + MCI_TMSF_SECOND(v) * 75 + MCI_TMSF_FRAME(v);
    }
    default: /* MSF */
        return MCI_MSF_MINUTE(v) * 4500 + MCI_MSF_SECOND(v) * 75 + MCI_MSF_FRAME(v);
    }
}

/* abs = absolute Position; rel_track>0 => Laengenangabe (nicht Position) */
static DWORD from_frames(DWORD abs, int is_length)
{
    switch (tfmt) {
    case MCI_FORMAT_MILLISECONDS: return (DWORD)((ULONGLONG)abs * 1000 / 75);
    case MCI_FORMAT_FRAMES: return abs;
    case MCI_FORMAT_TMSF:
        if (is_length) return MCI_MAKE_MSF(abs / 4500, (abs / 75) % 60, abs % 75);
        else {
            int t = track_of(abs); DWORD r = abs - trk[t].start;
            return MCI_MAKE_TMSF(t, r / 4500, (r / 75) % 60, r % 75);
        }
    default:
        return MCI_MAKE_MSF(abs / 4500, (abs / 75) % 60, abs % 75);
    }
}

/* ---------- Wiedergabe-Engine: EIN dauerhafter Thread, waveOut einmal offen ----------
 * Hintergrund: Unter Wine/macOS (WoW64, Rosetta) fuehrt das Erzeugen neuer Threads
 * waehrend des Spiels zu Abstuerzen in anderen Threads. Deshalb wird hier alles
 * beim Laden der DLL angelegt und danach nur noch wiederverwendet. */
static HANDLE cmd_ev, ack_ev, out_ev;
static volatile LONG cmd_gen = 0, ack_gen = 0;
static volatile LONG cmd_stop = 0;     /* 1 = stoppen */
static HWAVEOUT wo = NULL;
static UINT timer_id = 0;

static void CALLBACK keepalive_timer(UINT id, UINT msg, DWORD_PTR u, DWORD_PTR a, DWORD_PTR b) { (void)id; (void)msg; (void)u; (void)a; (void)b; }

static void open_wave(void)
{
    WAVEFORMATEX wf = { WAVE_FORMAT_PCM, 2, 44100, 44100 * 4, 4, 16, 0 };
    if (waveOutOpen(&wo, WAVE_MAPPER, &wf, (DWORD_PTR)out_ev, 0, CALLBACK_EVENT) != MMSYSERR_NOERROR) { lg("waveOutOpen fehlgeschlagen"); wo = NULL; }
    else {
        lg("waveOut vorab geoeffnet");
        char m[MAX_PATH]; snprintf(m, sizeof m, "%s\\mute.on", basedir);   /* Tests: CD-Musik stumm */
        if (GetFileAttributesA(m) != INVALID_FILE_ATTRIBUTES) { waveOutSetVolume(wo, 0); lg("stumm (mute.on)"); }
    }
}

static DWORD WINAPI engine(LPVOID unused)
{
    (void)unused;
    out_ev = CreateEvent(NULL, FALSE, FALSE, NULL);
    open_wave();
    timer_id = timeSetEvent(1000, 100, keepalive_timer, 0, TIME_PERIODIC);

    WAVEHDR hdr[NBUF]; char *buf[NBUF];
    for (int i = 0; i < NBUF; i++) {
        buf[i] = HeapAlloc(GetProcessHeap(), 0, CHUNK_FR * FRAMEBYTES);
        memset(&hdr[i], 0, sizeof hdr[i]); hdr[i].lpData = buf[i]; hdr[i].dwFlags = WHDR_DONE;
    }
    LONG my_gen = 0; int playing = 0, paused = 0;
    int last_busy = 0;
    DWORD last_done = 0;             /* zuletzt ein Puffer fertig oder nachgelegt */
    DWORD t0 = 0, base = 0;          /* Startzeit und -position fuer stumme Wiedergabe ohne Audiogeraet */
    DWORD last_try = 0;              /* letzter Versuch, das Audiogeraet wieder zu oeffnen */
    DWORD pos = 0, end = 0;
    FILE *f = NULL; int ft = -1;
    HANDLE evs[2] = { cmd_ev, out_ev };

    for (;;) {
        WaitForMultipleObjects(2, evs, FALSE, playing ? 100 : INFINITE);
        LONG g = cmd_gen;
        if (g != my_gen) {               /* neuer Befehl (Play oder Stop) */
            my_gen = g;
            if (wo) { waveOutReset(wo); if (paused) waveOutRestart(wo); }   /* Pause ueberlebt sonst das Reset */
            for (int i = 0; i < NBUF; i++) if (wo && (hdr[i].dwFlags & WHDR_PREPARED)) waveOutUnprepareHeader(wo, &hdr[i], sizeof hdr[i]);
            paused = 0;
            if (cmd_stop) playing = 0;
            else { playing = 1; pos = base = play_from; end = play_to; if (!wo) open_wave(); last_done = last_try = t0 = GetTickCount(); }
            InterlockedExchange(&ack_gen, g); SetEvent(ack_ev);
        }
        if (!playing) continue;
        int busy = 0, lost = 0;
        if (!wo) {
            /* kein Audiogeraet: Position in Echtzeit weiterzaehlen, damit Track-Ende und
               MCI_WAIT trotzdem wie mit echter Wiedergabe funktionieren */
            if (pause_req) { t0 = GetTickCount() - (pos - base) * 1000 / 75; continue; }
            DWORD p = base + (GetTickCount() - t0) * 75 / 1000;
            pos = p < end ? p : end;
            EnterCriticalSection(&cs); cur_pos = pos; LeaveCriticalSection(&cs);
            if (pos < end && GetTickCount() - last_try > 5000) {      /* Geraet wieder da? Dann ab hier weiterspielen */
                open_wave(); last_done = last_try = GetTickCount();
                if (wo) lg("Tonausgabe wieder da");
            }
        } else {
        if (pause_req && !paused) { waveOutPause(wo); paused = 1; }
        if (!pause_req && paused) { waveOutRestart(wo); paused = 0; }
        if (paused) { last_done = GetTickCount(); continue; }

        for (int i = 0; i < NBUF; i++) {
            if (!(hdr[i].dwFlags & WHDR_DONE)) { busy++; continue; }
            if (hdr[i].dwFlags & WHDR_PREPARED) waveOutUnprepareHeader(wo, &hdr[i], sizeof hdr[i]);
            if (pos >= end) continue;
            int t = track_of(pos);
            if (!trk[t].audio) { DWORD next = trk[t].start + trk[t].len; pos = next > pos ? next : end; continue; }
            if (t != ft) { if (f) fclose(f); f = fopen(trk[t].file, "rb"); ft = t; if (!f) lg("kann %s nicht oeffnen", trk[t].file); }
            DWORD tend = trk[t].start + trk[t].len, n = CHUNK_FR;
            if (pos + n > end) n = end - pos;
            if (pos + n > tend) n = tend - pos;
            DWORD got = 0;
            if (f) { fseek(f, 44 + (long)(pos - trk[t].start) * FRAMEBYTES, SEEK_SET); got = fread(buf[i], 1, n * FRAMEBYTES, f); }
            if (got < n * FRAMEBYTES) memset(buf[i] + got, 0, n * FRAMEBYTES - got);
            hdr[i].dwBufferLength = n * FRAMEBYTES; hdr[i].dwFlags = 0;
            if (waveOutPrepareHeader(wo, &hdr[i], sizeof hdr[i]) != MMSYSERR_NOERROR ||
                waveOutWrite(wo, &hdr[i], sizeof hdr[i]) != MMSYSERR_NOERROR) {
                lost = 1; break;
            }
            pos += n; busy++; last_done = GetTickCount();
            EnterCriticalSection(&cs); cur_pos = pos; LeaveCriticalSection(&cs);
        }
        if (busy != last_busy) { last_busy = busy; last_done = GetTickCount(); }   /* auch am Stueckende, wenn nichts mehr nachkommt */
        if (lost || GetTickCount() - last_done > 3000) {
            /* Audiogeraet weg (z. B. Kopfhoerer abgezogen, Tonserver neu gestartet): neu oeffnen;
               geht das nicht, stumm weiterzaehlen und es alle 5 s wieder versuchen */
            lg("Tonausgabe steht, Geraet wird neu geoeffnet");
            waveOutReset(wo);
            for (int k = 0; k < NBUF; k++) {
                if (hdr[k].dwFlags & WHDR_PREPARED) waveOutUnprepareHeader(wo, &hdr[k], sizeof hdr[k]);
                hdr[k].dwFlags = WHDR_DONE;
            }
            waveOutClose(wo); wo = NULL;
            open_wave();
            last_done = last_try = t0 = GetTickCount(); base = pos;
            continue;
        }
        }
        if (busy == 0 && pos >= end) {
            playing = 0;
            HWND h;
            EnterCriticalSection(&cs);
            if (cmd_gen == my_gen) { mode = MCI_MODE_STOP; cur_pos = end; }
            h = notify_hwnd; notify_hwnd = NULL;
            LeaveCriticalSection(&cs);
            if (h) { lg("Track-Ende -> MM_MCINOTIFY SUCCESSFUL"); PostMessageA(h, MM_MCINOTIFY, MCI_NOTIFY_SUCCESSFUL, FAKE_ID); }
        }
    }
    return 0;
}

static void engine_cmd(int stop)
{
    InterlockedExchange(&cmd_stop, stop);
    LONG g = InterlockedIncrement(&cmd_gen);
    SetEvent(cmd_ev);
    for (int i = 0; i < 100 && ack_gen < g; i++) WaitForSingleObject(ack_ev, 20);
}

static void stop_player(UINT notify_code)
{
    HWND h;
    EnterCriticalSection(&cs);
    h = notify_hwnd; notify_hwnd = NULL;
    LeaveCriticalSection(&cs);
    if (mode == MCI_MODE_PLAY || mode == MCI_MODE_PAUSE) engine_cmd(1);
    InterlockedExchange(&pause_req, 0);
    mode = MCI_MODE_STOP;
    if (h && notify_code) PostMessageA(h, MM_MCINOTIFY, notify_code, FAKE_ID);
}

/* ---------- TOC laden ---------- */
static void load_toc(void)
{
    char p[MAX_PATH];
    snprintf(p, sizeof p, "%s\\MUSIC\\cdtoc.txt", basedir);
    FILE *f = fopen(p, "r");
    ntrk = 0;
    if (!f) { lg("cdtoc.txt fehlt: %s", p); return; }
    char line[256];
    while (fgets(line, sizeof line, f)) {
        int t, a; unsigned long s, l;
        if (sscanf(line, "%d %d %lu %lu", &t, &a, &s, &l) == 4 && t >= 1 && t <= MAXTRK && l > 0 && l < 0x100000 && s < 0x100000) {
            trk[t].audio = a; trk[t].start = s; trk[t].len = l;
            snprintf(trk[t].file, MAX_PATH, "%s\\MUSIC\\Track%02d.wav", basedir, t);
            if (t > ntrk) ntrk = t;
            if (s + l > disc_end) disc_end = s + l;
        }
    }
    fclose(f);
    for (int t = 1; t <= ntrk; t++) if (!trk[t].len) { lg("cdtoc.txt: Track %d fehlt, Musik aus", t); ntrk = 0; }
    lg("TOC: %d Tracks, Ende %lu", ntrk, (unsigned long)disc_end);
}

static void notify_now(DWORD flags, DWORD_PTR cb)
{
    if ((flags & MCI_NOTIFY) && cb)
        PostMessageA((HWND)cb, MM_MCINOTIFY, MCI_NOTIFY_SUCCESSFUL, FAKE_ID);
}

static int is_cd_open(DWORD flags, MCI_OPEN_PARMSA *op)
{
    if (!(flags & MCI_OPEN_TYPE)) return 0;
    if (flags & MCI_OPEN_TYPE_ID)
        return LOWORD((DWORD_PTR)op->lpstrDeviceType) == MCI_DEVTYPE_CD_AUDIO;
    return op->lpstrDeviceType && lstrcmpiA(op->lpstrDeviceType, "cdaudio") == 0;
}

static MCIERROR cd_command(UINT msg, DWORD flags, DWORD_PTR parm)
{
    switch (msg) {
    case MCI_CLOSE:
        stop_player(MCI_NOTIFY_ABORTED);
        opened = 0;
        if (parm) notify_now(flags, ((MCI_GENERIC_PARMS *)parm)->dwCallback);
        return 0;

    case MCI_SET: {
        MCI_SET_PARMS *sp = (MCI_SET_PARMS *)parm;
        if (sp && (flags & MCI_SET_TIME_FORMAT)) { tfmt = sp->dwTimeFormat; lg("SET timeformat %lu", (unsigned long)tfmt); }
        if (sp) notify_now(flags, sp->dwCallback);
        return 0;
    }

    case MCI_PLAY: {
        MCI_PLAY_PARMS *pp = (MCI_PLAY_PARMS *)parm;
        DWORD from, to;
        EnterCriticalSection(&cs); from = cur_pos; LeaveCriticalSection(&cs);
        if (pp && (flags & MCI_FROM)) from = to_frames(pp->dwFrom);
        to = disc_end;
        if (pp && (flags & MCI_TO)) to = to_frames(pp->dwTo);
        lg("PLAY raw from=%lx to=%lx tfmt=%lu", pp ? (unsigned long)pp->dwFrom : 0, pp ? (unsigned long)pp->dwTo : 0, (unsigned long)tfmt);
        lg("PLAY from=%lu to=%lu (Track %d) flags=%lx", (unsigned long)from, (unsigned long)to, track_of(from), (unsigned long)flags);
        stop_player(MCI_NOTIFY_SUPERSEDED);
        if (from >= disc_end || to > disc_end || from > to) return MCIERR_OUTOFRANGE;
        play_from = from; play_to = to; cur_pos = from;
        if (pp && (flags & MCI_NOTIFY)) notify_hwnd = (HWND)pp->dwCallback;
        mode = MCI_MODE_PLAY;
        engine_cmd(0);
        if (flags & MCI_WAIT) { while (mode == MCI_MODE_PLAY) Sleep(50); }
        return 0;
    }

    case MCI_STOP:
        stop_player(MCI_NOTIFY_ABORTED);
        if (parm) notify_now(flags, ((MCI_GENERIC_PARMS *)parm)->dwCallback);
        return 0;

    case MCI_PAUSE:
        if (mode == MCI_MODE_PLAY) { InterlockedExchange(&pause_req, 1); mode = MCI_MODE_PAUSE; }
        if (parm) notify_now(flags, ((MCI_GENERIC_PARMS *)parm)->dwCallback);
        return 0;

    case MCI_RESUME:
        if (mode == MCI_MODE_PAUSE) { InterlockedExchange(&pause_req, 0); mode = MCI_MODE_PLAY; }
        if (parm) notify_now(flags, ((MCI_GENERIC_PARMS *)parm)->dwCallback);
        return 0;

    case MCI_SEEK: {
        MCI_SEEK_PARMS *sp = (MCI_SEEK_PARMS *)parm;
        stop_player(MCI_NOTIFY_ABORTED);
        if (flags & MCI_SEEK_TO_START) cur_pos = ntrk ? trk[1].start : 150;
        else if (flags & MCI_SEEK_TO_END) cur_pos = disc_end;
        else if (sp && (flags & MCI_TO)) cur_pos = to_frames(sp->dwTo);
        if (sp) notify_now(flags, sp->dwCallback);
        return 0;
    }

    case MCI_STATUS: {
        MCI_STATUS_PARMS *sp = (MCI_STATUS_PARMS *)parm;
        if (sp) lg("STATUS item=%lx track=%lu flags=%lx", (unsigned long)sp->dwItem, (unsigned long)sp->dwTrack, (unsigned long)flags);
        if (!sp || !(flags & MCI_STATUS_ITEM)) return MCIERR_MISSING_PARAMETER;
        int t = (flags & MCI_TRACK) ? (int)sp->dwTrack : 0;
        if ((flags & MCI_TRACK) && (t < 1 || t > ntrk)) return MCIERR_OUTOFRANGE;
        DWORD pos; EnterCriticalSection(&cs); pos = cur_pos; LeaveCriticalSection(&cs);
        switch (sp->dwItem) {
        case MCI_STATUS_LENGTH:
            sp->dwReturn = t ? from_frames(trk[t].len, 1) : from_frames(disc_end - 150, 1);
            break;
        case MCI_STATUS_POSITION:
            if (t) sp->dwReturn = from_frames(trk[t].start, 0);
            else if (flags & MCI_STATUS_START) sp->dwReturn = from_frames(150, 0);
            else sp->dwReturn = from_frames(pos, 0);
            break;
        case MCI_STATUS_NUMBER_OF_TRACKS: sp->dwReturn = ntrk; break;
        case MCI_STATUS_MODE: sp->dwReturn = mode; break;
        case MCI_STATUS_MEDIA_PRESENT: sp->dwReturn = TRUE; break;
        case MCI_STATUS_TIME_FORMAT: sp->dwReturn = tfmt; break;
        case MCI_STATUS_READY: sp->dwReturn = TRUE; break;
        case MCI_STATUS_CURRENT_TRACK: sp->dwReturn = track_of(pos); break;
        case MCI_CDA_STATUS_TYPE_TRACK:
            sp->dwReturn = (t && trk[t].audio) ? MCI_CDA_TRACK_AUDIO : MCI_CDA_TRACK_OTHER;
            break;
        default:
            lg("STATUS unbekanntes Item %lx", (unsigned long)sp->dwItem);
            return MCIERR_UNSUPPORTED_FUNCTION;
        }
        notify_now(flags, sp->dwCallback);
        return 0;
    }

    case MCI_GETDEVCAPS: {
        MCI_GETDEVCAPS_PARMS *gp = (MCI_GETDEVCAPS_PARMS *)parm;
        if (!gp || !(flags & MCI_GETDEVCAPS_ITEM)) return MCIERR_MISSING_PARAMETER;
        switch (gp->dwItem) {
        case MCI_GETDEVCAPS_HAS_AUDIO:
        case MCI_GETDEVCAPS_CAN_EJECT:
        case MCI_GETDEVCAPS_CAN_PLAY: gp->dwReturn = TRUE; break;
        case MCI_GETDEVCAPS_DEVICE_TYPE: gp->dwReturn = MCI_DEVTYPE_CD_AUDIO; break;
        default: gp->dwReturn = FALSE; break;
        }
        notify_now(flags, gp->dwCallback);
        return 0;
    }

    case MCI_INFO: {
        MCI_INFO_PARMSA *ip = (MCI_INFO_PARMSA *)parm;
        if (ip && ip->lpstrReturn && ip->dwRetSize) lstrcpynA(ip->lpstrReturn, "LDH CD Audio", ip->dwRetSize);
        return 0;
    }

    default:
        lg("unbehandelter CD-Befehl %x", msg);
        if (parm) notify_now(flags, ((MCI_GENERIC_PARMS *)parm)->dwCallback);
        return 0;
    }
}

__declspec(dllexport) MCIERROR WINAPI ldh_mciSendCommandA(MCIDEVICEID id, UINT msg, DWORD_PTR flags, DWORD_PTR parm)
{
    if (msg == MCI_OPEN && parm) {
        MCI_OPEN_PARMSA *op = (MCI_OPEN_PARMSA *)parm;
        /* ohne MUSIC\cdtoc.txt: echtes CD-Laufwerk benutzen */
        if (ntrk && is_cd_open((DWORD)flags, op)) {
            lg("OPEN cdaudio (flags %lx)", (unsigned long)flags);
            opened = 1;
            op->wDeviceID = FAKE_ID;
            notify_now((DWORD)flags, op->dwCallback);
            return 0;
        }
    }
    if (id == FAKE_ID) return cd_command(msg, (DWORD)flags, parm);
    if (id == MCI_ALL_DEVICE_ID && opened && (msg == MCI_CLOSE || msg == MCI_STOP)) {
        stop_player(MCI_NOTIFY_ABORTED);
        if (msg == MCI_CLOSE) opened = 0;
    }
    MCIERROR r = mciSendCommandA(id, msg, flags, parm);
    if (logf) {     /* Diagnose: andere MCI-Geraete (Videos) */
        if (msg == MCI_OPEN && parm) {
            MCI_OPEN_PARMSA *op = (MCI_OPEN_PARMSA *)parm;
            lg("MCI OPEN typ=%s datei=%s -> %lu id=%u", (flags & MCI_OPEN_TYPE) && !(flags & MCI_OPEN_TYPE_ID) && op->lpstrDeviceType ? op->lpstrDeviceType : "-",
               (flags & MCI_OPEN_ELEMENT) && op->lpstrElementName ? op->lpstrElementName : "-", (unsigned long)r, op->wDeviceID);
        } else lg("MCI id=%u msg=%x flags=%lx -> %lu", id, msg, (unsigned long)flags, (unsigned long)r);
    }
    return r;
}

__declspec(dllexport) BOOL WINAPI ldh_mciGetErrorStringA(MCIERROR err, LPSTR buf, UINT len)
{
    return mciGetErrorStringA(err, buf, len);
}

/* ======================================================================
 *  Umgebung
 * ====================================================================== */
static HINSTANCE self_mod;
static int is_wine, is_server;
static char cddir[MAX_PATH];           /* <Spielordner>\CD, leer wenn nicht vorhanden */
static char cddrive[4];                /* Laufwerk, unter dem cddir eingehaengt ist, z. B. "L:" */

static int dir_exists(const char *p)
{
    DWORD a = GetFileAttributesA(p);
    return a != INVALID_FILE_ATTRIBUTES && (a & FILE_ATTRIBUTE_DIRECTORY);
}
static int file_exists(const char *p)
{
    return GetFileAttributesA(p) != INVALID_FILE_ATTRIBUTES;
}

/* IAT der EXE patchen. Borland-Linker: kein OriginalFirstThunk -> ueber Zieladresse vergleichen. */
static void iat_patch(const char *dll, const char *fn, void *repl, void **orig)
{
    BYTE *base = (BYTE *)GetModuleHandleA(NULL);
    IMAGE_NT_HEADERS *nt = (IMAGE_NT_HEADERS *)(base + ((IMAGE_DOS_HEADER *)base)->e_lfanew);
    IMAGE_DATA_DIRECTORY *dd = &nt->OptionalHeader.DataDirectory[IMAGE_DIRECTORY_ENTRY_IMPORT];
    void *target = (void *)GetProcAddress(GetModuleHandleA(dll), fn);
    if (!dd->VirtualAddress || !target) return;
    for (IMAGE_IMPORT_DESCRIPTOR *d = (IMAGE_IMPORT_DESCRIPTOR *)(base + dd->VirtualAddress); d->Name; d++) {
        if (_stricmp((char *)(base + d->Name), dll)) continue;
        for (IMAGE_THUNK_DATA *ft = (IMAGE_THUNK_DATA *)(base + d->FirstThunk); ft->u1.Function; ft++) {
            if ((void *)ft->u1.Function != target) continue;
            DWORD old; VirtualProtect(&ft->u1.Function, 4, PAGE_READWRITE, &old);
            *orig = target; ft->u1.Function = (DWORD_PTR)repl;
            VirtualProtect(&ft->u1.Function, 4, old, &old);
        }
    }
}

/* Speicherabfrage: Auf Rechnern mit viel Speicher liefert GlobalMemoryStatus Werte, die das Spiel als negative
   Zahl liest ("You have only -1 K of page memory!"). Werte auf knapp 2 GB begrenzen. Wine ist nicht betroffen. */
static void (WINAPI *o_memstat)(LPMEMORYSTATUS);
static void WINAPI my_memstat(LPMEMORYSTATUS m)
{
    MEMORYSTATUSEX x; x.dwLength = sizeof x;
    if (!m || !GlobalMemoryStatusEx(&x)) { if (o_memstat) o_memstat(m); return; }
    const DWORDLONG cap = 0x7FF00000;   /* knapp 2 GB */
    m->dwLength = sizeof *m; m->dwMemoryLoad = x.dwMemoryLoad;
    m->dwTotalPhys = (SIZE_T)(x.ullTotalPhys < cap ? x.ullTotalPhys : cap);
    m->dwAvailPhys = (SIZE_T)(x.ullAvailPhys < cap ? x.ullAvailPhys : cap);
    m->dwTotalPageFile = (SIZE_T)(x.ullTotalPageFile < cap ? x.ullTotalPageFile : cap);
    m->dwAvailPageFile = (SIZE_T)(x.ullAvailPageFile < cap ? x.ullAvailPageFile : cap);
    m->dwTotalVirtual = (SIZE_T)(x.ullTotalVirtual < cap ? x.ullTotalVirtual : cap);
    m->dwAvailVirtual = (SIZE_T)(x.ullAvailVirtual < cap ? x.ullAvailVirtual : cap);
}

/* ======================================================================
 *  Portabel: Windows-Verzeichnis -> Spielordner, SourceDrv -> CD-Ordner
 * ====================================================================== */
static UINT (WINAPI *o_getwindir)(LPSTR, UINT);
static DWORD (WINAPI *o_getprof)(LPCSTR, LPCSTR, LPCSTR, LPSTR, DWORD, LPCSTR);
static UINT (WINAPI *o_drivetype)(LPCSTR);
static UINT (WINAPI *o_winexec)(LPCSTR, UINT);
static UINT WINAPI my_winexec(LPCSTR cmd, UINT show)   /* nur Diagnose (debug.on) */
{
    UINT r = o_winexec(cmd, show);
    lg("WinExec(\"%s\") -> %u", cmd ? cmd : "", r);
    return r;
}

/* Das Spiel liest/schreibt <Windows>\LOH.INI -> wir liefern den Spielordner. */
static UINT WINAPI my_getwindir(LPSTR buf, UINT n)
{
    UINT len = (UINT)strlen(basedir);
    if (!buf || n <= len) return len + 1;
    memcpy(buf, basedir, len + 1);
    return len;
}

static int is_loh_ini(LPCSTR f)
{
    if (!f) return 0;
    const char *b = strrchr(f, '\\'); b = b ? b + 1 : f;
    return !_stricmp(b, "LOH.INI");
}

static DWORD WINAPI my_getprof(LPCSTR app, LPCSTR key, LPCSTR def, LPSTR ret, DWORD n, LPCSTR file)
{
    if (is_loh_ini(file) && app && key && ret && n && !_stricmp(app, "STARTUP")) {
        const char *v = NULL;
        if (!_stricmp(key, "SourceDrv") && cddrive[0]) v = cddrive;
        else if (!_stricmp(key, "INSTALLDIR")) v = basedir;
        if (v) { lstrcpynA(ret, v, n); lg("INI %s -> %s", key, ret); return (DWORD)strlen(ret); }
    }
    return o_getprof(app, key, def, ret, n, file);
}

/* Ldh.exe bricht ab ("nicht installiert"), wenn SourceDrv kein CD-Laufwerk ist. */
static UINT WINAPI my_drivetype(LPCSTR root)
{
    UINT r = (root && cddrive[0] && toupper((unsigned char)root[0]) == cddrive[0] && root[1] == ':') ? DRIVE_CDROM : o_drivetype(root);
    return r;
}

/* gleiche Datei/gleicher Ordner? (Volume-Seriennummer + Datei-Index) */
static int same_dir(const char *a, const char *b)
{
    BY_HANDLE_FILE_INFORMATION ia, ib; int r = 0;
    HANDLE ha = CreateFileA(a, 0, FILE_SHARE_READ | FILE_SHARE_WRITE, NULL, OPEN_EXISTING, FILE_FLAG_BACKUP_SEMANTICS, NULL);
    HANDLE hb = CreateFileA(b, 0, FILE_SHARE_READ | FILE_SHARE_WRITE, NULL, OPEN_EXISTING, FILE_FLAG_BACKUP_SEMANTICS, NULL);
    if (ha != INVALID_HANDLE_VALUE && hb != INVALID_HANDLE_VALUE &&
        GetFileInformationByHandle(ha, &ia) && GetFileInformationByHandle(hb, &ib))
        r = ia.dwVolumeSerialNumber == ib.dwVolumeSerialNumber && ia.nFileIndexHigh == ib.nFileIndexHigh && ia.nFileIndexLow == ib.nFileIndexLow;
    if (ha != INVALID_HANDLE_VALUE) CloseHandle(ha);
    if (hb != INVALID_HANDLE_VALUE) CloseHandle(hb);
    return r;
}

/* Die EXEs verlangen fuer SourceDrv einen Laufwerksbuchstaben ("D:").
   1. Laufwerk, das schon auf den CD-Ordner zeigt (Wine: vom Starter angelegtes dosdevices/l:)
   2. sonst CD-Ordner wie mit "subst" einhaengen (Windows; ohne Adminrechte, bis zur Abmeldung) */
static void mount_cd(void)
{
    char dev[4] = "X:", p[MAX_PATH], q[MAX_PATH], tgt[2 * MAX_PATH];
    char free_letter = 0;
    /* leere CD-/Kartenleser-Laufwerke: keinen "Kein Datentraeger"-Dialog zeigen */
    UINT oldmode = SetErrorMode(SEM_FAILCRITICALERRORS | SEM_NOOPENFILEERRORBOX);
    snprintf(q, sizeof q, "%s\\DATA", cddir);
    /* veraltete eigene Zuordnungen (Spielordner verschoben) freigeben: Ziel endet auf \CD, existiert nicht mehr */
    for (char c = 'D'; c <= 'Z'; c++) {
        dev[0] = c;
        if (!is_wine && QueryDosDeviceA(dev, tgt, sizeof tgt) && !strncmp(tgt, "\\??\\", 4)) {
            size_t tl = strlen(tgt);
            if (tl > 7 && !_stricmp(tgt + tl - 3, "\\CD") && !dir_exists(tgt + 4)) {
                DefineDosDeviceA(DDD_REMOVE_DEFINITION | DDD_EXACT_MATCH_ON_REMOVE | DDD_RAW_TARGET_PATH | DDD_NO_BROADCAST_SYSTEM, dev, tgt);
                lg("veraltete Zuordnung %s -> %s entfernt", dev, tgt + 4);
            }
        }
    }
    DWORD used = GetLogicalDrives();
    for (char c = 'D'; c <= 'Z'; c++) {
        if (!(used & (1u << (c - 'A')))) { if (c == 'L' || !free_letter) free_letter = c; continue; }
        char root[4] = {c, ':', '\\', 0};
        UINT t = GetDriveTypeA(root);
        if (t == DRIVE_REMOTE || t == DRIVE_NO_ROOT_DIR || t == DRIVE_UNKNOWN) continue;
        snprintf(p, sizeof p, "%c:\\DATA", c);
        if (same_dir(p, q)) {
            dev[0] = c; strcpy(cddrive, dev); lg("CD-Laufwerk %s vorhanden", dev);
            SetErrorMode(oldmode);
            return;
        }
    }
    SetErrorMode(oldmode);
    if (!free_letter) { lg("kein freier Laufwerksbuchstabe"); return; }
    dev[0] = free_letter;
    /* ohne Rundsendung: wir laufen in DllMain, auf andere Fenster darf hier nicht gewartet werden */
    if (!DefineDosDeviceA(DDD_NO_BROADCAST_SYSTEM, dev, cddir)) { lg("DefineDosDevice %s fehlgeschlagen (%lu)", dev, GetLastError()); return; }
    snprintf(p, sizeof p, "%s\\DATA", dev);
    if (!same_dir(p, q)) {
        lg("Laufwerk %s angelegt, aber nicht erreichbar%s", dev, is_wine ? " (Wine: Starter muss dosdevices/l: anlegen)" : "");
        DefineDosDeviceA(DDD_REMOVE_DEFINITION | DDD_NO_BROADCAST_SYSTEM, dev, NULL);
        return;
    }
    strcpy(cddrive, dev);
    lg("CD-Ordner als Laufwerk %s eingehaengt", dev);
}

/* ======================================================================
 *  CPU-Last: Delphi/DelphiX-Leerlauf ruft PeekMessage ~800000x/s auf.
 *  Nach 8 leeren Abfragen bis zu 1 ms auf neue Nachrichten warten. Kommen laufend
 *  Nachrichten (Mission laeuft, Zeitgeber), danach schon nach je 4 weiteren: jeder
 *  Leerlaufdurchgang kostet das Spiel Rechenzeit. Noch oefter warten bremst die Spieluhr
 *  (gemessen: ein Spielmonat 48 s bei 4, 53 s bei 8, 60 s bei 1, 133 s ganz ohne Bremse).
 *  Beim Laden kommen keine Nachrichten und jeder Durchgang laedt ein Stueck: dort in
 *  Ldh.exe nur nach jeder 64. Abfrage warten, sonst dauert das Laden viel laenger.
 *  Abschaltbar mit Datei nothrottle.on.
 * ====================================================================== */
static int is_ldh;
static DWORD main_tid;

/* Menue bleibt nach "Zurueck" im Ladebild stehen: MENU.exe arbeitet dort die Nachrichten ab, bis keine mehr
 *  da ist. Dauert das Zeichnen eines Zeitgebers laenger als sein Takt (langsamer oder ausgelasteter Rechner),
 *  liegt immer schon der naechste bereit und die Schleife endet nie. Kommt derselbe Zeitgeber zum zweiten Mal,
 *  ohne dass die Schlange dazwischen leer war, gilt sie deshalb einmal als leer; er meldet sich ohnehin wieder. */
static struct { HWND h; WPARAM id; } tm_seen[8];
static int ntm;
static int timer_again(const MSG *m)
{
    for (int i = 0; i < ntm; i++) if (tm_seen[i].h == m->hwnd && tm_seen[i].id == m->wParam) return 1;
    if (ntm < 8) { tm_seen[ntm].h = m->hwnd; tm_seen[ntm++].id = m->wParam; }
    return 0;
}
static BOOL (WINAPI *o_peek)(LPMSG, HWND, UINT, UINT, UINT);
static BOOL WINAPI my_peek(LPMSG m, HWND h, UINT a, UINT b, UINT f)
{
    static DWORD empty, last_msg;                 /* nur im Hauptthread benutzt */
    BOOL r = o_peek(m, h, a, b, f);
    if (GetCurrentThreadId() != main_tid) return r;
    if (r) {
        empty = 0; last_msg = GetTickCount();
        if (!is_ldh && (f & PM_REMOVE) && !h && !a && !b && m->message == WM_TIMER && timer_again(m)) { ntm = 0; return FALSE; }
        return r;
    }
    ntm = 0;
    int active = GetTickCount() - last_msg < 250;
    if (++empty < (DWORD)(is_ldh && !active ? 64 : 8)) return r;
    empty = active ? 4 : 0;
    MsgWaitForMultipleObjects(0, NULL, FALSE, 1, QS_ALLINPUT);
    return r;
}

/* ======================================================================
 *  Menue-Klicks: TPage antwortet auf WM_NCHITTEST mit HTTRANSPARENT ueber
 *  grafischen Controls -> Wine stellt Klicks dem TNotebook zu, das sie verwirft.
 *  Hier auf die sichtbare Seite unter dem Mauszeiger umleiten.
 *  (Unter Windows kommen die Klicks gar nicht erst beim TNotebook an.)
 * ====================================================================== */
static volatile HHOOK msg_hook;
static LRESULT CALLBACK msg_proc(int code, WPARAM wp, LPARAM lp)
{
    if (code == HC_ACTION) {
        MSG *m = (MSG *)lp;
        if (m->hwnd && m->message >= WM_MOUSEFIRST && m->message <= WM_MOUSELAST && m->message != WM_MOUSEWHEEL) {
            char nc[16]; GetClassNameA(m->hwnd, nc, sizeof nc);
            if (!strcmp(nc, "TNotebook")) {
                POINT p = {(short)LOWORD(m->lParam), (short)HIWORD(m->lParam)};
                HWND c = ChildWindowFromPointEx(m->hwnd, p, CWP_SKIPINVISIBLE);
                if (c && c != m->hwnd) {
                    MapWindowPoints(m->hwnd, c, &p, 1);
                    m->hwnd = c; m->lParam = MAKELPARAM(p.x, p.y);
                }
            }
        }
    }
    return CallNextHookEx(msg_hook, code, wp, lp);
}

static HWND found_win;
static BOOL CALLBACK find_own(HWND h, LPARAM l)
{
    (void)l;
    DWORD pid; GetWindowThreadProcessId(h, &pid);
    if (pid == GetCurrentProcessId() && IsWindowVisible(h)) { found_win = h; return FALSE; }
    return TRUE;
}

/* Diagnose (nur mit debug.on): Datei shot.req -> shot.bmp vom groessten eigenen Fenster */
static HWND big_win; static LONG big_area;
static BOOL CALLBACK find_big(HWND h, LPARAM l)
{
    (void)l;
    DWORD pid; RECT r; GetWindowThreadProcessId(h, &pid);
    char cls[16] = "";
    GetClassNameA(h, cls, sizeof cls);   /* Vollbild-Hintergrund von cnc-ddraw ueberspringen */
    if (pid == GetCurrentProcessId() && strcmp(cls, "LdhBackdrop") && IsWindowVisible(h) && GetClientRect(h, &r) && r.right * r.bottom > big_area) { big_area = r.right * r.bottom; big_win = h; }
    return TRUE;
}
static void save_shot(const char *out)
{
    big_win = NULL; big_area = 0; EnumWindows(find_big, 0);
    if (!big_win) return;
    RECT r; GetClientRect(big_win, &r);
    int w = r.right, h = r.bottom;
    HDC dc = GetDC(big_win), m = CreateCompatibleDC(dc);
    BITMAPINFO bi = {0}; bi.bmiHeader.biSize = sizeof(BITMAPINFOHEADER);
    bi.bmiHeader.biWidth = w; bi.bmiHeader.biHeight = h; bi.bmiHeader.biPlanes = 1; bi.bmiHeader.biBitCount = 24;
    void *bits; HBITMAP b = CreateDIBSection(dc, &bi, DIB_RGB_COLORS, &bits, 0, 0);
    if (!b) { DeleteDC(m); ReleaseDC(big_win, dc); lg("Bildschirmfoto fehlgeschlagen"); return; }
    HGDIOBJ old = SelectObject(m, b);
    BitBlt(m, 0, 0, w, h, dc, 0, 0, SRCCOPY);
    int stride = (w * 3 + 3) & ~3;
    BITMAPFILEHEADER fh = {0x4d42, sizeof fh + sizeof(BITMAPINFOHEADER) + stride * h, 0, 0, sizeof fh + sizeof(BITMAPINFOHEADER)};
    FILE *f = fopen(out, "wb");
    if (f) { fwrite(&fh, sizeof fh, 1, f); fwrite(&bi.bmiHeader, sizeof(BITMAPINFOHEADER), 1, f); fwrite(bits, stride * h, 1, f); fclose(f); }
    SelectObject(m, old); DeleteObject(b); DeleteDC(m); ReleaseDC(big_win, dc);
    lg("Bildschirmfoto %dx%d -> %s", w, h, out);
}

/* Diagnose: vorgetaeuschte Mausposition fuer click.req (echter Zeiger bleibt unberuehrt) */
static POINT fake_cur; static volatile int fake_on;
static BOOL (WINAPI *o_getcursor)(LPPOINT);
static BOOL WINAPI my_getcursor(LPPOINT p)
{
    if (fake_on && p) { *p = fake_cur; return TRUE; }
    return o_getcursor(p);
}

static void do_click(HWND top, int x, int y, char mode)   /* mode: 'l' links, 'r' rechts, 'm' nur bewegen */
{
    POINT p = {x, y}; HWND h = top;
    for (;;) {
        HWND c = ChildWindowFromPointEx(h, p, CWP_SKIPINVISIBLE | CWP_SKIPTRANSPARENT);
        if (!c || c == h) break;
        MapWindowPoints(h, c, &p, 1); h = c;
    }
    char cn[64] = ""; GetClassNameA(h, cn, sizeof cn);
    lg("Klick %d,%d -> %p %s (%ld,%ld)", x, y, (void *)h, cn, p.x, p.y);
    LPARAM l = MAKELPARAM(p.x, p.y);
    POINT sp = {x, y}; ClientToScreen(top, &sp);
    fake_cur = sp; fake_on = 1; Sleep(300);       /* VCL-Hover liest GetCursorPos -> nur im Spiel vortaeuschen */
    PostMessageA(h, WM_MOUSEMOVE, 0, l); Sleep(80);
    if (mode == 'm') return;
    if (mode == 'r') { PostMessageA(h, WM_RBUTTONDOWN, MK_RBUTTON, l); Sleep(100); PostMessageA(h, WM_RBUTTONUP, 0, l); return; }
    PostMessageA(h, WM_LBUTTONDOWN, MK_LBUTTON, l); Sleep(100);
    PostMessageA(h, WM_LBUTTONUP, 0, l);
}

/* Diagnose: stack.req -> Stapel des Hauptthreads ins Protokoll (erst sammeln, dann protokollieren:
   der angehaltene Thread koennte die Protokoll-Sperre halten) */
static void modname(DWORD_PTR a, char *out, int n);
static void dump_main(void)
{
    HANDLE t = OpenThread(THREAD_SUSPEND_RESUME | THREAD_GET_CONTEXT, FALSE, main_tid);
    if (!t) return;
    DWORD addr[32]; int n = 0; CONTEXT c; memset(&c, 0, sizeof c); c.ContextFlags = CONTEXT_FULL;
    SuspendThread(t);
    if (GetThreadContext(t, &c)) {
        addr[n++] = c.Eip;
        DWORD *sp = (DWORD *)c.Esp;
        for (int i = 0; i < 2000 && n < 32; i++) {
            MEMORY_BASIC_INFORMATION mi;
            if (!VirtualQuery(&sp[i], &mi, sizeof mi) || mi.State != MEM_COMMIT) break;
            DWORD v = sp[i];
            if (VirtualQuery((void *)v, &mi, sizeof mi) && mi.State == MEM_COMMIT && (mi.Protect & (PAGE_EXECUTE | PAGE_EXECUTE_READ | PAGE_EXECUTE_READWRITE))) addr[n++] = v;
        }
    }
    ResumeThread(t); CloseHandle(t);
    char m[300];
    for (int i = 0; i < n; i++) { modname(addr[i], m, sizeof m); lg("  haupt[%d] %s", i, m); }
}

/* Wartet auf das erste sichtbare Fenster und haengt dann den Maus-Hook an dessen Thread. */
static DWORD WINAPI hook_watch(LPVOID u)
{
    (void)u;
    char req[MAX_PATH], out[MAX_PATH];
    char creq[MAX_PATH];
    snprintf(req, sizeof req, "%s\\shot.req", basedir); snprintf(out, sizeof out, "%s\\shot.bmp", basedir);
    snprintf(creq, sizeof creq, "%s\\click.req", basedir);
    char treq[MAX_PATH]; snprintf(treq, sizeof treq, "%s\\toggle.req", basedir);
    for (;;) {          /* bis der Maus-Hook sitzt; mit debug.on dauerhaft (shot.req/click.req) */
        if (!msg_hook) {
            found_win = NULL; EnumWindows(find_own, 0);
            if (found_win) {
                DWORD tid = GetWindowThreadProcessId(found_win, NULL);
                msg_hook = SetWindowsHookExA(WH_GETMESSAGE, msg_proc, self_mod, tid);
                lg("Maus-Hook Thread %lu -> %p", tid, (void *)msg_hook);
            }
        }
        if (logf && file_exists(req)) { DeleteFileA(req); save_shot(out); }
        if (logf && file_exists(creq)) {     /* click.req: "x y" in Client-Koordinaten des groessten Fensters */
            int x = -1, y = -1; char md[8] = "l"; FILE *f = fopen(creq, "r");   /* "x y [l|r|m]" */
            if (f) { if (fscanf(f, "%d %d %7s", &x, &y, md) < 2) x = -1; fclose(f); }
            DeleteFileA(creq);
            big_win = NULL; big_area = 0; EnumWindows(find_big, 0);
            if (big_win && x >= 0) do_click(big_win, x, y, md[0]);
        }
        if (logf && file_exists(treq)) {     /* toggle.req: wie Alt+Enter (cnc-ddraw WM_TOGGLE_FULLSCREEN) */
            DeleteFileA(treq);
            big_win = NULL; big_area = 0; EnumWindows(find_big, 0);
            if (big_win) { PostMessageA(big_win, WM_APP + 117, 0, 0); lg("Umschalten Vollbild/Fenster angefordert"); }
        }
        if (logf) { char sr[MAX_PATH]; snprintf(sr, sizeof sr, "%s\\stack.req", basedir);
            if (file_exists(sr)) { DeleteFileA(sr); lg("Stapel Hauptthread %lu:", main_tid); dump_main(); } }
        if (msg_hook && !logf) break;
        Sleep(300);
    }
    return 0;
}

/* ======================================================================
 *  Kein Vollbild: Ldh.exe-TMainForm ist wsMaximized+bsNone, Server.exe zeigt ein
 *  schwarzes, maximiertes fsStayOnTop-Formular (TForm1). Im Fenstermodus wuerde das
 *  den ganzen Bildschirm schwarz machen.
 *  -> Maximieren unterdruecken, bildschirmgrosse Groessen verwerfen, Server-Fenster 1x1
 *     (verstecken geht nicht: Server braucht sein WM_PAINT fuer den Programmablauf).
 * ====================================================================== */
static HHOOK cbt_hook, cwp_hook;
static int target_win(HWND h)
{
    char c[32];
    if (!h || (GetWindowLongA(h, GWL_STYLE) & WS_CHILD)) return 0;
    GetClassNameA(h, c, sizeof c);
    return !strcmp(c, is_server ? "TForm1" : "TMainForm");
}
static LRESULT CALLBACK cbt_proc(int code, WPARAM wp, LPARAM lp)
{
    if (code == HCBT_MINMAX && (lp == SW_MAXIMIZE || lp == SW_SHOWMAXIMIZED) && target_win((HWND)wp)) {
        /* Windows zeigt ein Fenster, dessen SW_SHOWMAXIMIZED abgelehnt wird, gar nicht an (Wine schon; dort fehlten damit die Seitenleisten im Spiel)
           -> stattdessen normal anzeigen (asynchron, nicht aus dem Hook heraus) */
        if (!is_wine && lp == SW_SHOWMAXIMIZED && !IsWindowVisible((HWND)wp)) ShowWindowAsync((HWND)wp, SW_SHOWNORMAL);
        lg("Maximieren unterdrueckt"); return 1;
    }
    if (code == HCBT_CREATEWND) {
        CBT_CREATEWNDA *cw = (CBT_CREATEWNDA *)lp;
        if (cw->lpcs && !(cw->lpcs->style & WS_CHILD)) {
            char c[32]; GetClassNameA((HWND)wp, c, sizeof c);
            if (!strcmp(c, is_server ? "TForm1" : "TMainForm")) {
                cw->lpcs->style &= ~WS_MAXIMIZE;
                if (is_server) { cw->lpcs->cx = cw->lpcs->cy = 1; cw->lpcs->x = cw->lpcs->y = 0; }
                lg("CREATEWND %s angepasst", c);
            }
        }
    }
    return CallNextHookEx(cbt_hook, code, wp, lp);
}
static struct { HWND h; WNDPROC old; } subs[8];
static int nsubs;
static LRESULT CALLBACK sub_proc(HWND h, UINT m, WPARAM wp, LPARAM lp)
{
    WNDPROC old = NULL;
    for (int i = 0; i < nsubs; i++) if (subs[i].h == h) old = subs[i].old;
    if (m == WM_WINDOWPOSCHANGING) {
        WINDOWPOS *w = (WINDOWPOS *)lp;
        w->cx = w->cy = 1; w->flags &= ~SWP_NOSIZE; w->flags |= SWP_NOACTIVATE;
    }
    if (m == WM_GETMINMAXINFO) {
        MINMAXINFO *mm = (MINMAXINFO *)lp;
        LRESULT r = old ? CallWindowProcA(old, h, m, wp, lp) : 0;
        mm->ptMaxSize.x = mm->ptMaxSize.y = 1; mm->ptMaxTrackSize = mm->ptMaxSize;
        return r;
    }
    if (m == WM_NCDESTROY)   /* Handle kann wiederverwendet werden */
        for (int i = 0; i < nsubs; i++) if (subs[i].h == h) { subs[i] = subs[--nsubs]; break; }
    return old ? CallWindowProcA(old, h, m, wp, lp) : DefWindowProcA(h, m, wp, lp);
}
static void ensure_sub(HWND h)
{
    for (int i = 0; i < nsubs; i++) if (subs[i].h == h) return;
    if (nsubs >= 8) return;
    WNDPROC cur = (WNDPROC)GetWindowLongPtrA(h, GWLP_WNDPROC);
    if (cur == sub_proc) return;
    subs[nsubs].h = h; subs[nsubs].old = cur; nsubs++;
    SetWindowLongPtrA(h, GWLP_WNDPROC, (LONG_PTR)sub_proc);
    lg("Fenster %p unterklassiert", h);
}
static LRESULT CALLBACK cwp_proc(int code, WPARAM wp, LPARAM lp)
{
    if (code == HC_ACTION) {
        CWPSTRUCT *c = (CWPSTRUCT *)lp;
        if (!is_server && c->message == WM_WINDOWPOSCHANGING && target_win(c->hwnd)) {
            WINDOWPOS *w = (WINDOWPOS *)c->lParam;
            int sw = GetSystemMetrics(SM_CXSCREEN), sh = GetSystemMetrics(SM_CYSCREEN);
            if (!(w->flags & SWP_NOSIZE) && w->cx >= sw && w->cy >= sh && w->cx > 1000) {
                lg("Groesse %dx%d verworfen", w->cx, w->cy);
                w->flags |= SWP_NOSIZE | SWP_NOMOVE;
            }
        }
        /* nach WM_CREATE hat die VCL ihre WndProc gesetzt -> jetzt darueber haengen (nur Server.exe;
           im Spiel/Menue haengt cnc-ddraw selbst an der WndProc) */
        if (is_server && (c->message == WM_WINDOWPOSCHANGING || c->message == WM_SHOWWINDOW || c->message == WM_SIZE) && target_win(c->hwnd))
            ensure_sub(c->hwnd);
    }
    return CallNextHookEx(cwp_hook, code, wp, lp);
}

/* ======================================================================
 *  Absturzprotokoll (nur mit debug.on)
 * ====================================================================== */
static void modname(DWORD_PTR a, char *out, int n)
{
    HMODULE m = NULL; char full[MAX_PATH] = "?";
    if (GetModuleHandleExA(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS | GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT, (LPCSTR)a, &m) && m) {
        GetModuleFileNameA(m, full, MAX_PATH);
        const char *b = strrchr(full, '\\'); b = b ? b + 1 : full;
        snprintf(out, n, "%s+%lx", b, (unsigned long)(a - (DWORD_PTR)m));
    } else snprintf(out, n, "%lx(?)", (unsigned long)a);
}
static LONG WINAPI veh(EXCEPTION_POINTERS *ep)
{
    DWORD code = ep->ExceptionRecord->ExceptionCode;
    if (code != EXCEPTION_ACCESS_VIOLATION && code != EXCEPTION_ILLEGAL_INSTRUCTION && code != EXCEPTION_INT_DIVIDE_BY_ZERO && code != 0x0EEDFADE) return EXCEPTION_CONTINUE_SEARCH;
    static LONG cnt = 0; if (InterlockedIncrement(&cnt) > 60) return EXCEPTION_CONTINUE_SEARCH;
    if (code == 0x0EEDFADE && ep->ExceptionRecord->NumberParameters >= 2) {
        DWORD obj = (DWORD)ep->ExceptionRecord->ExceptionInformation[1];
        const char *msg = NULL; MEMORY_BASIC_INFORMATION mq;
        if (obj && VirtualQuery((void *)obj, &mq, sizeof mq) && mq.State == MEM_COMMIT) msg = *(const char **)(obj + 4);
        lg("DELPHI-EXCEPTION %s (raise bei %08lx)", msg ? msg : "?", (unsigned long)ep->ExceptionRecord->ExceptionInformation[0]);
    }
    char m[300];
    modname((DWORD_PTR)ep->ExceptionRecord->ExceptionAddress, m, sizeof m);
    lg("EXCEPTION %lx in Thread %lu bei %s (Zugriff %lx)", (unsigned long)code, GetCurrentThreadId(), m,
       (unsigned long)ep->ExceptionRecord->ExceptionInformation[1]);
    {   CONTEXT *c = ep->ContextRecord;
        lg("  eax=%08lx ebx=%08lx ecx=%08lx edx=%08lx esi=%08lx edi=%08lx eip=%08lx", c->Eax, c->Ebx, c->Ecx, c->Edx, c->Esi, c->Edi, c->Eip);
        if (code == EXCEPTION_ACCESS_VIOLATION && !IsBadReadPtr((void *)c->Ebx, 0x30)) {
            DWORD *b = (DWORD *)c->Ebx;
            lg("  [ebx]: %08lx %08lx %08lx %08lx %08lx %08lx %08lx %08lx %08lx %08lx %08lx %08lx", b[0], b[1], b[2], b[3], b[4], b[5], b[6], b[7], b[8], b[9], b[10], b[11]);
        }
    }
    DWORD *sp = (DWORD *)ep->ContextRecord->Esp; int found = 0;
    for (int i = 0; i < 400 && found < 20; i++) {
        MEMORY_BASIC_INFORMATION mi;
        if (!VirtualQuery(&sp[i], &mi, sizeof mi) || mi.State != MEM_COMMIT) break;
        DWORD v = sp[i];
        if (VirtualQuery((void *)v, &mi, sizeof mi) && mi.State == MEM_COMMIT && (mi.Protect & (PAGE_EXECUTE | PAGE_EXECUTE_READ | PAGE_EXECUTE_READWRITE))) {
            modname(v, m, sizeof m); lg("  stack[%d] %s", i, m); found++;
        }
    }
    return EXCEPTION_CONTINUE_SEARCH;
}

/* ----------------------------------------------------------------------
 *  Wine: Vergroesserung ueber die DPI-Einstellung (nur START.exe, vor MENU/Ldh)
 *  Wine skaliert Fenster nicht-DPI-bewusster Programme selbst - samt GDI-Kindfenstern,
 *  was cnc-ddraw hier nicht kann. ddraw.ini [ddraw]:
 *    windowed=false  -> Vollbild (randlos, schwarzer Rand, siehe cnc-ddraw LDH-CHANGES)
 *    ldh_scale=auto  -> so gross wie moeglich, sonst Prozent (100, 150, 200 ...)
 * ---------------------------------------------------------------------- */
static void set_wine_dpi(void)
{
    char ini[MAX_PATH], v[32];
    snprintf(ini, sizeof ini, "%s\\ddraw.ini", basedir);
    GetPrivateProfileStringA("ddraw", "windowed", "true", v, sizeof v, ini);
    int fs = !_stricmp(v, "false");
    GetPrivateProfileStringA("ddraw", "ldh_scale", "auto", v, sizeof v, ini);
    int pct = atoi(v);

    HKEY k;
    if (RegCreateKeyExA(HKEY_CURRENT_USER, "Control Panel\\Desktop", 0, NULL, 0, KEY_READ | KEY_WRITE, NULL, &k, NULL)) return;
    DWORD cur = 96, sz = sizeof cur, type;
    if (RegQueryValueExA(k, "LogPixels", NULL, &type, (BYTE *)&cur, &sz) || type != REG_DWORD || cur < 96 || cur > 960) cur = 96;

    /* Bildschirm in Wine-Pixeln (EnumDisplaySettings ist nicht virtualisiert, der Arbeitsbereich schon) */
    DEVMODEA dm; memset(&dm, 0, sizeof dm); dm.dmSize = sizeof dm;
    RECT wa;
    if (!EnumDisplaySettingsA(NULL, ENUM_CURRENT_SETTINGS, &dm) || !SystemParametersInfoA(SPI_GETWORKAREA, 0, &wa, 0)) { RegCloseKey(k); return; }
    double W = dm.dmPelsWidth, H = dm.dmPelsHeight;
    double ww = (wa.right - wa.left) * cur / 96.0, wh = (wa.bottom - wa.top) * cur / 96.0;

    double fit = fs ? (W / 800 < H / 600 ? W / 800 : H / 600)
                    : (ww / 804 < wh / 630 ? ww / 804 : wh / 630);   /* Fenster: Rahmen + Titelleiste */
    if (!fs) fit = (int)(fit * 20) / 20.0;
    double sc = pct >= 50 ? pct / 100.0 : fit;
    if (sc > fit) sc = fit;
    if (sc < 1) sc = 1;
    DWORD dpi = (DWORD)(96 * sc + 0.5);
    lg("Wine-Skalierung: Bildschirm %.0fx%.0f, Arbeitsbereich %.0fx%.0f, %s, ldh_scale=%s -> %lu dpi (%.2fx, vorher %lu)",
       W, H, ww, wh, fs ? "Vollbild" : "Fenster", pct ? v : "auto", dpi, sc, cur);
    if (dpi != cur) RegSetValueExA(k, "LogPixels", 0, REG_DWORD, (const BYTE *)&dpi, sizeof dpi);
    RegCloseKey(k);
}

/* ====================================================================== */
BOOL WINAPI DllMain(HINSTANCE h, DWORD reason, LPVOID r)
{
    (void)r;
    if (reason == DLL_PROCESS_ATTACH) {
        InitializeCriticalSection(&cs); self_mod = h;
        /* deutsches Spiel: Datum in den Spielstandnamen immer deutsch, auch auf englischen Systemen (Delphi fragt
           das Gebietsschema des Hauptthreads beim Programmstart ab, also nach diesem Aufruf) */
        SetThreadLocale(MAKELCID(MAKELANGID(LANG_GERMAN, SUBLANG_GERMAN), SORT_DEFAULT));
        GetModuleFileNameA(h, basedir, MAX_PATH);
        char *s = strrchr(basedir, '\\'); if (s) *s = 0;
        char p[MAX_PATH];

        snprintf(p, sizeof p, "%s\\debug.on", basedir);
        if (file_exists(p)) {
            snprintf(p, sizeof p, "%s\\ldhmm_%lu.log", basedir, GetCurrentProcessId());
            logf = fopen(p, "w");
        }
        is_wine = GetProcAddress(GetModuleHandleA("ntdll.dll"), "wine_get_version") != NULL;
        char exe[MAX_PATH]; GetModuleFileNameA(NULL, exe, MAX_PATH);
        const char *b = strrchr(exe, '\\'); b = b ? b + 1 : exe;
        is_server = !_stricmp(b, "Server.exe");
        lg("ldhmm 2.0 in %s, Ordner %s, Wine %s", b, basedir, is_wine ? "ja" : "nein");
        if (is_wine && !_stricmp(b, "START.exe")) set_wine_dpi();
        if (strlen(basedir) > MAX_PATH - 40) lg("WARNUNG: Spielordner-Pfad zu lang (%u Zeichen), Musik/CD-Daten evtl. nicht erreichbar", (unsigned)strlen(basedir));
        if (logf) AddVectoredExceptionHandler(1, veh);

        cbt_hook = SetWindowsHookExA(WH_CBT, cbt_proc, h, GetCurrentThreadId());
        cwp_hook = SetWindowsHookExA(WH_CALLWNDPROC, cwp_proc, h, GetCurrentThreadId());
        if (is_server) return TRUE;

        /* portabel */
        snprintf(cddir, sizeof cddir, "%s\\CD", basedir);
        if (!dir_exists(cddir)) cddir[0] = 0;
        else mount_cd();
        lg("CD-Ordner: %s", cddir[0] ? cddir : "(keiner, echtes Laufwerk laut LOH.INI)");
        iat_patch("kernel32.dll", "GetWindowsDirectoryA", my_getwindir, (void **)&o_getwindir);
        iat_patch("kernel32.dll", "GetPrivateProfileStringA", my_getprof, (void **)&o_getprof);
        iat_patch("kernel32.dll", "GetDriveTypeA", my_drivetype, (void **)&o_drivetype);
        iat_patch("kernel32.dll", "GlobalMemoryStatus", my_memstat, (void **)&o_memstat);

        snprintf(p, sizeof p, "%s\\nothrottle.on", basedir);
        main_tid = GetCurrentThreadId(); is_ldh = !_stricmp(b, "Ldh.exe");
        if (!file_exists(p)) iat_patch("user32.dll", "PeekMessageA", my_peek, (void **)&o_peek);
        lg("PeekMessage-Bremse %s", o_peek ? "aktiv" : "aus");

        if (logf) iat_patch("user32.dll", "GetCursorPos", my_getcursor, (void **)&o_getcursor);
        if (logf) iat_patch("kernel32.dll", "WinExec", my_winexec, (void **)&o_winexec);
        CreateThread(NULL, 0, hook_watch, NULL, 0, NULL);
        cmd_ev = CreateEvent(NULL, FALSE, FALSE, NULL); ack_ev = CreateEvent(NULL, FALSE, FALSE, NULL);
        load_toc();
        if (ntrk) CreateThread(NULL, 0, engine, NULL, 0, NULL);
    }
    /* DLL_PROCESS_DETACH: nichts schliessen - andere Threads koennen noch protokollieren;
       das Log wird nach jeder Zeile geleert, alles andere raeumt das Prozessende auf. */
    return TRUE;
}

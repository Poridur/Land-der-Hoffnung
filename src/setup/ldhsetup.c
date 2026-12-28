/*
 * ldhsetup - installiert "Land der Hoffnung" (Innonics, 1999) von der Original-CD
 * und spielt die Kompatibilitaets-Patches ein. Laeuft unter Windows, unter Wine
 * und (fuer Tests) nativ unter macOS/Linux.
 *
 * Quelle: CD-Laufwerk/Ordner, ISO-Abbild oder BIN/CUE (nur BIN/CUE enthaelt die Musik).
 *
 *   ldhsetup [Optionen] [QUELLE] [ZIELORDNER]
 *     --files DIR    Ordner mit ldhmm.dll, ddraw.dll, ddraw.ini, LOH.INI
 *                    (Standard: "files" neben dem Programm)
 *     --audio DIR    Musik-Tracks als WAV/AIFF (z. B. vom Mac gerippte Audio-CD)
 *     --videos ART   Videos (nur Windows): umwandeln (Standard bei --yes), indeo (Codec von der CD
 *                    installieren) oder keine
 *     --indeo        wie --videos indeo
 *     --no-indeo     wie --videos keine (Starter fuer Linux/Mac wandeln selbst um)
 *     --yes          keine Rueckfragen
 *
 * Lizenz: MIT (siehe LICENSE)
 */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <stdarg.h>
#include <ctype.h>
#include <sys/stat.h>
#include "inflate.h"

#ifdef _WIN32
#include <windows.h>
#include <commdlg.h>
#include <shlobj.h>
#include <direct.h>
#define MKDIR(p) _mkdir(p)
#define strcasecmp _stricmp
#define strncasecmp _strnicmp
#else
#include <dirent.h>
#include <strings.h>
#include <unistd.h>
#define MKDIR(p) mkdir(p, 0755)
#endif

#define PATHMAX 1024
static int interactive, assume_yes;

/* ------------------------------------------------------------------
 *  Ausgabe. Im Konsolenfenster (Doppelklick) mit Farben und Fortschrittsbalken,
 *  sonst (Starter für Mac/Linux, Tests, Protokolle) schlichte Zeilen.
 * ------------------------------------------------------------------ */
static int fancy;
#define C_TITEL "\033[1;33m"
#define C_STUFE "\033[1;36m"
#define C_FETT  "\033[1m"
#define C_OK    "\033[32m"
#define C_WARN  "\033[33m"
#define C_FEHL  "\033[1;31m"
#define C_GRAU  "\033[90m"
#define C_AUS   "\033[0m"
static const char *col(const char *c) { return fancy ? c : ""; }

static void step(int n, int of, const char *txt)
{
    if (fancy) printf("\n  %s%d/%d%s  %s%s%s\n", C_STUFE, n, of, C_AUS, C_FETT, txt, C_AUS);
    else printf("%d/%d %s\n", n, of, txt);
}

static void done_line(const char *fmt, ...)      /* Ergebnis eines Schritts */
{
    va_list ap; va_start(ap, fmt);
    printf(fancy ? "     " C_OK "✓" C_AUS " " : "  ");
    vprintf(fmt, ap); printf("\n");
    va_end(ap);
}

static void bar(long done, long total, const char *what)   /* Fortschritt in einer Zeile */
{
    if (total <= 0) return;
    if (!fancy) { printf("\r  %s %ld/%ld ...", what, done, total); fflush(stdout); return; }
    enum { W = 32 };
    int fill = (int)(done * W / total), pct = (int)(done * 100 / total);
    printf("\r     ");
    printf(C_OK); for (int i = 0; i < fill; i++) printf("█");
    printf(C_GRAU); for (int i = fill; i < W; i++) printf("░");
    printf(C_AUS " %3d %%  %s%s %ld/%ld%s ", pct, C_GRAU, what, done, total, C_AUS);
    fflush(stdout);
}
static void bar_end(void) { printf(fancy ? "\r\033[K" : "\n"); }

static void die(const char *fmt, ...)
{
    va_list ap; va_start(ap, fmt);
    fflush(stdout);
    fprintf(stderr, "\n%sFEHLER:%s ", col(C_FEHL), col(C_AUS)); vfprintf(stderr, fmt, ap); fprintf(stderr, "\n");
    va_end(ap);
    if (interactive) { fprintf(stderr, "\nEnter drücken zum Beenden ..."); getchar(); }
    exit(1);
}
static void *xmalloc(size_t n) { void *p = malloc(n ? n : 1); if (!p) die("kein Speicher (%lu Bytes)", (unsigned long)n); return p; }

static void slashes(char *p) { for (; *p; p++) if (*p == '\\') *p = '/'; }
static int ends_with(const char *s, const char *e)
{
    size_t a = strlen(s), b = strlen(e);
    return a >= b && !strcasecmp(s + a - b, e);
}
#ifdef _WIN32
typedef struct _stati64 stat_t;     /* 64 Bit: BIN-Abbilder koennen ueber 2 GB gross sein */
#define STAT(p, st) _stati64(p, st)
#else
typedef struct stat stat_t;
#define STAT(p, st) stat(p, st)
#endif
static int is_dir(const char *p) { stat_t st; return !STAT(p, &st) && (st.st_mode & S_IFDIR); }
static int is_file(const char *p) { stat_t st; return !STAT(p, &st) && !(st.st_mode & S_IFDIR); }

static void mkdirs(const char *path)
{
    char tmp[PATHMAX]; snprintf(tmp, sizeof tmp, "%s", path); slashes(tmp);
    for (char *p = tmp + 1; *p; p++)
        if (*p == '/') { *p = 0; if (!(p == tmp + 2 && tmp[1] == ':')) MKDIR(tmp); *p = '/'; }
    MKDIR(tmp);
}
static void mkparent(const char *file)
{
    char tmp[PATHMAX]; snprintf(tmp, sizeof tmp, "%s", file); slashes(tmp);
    char *s = strrchr(tmp, '/'); if (s) { *s = 0; mkdirs(tmp); }
}

/* Ausgabedatei schliessen; auch Fehler frueherer fwrite-Aufrufe melden */
static void close_out(FILE *o, const char *name)
{
    int bad = ferror(o);
    if (fclose(o) || bad) die("Schreibfehler bei %s (Platte voll?)", name);
}

/* Verzeichnis auflisten: cb(name, isdir, ctx) */
typedef void (*list_cb)(const char *name, int isdir, void *ctx);
static void list_host_dir(const char *dir, list_cb cb, void *ctx)
{
#ifdef _WIN32
    char pat[PATHMAX]; size_t dl = strlen(dir);
    snprintf(pat, sizeof pat, (dl && dir[dl - 1] == '/') ? "%s*" : "%s/*", dir);
    WIN32_FIND_DATAA fd; HANDLE h = FindFirstFileA(pat, &fd);
    if (h == INVALID_HANDLE_VALUE) return;
    do {
        if (!strcmp(fd.cFileName, ".") || !strcmp(fd.cFileName, "..")) continue;
        cb(fd.cFileName, !!(fd.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY), ctx);
    } while (FindNextFileA(h, &fd));
    FindClose(h);
#else
    DIR *d = opendir(dir); struct dirent *e;
    if (!d) return;
    while ((e = readdir(d))) {
        if (!strcmp(e->d_name, ".") || !strcmp(e->d_name, "..")) continue;
        char p[PATHMAX]; snprintf(p, sizeof p, "%s/%s", dir, e->d_name);
        cb(e->d_name, is_dir(p), ctx);
    }
    closedir(d);
#endif
}

/* ------------------------------------------------------------------
 *  Quelle: Ordner oder Abbild (ISO 9660 in 2048- oder 2352-Byte-Sektoren)
 * ------------------------------------------------------------------ */
typedef struct {
    int image;                 /* 0 = Ordner, 1 = Abbild */
    char root[PATHMAX];        /* Ordner */
    FILE *img; long sec, off;  /* Abbild: Sektorgroesse, Datenoffset im Sektor */
    unsigned long root_lba, root_size;
} source_t;
static source_t src;

static void img_read(unsigned long lba, unsigned char *buf, unsigned long nsec)
{
    for (unsigned long i = 0; i < nsec; i++) {
        unsigned long long pos = (unsigned long long)(lba + i) * src.sec + src.off;
#ifdef _WIN32
        _fseeki64(src.img, (long long)pos, SEEK_SET);
#else
        fseeko(src.img, (off_t)pos, SEEK_SET);
#endif
        size_t got = fread(buf + i * 2048, 1, 2048, src.img);
        if (!got) die("Lesefehler im CD-Abbild (Sektor %lu) - Abbild unvollständig?", lba + i);
        if (got < 2048) memset(buf + i * 2048 + got, 0, 2048 - got);
    }
}

typedef struct { char name[256]; unsigned long lba, size; int isdir; } isoent;

/* Eintraege eines ISO-Verzeichnisses lesen; liefert Anzahl */
static int iso_dir(unsigned long lba, unsigned long size, isoent **out)
{
    if (size > 4UL << 20) die("CD-Abbild beschädigt (Verzeichnis mit %lu Bytes)", size);
    unsigned long ns = (size + 2047) / 2048;
    unsigned char *d = xmalloc(ns * 2048);
    img_read(lba, d, ns);
    int n = 0, cap = 64; isoent *e = xmalloc(cap * sizeof *e);
    for (unsigned long i = 0; i < size;) {
        unsigned l = d[i];
        if (!l) { i = (i / 2048 + 1) * 2048; continue; }
        if (l < 34 || i + l > ns * 2048) break;                 /* defekter Eintrag */
        unsigned nl = d[i + 32];
        if (33 + nl > l) break;
        if (!(nl == 1 && (d[i + 33] == 0 || d[i + 33] == 1))) {
            if (n == cap) { cap *= 2; isoent *ne = xmalloc(cap * sizeof *e); memcpy(ne, e, n * sizeof *e); free(e); e = ne; }
            memcpy(e[n].name, d + i + 33, nl); e[n].name[nl] = 0;
            char *sc = strchr(e[n].name, ';'); if (sc) *sc = 0;
            size_t k = strlen(e[n].name); if (k && e[n].name[k - 1] == '.') e[n].name[k - 1] = 0;
            e[n].lba = d[i + 2] | d[i + 3] << 8 | d[i + 4] << 16 | (unsigned long)d[i + 5] << 24;
            e[n].size = d[i + 10] | d[i + 11] << 8 | d[i + 12] << 16 | (unsigned long)d[i + 13] << 24;
            e[n].isdir = d[i + 25] & 2;
            if (!strpbrk(e[n].name, "/\\:")) n++;                 /* kein Name, der aus dem Zielordner fuehrt */
        }
        i += l;
    }
    free(d);
    *out = e;
    return n;
}

/* Pfad (mit /) in der Quelle finden, Gross/Kleinschreibung egal.
   Ordner: liefert echten Pfad in hostpath. Abbild: lba/size. */
typedef struct { const char *want; char found[256]; int isdir; } findctx;
static void find_cb(const char *name, int isdir, void *c)
{
    findctx *f = c;
    if (!f->found[0] && !strcasecmp(name, f->want)) { snprintf(f->found, sizeof f->found, "%s", name); f->isdir = isdir; }
}
static int src_find(const char *rel, char *hostpath, unsigned long *lba, unsigned long *size, int *isdir)
{
    char tmp[PATHMAX]; snprintf(tmp, sizeof tmp, "%s", rel); slashes(tmp);
    if (!src.image) {
        char cur[PATHMAX]; snprintf(cur, sizeof cur, "%s", src.root);
        int d = 1;
        for (char *c = strtok(tmp, "/"); c; c = strtok(NULL, "/")) {
            findctx f = {c, "", 0};
            list_host_dir(cur, find_cb, &f);
            if (!f.found[0]) return 0;
            size_t l = strlen(cur);
            snprintf(cur + l, sizeof cur - l, (l && cur[l - 1] == '/') ? "%s" : "/%s", f.found);
            d = f.isdir;
        }
        if (hostpath) strcpy(hostpath, cur);
        if (isdir) *isdir = d;
        if (size) { stat_t st; *size = STAT(cur, &st) ? 0 : (unsigned long)st.st_size; }
        return 1;
    }
    unsigned long l = src.root_lba, s = src.root_size; int d = 1;
    for (char *c = strtok(tmp, "/"); c; c = strtok(NULL, "/")) {
        if (!d) return 0;
        isoent *e; int n = iso_dir(l, s, &e), hit = -1;
        for (int i = 0; i < n; i++) if (!strcasecmp(e[i].name, c)) { hit = i; break; }
        if (hit < 0) { free(e); return 0; }
        l = e[hit].lba; s = e[hit].size; d = e[hit].isdir;
        free(e);
    }
    if (lba) *lba = l;
    if (size) *size = s;
    if (isdir) *isdir = d;
    return 1;
}

/* Datei komplett lesen */
static unsigned char *src_read(const char *rel, unsigned long *len)
{
    char hp[PATHMAX]; unsigned long lba, size; int d;
    if (!src_find(rel, hp, &lba, &size, &d) || d) return NULL;
    unsigned char *buf;
    if (!src.image) {
        FILE *f = fopen(hp, "rb"); if (!f) return NULL;
        buf = xmalloc(size);
        if (fread(buf, 1, size, f) != size) { fclose(f); free(buf); return NULL; }
        fclose(f);
    } else {
        if (size > 512UL << 20) die("CD-Abbild beschädigt (%s mit %lu Bytes)", rel, size);
        unsigned long ns = (size + 2047) / 2048;
        buf = xmalloc(ns * 2048);
        img_read(lba, buf, ns);
    }
    *len = size;
    return buf;
}

/* Datei streamend kopieren */
static int src_copy(const char *rel, const char *dest)
{
    char hp[PATHMAX]; unsigned long lba, size; int d;
    if (!src_find(rel, hp, &lba, &size, &d) || d) return 0;
    mkparent(dest);
    FILE *o = fopen(dest, "wb"); if (!o) die("kann %s nicht schreiben", dest);
    unsigned char *buf = xmalloc(64 * 2048);
    if (!src.image) {
        FILE *f = fopen(hp, "rb"); if (!f) die("kann %s nicht lesen", hp);
        size_t n; unsigned long sum = 0;
        while ((n = fread(buf, 1, 64 * 2048, f)) > 0) { fwrite(buf, 1, n, o); sum += (unsigned long)n; }
        if (ferror(f) || sum != size) die("Lesefehler bei %s (CD verschmutzt?)", hp);
        fclose(f);
    } else {
        unsigned long left = size;
        while (left) {
            unsigned long chunk = left > 64 * 2048 ? 64 * 2048 : left;
            img_read(lba, buf, (chunk + 2047) / 2048);
            fwrite(buf, 1, chunk, o);
            lba += (chunk + 2047) / 2048; left -= chunk;
        }
    }
    free(buf);
    close_out(o, dest);
    return 1;
}

/* Ordner rekursiv kopieren */
typedef struct { char rel[PATHMAX]; char dest[PATHMAX]; int files; } copyctx;
static void copy_tree(const char *rel, const char *dest, int *count);
static void copy_cb(const char *name, int isdir, void *c)
{
    copyctx *x = c; char r[PATHMAX], d[PATHMAX];
    snprintf(r, sizeof r, "%s/%s", x->rel, name);
    snprintf(d, sizeof d, "%s/%s", x->dest, name);
    if (name[0] == '.') return;
    if (isdir) copy_tree(r, d, &x->files);
    else if (src_copy(r, d)) x->files++;
    else die("kann %s nicht von der CD lesen", r);
}
static void copy_tree(const char *rel, const char *dest, int *count)
{
    copyctx x; snprintf(x.rel, sizeof x.rel, "%s", rel); snprintf(x.dest, sizeof x.dest, "%s", dest); x.files = 0;
    mkdirs(dest);
    if (!src.image) {
        char hp[PATHMAX]; int d;
        if (!src_find(rel, hp, NULL, NULL, &d) || !d) return;
        list_host_dir(hp, copy_cb, &x);
    } else {
        unsigned long lba, size; int d;
        if (!src_find(rel, NULL, &lba, &size, &d) || !d) return;
        isoent *e; int n = iso_dir(lba, size, &e);
        for (int i = 0; i < n; i++) copy_cb(e[i].name, e[i].isdir, &x);
        free(e);
    }
    *count += x.files;
}

/* ------------------------------------------------------------------
 *  CUE-Datei: Datenspur + Audiospuren
 * ------------------------------------------------------------------ */
typedef struct { int num, audio; char file[PATHMAX]; long sec, off; unsigned long i1, pregap, fstart, hdr; } cuetrack;   /* hdr: Bytes vor den Daten (WAV-Kopf) */
static cuetrack ct[100];
static int nct;

static unsigned long msf(const char *s) { int m = 0, sec = 0, f = 0; sscanf(s, "%d:%d:%d", &m, &sec, &f); return m * 4500UL + sec * 75UL + f; }

static unsigned long long fsize(const char *p) { stat_t st; return STAT(p, &st) ? 0 : (unsigned long long)st.st_size; }
static unsigned long le32(const unsigned char *p) { return p[0] | p[1] << 8 | p[2] << 16 | (unsigned long)p[3] << 24; }

/* Beginn der Audiodaten in einer WAV-Datei (CUE mit einer WAV je Spur); 0 = kein passendes WAV */
static unsigned long wav_data_offset(const char *path)
{
    FILE *f = fopen(path, "rb"); if (!f) return 0;
    unsigned char h[24]; unsigned long pos = 12, res = 0; int ok = 0;
    if (fread(h, 1, 12, f) == 12 && !memcmp(h, "RIFF", 4) && !memcmp(h + 8, "WAVE", 4))
        while (pos < 1000000 && !fseek(f, (long)pos, SEEK_SET) && fread(h, 1, 8, f) == 8) {
            unsigned long cl = le32(h + 4);
            if (!memcmp(h, "data", 4)) { if (ok) res = pos + 8; break; }
            if (!memcmp(h, "fmt ", 4) && cl >= 16 && fread(h + 8, 1, 16, f) == 16)
                ok = (h[8] | h[9] << 8) == 1 && h[10] == 2 && le32(h + 12) == 44100 && h[22] == 16;
            if (cl > 1000000) break;
            pos += 8 + cl + (cl & 1);
        }
    fclose(f);
    return res;
}

/* Dateiname aus der CUE; fehlt die Datei (umbenannt, andere Zeichenkodierung), dann NAME.bin neben NAME.cue */
static void cue_file(const char *cue, const char *dir, const char *name, char *out, size_t n)
{
    if (name[0] == '/' || (name[0] && name[1] == ':')) snprintf(out, n, "%s", name);
    else snprintf(out, n, "%s%s", dir, name);
    if (is_file(out)) return;
    static const char *ext[] = {"bin", "BIN", "img", "IMG"};
    for (int i = 0; i < 4; i++) {
        char alt[PATHMAX]; snprintf(alt, sizeof alt, "%s", cue);
        size_t l = strlen(alt); if (l < 4) return;
        memcpy(alt + l - 3, ext[i], 3);
        if (is_file(alt)) { printf("Hinweis: \"%s\" aus der CUE-Datei fehlt, nehme %s\n", name, alt); snprintf(out, n, "%s", alt); return; }
    }
}

static void parse_cue(const char *cue)
{
    FILE *f = fopen(cue, "r"); if (!f) die("kann %s nicht lesen", cue);
    char dir[PATHMAX]; snprintf(dir, sizeof dir, "%s", cue); slashes(dir);
    char *s = strrchr(dir, '/'); if (s) s[1] = 0; else dir[0] = 0;
    char line[1024], curfile[PATHMAX] = ""; unsigned long curhdr = 0; int first = 1;
    nct = 0;
    while (fgets(line, sizeof line, f)) {
        char *p = line;
        if (first && !strncmp(p, "\xef\xbb\xbf", 3)) p += 3;      /* UTF-8-Kennung */
        first = 0;
        while (isspace((unsigned char)*p)) p++;
        if (!strncasecmp(p, "FILE", 4)) {
            char *q1 = strchr(p, '"'), *q2 = q1 ? strchr(q1 + 1, '"') : NULL;
            char *type = "";
            if (q1 && q2) { *q2 = 0; q1++; type = q2 + 1; }
            else { q1 = p + 4; while (isspace((unsigned char)*q1)) q1++; char *e = q1; while (*e && !isspace((unsigned char)*e)) e++; if (*e) { *e = 0; type = e + 1; } }
            while (isspace((unsigned char)*type)) type++;
            cue_file(cue, dir, q1, curfile, sizeof curfile);
            curhdr = 0;
            if (!strncasecmp(type, "WAVE", 4)) {
                curhdr = wav_data_offset(curfile);
                if (!curhdr) die("%s: nur WAV mit 44,1 kHz/16 Bit/Stereo wird unterstützt", curfile);
            } else if (strncasecmp(type, "BINARY", 6)) die("%s: CUE-Dateityp \"%.8s\" wird nicht unterstützt (nur BINARY und WAVE)", curfile, type);
        } else if (!strncasecmp(p, "TRACK", 5) && nct < 99) {
            cuetrack *t = &ct[nct++]; memset(t, 0, sizeof *t);
            char type[64] = ""; sscanf(p + 5, "%d %63s", &t->num, type);
            if (t->num < 1 || t->num > 99) die("%s: ungültige Spurnummer %d", cue, t->num);
            snprintf(t->file, sizeof t->file, "%s", curfile); t->hdr = curhdr;
            t->audio = !strcasecmp(type, "AUDIO");
            t->sec = 2352; t->off = 0;
            if (!strncasecmp(type, "MODE1/2048", 10)) { t->sec = 2048; t->off = 0; }
            else if (!strncasecmp(type, "MODE1/2352", 10)) t->off = 16;
            else if (!strncasecmp(type, "MODE2/2352", 10)) t->off = 24;
        } else if (!strncasecmp(p, "PREGAP", 6) && nct) {
            ct[nct - 1].pregap = msf(p + 7);
        } else if (!strncasecmp(p, "INDEX", 5) && nct) {
            int idx; char t[32]; if (sscanf(p + 5, "%d %31s", &idx, t) == 2 && idx == 1) ct[nct - 1].i1 = msf(t);
        }
    }
    fclose(f);
    if (!nct) die("%s enthält keine Spuren", cue);
}

/* Laenge der Datei einer Spur in Frames (Datenspur kann 2048er-Sektoren haben) */
static unsigned long file_frames(const cuetrack *t)
{
    unsigned long long s = fsize(t->file);
    return (unsigned long)((s > t->hdr ? s - t->hdr : 0) / (unsigned long)t->sec);
}

static void wav_header(FILE *o, unsigned long bytes)
{
    unsigned char h[44] = "RIFF\0\0\0\0WAVEfmt \x10\0\0\0\x01\0\x02\0\x44\xac\0\0\x10\xb1\x02\0\x04\0\x10\0data";
    unsigned long r = 36 + bytes;
    h[4] = r; h[5] = r >> 8; h[6] = r >> 16; h[7] = r >> 24;
    h[40] = bytes; h[41] = bytes >> 8; h[42] = bytes >> 16; h[43] = bytes >> 24;
    fwrite(h, 1, 44, o);
}

/* Audiospuren aus BIN als WAV + cdtoc.txt (Layout wie auf der echten CD) */
static int extract_cue_audio(const char *musicdir)
{
    /* absolute Positionen: Dateien hintereinander, +150 Frames Vorlauf, PREGAPs nicht in der Datei */
    unsigned long base = 0, gap = 0; const char *last = NULL;
    unsigned long abs_[100], flen[100];
    for (int i = 0; i < nct; i++) {
        if (!last || strcmp(last, ct[i].file)) {
            if (last) base += file_frames(&ct[i - 1]);
            last = ct[i].file;
        }
        ct[i].fstart = base;
        gap += ct[i].pregap;
        abs_[i] = base + ct[i].i1 + 150 + gap;
    }
    for (int i = 0; i < nct; i++) {
        unsigned long end = (i + 1 < nct && !strcmp(ct[i + 1].file, ct[i].file)) ? ct[i + 1].i1 : file_frames(&ct[i]);
        flen[i] = end > ct[i].i1 ? end - ct[i].i1 : 0;
    }
    mkdirs(musicdir);
    char tp[PATHMAX]; snprintf(tp, sizeof tp, "%s/cdtoc.txt", musicdir);
    FILE *toc = fopen(tp, "w"); if (!toc) die("kann %s nicht schreiben", tp);
    int n = 0;
    unsigned char *buf = xmalloc(75 * 2352);
    for (int i = 0; i < nct; i++) {
        unsigned long len = i + 1 < nct ? abs_[i + 1] - abs_[i] : flen[i];
        if ((i + 1 < nct && abs_[i + 1] <= abs_[i]) || len > 100 * 4500UL) die("CUE-Datei: Position von Spur %d ist falsch", ct[i].num);
        fprintf(toc, "%d %d %lu %lu\n", ct[i].num, ct[i].audio, abs_[i], len);
        if (!ct[i].audio) continue;
        if (fancy) bar(i, nct, "Spur");
        char wp[PATHMAX]; snprintf(wp, sizeof wp, "%s/Track%02d.wav", musicdir, ct[i].num);
        FILE *in = fopen(ct[i].file, "rb"); if (!in) die("kann %s nicht lesen", ct[i].file);
        FILE *o = fopen(wp, "wb"); if (!o) die("kann %s nicht schreiben", wp);
        wav_header(o, len * 2352);
#ifdef _WIN32
        _fseeki64(in, (long long)ct[i].i1 * 2352 + ct[i].hdr, SEEK_SET);
#else
        fseeko(in, (off_t)ct[i].i1 * 2352 + ct[i].hdr, SEEK_SET);
#endif
        unsigned long left = flen[i] < len ? flen[i] : len, pad = len - left;
        while (left) {
            unsigned long c = left > 75 ? 75 : left;
            size_t got = fread(buf, 1, c * 2352, in);
            if (got < c * 2352) memset(buf + got, 0, c * 2352 - got);
            fwrite(buf, 1, c * 2352, o); left -= c;
        }
        memset(buf, 0, 2352);
        while (pad--) fwrite(buf, 1, 2352, o);
        fclose(in);
        close_out(o, wp);
        n++;
    }
    free(buf);
    close_out(toc, tp);
    if (fancy) bar_end();
    return n;
}

/* ------------------------------------------------------------------
 *  Musik aus einzelnen WAV/AIFF-Dateien (z. B. Audio-CD im Mac-Finder)
 *  Layout der Original-CD (aus dem archive.org-Abbild ermittelt)
 * ------------------------------------------------------------------ */
static const unsigned long orig_toc[16][2] = {
    {150, 131538}, {131688, 18697}, {150385, 6057}, {156442, 9246}, {165688, 8370}, {174058, 8589},
    {182647, 14941}, {197588, 4312}, {201900, 12001}, {213901, 14426}, {228327, 15759}, {244086, 17600},
    {261686, 6580}, {268266, 9590}, {277856, 13167}, {291023, 14925}};

typedef struct { char path[64][PATHMAX]; int n; const char *dir; } audioctx;
static void audio_cb(const char *name, int isdir, void *c)
{
    audioctx *a = c;
    if (isdir || a->n >= 64 || name[0] == '.') return;
    if (ends_with(name, ".wav") || ends_with(name, ".aif") || ends_with(name, ".aiff") || ends_with(name, ".cdda"))
        snprintf(a->path[a->n++], PATHMAX, "%s/%s", a->dir, name);
}
static int leading_num(const char *path)
{
    const char *b = path;
    for (const char *c = path; *c; c++) if (*c == '/' || *c == '\\') b = c + 1;   /* nur Dateiname */
    while (*b && !isdigit((unsigned char)*b)) b++;
    return atoi(b);
}
static int cmp_tracks(const void *a, const void *b) { return leading_num(a) - leading_num(b); }

/* liefert PCM-Daten (16 Bit, Stereo, Little Endian) */
static unsigned char *read_pcm(const char *path, unsigned long *len)
{
    FILE *f = fopen(path, "rb"); if (!f) return NULL;
    unsigned long sz = (unsigned long)fsize(path);
    unsigned char *d = xmalloc(sz);
    if (fread(d, 1, sz, f) != sz) { fclose(f); free(d); return NULL; }
    fclose(f);
    unsigned char *res = NULL;
    if (sz > 12 && !memcmp(d, "RIFF", 4) && !memcmp(d + 8, "WAVE", 4)) {
        for (unsigned long p = 12; p + 8 <= sz;) {
            unsigned long cl = d[p + 4] | d[p + 5] << 8 | d[p + 6] << 16 | (unsigned long)d[p + 7] << 24;
            if (!memcmp(d + p, "fmt ", 4) && cl >= 16 && p + 24 <= sz) {
                unsigned tag = d[p + 8] | d[p + 9] << 8, ch = d[p + 10] | d[p + 11] << 8, bits = d[p + 22] | d[p + 23] << 8;
                unsigned long rate = d[p + 12] | d[p + 13] << 8 | d[p + 14] << 16 | (unsigned long)d[p + 15] << 24;
                if (tag != 1 || ch != 2 || bits != 16 || rate != 44100) { printf("  %s: nicht 44,1 kHz/16 Bit/Stereo\n", path); break; }
            }
            if (!memcmp(d + p, "data", 4)) { if (cl > sz - p - 8) cl = sz - p - 8; res = xmalloc(cl); memcpy(res, d + p + 8, cl); *len = cl; break; }
            p += 8 + cl + (cl & 1);
        }
    } else if (sz > 12 && !memcmp(d, "FORM", 4) && (!memcmp(d + 8, "AIFF", 4) || !memcmp(d + 8, "AIFC", 4))) {
        for (unsigned long p = 12; p + 8 <= sz;) {
            unsigned long cl = (unsigned long)d[p + 4] << 24 | d[p + 5] << 16 | d[p + 6] << 8 | d[p + 7];
            /* COMM: Kanaele, Bits, Rate (44100 = 80-Bit-Float 40 0E AC 44 ...) */
            if (!memcmp(d + p, "COMM", 4) && cl >= 18 && p + 26 <= sz &&
                ((d[p + 8] << 8 | d[p + 9]) != 2 || (d[p + 14] << 8 | d[p + 15]) != 16 || memcmp(d + p + 16, "\x40\x0e\xac\x44", 4))) {
                printf("  %s: nicht 44,1 kHz/16 Bit/Stereo\n", path); break;
            }
            if (!memcmp(d + p, "SSND", 4)) {
                if (cl < 8 || p + 16 > sz) break;
                unsigned long off = (unsigned long)d[p + 8] << 24 | d[p + 9] << 16 | d[p + 10] << 8 | d[p + 11];
                if (off > cl - 8 || p + 16 + off > sz) break;
                unsigned long n = cl - 8 - off; if (n > sz - p - 16 - off) n = sz - p - 16 - off;
                res = xmalloc(n);
                for (unsigned long i = 0; i + 1 < n; i += 2) { res[i] = d[p + 16 + off + i + 1]; res[i + 1] = d[p + 16 + off + i]; }
                *len = n & ~1UL; break;
            }
            p += 8 + cl + (cl & 1);
        }
    }
    free(d);
    return res;
}

static int import_audio_dir(const char *dir, const char *musicdir)
{
    audioctx *a = xmalloc(sizeof *a); a->n = 0; a->dir = dir;
    list_host_dir(dir, audio_cb, a);
    if (!a->n) { free(a); return 0; }
    qsort(a->path, a->n, PATHMAX, cmp_tracks);
    int first = a->n >= 16 ? 1 : 0;            /* 16 Dateien: Datenspur ist mitgezaehlt */
    mkdirs(musicdir);
    char tp[PATHMAX]; snprintf(tp, sizeof tp, "%s/cdtoc.txt", musicdir);
    FILE *toc = fopen(tp, "w"); if (!toc) die("kann %s nicht schreiben", tp);
    for (int t = 0; t < 16; t++) fprintf(toc, "%d %d %lu %lu\n", t + 1, t > 0, orig_toc[t][0], orig_toc[t][1]);
    close_out(toc, tp);
    int done = 0;
    for (int t = 2; t <= 16; t++) {
        int idx = first + t - 2; if (idx >= a->n) break;
        unsigned long len; unsigned char *pcm = read_pcm(a->path[idx], &len);
        if (!pcm) { printf("  übersprungen (kein PCM): %s\n", a->path[idx]); continue; }
        unsigned long want = orig_toc[t - 1][1] * 2352;
        char wp[PATHMAX]; snprintf(wp, sizeof wp, "%s/Track%02d.wav", musicdir, t);
        FILE *o = fopen(wp, "wb"); if (!o) die("kann %s nicht schreiben", wp);
        wav_header(o, want);
        fwrite(pcm, 1, len < want ? len : want, o);
        for (unsigned long z = len; z < want; z++) fputc(0, o);
        close_out(o, wp); free(pcm); done++;
    }
    free(a);
    return done;
}

/* ------------------------------------------------------------------
 *  TG-Byte-Setup-Archiv (INSTALL/DISK1/SETUP.EXE, DISKn/SETUP.n)
 * ------------------------------------------------------------------ */
static unsigned long be32(const unsigned char *p) { return (unsigned long)p[0] << 24 | p[1] << 16 | p[2] << 8 | p[3]; }

static unsigned char *find_mem(const unsigned char *h, unsigned long hl, const char *n, unsigned long nl)
{
    for (unsigned long i = 0; i + nl <= hl; i++) if (!memcmp(h + i, n, nl)) return (unsigned char *)h + i;
    return NULL;
}

/* Zielpfad fuer einen Archiveintrag, NULL = nicht installieren */
static const char *map_entry(const char *name, char *out, size_t n)
{
    static const char pre[] = "D:\\!Loh.cd\\";
    if (strncasecmp(name, pre, sizeof pre - 1)) return NULL;
    const char *r = name + sizeof pre - 1;
    if (!strncasecmp(r, "CDRUN\\", 6)) r += 6;
    else if (!strncasecmp(r, "Protector\\", 10)) r += 10;
    else return NULL;
    snprintf(out, n, "%s", r); slashes(out);
    if (strstr(out, "..") || out[0] == '/') return NULL;
    return out;
}

/* Archivnamen sind cp1252 (z. B. "staatsform\xe4ndern.bmp"): passend zum System oeffnen */
static FILE *open_archive_out(const char *target, const char *rel_cp1252)
{
#ifdef _WIN32
    wchar_t w[PATHMAX];
    int n = MultiByteToWideChar(CP_ACP, 0, target, -1, w, PATHMAX);
    if (n <= 0) return NULL;
    w[n - 1] = L'/';
    if (MultiByteToWideChar(1252, 0, rel_cp1252, -1, w + n, PATHMAX - n) <= 0) return NULL;
    for (wchar_t *p = w + 1; *p; p++) if (*p == L'/' || *p == L'\\') { wchar_t c = *p; *p = 0; _wmkdir(w); *p = c; }
    return _wfopen(w, L"wb");
#else
    char u[PATHMAX]; size_t k = 0;
    for (const unsigned char *p = (const unsigned char *)rel_cp1252; *p && k + 4 < sizeof u; p++) {
        if (*p < 0x80) u[k++] = (char)*p;
        else if (*p >= 0xa0) { u[k++] = (char)(0xc0 | (*p >> 6)); u[k++] = (char)(0x80 | (*p & 0x3f)); }
        else u[k++] = '_';
    }
    u[k] = 0;
    char dest[PATHMAX]; snprintf(dest, sizeof dest, "%s/%s", target, u);
    mkparent(dest);
    return fopen(dest, "wb");
#endif
}

static int extract_setup(const char *target)
{
    unsigned char *part = NULL; size_t partlen = 0, partcap = 0;
    char cur_name[PATHMAX] = ""; unsigned long cur_size = 0, cur_crc = 0; int have = 0, files = 0;
    for (int disk = 1; disk <= 29; disk++) {
        char rel[64];
        if (disk == 1) snprintf(rel, sizeof rel, "INSTALL/DISK1/SETUP.EXE");
        else snprintf(rel, sizeof rel, "INSTALL/DISK%d/SETUP.%d", disk, disk);
        unsigned long len; unsigned char *d = src_read(rel, &len);
        if (!d) die("%s fehlt auf der CD", rel);
        unsigned char *h = find_mem(d, len, "TGCF\0\x24", 6);
        if (!h) die("%s: Archivkopf fehlt", rel);
        unsigned long p = (unsigned long)(h - d);
        if (len < 64 || p + 32 > len) die("%s: Datei zu kurz (beschädigt?)", rel);
        unsigned long skip = be32(d + p + 24), end = len - 10;
        if (skip > len) die("%s: Archivkopf beschädigt", rel);
        p += 28 + skip + 4;
        if (p > end) die("%s: Archivkopf beschädigt", rel);
        if (memcmp(d + end, "TGCF", 4)) die("%s: Archivende fehlt (Datei beschädigt?)", rel);
        bar(disk - 1, 29, "Teil");
        while (p < end) {
            if (p + 36 > len || memcmp(d + p, "TGCF", 4) || d[p + 4] != 3) die("%s: Archiv beschädigt bei %lu", rel, p);
            unsigned flags = d[p + 12] | d[p + 13] << 8;
            unsigned long cs = be32(d + p + 20), os = be32(d + p + 24), crc = be32(d + p + 28);
            unsigned long q = p + 36;
            const unsigned char *z = memchr(d + q, 0, len - q);
            if (!z) die("%s: Archiv beschädigt bei %lu", rel, p);
            q = (unsigned long)(z - d) + 1;
            const char *n2 = (const char *)d + q;
            z = memchr(d + q, 0, len - q);
            if (!z) die("%s: Archiv beschädigt bei %lu", rel, p);
            q = (unsigned long)(z - d) + 1 + 5;
            if (q > len || cs > len - q) die("%s: Eintrag über Dateiende", rel);
            if (!have) { snprintf(cur_name, sizeof cur_name, "%s", n2); cur_size = os; cur_crc = crc; partlen = 0; have = 1; }
            if (partlen + cs > partcap) {
                partcap = (partlen + cs) * 2;
                unsigned char *np = xmalloc(partcap); if (partlen) memcpy(np, part, partlen); free(part); part = np;
            }
            memcpy(part + partlen, d + q, cs); partlen += cs;
            cur_crc = crc;                                /* gilt fuer die ganze Datei: Wert des letzten Teils */
            p = q + cs;
            if (!((flags & 2) && p >= end)) {            /* Datei vollstaendig */
                char relout[PATHMAX];
                if (map_entry(cur_name, relout, sizeof relout)) {
                    unsigned char *raw = part; size_t rawlen = 0;
                    if (cur_size) {
                        raw = xmalloc(cur_size);
                        int e = zlib_inflate(raw, cur_size, &rawlen, part, partlen);
                        if (e == -20 && partlen == cur_size) { free(raw); raw = part; rawlen = partlen; }   /* unkomprimiert */
                        else if (e) die("Entpacken von %s fehlgeschlagen (%d)", cur_name, e);
                    }
                    if (rawlen != cur_size) die("Größe von %s falsch", cur_name);
                    if (cur_size && crc32_buf(0, raw, rawlen) != cur_crc)
                        die("Prüfsumme von %s falsch (CD/Abbild beschädigt?)", cur_name);
                    FILE *o = open_archive_out(target, relout);
                    if (!o) die("kann %s/%s nicht schreiben", target, relout);
                    fwrite(raw, 1, rawlen, o);
                    close_out(o, relout);
                    if (raw != part) free(raw);
                    files++;
                }
                have = 0;
            }
        }
        free(d);
    }
    free(part);
    bar(29, 29, "Teil"); bar_end();
    done_line("%d Dateien entpackt und geprüft", files);
    return files;
}

/* ------------------------------------------------------------------
 *  EXE-Patches
 * ------------------------------------------------------------------ */
typedef struct { const char *file; unsigned long size, crc_orig, crc_new; struct { unsigned long off; const char *old, *neu; } p[4]; } patch_t;
static const patch_t patches[] = {
    /* Import winmm.dll -> ldhmm.dll */
    {"START.exe", 325120, 0xa98abe04, 0x61d49996, {{0x43946, "win", "ldh"}, {0, NULL, NULL}}},
    /* MENU/Ldh: Delphi-4-Fehler in TThread (ThreadProc setzt Finished vor DoTerminate -> der Timer-Thread
       wird freigegeben, waehrend sein letztes Synchronize noch aussteht -> Absturz beim Menuestart).
       Reihenfolge wie ab Delphi 5: erst DoTerminate, dann Finished := True. */
#define THREAD_ALT "\xc6\x47\x0f\x01\x8b\xc7\x8b\x10\xff\x12"
#define THREAD_NEU "\x8b\xc7\x8b\x10\xff\x12\xc6\x47\x0f\x01"
    /* MENU: EXIT sofort - nicht auf das Ende des Abschieds-Sounds warten (2,8 s), Musik schneller ausblenden
       (20 Schritte zu 8 statt 20 ms) */
    {"MENU.exe", 499712, 0xe031f9de, 0x276b5881, {{0x5f26c, "win", "ldh"}, {0xfa52, THREAD_ALT, THREAD_NEU},
                                                  {0x51bf7, "\xe8\xf0\xbc\xff\xff", "\x90\x90\x90\x90\x90"}, {0x52fb5, "\x14", "\x08"}}},
    {"Server.exe", 254976, 0xfc21e58b, 0xc6969cfc, {{0x35e10, "win", "ldh"}, {0, NULL, NULL}}},
    /* + FormActivate: SetBounds(0,0,Screen.Width,Screen.Height) entfernt (call [ebx+4c] -> add esp,8) */
    {"Ldh.exe", 2548736, 0x76404432, 0x3460b2b8, {{0xe1d54, "win", "ldh"}, {0xb95ee, "\xff\x53\x4c", "\x83\xc4\x08"}, {0x10d9e, THREAD_ALT, THREAD_NEU}}},
};

static void apply_patches(const char *target)
{
    for (size_t i = 0; i < sizeof patches / sizeof *patches; i++) {
        const patch_t *pt = &patches[i];
        char path[PATHMAX]; snprintf(path, sizeof path, "%s/%s", target, pt->file);
        FILE *f = fopen(path, "rb"); if (!f) die("%s fehlt", path);
        unsigned char *d = xmalloc(pt->size + 1);
        size_t n = fread(d, 1, pt->size + 1, f); fclose(f);
        unsigned long crc = crc32_buf(0, d, n);
        if (n == pt->size && crc == pt->crc_new) { if (!fancy) printf("  %-10s schon gepatcht\n", pt->file); free(d); continue; }
        if (n != pt->size || crc != pt->crc_orig) die("%s ist nicht die bekannte Originalversion (CRC %08lx)", pt->file, crc);
        for (int k = 0; k < 4 && pt->p[k].old; k++) {
            size_t l = strlen(pt->p[k].old);
            if (memcmp(d + pt->p[k].off, pt->p[k].old, l)) die("%s: unerwarteter Inhalt", pt->file);
            memcpy(d + pt->p[k].off, pt->p[k].neu, l);
        }
        if (crc32_buf(0, d, n) != pt->crc_new) die("%s: Ergebnis-Prüfsumme falsch", pt->file);
        char orig[PATHMAX], tmp[PATHMAX];
        snprintf(orig, sizeof orig, "%s.orig", path); snprintf(tmp, sizeof tmp, "%s.neu", path);
        f = fopen(tmp, "wb"); if (!f) die("kann %s nicht schreiben", tmp);
        if (fwrite(d, 1, n, f) != n || fclose(f)) { remove(tmp); die("Schreibfehler bei %s (Platte voll?)", tmp); }
        free(d);
        remove(orig);
        if (rename(path, orig)) { remove(tmp); die("kann %s nicht umbenennen", path); }
        if (rename(tmp, path)) { rename(orig, path); die("kann %s nicht ersetzen", path); }
        if (!fancy) printf("  %-10s gepatcht\n", pt->file);
    }
}

static int copy_host(const char *from, const char *to)
{
    FILE *i = fopen(from, "rb"); if (!i) return 0;
    mkparent(to);
    FILE *o = fopen(to, "wb"); if (!o) { fclose(i); die("kann %s nicht schreiben", to); }
    char buf[65536]; size_t n;
    while ((n = fread(buf, 1, sizeof buf, i)) > 0) fwrite(buf, 1, n, o);
    fclose(i);
    close_out(o, to);
    return 1;
}

/* ------------------------------------------------------------------ */
static void open_source(const char *path)
{
    memset(&src, 0, sizeof src);
    if (is_dir(path)) {
        snprintf(src.root, sizeof src.root, "%s", path); slashes(src.root);
        size_t l = strlen(src.root); if (l > 1 && src.root[l - 1] == '/' && src.root[l - 2] != ':') src.root[l - 1] = 0;
        return;
    }
    const char *img = path;
    static char cue[PATHMAX];
    nct = 0;
    if (ends_with(path, ".bin") && strlen(path) < sizeof cue) {      /* .bin gewaehlt, .cue liegt daneben: damit gibt es Musik */
        static const char *ext[] = {"cue", "CUE"};
        for (int i = 0; i < 2 && path != cue; i++) {
            strcpy(cue, path); memcpy(cue + strlen(cue) - 3, ext[i], 3);
            if (is_file(cue)) { printf("CUE-Datei gefunden: %s\n", cue); path = cue; }
        }
    }
    if (ends_with(path, ".cue")) {
        parse_cue(path);
        if (ct[0].audio) die("erste Spur der CUE-Datei ist keine Datenspur");
        img = ct[0].file;
        src.sec = ct[0].sec; src.off = ct[0].off;
    }
    src.img = fopen(img, "rb");
    if (!src.img) die("kann %s nicht öffnen", img);
    src.image = 1;
    if (!nct) {       /* ISO oder BIN ohne CUE: Sektorformat erkennen */
        unsigned char s[2352];
        static const unsigned char sync[12] = {0, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0};
        src.sec = 2048; src.off = 0;
        if (ends_with(path, ".bin")) printf("Hinweis: Ohne CUE-Datei kann die Musik nicht übernommen werden.\n");
        fseek(src.img, 16L * 2352, SEEK_SET);
        if (fread(s, 1, 2352, src.img) == 2352 && !memcmp(s, sync, 12)) { src.sec = 2352; src.off = s[15] == 2 ? 24 : 16; }
    }
    if (fsize(img) < 17ULL * (unsigned long)src.sec) die("%s ist kein CD-Abbild (zu klein)", img);
    unsigned char pvd[2048];
    img_read(16, pvd, 1);
    if (pvd[0] != 1 || memcmp(pvd + 1, "CD001", 5)) die("%s ist kein CD-Abbild (ISO 9660)", img);
    src.root_lba = pvd[156 + 2] | pvd[156 + 3] << 8 | pvd[156 + 4] << 16 | (unsigned long)pvd[156 + 5] << 24;
    src.root_size = pvd[156 + 10] | pvd[156 + 11] << 8 | pvd[156 + 12] << 16 | (unsigned long)pvd[156 + 13] << 24;
}

static int looks_like_ldh(void) { int d; return src_find("INSTALL/DISK1/SETUP.EXE", NULL, NULL, NULL, &d) && !d; }

static void exe_dir(const char *argv0, char *out, size_t n)
{
#ifdef _WIN32
    GetModuleFileNameA(NULL, out, (DWORD)n);
    (void)argv0;
#else
    snprintf(out, n, "%s", argv0);
#endif
    slashes(out);
    char *s = strrchr(out, '/'); if (s) *s = 0; else snprintf(out, n, ".");
}

/* Zeile "key=wert" in einer kleinen INI-Datei lesen (get) oder ersetzen (set) */
static void ini_value(const char *path, const char *key, char get[32], const char *set)
{
    FILE *f = fopen(path, "rb"); if (!f) return;
    unsigned long n = (unsigned long)fsize(path); size_t kl = strlen(key);
    char *d = xmalloc(n + 1); n = (unsigned long)fread(d, 1, n, f); d[n] = 0; fclose(f);
    for (char *l = d; l; l = strchr(l, '\n') ? strchr(l, '\n') + 1 : NULL) {
        if (strncmp(l, key, kl) || l[kl] != '=') continue;
        char *v = l + kl + 1; size_t vl = strcspn(v, " \t\r\n");
        if (get && vl < 32) { memcpy(get, v, vl); get[vl] = 0; }
        if (set) {
            FILE *o = fopen(path, "wb"); if (!o) die("kann %s nicht schreiben", path);
            fwrite(d, 1, (size_t)(v - d), o); fputs(set, o); fputs(v + vl, o);
            close_out(o, path);
        }
        break;
    }
    free(d);
}

#ifdef _WIN32
/* Das Spiel (1999) kennt nur Zeichen der Systemcodepage: Zielordner darauf pruefen */
static void check_target_name(const char *target)
{
    wchar_t w[PATHMAX], full[PATHMAX]; char acp[8] = "1252", a[PATHMAX]; BOOL bad = FALSE;
    if (!MultiByteToWideChar(CP_ACP, 0, target, -1, w, PATHMAX)) return;
    DWORD l = GetFullPathNameW(w, PATHMAX, full, NULL); if (!l || l >= PATHMAX) return;
    GetLocaleInfoA(LOCALE_SYSTEM_DEFAULT, LOCALE_IDEFAULTANSICODEPAGE, acp, sizeof acp);
    UINT cp = (UINT)atoi(acp);
    if (cp && cp != CP_UTF8 && (!WideCharToMultiByte(cp, WC_NO_BEST_FIT_CHARS, full, -1, a, sizeof a, NULL, &bad) || bad))
        die("Der Zielordner %s enthält Zeichen, mit denen das Spiel nicht umgehen kann.\nBitte einen Ordner mit einfachem Namen wählen, z. B. C:\\Spiele\\LDH.", target);
    if (l > 200) die("Der Pfad des Zielordners ist zu lang (%lu Zeichen, höchstens 200).", (unsigned long)l);
}
#endif

/* Eingabezeile lesen. Windows-Konsole: als Unicode, damit Pfade mit Umlauten stimmen */
static int read_line(char *buf, int n)
{
#ifdef _WIN32
    HANDLE h = GetStdHandle(STD_INPUT_HANDLE); DWORD m, got = 0; wchar_t w[PATHMAX];
    if (GetConsoleMode(h, &m)) {
        if (!ReadConsoleW(h, w, PATHMAX - 1, &got, NULL) || !got) return 0;
        w[got] = 0;
        return WideCharToMultiByte(CP_ACP, 0, w, -1, buf, n, NULL, NULL) > 0;
    }
#endif
    int r = fgets(buf, n, stdin) != NULL;
    if (fancy) printf("\n");
    return r;
}

static void trim_input(char *s)
{
    size_t l = strlen(s);
    while (l && (s[l - 1] == '\n' || s[l - 1] == '\r' || s[l - 1] == ' ')) s[--l] = 0;
    if (l >= 2 && (s[0] == '"' || s[0] == '\'') && s[l - 1] == s[0]) { memmove(s, s + 1, l - 2); s[l - 2] = 0; }
}

#ifdef _WIN32
/* ======================================================================
 *  Videos (Windows): Indeo 5 -> MS Video 1. Den Indeo-Codec hat Windows nicht mehr, MS Video 1 kann jedes
 *  Windows abspielen. Umwandler: minimales ffmpeg (files/ffmpeg-ldh.exe, LGPL). Der Encoder nutzt nur einen
 *  Kern -> lange Videos in so viele Stuecke teilen, wie der PC Kerne hat, und danach ohne neue Kodierung
 *  zusammensetzen. Das Original wird erst ersetzt, wenn die Bildzahl stimmt.
 * ====================================================================== */
static unsigned long avi_video_frames(const char *path)    /* Videobilder laut Index (idx1, Strom 00) */
{
    FILE *f = fopen(path, "rb"); if (!f) return 0;
    unsigned char h[12], e[16]; unsigned long n = 0;
    if (fread(h, 1, 12, f) != 12 || memcmp(h, "RIFF", 4) || memcmp(h + 8, "AVI ", 4)) { fclose(f); return 0; }
    long long pos = 12, end = 8 + (long long)le32(h + 4);
    while (pos + 8 <= end) {
        if (_fseeki64(f, pos, SEEK_SET) || fread(h, 1, 8, f) != 8) break;
        unsigned long sz = le32(h + 4);
        if (!memcmp(h, "idx1", 4)) {
            for (unsigned long i = 0; i + 16 <= sz && fread(e, 1, 16, f) == 16; i += 16)
                if (e[0] == '0' && e[1] == '0' && (e[2] == 'd') && (e[3] == 'c' || e[3] == 'b')) n++;
            break;
        }
        pos += 8 + sz + (sz & 1);
    }
    fclose(f);
    return n;
}

typedef struct { char cmd[3 * PATHMAX + 300]; } job_t;

static int run_jobs(job_t *jobs, int n, int par, int *done, int total)   /* 0 = alle erfolgreich */
{
    HANDLE run[64]; int next = 0, active = 0, failed = 0;
    if (par > 64) par = 64;
    while (next < n || active) {
        while (next < n && active < par) {
            STARTUPINFOA si; PROCESS_INFORMATION pi; memset(&si, 0, sizeof si); si.cb = sizeof si;
            if (!CreateProcessA(NULL, jobs[next].cmd, NULL, NULL, FALSE, CREATE_NO_WINDOW | BELOW_NORMAL_PRIORITY_CLASS, NULL, NULL, &si, &pi)) {
                DWORD err = GetLastError();
                if (err == ERROR_BAD_EXE_FORMAT || err == ERROR_EXE_MACHINE_TYPE_MISMATCH)
                    printf("\n  Die Umwandlung braucht ein 64-Bit-Windows.\n");
                else printf("\n  Umwandler nicht startbar (Fehler %lu).\n", (unsigned long)err);
                failed = 1; next = n; break;
            }
            CloseHandle(pi.hThread); run[active++] = pi.hProcess; next++;
        }
        if (!active) break;
        DWORD w = WaitForMultipleObjects((DWORD)active, run, FALSE, INFINITE);
        int i = (int)(w - WAIT_OBJECT_0); if (i < 0 || i >= active) { failed = 1; break; }
        DWORD rc = 1; GetExitCodeProcess(run[i], &rc); CloseHandle(run[i]);
        if (rc) failed = 1;
        run[i] = run[--active];
        (*done)++; if (total) bar(*done, total, "Teile");
    }
    return failed;
}

static void win_path(char *p) { for (; *p; p++) if (*p == '/') *p = '\\'; }

typedef struct { char path[16][PATHMAX]; int n; const char *dir; } vidlist;
static void vid_cb(const char *name, int isdir, void *c)
{
    vidlist *v = c;
    if (!isdir && v->n < 16 && (ends_with(name, ".avi") || ends_with(name, ".AVI")) && !strstr(name, ".neu"))
        snprintf(v->path[v->n++], PATHMAX, "%s/%s", v->dir, name);
}

static int convert_videos(const char *target, const char *files)
{
    char conv[PATHMAX]; snprintf(conv, sizeof conv, "%s/ffmpeg-ldh.exe", files); win_path(conv);
    if (!is_file(conv)) { printf("  Umwandler fehlt (%s).\n", conv); return 0; }
    vidlist v; v.n = 0;
    char d1[PATHMAX], d2[PATHMAX];
    snprintf(d1, sizeof d1, "%s/VIDEO", target); v.dir = d1; list_host_dir(d1, vid_cb, &v);
    snprintf(d2, sizeof d2, "%s/CD/DATA/VIDEO", target); v.dir = d2; list_host_dir(d2, vid_cb, &v);
    if (!v.n) { printf("  Keine Videos gefunden.\n"); return 0; }

    SYSTEM_INFO si; GetSystemInfo(&si);
    int cpus = (int)si.dwNumberOfProcessors; if (cpus < 1) cpus = 1; if (cpus > 16) cpus = 16;
    char tmp[PATHMAX]; snprintf(tmp, sizeof tmp, "%s/.videos-neu", target); mkdirs(tmp);

    static job_t jobs[16 * 17]; int nj = 0, nparts[16]; unsigned long frames[16];
    char in[16][PATHMAX], out[16][PATHMAX];
    for (int k = 0; k < v.n; k++) {
        snprintf(in[k], PATHMAX, "%s", v.path[k]); win_path(in[k]);
        snprintf(out[k], PATHMAX, "%s/v%d.avi", tmp, k); win_path(out[k]);
        frames[k] = avi_video_frames(in[k]);
        if (!frames[k]) { printf("  %s: kein lesbares Video, bleibt unverändert.\n", in[k]); nparts[k] = 0; continue; }
        int parts = (int)(frames[k] / 250); if (parts > cpus) parts = cpus; if (parts < 1) parts = 1;
        nparts[k] = parts;
        if (parts == 1) {
            snprintf(jobs[nj++].cmd, sizeof jobs[0].cmd, "\"%s\" -nostdin -y -v error -i \"%s\" -c:v msvideo1 -c:a copy \"%s\"", conv, in[k], out[k]);
            continue;
        }
        unsigned long per = (frames[k] + parts - 1) / parts;
        for (int i = 0; i < parts; i++) {
            unsigned long a = i * per, b = a + per; if (b > frames[k]) b = frames[k];
            char part[PATHMAX]; snprintf(part, sizeof part, "%s/v%d_%02d.avi", tmp, k, i); win_path(part);
            snprintf(jobs[nj++].cmd, sizeof jobs[0].cmd,
                "\"%s\" -nostdin -y -v error -i \"%s\" -an -vf \"trim=start_frame=%lu:end_frame=%lu,setpts=PTS-STARTPTS\" -fps_mode passthrough -c:v msvideo1 \"%s\"",
                conv, in[k], a, b, part);
        }
    }
    if (fancy) printf("\n     %s%d Videos, %d Prozessorkerne arbeiten gleichzeitig%s\n", C_GRAU, v.n, cpus, C_AUS);
    else printf("  %d Videos, %d Teile, bis zu %d gleichzeitig (je nach PC etwa 1 bis 10 Minuten) ...\n", v.n, nj, cpus);
    bar(0, nj, "Teile");
    int done = 0, failed = run_jobs(jobs, nj, cpus, &done, nj);
    bar_end();

    /* Stuecke zusammensetzen (Ton vom Original), pruefen, Original ersetzen */
    int ok = 0;
    for (int k = 0; k < v.n && !failed; k++) {
        if (!nparts[k]) continue;
        if (nparts[k] > 1) {
            char list[PATHMAX]; snprintf(list, sizeof list, "%s/v%d.txt", tmp, k);
            FILE *l = fopen(list, "w"); if (!l) { failed = 1; break; }
            for (int i = 0; i < nparts[k]; i++) fprintf(l, "file 'v%d_%02d.avi'\n", k, i);
            fclose(l); win_path(list);
            job_t j; int d = 0;
            snprintf(j.cmd, sizeof j.cmd, "\"%s\" -nostdin -y -v error -f concat -safe 0 -i \"%s\" -i \"%s\" -map 0:v:0 -map 1:a? -c copy \"%s\"",
                     conv, list, in[k], out[k]);
            if (run_jobs(&j, 1, 1, &d, 0)) { failed = 1; break; }
        }
        unsigned long got = avi_video_frames(out[k]);
        if (got != frames[k]) { printf("  %s: %lu statt %lu Bilder - Original bleibt.\n", in[k], got, frames[k]); failed = 1; break; }
        if (!MoveFileExA(out[k], in[k], MOVEFILE_REPLACE_EXISTING)) { printf("  %s nicht ersetzbar.\n", in[k]); failed = 1; break; }
        ok++;
    }
    /* Zwischendateien entfernen */
    for (int k = 0; k < v.n; k++) {
        char f[PATHMAX];
        snprintf(f, sizeof f, "%s/v%d.avi", tmp, k); remove(f);
        snprintf(f, sizeof f, "%s/v%d.txt", tmp, k); remove(f);
        for (int i = 0; i < 16; i++) { snprintf(f, sizeof f, "%s/v%d_%02d.avi", tmp, k, i); remove(f); }
    }
    RemoveDirectoryA(tmp);
    if (failed) printf("  Umwandlung nicht vollständig (%d von %d Videos umgewandelt). Setup kann später erneut\n"
                       "  gestartet werden; das Spiel läuft auch so.\n", ok, v.n);
    else done_line("%d Videos umgewandelt", ok);
    return !failed;
}

/* ======================================================================
 *  Konsolenfenster, Dateiauswahl, Verknüpfung, Spielstart (nur bei Doppelklick)
 * ====================================================================== */
static void console_setup(void)
{
    SetConsoleTitleW(L"Land der Hoffnung \u2013 Installation");
    HANDLE h = GetStdHandle(STD_OUTPUT_HANDLE), e = GetStdHandle(STD_ERROR_HANDLE); DWORD m;
    if (GetConsoleMode(h, &m) && SetConsoleMode(h, m | 0x0004 /* ENABLE_VIRTUAL_TERMINAL_PROCESSING */)) {
        if (GetConsoleMode(e, &m)) SetConsoleMode(e, m | 0x0004);
        fancy = 1;
    }
}

static int pick_image(char *out, size_t n)        /* Windows-Dialog "Öffnen" für .cue/.iso */
{
    OPENFILENAMEA o; memset(&o, 0, sizeof o); out[0] = 0;
    o.lStructSize = sizeof o; o.hwndOwner = GetConsoleWindow();
    o.lpstrFilter = "CD-Abbild (*.cue, *.iso)\0*.cue;*.iso;*.bin\0Alle Dateien\0*.*\0";
    o.lpstrFile = out; o.nMaxFile = (DWORD)n;
    o.lpstrTitle = "Land der Hoffnung: CD-Abbild auswählen";
    o.Flags = OFN_EXPLORER | OFN_FILEMUSTEXIST | OFN_PATHMUSTEXIST | OFN_HIDEREADONLY | OFN_NOCHANGEDIR;
    return GetOpenFileNameA(&o) && out[0];
}

static int game_paths(const char *target, wchar_t *dir, wchar_t *exe)   /* je PATHMAX Zeichen */
{
    wchar_t w[PATHMAX];
    if (!MultiByteToWideChar(CP_ACP, 0, target, -1, w, PATHMAX)) return 0;
    DWORD l = GetFullPathNameW(w, PATHMAX, dir, NULL); if (!l || l >= PATHMAX - 16) return 0;
    for (wchar_t *q = dir; *q; q++) if (*q == L'/') *q = L'\\';
    while (l > 3 && dir[l - 1] == L'\\') dir[--l] = 0;
    _snwprintf(exe, PATHMAX, L"%ls\\START.exe", dir); exe[PATHMAX - 1] = 0;
    return 1;
}

static int make_shortcut(const char *target)      /* "Land der Hoffnung" auf dem Desktop */
{
    wchar_t dir[PATHMAX], exe[PATHMAX], desk[MAX_PATH], lnk[MAX_PATH + 32];
    if (!game_paths(target, dir, exe)) return 0;
    if (FAILED(SHGetFolderPathW(NULL, CSIDL_DESKTOPDIRECTORY, NULL, 0, desk))) return 0;
    _snwprintf(lnk, MAX_PATH + 32, L"%ls\\Land der Hoffnung.lnk", desk); lnk[MAX_PATH + 31] = 0;
    HRESULT ci = CoInitialize(NULL);
    IShellLinkW *sl = NULL; IPersistFile *pf = NULL; int ok = 0;
    if (SUCCEEDED(CoCreateInstance(&CLSID_ShellLink, NULL, CLSCTX_INPROC_SERVER, &IID_IShellLinkW, (void **)&sl))) {
        sl->lpVtbl->SetPath(sl, exe);
        sl->lpVtbl->SetWorkingDirectory(sl, dir);
        sl->lpVtbl->SetDescription(sl, L"Land der Hoffnung (Innonics, 1999)");
        sl->lpVtbl->SetIconLocation(sl, exe, 0);
        if (SUCCEEDED(sl->lpVtbl->QueryInterface(sl, &IID_IPersistFile, (void **)&pf))) {
            ok = SUCCEEDED(pf->lpVtbl->Save(pf, lnk, TRUE));
            pf->lpVtbl->Release(pf);
        }
        sl->lpVtbl->Release(sl);
    }
    if (SUCCEEDED(ci)) CoUninitialize();
    return ok;
}

static int start_game(const char *target)
{
    wchar_t dir[PATHMAX], exe[PATHMAX];
    return game_paths(target, dir, exe) && (INT_PTR)ShellExecuteW(NULL, L"open", exe, NULL, dir, SW_SHOWNORMAL) > 32;
}
#endif

int main(int argc, char **argv)
{
#ifdef _WIN32
    SetConsoleOutputCP(65001);
#endif
    char source[PATHMAX] = "", target[PATHMAX] = "", files[PATHMAX] = "", audio[PATHMAX] = "";
    int videos = -1;     /* 1 umwandeln, 2 Indeo-Codec, 3 keine */
    for (int i = 1; i < argc; i++) {
        if (!strcmp(argv[i], "--files") && i + 1 < argc) snprintf(files, sizeof files, "%s", argv[++i]);
        else if (!strcmp(argv[i], "--audio") && i + 1 < argc) snprintf(audio, sizeof audio, "%s", argv[++i]);
        else if (!strcmp(argv[i], "--videos") && i + 1 < argc) {
            const char *a = argv[++i];
            videos = !strcmp(a, "umwandeln") ? 1 : !strcmp(a, "indeo") ? 2 : !strcmp(a, "keine") ? 3 : 0;
            if (!videos) die("--videos: umwandeln, indeo oder keine");
        }
        else if (!strcmp(argv[i], "--indeo")) videos = 2;
        else if (!strcmp(argv[i], "--no-indeo")) videos = 3;
        else if (!strcmp(argv[i], "--yes")) assume_yes = 1;
        else if (!source[0]) snprintf(source, sizeof source, "%s", argv[i]);
        else if (!target[0]) snprintf(target, sizeof target, "%s", argv[i]);
        else die("unbekanntes Argument %s", argv[i]);
    }
    interactive = argc == 1 || (argc == 2 && source[0]);   /* Doppelklick oder Datei auf Setup gezogen */
#ifdef _WIN32
    if (interactive) console_setup();
#endif

    if (fancy) printf("\n  %sLAND DER HOFFNUNG%s\n  Installation mit Kompatibilitäts-Patch\n"
                      "  %s──────────────────────────────────────%s\n\n", C_TITEL, C_AUS, C_GRAU, C_AUS);
    else printf("Land der Hoffnung - Installation mit Kompatibilitäts-Patch\n"
                "==========================================================\n\n");
    char me[PATHMAX]; exe_dir(argv[0], me, sizeof me);
    if (!files[0]) snprintf(files, sizeof files, "%s/files", me);
    if (!target[0]) snprintf(target, sizeof target, "%s/LDH", me);
    slashes(target); slashes(files);

#ifdef _WIN32
    if (!source[0]) {      /* CD-Laufwerk suchen (ohne "Kein Datenträger"-Dialog bei leeren Laufwerken) */
        UINT oldmode = SetErrorMode(SEM_FAILCRITICALERRORS | SEM_NOOPENFILEERRORBOX);
        for (char dl = 'C'; dl <= 'Z' && !source[0]; dl++) {
            char root[8] = {dl, ':', '\\', 0}, probe[64];
            if (GetDriveTypeA(root) != DRIVE_CDROM) continue;
            snprintf(probe, sizeof probe, "%c:\\INSTALL\\DISK1\\SETUP.EXE", dl);
            if (GetFileAttributesA(probe) != INVALID_FILE_ATTRIBUTES) { snprintf(source, sizeof source, "%c:/", dl); printf("%sCD gefunden in Laufwerk %c:\n", fancy ? "  " : "", dl); }
        }
        SetErrorMode(oldmode);
    }
#endif
#ifdef _WIN32
    if (!source[0] && interactive) {
        printf("  Keine CD im Laufwerk gefunden.\n"
               "  Im nächsten Fenster das CD-Abbild auswählen (.cue mit Musik oder .iso) ...\n");
        fflush(stdout);
        if (pick_image(source, sizeof source)) printf("\n");
        else {
            printf("\n  Kein Abbild gewählt. Alternativ den Pfad zur CD oder zu einem Ordner mit dem\n"
                   "  CD-Inhalt eingeben (Enter = abbrechen):\n  > ");
            fflush(stdout);
            if (!read_line(source, sizeof source)) source[0] = 0;
            trim_input(source);
            if (!source[0]) die("Installation abgebrochen: keine CD und kein Abbild gewählt.");
        }
    }
#endif
    if (!source[0]) {
        printf("Keine CD gefunden.\n\nBitte den Pfad zur CD, zu einem Ordner mit dem CD-Inhalt oder zu einem\n"
               "CD-Abbild (.cue oder .iso) eingeben - oder die Datei in dieses Fenster ziehen:\n> ");
        fflush(stdout);
        if (!read_line(source, sizeof source)) die("keine Eingabe");
        trim_input(source);
        if (!source[0]) die("keine Eingabe");
    }

    open_source(source);
    if (!looks_like_ldh()) die("In \"%s\" wurde die Land-der-Hoffnung-CD nicht erkannt (INSTALL/DISK1/SETUP.EXE fehlt).", source);
    char need[PATHMAX]; snprintf(need, sizeof need, "%s/ldhmm.dll", files);
    if (!is_file(need)) die("Patch-Dateien fehlen: %s", need);

    if (fancy) {
        char ts[PATHMAX];
#ifdef _WIN32
        if (!GetFullPathNameA(target, sizeof ts, ts, NULL)) snprintf(ts, sizeof ts, "%s", target);
        for (char *q = ts; *q; q++) if (*q == '/') *q = '\\';
#else
        snprintf(ts, sizeof ts, "%s", target);
#endif
        printf("  %sQuelle:%s %s\n  %sZiel:%s   %s\n", C_GRAU, C_AUS, source, C_GRAU, C_AUS, ts);
    } else printf("Quelle: %s\nZiel:   %s\n\n", source, target);
#ifdef _WIN32
    check_target_name(target);
#endif
    mkdirs(target);
    /* Marke: solange sie da ist, gilt die Installation als unvollstaendig (Starter installieren dann neu) */
    char mark[PATHMAX]; snprintf(mark, sizeof mark, "%s/.unvollstaendig", target);
    FILE *mf = fopen(mark, "w");
    if (!mf) die("Der Ordner %s ist nicht beschreibbar.\nBitte an einen anderen Ort installieren, z. B. unter Dokumente.", target);
    fclose(mf);
    char vids[PATHMAX]; snprintf(vids, sizeof vids, "%s/.videos-ok", target);
    remove(vids);     /* die Videos kommen gleich wieder im Originalformat von der CD */

    step(1, 5, "Spiel entpacken");
    extract_setup(target);

    step(2, 5, "CD-Daten kopieren (Intro, Menü-Musik, Handbuch)");
    char cd[PATHMAX]; snprintf(cd, sizeof cd, "%s/CD/DATA", target);
    int nf = 0; copy_tree("DATA", cd, &nf);
    char man[PATHMAX]; snprintf(man, sizeof man, "%s/Handbuch.pdf", target);
    if (src_copy("ANLEITUNG/LDH.PDF", man)) nf++;
    done_line("%d Dateien kopiert", nf);

    step(3, 5, "Musik");
    char music[PATHMAX]; snprintf(music, sizeof music, "%s/MUSIC", target);
    int nt = 0;
    if (audio[0]) nt = import_audio_dir(audio, music);
    else if (nct > 1) nt = extract_cue_audio(music);
    if (nt) done_line("%d Musikstücke übernommen", nt);
    else printf("%sKeine Musikspuren in der Quelle (ISO/Ordner enthalten keine CD-Audio-Spuren).\n"
                "%sUnter Windows spielt das Spiel die Musik dann von der eingelegten CD.\n",
                fancy ? "     " : "  ", fancy ? "     " : "  ");

    step(4, 5, "Patches einspielen");
    apply_patches(target);
    char oldini[2][32] = {"", ""};      /* gewaehlte Anzeige bei erneuter Installation behalten */
    static const char *keep[2] = {"windowed", "ldh_scale"};
    char dini[PATHMAX]; snprintf(dini, sizeof dini, "%s/ddraw.ini", target);
    for (int i = 0; i < 2; i++) ini_value(dini, keep[i], oldini[i], NULL);
    const char *pf[] = {"ldhmm.dll", "ddraw.dll", "ddraw.ini"};
    for (int i = 0; i < 3; i++) {
        char a[PATHMAX], b[PATHMAX];
        snprintf(a, sizeof a, "%s/%s", files, pf[i]); snprintf(b, sizeof b, "%s/%s", target, pf[i]);
        if (!copy_host(a, b)) die("%s fehlt", a);
    }
    for (int i = 0; i < 2; i++) if (oldini[i][0]) ini_value(dini, keep[i], NULL, oldini[i]);
    {   /* optional (Windows): Anzeige.exe - Fenster oder Vollbild waehlen */
        char a[PATHMAX], b[PATHMAX];
        snprintf(a, sizeof a, "%s/Anzeige.exe", files); snprintf(b, sizeof b, "%s/Anzeige.exe", target);
        if (is_file(a)) copy_host(a, b);
    }
    char ini[PATHMAX], tini[PATHMAX];
    snprintf(ini, sizeof ini, "%s/LOH.INI", target); snprintf(tini, sizeof tini, "%s/LOH.INI", files);
    if (!is_file(ini)) copy_host(tini, ini);
    if (fancy) done_line("Spiel angepasst (Fenster, Musik, Stabilität)");
    else printf("  ldhmm.dll, ddraw.dll, ddraw.ini, LOH.INI\n");
    remove(mark);

    step(5, 5, "Videos");
#ifdef _WIN32
    if (videos < 0 && !interactive) videos = assume_yes ? 1 : 3;
    if (videos < 0) {
        const char *n = col(C_STUFE), *f = col(C_FETT), *g = col(C_GRAU), *a = col(C_AUS);
        printf("     Intro und Zwischensequenzen liegen im Format Indeo 5 vor, das Windows heute\n"
               "     nicht mehr abspielt.\n\n"
               "     %s1%s  %sUmwandeln (empfohlen)%s\n"
               "        %sin MS Video 1, das jedes Windows abspielt; dauert 1 bis 10 Minuten,%s\n"
               "        %sdas Bild ist etwas gröber als im Original%s\n"
               "     %s2%s  %sAlten Indeo-Codec von der CD installieren%s\n"
               "        %sOriginalbild, braucht Administratorrechte; der Codec von 1999 wurde von%s\n"
               "        %sMicrosoft wegen Sicherheitslücken abgeschaltet, daher nicht empfohlen%s\n"
               "     %s3%s  %sÜberspringen%s\n"
               "        %sdas Spiel läuft, die Videos bleiben schwarz; Setup kann später erneut%s\n"
               "        %sgestartet werden%s\n\n"
               "     Auswahl (1, 2 oder 3; Enter = 1): ",
               n, a, f, a, g, a, g, a, n, a, f, a, g, a, g, a, n, a, f, a, g, a, g, a);
        fflush(stdout);
        char b[16] = ""; if (!read_line(b, sizeof b)) b[0] = 0;
        trim_input(b);
        videos = b[0] == '2' ? 2 : b[0] == '3' ? 3 : 1;
    }
    if (videos == 1) {
        if (convert_videos(target, files)) { FILE *vf = fopen(vids, "w"); if (vf) fclose(vf); }
    } else if (videos == 2) {
        char iv[PATHMAX]; snprintf(iv, sizeof iv, "%s/CD/DATA/INDEO/IV5PLAY.EXE", target);
        win_path(iv);
        if ((INT_PTR)ShellExecuteA(NULL, "runas", iv, NULL, NULL, SW_SHOWNORMAL) > 32) done_line("Indeo-Installation gestartet");
        else printf("  Indeo-Installation nicht gestartet. Später möglich mit\n  %s\n", iv);
    } else done_line("übersprungen (Videos bleiben im Original-Format Indeo 5)");
#else
    (void)videos;
    printf("  Videos bleiben im Original-Format (Indeo 5); Umwandlung macht das Startskript.\n");
#endif

#ifdef _WIN32
    if (interactive) {
        int lnk = make_shortcut(target);
        char ts[PATHMAX];
        if (!GetFullPathNameA(target, sizeof ts, ts, NULL)) snprintf(ts, sizeof ts, "%s", target);
        for (char *q = ts; *q; q++) if (*q == '/') *q = '\\';
        printf("\n  %s✓ Fertig! Land der Hoffnung ist installiert.%s\n\n", col(C_OK), col(C_AUS));
        printf("     Spielordner:  %s\n", ts);
        if (lnk) printf("     Desktop:      Verknüpfung „Land der Hoffnung“\n");
        else printf("     Starten mit:  START.exe im Spielordner\n");
        printf("     Vollbild:     im Spiel Alt+Enter, oder Anzeige.exe im Spielordner\n\n");
        printf("  %sJetzt spielen?%s (J/n): ", col(C_FETT), col(C_AUS));
        fflush(stdout);
        char b[16] = ""; if (!read_line(b, sizeof b)) b[0] = 0;
        trim_input(b);
        if (b[0] != 'n' && b[0] != 'N' && !start_game(target)) {
            printf("  Spiel konnte nicht gestartet werden. Bitte START.exe im Spielordner öffnen.\n"
                   "\nEnter drücken zum Beenden ...");
            getchar();
        }
        return 0;
    }
#endif
    printf("\nFertig! Spiel starten mit START.exe im Ordner\n  %s\n", target);
    if (interactive) { printf("\nEnter drücken zum Beenden ..."); getchar(); }
    return 0;
}

#!/usr/bin/env python3
"""Tests des Installers mit einer künstlichen CD (keine Spieldaten).

    python3 tests/test_setup.py

Baut src/setup mit Adress- und Überlaufprüfung und prüft ISO, BIN/CUE, Ordner, Musikspuren,
beschädigte Abbilder und schwierige Pfade. Die künstliche CD hat keine echten EXE-Dateien,
daher endet jede vollständige Installation erst beim Schritt "Patches" mit "START.exe fehlt".
"""
import os, shutil, struct, subprocess, sys, tempfile, unittest, zlib
from pathlib import Path

ROOT = Path(__file__).resolve().parent.parent
TMP = Path(tempfile.mkdtemp(prefix="ldhsetup-"))
EXE = TMP / "ldhsetup"
PRE = b"D:\\!Loh.cd\\"
FRAME = 2352


def entry(name, data, flags=0, crc=None, size=None):
    """data: bereits gepackt"""
    h = bytearray(36)
    h[0:4] = b"TGCF"; h[4] = 3
    struct.pack_into("<H", h, 12, flags)
    struct.pack_into(">III", h, 20, len(data), size, crc)
    return bytes(h) + b"q\0" + name + b"\0" + b"\0" * 5 + data


def full_entry(name, raw):
    return entry(name, zlib.compress(raw), 0, zlib.crc32(raw), len(raw))


def disk(entries):
    head = bytearray(28); head[0:6] = b"TGCF\0\x24"
    struct.pack_into(">I", head, 24, 3)
    return b"MZ-stub" + bytes(head) + b"abc" + b"\0" * 4 + b"".join(entries) + b"TGCF" + b"\0" * 6


BIG = bytes((i * i >> 3) & 255 for i in range(70000))
FILES = {
    PRE + b"CDRUN\\GRAPH\\staatsform\xe4ndern.bmp": BIG,
    PRE + b"CDRUN\\leer.txt": b"",
    PRE + b"Protector\\Server.txt": b"Server" * 100,
    PRE + b"CDRUN\\..\\..\\boese.txt": b"raus",
    b"D:\\anderes\\weg.txt": b"nicht installieren",
}


def cd_files():
    out = {"DATA/VIDEO/INTRO.AVI": b"video" * 1000, "DATA/SOUND/MENU.WAV": b"RIFF", "ANLEITUNG/LDH.PDF": b"%PDF"}
    d1 = [full_entry(n, r) for n, r in FILES.items()]
    raw = BIG[::-1]; z = zlib.compress(raw); half = len(z) // 2           # Datei über zwei Teile
    name = PRE + b"CDRUN\\geteilt.dat"
    out["INSTALL/DISK1/SETUP.EXE"] = disk(d1 + [entry(name, z[:half], 2, 0, len(raw))])
    for n in range(2, 30):
        e = [entry(name, z[half:], 0, zlib.crc32(raw), len(raw))] if n == 2 else [full_entry(PRE + b"CDRUN\\t%d.txt" % n, b"%d" % n)]
        out[f"INSTALL/DISK{n}/SETUP.{n}"] = disk(e)
    return out


def make_iso(files):
    """kleinstes ISO 9660 ohne Pfadtabelle"""
    tree = {}
    for p, data in files.items():
        d = tree
        *dirs, f = p.split("/")
        for x in dirs: d = d.setdefault(x, {})
        d[f] = data
    sectors = [b"\0" * 2048] * 18

    def rec(name, lba, size, isdir):
        n = name if isinstance(name, bytes) else name.encode()
        l = 33 + len(n); l += l & 1
        r = bytearray(l); r[0] = l
        struct.pack_into("<I", r, 2, lba); struct.pack_into("<I", r, 10, size)
        r[25] = 2 if isdir else 0; r[32] = len(n); r[33:33 + len(n)] = n
        return bytes(r)

    def put(data):
        lba = len(sectors)
        for i in range(0, max(len(data), 1), 2048): sectors.append(data[i:i + 2048].ljust(2048, b"\0"))
        return lba

    def write(d):
        recs = [rec(b"\0", 0, 0, True), rec(b"\1", 0, 0, True)]
        for n, v in sorted(d.items()):
            recs.append(rec(n, *write(v), True) if isinstance(v, dict) else rec(n + ";1", put(v), len(v), False))
        out, cur = b"", b""
        for r in recs:
            if len(cur) + len(r) > 2048: out += cur.ljust(2048, b"\0"); cur = b""
            cur += r
        out += cur.ljust(2048, b"\0")
        return put(out), len(out)

    lba, size = write(tree)
    pvd = bytearray(2048); pvd[0:6] = b"\1CD001"; pvd[156:190] = rec(b"\0", lba, size, True)[:34]
    sectors[16] = bytes(pvd)
    return b"".join(sectors)


def raw_sectors(iso):
    sync = b"\0" + b"\xff" * 10 + b"\0"
    return b"".join(sync + b"\0\0\0\1" + iso[i:i + 2048] + b"\0" * 288 for i in range(0, len(iso), 2048))


def pcm(frames, seed): return bytes((seed + i // 7) & 255 for i in range(FRAME)) * frames


def wav(data, extra=b""):
    fmt = struct.pack("<HHIIHH", 1, 2, 44100, 176400, 4, 16)
    body = b"WAVE" + b"fmt " + struct.pack("<I", 16) + fmt + extra + b"data" + struct.pack("<I", len(data)) + data
    return b"RIFF" + struct.pack("<I", len(body)) + body


def msf(f): return "%02d:%02d:%02d" % (f // 4500, f // 75 % 60, f % 75)


CD = cd_files()
ISO = make_iso(CD)


class Setup(unittest.TestCase):
    def setUp(self):
        self.d = Path(tempfile.mkdtemp(dir=TMP))
        self.files = self.d / "files"; self.files.mkdir()
        for n in ("ldhmm.dll", "ddraw.dll", "LOH.INI"): (self.files / n).write_bytes(b"x")
        shutil.copy(ROOT / "data/ddraw.ini", self.files)
        self.t = self.d / "Ziel mit Ä und Leerzeichen"

    def run_setup(self, src, *opt):
        r = subprocess.run([EXE, "--yes", "--files", self.files, *opt, src, self.t], capture_output=True, stdin=subprocess.DEVNULL)
        out = (r.stdout + r.stderr).decode(errors="replace")
        self.assertNotIn("Sanitizer", out); self.assertNotIn("runtime error", out)
        return r.returncode, out

    def check_game(self, src, *opt):
        rc, out = self.run_setup(src, *opt)
        self.assertEqual(rc, 1); self.assertIn("START.exe fehlt", out)
        self.assertEqual((self.t / "GRAPH/staatsformändern.bmp").read_bytes(), BIG)
        self.assertEqual((self.t / "geteilt.dat").read_bytes(), BIG[::-1])
        self.assertEqual((self.t / "leer.txt").read_bytes(), b"")
        self.assertEqual((self.t / "t29.txt").read_bytes(), b"29")
        self.assertEqual((self.t / "CD/DATA/VIDEO/INTRO.AVI").read_bytes(), CD["DATA/VIDEO/INTRO.AVI"])
        self.assertTrue((self.t / "Handbuch.pdf").is_file())
        self.assertEqual([p for p in self.d.rglob("*") if p.name in ("boese.txt", "weg.txt")], [])
        self.assertTrue((self.t / ".unvollstaendig").is_file(), "Marke muss nach Abbruch bleiben")
        return out

    def bin_cue(self, name="LDH", bom=b"", cue_name=None):
        data = raw_sectors(ISO); n = len(data) // FRAME
        (self.d / f"{name}.bin").write_bytes(data + pcm(30, 1) + pcm(40, 9))
        cue = f'FILE "{cue_name or name + ".bin"}" BINARY\r\n  TRACK 01 MODE1/2352\r\n    INDEX 01 00:00:00\r\n' \
              f'  TRACK 02 AUDIO\r\n    INDEX 00 {msf(n)}\r\n    INDEX 01 {msf(n + 5)}\r\n  TRACK 03 AUDIO\r\n    INDEX 01 {msf(n + 30)}\r\n'
        p = self.d / f"{name}.cue"; p.write_bytes(bom + cue.encode())
        return p, n

    def check_music(self, n):
        self.assertEqual((self.t / "MUSIC/cdtoc.txt").read_text().split("\n")[:3],
                         [f"1 0 150 {n + 5}", f"2 1 {150 + n + 5} 25", f"3 1 {150 + n + 30} 40"])
        t2 = (self.t / "MUSIC/Track02.wav").read_bytes()
        self.assertEqual(t2[44:], pcm(25, 1)); self.assertEqual(struct.unpack("<I", t2[40:44])[0], 25 * FRAME)
        self.assertEqual((self.t / "MUSIC/Track03.wav").read_bytes()[44:], pcm(40, 9))

    def test_iso(self):
        p = self.d / "cd.iso"; p.write_bytes(ISO)
        self.assertIn("Keine Musikspuren", self.check_game(p))

    def test_ordner_kleingeschrieben(self):
        root = self.d / "cd ordner"
        for n, data in CD.items():
            f = root / n.lower().replace("intro.avi", "INTRO.AVI").replace("video", "VIDEO"); f.parent.mkdir(parents=True, exist_ok=True); f.write_bytes(data)
        self.check_game(str(root) + "/")

    def test_cue(self):
        cue, n = self.bin_cue("Länder der Hoffnung"); self.check_game(cue); self.check_music(n)

    def test_cue_mit_utf8_kennung(self):
        cue, n = self.bin_cue(bom=b"\xef\xbb\xbf"); self.check_game(cue); self.check_music(n)

    def test_cue_mit_altem_dateinamen(self):
        cue, n = self.bin_cue(cue_name="C:\\alt\\IMAGE.BIN"); self.check_game(cue); self.check_music(n)

    def test_bin_findet_cue(self):
        cue, n = self.bin_cue(); self.check_game(cue.with_suffix(".bin")); self.check_music(n)

    def test_bin_ohne_cue(self):
        cue, _ = self.bin_cue(); cue.unlink(); self.assertIn("Ohne CUE-Datei", self.check_game(cue.with_suffix(".bin")))

    def test_cue_mit_wav_je_spur(self):
        data = raw_sectors(ISO); n = len(data) // FRAME
        (self.d / "t1.bin").write_bytes(data)
        (self.d / "t2.wav").write_bytes(wav(pcm(25, 1), b"LIST" + struct.pack("<I", 5) + b"abcde\0"))
        (self.d / "t3.wav").write_bytes(wav(pcm(40, 9)))
        cue = self.d / "x.cue"
        cue.write_text('FILE "t1.bin" BINARY\nTRACK 01 MODE1/2352\nINDEX 01 00:00:00\nFILE t2.wav WAVE\nTRACK 02 AUDIO\nPREGAP 00:00:05\n'
                       'INDEX 01 00:00:00\nFILE "t3.wav" WAVE\nTRACK 03 AUDIO\nINDEX 01 00:00:00\n')
        self.check_game(cue); self.check_music(n)

    def test_cue_mit_mp3(self):
        cue, _ = self.bin_cue(); cue.write_text(cue.read_text().replace("BINARY", "MP3"))
        rc, out = self.run_setup(cue); self.assertEqual(rc, 1); self.assertIn("nicht unterstützt", out)

    def test_audio_ordner(self):
        a = self.d / "audio"; a.mkdir()
        for i in range(1, 16): (a / f"{i} Titel.wav").write_bytes(wav(pcm(3, i)))
        (a / "10 Titel.wav").write_bytes(wav(pcm(3, 10))[:50])          # abgeschnitten
        p = self.d / "cd.iso"; p.write_bytes(ISO); self.check_game(p, "--audio", a)
        self.assertEqual((self.t / "MUSIC/Track03.wav").read_bytes()[44:44 + 3 * FRAME], pcm(3, 2))
        self.assertEqual((self.t / "MUSIC/Track16.wav").stat().st_size, 44 + 14925 * FRAME)

    def test_abgeschnittenes_abbild(self):
        for part in (0.02, 0.3, 0.6, 0.9):
            p = self.d / "cd.iso"; p.write_bytes(ISO[:int(len(ISO) * part) // 2048 * 2048])
            rc, out = self.run_setup(p); self.assertEqual(rc, 1); self.assertNotIn("START.exe fehlt", out)

    def test_kein_abbild(self):
        p = self.d / "x.iso"; p.write_bytes(b"hallo")
        self.assertIn("kein CD-Abbild", self.run_setup(p)[1])
        self.assertIn("kann", self.run_setup(self.d / "fehlt.iso")[1])

    def test_beschaedigte_bytes(self):
        """verfälschte Archivteile: saubere Fehlermeldung statt Absturz"""
        import random
        rnd = random.Random(1)
        for i in range(60):
            files = dict(CD); k = "INSTALL/DISK1/SETUP.EXE"; b = bytearray(files[k])
            for _ in range(rnd.choice((1, 3, 20))): b[rnd.randrange(len(b))] = rnd.choice((0, 255, rnd.randrange(256)))
            if i % 5 == 0: del b[rnd.randrange(len(b)):]
            files[k] = bytes(b); p = self.d / "cd.iso"; p.write_bytes(make_iso(files))
            rc, out = self.run_setup(p); self.assertEqual(rc, 1, out); self.assertIn("FEHLER", out)

    def test_iso_mit_riesigem_verzeichnis(self):
        for size in (0xffffffff, 0x7fffffff, 5 << 20):
            b = bytearray(ISO); struct.pack_into("<I", b, 16 * 2048 + 156 + 10, size)
            p = self.d / "cd.iso"; p.write_bytes(b)
            rc, out = self.run_setup(p); self.assertEqual(rc, 1); self.assertIn("CD-Abbild beschädigt", out)

    def test_iso_name_fuehrt_nicht_hinaus(self):
        files = dict(CD); files["DATA/aa_bb_raus.txt"] = b"raus"
        p = self.d / "cd.iso"; p.write_bytes(make_iso(files).replace(b"aa_bb_raus", b"../../raus"))
        self.check_game(p); self.assertEqual(list(self.d.rglob("raus.txt*")), [])

    def test_cue_mit_falschen_positionen(self):
        cue, n = self.bin_cue(); cue.write_text(cue.read_text().replace(msf(n + 30), "00:00:01"))
        rc, out = self.run_setup(cue); self.assertEqual(rc, 1); self.assertIn("Position von Spur 2", out)
        self.assertLess(sum(f.stat().st_size for f in self.t.rglob("*") if f.is_file()), 50 << 20)

    def test_ziel_nicht_beschreibbar(self):
        if os.geteuid() == 0: self.skipTest("als root")
        p = self.d / "cd.iso"; p.write_bytes(ISO); self.t.mkdir(); self.t.chmod(0o555)
        try: self.assertIn("nicht beschreibbar", self.run_setup(p)[1])
        finally: self.t.chmod(0o755)


if __name__ == "__main__":
    subprocess.check_call(["cc", "-g", "-Wall", "-Wextra", "-Wno-format-truncation", "-fsanitize=address,undefined", "-fno-sanitize-recover=undefined",
                           "-o", EXE, ROOT / "src/setup/ldhsetup.c", ROOT / "src/setup/inflate.c"])
    os.environ["ASAN_OPTIONS"] = "detect_leaks=0:allocator_may_return_null=1"
    try: ok = unittest.main(exit=False).result.wasSuccessful()
    finally: shutil.rmtree(TMP, ignore_errors=True)
    sys.exit(not ok)

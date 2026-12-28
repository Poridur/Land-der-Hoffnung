#!/usr/bin/env python3
"""Zeigt die Tonhöhen einer Aufnahme (WAV, 16 Bit Stereo): python3 tests/tonfolge.py aufnahme.wav"""
import struct, sys
d = open(sys.argv[1], "rb").read(); i = d.index(b"data") + 8; n = (len(d) - i) // 4
s = struct.unpack("<%dh" % (n * 2), d[i:i + n * 4])[::2]
W = 4410; last = None
for k in range(0, len(s) - W, W):
    b = s[k:k + W]; peak = max(map(abs, b)); hz = 0 if peak < 50 else sum(a < 0 <= c for a, c in zip(b, b[1:])) * 10
    if hz != last: print("%.1f s: %d Hz (Spitze %d)" % (k / 44100, hz, peak)); last = hz

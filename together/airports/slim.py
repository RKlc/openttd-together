#!/usr/bin/env python3
"""Makes a graphics set smaller inside a zip, and changes nothing that can be seen.   slim.py <in.grf> <out.grf>

Two things. The lowest bits of a colour are noise that no program can pack: they are rounded, by 1 of 255 at most in smooth
pictures and by 2 in noisy ones. And the pictures are stored as they are instead of in the set's own weak packing, so that the
zip, which packs better, has something to pack. The set gets larger on the disk, 60 instead of 20 MB, and 5 MB smaller in the zip.
Needs numpy: uv run -q --with numpy python tools/parts/slim.py <in> <out>
"""
import struct, sys, zlib
import numpy as np
def unpack(d, p, need):
    out = bytearray()
    while len(out) < need:
        c = d[p]; p += 1
        if c < 128: n = c or 128; out += d[p:p + n]; p += n
        else:
            n = -((c - 256) >> 3); o = (((c - 256) & 7) << 8) | d[p]; p += 1
            for _ in range(n): out.append(out[-o])
    assert p == len(d) and len(out) == need; return bytes(out)
def literal(raw): return b"".join(bytes([len(raw[i:i + 128]) & 127]) + raw[i:i + 128] for i in range(0, len(raw), 128))
def main():
    d = open(sys.argv[1], "rb").read(); assert d[:10] == b"\0\0GRF\x82\r\n\x1a\n"; p = 14 + struct.unpack_from("<I", d, 10)[0]; out = [d[:p]]; steps = {}; worst = 0
    while True:
        i, = struct.unpack_from("<I", d, p)
        if i == 0: out.append(d[p:]); break
        n, = struct.unpack_from("<I", d, p + 4); s = d[p + 8:p + 8 + n]; p += 8 + n; t = s[0]
        if t == 0xFF or t & 8: out.append(struct.pack("<II", i, n) + s); continue        # no picture, or one in tiles, which this set has not
        h, w = struct.unpack_from("<HH", s, 2); bpp = 3 * (t & 1) + (t >> 1 & 1) + (t >> 2 & 1); raw = unpack(s, 10, w * h * bpp)
        if bpp >= 4:
            a = np.frombuffer(raw, np.uint8).reshape(h, w, bpp).copy(); c = a[..., :3].astype(int); seen = a[..., 3] == 255
            both = seen[:, 1:] & seen[:, :-1]; noise = np.abs(c[:, 1:] - c[:, :-1]).mean(2)[both].mean() if both.any() else 0
            step = 4 if noise > 3 else 2; r = np.minimum((c + step // 2) // step * step, 255); r[a[..., 3] == 0] = 0
            worst = max(worst, int(np.abs(r - c)[a[..., 3] > 0].max(initial=0))); a[..., :3] = r; raw = a.tobytes(); steps[step] = steps.get(step, 0) + 1
        s = s[:10] + literal(raw); out.append(struct.pack("<II", i, len(s)) + s)
    o = b"".join(out); open(sys.argv[2], "wb").write(o)
    print("pictures by step", steps, "; the largest change of a colour:", worst, "of 255; %.1f MB, in a zip %.1f MB before and %.1f MB now" % (len(o) / 1e6, len(zlib.compress(d, 9)) / 1e6, len(zlib.compress(o, 9)) / 1e6))
main()

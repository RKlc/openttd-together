#!/usr/bin/env python3
"""Reads the pictures of an airport set (NewGRF, container version 2) to look at them and to measure colours. Nothing of them
goes into our own parts: the set's licence gives no right to change or pass on its pictures.

    uv run --with numpy --with pillow python tools/parts/setpics.py <set.grf> <airdump.txt> <folder>

airdump.txt comes from the test hook debug-airport-dump.py. Writes one sheet per airport: every tile's ground picture, cut to
its own diamond, with its place, kind and tracks.
"""
import collections, re, struct, sys
import numpy as np
from PIL import Image, ImageDraw
def load(path):
    d = open(path, "rb").read(); assert d[:10] == b"\0\0GRF\x82\r\n\x1a\n"
    off = struct.unpack_from("<I", d, 10)[0]; p = 15; ent = []
    while True:
        n = struct.unpack_from("<I", d, p)[0]
        if n == 0: break
        ent.append((d[p + 4], d[p + 5:p + 5 + n])); p += 5 + n
    real = collections.defaultdict(list); q = 14 + off
    while True:
        i = struct.unpack_from("<I", d, q)[0]
        if i == 0: break
        n, kind = struct.unpack_from("<IB", d, q + 4)
        if kind != 0xFF: real[i].append((q + 8, n))
        q += 8 + n
    return d, ent, real
def sprite(d, at):
    kind, zoom, h, w, xo, yo = struct.unpack_from("<BBHHhh", d, at); p = at + 10
    bpp = 3 * (kind & 1) + (kind >> 1 & 1) + (kind >> 2 & 1); size = w * h * bpp
    if kind & 8: size = struct.unpack_from("<I", d, p)[0]; p += 4
    out = bytearray()
    while len(out) < size:
        c = struct.unpack_from("<b", d, p)[0]; p += 1
        if c >= 0:
            n = c or 128; out += d[p:p + n]; p += n
        else:
            o = ((c & 7) << 8) | d[p]; p += 1; n = -(c >> 3); s = len(out) - o
            for k in range(n): out.append(out[s + k])
    img = np.zeros((h, w, 4), np.uint8); a = np.frombuffer(bytes(out), np.uint8)
    if not kind & 8:
        a = a[:w * h * bpp].reshape(h, w, bpp); img[..., :3] = a[..., :3]; img[..., 3] = a[..., 3] if kind & 2 else 255
    else:
        wide = size > 0xFFFF
        for y in range(h):
            o = struct.unpack_from("<I" if wide else "<H", out, y * (4 if wide else 2))[0]
            while True:
                if w > 256: n, x = struct.unpack_from("<HH", out, o); last = n & 0x8000; n &= 0x7FFF; o += 4
                else: n, x = out[o], out[o + 1]; last = n & 0x80; n &= 0x7F; o += 2
                px = a[o:o + n * bpp].reshape(n, bpp); o += n * bpp
                img[y, x:x + n, :3] = px[:, :3]; img[y, x:x + n, 3] = px[:, 3] if kind & 2 else 255
                if last: break
    return img, xo, yo
def group(b, act1, lay):   # an Action 2 with its branches bound at once, because the numbers are used again later on
    typ, b = b[3], b[4:]
    if typ < 0x80: return ("sprites", typ, b, act1)
    if typ in (0x80, 0x83): return ("random", lay.get(struct.unpack_from("<H", b, 4)[0]))
    w = {1: 1, 2: 1, 5: 2, 6: 2, 9: 4, 10: 4}[typ & 15]; o = 0; terms = []; op = 0
    while True:
        var = b[o]; o += 1
        if 0x60 <= var < 0x80: o += 1
        sh = b[o]; o += 1; mask = int.from_bytes(b[o:o + w], "little"); o += w
        if sh & 0xC0: o += 2 * w
        terms.append((op, var, sh & 31, mask))
        if not sh & 0x20: break
        op = b[o]; o += 1
    n = b[o]; o += 1; cases = []
    for _ in range(n):
        cases.append((int.from_bytes(b[o + 2:o + 2 + w], "little"), int.from_bytes(b[o + 2 + w:o + 2 + 2 * w], "little"), lay.get(struct.unpack_from("<H", b, o)[0]))); o += 2 + 2 * w
    return ("choice", terms, cases, lay.get(struct.unpack_from("<H", b, o)[0]))
def tiles(ent):   # tile id -> what draws it
    act1, lay, res, i = [], {}, {}, 0
    while i < len(ent):
        k, b = ent[i]
        if k == 0xFF and b[0] == 1 and b[1] == 0x11:
            n, m = b[2], b[3]
            if m == 0xFF: m = struct.unpack_from("<H", b, 4)[0]
            act1 = [[struct.unpack("<I", ent[i + 1 + s * m + j][1])[0] for j in range(m)] for s in range(n)]; i += 1 + n * m; continue
        if k == 0xFF and b[0] == 2 and b[1] == 0x11: lay[b[2]] = group(b, act1, lay)
        if k == 0xFF and b[0] == 3 and b[1] == 0x11:
            for t in b[3:3 + b[2]]: res[t] = lay.get(struct.unpack_from("<H", b, 4 + b[2])[0])
        i += 1
    return res
def pick(g, pos):   # follows the choices for one place of the airport
    while g is not None and g[0] != "sprites":
        if g[0] == "random": g = g[1]; continue
        val = 0
        for op, var, sh, mask in g[1]: v = (pos if var == 0x43 else 0xFFFFFFFF if var == 0x1A else 0) >> sh & mask; val = v if op in (0, 0x0F) else val
        g = next((c for lo, hi, c in g[2] if lo <= val <= hi), g[3])
    return g[1:] if g else None
def ground(typ, b, act):   # ground sprite and the sprites that stand on it: (sprite, x, y, z, box or None)
    adv, n = bool(typ & 0x40), typ & 0x3F; s = struct.unpack_from("<I", b, 0)[0]; o = 4; ex = 0
    def real(s): return act[s & 0x3FFF][0] if s & 0x80000000 and (s & 0x3FFF) < len(act) else None
    def regs(fl): return sum(1 for k in (1, 2, 4, 8) if fl & k and k in (2, 4))
    if adv: fl = struct.unpack_from("<H", b, o)[0]; o += 2 + (1 if fl & 1 else 0) + (1 if fl & 2 else 0) + (1 if fl & 4 else 0)
    up = []
    for _ in range(max(n, 1 if not adv else n)):
        if o + 4 > len(b): break
        t = struct.unpack_from("<I", b, o)[0]; o += 4; fl = 0
        if adv: fl = struct.unpack_from("<H", b, o)[0]; o += 2
        x, y, z = struct.unpack_from("<bbB", b, o); o += 3; box = None
        if z != 0x80: box = tuple(b[o:o + 3]); o += 3
        if adv: o += sum(1 for k in (0, 1, 2, 3, 4, 5) if fl >> k & 1)
        up.append((real(t), x, y, z, box))
    return real(s), up
MASK = np.zeros((127, 256), bool)
for r in range(127): k = 2 * (r + 1 if r < 64 else 127 - r); MASK[r, 128 - k:128 + k] = True
def diamond(img, xo, yo):   # the part of a ground picture that lies on its own tile, as 127 rows of 256
    out = np.zeros((127, 256, 4), np.uint8); dx, dy = xo + 124, yo; h, w = img.shape[:2]
    y0, x0 = max(0, dy), max(0, dx); y1, x1 = min(127, dy + h), min(256, dx + w)
    out[y0:y1, x0:x1] = img[y0 - dy:y1 - dy, x0 - dx:x1 - dx]; out[~MASK] = 0; return out
KIND = {0: "other", 1: "building", 2: "taxi", 4: "apron", 5: "helipad", 6: "heliport", 8: "hangar", 12: "rwy", 13: "rwy end", 14: "rwy start-", 15: "rwy start"}
def airports(dump):
    air, til = {}, collections.defaultdict(list)
    for l in open(dump):
        m = re.match(r"AIR (\d+) local \d+ name '(.*?)' air type (\d+) layout \d+ size (\d+)x(\d+)", l)
        if m: air[int(m[1])] = (m[2].strip(), int(m[3]), int(m[4]), int(m[5]))
        m = re.match(r"TILE (\d+) \d+ (\d+) (\d+) type (\d+) apron \d+ dir (\d+) tracks (\d+) runways \d+ coarse \d+ pictures (\d+)", l)
        if m: til[int(m[1])].append(tuple(map(int, m.groups()[1:])))
    return air, til
if __name__ == "__main__":
    import os
    d, ent, real = load(sys.argv[1]); T = tiles(ent); air, til = airports(sys.argv[2]); os.makedirs(sys.argv[3], exist_ok=True)
    for a, (name, at, w, h) in air.items():
        sheet = Image.new("RGB", (w * 264, h * 152), (70, 90, 50)); dr = ImageDraw.Draw(sheet)
        for x, y, t, dr_, tr, pid in til[a]:
            r = pick(T.get(pid), x | y << 8)
            if r is None: continue
            g, up = ground(*r)
            if g is None or not real[g]: continue
            im = Image.fromarray(diamond(*sprite(d, real[g][0][0]))); sheet.paste(im, (x * 264 + 4, y * 152 + 18), im)
            dr.text((x * 264 + 4, y * 152 + 2), "%d,%d %s%s tracks %s%s" % (x, y, KIND.get(t, t), " d%d" % dr_ if dr_ < 4 else "", format(tr, "06b"), "  + %d on it" % sum(1 for u in up if u[0]) if any(u[0] for u in up) else ""), fill=(255, 255, 255))
        sheet.save("%s/air-%d.png" % (sys.argv[3], a)); print(a, name, sheet.size)

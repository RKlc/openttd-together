#!/usr/bin/env python3
"""Overview of the pictures in a graphics set, to choose from. On the machine:
sheets.py <set.tar> <out prefix> [first] [count] [smallest width] [columns] [every n-th]     the largest version of each picture, numbered"""
import struct, sys, tarfile, io
import numpy as np
from PIL import Image, ImageDraw
def load(path):
    if path.endswith(".tar"):
        t = tarfile.open(path); m = max((m for m in t.getmembers() if m.name.lower().endswith(".grf")), key=lambda m: m.size); d = t.extractfile(m).read()
    else: d = open(path, "rb").read()
    assert d[:10] == b"\0\0GRF\x82\r\n\x1a\n"; q = 14 + struct.unpack_from("<I", d, 10)[0]; pics = {}
    while True:
        i, = struct.unpack_from("<I", d, q)
        if i == 0: return d, pics
        n, kind, zoom = struct.unpack_from("<IBB", d, q + 4)
        if kind != 0xFF: pics.setdefault(i, []).append((zoom, kind, q + 8))
        q += 8 + n
def sprite(d, at):
    kind, zoom, h, w, xo, yo = struct.unpack_from("<BBHHhh", d, at); p = at + 10
    bpp = 3 * (kind & 1) + (kind >> 1 & 1) + (kind >> 2 & 1); size = w * h * bpp
    if kind & 8: size, = struct.unpack_from("<I", d, p); p += 4
    out = bytearray()
    while len(out) < size:
        c = d[p]; p += 1
        if c < 128: n = c or 128; out += d[p:p + n]; p += n
        else:
            o = ((c & 7) << 8) | d[p]; p += 1; n = -((c - 256) >> 3); s = len(out) - o
            if o >= n: out += out[s:s + n]
            else:
                for k in range(n): out.append(out[s + k])
    img = np.zeros((h, w, 4), np.uint8); a = np.frombuffer(bytes(out), np.uint8); mask = np.zeros((h, w), np.uint8)
    if not kind & 8:
        a = a[:w * h * bpp].reshape(h, w, bpp); img[..., :3] = a[..., :3] if kind & 1 else a[..., -1:]; img[..., 3] = a[..., 3] if kind & 2 else 255
        if kind & 4: mask[:] = a[..., -1]
    else:
        wide = size > 0xFFFF
        for y in range(h):
            o, = struct.unpack_from("<I" if wide else "<H", out, y * (4 if wide else 2))
            while True:
                if w > 256: n, x = struct.unpack_from("<HH", out, o); last = n & 0x8000; n &= 0x7FFF; o += 4
                else: n, x = out[o], out[o + 1]; last = n & 0x80; n &= 0x7F; o += 2
                px = a[o:o + n * bpp].reshape(n, bpp); o += n * bpp
                img[y, x:x + n, :3] = px[:, :3] if kind & 1 else px[:, -1:]; img[y, x:x + n, 3] = px[:, 3] if kind & 2 else 255
                if kind & 4: mask[y, x:x + n] = px[:, -1]
                if last: break
    return img, xo, yo, mask
def best(pics, i):    # the sharpest version in full colour
    rank = {1: 0, 2: 1, 0: 2}; c = sorted((v for v in pics[i] if v[1] & 1), key=lambda v: rank.get(v[0], 9)); return c[0] if c else None
if __name__ == "__main__":
    a = sys.argv[1:] + [None] * 7; first, count, small, cols, step = int(a[2] or 0), int(a[3] or 120), int(a[4] or 40), int(a[5] or 10), int(a[6] or 1)
    d, pics = load(a[0]); ids = [i for i in sorted(pics) if best(pics, i)]; big = [i for i in ids if struct.unpack_from("<H", d, best(pics, i)[2] + 4)[0] >= small]
    print(a[0].split("/")[-1], ":", len(pics), "pictures,", len(ids), "in full colour,", len(big), "at least", small, "wide"); big = big[first::step][:count]; cells = []
    for i in big:
        im = Image.fromarray(sprite(d, best(pics, i)[2])[0], "RGBA"); im.thumbnail((180, 130), Image.LANCZOS); cells.append((i, im))
    rows = -(-len(cells) // cols); sh = Image.new("RGB", (cols * 184, rows * 146), (138, 138, 134)); g = ImageDraw.Draw(sh)
    for k, (i, im) in enumerate(cells): x, y = k % cols * 184, k // cols * 146; sh.paste(im, (x + 2, y + 14), im); g.text((x + 3, y + 1), str(i), fill=(255, 255, 0))
    sh.save(a[1] + ".jpg", quality=86); print(sh.size)

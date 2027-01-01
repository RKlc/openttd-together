#!/usr/bin/env python3
"""Packs a large picture that lies over many squares for the program, without any loss.    python3 large.py <picture.dat> <width> <height> <the new file> [bits=<n>] [calm=<a>,<b>,<c>] [all] [rgb]        with numpy

<picture.dat>: red, green, blue and a fourth channel, a byte each, row by row; ground.py, chance.py and site.py write such files. A fourth channel that is always 255 is left out. Behind the largest
size the file may hold smaller ones. With "all" they are packed too, all six; without it the program makes them itself, each pixel the average of four.
What repeats with every so many squares along both axes of the map is there twice in such a rectangle, the second time half the width to the right and half the height lower. When both are the same along one column
from top to bottom, only the half behind this column is packed. Small things that were drawn into one half alone, such as a stone, may be missing then; none is cut in two.
    rgb     the file has no fourth channel
    bits    how many bits of the fourth channel are kept: 4 for the height of the ground, which only says which of two grounds lies on top, 8 for anything else
    calm    what is left of the contrast, in percent, in the three smallest sizes that the program makes

The new file, which src/large_picture.cpp reads: "LARGE1"; the width, the height and by how many rows every second copy is moved, two bytes each, the lower one first; one byte each for the number of channels, for bits, for the number of
sizes in it, and for the three numbers of calm. Then one zlib stream with the channels of each size one after the other: green, red less green, blue less green, and the fourth. Each value is
written as the difference to what its neighbours let expect: the median of the one at its left, the one above, and the sum of both less the one between them.
"""
import sys, zlib
import numpy as np
def expected(p):
    a = np.zeros_like(p); a[:, 1:] = p[:, :-1]; b = np.zeros_like(p); b[1:] = p[:-1]; c = np.zeros_like(p); c[1:, 1:] = p[:-1, :-1]; lo, hi = np.minimum(a, b), np.maximum(a, b)
    return np.where(c >= hi, lo, np.where(c <= lo, hi, a + b - c))
def half(picture):
    """The half of a picture that is there twice, or None."""
    h, w = picture.shape[:2]; cut = np.flatnonzero((picture[:, :w // 2] == np.roll(picture[:, w // 2:], h // 2, 0)).all((0, 2)))
    return np.roll(picture, -cut[0], 1)[:, :w // 2] if len(cut) else None
def pack(sizes, bits=8, calm=(100, 100, 100)):
    """sizes: one array of height x width x 4 with whole numbers from 0 to 255 for each size."""
    drop = 0
    if len(sizes) == 1 and sizes[0].shape[1] >= 64 and (once := half(sizes[0])) is not None: sizes, drop = [once], once.shape[0] // 2
    h, w = sizes[0].shape[:2]; solid = all((s[..., 3] == 255).all() for s in sizes); raw = []
    for s in sizes:
        r, g, b, a = (s[..., k].astype('int16') for k in range(4))
        for p in (g, (r - g) & 255, (b - g) & 255) + (() if solid else (a >> (8 - bits),)): raw.append(((p - expected(p)) & 255).astype('uint8').tobytes())
    return b'LARGE1' + int(w).to_bytes(2, 'little') + int(h).to_bytes(2, 'little') + int(drop).to_bytes(2, 'little') + bytes([3 if solid else 4, bits, len(sizes), *calm]) + zlib.compress(b''.join(raw), 9)
if __name__ == '__main__':
    w, h, n_ = int(sys.argv[2]), int(sys.argv[3]), 3 if 'rgb' in sys.argv[5:] else 4; more = dict(x.split('=') for x in sys.argv[5:] if '=' in x); data = np.fromfile(sys.argv[1], 'uint8'); sizes, at = [], 0
    for i in range(6 if 'all' in sys.argv[5:] else 1): n = (w >> i) * (h >> i) * n_; q = data[at:at + n].reshape(h >> i, w >> i, n_); at += n; sizes.append(q if n_ == 4 else np.concatenate([q, np.full((h >> i, w >> i, 1), 255, 'uint8')], 2))
    out = pack(sizes, int(more.get('bits', 8)), tuple(int(x) for x in more.get('calm', '100,100,100').split(','))); open(sys.argv[4], 'wb').write(out); print(sys.argv[4].split('/')[-1], '%.1f MB' % (len(out) / 1e6))

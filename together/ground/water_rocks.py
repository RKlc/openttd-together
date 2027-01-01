#!/usr/bin/env python3
"""Rocks in the sea and on the shore, for each of the 19 shapes of a square four different groups.    python3 water_rocks.py <folder> [look]
Writes <folder>/<shape>-<group>.png, 320 x 288, the top corner of the square at the height of its lowest corner at 160, 144; the height of the land is that of the game."""
import sys, os, numpy as np
OUT = sys.argv[1]; LOOK = 'look' in sys.argv; sys.argv = [sys.argv[0], OUT, 'none']; sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import ground as g
from PIL import Image
from scipy import ndimage
W, H, OX, OY = 320, 288, 160, 144; SHAPES = list(range(15)) + ['N', 'S', 'W', 'E']
def corners(s):                                                                     # how many levels the corners N, W, E, S are high
    if isinstance(s, str): return {'N': (2, 1, 1, 0), 'S': (0, 1, 1, 2), 'W': (1, 2, 0, 1), 'E': (1, 0, 2, 1)}[s]
    return (s >> 3 & 1, s & 1, s >> 2 & 1, s >> 1 & 1)
def high(c, u, v):                                                                  # as GroundShape in the program
    n, w, e, s = (q * 32 for q in c); fold = w == e and (w <= n or w <= s)
    if (u + v < 1) if fold else (u > v): ax, ay = w - n, (e - n if fold else s - w); return n + ax * u + ay * v
    ax, ay = s - e, (s - w if fold else e - n); return s - ax * (1 - u) - ay * (1 - v) if fold else n + ax * u + ay * v
def group(shape, k):
    r = np.random.default_rng(1000 + 31 * (SHAPES.index(shape)) + k); c = corners(shape); places, foam = [], []
    def put(u, v, size):
        if not (.10 < u < .90 and .10 < v < .90): return
        z = high(c, u, v)
        if max(c) and z > 20: return                                                # on the shore only near the water
        x, y = OX + (v - u) * 128, OY + (u + v) * 64 - z; places.append((int(2 * x), int(2 * y), size)); foam.append((x, y, size / 2, z < 7))
    for i in range(r.integers(3, 6)):
        u, v, size = r.uniform(.16, .84), r.uniform(.16, .84), 13 + 31 * r.random() ** 1.5; put(u, v, size)
        for j in range(r.integers(2, 6)): a, q = r.uniform(0, 6.28), size / 256 * r.uniform(1.1, 2.6); put(u + np.cos(a) * q, v + np.sin(a) * q, size * r.uniform(.18, .5))
    for i in range(10): put(r.uniform(.12, .88), r.uniform(.12, .88), r.uniform(3, 9))
    two = []
    for back in (0., 255.):
        o = np.full((2 * H, 2 * W, 3), back, 'float32'); g.rocks(o, places, [(150, 145, 135), (132, 128, 120), (162, 156, 143), (122, 119, 113), (142, 132, 117)], 5000 + 17 * k + 97 * SHAPES.index(shape), moss=(92, 104, 62), shadow=.30); two.append(o)
    a = 1 - (two[1] - two[0]).mean(2) / 255; rgb = two[0] / np.maximum(a, .004)[..., None]; a = a.reshape(H, 2, W, 2).mean((1, 3)); rgb = (two[0]).reshape(H, 2, W, 2, 3).mean((1, 3)) / np.maximum(a, .004)[..., None]
    ring = np.zeros((H, W), 'float32'); yy, xx = np.mgrid[0:H, 0:W]                 # the water is light where it breaks at a stone
    for x, y, s, wet in foam:
        if wet and s > 2.5: d = np.hypot((xx - x) / (1.32 * s), (yy - y - .18 * s) / (.78 * s)); ring = np.maximum(ring, np.clip(1 - np.abs(d - 1) * 3.2, 0, 1) * min(1, s / 9))
    n = ndimage.gaussian_filter(np.random.default_rng(k).standard_normal((H, W)), 1.6); n = (n - n.min()) / np.ptp(n); ring = ndimage.gaussian_filter(ring, .8) * np.clip(n * 2.2 - .5, 0, 1) * .55
    al = a + ring * (1 - a); col = (rgb * a[..., None] + np.array((206, 220, 226)) * (ring * (1 - a))[..., None]) / np.maximum(al, .004)[..., None]
    return np.concatenate([np.clip(col, 0, 255), np.clip(al * 255, 0, 255)[..., None]], 2).astype('uint8')
if __name__ == '__main__':
    os.makedirs(OUT, exist_ok=True); sheet = Image.new('RGB', (4 * W, 5 * H), (44, 66, 78))
    for i, s in enumerate(SHAPES):
        for k in range(4):
            im = Image.fromarray(group(s, k)); im.save('%s/%d-%d.png' % (OUT, i, k))
            if s in (0, 1, 3, 9, 12): sheet.paste(im, (k * W, (0, 1, 3, 9, 12).index(s) * H), im)
    if LOOK: sheet.save(OUT + '/look.png')
    print('rocks', len(SHAPES) * 4)

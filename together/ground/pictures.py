#!/usr/bin/env python3
"""Packs the small pictures that stand in the land into media/baseset/tunnel_mouths.grf, and the hills around the mouths of tunnels into media/baseset/tunnel_mouths.dat. src/table/sprites.h knows their order.

    python3 pictures.py <folder> <tunnel_mouths.grf> <tunnel_mouths.dat>          needs numpy, SciPy and Pillow

<folder> holds what the others have drawn:
    below/rail, below/road, surface/rail, surface/road     mouth.py, the four directions each: once as they stand in an excavation, and once in the hill
    hills.dat                                              hill.py
    rocks                                                  water_rocks.py
    handles                                                handle.py
For railways and for roads the four directions, each with what lies below a train and what covers it. Then an empty picture for the bank of a river on each shape of a square, which the program paints itself; the rocks in the water; an empty one for the verges of tracks; and the
poles and the digger at the excavation. In the hills of tunnel_mouths.dat the land no longer covers masonry that stands before it, and has no gaps beside it."""
import os, sys
HERE = os.path.dirname(os.path.abspath(__file__)); sys.path.insert(0, os.path.join(HERE, '..', 'rendered')); sys.dont_write_bytecode = True
import numpy as np
from pack import File, load
OX, OY = 224, 88; out = File(); FOLDER, TARGET, HILLS = sys.argv[1:4]; MOUTHS = [os.path.join(FOLDER, *p) for p in (('below', 'rail'), ('below', 'road'), ('surface', 'rail'), ('surface', 'road'))]
def beside_ring(i):
    """Where one sees past the ring of a road's mouth, which stands at .640: there is earth, and not the outside of the tube behind it."""
    if i not in (4, 7): return np.zeros((224, 384), bool)
    sy, sx = np.mgrid[0:224, 0:384].astype(float); y = (sx - OX) / 128 + (.640 if i == 4 else .360); z = ((.640 + y if i == 4 else 1.640 - y) * 64 + OY - sy) / 156.77; off = np.abs(y - .5)
    return (z > np.where((y > .5) == (i == 4), .060, .150)) & (z > .130 * (off < .371) + np.sqrt(np.maximum(.371 ** 2 - off ** 2, 0)))
def finish_hills():
    from scipy import ndimage
    a = np.fromfile(os.path.join(FOLDER, 'hills.dat'), 'uint8').reshape(8, 224, 384, 4).copy()
    for i, r in enumerate(a):
        under, over = (load('%s/%d-%s.png' % (MOUTHS[2 + i // 4], i % 4, n))[..., 3] * ~beside_ring(i) for n in ('under', 'over')); kind = r[..., 3]
        kind[(kind == 200) & (under > .25)] = 100                                       # what the hill hides is not in the picture of the masonry any more, so what is there stands before it
        there = kind > 0; rows = np.arange(224)[:, None]; first = np.where(there.any(0), there.argmax(0), 224); last = np.where(there.any(0), 223 - there[::-1].argmax(0), -1)
        gap = ~there & (rows > first) & (rows < last) & (np.maximum(under, over) < .99); near = ndimage.distance_transform_edt(~there, return_distances=False, return_indices=True)
        r[gap] = r[near[0], near[1]][gap] * (1, 1, .84, 0) + (0, 0, 0, 100)                # the earth goes on to the stone
    a.tofile(HILLS); print(HILLS)
for folder in MOUTHS:
    for d in range(4):
        for n in ('under', 'over'):
            q = load('%s/%d-%s.png' % (folder, d, n)); q = q.copy()
            if folder in MOUTHS[2:]: q[beside_ring((4 if folder == MOUTHS[3] else 0) + d), 3] = 0; q[0, 96, 3], q[-8, -33, 3] = (np.maximum(q[p][3], .016) for p in ((0, 96), (-8, -33)))                # two points that nobody sees: as large as the hill that the program paints with it, or a part of it would be missing where the screen is drawn in pieces
            out.add(q[..., :3], q[..., 3], np.zeros(q.shape[:2]), 4 - OX, -OY)
finish_hills()
for i in range(19): out.add(np.zeros((32, 32, 3)), np.full((32, 32), .016), np.zeros((32, 32)), 0, 0)                # the banks of a river: painted by the program, but each needs a picture
for shape in range(19):
    for k in range(4): q = load('%s/%d-%d.png' % (os.path.join(FOLDER, 'rocks'), shape, k)).copy(); q[176:208, 128:192, 3] = np.maximum(q[176:208, 128:192, 3], .016); out.add(q[..., :3], q[..., 3], np.zeros(q.shape[:2]), 4 - 160, -144)                # water_rocks.py
for i in range(19): out.add(np.zeros((32, 32, 3)), np.full((32, 32), .016), np.zeros((32, 32)), 0, 0)                # the verges of a track on sand: painted by the program
for name in ('pole-top', 'pole-left', 'pole-right', 'pole-bottom', 'digger'):                # handle.py: what the player drags. The flag gets the colour of the company
    q = load('%s/%s.png' % (os.path.join(FOLDER, 'handles'), name)); flag = load('%s/%s-flag.png' % (os.path.join(FOLDER, 'handles'), name))[..., 0] if name != 'digger' else np.zeros(q.shape[:2]); out.add(q[..., :3], q[..., 3], flag, 4 - 160, -272)
out.write(TARGET)

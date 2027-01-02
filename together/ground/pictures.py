#!/usr/bin/env python3
"""Packs the small pictures that stand in the land into media/baseset/tunnel_mouths.grf, and the hills around the mouths of tunnels into media/baseset/tunnel_mouths.dat. src/table/sprites.h knows their order.

    python3 pictures.py <folder> <tunnel_mouths.grf> <tunnel_mouths.dat>          needs numpy, SciPy and Pillow

<folder> holds what the others have drawn:
    below/rail, below/road                                 mouth.py, the four directions each, as they stand in an excavation
    surface/rail-<row>, surface/road-<row>                 mouth.py with HILL=1 and ROW from 0 to 3: on the surface, alone and beside others
    hills.dat                                              hill.py
    rocks                                                  water_rocks.py
    handles                                                handle.py
For railways and for roads the four directions, each with what lies below a train and what covers it, first in an excavation and then alone on the surface. Then an empty picture for the bank of a river on each shape of a square, which the program paints itself; the rocks in the water;
an empty one for the verges of tracks; the poles and the digger at the excavation; and at last the mouths on the surface beside others. There a row is counted by the sides of the map: 1 one at the side of less x or y, 2 one at the other side, 3 both.
tunnel_mouths.dat: "BANKS1"; for each of the 224 rows of each of the 32 banks, for rails and for roads, by direction and row, its first point that is not empty and the number of points from there to the last one, two bytes each, the lower one first; then all
these points, four bytes each, as hill.py writes them. In them the land no longer covers masonry that stands before it, and has no gaps beside it."""
import os, sys
HERE = os.path.dirname(os.path.abspath(__file__)); sys.path.insert(0, os.path.join(HERE, '..', 'rendered')); sys.dont_write_bytecode = True
import numpy as np
from pack import File, load
OX, OY = 224, 88; out = File(); FOLDER, TARGET, HILLS = sys.argv[1:4]; ON_LAND = lambda road, row: os.path.join(FOLDER, 'surface', '%s-%d' % ('road' if road else 'rail', row))
OWN = lambda d, row: row if d < 2 else (0, 2, 1, 3)[row]                                # which row of hill.py that is: seen along its own track, for two of the directions the sides are the other ones
def beside_ring(d, road, own):
    """Where one sees past the ring of a road's mouth that stands alone, at .640: there is earth, and not the outside of the tube behind it. Beside others there is a wall."""
    if not road or own or d not in (0, 3): return np.zeros((224, 384), bool)
    sy, sx = np.mgrid[0:224, 0:384].astype(float); y = (sx - OX) / 128 + (.640 if d == 0 else .360); z = ((.640 + y if d == 0 else 1.640 - y) * 64 + OY - sy) / 156.77; off = np.abs(y - .5)
    return (z > np.where((y > .5) == (d == 0), .060, .150)) & (z > .130 * (off < .371) + np.sqrt(np.maximum(.371 ** 2 - off ** 2, 0)))
def finish_hills():
    from scipy import ndimage
    a = np.fromfile(os.path.join(FOLDER, 'hills.dat'), 'uint8').reshape(2, 4, 4, 224, 384, 4); head, points = [], []
    for road, d, row in np.ndindex(2, 4, 4):
        own = OWN(d, row); r = a[road, d, own].copy(); under, over = (load('%s/%d-%s.png' % (ON_LAND(road, own), d, n))[..., 3] * ~beside_ring(d, road, own) for n in ('under', 'over')); kind = r[..., 3]
        kind[(kind == 200) & (under > .25)] = 100                                       # what the hill hides is not in the picture of the masonry any more, so what is there stands before it
        there = kind > 0; rows = np.arange(224)[:, None]; first = np.where(there.any(0), there.argmax(0), 224); last = np.where(there.any(0), 223 - there[::-1].argmax(0), -1)
        gap = ~there & (rows > first) & (rows < last) & (np.maximum(under, over) < .99); near = ndimage.distance_transform_edt(~there, return_distances=False, return_indices=True)
        r[gap] = r[near[0], near[1]][gap] * (1, 1, .84, 0) + (0, 0, 0, 100)                # the earth goes on to the stone
        for y in range(224): on = np.flatnonzero(r[y, :, 3]); first, count = (on[0], on[-1] + 1 - on[0]) if len(on) else (0, 0); head.append((first, count)); points.append(r[y, first:first + count].tobytes())
    open(HILLS, 'wb').write(b'BANKS1' + np.array(head, '<u2').tobytes() + b''.join(points)); print(HILLS, os.path.getsize(HILLS))
def hidden(d, road, own):
    """What lies lower than all land in its column: the next square hides it."""
    land = np.fromfile(os.path.join(FOLDER, 'hills.dat'), 'uint8').reshape(2, 4, 4, 224, 384, 4)[int(road), d, own, :, :, 3] > 0; last = np.where(land.any(0), 223 - np.argmax(land[::-1], 0), 223); return np.arange(224)[:, None] > last[None, :]
def slivers(alpha, d, road, own):
    """At the outermost points of the square the inside of the hill shows a little, one or two points wide. Along a row of mouths that would be a line in the bank from each to the next one."""
    bank = np.fromfile(os.path.join(FOLDER, 'hills.dat'), 'uint8').reshape(2, 4, 4, 224, 384, 4)[int(road), d, own]; u, v = bank[..., 0].astype(int), bank[..., 1].astype(int)
    edge = (bank[..., 3] > 0) & ((np.minimum(u, v) <= 3) | (np.maximum(u, v) >= 252)); on = np.pad(alpha > .02, ((0, 0), (3, 3))); wide = np.zeros_like(on)
    for k in range(3): wide |= np.roll(on, k, 1) & np.roll(on, k - 1, 1) & np.roll(on, k - 2, 1)                    # it belongs to three points side by side
    return edge & ~wide[:, 3:-3] & (alpha < .9)
def add_mouth(folder, d, road, own=None):                                               # own: its row, for those on the surface
    for n in ('under', 'over'):
        q = load('%s/%d-%s.png' % (folder, d, n)).copy()
        if own is not None: q[beside_ring(d, road, own) | hidden(d, road, own), 3] = 0; q[slivers(q[..., 3], d, road, own), 3] = 0; q[0, 96, 3], q[-8, -33, 3] = (np.maximum(q[p][3], .016) for p in ((0, 96), (-8, -33)))                # two points that nobody sees: as large as the bank that the program paints with it, or a part of it would be missing where the screen is drawn in pieces
        out.add(q[..., :3], q[..., 3], np.zeros(q.shape[:2]), 4 - OX, -OY)
for kind in ('rail', 'road'):
    for d in range(4): add_mouth(os.path.join(FOLDER, 'below', kind), d, kind == 'road')
for road in (False, True):
    for d in range(4): add_mouth(ON_LAND(road, 0), d, road, 0)
finish_hills()
for i in range(19): out.add(np.zeros((32, 32, 3)), np.full((32, 32), .016), np.zeros((32, 32)), 0, 0)                # the banks of a river: painted by the program, but each needs a picture
for shape in range(19):
    for k in range(4): q = load('%s/%d-%d.png' % (os.path.join(FOLDER, 'rocks'), shape, k)).copy(); q[176:208, 128:192, 3] = np.maximum(q[176:208, 128:192, 3], .016); out.add(q[..., :3], q[..., 3], np.zeros(q.shape[:2]), 4 - 160, -144)                # water_rocks.py
for i in range(19): out.add(np.zeros((32, 32, 3)), np.full((32, 32), .016), np.zeros((32, 32)), 0, 0)                # the verges of a track on sand: painted by the program
for name in ('pole-top', 'pole-left', 'pole-right', 'pole-bottom', 'digger'):                # handle.py: what the player drags. The flag gets the colour of the company
    q = load('%s/%s.png' % (os.path.join(FOLDER, 'handles'), name)); flag = load('%s/%s-flag.png' % (os.path.join(FOLDER, 'handles'), name))[..., 0] if name != 'digger' else np.zeros(q.shape[:2]); out.add(q[..., :3], q[..., 3], flag, 4 - 160, -272)
for road in (False, True):
    for d in range(4):
        for row in (1, 2, 3): add_mouth(ON_LAND(road, OWN(d, row)), d, road, OWN(d, row))
out.write(TARGET)

#!/usr/bin/env python3
"""Cuts what headquarters.py, ships.py and trees.py have rendered and packs it into the files that the program loads by itself, media/baseset/headquarters.grf, ships.grf and trees.grf.

    python3 pack.py headquarters <folder of the renderings> <the new file>          with numpy and Pillow
    python3 pack.py ships        <folder of the renderings> <the new file>
    python3 pack.py trees        <folder of the renderings> <the new file>

Headquarters: six pictures for each of the five sizes: the ground of the four tiles, in the order north, west, east, south, and the left and the right half of what stands on them. The left half
belongs to the west tile and the right one to the east tile, so nothing is wider than its tile, and the game can sort it among its neighbours.
Ships: nine pictures for each of the four: the eight directions of the game from 0, up on the screen, on to the right, and the one for the windows.
Trees: ten pictures for each kind: its seven stages of growth, and three more that are fully grown.
src/table/sprites.h knows these orders.
"""
import struct, sys
import numpy as np
from PIL import Image
SIZES = ((1, 1), (2, 2), (0, 4), (3, 8), (4, 16), (5, 32))      # the numbers for the sizes in the file, and how many points of the rendering make one point of them, in each direction
SIG, CC = b"\x00\x00GRF\x82\r\n\x1a\n", 0xC9          # the middle of the eight shades that the game exchanges for the colour of the company
def load(path): return np.asarray(Image.open(path).convert('RGBA')).astype(float) / 255
def smaller(rgb, a, cc, k):
    """A size k times smaller. Averaged by how solid each point is, so no edge gets dark."""
    h, w = a.shape; f = lambda q: q.reshape(h // k, k, w // k, k, *q.shape[2:]).mean((1, 3)); q = f(a); c = f(rgb * a[..., None]) / np.maximum(q, 1e-6)[..., None]; m = f(cc * a) / np.maximum(q, 1e-6) > .5
    out = np.zeros((*q.shape, 5), np.uint8); out[..., :3] = np.round(c * 255); out[..., 3] = np.round(q * 255); g = np.clip(c.max(2) * 255 * 1.05, 20, 255); out[m, :3] = g[m][:, None]; out[..., 4][m] = CC; out[out[..., 3] < 3] = 0; return out
def runs(a):                                          # only the points that are not transparent, row by row
    h, w, n = a.shape; body, starts = bytearray(), []
    for r in range(h):
        starts.append(len(body)); on = a[r, :, 3] > 0; x, row = 0, []
        while x < w:
            if not on[x]: x += 1; continue
            e = x
            while e < w and on[e] and e - x < 127: e += 1
            row.append((x, e)); x = e
        for i, (x, e) in enumerate(row or [(0, 0)]):
            last = i + 1 >= len(row); body += (struct.pack("<HH", (e - x) | (0x8000 if last else 0), x) if w > 256 else bytes([(e - x) | (0x80 if last else 0), x])) + a[r, x:e].tobytes()
    wide = h * 2 + len(body) > 65536; table = h * (4 if wide else 2); return b"".join(struct.pack("<I" if wide else "<H", table + s) for s in starts) + bytes(body)
def literal(raw): return b"".join(bytes([len(raw[k:k + 128]) & 127]) + raw[k:k + 128] for k in range(0, len(raw), 128))      # not compressed any further: the zip does that better
def one(number, zoom, a, x, y):
    ys, xs = np.nonzero(a[..., 3]); y0, y1, x0, x1 = ys.min(), ys.max() + 1, xs.min(), xs.max() + 1; a = a[y0:y1, x0:x1]; colours = a[..., 4].any(); raw = runs(a if colours else a[..., :4])
    body = struct.pack("<BBHHhhI", 15 if colours else 11, zoom, a.shape[0], a.shape[1], x + int(x0), y + int(y0), len(raw)) + literal(raw); return struct.pack("<II", number, len(body)) + body
class File:
    def __init__(self): self.data, self.pics, self.number = b"", b"", 0
    def add(self, rgb, a, cc, x, y):
        """A picture, and where its upper left corner lies from the point at which the game draws it, in points of the largest size."""
        left, top = x % 32, y % 32; x -= left; y -= top; h, w = a.shape; space = ((top, -(h + top) % 32), (left, -(w + left) % 32)); rgb, a, cc = (np.pad(q, space + ((0, 0),) * (q.ndim - 2)) for q in (rgb, a, cc))      # so all sizes of it lie at the same place
        self.number += 1; self.data += struct.pack("<IBI", 4, 0xFD, self.number); self.pics += struct.pack("<IIBBHHhh", self.number, 12, 4, 0, 1, 1, 0, 0) + b"\x01\x00"      # nothing for the way of drawing with 256 colours
        for zoom, k in SIZES: self.pics += one(self.number, zoom, smaller(rgb, a, cc, k), x // k, y // k)
    def write(self, path): body = self.data + struct.pack("<I", 0); open(path, "wb").write(SIG + struct.pack("<IB", len(body) + 1, 0) + body + self.pics + struct.pack("<I", 0)); print(path, self.number, 'pictures')
def headquarters(folder, target):
    H, MIDDLE = 1120, 144; NORTH = H - MIDDLE - 128; out = File()      # as in headquarters.py; the row of the northern corner of the place
    tile = np.zeros((128, 256), bool)
    for r in range(127): k = 2 * (r + 1 if r < 64 else 127 - r); tile[r, 128 - k:128 + k] = True
    for name in ('hq1', 'hq2', 'hq3', 'hq4', 'hq5'):
        ground, body, mask = (load('%s/%s@%s.png' % (folder, name, w)) for w in ('ground', 'body', 'cc')); cc = mask[..., 0] * mask[..., 3]
        for tx, ty in ((0, 0), (1, 0), (0, 1), (1, 1)): x, y = 128 + (ty - tx) * 128, NORTH + (tx + ty) * 64; g = ground[y:y + 128, x:x + 256]; out.add(g[..., :3], g[..., 3] * tile, np.zeros((128, 256)), -124, 0)
        for x in (0, 256): out.add(body[:, x:x + 256, :3], body[:, x:x + 256, 3], cc[:, x:x + 256], -124, -NORTH - 64)
    out.write(target)
def ships(folder, target):
    corner = ((-3, -3), (-16, -3), (-3, -3), (-3, -16), (-3, -3), (-16, -3), (-3, -3), (-3, -16)); out = File()      # the northern corner of the box of a ship, by its direction, see Ship::UpdateDeltaXY(): there the game draws the picture
    for name in ('cargo', 'tanker', 'ferry', 'hovercraft'):
        for d in range(9):
            raw, mask = (load('%s/%s-%d@%s.png' % (folder, name, d, w)) for w in ('raw', 'cc')); h, w = raw.shape[:2]; a = raw[..., 3]
            if d < 8: x, y = corner[d]; out.add(raw[..., :3], a, mask[..., 0] * mask[..., 3], -w // 2 - (y - x) * 8, -h // 2 - (x + y) * 4); continue
            ys, xs = np.nonzero(a > .02); out.add(raw[..., :3], a, mask[..., 0] * mask[..., 3], 4 - int(xs.min() + xs.max()) // 2, 12 - int(ys.min() + ys.max()) // 2)      # in the windows its middle lies where that of the old picture lay
    out.write(target)
def tree(path):
    """One tree in the largest size of the game. Its shadow becomes as light as those of the CZTR tree set, and what the sky alone darkens around it goes away."""
    q = load(path); h, w = q.shape[:2]; a = q[..., 3:]; f = lambda v: v.reshape(h // 2, 2, w // 2, 2, -1).mean((1, 3)); c = f(q[..., :3] * a); a = f(a); c /= np.maximum(a, 1e-6); shade = np.clip((.055 - c.max(2, keepdims=True)) / .05, 0, 1)
    c = np.clip(c, 0, 1) ** .92      # as light as the CZTR trees
    return c * (1 - shade) + np.array((.03, .045, .015)) * shade, (a * (1 - shade) + np.clip((a - .11) / .89, 0, 1) * .78 * shade)[..., 0]
def trees(folder, target):
    import ast, os, re; text = open(os.path.join(os.path.dirname(os.path.abspath(__file__)), 'trees.py')).read(); foot = ast.literal_eval(re.search(r'^FOOT = (\(.*?\))', text, re.M)[1]); cold, hot = (re.findall(r"^    \('([a-z-]+)', ", text[text.index(name + ' = ['):].split('\n]')[0], re.M) for name in ('COLD', 'HOT')); out = File()
    for name in cold + [n + '-snow' for n in cold] + hot:
        for d in range(10): rgb, a = tree('%s/%s-%d.png' % (folder, name, d)); ys, xs = np.nonzero(a > .012); a[a <= .012] = 0; y0, y1, x0, x1 = ys.min(), ys.max() + 1, xs.min(), xs.max() + 1; out.add(rgb[y0:y1, x0:x1], a[y0:y1, x0:x1], np.zeros((y1 - y0, x1 - x0)), int(x0) - foot[0] + 8, int(y0) - foot[1] + 16)      # where the foot of the CZTR trees stands
    out.write(target)
if __name__ == '__main__': {'headquarters': headquarters, 'ships': ships, 'trees': trees}[sys.argv[1]](*sys.argv[2:4])

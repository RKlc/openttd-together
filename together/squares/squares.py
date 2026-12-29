#!/usr/bin/env python3
"""Draws the squares that the zoning marks the map with, the inner one and the outer one, and packs them into media/baseset/zoning_squares.grf.

    python3 squares.py <the new file>          with numpy and Pillow

Both have a picture for each slope, and one for each half of a square that has a foundation under one half. They are equally thin, so they differ only by their place and their colour.
A picture has only one colour, which the game exchanges; its edges are soft, so it holds the colour as a mask, and beside it how solid each point is.
Every size of the map has pictures of its own: in the far ones the line is wider in proportion, or nothing would be left of it. One more is for whoever plays with 256 colours.
"""
import struct, sys
import numpy as np
from PIL import Image, ImageDraw

LINE = 0.42                                # width of a line, in 16ths of a square
THIN = 0.95                                # but no line is thinner than this, in points of the screen
OUTER, INNER, INNER_FAR = 0.3, 2.3, 1.4    # how far the squares lie inside the border; the last one in the far sizes, where the lines are wider
SOLID = 0.96                               # how much of the ground a line hides
MASK, FULL = 13, 128                       # the colour that the recolouring exchanges, the same as in the outer square of the base graphics, and its own brightness
SIZES = ((1, 4), (2, 2), (0, 1), (3, 0.5), (4, 0.25), (5, 0.125))      # the numbers for the sizes in the file, and how large they are
FINE = 8                                   # each point of a picture is looked at so many times in each direction
SIG = b"\x00\x00GRF\x82\r\n\x1a\n"

# ---- the shape of the ground: x runs to the lower left, y to the lower right, both from 0 at the upper corner to 16; the result is the height in points of the normal size
def up(corner): return {"N": lambda x, y: max(0, 16 - x - y) / 2, "S": lambda x, y: max(0, x + y - 16) / 2, "E": lambda x, y: max(0, y - x) / 2, "W": lambda x, y: max(0, x - y) / 2}[corner]
def all_but(corner): f = up(corner); return lambda x, y: 8 - f(x, y)
def both(a, b): f, g = up(a), up(b); return lambda x, y: f(x, y) + g(x, y)
FLAT = lambda x, y: 0
SLOPES = [FLAT, up("W"), up("S"), lambda x, y: x / 2, up("E"), both("E", "W"), lambda x, y: y / 2, all_but("N"), up("N"), lambda x, y: (16 - y) / 2, both("N", "S"), all_but("E"),
          lambda x, y: (16 - x) / 2, all_but("S"), all_but("W"),
          lambda x, y: (32 - x - y) / 2, lambda x, y: (x + y) / 2, lambda x, y: (16 + x - y) / 2, lambda x, y: (16 + y - x) / 2]      # in the order of the game: the last four are the steep ones, N, S, W, E
CORNERS = "WSEN"                                                                                                                        # the halves: first those of flat ground, then those that go down to the corner, the lower ones of a steep slope, then those that go up to it
HALVES = [(c, FLAT) for c in CORNERS] + [(c, all_but(c)) for c in CORNERS] + [(c, up(c)) for c in CORNERS]

def outline(half, d):
    """The square, or the triangle of a half, d inside its border. The long side of a half lies as far inside on the screen as the others."""
    if half is None: return [(d, d), (d, 16 - d), (16 - d, 16 - d), (16 - d, d)]
    ns, ew = d * 0.4472, d * 0.8944      # across the long side that stands upright on the screen, and across the one that lies
    return {"W": [(d + ns, d), (16 - d, 16 - d - ns), (16 - d, d)], "E": [(d, d + ns), (d, 16 - d), (16 - d - ns, 16 - d)],
            "N": [(d, d), (d, 16 - ew - d), (16 - ew - d, d)], "S": [(ew + d, 16 - d), (16 - d, 16 - d), (16 - d, ew + d)]}[half]
def path(corners, height, scale, left, top):
    """The same border on the ground and on the screen, in points of the fine picture."""
    out = []
    for (x0, y0), (x1, y1) in zip(corners, corners[1:] + corners[:1]):
        for i in range(64): t = i / 64; x, y = x0 + (x1 - x0) * t, y0 + (y1 - y0) * t; out.append((((y - x) * 2 + 1 - left) * scale * FINE, ((x + y) - height(x, y) - top) * scale * FINE))
    return out
def draw(half, height, scale, start):
    """-> its points (red, green, blue, how solid, mask), and where its upper left corner lies from the upper corner of the square, whose own height is 7 points above the ground that is drawn."""
    left, top, w, h = -32, -20, int(64 * scale + 0.999), int(60 * scale + 0.999); a = INNER_FAR if start == INNER and scale < 0.5 else start; b = a + max(LINE, THIN / (0.8944 * scale))
    im = Image.new("L", (w * FINE, h * FINE), 0); d = ImageDraw.Draw(im); d.polygon(path(outline(half, a), height, scale, left, top), fill=255)
    if b < (7.5 if half is None else 4.2): d.polygon(path(outline(half, b), height, scale, left, top), fill=0)
    solid = np.asarray(im, float).reshape(h, FINE, w, FINE).mean((1, 3)) / 255 * SOLID; on = solid > 1 / 255
    out = np.zeros((h, w, 5), np.uint8); out[..., :3][on] = FULL; out[..., 3] = np.round(solid * 255); out[..., 4][on] = MASK; out[~on] = 0
    ys, xs = np.nonzero(on); y0, y1, x0, x1 = ys.min(), ys.max() + 1, xs.min(), xs.max() + 1
    return out[y0:y1, x0:x1], round(left * scale) + int(x0), round((top + 7) * scale) + int(y0)
def small(half, height, start): a, x, y = draw(half, height, 1, start); return np.where(a[..., 3] > 110, MASK, 0).astype(np.uint8), x, y

# ---- the file
def runs(a):
    """Only the points that are not transparent, row by row."""
    h, w, n = a.shape; body, starts = bytearray(), []
    for r in range(h):
        starts.append(len(body)); on = a[r, :, -1] > 0; x, row = 0, []
        while x < w:
            if not on[x]: x += 1; continue
            e = x
            while e < w and on[e] and e - x < 127: e += 1
            row.append((x, e)); x = e
        for i, (x, e) in enumerate(row or [(0, 0)]): body += bytes([(e - x) | (0x80 if i + 1 >= len(row) else 0), x]) + a[r, x:e].tobytes()
    wide = h * 2 + len(body) > 65536; table = h * (4 if wide else 2)
    return b"".join(struct.pack("<I" if wide else "<H", table + s) for s in starts) + bytes(body)
def literal(raw): return b"".join(bytes([len(raw[k:k + 128]) & 127]) + raw[k:k + 128] for k in range(0, len(raw), 128))      # not compressed any further: the zip does that better
def picture(number, zoom, kind, a, x, y):
    raw = runs(a if a.ndim == 3 else a[..., None]); body = struct.pack("<BBHHhhI", kind | 8, zoom, a.shape[0], a.shape[1], x, y, len(raw)) + literal(raw); return struct.pack("<II", number, len(body)) + body
def main(target):
    data, places, number = [], [], 0
    for start in (INNER, OUTER):                      # the order is that of the program, src/table/sprites.h
        for half, height in [(None, f) for f in SLOPES] + HALVES:
            number += 1; data.append(struct.pack("<IBI", 4, 0xFD, number)); places.append(picture(number, 0, 4, *small(half, height, start)))
            for zoom, scale in SIZES: places.append(picture(number, zoom, 7, *draw(half, height, scale, start)))
    body = b"".join(data) + struct.pack("<I", 0); open(target, "wb").write(SIG + struct.pack("<IB", len(body) + 1, 0) + body + b"".join(places) + struct.pack("<I", 0))
    print(target, len(SLOPES), "slopes and", len(HALVES), "halves, each for the inner and the outer square")
if __name__ == "__main__": main(sys.argv[1])

#!/usr/bin/env python3
"""The end of the hall that two graphics sets of the CZTR Team build together, out of nothing but the pictures of one of them:

    uv run --with pillow --with numpy python3 hall_end.py <CZTR_Rails.grf, version 2.2.4> <out/CZTR_Rails_hall_end.grf>

CZTR Rails draws the hall for trains as one long building over two tiles and shows of it, for a depot, the half with the gate. CZTR Rail addons has the other half as
an object, "Prague South Depot", which was made to stand behind a gate that faces the viewer. Behind a gate that faces away it stands in front, and there the building
is cut open, right through a skylight. For that place the program draws these two pictures instead of the object's (src/whole_depot.cpp): the half of the building with
its gate towards the viewer, and where the gate was, the long wall of the building seen the other way round.

The order in the file is that of the two views of the object: the building that runs from north-east to south-west, then the one from north-west to south-east.
Everything here is in pixels of the largest size, measured from the upper corner of the tile (0, 0); the tile is (0,0) (128,64) (0,128) (-128,64).
"""
import hashlib, struct, sys
import numpy as np
SET, SIG = "481fc51ba37508dd84164f5f9d0306b8", b"\x00\x00GRF\x82\r\n\x1a\n"      # the fingerprint by which the game knows CZTR Rails 2.2.4: that of the part with the data
FIRST = 1999                                                                     # the first picture of the hall in the set
GATE = {"SW": (3, 2, 13), "SE": (1, 13, 2)}                                      # the half with the gate towards the viewer: its number from there, its place in the tile (src/table/track_land.h)
OBJECT = (6, 12)                                                                 # the place of the object's own picture in the tile
S = 480; O = (240, 220); Y, X = np.mgrid[0:S, 0:S]; X = X - O[0]; Y = Y - O[1]    # every picture on a sheet of its own, the corner of the tile at O
corner = lambda place: ((place[1] - place[0]) * 8, (place[1] + place[0]) * 4)      # where that place in the tile is, in pixels

def unpack(raw, q, full):
    out = bytearray()
    while len(out) < full:
        c = raw[q]; q += 1
        if c < 0x80: n = c or 0x80; out += raw[q:q + n]; q += n
        else:
            o = ((c & 7) << 8) | raw[q]; q += 1; n = 32 - (c >> 3)
            for _ in range(n): out.append(out[-o])
    return out
def largest(raw, number):
    """a picture of a version 2 graphics set in its largest size: its colours, and the place of its upper left corner"""
    p = 14 + struct.unpack_from("<I", raw, 10)[0]; best = None
    while True:
        k = struct.unpack_from("<I", raw, p)[0]
        if k == 0: return best
        n = struct.unpack_from("<I", raw, p + 4)[0]; q = p + 8; p += 8 + n; t = raw[q]
        if k != number or t == 0xff: continue
        _, h, w, x, y = struct.unpack_from("<BHHhh", raw, q + 1); q += 10; bpp = (3 if t & 1 else 0) + (1 if t & 2 else 0) + (1 if t & 4 else 0)
        if t & 3 != 3 or best is not None and best[0].shape[1] >= w: continue
        a = np.zeros((h, w, bpp), np.uint8)
        if t & 8:                                                                # only the points that are not transparent, row by row
            full = struct.unpack_from("<I", raw, q)[0]; d = unpack(raw, q + 4, full); wide = full > 65536
            for r in range(h):
                o = struct.unpack_from("<I" if wide else "<H", d, r * (4 if wide else 2))[0]
                while True:
                    if w > 256: c, skip = struct.unpack_from("<HH", d, o); o += 4; last = c & 0x8000; c &= 0x7fff
                    else: c, skip = d[o], d[o + 1]; o += 2; last = c & 0x80; c &= 0x7f
                    a[r, skip:skip + c] = np.frombuffer(d, np.uint8, c * bpp, o).reshape(c, bpp); o += c * bpp
                    if last: break
        else: a = np.frombuffer(bytes(unpack(raw, q, w * h * bpp)), np.uint8).reshape(h, w, bpp)
        best = (a[..., :4].copy(), x, y)
def sheet(raw, way):
    number, *place = GATE[way]; a, x, y = largest(raw, FIRST + number); out = np.zeros((S, S, 4), np.uint8); cx, cy = corner(place); x += O[0] + cx; y += O[1] + cy; out[y:y + a.shape[0], x:x + a.shape[1]] = a; return out
def closed(front, side, s):
    """front: the half with the gate; side: the building the other way round, whose long wall stands where the gate is; s: 1 or -1, to which side the gate looks"""
    x = X * s; wide = x[(front[..., 3] > 200) & (x > 60)].max()                   # where the building ends on that side
    out = np.where(((x > 3) & (Y + .5 * x > 45))[..., None], np.where((x <= wide)[..., None], side, 0), front).astype(np.uint8)
    out[(x > wide - 4) & (Y + .5 * x < 47) & (Y - .5 * x < -83)] = 0; return out
def entry(i, zoom, kind, a, x, y):                                               # not compressed: the zip does that better
    h, w = a.shape[:2]; raw = a.tobytes(); packed = b"".join(bytes([len(raw[k:k + 128]) & 127]) + raw[k:k + 128] for k in range(0, len(raw), 128)); body = struct.pack("<BBHHhh", kind, zoom, h, w, x, y) + packed; return struct.pack("<II", i, len(body)) + body
def write(path, pictures):
    data, pics = b"", b""; cx, cy = corner(OBJECT)
    for i, a in enumerate(pictures, 1):
        ys, xs = np.nonzero(a[..., 3]); y0, y1, x0, x1 = ys.min(), ys.max() + 1, xs.min(), xs.max() + 1; a = a[y0:y1, x0:x1].copy(); a[a[..., 3] == 0] = 0
        data += struct.pack("<IBI", 4, 0xFD, i); pics += entry(i, 0, 4, np.zeros((1, 1), np.uint8), 0, 0)      # nothing for the way of drawing with 256 colours, as in the set
        pics += entry(i, 1, 3, a, int(x0) - O[0] - cx, int(y0) - O[1] - cy)                                     # 1: four times as large as the normal size
    data += struct.pack("<I", 0); open(path, "wb").write(SIG + struct.pack("<IB", len(data) + 1, 0) + data + pics + struct.pack("<I", 0))
if __name__ == "__main__":
    raw = open(sys.argv[1], "rb").read(); found = hashlib.md5(raw[:14 + struct.unpack("<I", raw[10:14])[0]]).hexdigest()
    if found != SET: sys.exit("this is another version of CZTR Rails: %s instead of %s" % (found, SET))
    sw, se = sheet(raw, "SW"), sheet(raw, "SE"); write(sys.argv[2], [closed(sw, se, -1), closed(se, sw, 1)]); print(sys.argv[2], "2 pictures")

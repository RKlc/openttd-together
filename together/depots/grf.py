"""Reads pictures out of a graphics set (container version 2) and writes small files that the program loads by itself.

Everything is in pixels of the largest size, four times as large as the normal one. A sheet is a picture of S x S points with the upper corner of the tile at O; the tile itself is
(0,0) (128,64) (0,128) (-128,64). A point has five values: red, green, blue, how solid it is, and the number of the colour in the palette of the game, which is 0 except where the
colours of the company go."""
import hashlib, struct, sys
import numpy as np
SIG = b"\x00\x00GRF\x82\r\n\x1a\n"
S, O = 480, (240, 220)
Y, X = np.mgrid[0:S, 0:S]; X = X - O[0]; Y = Y - O[1]
PLACES = {"SE": ((2, 2), (13, 2)), "SW": ((2, 2), (2, 13)), "NE": ((2, 13),), "NW": ((13, 2),)}      # where the pictures of a depot stand in the tile (src/table/track_land.h): those behind the train, then those before it
ORDER = (("SE", 0), ("SE", 1), ("SW", 0), ("SW", 1), ("NE", 0), ("NW", 0))                          # and how they follow each other in a set
def corner(place): return (place[1] - place[0]) * 8, (place[1] + place[0]) * 4                       # where that place is, in pixels from the corner of the tile

def unpack(raw, q, full):
    out = bytearray()
    while len(out) < full:
        c = raw[q]; q += 1
        if c < 0x80: n = c or 0x80; out += raw[q:q + n]; q += n; continue
        o = ((c & 7) << 8) | raw[q]; q += 1; n = 32 - (c >> 3)
        if o >= n: start = len(out) - o; out += out[start:start + n]
        else:
            for _ in range(n): out.append(out[-o])
    return out

class Set:
    """A graphics set. Its fingerprint is the one by which the game knows it: that of the part with the data."""
    def __init__(self, path, fingerprint=None):
        self.raw = raw = open(path, "rb").read(); end = 14 + struct.unpack_from("<I", raw, 10)[0]
        if raw[:10] != SIG: sys.exit(path + " is not a graphics set of version 2")
        found = hashlib.md5(raw[:end]).hexdigest()
        if fingerprint not in (None, found): sys.exit("%s is another version: %s instead of %s" % (path, found, fingerprint))
        self.numbers, i = [], 15                                      # entry of the data -> number of its picture
        while True:
            n = struct.unpack_from("<I", raw, i)[0]
            if n == 0: break
            self.numbers.append(struct.unpack_from("<I", raw, i + 5)[0] if raw[i + 4] == 0xFD else None); i += 5 + n
        self.places, p = {}, end
        while struct.unpack_from("<I", raw, p)[0] != 0: k, n = struct.unpack_from("<II", raw, p); self.places.setdefault(k, []).append(p + 8); p += 8 + n
    def picture(self, number):
        """The largest one in full colours: its points, and the place of its upper left corner."""
        raw, best = self.raw, None
        for q in self.places[number]:
            t = raw[q]
            if t == 0xFF or t & 3 != 3: continue
            _, h, w, x, y = struct.unpack_from("<BHHhh", raw, q + 1); q += 10; bpp = 5 if t & 4 else 4
            if best is not None and best[0].shape[1] >= w: continue
            a = np.zeros((h, w, bpp), np.uint8)
            if t & 8:                                                 # only the points that are not transparent, row by row
                full = struct.unpack_from("<I", raw, q)[0]; d = unpack(raw, q + 4, full); wide = full > 65536
                for r in range(h):
                    o = struct.unpack_from("<I" if wide else "<H", d, r * (4 if wide else 2))[0]
                    while True:
                        if w > 256: c, skip = struct.unpack_from("<HH", d, o); o += 4; last = c & 0x8000; c &= 0x7FFF
                        else: c, skip = d[o], d[o + 1]; o += 2; last = c & 0x80; c &= 0x7F
                        a[r, skip:skip + c] = np.frombuffer(d, np.uint8, c * bpp, o).reshape(c, bpp); o += c * bpp
                        if last: break
            else: a = np.frombuffer(bytes(unpack(raw, q, w * h * bpp)), np.uint8).reshape(h, w, bpp)
            best = np.concatenate([a, np.zeros((h, w, 5 - bpp), np.uint8)], 2), x, y
        return best
    def sheet(self, number, place):
        a, x, y = self.picture(number); out = np.zeros((S, S, 5), np.uint8); cx, cy = corner(place); x += O[0] + cx; y += O[1] + cy; out[y:y + a.shape[0], x:x + a.shape[1]] = a; return out
    def depot(self, first, step=1):
        """The six pictures of a depot: {way of the gate: [behind the train, before it]}."""
        out = {way: [] for way in PLACES}
        for i, (way, n) in enumerate(ORDER): out[way].append(self.sheet(first + i * step, PLACES[way][n]))
        return out

def entry(i, zoom, kind, a, x, y):                                    # not compressed: the zip does that better
    h, w = a.shape[:2]; raw = a.tobytes(); packed = b"".join(bytes([len(raw[k:k + 128]) & 127]) + raw[k:k + 128] for k in range(0, len(raw), 128)); body = struct.pack("<BBHHhh", kind, zoom, h, w, x, y) + packed; return struct.pack("<II", i, len(body)) + body
def write(path, sheets):
    """sheets: [(sheet, its place in the tile)]"""
    data, pics = b"", b""
    for i, (a, place) in enumerate(sheets, 1):
        ys, xs = np.nonzero(a[..., 3]); y0, y1, x0, x1 = ys.min(), ys.max() + 1, xs.min(), xs.max() + 1; cx, cy = corner(place); a = a[y0:y1, x0:x1].copy(); a[a[..., 3] == 0] = 0; colours = a[..., 4].any()
        data += struct.pack("<IBI", 4, 0xFD, i); pics += entry(i, 0, 4, np.zeros((1, 1), np.uint8), 0, 0)      # nothing for the way of drawing with 256 colours, as in the sets of the CZTR Team
        pics += entry(i, 1, 7 if colours else 3, a if colours else a[..., :4], int(x0) - O[0] - cx, int(y0) - O[1] - cy)      # 1: four times as large as the normal size
    data += struct.pack("<I", 0); open(path, "wb").write(SIG + struct.pack("<IB", len(data) + 1, 0) + data + pics + struct.pack("<I", 0)); print(path, len(sheets), "pictures")

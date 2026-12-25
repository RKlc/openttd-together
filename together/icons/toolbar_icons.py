#!/usr/bin/env python3
"""Packs the icons for the program itself: toolbar_icons.py <folder of the icons> <out/toolbar_icons.grf> [all <folder of the worlds> [<sign, smallest>...<largest>]]

Without all: the 38 of the ribbon and its menus, as in package 3. With all: also those of the main menu, the menus and the tools.

The program (src/toolbar_icons.cpp) expects all icons in the smallest size, then all in the next one, and so on, each drawn for exactly
that size; then the sign, all icons once more for small buttons, the marks (marks.py) and the pointers (pointers.py) in the same way, the four worlds for a new game, and the vehicles behind the names of stations (plates.py). The order of the names and the sizes stand there too: change both together. Every
picture goes in exactly as it was drawn.
"""
import struct, sys
import numpy as np
from PIL import Image
from order import ORDER, MORE, SIZES
SMALL = 16                                           # as in header.py
NAMES = ORDER + MORE
def packed(raw): return b"".join(bytes([len(raw[i:i + 128]) & 127]) + raw[i:i + 128] for i in range(0, len(raw), 128))      # not compressed at all: the zip does that better
def pixels(path, size):
    a = np.array(Image.open(path).convert("RGBA")).astype(int); assert a.shape in ((size, size, 4), (size, 2 * size, 4)), path
    a[a[..., 3] == 0] = 0; return a.astype(np.uint8).tobytes()
def names(which): from_header = __import__("header"); return from_header.NAMES if which == "all" else NAMES
def drawn(which, i, size): from_header = __import__("header"); return which != "all" or i < len(from_header.LARGE) or size <= from_header.MOST
def main(folder, out, which="", worlds="", *signs):
    data, pics, todo = b"", b"", names(which)
    for i, (size, name) in enumerate(((s, n) for s in SIZES for n in todo), 1):
        if not drawn(which, (i - 1) % len(todo), size):                          # one empty pixel keeps the place
            body = struct.pack("<BBHHhh", 3, 0, 1, 1, 0, 0) + packed(bytes(4)); data += struct.pack("<IBI", 4, 0xFD, i); pics += struct.pack("<II", i, len(body)) + body; continue
        raw = pixels("%s/%s-%d.png" % (folder, name, size), size); body = struct.pack("<BBHHhh", 3, 0, size, len(raw) // size // 4, 0, 0) + packed(raw)      # 32 bits, normal zoom, no offsets
        data += struct.pack("<IBI", 4, 0xFD, i); pics += struct.pack("<II", i, len(body)) + body
    for path in signs:                                                             # the sign over the main menu, from the smallest to the largest
        im = Image.open(path).convert("RGBA"); a = np.array(im); a[a[..., 3] == 0] = 0; i += 1; body = struct.pack("<BBHHhh", 3, 0, im.height, im.width, 0, 0) + packed(a.astype(np.uint8).tobytes()); data += struct.pack("<IBI", 4, 0xFD, i); pics += struct.pack("<II", i, len(body)) + body
    if which == "all":                                                             # the icons for small buttons, then the marks, without the room around them
        from marks import MARKS, MARK_SIZES, draw
        from multiprocessing import Pool
        with Pool(4) as p: marks = p.starmap(draw, [(m, s) for s in MARK_SIZES for m in MARKS], 8)
        from pointers import POINTERS, SCALES, draw as pointer
        world = [Image.open("%s/%s.png" % (worlds, w)).convert("RGBA").resize((354, 243), Image.LANCZOS) for w in ("temperate", "arctic", "tropic", "toyland")]; [w.putalpha(255) for w in world]      # the program makes smaller ones of them
        from plates import VEHICLES, layers
        vehicles = [Image.merge("RGBA", [Image.new("L", m.size, 0)] * 3 + [m]) for s in SCALES for v in VEHICLES for m in layers(v, s)]      # shapes only: the program gives them the colour of a company
        for im in [Image.open("%s/%s-%d.png" % (folder, n, SMALL)).convert("RGBA") for n in todo] + [m.crop(m.getbbox()) for m in marks] + [pointer(n, s) for s in SCALES for n in POINTERS] + world + vehicles:
            a = np.array(im); a[a[..., 3] == 0] = 0; i += 1; body = struct.pack("<BBHHhh", 3, 0, a.shape[0], a.shape[1], 0, 0) + packed(a.astype(np.uint8).tobytes()); data += struct.pack("<IBI", 4, 0xFD, i); pics += struct.pack("<II", i, len(body)) + body
    data += struct.pack("<I", 0); open(out, "wb").write(b"\0\0GRF\x82\r\n\x1a\n" + struct.pack("<IB", len(data) + 1, 0) + data + pics + struct.pack("<I", 0)); print(out, len(todo), "icons in", len(SIZES), "sizes")
if __name__ == "__main__": main(*sys.argv[1:])

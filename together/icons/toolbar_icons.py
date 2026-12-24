#!/usr/bin/env python3
"""Packs the icons for the program itself: toolbar_icons.py <folder of the icons> <out/toolbar_icons.grf> [all [<sign, smallest>...<largest>]]

Without all: the 38 of the ribbon and its menus, as in package 3. With all: also those of the main menu, the menus and the tools.

The program (src/toolbar_icons.cpp) expects all icons in the smallest size, then all in the next one, and so on, each drawn for exactly
that size. The order of the names and the sizes stand there too: change both together. The icons of 40 pixels keep every bit, they are
the ones the style was chosen from; in the other sizes the colours are rounded to steps of 4, which nobody sees, so that the zip stays small.
"""
import struct, sys
import numpy as np
from PIL import Image
from grf import packed
from order import ORDER, MORE, SIZES
NAMES = ORDER + MORE
def pixels(path, size, step):
    a = np.array(Image.open(path).convert("RGBA")).astype(int); assert a.shape in ((size, size, 4), (size, 2 * size, 4)), path
    if step > 1: full = a[..., 3] == 255; a = np.clip((a + step // 2) // step * step, 0, 255); a[full, 3] = 255
    a[a[..., 3] == 0] = 0; return a.astype(np.uint8).tobytes()
def names(which): from_header = __import__("header"); return from_header.NAMES if which == "all" else NAMES
def drawn(which, i, size): from_header = __import__("header"); return which != "all" or i < len(from_header.LARGE) or size <= from_header.MOST
def main(folder, out, which="", *signs):
    data, pics, todo = b"", b"", names(which)
    for i, (size, name) in enumerate(((s, n) for s in SIZES for n in todo), 1):
        if not drawn(which, (i - 1) % len(todo), size):                          # one empty pixel keeps the place
            body = struct.pack("<BBHHhh", 3, 0, 1, 1, 0, 0) + packed(bytes(4)); data += struct.pack("<IBI", 4, 0xFD, i); pics += struct.pack("<II", i, len(body)) + body; continue
        raw = pixels("%s/%s-%d.png" % (folder, name, size), size, 1 if size == 40 else 4); body = struct.pack("<BBHHhh", 3, 0, size, len(raw) // size // 4, 0, 0) + packed(raw)      # 32 bits, normal zoom, no offsets
        data += struct.pack("<IBI", 4, 0xFD, i); pics += struct.pack("<II", i, len(body)) + body
    for path in signs:                                                             # the sign over the main menu, from the smallest to the largest
        im = Image.open(path).convert("RGBA"); a = np.array(im).astype(int); full = a[..., 3] > 251; a = np.clip((a + 2) // 4 * 4, 0, 255); a[full, 3] = 255; a[a[..., 3] < 6] = 0; i += 1; body = struct.pack("<BBHHhh", 3, 0, im.height, im.width, 0, 0) + packed(a.astype(np.uint8).tobytes()); data += struct.pack("<IBI", 4, 0xFD, i); pics += struct.pack("<II", i, len(body)) + body
    data += struct.pack("<I", 0); open(out, "wb").write(b"\0\0GRF\x82\r\n\x1a\n" + struct.pack("<IB", len(data) + 1, 0) + data + pics + struct.pack("<I", 0)); print(out, len(todo), "icons in", len(SIZES), "sizes")
if __name__ == "__main__": main(*sys.argv[1:])

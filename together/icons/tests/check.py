#!/usr/bin/env python3
"""Looks at a picture of the running game and compares every button of the ribbon with the icon that belongs there, pixel by pixel.

    check.py <folder of the icons> <picture.png> [bigger]

Reckons by itself, not with the program's code, how wide the ribbon has to be on a screen of that size and where each button lies.
Story book and goals are grey when the game has none, with a dark dot on every second pixel; only the other pixels are compared then.
"""
import sys
import numpy as np
from PIL import Image
from order import ORDER
from toolbar_icons import SIZES, pixels
GAP = {"map", "finances", "trains", "zoom-in", "rail", "sound"}          # a gap stands before these buttons
def button(s): return s + 2 * (s // 20)
def width(s): return 32 * button(s) + 6 * button(s) // 4
def expected(W, H, bigger): return max([s for s in SIZES if s <= H // (12 if bigger else 20) and width(s) <= (W if bigger else W * 4 // 5)] or [20])
FLAT = {"rail", "road", "tram", "waterways"}                             # flat pieces of land, with room enough above and below them
def drawn(s, n=""): return s if n in FLAT else max(t for t in SIZES if t <= max(s * 9 // 10, 20))      # the others leave some room around them on their button
def places(W, s):                                                        # left edge of every button
    b, room = button(s), min(W, width(s)) - 33 * button(s); x = (W - min(W, width(s))) // 2; at = []; gaps = 6
    for n in ORDER:
        if n in GAP: add = room // gaps; x += add; room -= add; gaps -= 1
        at.append(x); x += b
    return at
def main(folder, picture, bigger=False):
    a = np.array(Image.open(picture).convert("RGB")).astype(int); H, W = a.shape[:2]; s = expected(W, H, bigger); b, bad = button(s), []
    if width(s) > W: return "%5d x %4d  the ribbon is split in two on a screen this small, not compared" % (W, H), None
    for n, x in zip(ORDER, places(W, s)):
        i_ = drawn(s, n); m = (b - i_) // 2
        icon = np.frombuffer(pixels("%s/%s-%d.png" % (folder, n, i_), i_, 1 if i_ == 40 else 4), np.uint8).reshape(i_, i_, 4).astype(float); al = icon[..., 3:] / 255; seen = a[m:m + i_, x + m:x + m + i_]; off = []
        for part in ([np.ones((i_, i_), bool)] if n not in ("story", "goal") else [np.add.outer(np.arange(i_), np.arange(i_)) % 2 == k for k in (0, 1)]):      # grey: one of the two halves shows the icon
            empty = part & (icon[..., 3] == 0); c, k = np.unique(seen[empty], axis=0, return_counts=True) if empty.any() else (None, None)            # the button itself, where the icon is empty
            if c is None: i = np.unravel_index(np.where(part, icon[..., 3], 999).argmin(), part.shape); face = (seen[i] - icon[i][:3] * al[i]) / (1 - al[i])      # an icon that fills it: reckoned from its thinnest spot
            else: face = c[k.argmax()]
            off.append(100 * (np.abs(seen - (icon[..., :3] * al + face * (1 - al))).max(2)[part] > 3).mean())
        if min(off) > 0: bad.append("%s %.1f %%" % (n, min(off)))
    left, right = places(W, s)[0], places(W, s)[-1] + b; edge = [i for i in (left - 1, right) if 0 <= i < W and (a[2:b - 2, i] == a[2:b - 2, (left + 2) if i < left else right - 3]).all()]
    line = "%5d x %4d  icons %3d, ribbon %4d x %3d, %2.0f %% of the width: %s" % (W, H, drawn(s), right - left, b, 100 * (right - left) / W, "33 buttons right" if not bad and not edge else "WRONG " + ", ".join(bad) + (" the edges" if edge else "")); return line, not bad and not edge
if __name__ == "__main__":
    line, right = main(sys.argv[1], sys.argv[2], "bigger" in sys.argv[3:]); print(line); sys.exit(right is False)

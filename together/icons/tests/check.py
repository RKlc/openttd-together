#!/usr/bin/env python3
"""Looks at a picture of the running game and compares every button of the ribbon with the icon that belongs there, pixel by pixel.

    check.py <folder of the icons> <picture.png> [bigger] [old]        old: the ribbon without the light look

Reckons by itself, not with the program's code, how wide the ribbon has to be on a screen of that size and where each button lies.
Story book and goals cannot be used when the game has none: they fade, or in the old look have a dark dot on every second pixel, and only the other pixels are compared then.
"""
import sys
import numpy as np
from PIL import Image
from order import RIBBON
from toolbar_icons import SIZES, pixels
GAP = {"map", "finances", "trains", "zoom-in", "rail", "news"}          # a gap stands before these buttons
def button(s): return s + 2 * (s // 20)
def width(s): return 32 * button(s) + 6 * button(s) // 4
def expected(W, H, bigger): return max([s for s in SIZES if s <= H // (12 if bigger else 20) and width(s) <= (W if bigger else W * 4 // 5)] or [20])
FLAT = {"rail", "road", "tram", "waterways"}                             # flat pieces of land, with room enough above and below them
def drawn(s, n=""): return s if n in FLAT else max(t for t in SIZES if t <= max(s * 9 // 10, 20))      # the others leave some room around them on their button
def margin(s):                                                           # left, top, right, bottom: the light ribbon has some room around the fields of its groups
    scale = s * 5; line = max(1, (10 * scale + 500) // 1000); hair = max(1, scale // 200); return 2 * line + hair, line + hair, 2 * line + hair, 2 * line + hair
def places(W, s, light=False):                                           # left edge of every button
    left, _, right, _ = margin(s) if light else (0, 0, 0, 0); full = min(W, width(s) + left + right); b, room = button(s), full - left - right - 33 * button(s); x = (W - full) // 2 + left; at = []; gaps = 6
    for n in RIBBON:
        if n in GAP: add = room // gaps; x += add; room -= add; gaps -= 1
        at.append(x); x += b
    return at
FADED = np.array([210, 213, 218])                                        # what lies over a button that cannot be used, and how much of it
def main(folder, picture, bigger=False, light=True):
    a = np.array(Image.open(picture).convert("RGB")).astype(int); H, W = a.shape[:2]; s = expected(W, H, bigger); b, bad = button(s), []; left_, top, right_, _ = margin(s) if light else (0, 0, 0, 0)
    if width(s) > W: return "%5d x %4d  the ribbon is split in two on a screen this small, not compared" % (W, H), None
    for n, x in zip(RIBBON, places(W, s, light)):
        i_ = drawn(s, n); m = (b - i_) // 2
        icon = np.frombuffer(pixels("%s/%s-%d.png" % (folder, n, i_), i_), np.uint8).reshape(i_, i_, 4).astype(float); al = icon[..., 3:] / 255; seen = a[top + m:top + m + i_, x + m:x + m + i_]; off = []; unusable = n in ("story", "goal")
        for part in ([np.ones((i_, i_), bool)] if light or not unusable else [np.add.outer(np.arange(i_), np.arange(i_)) % 2 == k for k in (0, 1)]):      # grey: one of the two halves shows the icon
            empty = part & (icon[..., 3] == 0); c, k = np.unique(seen[empty], axis=0, return_counts=True) if empty.any() else (None, None)            # the button itself, where the icon is empty
            if c is None: i = np.unravel_index(np.where(part, icon[..., 3], 999).argmin(), part.shape); face = (seen[i] - icon[i][:3] * al[i]) / (1 - al[i])      # an icon that fills it: reckoned from its thinnest spot
            else: face = c[k.argmax()]
            ways = [icon[..., :3] * al + face * (1 - al)]
            if light and unusable: plain = (face - FADED * 150 / 255) * 255 / 105; w = icon[..., :3] * al + plain * (1 - al); ways.append(w + (FADED - w) * 150 / 255)
            line = np.zeros((i_, i_), bool); line[:, [0, 1, -2, -1]] = W < 1100      # on a narrow screen the line around a group of buttons runs through the outermost pixels of the icons
            if n in FLAT: outer = np.zeros((i_, i_), bool); e = i_ // 6 + 1; outer[:, :e] = outer[:, -e:] = True; line |= outer & (icon[..., 3] == 0); line[:, [0, -1]] = True      # these are as wide as the button, so the round field of their group begins where the icon is still empty, and the line around it runs below its outermost pixels
            off += [100 * ((np.abs(seen - w).max(2) > 4) & ~(line & light))[part].mean() for w in ways]
        if min(off) > (1.5 if light and W < 1100 else 0): bad.append("%s %.1f %%" % (n, min(off)))
    left, right = places(W, s, light)[0] - left_, places(W, s, light)[-1] + b + right_; edge = [i for i in (left - 1, right) if 0 <= i < W and (a[2:b - 2, i] == a[2:b - 2, (left + 2) if i < left else right - 3]).all()]
    line = "%5d x %4d  icons %3d, ribbon %4d x %3d, %2.0f %% of the width: %s" % (W, H, drawn(s), right - left, b, 100 * (right - left) / W, "33 buttons right" if not bad and not edge else "WRONG " + ", ".join(bad) + (" the edges" if edge else "")); return line, not bad and not edge
if __name__ == "__main__":
    line, right = main(sys.argv[1], sys.argv[2], "bigger" in sys.argv[3:], "old" not in sys.argv[3:]); print(line); sys.exit(right is False)

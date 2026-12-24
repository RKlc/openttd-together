#!/usr/bin/env python3
"""Chosen pictures of a graphics set as files, and one sheet of them.
pick.py <set.tar> <folder> <name> <number or from-to>...     each as <name>-<number>.png with its true size"""
import sys, os
from PIL import Image, ImageDraw
from sheets import load, sprite, best
tar, folder, name = sys.argv[1:4]; ids = []
for a in sys.argv[4:]: x = a.split("-"); ids += range(int(x[0]), int(x[-1]) + 1)
d, pics = load(tar); os.makedirs(folder, exist_ok=True); cells = []
for i in ids:
    if i not in pics or not best(pics, i): continue
    p, xo, yo, mask = sprite(d, best(pics, i)[2]); im = Image.fromarray(p, "RGBA"); im.save("%s/%s-%d.png" % (folder, name, i)); cells.append((i, im, bool(mask.any())))
cw = max(c[1].width for c in cells) + 6; ch = max(c[1].height for c in cells) + 16; cols = max(1, 1840 // cw); rows = -(-len(cells) // cols)
sh = Image.new("RGB", (cols * cw, rows * ch), (138, 138, 134)); g = ImageDraw.Draw(sh)
for k, (i, im, m) in enumerate(cells): x, y = k % cols * cw, k // cols * ch; sh.paste(im, (x + 3, y + 13), im); g.text((x + 3, y + 1), "%d %dx%d%s" % (i, im.width, im.height, " cc" if m else ""), fill=(255, 255, 0))
sh.save("%s/%s.jpg" % (folder, name), quality=90); print(name, len(cells), sh.size)

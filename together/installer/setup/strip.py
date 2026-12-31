#!/usr/bin/env python3
"""strip.py <folder of the source> <folder for the pictures>: makes the picture at the top of the setup file, the sign of the game over a piece of its world (ground.png, photographed in the game),
in the widths that the window has at 100, 125, 150, 175, 200 and 250 %. Needs Pillow and NumPy."""
import os, struct, sys
import numpy as np
from PIL import Image
source, out = sys.argv[1:3]
data = open(source + "/media/baseset/loading_screen.dat", "rb").read(); signs = []
for i in range(struct.unpack("<H", data[6:8])[0]):
    kind, size, _, width, height, _, start = struct.unpack("<HHHHHHI", data[8 + 16 * i:24 + 16 * i])
    if kind == 0 and size == 4: signs.append(Image.fromarray(np.frombuffer(data, np.uint8, width * height * 4, start).reshape(height, width, 4).copy(), "RGBA"))
sign = max(signs, key=lambda s: s.width); sign = sign.crop(sign.getbbox()); ground = Image.open(os.path.join(os.path.dirname(os.path.abspath(__file__)), "ground.png"))
for w in (579, 662, 828, 993, 1076, 1407):
    h = w * 270 // 1500; im = ground.resize((w, h), Image.LANCZOS).convert("RGBA"); sw = round(w * 0.66); sh = round(sign.height * sw / sign.width)
    im.alpha_composite(sign.resize((sw, sh), Image.LANCZOS), ((w - sw) // 2, (h - sh) // 2 - round(h * 0.03))); im.convert("RGB").save("%s/strip-%d.png" % (out, w), optimize=True)

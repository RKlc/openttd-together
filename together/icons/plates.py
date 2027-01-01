#!/usr/bin/env python3
"""Draws the vehicles that stand behind the name of a station: train, lorry, bus, aircraft, ship, and the sign for a part below the ground.   plates.py <out folder> [scale in % ...]

Each is two shapes, one in the colour of the company and one for the fine line around it, as masks: how much of each pixel they cover. The line lies
outside of the body of a vehicle, but inside of its wheels and its chimney, so that these do not get fat; windows stay open. The shapes are those of
the letters in font/symbols.py, a little changed for the line. One unit is a pixel at an interface size of 100 %, the letters stand on y = 0."""
import os, sys
import numpy as np
from PIL import Image, ImageChops, ImageDraw
sys.path.insert(0, os.path.join(os.path.dirname(os.path.abspath(__file__)), "font"))
import symbols as Y
disc, rect, rrect, poly, hole = Y.disc, Y.rect, Y.rrect, Y.poly, Y.hole
LINE, INSIDE = .5, .45                               # width of the line, outside of the body and inside of the wheels
W, H, TOP, LEFT, Q = 15, 12, 10, 2, 16               # units: the size of a picture without its margin of 2, the letters' line from above; and how many times larger it is drawn
# body, parts with the line inside, and the wheels: they grow out of the body without a line between the two
TRAIN = [rect(.9, 2.3, 10.2, 3.2), rrect(1, 3, 7, 6, .6), rect(7, 3, 10, 7.6), rect(6.6, 7.1, 10.4, 7.7), hole(7.9, 5, 9.2, 7.1)], [disc(2.4, 1.2, 1.2), disc(5.2, 1.2, 1.2), disc(8.5, 1.45, 1.45), poly((2.15, 5.6), (1.75, 8.1), (4.25, 8.1), (3.85, 5.6)), poly((0, .6), (.8, 2.6), (1.3, 2.6), (1.3, .6))], [(2.4, 1.2), (5.2, 1.2), (8.5, 1.45)]
LORRY = [rect(4.3, 2.2, 10, 7.7), poly((.7, 1.8), (.7, 3.9), (1.65, 6.4), (3.6, 6.4), (3.6, 1.8)), [0] + poly((1.35, 4), (2.9, 4), (2.9, 5.7), (2.05, 5.7)), rect(.7, 1.8, 10, 2.5)], [disc(2.5, 1.2, 1.2), disc(8.1, 1.2, 1.2)], [(2.5, 1.2), (8.1, 1.2)]
BUS = [rrect(.7, 1.8, 10.8, 7.7, .8)] + [hole(x, 4.4, x + 1.4, 6.5) for x in (1.45, 3.5, 5.55, 7.6)] + [hole(9.6, 3.3, 10.15, 6.5)], [disc(2.8, 1.2, 1.2), disc(8.4, 1.2, 1.2)], [(2.8, 1.2), (8.4, 1.2)]
BELOW = [rect(.6, 6.2, 9.8, 7.7), poly((3.9, 5.1), (3.9, 3.2), (1.9, 3.2), (5.2, .1), (8.5, 3.2), (6.5, 3.2), (6.5, 5.1))], [], []      # no vehicle: the surface and an arrow under it, for a station that has a part below the ground
VEHICLES = {"train": TRAIN, "lorry": LORRY, "bus": BUS, "ship": (Y.SHIP, [], []), "plane": (Y.PLANE, [], []), "below": BELOW}      # in the order of the program
def points(outline):                                 # the corners of an outline, its curves in short pieces
    out = []
    for e in outline:
        if e == 0: continue
        if e[0] == "l": out.append(e[1]); continue
        a, b, c, d = e[1:]; out += [tuple((1 - t) ** 3 * a[i] + 3 * (1 - t) ** 2 * t * b[i] + 3 * (1 - t) * t * t * c[i] + t ** 3 * d[i] for i in (0, 1)) for t in (j / 10 for j in range(11))]
    return out
class Sheet:                                         # s pixels for one unit
    def __init__(self, s): self.s = s; self.size = (round((W + 4) * s), round((H + 4) * s))
    def at(self, p): return [((x + LEFT) * self.s, (LEFT + TOP - y) * self.s) for x, y in p]
    def new(self): return Image.new("L", self.size, 0)
    def fill(self, shapes): im = self.new(); d = ImageDraw.Draw(im); [d.polygon(self.at(points(o)), fill=0 if o[0] == 0 else 255) for o in shapes]; return im
    def border(self, shape, r):                      # everything closer to its outline than r units
        im = self.new(); d = ImageDraw.Draw(im); p = self.at(points(shape)); r *= self.s; d.line(p + p[:2], fill=255, width=round(2 * r)); [d.ellipse((x - r, y - r, x + r, y + r), fill=255) for x, y in p]; return im
def layers(name, scale):                             # the colour and the line, 200 % is two pixels for a unit
    k = scale / 100; s = k * Q; sh = Sheet(s); body, parts, wheels = VEHICLES[name]; solid = [o for o in body if o[0] != 0]; a = sh.fill(body); full = sh.fill(solid); windows = ImageChops.subtract(full, a); add, cut = ImageChops.lighter, ImageChops.subtract
    line, colour, part, inner = full, a, sh.new(), sh.new()
    for o in solid: line = add(line, sh.border(o, LINE))
    for o in parts: part = add(part, sh.fill([o])); inner = add(inner, cut(sh.fill([o]), sh.border(o, INSIDE)))
    line = cut(add(line, part), windows); colour = add(colour, cut(inner, windows))
    if wheels: colour = add(colour, sh.fill([rect(x - r + INSIDE, r, x + r - INSIDE, 2.6) for x, r in wheels]))
    w, h = round(sh.size[0] / Q), round(sh.size[1] / Q); return tuple(im.resize((w * Q, h * Q)).resize((w, h), Image.BOX) for im in (colour, line))
if __name__ == "__main__":
    os.makedirs(sys.argv[1], exist_ok=True)
    for n in VEHICLES:
        for s in ([int(v) for v in sys.argv[2:]] or [100, 200]): c, l = layers(n, s); c.save(os.path.join(sys.argv[1], "%s-%d.png" % (n, s))); l.save(os.path.join(sys.argv[1], "%s-line-%d.png" % (n, s)))
    print(len(VEHICLES), "vehicles")

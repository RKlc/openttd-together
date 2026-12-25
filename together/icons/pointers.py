#!/usr/bin/env python3
"""Draws the mouse pointers: the golden arrow, the golden sign with an arrow at its corner that a tool lies on, and the arrow with an hourglass
over it for when the game is busy.   pointers.py <out folder> [scale in % ...]

A thin dark line, a light seam inside it, and plain gold. Everything is measured in points of the original at an interface size of 100 %, and
drawn for each scale on its own. The icon of the tool is laid on the sign by the program."""
import math, os, sys
import numpy as np
from PIL import Image, ImageDraw
DARK, SEAM, GOLD = (58, 44, 14), (255, 246, 216), ((255, 212, 60), (250, 190, 30))
RIM, SEAM_W = .45, .70                               # width of the dark line, half of it outside, and of the seam
ARROW = [(0, 0), (14.6, 0), (10.6, 4), (22.4, 15.8), (15.8, 22.4), (4, 10.6), (0, 14.6)], [[(0, 0), (14.6, 0), (0, 14.6)], [(10.6, 4), (22.4, 15.8), (15.8, 22.4), (4, 10.6)]]      # the outline, and what it consists of
SIGN = [(0, 0), (14.6, 0), (11, 3.6), (12.4, 5), (29, 5), (29, 30), (5, 30), (5, 12.4), (3.6, 11), (0, 14.6)], [[(0, 0), (14.6, 0), (0, 14.6)], [(5, 5), (29, 5), (29, 30), (5, 30)], [(11, 3.6), (12.4, 5), (5, 12.4), (3.6, 11)]]
def down(c, k):                                      # k times smaller, in linear light
    a = np.array(c).astype(float) / 255; a[..., :3] = a[..., :3] ** 2.2 * a[..., 3:]; a = a.reshape(c.height // k, k, c.width // k, k, 4).mean((1, 3)); al = a[..., 3:]; rgb = np.where(al > 0, a[..., :3] / np.maximum(al, 1e-6), 0) ** (1 / 2.2); return Image.fromarray((np.concatenate([rgb, al], 2) * 255).round().astype(np.uint8), "RGBA")
def shape(size, what, u, k=8):                       # u: pixels for one point
    out, fill = what; w, h = size[0] * k, size[1] * k; r = RIM * u * k; q = [(x * u * k + r, y * u * k + r) for x, y in out]; m = Image.new("L", (w, h), 0); [ImageDraw.Draw(m).polygon([(round(x * u * k + r), round(y * u * k + r)) for x, y in f], fill=255) for f in fill]
    x = np.linspace(0, 1, w)[None, :]; y = np.linspace(0, 1, h)[:, None]; t = np.clip((x + y) / 1.7, 0, 1)[..., None]; g = Image.fromarray((np.array(GOLD[0]) * (1 - t) + np.array(GOLD[1]) * t).round().astype(np.uint8), "RGB"); ImageDraw.Draw(g).line(q + q[:2], fill=SEAM, width=round(2 * (r + SEAM_W * u * k)), joint="curve")
    c = Image.new("RGBA", (w, h), (0, 0, 0, 0)); c.paste(g, (0, 0), m); o = Image.new("L", (w, h), 0); ImageDraw.Draw(o).line(q + q[:2], fill=255, width=max(1, round(2 * r)), joint="curve"); c.paste((*DARK, 255), (0, 0), o); return down(c, k)
def arrow(u): n = math.ceil(24.5 * u) + 1; return shape((n, n), ARROW, u)
def sign(u): return shape((math.ceil(31 * u) + 1, math.ceil(32 * u) + 1), SIGN, u)
def glass(u, bars=(176, 112, 58), sand=(250, 196, 60), body=(255, 252, 240), W=14.5, H=19.0, k=16):      # an hourglass with wooden ends
    s = u * k; im = Image.new("RGBA", (math.ceil(W * u) * k, math.ceil(H * u) * k), (0, 0, 0, 0)); d = ImageDraw.Draw(im); poly = lambda p, c: d.polygon([(x * s, y * s) for x, y in p], fill=c); bar = lambda x0, y0, x1, y1, r, c: d.rounded_rectangle([v * s for v in (x0, y0, x1, y1)], r * s, fill=c)
    c = W / 2; top, end = 2.9, H - 2.9; neck = H / 2; side = lambda g: [(c - 4.7 + g, top), (c - 4.7 + g, top + 2.2), (c - 3.6 + g, neck - 2.6), (c - .95 + g * .6, neck), (c - 3.6 + g, neck + 2.6), (c - 4.7 + g, end - 2.2), (c - 4.7 + g, end)]; whole = lambda g: side(g) + [(2 * c - x, y) for x, y in side(g)[::-1]]
    poly(whole(-.45), DARK); poly(whole(0), SEAM); poly(whole(.55), body); poly([(c - 3.55, neck - 2.9), (c + 3.55, neck - 2.9), (c + .5, neck - .1), (c - .5, neck - .1)], sand)
    d.line([(c * s, (neck - .2) * s), (c * s, (end - 1.6) * s)], fill=sand, width=max(1, round(.55 * s))); poly([(c - 4.05, end), (c - 4.05, end - 1.3), (c - 1.6, end - 3.1), (c + 1.6, end - 3.1), (c + 4.05, end - 1.3), (c + 4.05, end)], sand)
    for y in (.02, H - 3.1): bar(.3, y, W - .3, y + 3.05, 1.0, DARK); bar(.75, y + .45, W - .75, y + 2.6, .65, SEAM); bar(1.25, y + .95, W - 1.25, y + 2.1, .35, bars)
    return down(im, k)
def wait(u, at=(18.6, 17.8)):                        # the hourglass over the lower right of the arrow; nothing of the arrow is to be seen beside it
    a, o = arrow(u), glass(u); x, y = at; w = max(a.width, math.ceil(x * u + o.width / 2)); h = max(a.height, math.ceil(y * u + o.height / 2)); c = Image.new("RGBA", (w, h), (0, 0, 0, 0)); c.paste(a, (0, 0)); c.paste((0, 0, 0, 0), (round(x * u), max(0, round((y - 9.5) * u)), w, h)); c.alpha_composite(o, (max(0, round(x * u - o.width / 2)), max(0, round(y * u - o.height / 2)))); return c
POINTERS = {"arrow": arrow, "sign": sign, "wait": wait}
SCALES = [100, 125, 150, 175, 200, 250, 300, 400, 500]      # interface sizes in %
def draw(name, scale): return POINTERS[name](scale / 100)
if __name__ == "__main__":
    os.makedirs(sys.argv[1], exist_ok=True)
    for n in POINTERS:
        for s in ([int(v) for v in sys.argv[2:]] or SCALES): draw(n, s).save(os.path.join(sys.argv[1], "%s-%d.png" % (n, s)))
    print(len(POINTERS), "pointers")

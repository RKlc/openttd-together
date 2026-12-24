#!/usr/bin/env python3
"""Makes the icons of the second round in every size: menu_compose.py <drawings of the ribbon> <drawings of the menus> <out folder> <size>...

A mark (plus, clock, arrows) is laid over the lower right corner of a drawing, and the drawing is cut back a little around it."""
import os, sys
import numpy as np
from multiprocessing import Pool
from PIL import Image, ImageOps, ImageChops, ImageFilter
from compose import load, trim, shrink, soft, wide, icon
from menu_order import everything, WIDE, FLIPS
first, menus, out = sys.argv[1:4]; sizes = [int(x) for x in sys.argv[4:]]; os.makedirs(out, exist_ok=True)
def get(n): return trim(load(os.path.join(first, n[6:] + ".png") if n.startswith("first:") else os.path.join(menus, n + ".png")))
def fit(im, w, h): k = min(w / im.width, h / im.height); return im.resize((max(1, round(im.width * k)), max(1, round(im.height * k))), Image.LANCZOS)
def marked(base, mark):
    S = 440; c = Image.new("RGBA", (S, S), (0, 0, 0, 0)); b = fit(base, round(S * .93), round(S * .93)); c.paste(b, (0, max(0, min(round(S * .06), S - b.height)))); m = fit(mark, round(S * .56), round(S * .56)); at = (S - m.width, S - m.height)
    hole = Image.new("L", (S, S), 0); hole.paste(m.getchannel("A"), at); hole = hole.filter(ImageFilter.MaxFilter(21)).filter(ImageFilter.GaussianBlur(2)); c.putalpha(ImageChops.subtract(c.getchannel("A"), hole)); top = Image.new("RGBA", (S, S), (0, 0, 0, 0)); top.paste(m, at); return Image.alpha_composite(c, top)
def flip(i):
    im = load(os.path.join(menus, "bp-f.png"))
    if i >= 4:
        a = np.array(im).astype(float); lum = a[..., :3].mean(2, keepdims=True); blue = (a[..., 2:3] - a[..., 0:1]) > 30; a[..., :3] = np.where(blue, np.clip(a[..., 2:3] / 190 * np.array([[[236., 120, 16]]]), 0, 255), a[..., :3]); im = ImageOps.mirror(Image.fromarray(a.round().astype(np.uint8), "RGBA"))
    return trim(im.rotate(90 * (i % 4)))
def wide_icon(im, s):                                # as icon(), in a frame twice as wide as high
    sq = Image.new("RGBA", (im.width, im.width), (0, 0, 0, 0)); sq.paste(im, (0, (im.width - im.height) // 2)); big = icon_box(im, 2 * s, s); return big
def icon_box(im, w, h):
    import compose; k = min((w - 2) / im.width, (h - 2) / im.height); side = max(w, h); f = min((side - 2) / im.width, (side - 2) / im.height); a = icon(im, side, k / f); y = (side - h) // 2; return a.crop((0, y + (0 if h == side else 0), w, y + h))
SMALL = {'m-stop': .80, 'm-play': .90}                # plain and full: they would fill their buttons to the edge
def one(n):
    how = everything().get(n); im = flip(FLIPS.index(n)) if n in FLIPS else trim(marked(get(how[0]), get(how[1]))) if isinstance(how, tuple) else get(how); im.save(os.path.join(out, n + "-big.png"))
    for s in sizes: (icon_box(im, 2 * s, s) if n in WIDE else icon(im, s, SMALL.get(n, 1.0))).save(os.path.join(out, "%s-%d.png" % (n, s)))
    return n
if __name__ == "__main__":
    names = list(everything()) + FLIPS
    with Pool(int(os.environ.get("JOBS", 3))) as p: print(len(p.map(one, names)), "icons in", sizes)

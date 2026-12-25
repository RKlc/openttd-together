#!/usr/bin/env python3
"""Makes the icons of the menus, tools and windows in every size: menu_compose.py <drawings of the ribbon> <drawings of the menus> <out folder> <size>...

A mark (plus, clock, arrows) is laid over the lower right corner of a drawing, and the drawing is cut back a little around it. A drawing with
smoke is a pair of pictures, see compose.py."""
import os, sys
import numpy as np
from multiprocessing import Pool
from PIL import Image, ImageOps, ImageChops, ImageFilter
import compose
from compose import load, trim, icon, bright, flat, drawn, FIT
from menu_order import everything, WIDE, FLIPS, QUIET
first, menus, out = sys.argv[1:4]; sizes = [int(x) for x in sys.argv[4:]]; os.makedirs(out, exist_ok=True)
compose.cut = os.environ.get("PICK", os.path.join(os.path.dirname(os.path.abspath(first)), "pick"))      # what is cut out of a graphics set
def get(n):
    if n in ("first:engine", "first:industries"): return compose.CUT["trains" if n == "first:engine" else "industries"]()
    if n == "bus": return compose.vehicles()
    if n == "b-cross": return bright(trim(load(os.path.join(menus, n + ".png"))), 1.16, 1.12)
    return trim(load(os.path.join(first, n[6:] + ".png") if n.startswith("first:") else os.path.join(menus, n + ".png")))
def fit(im, w, h): k = min(w / im.width, h / im.height); return im.resize((max(1, round(im.width * k)), max(1, round(im.height * k))), Image.LANCZOS)
S = 440
def layer(im, at): c = Image.new("RGBA", (S, S), (0, 0, 0, 0)); c.paste(im, at); return c
def cut_back(c, mark, at, r):                        # nothing of the drawing closer to the mark than r
    hole = Image.new("L", (S, S), 0); hole.paste(mark.getchannel("A"), at); hole = hole.filter(ImageFilter.MaxFilter(r)).filter(ImageFilter.GaussianBlur(2)); c.putalpha(ImageChops.subtract(c.getchannel("A"), hole)); return c
def rimmed(im, r=8):                                 # with a dark rim of its own, as the red cross of the game has one
    c = Image.new("RGBA", (im.width + 2 * r, im.height + 2 * r), (0, 0, 0, 0)); a = Image.new("L", c.size, 0); a.paste(im.getchannel("A"), (r, r)); d = Image.new("RGBA", c.size, (26, 20, 20, 255)); d.putalpha(a.filter(ImageFilter.MaxFilter(2 * r + 1)).filter(ImageFilter.GaussianBlur(1))); t = Image.new("RGBA", c.size, (0, 0, 0, 0)); t.paste(im, (r, r)); return Image.alpha_composite(d, t)
LARGE = {"b-paint": .68, "b-level-amber": .64, "b-coin": .46}      # a mark that would not be seen for what it is, one that lies while its neighbours stand, and one that would hide a sign
def marked(base, mark, name="", quiet=False):
    """quiet: the drawing is a sign and smaller, with more room round the mark, so that the mark is what is seen first"""
    cross = name == "b-cross"; k = LARGE.get(name, .56); m = rimmed(fit(mark, round(S * k) - 16, round(S * k) - 16)) if cross else fit(mark, round(S * k), round(S * k)); at = (S - m.width, S - m.height)
    if isinstance(base, tuple):                      # a thing and its smoke keep their places
        a = np.maximum(np.array(base[0])[..., 3], np.where(np.array(base[1])[..., 3] > 70, 255, 0)); ys, xs = np.where(a > 24); box = (xs.min(), ys.min(), xs.max() + 1, ys.max() + 1); o, s = (fit(i.crop(box), round(S * .93), round(S * .93)) for i in base); top = (0, max(0, min(round(S * .06), S - o.height)))
        o, s = (cut_back(layer(i, top), m, at, 21) for i in (o, s)); return Image.alpha_composite(o, layer(m, at)), s
    b = fit(base, round(S * (.84 if quiet else .93)), round(S * (.84 if quiet else .93))); c = layer(b, (0, 0) if quiet else (0, max(0, min(round(S * .06), S - b.height))))
    return Image.alpha_composite(cut_back(c, m, at, 35 if quiet else 13 if cross else 21), layer(m, at))
def flip(i):
    im = load(os.path.join(menus, "bp-f.png"))
    if i >= 4:
        a = np.array(im).astype(float); lum = a[..., :3].mean(2, keepdims=True); blue = (a[..., 2:3] - a[..., 0:1]) > 30; a[..., :3] = np.where(blue, np.clip(a[..., 2:3] / 190 * np.array([[[236., 120, 16]]]), 0, 255), a[..., :3]); im = ImageOps.mirror(Image.fromarray(a.round().astype(np.uint8), "RGBA"))
    return trim(im.rotate(90 * (i % 4)))
def icon_box(im, w, h):                              # as icon(), in a frame that is wider than high
    k = min((w - 2) / im.width, (h - 2) / im.height); side = max(w, h); f = min((side - 2) / im.width, (side - 2) / im.height); a = icon(im, side, k / f); y = (side - h) // 2; return a.crop((0, y, w, y + h))
SMALL = {"m-stop": .80, "m-play": .90}               # plain and full: they would fill their buttons to the edge
ADS = {n: get(n).width for n in ("ad-1", "ad-2", "ad-3")}; SMALL |= {n: w / max(ADS.values()) for n, w in ADS.items()}      # the megaphone is as large in all three, only the waves grow
def big(n):
    if n in FLIPS: return flip(FLIPS.index(n))
    how = everything()[n]
    if not isinstance(how, tuple): return get(how)
    im = marked(get(how[0]), get(how[1]), how[1], how[0] in QUIET); return im if isinstance(im, tuple) else trim(im)
def one(n):
    im = big(n); trim(flat(im)).save(os.path.join(out, n + "-big.png"))
    for s in sizes: (icon_box(im, 2 * s, s) if n in WIDE else drawn(im, s, SMALL.get(n, FIT.get(n, 1.0)))).save(os.path.join(out, "%s-%d.png" % (n, s)))
    return n
if __name__ == "__main__":
    names = list(everything()) + FLIPS
    with Pool(int(os.environ.get("JOBS", 3))) as p: print(len(p.map(one, names)), "icons in", sizes)

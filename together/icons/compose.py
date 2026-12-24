#!/usr/bin/env python3
"""Makes the icons of the first style, "the game in the ribbon", in every size.

    compose.py <folder of the rendered drawings> <folder of the cut pictures> <out folder> <size>...

What is a thing of the game and may be used comes from the graphics sets of the CZTR family (CC-BY-SA 3.0 or GPL v2) or from our own
airport parts; the rest is drawn new (objects.py). Every size is made from the large picture, so the game never stretches one.
"""
import os, sys
import numpy as np
from PIL import Image, ImageChops, ImageDraw
new, cut, out = sys.argv[1:4]; sizes = [int(x) for x in sys.argv[4:]]; os.makedirs(out, exist_ok=True)
def load(p): return Image.open(p).convert("RGBA")
def clean(im):                                       # a vehicle without its shadow on the ground
    a = np.array(im); a[(a[..., 3] < 210) & (a[..., :3].max(2) < 60)] = 0; return Image.fromarray(a, "RGBA")
def trim(im): return im.crop(im.getchannel("A").point(lambda v: 255 if v > 24 else 0).getbbox())
def bright(im, k, sat=1.0):                          # lighter and stronger, because small pictures look darker and duller
    a = np.array(im).astype(float); c = a[..., :3] / 255; g = c.mean(2, keepdims=True); c = np.clip(g + (c - g) * sat, 0, 1) ** (1 / k); a[..., :3] = c * 255; return Image.fromarray(a.round().astype(np.uint8), "RGBA")
def put(base, im, x, y, w=None):
    if w: im = im.resize((round(w), round(im.height * w / im.width)), Image.LANCZOS)
    base.alpha_composite(im, (round(x), round(y))); return base
C = lambda n: load(os.path.join(cut, n + ".png"))

N = lambda n: load(os.path.join(new, n + ".png"))
def vehicles(): return bright(trim(clean(C("bus-841"))), 1.12, 1.15)
CUT = {"stations": lambda: N("station"), "trains": lambda: N("engine"), "vehicles": vehicles, "tram": lambda: N("tramway")}
from order import ORDER, MORE

def shrink(im, w, h):                                # to the size in linear light, with the edges weighed by how much covers them
    a = np.array(im).astype(np.float32) / 255; c = a[..., :3] ** 2.2 * a[..., 3:]; ch = [np.array(Image.fromarray(x).resize((w, h), Image.LANCZOS)) for x in (*np.moveaxis(c, 2, 0), a[..., 3])]; al = np.clip(ch[3], 0, 1); c = np.clip(np.stack(ch[:3], 2) / np.maximum(al, 1e-3)[..., None], 0, 1) ** (1 / 2.2); return np.dstack([c, al])
def soft(a, r):                                      # a soft blur of one layer, r pixels wide
    n = max(1, int(3 * r + .5)); k = np.exp(-.5 * (np.arange(-n, n + 1) / r) ** 2); k /= k.sum(); p = np.pad(a, n, mode="edge"); p = sum(w * p[i:i + a.shape[0]] for i, w in enumerate(k)); return sum(w * p[:, i:i + a.shape[1]] for i, w in enumerate(k))
def wide(a, r):                                      # everything grows by r pixels
    p = np.pad(a, r); return np.max([p[r + y:r + y + a.shape[0], r + x:r + x + a.shape[1]] for y in range(-r, r + 1) for x in range(-r, r + 1) if x * x + y * y <= r * r + 1], axis=0)
def icon(im, s, fit=1.0):
    im = trim(im); room = s - 2; k = min(room / im.width, room / im.height) * fit; w, h = max(1, round(im.width * k)), max(1, round(im.height * k)); p = shrink(im, w, h); b = np.zeros((s, s, 4)); x, y = (s - w) // 2, (s - h + 1) // 2; b[y:y + h, x:x + w] = p; al = b[..., 3]
    near = np.maximum(soft(al, .7), 1e-3); blur = np.stack([soft(b[..., i] * al, .7) / near for i in range(3)], 2); b[..., :3] = np.clip(b[..., :3] + .55 * (b[..., :3] - blur) * (al[..., None] > .5), 0, 1)      # crisp again after shrinking
    d = max(1, round(s / 40)); edge = soft(wide(al, d), .4 * s / 40) * .78; low = np.zeros((s, s)); low[d:, d:] = edge[:-d, :-d]; edge = np.maximum(edge, low * .6)[..., None]                                    # a dark rim, and a little shade to the lower right
    a = b[..., 3:]; o = a + edge * (1 - a); c = (b[..., :3] * a + np.array([.10, .105, .12]) * edge * (1 - a)) / np.maximum(o, 1e-3); return Image.fromarray((np.clip(np.dstack([c, o]), 0, 1) * 255).round().astype(np.uint8), "RGBA")
if __name__ == "__main__":
    big = {}
    for n in ORDER + MORE: big[n] = CUT[n]() if n in CUT else load(os.path.join(new, n + ".png")); trim(big[n]).save(os.path.join(out, n + "-big.png"))
    for s in sizes: [icon(big[n], s).save(os.path.join(out, "%s-%d.png" % (n, s))) for n in ORDER + MORE]
    print(len(big), "icons in", sizes)

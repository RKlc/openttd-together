#!/usr/bin/env python3
"""Makes the icons of the first style, "the game in the ribbon", in every size.

    compose.py <folder of the rendered drawings> <folder of the cut pictures> <out folder> <size>...

What is a thing of the game and may be used comes from the graphics sets of the CZTR family (CC-BY-SA 3.0 or GPL v2) or from our own
airport parts; the rest is drawn new (objects.py). Every size is made from the large picture, so the game never stretches one.

Smoke is that of the game itself. It lies over a thing as a layer of its own, because the dark rim that every icon has would turn it into two
white balls: such a picture is a pair, the thing and its smoke, in one size.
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
from order import ORDER, MORE

# ---- smoke
def plume(n, size, turn, dark=.45, fade=.35, k=1.25, c=1.35):                             # darker where it leaves the chimney, lighter and thinner further away; and where in the picture the chimney is
    a = np.array(C("smoke-%d" % n)).astype(float)[:, ::-1]; h, w = a.shape[:2]; nx, ny = 3, 153; yy, xx = np.mgrid[0:h, 0:w]; t = np.clip(np.hypot(xx - nx, yy - ny) / 280, 0, 1); a[..., :3] = (a[..., :3] * (dark + (1 - dark) * np.clip(t * 2.6, 0, 1))[..., None] - 150) * c + 150 * k; a[..., 3] *= np.clip(1 - (t - fade) / (1.02 - fade), 0, 1)
    im = Image.fromarray(np.clip(a, 0, 255).round().astype(np.uint8), "RGBA"); q = 420; o = Image.new("RGBA", (2 * q, 2 * q), (0, 0, 0, 0)); o.paste(im, (q - nx, q - ny)); o = o.rotate(turn, Image.BICUBIC, center=(q, q)); s = round(2 * q * size); return o.resize((s, s), Image.LANCZOS), (q * size, q * size)
def spot(p, size, mid, R=448):                       # where a point of a model lies in its drawing: size and mid as given to game() in objects.py
    q = [p[i] - mid[i] for i in range(3)]; a = .5 ** .5; return R * (.5 + a * (q[1] - q[0]) / size), R * (.5 - (-.5 * a * (q[0] + q[1]) + .75 ** .5 * q[2]) / size)
def together(obj, puffs, room=140):                  # the thing and its smoke, with room for it; puffs: (smoke, where the chimney is)
    size = (obj.width + 2 * room, obj.height + 2 * room); o = Image.new("RGBA", size, (0, 0, 0, 0)); o.paste(obj, (room, room)); s = Image.new("RGBA", size, (0, 0, 0, 0))
    for (p, (px, py)), (x, y) in puffs: t = Image.new("RGBA", size, (0, 0, 0, 0)); t.paste(p, (round(room + x - px), round(room + y - py))); s = Image.alpha_composite(s, t)
    return o, s
def engine(): return together(N("engine"), [(plume(59, .95, 22), spot((.77, 0, 1.22), 2.35, (0, 0, .48)))])
def industries(): at = lambda y, z: spot((-.04, y, z), 2.15, (.46, .46, .52)); return together(N("industries"), [(plume(65, .48, 44), at(.18, .99)), (plume(59, .54, 44), at(.60, .87))])
CUT = {"stations": lambda: N("station"), "trains": engine, "industries": industries, "vehicles": vehicles, "tram": lambda: N("tramway")}
FIT = {"pause": .80}                                 # plain and full: it would look larger than its neighbours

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
def smoky(obj, smk, s, th=70):                       # as icon(), of a thing and its smoke; the smoke has no dark rim, only a breath of shade
    m = np.maximum(np.array(obj)[..., 3], np.where(np.array(smk)[..., 3] > th, 255, 0)); ys, xs = np.where(m > 24); x0, x1, y0, y1 = xs.min(), xs.max() + 1, ys.min(), ys.max() + 1; w, h = x1 - x0, y1 - y0; k = min((s - 2) / w, (s - 2) / h); side = int(np.ceil(s / k)); ox, oy = x0 - (side - w) // 2, y0 - (side - h + 1) // 2; box = (ox, oy, ox + side, oy + side); ob, sm = obj.crop(box), smk.crop(box)
    a = np.array(ob); a[..., 3] = np.where(a[..., 3] > 24, a[..., 3], 0); p = shrink(Image.fromarray(a), s, s); al = p[..., 3]; near = np.maximum(soft(al, .7), 1e-3); blur = np.stack([soft(p[..., i] * al, .7) / near for i in range(3)], 2); p[..., :3] = np.clip(p[..., :3] + .55 * (p[..., :3] - blur) * (al[..., None] > .5), 0, 1)
    d = max(1, round(s / 40)); e = soft(wide(al, d), .4 * s / 40) * .78; low = np.zeros((s, s)); low[d:, d:] = e[:-d, :-d]; e = np.maximum(e, low * .6)[..., None]; q = p[..., 3:]; o = q + e * (1 - q); c = (p[..., :3] * q + np.array([.10, .105, .12]) * e * (1 - q)) / np.maximum(o, 1e-3)
    t = shrink(sm, s, s); ta = t[..., 3:]; ha = soft(t[..., 3], .6 * s / 40)[..., None] * .35; o1 = o + ha * (1 - o); c1 = (c * o + np.array([.18, .19, .21]) * ha * (1 - o)) / np.maximum(o1, 1e-3); o2 = ta + o1 * (1 - ta); c2 = (t[..., :3] * ta + c1 * o1 * (1 - ta)) / np.maximum(o2, 1e-3); return Image.fromarray((np.clip(np.dstack([c2, o2]), 0, 1) * 255).round().astype(np.uint8), "RGBA")
def flat(im): return Image.alpha_composite(*im) if isinstance(im, tuple) else im           # a pair as one picture
def drawn(im, s, fit=1.0): return smoky(*im, s) if isinstance(im, tuple) else icon(im, s, fit)
if __name__ == "__main__":
    big = {}
    for n in ORDER + MORE: big[n] = CUT[n]() if n in CUT else N(n); trim(flat(big[n])).save(os.path.join(out, n + "-big.png"))
    for s in sizes: [drawn(big[n], s, FIT.get(n, 1.0)).save(os.path.join(out, "%s-%d.png" % (n, s))) for n in ORDER + MORE]
    print(len(big), "icons in", sizes)

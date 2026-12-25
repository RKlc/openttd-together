#!/usr/bin/env python3
"""The big sign over the main menu:  uv run --with pillow --with numpy --with scipy python3 logo.py <out.png> [width=2560] [sub=TOGETHER] [glints=1]

After the sign the game has always had: gold letters with slanting bands of light, a brown line around them and a black depth to the lower right, O, T, T and D larger than the others, and before
them a road sign with a silver dollar and two green plates. Everything is drawn here: the outlines four times as large as needed, their edges cut like those of an engraved letter and lit from
the upper left. The letters are Archivo Black, under the SIL Open Font License 1.1 (ArchivoBlack-OFL.txt).
"""
import math, os, sys
import numpy as np
from PIL import Image, ImageDraw, ImageFont
from scipy.ndimage import distance_transform_edt as edt, gaussian_filter as blur, shift
HERE = os.path.dirname(os.path.abspath(__file__)); FONT = os.path.join(HERE, "ArchivoBlack-Regular.ttf"); CAP = .686
LEFT, TOP, HIGH = -.34, -.42, 1.98                                                           # the picture in heights of a large letter; y runs down from the top of the letters
class Sheet:
    def __init__(s, u, wide): s.u = u; s.w, s.h = round(wide * u), round(HIGH * u); s.rgb = np.zeros((s.h, s.w, 3)); s.a = np.zeros((s.h, s.w))
    def blank(s): return Image.new("L", (s.w, s.h), 0)
    def px(s, x, y): return ((x - LEFT) * s.u, (y - TOP) * s.u)
    def over(s, colour, alpha):                                                                 # lay a colour, one for all or one for each pixel, over what is there
        alpha = np.clip(alpha, 0, 1); o = alpha + s.a * (1 - alpha); s.rgb = np.where(o[..., None] > 0, (np.asarray(colour, float) * alpha[..., None] + s.rgb * (s.a * (1 - alpha))[..., None]) / np.maximum(o, 1e-6)[..., None], 0); s.a = o
def grown(m, r): return np.clip(r + .5 - edt(m < .5), 0, 1) if r > 0 else m                     # everything r pixels wider, with a smooth rim
def ramp(t, stops):                                                                              # a gradient through (place, colour)
    p = [q for q, _ in stops]; return np.stack([np.interp(t, p, [c[i] for _, c in stops]) for i in range(3)], -1)
GOLD = [(0, (255, 236, 150)), (.18, (255, 214, 96)), (.50, (253, 180, 46)), (.80, (238, 150, 24)), (1, (250, 186, 66))]
SILVER = [(0, (255, 255, 255)), (.45, (226, 232, 240)), (.62, (190, 200, 214)), (1, (244, 247, 251))]
GREEN = [(0, (150, 226, 96)), (.5, (92, 190, 58)), (1, (60, 150, 38))]
def relief(s, m, bevel, colours, light=1.0, top=None, bottom=None, shine=(), dark=.62):
    """The face of a letter: m its outline, bevel the width of the cut edge in pixels."""
    d = edt(m > .5); ys = np.where(m.max(1) > .5)[0]; top = ys.min() if top is None else top; bottom = ys.max() if bottom is None else bottom; yy, xx = np.mgrid[0:s.h, 0:s.w]
    t = np.clip((yy - top) / max(1, bottom - top), 0, 1); c = ramp(t, colours); z = np.sin(np.clip(d / bevel, 0, 1) * math.pi / 2) * bevel * .95; z = blur(z, bevel * .10); gy, gx = np.gradient(z); n = np.stack([-gx, -gy, np.ones_like(gx)], -1); n /= np.linalg.norm(n, axis=-1, keepdims=True)
    l = np.array([-.52, -.66, .54]); l /= np.linalg.norm(l); lam = (n @ l - l[2]) * light; h = l + np.array([0, 0, 1]); h /= np.linalg.norm(h); spec = np.clip(n @ h, 0, 1) ** 60 * (d < bevel * 1.15)
    c = np.where(lam[..., None] > 0, c + (255 - c) * np.clip(lam * 1.25, 0, 1)[..., None], c * (1 + np.clip(lam, -1, 0) * dark * 1.55)[..., None]); c = c + (255 - c) * (spec * .75)[..., None]
    for at, wide, strong in shine:                                                               # slanting bands of light, only on the flat face
        q = (xx + (yy - top)) / s.u - at; band = np.clip((wide / 2 - np.abs(q)) * s.u / 3 + .5, 0, 1) * np.clip((d - bevel) / 3, 0, 1); c = c + (255 - c) * (band * strong)[..., None]
    s.over(np.clip(c, 0, 255), m)
def depth(s, m, far, colour=(16, 12, 10), side=(92, 54, 16)):                                    # the thickness of the letters, to the lower right
    steps = max(1, round(far)); e = np.zeros_like(m); 
    for k in range(steps, 0, -1):
        w = np.zeros_like(m); w[k:, k:] = m[:-k, :-k]; e = np.maximum(e, w)
    s.over(colour, e); near = np.zeros_like(m); q = max(1, round(far * .16)); near[q:, q:] = m[:-q, :-q]; s.over(side, near * e)
def shadow(s, m, far, soft, strong): w = np.zeros_like(m); k = round(far); w[k:, k:] = m[:-k, :-k]; s.over((0, 0, 0), blur(w, soft) * strong)
def text(s, t, cap, x, base, track=0, angle=0, centre=False):                                    # a word as an outline, its capitals cap high
    f = ImageFont.truetype(FONT, round(cap / CAP * s.u)); im = s.blank(); d = ImageDraw.Draw(im)
    if angle or centre:
        w = f.getlength(t) + track * s.u * (len(t) - 1); tile = Image.new("L", (round(w) + 40, round(cap * s.u * 1.7) + 40), 0); q = ImageDraw.Draw(tile); X = 20
        for c in t: q.text((X, tile.height / 2 + cap * s.u / 2), c, font=f, fill=255, anchor="ls"); X += f.getlength(c) + track * s.u
        tile = tile.rotate(angle, Image.BICUBIC, expand=True); px = s.px(x, base); im.paste(tile, (round(px[0] - tile.width / 2), round(px[1] - tile.height / 2))); return np.asarray(im) / 255., x
    X = s.px(x, base)[0] - f.getbbox(t[0], anchor="ls")[0]
    for c in t: d.text((X, s.px(x, base)[1]), c, font=f, fill=255, anchor="ls"); last = X + f.getbbox(c, anchor="ls")[2]; X += f.getlength(c) + track * s.u
    return np.asarray(im) / 255., last / s.u + LEFT
def diamond(s, cx, cy, r, round_):                                                                # a square on its corner, r from the middle to a corner
    im = s.blank(); d = ImageDraw.Draw(im); a = r / math.sqrt(2); n = 14; pts = []
    for sx, sy in ((1, 1), (-1, 1), (-1, -1), (1, -1)):
        a0 = math.atan2(sy, sx) - math.pi / 4
        for i in range(n + 1): t = a0 + math.pi / 2 * i / n; x, y = sx * (a - round_) + round_ * math.cos(t), sy * (a - round_) + round_ * math.sin(t); pts.append(s.px(cx + (x - y) / math.sqrt(2), cy + (x + y) / math.sqrt(2)))
    d.polygon(pts, fill=255); return np.asarray(im) / 255.
def plate(s, cx, cy, w, h, angle, round_):
    im = s.blank(); t = Image.new("L", (round(w * s.u) + 8, round(h * s.u) + 8), 0); ImageDraw.Draw(t).rounded_rectangle((4, 4, t.width - 5, t.height - 5), round_ * s.u, fill=255); t = t.rotate(angle, Image.BICUBIC, expand=True); p = s.px(cx, cy); im.paste(t, (round(p[0] - t.width / 2), round(p[1] - t.height / 2))); return np.asarray(im) / 255.
def glint(s, x, y, r, strong=.95):                                                                # a small star of light
    yy, xx = np.mgrid[0:s.h, 0:s.w]; p = s.px(x, y); dx, dy = np.abs(xx - p[0]) / (r * s.u), np.abs(yy - p[1]) / (r * s.u); star = np.clip(1 - dx, 0, 1) ** 2 * np.exp(-(dy / .045) ** 2 / np.maximum(1 - dx, .05)) + np.clip(1 - dy, 0, 1) ** 2 * np.exp(-(dx / .045) ** 2 / np.maximum(1 - dy, .05)); s.over((255, 255, 250), np.clip(star, 0, 1) * strong); s.over((255, 250, 225), np.exp(-(dx ** 2 + dy ** 2) / .03) * .55 * strong)
def draw(width, sub="", glints=False):
    probe = Sheet(100, 14); X = 1.50; spots = []
    for c, cap in zip("OPENTTD", (1, .87, .87, .87, 1, 1, 1)): m, r = text(probe, c, cap, X, 1.0); spots.append((c, cap, X)); X = r + .27
    wide = X - .27 + .26 - LEFT; s = Sheet(4 * width / wide if width < 1400 else 2.5 * width / wide, wide); u = s.u
    # the letters
    shapes = [text(s, c, cap, x, 1.0)[0] for c, cap, x in spots]; rims = [grown(m, .034 * u) for m in shapes]; every = np.max(rims, 0); shadow(s, every, .13 * u, .05 * u, .50); depth(s, every, .105 * u)
    s.over((84, 46, 8), every)
    for i, ((c, cap, x), m) in enumerate(zip(spots, shapes)): k = x + (0, .02, .06, .02, .10, .10, .04)[i]; relief(s, m, .062 * u, GOLD, top=s.px(0, 1 - cap)[1], bottom=s.px(0, 1.0)[1], shine=((k + .62 - LEFT, .115, .50), (k + .79 - LEFT, .045, .42), (k + 1.22 - LEFT, .07, .30)))
    # the road sign
    # as the logo of the community has it: the two green plates lie along the lower edges of the sign and look out from behind it, OPEN downwards on the left, TTD upwards on the right
    cx, cy, r = .60, .47, .80; b = diamond(s, cx, cy, r, .075); out, hid = .200, .070; mid = lambda q: r / 2 + q / math.sqrt(2)
    green = [plate(s, cx + g * mid((out - hid) / 2), cy + mid((out - hid) / 2), .770, out + hid, 45 * g, .035) for g in (-1, 1)]; back = np.max([grown(g, .030 * u) for g in green], 0); rim = np.maximum(grown(b, .034 * u), back); shadow(s, rim, .13 * u, .05 * u, .50); depth(s, rim, .105 * u)
    for g, m, t in zip((-1, 1), green, ("OPEN", "TTD")):
        s.over((12, 26, 10), grown(m, .030 * u)); relief(s, m, .022 * u, GREEN); w, _ = text(s, t, .128, cx + g * mid(out / 2 + .004), cy + mid(out / 2 + .004), track=.022 if g < 0 else .050, angle=45 * g, centre=True); s.over((10, 34, 10), w)
    s.over((84, 46, 8), grown(b, .034 * u))
    relief(s, b, .055 * u, GOLD, shine=((cx + .20 - LEFT + .42, .20, .34), (cx + .20 - LEFT + .66, .07, .30))); inner = diamond(s, cx, cy, r * .865, .05); line = np.clip(inner - diamond(s, cx, cy, r * .835, .045), 0, 1); s.over((120, 66, 10), line * .85)
    f = ImageFont.truetype(FONT, 100); m, _ = text(s, "$", .66, cx, cy - .085, centre=True); o = grown(m, .040 * u); q = np.zeros_like(o); k = max(1, round(.028 * u)); q[k:, k:] = o[:-k, :-k]; s.over((40, 22, 6), np.maximum(o, q)); relief(s, m, .038 * u, SILVER, light=.9, dark=.45)
    if sub: m, _ = text(s, sub, .175, 0, 1.0, track=.045); x0 = np.where(m.max(0) > .5)[0]; w = (x0.max() - x0.min()) / u; m, _ = text(s, sub, .175, spots[-1][2] + (X - .27 - spots[-1][2]) - w, 1.335, track=.045); e = grown(m, .024 * u); shadow(s, e, .04 * u, .02 * u, .5); depth(s, e, .030 * u); s.over((70, 38, 8), e); relief(s, m, .022 * u, GOLD, light=.8)
    if glints: glint(s, 1.66, .16, .20); glint(s, spots[-1][2] + .70, .10, .16, .85); glint(s, cx - .47, cy - .06, .15, .8)
    # down to the size, in linear light
    a = s.a; lin = (np.clip(s.rgb, 0, 255) / 255) ** 2.2 * a[..., None]; H = round(width * s.h / s.w); ch = [np.asarray(Image.fromarray(x.astype(np.float32)).resize((width, H), Image.LANCZOS)) for x in (*np.moveaxis(lin, 2, 0), a)]; al = np.clip(ch[3], 0, 1); rgb = np.clip(np.stack(ch[:3], -1) / np.maximum(al, 1e-4)[..., None], 0, 1) ** (1 / 2.2)
    near = np.maximum(blur(al, .7), 1e-3); soft = np.stack([blur(rgb[..., i] * al, .7) / near for i in range(3)], -1); rgb = np.clip(rgb + .35 * (rgb - soft) * (al[..., None] > .6), 0, 1)
    return Image.fromarray((np.dstack([rgb, al]) * 255).round().astype(np.uint8), "RGBA")
if __name__ == "__main__":
    k = dict(a.split("=") for a in sys.argv[2:]); im = draw(int(k.get("width", 2560)), k.get("sub", ""), k.get("glints", "0") == "1"); im.save(sys.argv[1]); print(sys.argv[1], im.size)

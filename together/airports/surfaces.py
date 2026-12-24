#!/usr/bin/env python3
"""Paints the flat parts of an airport: concrete, taxi lines, runways, stands, helipads, worn grass.

    python3 surfaces.py <folder>          writes one PNG for each picture and zoom level, and places.json

Everything is painted as seen from above, in the tile's own directions: u grows to the south-west (the game's x), v to the
south-east (the game's y), 0 to 1. Then it is laid into the tile's diamond. Nothing is taken from another set. The places of the
runway lines and the width of the taxi lines follow the airports of the set the parts stand beside, so that they meet.
"""
import json, os, sys
import numpy as np
from PIL import Image, ImageDraw, ImageFilter, ImageFont
N = int(os.environ.get('PARTS_N', 512))         # painted pixels along a tile
G = (np.arange(N) + .5) / N
U, V = np.meshgrid(G, G)                   # row = v, column = u
WHITE, YELLOW, RED = (238, 236, 228), (244, 214, 24), (206, 44, 34)
LO, MID, HI = .0664, .4737, .8838          # side line, centre line, side line of a runway along x, as the set paints them

def noise(seed, cells, octaves=4, stretch=(1, 1), rough=.5):   # smooth noise that joins itself at the tile's edges, -1 to 1
    rng = np.random.default_rng(seed); out = np.zeros((N, N)); amp = 1; tot = 0
    for o in range(octaves):
        cy, cx = max(1, int(cells * 2 ** o * stretch[1])), max(1, int(cells * 2 ** o * stretch[0]))
        cy, cx = min(cy, N), min(cx, N); g = rng.uniform(-1, 1, (cy, cx))
        y, x = V * cy, U * cx; yi, xi = np.floor(y).astype(int), np.floor(x).astype(int); fy, fx = y - yi, x - xi
        fy, fx = fy * fy * (3 - 2 * fy), fx * fx * (3 - 2 * fx)
        a, b = g[yi % cy, xi % cx], g[yi % cy, (xi + 1) % cx]; c, d = g[(yi + 1) % cy, xi % cx], g[(yi + 1) % cy, (xi + 1) % cx]
        out += amp * ((a * (1 - fx) + b * fx) * (1 - fy) + (c * (1 - fx) + d * fx) * fy); tot += amp; amp *= rough
    return out / tot
def step(x, w=1.5 / N): return np.clip(x / w + .5, 0, 1)          # a soft edge, x > 0 is inside
def blank(): return np.zeros((N, N, 4))
def over(img, rgb, a):                                             # lays a colour with coverage a over the picture
    a = np.clip(a, 0, 1)[..., None]; rgb = np.asarray(rgb, float); rgb = rgb if rgb.ndim == 3 else np.broadcast_to(rgb, (N, N, 3))
    ao = a + img[..., 3:4] * (1 - a); col = (rgb * a + img[..., :3] * img[..., 3:4] * (1 - a)) / np.maximum(ao, 1e-6)
    return np.concatenate([col, ao], 2)
def rect(u0, u1, v0, v1): return step(U - u0) * step(u1 - U) * step(V - v0) * step(v1 - V)
def solid(rgb): return np.concatenate([np.clip(rgb, 0, 255), np.ones((N, N, 1))], 2)

def concrete(seed, base=(164, 160, 154), slabs=5, stain=1.35):
    rng = np.random.default_rng(seed); L = np.zeros((N, N)); k = slabs
    cell = rng.normal(0, 3.4, (k, k)); L += cell[np.minimum((V * k).astype(int), k - 1), np.minimum((U * k).astype(int), k - 1)]
    L += 9 * noise(seed + 1, 3, 4) + 13 * noise(seed + 2, 40, 3) + 13 * noise(seed + 3, 150, 2)
    streak = np.clip(noise(seed + 4, 5, 4, (.6, 2.2)) - .18, 0, 1) + np.clip(noise(seed + 5, 5, 4, (2.2, .6)) - .18, 0, 1)
    L -= stain * 58 * streak * (.6 + .4 * noise(seed + 6, 60, 2))
    L -= stain * 34 * np.clip(noise(seed + 7, 9, 4) - .3, 0, 1)
    for c, o in ((U, V), (V, U)):                                  # joints, dirtier in some places than in others
        d = np.abs((c * k + .5) % 1 - .5) / k; way = .55 + .45 * noise(seed + 8, 12, 3)
        L -= 40 * way * np.clip(1 - d / .0036, 0, 1) + 16 * way * np.clip(1 - d / .013, 0, 1)
    tint = np.asarray(base, float)[None, None] + L[..., None] * np.array([1, .99, .96])
    return solid(tint)
def asphalt(seed, base=(65, 60, 51), along='u', wear=1.0):        # a dark surface with streaks along one direction
    st = (.12, 5) if along == 'u' else (5, .12)
    L = 40 * noise(seed, 9, 5, st, .8) * wear + 7 * noise(seed + 1, 3, 3) + 12 * noise(seed + 2, 150, 2) + 7 * noise(seed + 3, 60, 3)
    return solid(np.asarray(base, float)[None, None] + L[..., None] * np.array([1, .98, .93]))
def tarmac(seed, base):                                            # an even dark or grey surface for taxiways
    L = 9 * noise(seed, 4, 4) + 6 * noise(seed + 1, 30, 3) + 8 * noise(seed + 2, 240, 2) - 26 * np.clip(noise(seed + 3, 6, 4) - .25, 0, 1)
    seam = np.minimum(np.abs((U * 2 + .5) % 1 - .5) / 2, np.abs((V * 2 + .5) % 1 - .5) / 2); L -= 12 * np.clip(1 - seam / .004, 0, 1) * (.6 + .4 * noise(seed + 4, 9, 3))
    return solid(np.asarray(base, float)[None, None] + L[..., None] * np.array([1, .99, .97]))
def paint(img, rgb, a, seed, worn=.25):                            # road paint: a little worn, a little dirty
    w = 1 - worn * np.clip(noise(seed, 70, 3) + .45 + .5 * noise(seed + 1, 5, 2), 0, 1)
    return over(img, np.asarray(rgb, float)[None, None] + 7 * noise(seed + 2, 90, 2)[..., None], a * w)

# ---- taxi lines: from the middle of the tile to one edge, and round the four corners. Edges 0 to 3: NE, SE, SW, NW
LW = .0205
def to_edge(d):
    c, along = ((V, U), (U, 1 - V), (V, 1 - U), (U, V))[d]          # distance across, and way from the edge to the middle
    return np.abs(c - .5), along
def half_line(d, w=LW):
    across, along = to_edge(d); return step(w / 2 - across) * step(.5 + w / 2 - along)
R = .33
def curve_distance(d1, d2):                                        # from the middle of edge d1 round to the middle of edge d2
    cu = 0 if 0 in (d1, d2) else 1; cv = 0 if 3 in (d1, d2) else 1  # the corner between the two edges
    x, y = np.abs(U - cu), np.abs(V - cv)                          # both edges now lie on x = 0 and y = 0, the lines on x = .5, y = .5
    q = .5 - R; arc = np.abs(np.hypot(x - q, y - q) - R)
    return np.where((x > q) & (y > q), arc, np.where(x <= q, np.abs(y - .5), np.abs(x - .5)))
CURVES = {'upper': (0, 3), 'lower': (1, 2), 'left': (2, 3), 'right': (0, 1)}
def shade(dist, w): return .30 * np.clip(1 - np.maximum(dist - w / 2, 0) / .016, 0, 1) ** 2   # rubber and dirt beside a line
def line_picture(dist, cut=None, seed=5):
    keep = 1 if cut is None else cut; img = blank(); img = over(img, (52, 50, 46), shade(dist, LW) * keep * (.55 + .45 * noise(seed, 14, 3)))
    return paint(img, YELLOW, step(LW / 2 - dist) * keep, seed + 3, .12)
def taxi_half(d): a, along = to_edge(d); return line_picture(a, step(.5 + LW / 2 - along), 20 + d)
def taxi_curve(k): return line_picture(curve_distance(*CURVES[k]), None, 30 + ord(k[0]))
def turn(img, d):                                                  # paints made for edge 0 (NE, u = 0) moved to edge d
    for _ in range(d): img = np.rot90(img, 1)                      # NE to SE to SW to NW
    return img
def hold(d):                                                       # where a taxiway meets a runway: two full lines, two broken
    img = blank(); a = rect(0, .092, .13, .87); img = over(img, (70, 67, 62), a * .55); s = np.zeros((N, N))
    for k, u0 in enumerate((.006, .028, .052, .074)):
        dash = 1 if k >= 2 else step(.034 - np.abs((V - .5 + .034) % .102 - .034))
        s = np.maximum(s, rect(u0, u0 + .0145, .14, .86) * dash)
    img = paint(img, YELLOW, s, 41, .12); return turn(paint(img, YELLOW, half_line(0) * step(.1 - U), 43, .12), d)
def exit_patch(d, depth):                                          # pavement between a runway's side line and the taxiway
    fil = depth * .9; edge = .15 - fil * np.clip(U / depth, 0, 1) ** 2.2      # it widens towards the runway
    a = step(V - edge) * step(1 - edge - V) * step(depth - U); img = blank(); c = tarmac(61, (118, 114, 107)); img = over(img, c[..., :3], a)
    img = over(img, (45, 43, 40), .35 * a * np.clip(1 - np.minimum(V - edge, 1 - edge - V) / .012, 0, 1)); img = paint(img, YELLOW, half_line(0) * step(depth + .004 - U), 63, .12); return turn(img, d)

# ---- runways. Painted along u (x), then turned for the other direction
FONT = None
def digits(text, h):                                               # the letters of a runway number, drawn by hand from strokes
    S = 512; im = Image.new('L', (S * len(text), S), 0); dr = ImageDraw.Draw(im); w = 66
    P = {'0': [('e', 110, 60, 402, 452)], '9': [('e', 116, 60, 396, 300), ('l', [(396, 180), (396, 260), (330, 452)])], '2': [('a', 116, 60, 396, 300, 180, 395), ('l', [(372, 252), (120, 440), (410, 440)])],
         '7': [('l', [(108, 80), (404, 80), (210, 452)])], '1': [('l', [(150, 150), (262, 70), (262, 452)])], '8': [('e', 140, 60, 372, 250), ('e', 116, 238, 396, 452)], '3': [('a', 120, 60, 386, 262, 200, 440), ('a', 112, 236, 396, 452, 270, 520)], '6': [('e', 116, 212, 396, 452), ('l', [(116, 332), (116, 252), (190, 60)])]}
    for i, ch in enumerate(text):
        for s in P[ch]:
            o = i * S
            if s[0] == 'e': dr.ellipse((s[1] + o, s[2], s[3] + o, s[4]), outline=255, width=w)
            if s[0] == 'a': dr.arc((s[1] + o, s[2], s[3] + o, s[4]), s[5], s[6], fill=255, width=w)
            if s[0] == 'l': dr.line([(x + o, y) for x, y in s[1]], fill=255, width=w, joint='curve')
    return im
def number(text, u0, u1, vc, wide):                                # lies between u0 and u1, read from the end u = 1 looking to u = 0
    im = digits(text, 0); h = int((u1 - u0) * N); w = int(wide * N); im = im.resize((w, h), Image.LANCZOS)
    a = np.asarray(im, float) / 255                                # rows from top to foot, columns left to right
    # A pilot who comes from u = 1 looks to u = 0; the right hand is then on the side of large v
    out = np.zeros((N, N)); r0, c0 = int(u0 * N), int((vc - wide / 2) * N); out[c0:c0 + w, r0:r0 + h] = a.T; return out
def runway_body(seed, grass=True):
    img = asphalt(seed); a = step(V - (LO - .0125)) * step(HI + .0125 - V) if grass else np.ones((N, N)); return np.concatenate([img[..., :3], a[..., None]], 2)
def sides(): return np.maximum(step(.0085 - np.abs(V - LO)), step(.0085 - np.abs(V - HI)))
def dashes(p=4, on=.80): return step(.0075 - np.abs(V - MID)) * step((on / 2 - np.abs((U * p) % 1 - .5)) / p)
def middle(): return paint(runway_body(101), WHITE, np.maximum(sides(), dashes()), 111)
def tyre(img, seed, u0, u1):                                       # black rubber where aircraft touch down
    env = np.clip((U - u0) / .15, 0, 1) * np.clip((u1 - U) / .15, 0, 1); bands = sum(np.exp(-((V - MID - o) / .035) ** 2) for o in (-.13, .13))
    return over(img, (30, 28, 26), .55 * env * bands * (.6 + .4 * noise(seed, 9, 4, (.2, 5))))
def end_piece(text, landing=True):                                 # the end at u = 1
    img = runway_body(131); m = sides() * step(.985 - U); m = np.maximum(m, rect(.968, .985, LO, HI)); W = HI - LO
    if landing:
        n = 12; band = (V - LO - .03) / (W - .06) * n
        m = np.maximum(m, step(.952 - U) * step(U - .715) * step((.30 - np.abs(band % 1 - .5)) / n * W) * step(V - LO - .03) * step(HI - .03 - V))
        m = np.maximum(m, number(text, .455, .665, MID, .25))
        for c in (LO + .155, HI - .155): m = np.maximum(m, rect(.02, .27, c - .062, c + .062))
        m = np.maximum(m, step(.0075 - np.abs(V - MID)) * rect(0, .35, 0, 1) * step((.40 - np.abs((U * 4) % 1 - .5)) / 4))
        img = tyre(img, 137, 0, .7)
    else:                                                          # take-off only: arrows that point to where landing would begin
        m = np.maximum(m, rect(.03, .06, LO, HI))
        for uc in (.13, .42, .71):                                  # a shaft and an open head
            x, y = U - uc, np.abs(V - MID); m = np.maximum(m, step(.0085 - y) * step(x - .012) * step(.205 - x)); m = np.maximum(m, step(.0125 - np.abs(x - 1.15 * y)) * step(.062 - y))
        for o in (-.27, .27):
            x, y = U - .085, np.abs(V - MID - o); m = np.maximum(m, step(.0125 - np.abs(x - 1.15 * y)) * step(.075 - y))
    return paint(img, WHITE, m, 141, .3)
def crossing():
    a, b = asphalt(151)[..., :3], np.swapaxes(asphalt(157)[..., :3], 0, 1); img = blank()
    img = over(img, b, step(U - (LO - .0125)) * step(HI + .0125 - U)); img = over(img, a, step(V - (LO - .0125)) * step(HI + .0125 - V)); mix = .5 * step(U - LO) * step(HI - U)
    img = over(img, b, mix * step(V - LO) * step(HI - V)); s = sides() * (1 - step(U - LO + .0085) * step(HI + .0085 - U)); s = np.maximum(s, np.swapaxes(s, 0, 1))
    return paint(img, WHITE, np.maximum(s, np.maximum(dashes(), np.swapaxes(dashes(), 0, 1) * (1 - step(.04 - np.abs(V - MID))))), 159)
def to_y(img): return np.swapaxes(img, 0, 1)                       # along v instead of along u (mirrors: only for pictures without a number)

# ---- stands and helicopters
def frame(a0, a1, w): return np.maximum(rect(a0, a1, a0, a1) - rect(a0 + w, a1 - w, a0 + w, a1 - w), 0)
def stand():                                                       # one picture for all directions: a red box, white corners, a stop cross
    img = blank(); c = .30; box = frame(.075, .925, .0105) * np.maximum(step(c - np.minimum(U, 1 - U)), step(c - np.minimum(V, 1 - V)))
    img = paint(img, RED, box * step(.40 - np.maximum(np.minimum(U, 1 - U), np.minimum(V, 1 - V)) + 0 * U), 171, .2)
    oil = np.exp(-(((U - .5) / .10) ** 2 + ((V - .5) / .10) ** 2)); img = over(img, (40, 38, 36), .34 * oil * (.5 + .5 * noise(173, 12, 4)))
    return paint(img, WHITE, np.maximum(rect(.5 - .055, .5 + .055, .5 - .0065, .5 + .0065), rect(.5 - .0065, .5 + .0065, .5 - .055, .5 + .055)), 175, .15)
def screen_h(size, stroke, gap):                                   # an H that stands upright for the eye: its foot points to the viewer (u and v grow downwards)
    right, down = (V - U) / np.sqrt(2), (U + V - 1) / np.sqrt(2); posts = step(stroke / 2 - np.abs(np.abs(right) - gap)) * step(size - np.abs(down)); return np.maximum(posts, step(stroke / 2 - np.abs(down)) * step(gap - np.abs(right)))
def straight_h(size, stroke, gap):                                 # an H that lies along the tile's sides
    posts = step(stroke / 2 - np.abs(np.abs(U - .5) - gap)) * step(size - np.abs(V - .5)); return np.maximum(posts, step(stroke / 2 - np.abs(V - .5)) * step(gap - np.abs(U - .5)))
def helipad():
    r = np.hypot(U - .5, V - .5); t = tarmac(181, (142, 138, 134)); img = blank(); img = over(img, t[..., :3], step(.452 - r)); img = over(img, (50, 48, 46), .5 * step(.0045 - np.abs(r - .452)))
    img = paint(img, WHITE, np.maximum(step(.0125 - np.abs(r - .405)), straight_h(.17, .05, .125)), 185, .15)
    for k in range(8):                                             # lights in the rim
        a = np.pi / 4 * k + np.pi / 8; q = np.hypot(U - .5 - .43 * np.cos(a), V - .5 - .43 * np.sin(a)); img = over(img, (30, 30, 30), step(.0115 - q)); img = over(img, (232, 40, 30) if k % 2 else (250, 240, 170), step(.0075 - q))
    return img

# ---- airfields on grass
def soil(seed): return np.asarray((150, 115, 74), float)[None, None] + (34 * noise(seed, 40, 4) + 30 * noise(seed + 1, 170, 2) + 60 * np.clip(noise(seed + 2, 190, 1) - .62, 0, 1))[..., None] * np.array([1, .95, .8])
def worn(dist, w, seed, strength=.86):                             # trodden earth with a ragged edge
    e = dist + .045 * noise(seed, 14, 5, rough=.7); a = np.clip((w - e) / .05, 0, 1) * strength * (.62 + .38 * noise(seed + 2, 26, 4) + .2 * noise(seed + 3, 120, 2)); return over(blank(), soil(seed + 5), np.clip(a, 0, 1))
def worn_half(d): a, along = to_edge(d); return worn(np.where(along > .5, np.hypot(a, along - .5), a), .075, 201 + d)
def worn_curve(k): return worn(curve_distance(*CURVES[k]), .075, 211 + ord(k[0]))
def trodden(seed):                                                 # the plain ground of an airfield: short, dry grass over whatever lies below
    a = .13 + .17 * noise(seed, 5, 5, rough=.65) + .10 * noise(seed + 1, 60, 3); return over(blank(), np.asarray((92, 104, 46), float)[None, None] + (16 * noise(seed + 2, 90, 3))[..., None], np.clip(a, 0, .6))
def grass_runway(seed, cross=False):
    def ruts(c, s):
        a = np.clip(.42 + .2 * noise(s, 6, 5, (.4, 2), .7), 0, 1) * np.clip((.36 - np.abs(c - MID)) / .06 + .4 * noise(s + 1, 12, 4), 0, 1) * .75
        for o in (-.15, .15, 0): a = np.maximum(a, (.88 if o else .55) * np.clip((.042 - np.abs(c - MID - o) - .02 * noise(s + 2, 10, 5, (.35, 2.4), .7)) / .025, 0, 1))
        return a * (.72 + .28 * noise(s + 3, 34, 4))
    a = ruts(V, seed); a = np.maximum(a, np.swapaxes(ruts(V, seed + 9), 0, 1)) if cross else a; return over(blank(), soil(seed + 5), np.clip(a, 0, 1))
def boards(img, us):                                               # low white boards beside a grass runway
    for v0 in (.085, .862):
        for u0 in us: img = over(img, (20, 20, 14), .5 * rect(u0 - .008, u0 + .078, v0 + .006, v0 + .032)); img = over(img, WHITE, rect(u0, u0 + .072, v0, v0 + .024))
    return img
def grass_middle(): return boards(grass_runway(301), (.214, .714))
def grass_end(landing):                                            # the end at u = 1
    fade = np.clip((.93 - U) / .16 + .5 * noise(331, 9, 4), 0, 1); img = grass_runway(301); img[..., 3] *= fade; img = boards(img, (.214, .714)); m = np.zeros((N, N))
    for v0, v1 in ((LO + .02, LO + .15), (HI - .15, HI - .02)): m = np.maximum(m, rect(.93, .955, v0, v1))
    m = np.maximum(m, np.maximum(rect(.83, .93, LO + .02, LO + .042), rect(.83, .93, HI - .042, HI - .02)))
    if not landing: d1, d2 = (U - .87) - (V - MID), (U - .87) + (V - MID); k = step(.10 - np.hypot(U - .87, V - MID)); m = np.maximum(m, k * np.maximum(step(.017 - np.abs(d1)), step(.017 - np.abs(d2))))
    return over(over(img, (20, 20, 14), .4 * np.roll(m, 5, 0)), WHITE, m)
def grass_stand(): r = np.maximum(np.abs(U - .5), np.abs(V - .5)); return worn(np.where(r < 1, r * .8 + .2 * np.hypot(U - .5, V - .5), 1), .33, 341, .8)
def grass_pad():
    r = np.hypot(U - .5, V - .5); img = worn(r, .36, 351, .55); m = np.maximum(step(.017 - np.abs(r - .39)) * step((.34 - np.abs((np.arctan2(V - .5, U - .5) / (2 * np.pi) * 16) % 1 - .5)) * .15), straight_h(.17, .055, .125))
    return paint(over(img, (30, 28, 18), .35 * np.roll(m, 6, 0)), WHITE, m, 355, .3)
def half(img, k):                                                  # one half of a tile, for tracks round a corner on grass
    d = {'left': U - V, 'right': V - U, 'upper': 1 - U - V, 'lower': U + V - 1}[k]; out = img.copy(); out[..., 3] = out[..., 3] * step(d + .06 if img[..., 3].min() < 1 else d); return out

def hangar_line(d):                                                # the line that runs into a hangar, a little past its middle
    a, along = to_edge(d); return line_picture(a, step(.74 - along), 24 + d)

# ---- the surface with drawn tracks: yellow double lines where the taxiway ends, the line in the middle
SIDES = {'x': (0, 2), 'y': (1, 3), 'cross': (0, 1, 2, 3), 'upper': (0, 3), 'lower': (1, 2), 'left': (2, 3), 'right': (0, 1), 't0': (0, 1, 2), 't1': (1, 2, 3), 't2': (0, 2, 3), 't3': (0, 1, 3), 'end0': (0,), 'end1': (1,), 'end2': (2,), 'end3': (3,)}
def edge_lines(img, sides, seed):                                  # beside every edge that is closed, and round the corners between
    D = [U, 1 - V, 1 - U, V]; m = np.zeros((N, N))                 # distance to each edge
    for d in range(4):
        if d in sides: continue
        for o in (.045, .070): m = np.maximum(m, step(.0055 - np.abs(D[d] - o)) * np.minimum(*[step(D[e] - o + .0055) if e not in sides else 1. + 0 * U for e in ((d + 1) % 4, (d + 3) % 4)]))
    for d in range(4):
        e = (d + 1) % 4
        if d in sides and e in sides:
            for o in (.045, .070): m = np.maximum(m, step(.0055 - np.abs(np.hypot(D[d], D[e]) - o)))
    return paint(img, YELLOW, m, seed, .12)
def join(a, b): return over(a, b[..., :3], b[..., 3])
def drawn(k, ground):
    img = ground; s = SIDES[k]
    if k in CURVES: img = join(img, taxi_curve(k))
    elif len(s) == 1: img = join(img, taxi_half(s[0])); img = paint(img, YELLOW, half_line((s[0] + 1) % 4, .02) * step(.12 - np.abs(to_edge((s[0] + 1) % 4)[1] - .5)) + half_line((s[0] + 3) % 4, .02) * step(.12 - np.abs(to_edge((s[0] + 3) % 4)[1] - .5)), 77, .12)
    else:
        for d in s: img = join(img, taxi_half(d))
        if len(s) > 2:
            for c, e in CURVES.items():
                if e[0] in s and e[1] in s: img = join(img, taxi_curve(c))
    return edge_lines(img, s, 79)
def slanting(k, ground):                                           # a taxiway that runs slanting through two halves of tiles
    d = {'left': V - U, 'right': U - V, 'upper': U + V - 1, 'lower': 1 - U - V}[k]; img = ground; q = np.abs(d + .5) / np.sqrt(2); img = over(img, (52, 50, 46), shade(q, LW)); img = paint(img, YELLOW, step(LW / 2 - q), 81, .12)
    for o in (.030, .050): img = paint(img, YELLOW, step(.004 - np.abs(-d / np.sqrt(2) - o)), 83, .12)
    img[..., 3] = img[..., 3] * step(-d); return img

# ---- an airport on water: buoys, floats, a deck of planks
def buoy(img, u, v, r, rgb):                                       # stands up, so it is drawn where the eye sees it: towards small u and v
    q = np.hypot(U - u, V - v); img = over(img, (8, 22, 34), .55 * step(r * 1.25 - np.hypot(U - u - .008, V - v - .008))); k = np.hypot(U - u + r * .55, V - v + r * .55) / r
    c = np.asarray(rgb, float)[None, None] * np.clip(1.15 - .75 * k ** 2 + .25 * ((V - v) - (U - u)) / r * -1, .25, 1.3)[..., None]; img = over(img, c, step(r - q)); return over(img, (255, 255, 250), .7 * step(r * .28 - np.hypot(U - u + r * .42, V - v + r * .15)))
def water_runway(kind):                                            # x, y, cross, or an end sw ne se nw with or without -start
    img = blank(); Y, O = (246, 200, 40), (226, 84, 34); ends = kind.split('-')[0]; axis = 'x' if ends in ('x', 'ne', 'sw') else 'y' if ends in ('y', 'nw', 'se') else 'c'; pts = []
    for t in (.125, .375, .625, .875):
        for s in (.075, .925):
            if axis in 'xc': pts.append((t, s, Y))
            if axis in 'yc': pts.append((s, t, Y))
    if ends in ('ne', 'sw', 'se', 'nw'):
        e = .94 if ends in ('sw', 'se') else .06
        for t in ((.2, .35, .5, .65, .8) if 'start' not in kind else (.2, .8)): pts.append((e, t, O) if axis == 'x' else (t, e, O))
    if axis == 'c': pts = [p for p in pts if not (.2 < p[0] < .8 and .2 < p[1] < .8)]
    for u, v, c in sorted(pts, key=lambda p: p[0] + p[1]): img = buoy(img, u, v, .032, c)
    return img
def planks(a, seed):
    k = 22; b = np.floor(U * k); shade_ = np.random.default_rng(seed).uniform(-13, 13, k + 1)[b.astype(int)]; L = shade_ + 16 * noise(seed, 6, 5, (9, .7)) + 8 * noise(seed + 1, 160, 2) - 48 * np.clip(1 - np.abs((U * k + .5) % 1 - .5) / .07, 0, 1); return over(blank(), np.asarray((146, 118, 86), float)[None, None] + L[..., None], a)
def deck(m=.012):
    img = over(blank(), (10, 24, 34), .5 * rect(m + .012, 1, m + .012, 1)); a = rect(m, 1 - m, m, 1 - m); img = join(img, planks(a, 401)); return over(img, (72, 54, 38), a * (1 - rect(m + .022, 1 - m - .022, m + .022, 1 - m - .022)))
def water_stand():
    img = blank(); r = frame(.08, .92, .008); img = over(img, (232, 226, 210), r * .9)
    for t in (.08, .29, .5, .71, .92):
        for u, v in ((t, .08), (t, .92), (.08, t), (.92, t)): img = buoy(img, u, v, .024, (236, 232, 222) if t in (.29, .71) else (226, 84, 34))
    return img
def water_pad():
    img = deck(.10); r = np.hypot(U - .5, V - .5); return paint(img, WHITE, np.maximum(step(.0125 - np.abs(r - .33)), straight_h(.15, .045, .105)), 411, .2)

# ---- into the diamond of the game
def lay(img, S=4):
    """Lays a painted tile into 256 x 127 pixels, S x S samples a pixel; the smaller sizes come from the same samples."""
    H = 128 * S; W = 256 * S; py, px = (np.arange(H) + .5) / S, (np.arange(W) + .5) / S; X, Y = np.meshgrid(px, py)
    a, b = (X - 128) / 128, Y / 64; u, v = (b - a) / 2, (b + a) / 2; u, v = np.clip(u, 0, 1 - 1e-9), np.clip(v, 0, 1 - 1e-9)
    f = img[(v * N).astype(int), (u * N).astype(int)]; pre = np.concatenate([f[..., :3] * f[..., 3:4], f[..., 3:4]], 2); out = {}
    mask = np.zeros((128, 256), bool)
    for r in range(127): k = 2 * (r + 1 if r < 64 else 127 - r); mask[r, 128 - k:128 + k] = True
    for z, k in ((4, 1), (2, 2), (1, 4)):
        # Smaller sizes get the edge the game itself gives to tiles that have only the largest one, which is every tile of the
        # landscape and of the airport set: of two pixels the right one, of two rows the upper one. Any other edge leaves gaps.
        if z != 4: mask = mask[::2, 1::2] | mask[::2, ::2]
        s = S * k; q = pre.reshape(H // s, s, W // s, s, 4).mean((1, 3)); al = q[..., 3:4]; rgb = q[..., :3] / np.maximum(al, 1e-6); p = np.dstack([rgb, al[..., 0] * mask * 255]); out[z] = np.clip(np.round(p), 0, 255).astype(np.uint8)[:127 // k + (1 if k > 1 else 0)]
    return out
def pictures():
    P = {}; EDGE = ('ne', 'se', 'sw', 'nw')
    for t, make in (('asphalt', lambda s: concrete(s)), ('dark', lambda s: tarmac(s, (84, 81, 77))), ('yellow', lambda s: tarmac(s, (112, 108, 102)))):
        for k in range(4): P['%s-ground-%d' % (t, k)] = (lambda m=make, s=1000 + 37 * k + 7 * len(t): m(s))
        for k in ('left', 'right', 'upper', 'lower'): P['%s-half-%s' % (t, k)] = (lambda m=make, s=1000 + 7 * len(t), k=k: half(m(s), k))
    for k in range(4): P['gravel-ground-%d' % k] = lambda s=2000 + 31 * k: trodden(s)
    for k in ('left', 'right', 'upper', 'lower'): P['gravel-half-%s' % k] = lambda k=k: half(trodden(2000), k)
    for d in range(4): P['line-' + EDGE[d]] = lambda d=d: taxi_half(d); P['worn-' + EDGE[d]] = lambda d=d: worn_half(d); P['hold-' + EDGE[d]] = lambda d=d: hold(d)
    for k in CURVES: P['line-' + k] = lambda k=k: taxi_curve(k); P['worn-' + k] = lambda k=k: worn_curve(k)
    for d, depth in enumerate((LO - .0085, 1 - HI - .0085, 1 - HI - .0085, LO - .0085)): P['exit-' + EDGE[d]] = lambda d=d, z=depth: exit_patch(d, z)
    # Along x: from NE (u = 0) to SW (u = 1). An end piece is painted for u = 1. Turned by a half turn it would leave the
    # set's lines, so the other end is mirrored along u and gets its number in the right sense again.
    ends = {'sw': '09', 'ne': '27', 'nw': '18', 'se': '36'}
    P['runway-x'] = middle; P['runway-y'] = lambda: to_y(middle()); P['runway-cross'] = crossing
    P['grass-x'] = grass_middle; P['grass-y'] = lambda: to_y(grass_middle()); P['grass-cross'] = lambda: grass_runway(311, True)
    for e, t in ends.items():
        for land in (True, False):
            n = '-' + e + ('' if land else '-start'); P['runway' + n] = lambda e=e, t=t, l=land: place_end(lambda tx: end_piece(tx, l), e, t); P['grass' + n] = lambda e=e, l=land: place_end(lambda tx: grass_end(l), e, None)
    for d in range(4): P['hangar-line-' + EDGE[d]] = lambda d=d: hangar_line(d)
    yel = lambda: tarmac(1042, (112, 108, 102))
    for k in SIDES: P['drawn-' + k] = lambda k=k: drawn(k, yel())
    for k in CURVES: P['slant-' + k] = lambda k=k: slanting(k, yel())
    for k in ('x', 'y', 'cross', 'ne', 'se', 'sw', 'nw', 'ne-start', 'se-start', 'sw-start', 'nw-start'): P['water-' + k] = lambda k=k: water_runway(k)
    P['deck'] = deck; P['water-stand'] = water_stand; P['water-helipad'] = water_pad; P['nothing'] = blank
    P['stand'] = stand; P['helipad'] = helipad; P['grass-stand'] = grass_stand; P['grass-helipad'] = grass_pad
    return P
MIRROR = {'09': '09', '27': '27', '18': '18', '36': '36'}
def place_end(make, e, text):
    """An end piece is painted at u = 1 with a number that reads right from there. Mirroring turns a number round, so for the
    ends that need a mirror the number is painted mirrored first."""
    global digits; keep = digits
    if e in ('ne', 'se') and text:                                 # ne: mirrored along u; se: swapped (v = 1)
        digits = lambda t, h: keep(t, h).transpose(Image.FLIP_LEFT_RIGHT)
    try: img = make(text)
    finally: digits = keep
    if e == 'ne': return img[:, ::-1]
    if e == 'se': return np.swapaxes(img, 0, 1)
    if e == 'nw': return np.swapaxes(img[:, ::-1], 0, 1)           # mirrored twice: the number is right again
    return img
def one(job):
    name, folder = job; o = lay(np.ascontiguousarray(pictures()[name]()))
    for z, a in o.items(): Image.fromarray(a, 'RGBA').save('%s/%s@%d.png' % (folder, name, z), compress_level=3)
    return name
if __name__ == '__main__':
    from multiprocessing import Pool
    out = sys.argv[1]; os.makedirs(out, exist_ok=True); names = [n for n in pictures() if len(sys.argv) < 3 or any(w in n for w in sys.argv[2:])]
    with Pool(min(4, os.cpu_count())) as p: done = p.map(one, [(n, out) for n in names], 1)
    json.dump({n: {'4': [-124, -2], '2': [-62, -1], '1': [-31, 0]} for n in pictures()}, open(out + '/places.json', 'w'), indent=0); print(len(done), 'pictures')

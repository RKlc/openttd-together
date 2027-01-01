#!/usr/bin/env python3
"""The new ground of the three lands, drawn as surfaces with a height and a light from the right, the same on all four sides after sixteen squares.
    python3 ground.py <folder> [sand|steppe|grass|rough|earth|snow|rock|sandrock|snowrock]... [look]          needs numpy, SciPy and Pillow
Each picture is made from straight above (x of the map downwards, y to the right, Q points to a square) and then turned as the game sees the ground; the blades of grass are drawn after that, for they stand.
ground_<name>.dat: 4096 x 2048, red, green, blue and the height that decides which of two grounds lies on top where they meet; six sizes, each half as large as the one before.
<name>-look.png: a part of it as it is seen nearest, and the whole."""
import sys, os, numpy as np
from PIL import Image
from scipy import fft, ndimage
OUT = sys.argv[1]; ONLY = [a for a in sys.argv[2:] if a != 'look']; LOOK = 'look' in sys.argv
N, Q = 16, 160; P = N * Q; WORK = 2
SUN = np.array([-.34, .74, .62]); SUN = SUN / np.linalg.norm(SUN)
FY = fft.fftfreq(P)[:, None] * P; FX = fft.rfftfreq(P)[None, :] * P                                             # in waves per picture
R_ = np.hypot(FY, FX); A_ = np.arctan2(FY, FX)

def white(seed): return fft.rfft2(np.random.default_rng(seed).standard_normal((P, P)).astype('float32'), workers=WORK)
def back(spec): a = fft.irfft2(spec, s=(P, P), workers=WORK).astype('float32'); a -= a.mean(); return a / a.std()
def band(px, width, seed, angle=None, spread=.3):                                  # waves about so many points long; with an angle only those that run that way
    f = P / px; g = np.exp(-.5 * ((np.log(np.maximum(R_, .5)) - np.log(f)) / width) ** 2); g[0, 0] = 0
    if angle is not None: d = np.angle(np.exp(2j * (A_ - angle))) / 2; g = g * np.exp(-.5 * (d / spread) ** 2)
    return back(white(seed) * g / np.sqrt(np.maximum(R_, 1)))
def cloud(px, seed, fall=1.7):                                                      # soft at every size up to this one
    f = P / px; g = 1 / (1 + (R_ / f) ** 2) ** (fall / 2 + .5); g[0, 0] = 0; return back(white(seed) * g)
def soft(a, r): return ndimage.gaussian_filter(a, r, mode='wrap')
def step(a, low, high): t = np.clip((a - low) / (high - low), 0, 1); return t * t * (3 - 2 * t)
def warp(a, dy, dx):
    y, x = np.mgrid[0:P, 0:P].astype('float32'); return ndimage.map_coordinates(a, [y + dy, x + dx], order=1, mode='grid-wrap')
def light(h):                                                                       # how bright, where flat land is 1. Rows go along x of the map, columns along y
    gx = (np.roll(h, -1, 0) - np.roll(h, 1, 0)) / 2; gy = (np.roll(h, -1, 1) - np.roll(h, 1, 1)) / 2
    return np.maximum(0, (-gx * SUN[0] - gy * SUN[1] + SUN[2]) / np.sqrt(1 + gx * gx + gy * gy)) / SUN[2]
def hollow(h, r): return np.clip((soft(h, r) - h), 0, None)                         # how deep below what lies around
def mix(a, b, t): return a + (np.asarray(b, 'float32') - a) * t[..., None]
def flat(c): return np.ones((P, P, 3), 'float32') * np.asarray(c, 'float32')

def spots(n, seed, r0, r1, where=None, clump=0.):                                   # places and sizes, more where `where` is high
    g = np.random.default_rng(seed); out = []
    while len(out) < n:
        y, x = g.integers(0, P), g.integers(0, P)
        if where is not None and g.random() > where[y, x]: continue
        out.append((y, x, g.uniform(r0, r1) if g.random() > .06 else r1 * 1.5, g.random(), g.random()))
        if clump and g.random() < clump:
            for _ in range(g.integers(2, 7)): out.append((int(y + g.normal(0, 5 * r1)) % P, int(x + g.normal(0, 5 * r1)) % P, g.uniform(r0, r1), g.random(), g.random()))
    return out
def stones(c, h, places, colours, sunk=.35, shadow=.55):                            # round stones that stand in the ground: light on the right, a shadow to the left
    for y, x, r, a, b in places:
        k = int(r * 3.2 + 3); yy, xx = np.mgrid[-k:k + 1, -k:k + 1].astype('float32'); t = a * 3.14; q = .62 + .3 * b
        u = (yy * np.cos(t) + xx * np.sin(t)) / r; v = (-yy * np.sin(t) + xx * np.cos(t)) / (r * q); wob = 1 + .14 * np.sin(3 * np.arctan2(v, u) + 9 * b) + .08 * np.sin(5 * np.arctan2(v, u) + 20 * a)
        d = (u * u + v * v) / wob ** 2; z = np.sqrt(np.clip(1 - d, 0, 1)); iy, ix = (np.arange(y - k, y + k + 1) % P)[:, None], (np.arange(x - k, x + k + 1) % P)[None, :]
        su, sv = ((yy - .30 * r) * np.cos(t) + (xx + .75 * r) * np.sin(t)) / (1.12 * r), (-(yy - .30 * r) * np.sin(t) + (xx + .75 * r) * np.cos(t)) / (1.12 * r * q); sh = np.clip(1.25 - (su * su + sv * sv), 0, 1) * (d > 1) * shadow
        c[iy, ix] *= (1 - sh)[..., None]; on = np.clip((1 - d) * r * .8, 0, 1)
        ny, nx = yy / r * .9, xx / r * .9; lit = np.clip(.50 + .62 * (-.34 * ny + .74 * nx) + .42 * z, .28, 1.35); col = np.asarray(colours[int(b * 997) % len(colours)], 'float32')
        c[iy, ix] = mix(c[iy, ix], 0, on) + (col[None, None, :] * lit[..., None]) * on[..., None]; h[iy, ix] = np.maximum(h[iy, ix], on * 3)
def tufts(c, h, places, dark, bright, blades=16, long=1.0, shadow=.45):             # bunches of grass: many short strokes from one root, seen from above and a little from the front
    g = np.random.default_rng(len(places)); lines = np.zeros((P, P), 'float32'); tone = np.zeros((P, P), 'float32'); sh = np.zeros((P, P), 'float32')
    for y, x, r, a, b in places:
        m = int(blades * (.6 + .8 * b)); t = g.uniform(0, 6.283, m); l = r * long * g.uniform(.5, 1.15, m)
        ey, ex = np.cos(t) * l - .55 * r * long, np.sin(t) * l - .55 * r * long                                   # up on the screen is towards less x and less y
        for i in range(m):
            k = max(2, int(np.hypot(ey[i], ex[i]) * 1.4)); s = np.linspace(0, 1, k); py, px = (y + ey[i] * s).astype(int) % P, (x + ex[i] * s).astype(int) % P
            lines[py, px] = 1; tone[py, px] = s * .8 + .2 * g.random() + .22 * np.sin(t[i])
        k = int(r * 1.5 + 2); yy, xx = np.mgrid[-k:k + 1, -k:k + 1]; iy, ix = (np.arange(y - k, y + k + 1) % P)[:, None], (np.arange(x - k, x + k + 1) % P)[None, :]
        sh[iy, ix] = np.maximum(sh[iy, ix], np.clip(1.15 - ((yy - .35 * r) ** 2 + (xx + .55 * r) ** 2) / (r * r * 1.1), 0, 1))
    c *= (1 - shadow * soft(sh, 1.2))[..., None]; a = np.clip(soft(lines, .55) * 1.5, 0, 1); t = ndimage.grey_dilation(tone, 3, mode='wrap'); t = soft(t, .6)
    c[:] = mix(c, 0, a) + mix(flat(dark), bright, np.clip(t, 0, 1)) * a[..., None]; h[:] = np.maximum(h, a * 2.5)
def dots(c, places, colours, r=1.1):
    for y, x, _, a, b in places:
        k = 2; yy, xx = np.mgrid[-k:k + 1, -k:k + 1]; o = np.clip(r + .6 - np.hypot(yy, xx), 0, 1) * .9; iy, ix = (np.arange(y - k, y + k + 1) % P)[:, None], (np.arange(x - k, x + k + 1) % P)[None, :]
        c[iy, ix] = mix(c[iy, ix], colours[int(b * 991) % len(colours)], o)

def sand():
    low = cloud(Q * 4.2, 11); bend = cloud(Q * 1.7, 12); wind = .26                 # the crests run to the lower left of the screen, a little bent, and the sun stands across them
    big = band(Q * 2.3, .34, 13, wind, .42); big = warp(big, 16 * bend, 12 * low); ridge = 1 - np.abs(big) / 1.5; ridge = np.where(ridge > 0, ridge, ridge * .4); dune = soft(ridge, 5) * 15 + 7 * big + 9 * low
    rip = band(12.5, .17, 14, wind + .10, .17); rip = warp(rip, 9 * bend + 3 * big, 7 * low); rip = np.sign(rip) * np.abs(rip) ** .85; much = .35 + .65 * step(cloud(Q * 1.2, 15) + .5 * big, -.9, .9)
    grain, fine = band(3.2, .4, 16), np.random.default_rng(17).standard_normal((P, P)).astype('float32')
    h = dune + .92 * rip * much + .13 * grain; l = light(h); tone = soft(l, 1.0)
    c = flat((197, 153, 99)); c = mix(c, (212, 172, 116), step(dune, -6, 20) * .55); c = mix(c, (176, 126, 76), step(-dune, 2, 20) * .5)
    shade = np.clip(tone, .45, 1.6); c = c * (1 + .62 * (shade - 1))[..., None]; c = mix(c, (118, 78, 52), np.clip(1 - shade, 0, 1) * .5); c *= (1 + .030 * grain + .028 * fine)[..., None]
    c *= (1 - .012 * hollow(h, 9).clip(0, 9))[..., None]
    where = step(low + .4 * bend, .2, 1.6) * .9 + .06; hh = np.zeros((P, P), 'float32')
    def more(o): rocks(o, field(330, 18, 2.2, 8.0, turned(where[..., None])[..., 0], 2.6), [(206, 162, 118), (194, 148, 104), (214, 174, 130), (180, 138, 100)], 19, shadow=.34)
    return c, .5 + .10 * np.clip(dune / 14, -1.5, 1.5) + .10 * rip * much, more

def meadow(seed, base, dry, lush):                                                  # the colours of grass in patches, and the small unevenness of the land
    low, mid, near = cloud(Q * 3.4, seed), cloud(Q * .9, seed + 1), band(46, .6, seed + 2); c = flat(base); c = mix(c, dry, step(low + .6 * mid + .25 * near, .0, 2.1) * .8); c = mix(c, lush, step(-low + .6 * mid, .1, 2.0) * .7)
    l = np.clip(light(3.6 * mid + .75 * near), .5, 1.5); return c * (1 + .42 * (l - 1) + .025 * near)[..., None], low, mid, near

def grass():
    c, low, mid, near = meadow(31, (94, 119, 55), (121, 130, 67), (80, 112, 47)); flower = step(cloud(Q * .6, 37) + .3 * near, 1.35, 2.5)
    def more(o):
        u = coarser(o); col = u[..., :3].copy(); f = turned(np.stack([flower, step(mid + .5 * near, .3, 2.2)], 2)); o[..., :3] *= .66
        blades(o, col, np.ones(u.shape[:2], 'float32'), 38, (3.4, 6.0), tone=(.64, 1.27), heads=(f[..., 0] * .030, [(236, 232, 214), (240, 238, 228), (232, 204, 70), (226, 196, 62), (214, 206, 226)]))
        blades(o, col * np.array((1.10, 1.08, .98), 'float32'), f[..., 1] * .45, 39, (6.0, 9.5), 4.5e5, (.64, 1.34), .5)
    return c, .5 + .12 * near, more

def steppe():                                                                       # between the sand and the grass: dry grass in bunches, the sand between them
    c, sh = sand()[:2]; c = mix(c, (176, 146, 88), np.full((P, P), .40, 'float32')); low, mid = cloud(Q * 2.2, 41), cloud(Q * .5, 42); g, _, _, _ = meadow(43, (150, 140, 76), (176, 156, 90), (120, 128, 62))
    a, b = band(19, .45, 47), band(9, .4, 48); t = step(a + .7 * b + .9 * mid + .6 * low, -.9, .7); c *= (1 - .26 * soft(np.roll(t, (3, -5), (0, 1)), 2.2))[..., None]; hh = np.zeros((P, P), 'float32')
    def more(o):
        rocks(o, field(260, 45, 2.2, 8.0, None, 2.6), [(206, 162, 118), (194, 148, 104), (196, 168, 130), (180, 138, 100)], 46, shadow=.34); f = turned(np.concatenate([g, t[..., None], step(mid + low, .2, 2.0)[..., None]], 2)); blades(o, f[..., :3], f[..., 3] ** 1.5 * .95, 44, (4.0, 7.6), 2.6e6, (.52, 1.36), .5); blades(o, f[..., :3] * np.array((1.16, 1.10, 1.0), 'float32'), f[..., 4] * f[..., 3] * .6, 49, (7.0, 11.5), 5e5, (.5, 1.42), .6)
    return c, .5 + .22 * (t - .5), more

def rough():                                                                        # below the trees: tall grass, moss, old leaves, twigs
    c, low, mid, near = meadow(51, (86, 92, 48), (112, 100, 58), (66, 88, 40)); leaf = step(cloud(Q * .45, 56) + .4 * near, .1, 1.7); ground = mix(c * .78, (94, 80, 50), leaf * .8); hh = np.zeros((P, P), 'float32')
    dots(ground, spots(26000, 58, 1, 1, leaf * .92 + .06), [(138, 108, 62), (118, 92, 52), (152, 124, 72), (92, 74, 44), (124, 110, 60), (80, 66, 40), (146, 104, 58)], 1.15); stones(ground, hh, spots(120, 60, 1.4, 3.4, None, .2), [(138, 134, 120), (120, 116, 104)], shadow=.45); g = np.random.default_rng(61)
    for _ in range(420):                                                            # twigs
        y, x, t, l = g.uniform(0, P), g.uniform(0, P), g.uniform(0, 6.28), g.uniform(5, 15); s = np.linspace(0, 1, int(l * 1.5)); py, px = (y + np.cos(t) * l * s + 1.2 * np.sin(4 * s)).astype(int) % P, (x + np.sin(t) * l * s).astype(int) % P
        ground[(py + 1) % P, (px - 1) % P] *= .72; ground[py, px] = (112, 90, 64)
    def more(o):
        f = turned(np.concatenate([c, (1 - leaf)[..., None], step(mid + .6 * near, -.4, 1.8)[..., None]], 2)); blades(o, f[..., :3], f[..., 3] * .85 + .06, 62, (4.0, 7.6), 2.5e6, (.58, 1.25), .5); blades(o, f[..., :3] * np.array((1.16, 1.08, .96), 'float32'), f[..., 4] * .6, 63, (7.0, 11.5), 5e5, (.56, 1.34), .55)
    return ground, .5 + .12 * near, more

def earth():
    low, big, mid, small, grain = cloud(Q * 4, 71), cloud(Q * 1.6, 72), cloud(Q * .5, 73), band(16, .5, 74), band(4, .45, 75); fine = np.random.default_rng(76).standard_normal((P, P)).astype('float32')
    h = 2.4 * mid + .75 * small + .30 * grain; l = np.clip(light(h), .4, 1.7); c = flat((116, 89, 59)); c = mix(c, (138, 110, 75), step(low + .6 * big, 0, 2) * .6); c = mix(c, (92, 68, 44), step(-low - .6 * big, 0, 2) * .55)
    c *= (1 + .55 * (l - 1) + .05 * grain + .035 * fine)[..., None]; hh = np.zeros((P, P), 'float32'); stones(c, hh, spots(1500, 77, 1.1, 3.1, None, .25), [(142, 132, 116), (158, 146, 128), (126, 110, 90), (150, 124, 92)], shadow=.45); weed = step(mid + .5 * small, 1.0, 2.6)
    def more(o): f = turned(weed[..., None]); blades(o, np.ones(f.shape[:2] + (3,), 'float32') * np.array((104, 116, 58), 'float32'), f[..., 0] * .4, 78, (3.5, 7.0), 1.6e6, (.5, 1.3), .6)
    return c, .5 + .10 * h / 2.4, more

def snow():                                                                         # drifts that the wind has made, calm enough to read a railway on them
    low, bend = cloud(Q * 4.0, 81), cloud(Q * 1.5, 82); wind = .30; big = band(Q * 1.9, .42, 83, wind, .55); big = warp(big, 16 * bend, 14 * low); ridge = soft(1 - np.abs(big) / 1.4, 6)
    sas = band(30, .40, 84, wind, .28); sas = warp(sas, 9 * bend, 9 * low); much = step(cloud(Q * 1.1, 85), -.1, 1.6); fine, grain = np.random.default_rng(86).standard_normal((P, P)).astype('float32'), band(4, .5, 87)
    h = 7.5 * low + 4.2 * big + 4.5 * ridge + .78 * sas * much + .06 * grain; l = np.clip(soft(light(h), 1.1), .5, 1.5)
    c = flat((217, 224, 234)); c = mix(c, (172, 189, 214), np.clip((1.0 - l) * 2.1, 0, 1) * .8); c = mix(c, (238, 240, 241), np.clip((l - 1.0) * 2.6, 0, 1)); c = mix(c, (196, 208, 226), np.clip(hollow(h, 16) / 6, 0, 1) * .4)
    c += (1.3 * fine + 1.3 * grain)[..., None]; c = np.clip(c, 0, 255); g = np.random.default_rng(88); sp = g.integers(0, P, (1800, 2)); c[sp[:, 0], sp[:, 1]] = 255
    for k in range(5):                                                              # the tracks of a hare or a fox
        y, x, t = g.uniform(0, P), g.uniform(0, P), g.uniform(0, 6.28)
        for i in range(int(g.uniform(40, 90))):
            t += g.normal(0, .07); y += np.cos(t) * 9; x += np.sin(t) * 9; s = 1.7 * (1 if i % 2 else -1); q, p = int(y + np.sin(t) * s) % P, int(x - np.cos(t) * s) % P
            for a, b, m in ((0, 0, .80), (0, 1, .84), (1, 0, .86), (1, 1, .88), (0, 2, 1.03)): c[(q + a) % P, (p + b) % P] = c[(q + a) % P, (p + b) % P] * m + np.array((0, 3, 10)) * (1 - min(m, 1)) * 2
    return c, .5 + .12 * np.clip(h / 9, -2, 2), None

GREY = [(176, 171, 160), (158, 153, 143), (186, 180, 166), (146, 141, 133), (168, 157, 139)]; RED = [(196, 148, 104), (178, 130, 90), (208, 164, 118), (164, 118, 84), (188, 142, 108)]
def gravel(c, seed, colour, much):                                                  # the earth between broken stones
    a, b, m = band(16, .5, seed), band(4, .45, seed + 1), cloud(Q * .5, seed + 2); g = flat(colour) * (1 + .06 * a + .05 * b + .05 * m)[..., None]; g *= (1 + .55 * (np.clip(light(2.2 * m + .7 * a + .3 * b), .4, 1.6) - 1))[..., None]; return mix(c, 0, much) + g * much[..., None]
def rock():                                                                         # broken rock between grass
    c, low, mid, near = meadow(91, (96, 110, 56), (120, 122, 70), (82, 106, 48)); bare = step(cloud(Q * .45, 93) + .5 * mid + .3 * near, .1, 1.1); ground = gravel(c * .8, 97, (122, 108, 84), bare * .9); big = step(cloud(Q * .9, 92) + .4 * mid, -.9, 1.0)
    def more(o):
        f = turned(np.concatenate([c, (1 - bare)[..., None], big[..., None]], 2)); rocks(o, field(15000, 98, 2.0, 7.0, f[..., 4] * .9 + .08), GREY, 99); blades(o, f[..., :3], f[..., 3] * .85, 96, (3.6, 6.6), 2.2e6, (.62, 1.27), .45); rocks(o, field(3000, 94, 9, 37, f[..., 4] * .95 + .04), GREY, 95, moss=(104, 116, 62))
    return ground, .5 + .10 * near, more
def sandrock():                                                                     # the same in the desert
    c, h = sand()[:2]; bare = step(cloud(Q * .45, 103) + .3 * band(46, .6, 104), .2, 1.2); c = gravel(c, 107, (176, 134, 90), bare * .7); big = step(cloud(Q * .9, 102), -.9, 1.0)
    def more(o): f = turned(big[..., None]); rocks(o, field(12000, 108, 2.0, 7.0, f[..., 0] * .9 + .08), RED, 109); rocks(o, field(2800, 105, 9, 37, f[..., 0] * .95 + .04), RED, 106)
    return c, h, more
def snowrock():                                                                     # and in the snow, which lies on top of them
    c, h = snow()[:2]; big = step(cloud(Q * .9, 112), -.9, 1.0)
    def more(o): f = turned(big[..., None]); rocks(o, field(6000, 118, 2.5, 8.0, f[..., 0] * .9 + .05), GREY, 119, cap=(216, 223, 233), shadow=.24); rocks(o, field(2800, 115, 10, 40, f[..., 0] * .95 + .04), GREY, 116, cap=(220, 227, 236), shadow=.30)
    return c, h, more

def blades(o, colours, much, seed, long=(4.0, 7.5), count=2.9e6, tone=(.50, 1.34), lean=.38, heads=None):
    """Grass that stands: short strokes upwards on the screen, dark at the root and bright at the tip, where `much` (1 to 0) lets it grow. `o` is the turned picture, twice as fine; colours and much as it is."""
    h, w = o.shape[:2]; g = np.random.default_rng(seed); n = int(count); y, x = g.integers(0, h, n), g.integers(0, w, n); keep = g.random(n) < much[y // 2, x // 2]; y, x = y[keep], x[keep]; n = len(y)
    col = colours[y // 2, x // 2] * (1 + .13 * g.standard_normal(n).astype('float32'))[:, None]; col[:, 0] *= 1 + .07 * g.standard_normal(n); l = g.uniform(*long, n) * 2; t = g.normal(0, lean, n); sunny = 1 + .22 * np.clip(-t, -1, 1)
    k = int(max(long) * 2) + 1
    for i in range(k):
        q = i / (k - 1); yy = (y - l * q).astype(int) % h; xx = (x + np.sin(t) * l * q * (.6 + .6 * q)).astype(int) % w; v = np.clip(col * ((tone[0] + (tone[1] - tone[0]) * q ** .8) * sunny)[:, None], 0, 255); o[yy, xx, :3] = v
        if q < .55: o[yy, (xx + 1) % w, :3] = v
    if heads is not None:                                                           # flowers and seeds on the tips of some
        where, kinds = heads; on = np.nonzero(g.random(n) < where[y // 2, x // 2])[0]; kind = np.asarray(kinds, 'float32')[g.integers(0, len(kinds), len(on))]; yy = (y[on] - l[on]).astype(int); xx = (x[on] + np.sin(t[on]) * l[on] * 1.2).astype(int)
        for a in (0, 1):
            for b in (0, 1): o[(yy + a) % h, (xx + b) % w, :3] = kind
def rocks(o, places, colours, seed, flat_=.62, moss=None, cap=None, shadow=.46):
    """Stones with edges, each a body between planes, drawn as the game sees them: a place on the screen is a line through the world, and where it first meets the body is what one sees. `places`: (x, y, size) in points of the finer picture."""
    h, w = o.shape[:2]; g = np.random.default_rng(seed); look = np.array((1., 1., 2.)) / 6 ** .5
    for px, py, r in sorted(places, key=lambda q: q[1]):
        n = 15; a = np.linspace(0, 6.283, n, False) + g.uniform(0, .5, n); el = g.uniform(-.05, 1.25, n); N_ = np.stack([np.cos(a) * np.cos(el), np.sin(a) * np.cos(el), np.sin(el)], 1); N_ = np.concatenate([N_, [[g.normal(0, .18), g.normal(0, .18), 1.]]]); N_ /= np.linalg.norm(N_, axis=1)[:, None]
        sx_, sy_ = g.uniform(.75, 1.25), g.uniform(.75, 1.25); D = g.uniform(.74, 1.0, n + 1); D[-1] = g.uniform(.55, .85); D *= np.sqrt((N_[:, 0] * sx_) ** 2 + (N_[:, 1] * sy_) ** 2 + (N_[:, 2] * flat_) ** 2)
        k = int(3.0 * r) + 3; yy, xx = np.mgrid[-k:k + 1, -k:k + 1].astype('float32'); a_, b_ = xx / r, yy / r * 2                                  # across and down: y - x and x + y - z, in sizes of the stone
        P0 = np.stack([(b_ - a_) / 2, (b_ + a_) / 2, np.zeros_like(a_)], 2)
        def hit(origin, d):                                                          # from where to where a line lies in the body above the ground, and the plane at its end
            nd = N_ @ d; lo = np.full(a_.shape, -1e9); hi = np.full(a_.shape, 1e9); which = np.zeros(a_.shape, int)
            for i in range(n + 1):
                c = D[i] - origin @ N_[i]
                if nd[i] > 1e-6: t = c / nd[i]; m = t < hi; hi = np.where(m, t, hi); which = np.where(m, i, which)
                elif nd[i] < -1e-6: lo = np.maximum(lo, c / nd[i])
                else: hi = np.where(c < 0, -1e9, hi)
            lo = np.maximum(lo, (0 - origin[..., 2]) / d[2]); return lo, hi, which
        lo, hi, which = hit(P0, look); on = hi > lo; slo, shi, _ = hit(P0, SUN); dark = (shi > np.maximum(slo, .02)) & ~on; iy, ix = ((np.arange(py - k, py + k + 1)) % h)[:, None], ((np.arange(px - k, px + k + 1)) % w)[None, :]
        cell = o[iy, ix, :3].copy(); cell *= (1 - shadow * ndimage.gaussian_filter(dark.astype('float32'), max(.6, r * .07)))[..., None]
        top = P0 + hi[..., None] * look; nn = N_[which]; lit = np.clip(.44 + .78 * (nn @ SUN), .30, 1.28); rough_ = g.normal(0, .045, a_.shape) + .07 * np.sin(top[..., 0] * 7 + 4 * np.sin(top[..., 1] * 5)) * np.cos(top[..., 2] * 11); col = np.asarray(colours[g.integers(len(colours))], 'float32') * g.uniform(.9, 1.1)
        foot = np.clip(top[..., 2] / .28, 0, 1); c = col * ((lit + rough_) * (.62 + .38 * foot))[..., None]
        if moss is not None: t = np.clip((nn[..., 2] - .62) * 3 + g.normal(0, .25, a_.shape), 0, 1) * g.uniform(0, .75); c = c * (1 - t[..., None]) + np.asarray(moss) * (lit * t)[..., None]
        if cap is not None: t = np.clip((nn[..., 2] - .60) * 5 + .5 * np.sin(top[..., 0] * 6 + top[..., 1] * 4), 0, 1); c = c * (1 - t[..., None]) + np.asarray(cap) * (np.clip(.80 + .22 * lit, 0, 1.02) * t)[..., None]
        cover = np.clip(ndimage.uniform_filter(on.astype('float32'), 2), 0, 1)[..., None]; edge = on[..., None]; o[iy, ix, :3] = np.where(edge, c * np.maximum(cover, .8) + cell * (1 - np.maximum(cover, .8)), cell)
def field(n, seed, small, large, where=None, power=2.2):                             # places of stones on the finer picture, many small ones and a few large ones, in groups
    g = np.random.default_rng(seed); out = []
    while len(out) < n:
        x, y = int(g.integers(0, 8192)), int(g.integers(0, 4096))
        if where is not None and g.random() > where[y // 2, x // 2]: continue
        r = small + (large - small) * g.random() ** power; out.append((x, y, r))
        for _ in range(int(r > (small + large) / 2) * g.integers(2, 6)): t, q = g.uniform(0, 6.28), r * g.uniform(1.1, 2.4); out.append((int(x + np.cos(t) * q * 1.4) % 8192, int(y + np.sin(t) * q * .7) % 4096, r * g.uniform(.18, .5)))
    return out
def finer(o): return np.repeat(np.repeat(o, 2, 0), 2, 1)
def coarser(o): return o.reshape(o.shape[0] // 2, 2, o.shape[1] // 2, 2, o.shape[2]).mean((1, 3))

def turned(plan):                                                                   # as the game sees it: one square along x goes 128 to the left and 64 down
    h, w = 2048, 4096; out = np.zeros((h, w, plan.shape[2]), 'float32')
    for dy in (.25, .75):
        for dx in (.25, .75):
            sy, sx = np.mgrid[0:h, 0:w].astype('float32'); sx += dx; sy += dy; a, b = (sy / 64 - sx / 128) / 2 * Q, (sy / 64 + sx / 128) / 2 * Q
            for k in range(plan.shape[2]): out[..., k] += ndimage.map_coordinates(plan[..., k], [a, b], order=1, mode='grid-wrap') / 4
    return out

ALL = dict(sand=sand, steppe=steppe, grass=grass, rough=rough, earth=earth, snow=snow, rock=rock, sandrock=sandrock, snowrock=snowrock)
if __name__ == '__main__':
    os.makedirs(OUT, exist_ok=True)
    for name in ONLY or ALL:
        c, top, more = ALL[name](); plan = np.concatenate([np.clip(c, 0, 255), np.clip(top * 255, 1, 255)[..., None].astype('float32')], 2); o = turned(plan)
        if more: o = finer(o); more(o); o = coarser(o)
        with open('%s/ground_%s.dat' % (OUT, name), 'wb') as f:
            a = o
            for i in range(6):                                                      # from far away the dunes and drifts are calmer, or one sees the picture repeat
                calm = (1, 1, 1, .85, .68, .55)[i] if name in ('sand', 'sandrock', 'snow', 'snowrock', 'steppe') else (1, 1, 1, .9, .8, .7)[i]; m = a[..., :3].mean((0, 1)); far = a.copy(); far[..., :3] = m + (a[..., :3] - m) * calm
                f.write(np.clip(far + .5, 0, 255).astype('uint8').tobytes()); a = a.reshape(a.shape[0] // 2, 2, a.shape[1] // 2, 2, 4).mean((1, 3))
        m = o[..., :3].reshape(-1, 3); print(name, 'average', m.mean(0).round(), 'spread', m.std(0).round(1), flush=True)
        if LOOK:
            im = Image.fromarray(np.clip(o[..., :3], 0, 255).astype('uint8')); s = Image.new('RGB', (1288, 1296)); s.paste(im.crop((600, 500, 1880, 1140)), (0, 0)); s.paste(im.resize((1280, 640), Image.LANCZOS), (0, 648)); s.crop((0, 0, 1280, 1288)).save('%s/%s-look.png' % (OUT, name))

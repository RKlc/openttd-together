#!/usr/bin/env python3
"""The ground of the three lands, drawn in the size of what stands on it: a square is ten metres wide, so a metre is 16 points, a parked car 67 long and a blade of grass two or three.
    python3 ground.py <folder> [grass|rough|earth|meadow|sand|steppe|snow|sandrock|snowrock]... [look]          needs numpy, SciPy and Pillow
It is calm by and large, and what gives it life is small: tufts, flowers, pebbles, dry bushes, low waves in the sand. So it does not draw the eye away from what people have built on it.
Each picture is made from straight above (x of the map downwards, y to the right, Q points to a square) and then turned as the game sees the ground; blades of grass and stones are drawn after that, for they stand. The light comes from the right.
It is the same on all four sides after sixteen squares, so the rectangle shows everything twice, the second time half the width to the right and half the height lower. fields.py draws the crops with what stands here.
ground_<name>.dat: 4096 x 2048, red, green, blue and the height that decides which of two grounds lies on top where they meet, a byte each, row by row.
<name>-look.png: a part of it as it is seen nearest, and the whole."""
import sys, os, numpy as np
from PIL import Image
from scipy import fft, ndimage
N, Q = int(os.environ.get('SQUARES', 16)), 160; P = N * Q; H, W = N * 128, N * 256; WORK = 2           # so many squares along each axis; points from straight above; the turned picture
SUN = np.array([-.34, .74, .62]); SUN = SUN / np.linalg.norm(SUN)
FY = fft.fftfreq(P)[:, None] * P; FX = fft.rfftfreq(P)[None, :] * P                                             # in waves per picture
R_ = np.hypot(FY, FX); A_ = np.arctan2(FY, FX)

# ---- surfaces that go on without a seam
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
def mix(a, b, t): return a + (np.asarray(b, 'float32') - a) * t[..., None]
def flat(c): return np.ones((P, P, 3), 'float32') * np.asarray(c, 'float32')
def soil(seed, base, wide, mid_, rise=1.0):                                          # a surface of one colour: wide soft patches, smaller ones, and a little unevenness. wide and mid_ are parts of the brightness
    low, mid, near = cloud(Q * 3.6, seed), cloud(Q * 1.0, seed + 1), band(40, .6, seed + 2); c = flat(base)
    l = np.clip(light(rise * (1.5 * mid + .28 * near)), .8, 1.2); return c * (1 + wide * low + mid_ * mid + .30 * (l - 1))[..., None], low, mid, near
def grain(c, seed, much, px=2.6):
    a, f = band(px, .45, seed), np.random.default_rng(seed + 1).standard_normal((P, P)).astype('float32'); return c * (1 + much * a + .6 * much * f)[..., None]

# ---- small things, seen from straight above
def spots(n, seed, r0, r1, where=None, clump=0.):                                   # places and sizes, more where `where` is high
    g = np.random.default_rng(seed); out = []
    while len(out) < n:
        y, x = g.integers(0, P), g.integers(0, P)
        if where is not None and g.random() > where[y, x]: continue
        out.append((y, x, g.uniform(r0, r1) if g.random() > .06 else r1 * 1.5, g.random(), g.random()))
        if clump and g.random() < clump:
            for _ in range(g.integers(2, 7)): out.append((int(y + g.normal(0, 5 * r1)) % P, int(x + g.normal(0, 5 * r1)) % P, g.uniform(r0, r1), g.random(), g.random()))
    return out
def stones(c, places, colours, shadow=.55):                                         # round stones that stand in the ground: light on the right, a shadow to the left
    for y, x, r, a, b in places:
        k = int(r * 3.2 + 3); yy, xx = np.mgrid[-k:k + 1, -k:k + 1].astype('float32'); t = a * 3.14; q = .62 + .3 * b
        u = (yy * np.cos(t) + xx * np.sin(t)) / r; v = (-yy * np.sin(t) + xx * np.cos(t)) / (r * q); wob = 1 + .14 * np.sin(3 * np.arctan2(v, u) + 9 * b) + .08 * np.sin(5 * np.arctan2(v, u) + 20 * a)
        d = (u * u + v * v) / wob ** 2; z = np.sqrt(np.clip(1 - d, 0, 1)); iy, ix = (np.arange(y - k, y + k + 1) % P)[:, None], (np.arange(x - k, x + k + 1) % P)[None, :]
        su, sv = ((yy - .30 * r) * np.cos(t) + (xx + .75 * r) * np.sin(t)) / (1.12 * r), (-(yy - .30 * r) * np.sin(t) + (xx + .75 * r) * np.cos(t)) / (1.12 * r * q); sh = np.clip(1.25 - (su * su + sv * sv), 0, 1) * (d > 1) * shadow
        c[iy, ix] *= (1 - sh)[..., None]; on = np.clip((1 - d) * r * .8, 0, 1)
        ny, nx = yy / r * .9, xx / r * .9; lit = np.clip(.50 + .62 * (-.34 * ny + .74 * nx) + .42 * z, .28, 1.35); col = np.asarray(colours[int(b * 997) % len(colours)], 'float32')
        c[iy, ix] = mix(c[iy, ix], 0, on) + (col[None, None, :] * lit[..., None]) * on[..., None]
def dots(c, places, colours, r=1.1):
    for y, x, _, a, b in places:
        k = 2; yy, xx = np.mgrid[-k:k + 1, -k:k + 1]; o = np.clip(r + .6 - np.hypot(yy, xx), 0, 1) * .9; iy, ix = (np.arange(y - k, y + k + 1) % P)[:, None], (np.arange(x - k, x + k + 1) % P)[None, :]
        c[iy, ix] = mix(c[iy, ix], colours[int(b * 991) % len(colours)], o)

# ---- things that stand. They are drawn into the turned picture, twice as fine, and all of them twice, as everything in it
def turned(plan):                                                                   # as the game sees it: one square along x goes 128 to the left and 64 down
    out = np.zeros((H, W, plan.shape[2]), 'float32')
    for dy in (.25, .75):
        for dx in (.25, .75):
            sy, sx = np.mgrid[0:H, 0:W].astype('float32'); sx += dx; sy += dy; a, b = (sy / 64 - sx / 128) / 2 * Q, (sy / 64 + sx / 128) / 2 * Q
            for k in range(plan.shape[2]): out[..., k] += ndimage.map_coordinates(plan[..., k], [a, b], order=1, mode='grid-wrap') / 4
    return out
def finer(o): return np.repeat(np.repeat(o, 2, 0), 2, 1)
def coarser(o): return o.reshape(o.shape[0] // 2, 2, o.shape[1] // 2, 2, o.shape[2]).mean((1, 3))
def both(draw):                                                                     # what draw(dy, dx) puts at a place comes once more where the picture shows that place again
    for dy, dx in ((0, 0), (H, W)): draw(dy, dx)
def blades(o, colours, much, seed, long, count, tone, lean):
    """Grass: short strokes upwards on the screen, dark at the root and bright at the tip, where `much` (1 to 0) lets it grow. count: as many on sixteen by sixteen squares. colours and much are as large as the picture, `o` is twice as fine."""
    h, w = o.shape[:2]; g = np.random.default_rng(seed); n = int(count * (N / 16) ** 2 / 2); y, x = g.integers(0, h, n), g.integers(0, w // 2, n); keep = g.random(n) < much[y // 2, x // 2]; y, x = y[keep], x[keep]; n = len(y)
    col = colours[y // 2, x // 2] * (1 + .13 * g.standard_normal(n).astype('float32'))[:, None]; col[:, 0] *= 1 + .07 * g.standard_normal(n); l = g.uniform(*long, n) * 2; t = g.normal(0, lean, n); sunny = 1 + .22 * np.clip(-t, -1, 1); k = int(max(long) * 2) + 1
    for i in range(k):
        q = i / (k - 1); yy = (y - l * q).astype(int); xx = (x + np.sin(t) * l * q * (.6 + .6 * q)).astype(int); v = np.clip(col * ((tone[0] + (tone[1] - tone[0]) * q ** .8) * sunny)[:, None], 0, 255)
        def put(dy, dx):
            o[(yy + dy) % h, (xx + dx) % w, :3] = v
            if q < .55: o[(yy + dy) % h, (xx + dx + 1) % w, :3] = v
        both(put)
def short_grass(o, col, seed, much=None, long=(.9, 2.3), count=5.2e6, tone=(.80, 1.17)): blades(o, col, np.ones(col.shape[:2], 'float32') if much is None else much, seed, long, count, tone, .55)
def rocks(o, places, colours, seed, moss=None, cap=None, shadow=.46):
    """Stones with edges, each a body between planes, drawn as the game sees them: a place on the screen is a line through the world, and where it first meets the body is what one sees. `places`: (x, y, size) in points of the finer picture."""
    h, w = o.shape[:2]; g = np.random.default_rng(seed); look = np.array((1., 1., 2.)) / 6 ** .5
    for px, py, r in sorted(places, key=lambda q: q[1]):
        n = 15; a = np.linspace(0, 6.283, n, False) + g.uniform(0, .5, n); el = g.uniform(-.05, 1.25, n); N_ = np.stack([np.cos(a) * np.cos(el), np.sin(a) * np.cos(el), np.sin(el)], 1); N_ = np.concatenate([N_, [[g.normal(0, .18), g.normal(0, .18), 1.]]]); N_ /= np.linalg.norm(N_, axis=1)[:, None]
        sx_, sy_ = g.uniform(.75, 1.25), g.uniform(.75, 1.25); D = g.uniform(.74, 1.0, n + 1); D[-1] = g.uniform(.55, .85); D *= np.sqrt((N_[:, 0] * sx_) ** 2 + (N_[:, 1] * sy_) ** 2 + (N_[:, 2] * .62) ** 2)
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
        lo, hi, which = hit(P0, look); on = hi > lo; slo, shi, _ = hit(P0, SUN); dark = (shi > np.maximum(slo, .02)) & ~on; dark = ndimage.gaussian_filter(dark.astype('float32'), max(.6, r * .07))
        top = P0 + hi[..., None] * look; nn = N_[which]; lit = np.clip(.44 + .78 * (nn @ SUN), .30, 1.28); rough_ = g.normal(0, .045, a_.shape) + .07 * np.sin(top[..., 0] * 7 + 4 * np.sin(top[..., 1] * 5)) * np.cos(top[..., 2] * 11); col = np.asarray(colours[g.integers(len(colours))], 'float32') * g.uniform(.9, 1.1)
        foot = np.clip(top[..., 2] / .28, 0, 1); c = col * ((lit + rough_) * (.62 + .38 * foot))[..., None]
        if moss is not None: t = np.clip((nn[..., 2] - .62) * 3 + g.normal(0, .25, a_.shape), 0, 1) * g.uniform(0, .75); c = c * (1 - t[..., None]) + np.asarray(moss) * (lit * t)[..., None]
        if cap is not None: t = np.clip((nn[..., 2] - .60) * 5 + .5 * np.sin(top[..., 0] * 6 + top[..., 1] * 4), 0, 1); c = c * (1 - t[..., None]) + np.asarray(cap) * (np.clip(.80 + .22 * lit, 0, 1.02) * t)[..., None]
        cover = np.maximum(np.clip(ndimage.uniform_filter(on.astype('float32'), 2), 0, 1)[..., None], .8)
        def put(dy, dx):
            iy, ix = ((np.arange(py - k, py + k + 1) + dy) % h)[:, None], ((np.arange(px - k, px + k + 1) + dx) % w)[None, :]; cell = o[iy, ix, :3] * (1 - shadow * dark)[..., None]; o[iy, ix, :3] = np.where(on[..., None], c * cover + cell * (1 - cover), cell)
        both(put)
def field(n, seed, small, large, where):                                             # places of stones, many small ones and a few large ones, in groups. n: as many in the whole picture, which shows each of them twice
    g = np.random.default_rng(seed); out = []
    while len(out) < n // 2:
        x, y = int(g.integers(0, W)), int(g.integers(0, 2 * H))
        if g.random() > where[y // 2, x // 2]: continue
        r = small + (large - small) * g.random() ** 2.2; out.append((x, y, r))
        for _ in range(int(r > (small + large) / 2) * g.integers(2, 6)): t, q = g.uniform(0, 6.28), r * g.uniform(1.1, 2.4); out.append((int(x + np.cos(t) * q * 1.4), int(y + np.sin(t) * q * .7), r * g.uniform(.18, .5)))
    return out

# ---- the grounds
GREEN, TAN = (91, 114, 54), (181, 151, 109)
def grass():
    c, low, mid, near = soil(31, GREEN, .034, .036); c = mix(c, (118, 122, 66), step(low + .7 * mid + .2 * near, .2, 2.4) * .52); c = mix(c, (78, 106, 46), step(-low + .7 * mid, .2, 2.3) * .46); c = grain(c, 36, .030)
    tuft, clover, bare = step(band(26, .5, 131) + .5 * mid, .9, 2.1), step(cloud(Q * .33, 132), 1.1, 2.0), step(cloud(Q * .20, 133) + .35 * low, 1.80, 2.7); c = mix(c, (74, 102, 50), clover * .30); c = mix(c, (124, 106, 74), bare * .55)
    def more(o):
        u = coarser(o); col = u[..., :3].copy(); o[..., :3] *= .90; f = turned(np.stack([tuft, clover, bare, step(cloud(Q * .5, 37), .8, 2.2)], 2)); short_grass(o, col, 38, 1 - .8 * f[..., 2])
        blades(o, col * np.array((1.05, 1.03, .95), 'float32'), f[..., 0] * .34, 39, (2.0, 3.6), 7e5, (.74, 1.20), .55)
        g = np.random.default_rng(40); n = 30000; y, x = g.integers(0, 2 * H, n), g.integers(0, W, n); on = g.random(n) < f[y // 2, x // 2, 3] * .45; y, x = y[on], x[on]; kinds = np.array([(222, 218, 200), (214, 190, 84), (206, 204, 190)], 'float32'); k = kinds[g.integers(0, 3, len(y))]     # flowers: one point each, at the nearest zoom only
        def put(dy, dx):
            for a in (0, 1):
                for b in (0, 1): at = (y + a + dy) % (2 * H), (x + b + dx) % (2 * W); o[at[0], at[1], :3] = k * .8 + o[at[0], at[1], :3] * .2
        both(put)
    return c, .5 + .10 * near, more
def rough():                                                                        # below trees: a little darker, leaves and needles of their true size
    c, low, mid, near = soil(51, tuple(v * k for v, k in zip(GREEN, (.93, .84, .90))), .022, .030); leaf = step(cloud(Q * .5, 56) + .4 * near, .2, 1.9); c = mix(c, (96, 86, 54), leaf * .46); c = grain(c, 57, .045)
    dots(c, spots(15000, 58, 1, 1, leaf * .9 + .06), [(122, 98, 60), (106, 86, 52), (132, 110, 68), (92, 78, 48)], .5)
    def more(o): u = coarser(o); f = turned(np.stack([leaf, step(mid + .6 * near, -.2, 1.8)], 2)); o[..., :3] *= .92; short_grass(o, u[..., :3].copy(), 62, .95 - .55 * f[..., 0], (1.2, 3.0), 4.2e6, (.76, 1.18))
    return c, .5 + .10 * near, more
def earth():
    low, mid, near = cloud(Q * 3.2, 71), cloud(Q * .6, 73), band(18, .5, 74); c = flat((124, 107, 73)); c *= (1 + .03 * low + .03 * mid + .018 * near)[..., None]; c *= (1 + .30 * (np.clip(light(.9 * mid + .25 * near), .7, 1.3) - 1))[..., None]; c = grain(c, 76, .038)
    stones(c, spots(1800, 77, .6, 1.5, None, .25), [(142, 128, 108), (128, 110, 88), (98, 78, 56)], shadow=.3); weed = step(mid + .5 * near, .9, 2.4)
    def more(o): f = turned(weed[..., None]); blades(o, np.ones(f.shape[:2] + (3,), 'float32') * np.array(GREEN, 'float32'), f[..., 0] * .5 + .22, 78, (1.0, 2.6), 3.4e6, (.78, 1.18), .6)
    return c, .5 + .10 * near, more
def meadow():                                                                       # mown, with the hay raked into rows. The haycocks are small pictures of their own, see hay.py
    low, mid, near = cloud(Q * 2.6, 210), cloud(Q * .7, 211), band(14, .5, 212); c = flat((132, 138, 70)) * (1 + .03 * low + .03 * mid + .02 * near)[..., None]; y = np.mgrid[0:P, 0:P][1].astype('float32')
    swath = np.sign(np.sin(2 * np.pi * (y + 5 * mid) / (Q / 4))) * .5; c *= (1 + .035 * soft(swath, 2.5))[..., None]; c = mix(c, (150, 146, 84), step(mid + .6 * near, .6, 2.2) * .35); c = grain(c, 213, .035)
    def more(o): u = coarser(o); blades(o, u[..., :3].copy(), np.ones((H, W), 'float32'), 214, (.7, 1.7), 4.6e6, (.84, 1.15), .6)
    return c, .62 + .06 * near, more
def sand():                                                                         # firm sand as around a town: a crisp grain, ripples a hand wide here and there, land that is hardly uneven
    low, bend = cloud(Q * 4.2, 11), cloud(Q * 1.7, 12); big = soft(warp(band(Q * 1.5, .40, 13, .26, .40), 14 * bend, 10 * low), 6); mid, near = cloud(Q * .8, 14), band(30, .55, 15, .30, .6); c = flat(TAN); c *= (1 + .010 * low + .010 * mid)[..., None]
    c = mix(c, np.array(TAN) * (1.05, 1.06, 1.07), step(low + .5 * mid, .2, 2.4) * .30); c = mix(c, np.array(TAN) * (.95, .94, .92), step(-low + .5 * mid, .2, 2.4) * .30)
    l = np.clip(light(.8 * big + .15 * near), .75, 1.25); c *= (1 + .42 * (l - 1))[..., None]; where = step(cloud(Q * .8, 25) + .25 * big, -.3, 1.5)
    rip = warp(band(5.4, .16, 24, .36, .17), 6 * bend + 2.5 * near, 5 * low); rip = np.sign(rip) * np.abs(rip) ** .8; c *= (1 + .040 * rip * where)[..., None]; c = grain(c, 16, .038, 2.2)
    stones(c, spots(3400, 18, .6, 1.6, step(mid + low, -.3, 1.8) * .9 + .06, .25), [tuple(v * k for v in TAN) for k in (.72, .80, 1.10, .62, .90)], shadow=.30); bush = spots(360, 26, 1.8, 4.4, step(mid - .3 * low, .4, 1.7) * .95 + .03, .35)
    def more(o):
        g = np.random.default_rng(27)                                                # dry bushes, knee high, with their own small shadow
        for y, x, r, a, b in bush:
            sx, sy = int((x - y) / Q * 256), int((x + y) / Q * 128); k = int(r * 5) + 2; yy, xx = np.mgrid[-k:k + 1, -k:k + 1]; sh = np.clip(1.2 - ((xx + 1.5 * r) / (2.4 * r)) ** 2 - ((yy - .3 * r) / (.9 * r)) ** 2, 0, 1); col = np.array((112, 108, 70) if a < .5 else (134, 116, 80), 'float32'); twigs = []
            for _ in range(int(26 + 30 * b)):
                t = g.normal(0, .75); l = r * 2 * g.uniform(.5, 1.15); m = max(2, int(l * 1.3)); s = np.linspace(0, 1, m); twigs.append(((sy - np.cos(t) * l * s + g.normal(0, .5)).astype(int), (sx + np.sin(t) * l * s * 1.3 + g.normal(0, 1.1)).astype(int), col * (.70 + .46 * s)[:, None]))
            def put(dy, dx):
                iy, ix = (np.arange(sy - k, sy + k + 1) + dy) % (2 * H), (np.arange(sx - k, sx + k + 1) + dx) % (2 * W); o[iy[:, None], ix[None, :], :3] *= (1 - .26 * sh)[..., None]
                for py, px, v in twigs: o[(py + dy) % (2 * H), (px + dx) % (2 * W), :3] = v
            both(put)
    return c, .5 + .08 * np.clip(big / 2, -1.5, 1.5) + .06 * near, more
def steppe():                                                                       # between the sand and the grass: short dry grass, the sand between it
    c = sand()[0]; low, mid = cloud(Q * 2.2, 41), cloud(Q * .5, 42); g = soil(43, tuple((np.array(GREEN) * .55 + np.array((158, 142, 86)) * .45)), .02, .03)[0]; t = step(band(15, .5, 47) + .9 * mid + .6 * low, -.8, 1.1); c = mix(c, g, t * .55)
    def more(o): f = turned(np.concatenate([g, t[..., None]], 2)); blades(o, f[..., :3], f[..., 3] ** 1.3 * .9, 44, (1.0, 2.7), 4.0e6, (.76, 1.20), .55)
    return c, .5 + .22 * (t - .5), more
def snow():                                                                         # low drifts, and the tracks of a hare in their true size
    low, bend = cloud(Q * 4.0, 81), cloud(Q * 1.5, 82); big = soft(warp(band(Q * 1.9, .42, 83, .30, .55), 16 * bend, 14 * low), 8); near = warp(band(22, .45, 84, .30, .30), 7 * bend, 7 * low); much = step(cloud(Q * 1.1, 85), .1, 1.8)
    h = 1.5 * low + 1.3 * big + .20 * near * much; l = np.clip(soft(light(h), 1.0), .7, 1.3); c = flat((219, 225, 234)); c = mix(c, (186, 200, 220), np.clip((1.0 - l) * 2.2, 0, 1) * .6); c = mix(c, (236, 239, 242), np.clip((l - 1.0) * 2.4, 0, 1))
    c += (1.2 * np.random.default_rng(86).standard_normal((P, P)).astype('float32') + 1.2 * band(3.4, .5, 87))[..., None]; g = np.random.default_rng(88)
    for _ in range(5):
        y, x, t = g.uniform(0, P), g.uniform(0, P), g.uniform(0, 6.28)
        for i in range(int(g.uniform(50, 110))): t += g.normal(0, .07); y += np.cos(t) * 7; x += np.sin(t) * 7; s = 1.1 * (1 if i % 2 else -1); q, p = int(y + np.sin(t) * s) % P, int(x - np.cos(t) * s) % P; c[q, p] *= (.86, .88, .91); c[(q + 1) % P, p] *= (.92, .93, .95)
    return np.clip(c, 0, 255), .5 + .10 * np.clip(h / 6, -2, 2), None
def few(seed): return turned(step(cloud(Q * .9, seed), -.5, 1.3)[..., None])[..., 0]           # where stones lie together
STONE = [(168, 163, 152), (152, 147, 138), (178, 172, 158), (142, 137, 129), (160, 150, 134)]; TANS = [tuple(v * k for v, k in zip(TAN, q)) for q in ((.98, .96, .95), (.90, .87, .86), (1.05, 1.05, 1.06), (.84, .81, .80), (.95, .97, 1.02))]
def sandrock():                                                                     # stones of the colour of the sand, with room between them
    c, top, more0 = sand(); c = mix(c, tuple(v * .95 for v in TAN), step(cloud(Q * .45, 103), .2, 1.4) * .5)
    def more(o): more0(o); f = few(102); rocks(o, field(5200, 108, 1.6, 5.0, f * .9 + .05), TANS, 109, shadow=.28); rocks(o, field(1200, 105, 7, 27, f * .95 + .02), TANS, 106, shadow=.32)
    return c, top, more
def snowrock():                                                                     # the same in the snow, which lies on top of them
    c, top = snow()[:2]
    def more(o): f = few(112); rocks(o, field(2400, 118, 2.0, 6.0, f * .9 + .04), STONE, 119, cap=(219, 225, 234), shadow=.20); rocks(o, field(1100, 115, 8, 30, f * .95 + .02), STONE, 116, cap=(222, 228, 236), shadow=.24)
    return c, top, more

ALL = dict(grass=grass, rough=rough, earth=earth, meadow=meadow, sand=sand, steppe=steppe, snow=snow, sandrock=sandrock, snowrock=snowrock)
def write(folder, file, ground, look):
    c, top, more = ground(); plan = np.concatenate([np.clip(c, 0, 255), np.clip(top * 255, 1, 255)[..., None].astype('float32')], 2); o = turned(plan)
    if more: o = finer(o); more(o); o = coarser(o)
    np.clip(o + .5, 0, 255).astype('uint8').tofile('%s/%s.dat' % (folder, file)); m = o[..., :3].reshape(-1, 3).astype('f8'); print(file, 'average', m.mean(0).round(), 'spread', m.std(0).round(1), flush=True)
    if look: im = Image.fromarray(np.clip(o[..., :3], 0, 255).astype('uint8')); s = Image.new('RGB', (1280, 1288)); s.paste(im.crop((400, 200, 1680, 840)), (0, 0)); s.paste(im.resize((1280, 640), Image.LANCZOS), (0, 648)); s.save('%s/%s-look.png' % (folder, file))
if __name__ == '__main__':
    os.makedirs(sys.argv[1], exist_ok=True); names = [a for a in sys.argv[2:] if a != 'look']
    for name in names or ALL: write(sys.argv[1], 'ground_' + name, ALL[name], 'look' in sys.argv)

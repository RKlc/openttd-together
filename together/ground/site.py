#!/usr/bin/env python3
"""The fence, the bank of earth and the floor of an excavation:   python3 site.py <folder> [look] [fence|bank|floor]...
Writes excavation_fence.dat (2048 x 128, the ground at the lower edge), excavation_bank.dat (2048 x 64) and excavation_floor.dat (4096 x 2048, as the ground is seen in the game).
Six sizes one after the other, each half as large as the one before; red, green, blue, alpha. All repeat after 16 squares; a square is 128 wide along an edge, a level 32 high, a storey about 36. With look: <folder>/look-*.png"""
import sys, os, math, numpy as np
from PIL import Image, ImageDraw, ImageFilter, ImageFont
OUT = sys.argv[1]; LOOK = 'look' in sys.argv[2:]; ONLY = [a for a in sys.argv[2:] if a != 'look']; S = 4; W = 2048                      # drawn four times as large
FONT = os.path.join(os.path.dirname(os.path.abspath(__file__)), '../../media/baseset/OpenTTD-Sans.ttf')
def noise(w, h, cx, cy, seed):                                                       # smooth, the same at both ends in both directions
    n, m = max(2, round(w / cx)), max(2, round(h / cy)); r = np.random.default_rng(seed).random((m, n)); r = np.tile(r, (3, 3))
    return np.asarray(Image.fromarray((r * 255).astype('uint8')).resize((3 * w, 3 * h), Image.BICUBIC))[h:2 * h, w:2 * w] / 255. - .5
def save(name, a):                                                                   # a: float, 0 to 255, straight alpha
    with open('%s/%s.dat' % (OUT, name), 'wb') as f:
        for i in range(6):
            f.write(np.clip(a + .5, 0, 255).astype('uint8').tobytes()); h, w = a.shape[0] // 2, a.shape[1] // 2
            p = a[..., :3] * a[..., 3:] / 255.; p = p.reshape(h, 2, w, 2, 3).mean((1, 3)); al = a[..., 3:].reshape(h, 2, w, 2, 1).mean((1, 3)); a = np.concatenate([p * 255. / np.maximum(al, .01), al], 2)
    if LOOK: Image.fromarray(np.clip(CUR + .5, 0, 255).astype('uint8'), 'RGBA').save('%s/look-%s.png' % (OUT, name))
# ------------------------------------------------------------------ the fence: sheets of steel between posts, a red and white board on top, as on a building site in a town
def fence(storeys, seed):
    H = 128; im = Image.new('RGBA', (W * S, H * S), (0, 0, 0, 0)); d = ImageDraw.Draw(im); R = np.random.default_rng(seed); g = H * S                      # g: the ground
    tall = 40 if storeys == 1 else 74; top = g - tall * S; panel = 32 * S                                                                           # four panels to a square
    for k in range(W * S // panel):
        x = k * panel; tone = R.normal(0, 5) + (-7 if R.random() < .14 else 0); rows = [(top, g)] if storeys == 1 else [(top, top + (g - top) // 2), (top + (g - top) // 2, g)]
        for a, b in rows:
            t = tone + R.normal(0, 3)
            for c in range(0, panel, 4 * S):                                                                                                      # the folds of the sheet
                for q, l in enumerate((16, 5, -14, -3)): d.rectangle([x + c + q * S, a, x + c + q * S + S - 1, b], fill=tuple(int(np.clip(v + l + t, 0, 255)) for v in (176, 184, 188)) + (255,))
            d.rectangle([x, b - 2 * S, x + panel, b - S], fill=(96, 102, 106, 255))
    rail = lambda y, h, c: (d.rectangle([0, y, W * S, y + h * S], fill=c), d.rectangle([0, y + h * S, W * S, y + (h + 1) * S], fill=(70, 74, 78, 255)))
    for y in ([top + 14 * S] if storeys == 1 else [top + 15 * S, top + 48 * S]): rail(y, 2, (214, 218, 220, 255))                                     # rails that hold the sheets
    for k in range(W * S // panel):                                                                                                               # posts of steel tube, with a brace on every second one
        x = k * panel; d.rectangle([x - 2 * S, top - 2 * S, x + 2 * S, g], fill=(120, 126, 130, 255)); d.rectangle([x - S, top - 2 * S, x, g], fill=(226, 230, 232, 255))
        if storeys == 2 and k % 2 == 0: d.line([x, top + 16 * S, x + panel, top + 48 * S], fill=(226, 230, 232, 255), width=int(1.6 * S)); d.line([x, top + 17.6 * S, x + panel, top + 49.6 * S], fill=(104, 110, 114, 255), width=S)
    board = 8 * S; y = top - 3 * S; stripe = 12 * S                                                                                             # the board: red and white, slanting
    d.rectangle([0, y, W * S, y + board], fill=(238, 236, 230, 255))
    for k in range(-1, W * S // stripe + 1, 2): d.polygon([(k * stripe, y + board), (k * stripe + stripe, y + board), (k * stripe + stripe + board * .8, y), (k * stripe + board * .8, y)], fill=(204, 44, 36, 255))
    d.rectangle([0, y + board, W * S, y + board + S], fill=(58, 46, 42, 255)); d.rectangle([0, y, W * S, y + S - 1], fill=(250, 250, 246, 255))
    f = lambda z: ImageFont.truetype(FONT, z)
    for k, kind in enumerate((0, 1, 2, 0, 3)):                                                                                                     # plates: a warning, a helmet, no entry, the name of the firm
        x = int((k * 3.2 + 1.3) * 128 * S); m = top + (22 if storeys == 1 else 32) * S; r = 9 * S
        if kind == 0: d.polygon([(x, m - r), (x + r * 1.1, m + r * .8), (x - r * 1.1, m + r * .8)], fill=(20, 20, 20, 255)); d.polygon([(x, m - r * .68), (x + r * .78, m + r * .6), (x - r * .78, m + r * .6)], fill=(250, 204, 20, 255)); d.rectangle([x - S * .8, m - r * .2, x + S * .8, m + r * .25], fill=(20, 20, 20, 255)); d.rectangle([x - S * .8, m + r * .36, x + S * .8, m + r * .5], fill=(20, 20, 20, 255))
        if kind == 1: d.ellipse([x - r, m - r, x + r, m + r], fill=(240, 242, 244, 255)); d.ellipse([x - r * .9, m - r * .9, x + r * .9, m + r * .9], fill=(28, 92, 176, 255)); d.pieslice([x - r * .55, m - r * .5, x + r * .55, m + r * .5], 180, 360, fill=(240, 242, 244, 255)); d.rectangle([x - r * .7, m - r * .02, x + r * .7, m + r * .14], fill=(240, 242, 244, 255))
        if kind == 2: d.ellipse([x - r, m - r, x + r, m + r], fill=(240, 242, 244, 255)); d.ellipse([x - r * .9, m - r * .9, x + r * .9, m + r * .9], fill=(200, 30, 34, 255)); d.rectangle([x - r * .6, m - r * .2, x + r * .6, m + r * .2], fill=(240, 242, 244, 255))
        if kind == 3: d.rectangle([x - 46 * S, m - 9 * S, x + 46 * S, m + 9 * S], fill=(24, 60, 110, 255)); d.rectangle([x - 45 * S, m - 8 * S, x + 45 * S, m + 8 * S], outline=(236, 240, 244, 255), width=S); d.text((x, m), 'UNDERGROUND', font=f(12 * S), fill=(244, 246, 248, 255), anchor='mm')
    a = np.asarray(im).astype(float); H4 = H * S; n = noise(W * S, H4, 220, 130, seed + 1) + .6 * noise(W * S, H4, 36, 26, seed + 2)
    y = np.arange(H4)[:, None]; low = np.clip((y - (g - 15 * S)) / (15. * S), 0, 1) ** 1.6; dirt = np.clip(low * (.75 + 1.1 * n), 0, .8)[..., None]                           # mud at the foot, and rain that ran down
    a[..., :3] = a[..., :3] * (1 + .10 * n[..., None]) * (1 - dirt) + np.array([104, 80, 54.]) * dirt
    a = np.clip(a, 0, 255); p = a[..., :3] * a[..., 3:] / 255.; p = p.reshape(H, S, W, S, 3).mean((1, 3)); al = a[..., 3:].reshape(H, S, W, S, 1).mean((1, 3)); return np.concatenate([p * 255. / np.maximum(al, .01), al], 2)
# ------------------------------------------------------------------ the bank: dug-out earth along the edge, rounded, with lumps and stones
def bank():
    H, K = 64, 2; w, h = W * K, H * K; x = np.arange(w); g = (H - 16) * K                                                                             # g: the edge of the land; below it the earth hangs over the wall
    line = lambda c, s: noise(w, 8, c, 8, s)[4]; top = g - K * (9 + 13 * line(150, 1) + 7 * line(46, 2) + 3.5 * line(15, 3) + 2 * line(6, 4)); foot = g + K * (9 + 9 * line(70, 5) + 6 * line(20, 6) + 3 * line(7, 7))
    y = np.arange(h)[:, None] * np.ones((1, w)); t = np.clip((y - top) / np.maximum(foot - top, 1), 0, 1); n1, n2, n3 = noise(w, h, 34, 20, 8), noise(w, h, 11, 8, 9), noise(w, h, 3.2, 3.2, 10)
    l = 1.30 - .62 * t ** 1.3 + .52 * n1 + .46 * n2 + .36 * n3; c = np.array([126, 95, 60.]) * np.clip(l, .3, 1.7)[..., None]; c += (np.array([16, 12, 8.]) * (n1 > .2)[..., None])
    al = np.clip((y - top) / 2., 0, 1) * np.clip((foot - y) / 3., 0, 1) * 255.; im = Image.fromarray(np.clip(c, 0, 255).astype('uint8')); d = ImageDraw.Draw(im); R = np.random.default_rng(11)
    for i in range(420):
        X = int(R.uniform(0, w)); Y = top[X] + R.uniform(.12, .95) * (foot[X] - top[X]); r = R.uniform(1.6, 4.6); q = int(R.uniform(108, 176)); d.ellipse([X - r, Y - r * .6, X + r, Y + r * .9], fill=(46, 34, 22)); d.ellipse([X - r, Y - r * .8, X + r, Y + r * .6], fill=(q, int(q * .94), int(q * .84)))
    a = np.concatenate([np.asarray(im).astype(float), al[..., None]], 2); p = a[..., :3] * a[..., 3:] / 255.; p = p.reshape(H, K, W, K, 3).mean((1, 3)); al = a[..., 3:].reshape(H, K, W, K, 1).mean((1, 3)); return np.concatenate([p * 255. / np.maximum(al, .01), al], 2)
# ------------------------------------------------------------------ the floor, drawn from straight above and then turned as the game sees the ground. Eight by eight squares
def floor():                                                                         # sixteen by sixteen squares
    N, Q = 16, 128; P = N * Q; n = lambda c, s: noise(P, P, c, c, s); R = np.random.default_rng(21); wide, big, mid, small, grain = n(700, 1), n(260, 2), n(90, 3), n(22, 4), n(3, 5)
    fine = np.random.default_rng(6).normal(0, 1, (P, P)); e = wide + .8 * big + .35 * mid
    soil = np.array([113, 84, 54.]); c = soil * (1 + .17 * e + .10 * mid + .20 * small + .17 * grain + .04 * fine)[..., None]; c += np.array([8, 5, 1.]) * np.clip(e * 2, -1, 1)[..., None]
    im = Image.fromarray(np.clip(c, 0, 255).astype('uint8')).convert('RGBA'); wrap = [(a, b) for a in (-P, 0, P) for b in (-P, 0, P)]
    def over(draw, blur=0.):                                                                                                                       # on a sheet of its own, the same on all sides
        nonlocal im; s = Image.new('RGBA', (3 * P, 3 * P), (0, 0, 0, 0)); d = ImageDraw.Draw(s); [draw(d, P + a, P + b) for a, b in wrap]; s = s.crop((P - 64, P - 64, 2 * P + 64, 2 * P + 64)); s = s.filter(ImageFilter.GaussianBlur(blur)) if blur else s; im = Image.alpha_composite(im, s.crop((64, 64, 64 + P, 64 + P)))
    def track(pts, a, width=7, gap=27):                                                                                                         # where a lorry has gone: two ruts with the marks of the tyres
        pts = np.array(pts, float); t = np.linspace(0, 1, 420)[:, None]; n_ = len(pts) - 1; c_ = sum(math.comb(n_, i) * (1 - t) ** (n_ - i) * t ** i * pts[i] for i in range(n_ + 1)); dd = np.gradient(c_, axis=0); no = np.stack([-dd[:, 1], dd[:, 0]], 1) / np.linalg.norm(dd, axis=1)[:, None]
        two = [c_ + sgn * gap / 2 * no for sgn in (-1, 1)]
        over(lambda d, X, Y: [d.line([(X + p[0], Y + p[1]) for p in l], fill=(60, 43, 28, a), width=width, joint='curve') for l in two], 1.3); over(lambda d, X, Y: [d.line([(X + p[0], Y + p[1]) for p in l + no * width * .62], fill=(168, 134, 92, a // 2), width=2) for l in two], .8)
    track([(-40, 260), (500, 200), (900, 620), (1500, 420), (2088, 260)], 62); track([(1420, 2100), (1500, 1500), (1100, 1180), (420, 1330), (150, 1010), (330, 700)], 54)
    for i in range(6):                                                                                                                              # puddles
        X, Y, r = R.uniform(0, P), R.uniform(0, P), R.uniform(7, 20); f = lambda a: r * (1 + .30 * np.sin(2 * a + i) + .20 * np.sin(3 * a + 2 * i) + .10 * np.sin(5 * a)); blob = [(f(a) * np.cos(a) * 1.3, f(a) * np.sin(a)) for a in np.linspace(0, 6.283, 48)]
        over(lambda d, x, y: d.polygon([(x + X + 1.25 * u, y + Y + 1.25 * v) for u, v in blob], fill=(66, 48, 32, 150)), 3); over(lambda d, x, y: d.polygon([(x + X + u, y + Y + v) for u, v in blob], fill=(98, 102, 102, 200)), 1.1); over(lambda d, x, y: d.polygon([(x + X + .6 * u - r * .2, y + Y + .5 * v - r * .16) for u, v in blob], fill=(142, 148, 150, 110)), 3)
    st = [(R.uniform(0, P), R.uniform(0, P), R.uniform(.8, 2.6) * (1.6 if R.random() < .04 else 1), R.integers(100, 158)) for i in range(5200)]
    over(lambda d, x, y: [d.ellipse([x + a - r + .8, y + b - r + 1, x + a + r + 1.3, y + b + r + 1.3], fill=(44, 32, 21, 130)) for a, b, r, g in st], .5); over(lambda d, x, y: [d.ellipse([x + a - r, y + b - r * .8, x + a + r, y + b + r * .8], fill=(int(g), int(g * .94), int(g * .84), 235)) for a, b, r, g in st], .3)
    over(lambda d, x, y: [(d.line([(x + k * Q, y), (x + k * Q, y + P)], fill=(38, 27, 17, 46), width=3), d.line([(x, y + k * Q), (x + P, y + k * Q)], fill=(38, 27, 17, 46), width=3)) for k in range(N)], .7)
    plan = np.asarray(im)[..., :3].astype('float32'); plan = np.concatenate([plan, plan[:1]], 0); plan = np.concatenate([plan, plan[:, :1]], 1); h, w = 2048, 4096                                # turned: one square along x goes 128 to the left and 64 down
    sy, sx = np.mgrid[0:h, 0:w].astype('float32'); sx += .5; sy += .5; a = ((sy / 64 - sx / 128) / 2 % N) * Q; b = ((sy / 64 + sx / 128) / 2 % N) * Q
    i, j = np.floor(a).astype(int) % P, np.floor(b).astype(int) % P; u, v = (a % 1)[..., None], (b % 1)[..., None]; o = (plan[i, j] * (1 - v) + plan[i, j + 1] * v) * (1 - u) + (plan[i + 1, j] * (1 - v) + plan[i + 1, j + 1] * v) * u
    return np.concatenate([o, np.full((h, w, 1), 255., 'float32')], 2)
ALL = (('excavation_fence', lambda: fence(2, 6)), ('excavation_bank', bank), ('excavation_floor', floor))
for name, make in ALL:
    if ONLY and name.split('excavation_')[1] not in ONLY: continue
    CUR = make(); save(name, CUR); print(name, CUR.shape, flush=True)

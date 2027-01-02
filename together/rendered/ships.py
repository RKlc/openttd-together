"""Builds and renders the four ships of the original game in Blender: cargo ship, tanker, ferry and hovercraft, each in its eight directions and once more for the windows.

    blender -b --python-exit-code 1 -P ships.py -- <folder> [part of a name]...          SAMPLES=48 is enough for a look

A ship is built along u, from the stern (0) to the bow (1), in tiles, with the water at height 0. Writes <name>-<direction>@raw.png and @cc.png (where the company's colour goes); direction 8 is the
one for the windows: to the left, without water around it. pack.py cuts and packs them. The materials, shapes and the light are those of ../airports and headquarters.py.
"""
import bpy, math, os, random, sys
HERE = os.path.dirname(os.path.abspath(__file__)); sys.path[:0] = [os.environ.get('AIRPORTS', HERE + '/../airports'), HERE]
import buildings as b, headquarters as h
from buildings import box, tube, bar, obj, prism, mat
from mathutils import Matrix, Vector
W, H = 640, 480                                      # the picture; the middle of the ship at the water lies in its middle

def K(k):
    T = {'red': lambda: mat('red', (150, 52, 40), .7, dirt=.35, dirt_size=9), 'deckred': lambda: mat('deckred', (138, 66, 50), .85, dirt=.35, dirt_size=11), 'deckgrey': lambda: mat('deckgrey', (128, 130, 126), .85, dirt=.3, dirt_size=11), 'deckgreen': lambda: mat('deckgreen', (92, 116, 100), .85, dirt=.3, dirt_size=11),
         'planks': lambda: mat('planks', (186, 150, 108), .85, planks=('Y', .016), dirt=.25, dirt_size=12), 'cream': lambda: mat('cream', (238, 234, 222), .5, dirt=.10, dirt_size=10, grime=.06), 'white3': lambda: mat('white3', (240, 240, 238), .5, dirt=.08, dirt_size=10, grime=.05), 'tarp': lambda: mat('tarp', (112, 116, 88), .95, dirt=.35, dirt_size=22),
         'tarp2': lambda: mat('tarp2', (132, 122, 96), .95, dirt=.35, dirt_size=22), 'buff': lambda: mat('buff', (206, 164, 96), .6, dirt=.2, dirt_size=14), 'black': lambda: mat('black', (30, 31, 33), .6, dirt=.2), 'pane': lambda: mat('pane', (30, 46, 58), .08, .4, dirt=.1), 'iron': lambda: mat('iron', (96, 98, 100), .6, .4, dirt=.3, dirt_size=16),
         'rope': lambda: mat('rope', (70, 66, 60), .9, dirt=0), 'boat': lambda: mat('boat', (244, 242, 236), .45, dirt=.06), 'boatcover': lambda: mat('boatcover', (170, 158, 130), .9, dirt=.2), 'orange': lambda: mat('orange', (222, 96, 30), .5, dirt=.1), 'pipe': lambda: mat('pipe', (176, 92, 70), .6, dirt=.25, dirt_size=18), 'skirt': lambda: mat('skirt', (38, 39, 42), .85, ribs=('X', .030, .006), dirt=.3, dirt_size=14)}
    return T[k]() if k in T else h.K(k)
def bx(x0, x1, y0, y1, z0, z1, m): return box(x0, x1, y0, y1, z0, z1, K(m))
def pole(u, v, z0, z1, r=.006, m='buff', top=None): return tube(u, v, r, z0, z1, K(m), 10, top if top else r * .6)
def line(p, q, w=.0028, m='rope'): return bar(p, q, w, K(m))

# ---- the hull
class Hull:
    """long, wide: in tiles; deck: how high it lies amidships; bow, stern: how much higher it lies there; fine: how pointed the bow is."""
    def __init__(self, long, wide, deck, bow=.05, stern=.03, fine=2.3, bow_part=.30, stern_part=.17, rake=.035, counter=.045, n=64):
        self.L, self.B, self.D, self.sb, self.ss, self.fine, self.bp, self.sp, self.rake, self.counter, self.n = long, wide / 2, deck, bow, stern, fine, bow_part, stern_part, rake, counter, n
    def z(self, t): return self.D + self.sb * max(0, (t - .55) / .45) ** 2 + self.ss * max(0, (.35 - t) / .35) ** 2
    def u(self, t): return (t - .5) * self.L
    def deck(self, t):                                # half the width of the deck
        if t < self.sp: return self.B * max(0., 1 - (1 - t / self.sp) ** 2.3) ** .5
        if t > 1 - self.bp: return self.B * (1 - ((t - 1 + self.bp) / self.bp) ** self.fine)
        return self.B
    def water(self, t):                               # and at the water, where it is more slender
        if t < self.sp * 1.7: return self.B * .97 * max(0., 1 - (1 - t / (self.sp * 1.7)) ** 1.9) ** .8
        if t > 1 - self.bp * 1.15: return self.B * .97 * (1 - ((t - 1 + self.bp * 1.15) / (self.bp * 1.15)) ** (self.fine * .78))
        return self.B * .97
    def point(self, t, z, side):                      # on the outside of the hull; above its deck the plates stand upright
        f = min(1., max(0., z / self.z(t))); ud = self.u(t); uw = -.5 * self.L + self.counter + t * (self.L - self.counter - self.rake); w = self.water(t) + (self.deck(t) - self.water(t)) * f ** 1.25
        return uw + (ud - uw) * f, side * w, z
    def plates(self, t0, t1, bands, lift=0., m_top=None, sunk=0., close=False):
        """The two sides between t0 and t1, in bands: [(up to this height, material)], None for the height of the deck and lift; and the deck, sunk below their upper edge."""
        ts = [t0 + (t1 - t0) * i / self.n for i in range(self.n + 1)]; top = lambda t: self.z(t) + lift; low = self.z if lift else 0.
        for hi, m in bands:
            for side in (-1, 1):
                v, f = [], []; steps = 5
                for t in ts:
                    a = low if not callable(low) else low(t); c = top(t) if hi is None else hi if hi >= 0 else top(t) + hi
                    for j in range(steps + 1): v.append(self.point(t, a + (c - a) * j / steps, side))
                k = steps + 1
                for i in range(len(ts) - 1):
                    for j in range(steps): q = (i * k + j, (i + 1) * k + j, (i + 1) * k + j + 1, i * k + j + 1); f.append(q if side > 0 else q[::-1])
                obj(v, f, K(m), smooth=True)
            low = (lambda t, hi=hi: top(t) + hi) if hi is not None and hi < 0 else (0. if hi is None else hi)
        if m_top: self.floor(t0, t1, lambda t: top(t) - sunk, m_top)
        if close:
            for t in (t0, t1):
                d = self.deck(t); z0, z1 = self.z(t), top(t)
                if d > .01: obj([(self.u(t), -d, z0 - .01), (self.u(t), d, z0 - .01), (self.u(t), d, z1), (self.u(t), -d, z1)], [(0, 1, 2, 3)], K(close))
    def floor(self, t0, t1, z, m, inside=.0):
        ts = [t0 + (t1 - t0) * i / self.n for i in range(self.n + 1)]; v = []; [v.extend([(self.u(t), -max(0, self.deck(t) - inside), z(t)), (self.u(t), max(0, self.deck(t) - inside), z(t))]) for t in ts]
        obj(v, [(2 * i, 2 * i + 2, 2 * i + 3, 2 * i + 1) for i in range(len(ts) - 1)], K(m))
    def rail(self, t0, t1, lift=0., high=.022, m='white3', inside=.006, step=.045, ends=(), w=.0032):
        n = max(2, round((t1 - t0) * self.L / step)); ts = [t0 + (t1 - t0) * i / n for i in range(n + 1)]
        for side in (-1, 1):
            p = [(self.u(t), side * max(0, self.deck(t) - inside), self.z(t) + lift) for t in ts]
            for q in (.5, 1.):
                for a, c in zip(p, p[1:]): bar((a[0], a[1], a[2] + high * q), (c[0], c[1], c[2] + high * q), w, K(m))
            for a in p: bar(a, (a[0], a[1], a[2] + high), w, K(m))
        for t in ends:
            d = max(0, self.deck(t) - inside); z = self.z(t) + lift
            for q in (.5, 1.): bar((self.u(t), -d, z + high * q), (self.u(t), d, z + high * q), w, K(m))
            for i in range(5): y = -d + 2 * d * i / 4; bar((self.u(t), y, z), (self.u(t), y, z + high), w, K(m))

# ---- what stands on a deck
def cabin(x0, x1, w, z0, high, m='white3', roof='deckgrey', r=.03, n=(6, 4), window=(.016, .014), over=.008, at=.58, y=0., pane='pane'):
    """A house with round corners and a row of windows: n of them on each long side and n in front."""
    pts = h.around(x0, x1, y - w / 2, y + w / 2, min(r, w / 2 - .001, (x1 - x0) / 2 - .001), 5); prism(pts, 'z', z0, z0 + high, K(m)); prism(h.grown(pts, over), 'z', z0 + high, z0 + high + .006, K(m)); prism(h.grown(pts, over - .006), 'z', z0 + high + .006, z0 + high + .0075, K(roof)); a, c = window[0] / 2, window[1] / 2; q = z0 + high * at
    for i in range(n[0]):
        u = x0 + r + (x1 - x0 - 2 * r) * (i + .5) / n[0]
        for s in (-1, 1): bx(u - a, u + a, y + s * (w / 2 + .0012) - .001, y + s * (w / 2 + .0012) + .001, q - c, q + c, pane)
    for i in range(n[1]):
        v = y - w / 2 + r + (w - 2 * r) * (i + .5) / n[1]
        for u in (x0 - .0012, x1 + .0012): bx(u - .001, u + .001, v - a, v + a, q - c, q + c, pane)
    return z0 + high + .0075
def board(x0, x1, y0, y1, z, m): bx(x0, x1, y0, y1, z - .003, z + .0012, 'white3'); bx(x0 + .004, x1 - .004, y0 + .004, y1 - .004, z + .0012, z + .0022, m)      # a deck over a house
def oval(u, v, ru, rv, z0, z1, m, lean=0., n=28, r1=1.):
    v_ = [(u + ru * k * math.cos(2 * math.pi * i / n) + d, v + rv * k * math.sin(2 * math.pi * i / n), z) for z, k, d in ((z0, 1., 0.), (z1, r1, lean)) for i in range(n)]
    o = obj(v_, [(i, (i + 1) % n, n + (i + 1) % n, n + i) for i in range(n)] + [tuple(range(n, 2 * n))], K(m)); [setattr(p, 'use_smooth', len(p.vertices) == 4) for p in o.data.polygons]
def funnel(u, v, z, high, ru=.034, rv=.026, m='cc', lean=-.012, band='white3'):
    """Leaning back a little, the top black, below it a ring."""
    a = lambda f: lean * f; oval(u, v, ru, rv, z, z + high * .60, m, a(.60)); oval(u + a(.60), v, ru * 1.02, rv * 1.02, z + high * .60, z + high * .70, band, a(.10)); oval(u + a(.70), v, ru, rv, z + high * .70, z + high, 'black', a(.30)); oval(u + a(1.), v, ru * .72, rv * .72, z + high, z + high + .001, 'pane')
    for i in range(3): tube(u + ru * 1.05, v + (-.008 + .008 * i), .0022, z, z + high * .9, K('iron'), 6)
def ellipsoid(cx, cy, cz, ru, rv, rz, m, half=False, n=20, k=9):
    v, f = [], []
    for i in range(k + 1):
        t = math.pi * (i / k if not half else .5 + .5 * i / k); v += [(cx + ru * math.sin(t) * math.cos(2 * math.pi * j / n), cy + rv * math.sin(t) * math.sin(2 * math.pi * j / n), cz + rz * math.cos(t)) for j in range(n)]
    for i in range(k): f += [(i * n + j, (i + 1) * n + j, (i + 1) * n + (j + 1) % n, i * n + (j + 1) % n) for j in range(n)]
    return obj(v, f, K(m), smooth=True)
def lifeboat(u, v, z, long=.085, m='boat'):
    """A boat on its davits."""
    s = 1 if v > 0 else -1; ellipsoid(u, v, z + .020, long / 2, .015, .017, m, True); ellipsoid(u, v, z + .020, long / 2 * .97, .0145, .006, 'boatcover')
    for d in (-.30, .30): line((u + long * d, v - s * .024, z - .002), (u + long * d, v - s * .020, z + .034), .0045, 'white3'); line((u + long * d, v - s * .020, z + .034), (u + long * d, v, z + .032), .0040, 'white3')
def hatch(u, w, long, z, cover='tarp', high=.018):
    bx(u - long / 2, u + long / 2, -w / 2, w / 2, z - .004, z + high, 'iron'); bx(u - long / 2 - .002, u + long / 2 + .002, -w / 2 - .002, w / 2 + .002, z + high * .55, z + high + .004, cover)
    for i in range(1, 4): a = u - long / 2 + long * i / 4; bx(a - .0015, a + .0015, -w / 2 - .003, w / 2 + .003, z + high + .004, z + high + .0055, 'iron')
def vent(u, v, z, high=.04, r=.007): tube(u, v, r * .7, z, z + high, K('white3'), 10); ellipsoid(u + r * .5, v, z + high, r * 1.3, r * 1.2, r * 1.2, 'white3', n=12, k=6); ellipsoid(u + r * 1.4, v, z + high, r * .5, r * .9, r * .9, 'orange', n=10, k=5)
def derricks(u, z, high, reach, m='buff', beam=.10):
    """A mast with a cross-tree, and four booms, lowered over the hatches before and behind it, with their ropes."""
    pole(u, 0, z, z + high, .0085, m, .004); bar((u, -beam / 2, z + high * .82), (u, beam / 2, z + high * .82), .006, K(m)); bx(u - .022, u + .022, -.036, .036, z, z + .030, 'white3')
    for s in (-1, 1):
        for d in (-1, 1): foot, tip = (u + d * .012, s * .030, z + .036), (u + d * reach, s * .040, z + .105); bar(foot, tip, .0058, K(m)); line((u, s * beam / 2, z + high * .82), tip); line((tip[0], tip[1], tip[2]), (tip[0], tip[1], z + .030), .002)
    line((u, 0, z + high), (u, 0, z + high * 1.02), .004)
def winch(u, v, z): bx(u - .010, u + .010, v - .014, v + .014, z, z + .010, 'iron'); obj_ = tube(u, v, .006, z + .010, z + .016, K('iron'), 10)
def anchor(hull, t):
    for s in (-1, 1): p = hull.point(t, hull.z(t) * .72, s); bx(p[0] - .008, p[0] + .008, p[1] - .004, p[1] + .004, p[2] - .012, p[2] + .012, 'black')
def portholes(hull, t0, t1, n, z, r=.0052):
    for i in range(n):
        t = t0 + (t1 - t0) * i / max(1, n - 1)
        for s in (-1, 1):
            q = z if z >= 0 else hull.z(t) + z; x, y, _ = hull.point(t, q, s); ellipsoid(x, y, q, r, .0022, r, 'pane', n=10, k=6)

# ---- the ships
def cargo():
    """A tramp steamer: forecastle, the bridge with the funnel in the middle, poop, four hatches and two masts with derricks."""
    s = Hull(2.02, .300, .085, .050, .030); s.plates(0, 1, [(.024, 'red'), (.028, 'white3'), (None, 'cc')], m_top='deckgreen'); anchor(s, .955)
    s.plates(.855, 1, [(-.0055, 'cc'), (None, 'white3')], .050, 'deckgrey', .012, 'white3'); s.plates(0, .150, [(-.0055, 'cc'), (None, 'white3')], .042, 'deckgrey', .010, 'white3')      # forecastle and poop
    s.plates(.405, .600, [(None, 'white3')], .044, 'deckgrey', 0, 'white3'); portholes(s, .42, .585, 9, -.030); portholes(s, .03, .14, 4, -.026); portholes(s, .875, .95, 3, -.026)
    for a, c in ((.150, .405), (.600, .855)): s.rail(a + .004, c - .004)
    s.rail(.408, .597, .044, ends=()); s.rail(.012, .148, .042, .020, ends=(.148,)); zm = s.z(.5) + .044; u = s.u
    cabin(u(.425), u(.590), .205, zm, .042, n=(9, 4)); z1 = zm + .0495; board(u(.418), u(.597), -.118, .118, z1, 'deckgrey'); cabin(u(.515), u(.588), .170, z1, .040, n=(4, 5)); z2 = z1 + .0475       # the house, two decks, and the bridge before the funnel
    board(u(.528), u(.590), -.146, .146, z2, 'planks'); cabin(u(.535), u(.580), .110, z2, .036, n=(3, 5), window=(.014, .013)); [bx(u(.528), u(.590), q * .146 - .002, q * .146 + .002, z2, z2 + .016, 'white3') for q in (-1, 1)]; bx(u(.590) - .002, u(.590) + .002, -.146, .146, z2, z2 + .016, 'white3'); pole(u(.545), 0, z2 + .04, z2 + .115, .004)
    funnel(u(.468), 0, z1, .150); [vent(u(q), v, z1, .034) for q, v in ((.437, -.05), (.437, .05), (.498, -.062), (.498, .062))]; [lifeboat(u(q), v, z1) for q in (.445, .497) for v in (-.110, .110)]
    for t, reach in ((.280, .165), (.728, .165)): derricks(u(t), s.z(t), .290, reach)
    for i, t in enumerate((.212, .345, .662, .795)): hatch(u(t), .150, .150 if i != 0 else .110, s.z(t), 'tarp' if i % 2 else 'tarp2')
    [winch(u(t), v, s.z(t)) for t in (.262, .298, .710, .746) for v in (-.055, .055)]; cabin(u(.045), u(.125), .110, s.z(.09) + .034, .032, n=(4, 3), r=.02); winch(u(.93), 0, s.z(.93) + .040); [vent(u(.875), v, s.z(.875) + .038, .026) for v in (-.045, .045)]
    pole(u(.975), 0, s.z(.97) + .03, s.z(.97) + .13, .0035); pole(u(.006), 0, s.z(0) + .04, s.z(0) + .10, .003, 'white3'); line((u(.728), 0, s.z(.7) + .285), (u(.975), 0, s.z(.97) + .12)); line((u(.728), 0, s.z(.7) + .285), (u(.280), 0, s.z(.3) + .285), .002); line((u(.280), 0, s.z(.3) + .285), (u(.006), 0, s.z(0) + .09)); return s
def tanker():
    """Low in the water, the bridge amidships and the engine with its funnel aft, joined by a gangway over the pipes."""
    s = Hull(1.90, .285, .062, .055, .030, bow_part=.27); s.plates(0, 1, [(.022, 'red'), (.026, 'white3'), (None, 'cc')], m_top='deckred'); anchor(s, .955); u = s.u
    s.plates(.865, 1, [(-.0055, 'cc'), (None, 'white3')], .046, 'deckgrey', .012, 'white3'); s.plates(0, .285, [(-.0055, 'cc'), (None, 'white3')], .044, 'deckgrey', 0, 'white3'); portholes(s, .03, .27, 9, -.024); s.rail(.006, .283, .044, ends=(.283,)); s.rail(.289, .861)
    za = s.z(.15) + .044; cabin(u(.055), u(.262), .170, za, .042, n=(9, 4)); z1 = za + .0495; board(u(.050), u(.268), -.100, .100, z1, 'deckgrey'); cabin(u(.165), u(.250), .130, z1, .034, n=(4, 4)); funnel(u(.120), 0, z1, .150); [lifeboat(u(q), v, z1) for q in (.150, .225) for v in (-.098, .098)]; [vent(u(q), v, z1, .030) for q, v in ((.075, -.045), (.075, .045), (.155, -.04), (.155, .04))]
    zb = s.z(.55); s.plates(.505, .612, [(None, 'white3')], .042, 'deckgrey', 0, 'white3'); portholes(s, .515, .602, 5, -.024); s.rail(.507, .610, .042); z2 = zb + .042; cabin(u(.515), u(.603), .190, z2, .040, n=(5, 5)); z3 = z2 + .0475; board(u(.512), u(.608), -.112, .112, z3, 'deckgrey'); cabin(u(.530), u(.600), .150, z3, .036, n=(4, 5)); z4 = z3 + .0435      # the bridge, three decks
    board(u(.545), u(.606), -.140, .140, z4, 'planks'); cabin(u(.553), u(.597), .100, z4, .034, n=(3, 5), window=(.014, .013)); [bx(u(.545), u(.606), q * .140 - .002, q * .140 + .002, z4, z4 + .015, 'white3') for q in (-1, 1)]; bx(u(.606) - .002, u(.606) + .002, -.140, .140, z4, z4 + .015, 'white3'); pole(u(.560), 0, z4 + .04, z4 + .150, .005); [lifeboat(u(.530), v, z3) for v in (-.108, .108)]
    for t0, t1 in ((.285, .505), (.612, .865)):                                                                        # the gangway on its posts, the pipes, the hatches of the tanks
        a, c = u(t0), u(t1); zw = lambda x: s.z(x / s.L + .5) + .036; n = max(3, round((c - a) / .055)); xs = [a + (c - a) * i / n for i in range(n + 1)]
        for p, q in zip(xs, xs[1:]):
            obj([(p, -.014, zw(p)), (q, -.014, zw(q)), (q, .014, zw(q)), (p, .014, zw(p))], [(0, 1, 2, 3)], K('white3'))
            for v in (-.015, .015): bar((p, v, zw(p) + .020), (q, v, zw(q) + .020), .0032, K('white3')); bar((p, v, zw(p) + .010), (q, v, zw(q) + .010), .0024, K('white3')); bar((p, v, s.z(p / s.L + .5)), (p, v, zw(p) + .020), .0034, K('white3'))
            for v in (-.040, -.028, .028, .040): bar((p, v, zw(p) - .024), (q, v, zw(q) - .024), .0075, K('pipe'))
        for i in range(n // 2 + 1):
            x = a + (c - a) * (i + .5) / (n // 2 + 1); z = s.z(x / s.L + .5); bar((x, -.118, z + .010), (x, .118, z + .010), .0065, K('pipe'))
            for v in (-.080, .080): tube(x + .024, v, .013, z, z + .012, K('iron'), 14); tube(x + .024, v, .0145, z + .012, z + .015, K('deckgrey'), 14); tube(x - .020, v * 1.2, .0035, z, z + .022, K('white3'), 8)
    for t in (.395, .735):                                                                                            # posts with a boom for the hoses
        z = s.z(t); [pole(u(t), v, z, z + .150, .006) for v in (-.050, .050)]; bar((u(t), -.050, z + .142), (u(t), .050, z + .142), .006, K('buff')); [bar((u(t), v, z + .03), (u(t) + .12, v * 1.7, z + .085), .0048, K('buff')) for v in (-.050, .050)]; [line((u(t), v, z + .142), (u(t) + .12, v * 1.7, z + .085)) for v in (-.050, .050)]
    winch(u(.935), 0, s.z(.93) + .036); pole(u(.905), 0, s.z(.9) + .036, s.z(.9) + .200, .006); pole(u(.006), 0, s.z(0) + .04, s.z(0) + .10, .003, 'white3'); line((u(.905), 0, s.z(.9) + .195), (u(.560), 0, z4 + .145), .002); line((u(.905), 0, s.z(.9) + .195), (u(.985), 0, s.z(.98) + .05)); return s
def ferry():
    """A passenger steamer: a white house over a coloured hull, two decks with benches, lifeboats, a tall funnel."""
    s = Hull(1.60, .270, .100, .038, .018, bow_part=.32, stern_part=.20, fine=2.1); s.plates(0, 1, [(.022, 'red'), (.026, 'white3'), (-.034, 'cc'), (None, 'white3')], m_top='planks'); u = s.u; portholes(s, .08, .90, 26, .052, .0050); portholes(s, .10, .88, 22, -.018, .0062); anchor(s, .95)
    s.rail(.004, .996, 0, .024, step=.036); z0 = s.z(.5); cabin(u(.135), u(.800), .200, z0, .046, n=(24, 6), window=(.020, .020), r=.06); z1 = z0 + .0535
    pts = h.around(u(.085), u(.830), -.128, .128, .08, 7); prism(pts, 'z', z1 - .004, z1 + .0012, K('white3')); prism(h.grown(pts, -.006), 'z', z1 + .0012, z1 + .0022, K('planks')); [tube(u(.10 + .0575 * i), v, .0028, s.z(.10 + .0575 * i), z1, K('white3'), 6) for i in range(13) for v in (-.121, .121)]      # the promenade under its roof
    n = len(pts); [bar((*pts[i], z1 + .022 * q), (*pts[(i + 1) % n], z1 + .022 * q), .003, K('white3')) for i in range(n) for q in (.5, 1)]; [bar((*p, z1), (*p, z1 + .022), .003, K('white3')) for p in pts]; [bar((u(.14 + .0245 * i), v, z1), (u(.14 + .0245 * i), v, z1 + .022), .003, K('white3')) for i in range(27) for v in (-.128, .128)]
    cabin(u(.200), u(.640), .130, z1, .042, n=(15, 4), window=(.018, .016), r=.04); z2 = z1 + .0495; board(u(.190), u(.655), -.080, .080, z2, 'deckgrey')
    bx(u(.655), u(.745), -.132, .132, z1 + .040, z1 + .044, 'white3'); cabin(u(.655), u(.738), .125, z1, .040, n=(4, 6), window=(.015, .015), r=.035); z3 = z1 + .0475; cabin(u(.672), u(.728), .080, z3, .032, n=(3, 5), window=(.013, .013), r=.02, m='cream'); [bar((u(.740), -.128 + .032 * i, z3 - .002), (u(.740), -.128 + .032 * i, z3 + .015), .003, K('white3')) for i in range(9)]; bar((u(.740), -.128, z3 + .015), (u(.740), .128, z3 + .015), .0036, K('white3'))
    funnel(u(.440), 0, z2, .190, .036, .028, lean=-.022); [lifeboat(u(q), v, z2 - .012, .095) for q in (.255, .345, .545) for v in (-.094, .094)]; [vent(u(q), v, z2, .030) for q, v in ((.385, -.04), (.385, .04), (.495, -.04), (.495, .04))]; bx(u(.29), u(.34), -.030, .030, z2, z2 + .012, 'pane')
    for t in (.12, .155, .185): [bx(u(t) - .006, u(t) + .006, v - .030, v + .030, z1 + .001, z1 + .010, 'planks') for v in (-.060, .030)]
    pole(u(.870), 0, s.z(.87), s.z(.87) + .300, .0068); pole(u(.100), 0, z1, z1 + .190, .0058); hatch(u(.900), .070, .060, s.z(.9), 'tarp2', .012); winch(u(.955), 0, s.z(.95)); line((u(.870), 0, s.z(.87) + .295), (u(.100), 0, z1 + .185), .002); [line((u(.870), 0, s.z(.87) + .27), (u(.835), v, s.z(.85) + .01), .002) for v in (-.09, .09)]; line((u(.870), 0, s.z(.87) + .295), (u(.992), 0, s.z(.99) + .02), .002)
    pole(u(.004), 0, s.z(0), s.z(0) + .075, .003, 'white3'); return s
def hovercraft():
    """On a black skirt: a white cabin with a band of windows, two pylons with propellers, two fins."""
    L, B = 1.20, .56
    for i, (d, z0, z1) in enumerate(((.0, .0, .028), (-.010, .028, .056), (-.022, .056, .078))): prism(h.grown(h.around(-L / 2, L / 2, -B / 2, B / 2, .16, 10), d), 'z', z0, z1, K('skirt'), smooth=False)
    deck = h.grown(h.around(-L / 2, L / 2, -B / 2, B / 2, .16, 10), -.030); prism(deck, 'z', .078, .090, K('white3')); prism(h.grown(deck, .004), 'z', .080, .086, K('cc'))
    body = h.around(-.46, .42, -.205, .205, .09, 8); prism(body, 'z', .090, .160, K('white3')); prism(h.grown(body, .0012), 'z', .122, .142, K('pane')); prism(h.grown(body, .0018), 'z', .098, .110, K('cc')); prism(h.grown(body, -.012), 'z', .160, .172, K('white3')); prism(h.grown(body, -.020), 'z', .172, .1735, K('deckgrey'))
    for i in range(26): t = i / 26; k = int(t * len(body)); x, y = body[k]; bx(x - .003, x + .003, y - .003, y + .003, .121, .143, 'white3')
    for i in range(16): u = -.36 + .70 * i / 15; [bx(u - .0025, u + .0025, q * .2065 - .001, q * .2065 + .001, .121, .143, 'white3') for q in (-1, 1)]
    cab = h.around(.15, .36, -.080, .080, .045, 6); prism(cab, 'z', .1735, .215, K('white3')); prism(h.grown(cab, .0012), 'z', .190, .206, K('pane')); prism(h.grown(cab, .004), 'z', .215, .220, K('cc')); [bx(cab[i][0] - .003, cab[i][0] + .003, cab[i][1] - .003, cab[i][1] + .003, .189, .207, 'white3') for i in range(0, len(cab), 3)]; pole(.22, 0, .22, .30, .004, 'white3'); bar((.22, -.035, .280), (.22, .035, .280), .006, K('white3'))
    for u in (.02, -.30):
        for v in (-.115, .115) if u < 0 else (-.115, .115):
            oval(u, v, .046, .016, .173, .262, 'white3', 0, 20, .8); ellipsoid(u + .010, v, .274, .058, .019, .019, 'cc'); ellipsoid(u + .070, v, .274, .012, .010, .010, 'iron')
            for q in range(4): a = math.radians(28 + 90 * q); bar((u + .066, v, .274), (u + .066, v + .088 * math.cos(a), .274 + .088 * math.sin(a)), .0075, K('iron')); a2 = .088; bar((u + .066, v + (a2 - .014) * math.cos(a), .274 + (a2 - .014) * math.sin(a)), (u + .066, v + a2 * math.cos(a), .274 + a2 * math.sin(a)), .008, K('yellow'))
    for v in (-.150, .150):                                                                                           # the fins
        prism([(-.50, .160), (-.37, .160), (-.43, .305), (-.52, .305)], 'y', v - .007, v + .007, K('white3')); prism([(-.4995 - .006, .262), (-.410, .262), (-.43, .306), (-.521, .306)], 'y', v - .0076, v + .0076, K('cc'))
    bar((-.475, -.150, .250), (-.475, .150, .250), .012, K('white3'))
    [bx(u, u + .06, v - .02, v + .02, .172, .182, 'iron') for u in (-.18, -.08) for v in (-.03, .03)]; h.railing(-.44, .13, -.185, .185, .1735, .018, 'white2'); return None
SHIPS = {'cargo': cargo, 'tanker': tanker, 'ferry': ferry, 'hovercraft': hovercraft}

# ---- the water around it
def foam_material():
    if 'foam' in b.MATS: return b.MATS['foam']
    m = bpy.data.materials.new('foam'); m.use_nodes = True; t = m.node_tree; n, l = t.nodes, t.links; n.clear(); M = lambda op, a, c=None, k=False: h.math_(n, l, op, a, c, k); at = n.new('ShaderNodeVertexColor'); at.layer_name = 'foam'; sp = n.new('ShaderNodeSeparateColor'); l.new(at.outputs[0], sp.inputs[0])
    tc = n.new('ShaderNodeTexCoord'); mp = n.new('ShaderNodeMapping'); mp.inputs['Scale'].default_value = (14, 34, 1); l.new(tc.outputs['Object'], mp.inputs[0]); ns = n.new('ShaderNodeTexNoise'); ns.inputs['Detail'].default_value = 6; ns.inputs['Roughness'].default_value = .62; ns.inputs['Distortion'].default_value = .8; l.new(mp.outputs[0], ns.inputs['Vector'])
    a = M('MULTIPLY', M('SUBTRACT', M('ADD', ns.outputs['Fac'], M('MULTIPLY', sp.outputs[0], .62)), .80), 4.2, True); a = M('MULTIPLY', a, M('MULTIPLY', sp.outputs[0], 1.15, True)); d = n.new('ShaderNodeBsdfDiffuse'); d.inputs[0].default_value = (.92, .95, .97, 1); tr = n.new('ShaderNodeBsdfTransparent'); mx = n.new('ShaderNodeMixShader'); l.new(a, mx.inputs[0]); l.new(tr.outputs[0], mx.inputs[1]); l.new(d.outputs[0], mx.inputs[2]); out = n.new('ShaderNodeOutputMaterial'); l.new(mx.outputs[0], out.inputs[0])
    m['real'] = mx.name; m['flat'] = tr.name; b.MATS['foam'] = m; return m
def ribbon(path, width, strong):
    """A strip of foam on the water: path: [(u, v)], how wide it is and how strong along it, both from 0 to 1."""
    v, f, c = [], [], []; n = len(path); K_ = 6
    for i, (x, y) in enumerate(path):
        (xa, ya), (xb, yb) = path[max(0, i - 1)], path[min(n - 1, i + 1)]; k = math.hypot(xb - xa, yb - ya) or 1; nx, ny = -(yb - ya) / k, (xb - xa) / k; t = i / (n - 1); w = width(t)
        for j in range(K_ + 1): r = -1 + 2 * j / K_; v.append((x + nx * w * r, y + ny * w * r, .0015)); c.append(strong(t) * (1 - r * r))
    for i in range(n - 1): f += [(i * (K_ + 1) + j, (i + 1) * (K_ + 1) + j, (i + 1) * (K_ + 1) + j + 1, i * (K_ + 1) + j + 1) for j in range(K_)]
    o = obj(v, f, foam_material(), 'water'); a = o.data.color_attributes.new('foam', 'FLOAT_COLOR', 'POINT')
    for i, q in enumerate(c): a.data[i].color = (q, q, q, 1)
def water(s):
    if s is None:                                     # the spray around the skirt
        p = h.grown(h.around(-.60, .60, -.28, .28, .16, 10), .020); p.append(p[0]); ribbon(p, lambda t: .050, lambda t: .95); q = [(-.62 - .05 * i, 0) for i in range(8)]; ribbon(q, lambda t: .26 - .05 * t, lambda t: .75 * (1 - t)); return
    side = lambda t, off: (s.point(t, 0, 1)[0], s.water(t) + off)
    for k in (-1, 1):
        ribbon([(x, k * y) for x, y in [side(1 - .97 * i / 60, .004) for i in range(61)]], lambda t: .012 + .010 * t, lambda t: .95 * (1 - .55 * t))                                      # along the hull
        ribbon([(x, k * y) for x, y in [(lambda q: (q[0], q[1] + .012 + .115 * (i / 40) ** 1.25))(side(1 - .55 * i / 40, 0)) for i in range(41)]], lambda t: .012 + .030 * t, lambda t: 1.05 * (1 - t) ** .6)      # the wave of the bow, going away from it
    ribbon([(-s.L / 2 + .06 - .040 * i, 0) for i in range(12)], lambda t: s.B * (.55 + .45 * t), lambda t: .85 * (1 - t) ** 1.1)                                                       # and behind the stern

# ---- the scene
def scene(model, d):
    b.on('body'); bpy.ops.wm.read_factory_settings(use_empty=True); b.MATS.clear(); s = bpy.context.scene; r = s.render; c = s.cycles; r.engine = 'CYCLES'; c.device = 'CPU'; c.use_denoising = False; c.samples = int(os.environ.get('SAMPLES', 384)); c.max_bounces = 6; c.transparent_max_bounces = 16; c.seed = 3; c.sample_clamp_indirect = 4
    r.threads_mode = 'FIXED'; r.threads = int(os.environ.get('THREADS', 4)); r.resolution_x, r.resolution_y = W, H; r.film_transparent = True; s.view_settings.view_transform = 'Standard'; r.image_settings.file_format = 'PNG'; r.image_settings.color_mode = 'RGBA'; r.image_settings.compression = 15; c.pixel_filter_type = 'BLACKMAN_HARRIS'; c.filter_width = 1.25
    b.ROOT = bpy.data.objects.new('root', None); s.collection.objects.link(b.ROOT); ship = SHIPS[model]()
    if d < 8: water(ship)
    b.ROOT.matrix_world = Matrix.Rotation(math.radians(225 - 45 * min(d, 6) if d != 7 else -90), 4, 'Z')                 # the directions of the game: 0 is up on the screen, then on to the right
    cam = bpy.data.objects.new('cam', bpy.data.cameras.new('cam')); s.collection.objects.link(cam); s.camera = cam; cam.data.type = 'ORTHO'; cam.data.ortho_scale = max(W, H) / b.PX; cam.rotation_euler = (math.radians(60), 0, math.radians(135)); f = (-math.cos(math.radians(30)) / math.sqrt(2),) * 2 + (-.5,); cam.location = (-20 * f[0], -20 * f[1], -20 * f[2]); cam.data.clip_end = 100
    h.light(s, (.74, .10, .66))
    g = bpy.data.objects.new('ground', bpy.data.meshes.new('g')); s.collection.objects.link(g); g.data.from_pydata([(-3, -3, 0), (3, -3, 0), (3, 3, 0), (-3, 3, 0)], [], [(0, 1, 2, 3)]); g.data.update(); gm = bpy.data.materials.new('gm'); gm.use_nodes = True; gm.node_tree.nodes['Principled BSDF'].inputs['Base Color'].default_value = (.10, .17, .24, 1); g.data.materials.append(gm); g.is_shadow_catcher = True; g['layer'] = 'ground'; g.visible_camera = d < 8; return s
def shoot(s, path):
    s.render.filepath = path + '@raw.png'; bpy.ops.render.render(write_still=True); s.cycles.samples = 32; bpy.data.objects['ground'].visible_camera = False
    for m in b.MATS.values(): t = m.node_tree; t.links.new(t.nodes[m['flat']].outputs[0], [q for q in t.nodes if q.type == 'OUTPUT_MATERIAL'][0].inputs[0])
    s.render.filepath = path + '@cc.png'; bpy.ops.render.render(write_still=True)
if __name__ == '__main__':
    a = sys.argv[sys.argv.index('--') + 1:]; os.makedirs(a[0], exist_ok=True)
    for name in SHIPS:
        for d in range(9):
            if len(a) > 1 and not any(w in '%s-%d' % (name, d) for w in a[1:]): continue
            shoot(scene(name, d), os.path.join(a[0], '%s-%d' % (name, d))); print('DONE', name, d, flush=True)

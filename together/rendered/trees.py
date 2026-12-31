"""Grows and renders the trees of the sub-tropical and the sub-arctic land in Blender, seen as the game sees them.

    blender -b -P trees.py -- <folder> [part of a name]...          SAMPLES=16 is enough for a look; PART=0/5 draws every fifth picture only, so that five of them work side by side; KEEP=1 leaves out what is there

One tile is one unit; x runs to the lower left on the screen, y to the lower right, as in the game. The sun stands to the lower right, 49 degrees high: so it does in the CZTR tree set, beside which these
trees stand. Every tree is written as <name>-<picture>.png, twice as large as the largest size of the game: its seven stages of growth, from 0, and then three more that are fully grown.
pack.py makes the graphics file of them. The list KINDS at the end is in the order of the pictures in the base graphics; src/table/sprites.h knows it.
"""
import bpy, math, os, random, sys
import numpy as np
from mathutils import Vector
W, H, SS = 512, 560, 2                               # the picture in points of the largest size, and how many of its points make one of them, in each direction
FOOT = (290, 470)                                    # where the foot of the tree is in it
PX = 128 * math.sqrt(2)                              # points for the length of one tile
UP = np.array((0., 0., 1.)); SUN = np.array((.02, .656, .755)); EYE = np.array((.612, .612, .5))
def lin(c): return (np.asarray(c, float) / 255) ** 2.2
def unit(v): return v / np.maximum(np.linalg.norm(v, axis=-1, keepdims=True), 1e-9)

class Mesh:
    """Points, faces and a colour for each point, all in arrays, because a tree has a hundred thousand of them."""
    def __init__(self): self.v, self.f, self.c, self.n = [], [], [], 0
    def add(self, v, f, c):
        v = np.asarray(v, float); self.v.append(v); self.f.append(np.asarray(f, int) + self.n); self.c.append(np.broadcast_to(np.asarray(c, float), v.shape).copy()); self.n += len(v)
    def build(self, name, mat, smooth=False):
        if not self.n: return None
        v, f, c = np.concatenate(self.v), np.concatenate(self.f), np.concatenate(self.c); m = bpy.data.meshes.new(name); m.vertices.add(len(v)); m.vertices.foreach_set('co', v.ravel()); m.loops.add(f.size); m.loops.foreach_set('vertex_index', f.ravel())
        m.polygons.add(len(f)); m.polygons.foreach_set('loop_start', np.arange(len(f)) * f.shape[1]); m.polygons.foreach_set('loop_total', np.full(len(f), f.shape[1])); m.polygons.foreach_set('use_smooth', np.full(len(f), smooth))
        a = m.color_attributes.new('col', 'FLOAT_COLOR', 'POINT'); a.data.foreach_set('color', np.concatenate([np.clip(c, 0, 1), np.ones((len(c), 1))], 1).ravel()); m.update(); m.validate(); o = bpy.data.objects.new(name, m); bpy.context.scene.collection.objects.link(o); m.materials.append(mat); return o

class Tree:
    def __init__(self, seed): self.leaf, self.bark, self.snow, self.r, self.q = Mesh(), Mesh(), Mesh(), np.random.default_rng(seed), random.Random(seed)

    # ---- what everything is made of
    def shades(self, n, col, spread=.16, warm=.06):
        """n colours around one, some lighter, some more yellow."""
        c = lin(col) * np.exp(self.r.normal(0, spread, n))[:, None]; w = self.r.normal(0, warm, n)[:, None]; return np.maximum(c * np.concatenate([1 + w, 1 + w * .3, 1 - w * 1.5], 1), 0)
    def blades(self, p, d, side, length, width, col, mid=.45, bend=0., fold=0.):
        """Leaves with a point: each has a foot, two corners where it is widest, and a tip that hangs down by bend. With a fold its halves catch the light in different ways."""
        n = len(p); length = np.broadcast_to(length, n)[:, None]; width = np.broadcast_to(width, n)[:, None]; nor = unit(np.cross(d, side)); m = p + d * length * mid; t = p + d * length - UP * (length * bend); lift = nor * width * fold
        v = np.stack([p, m + side * width / 2 + lift, t, m - side * width / 2 + lift], 1).reshape(-1, 3); k = np.arange(n)[:, None] * 4; c = np.repeat(col, 4, 0)
        if fold: self.leaf.add(v, np.concatenate([k + (0, 1, 2), k + (0, 2, 3)]), c)
        else: self.leaf.add(v, np.concatenate([k + (0, 1, 2), k + (0, 2, 3)]), c)
    def tube(self, path, radius, col, sides=8, mesh=None, ribs=0, depth=0., closed=True):
        path = np.asarray(path, float); n = len(path); radius = np.broadcast_to(radius, n); t = unit(np.gradient(path, axis=0)); a = np.array((1., 0, 0)) if abs(t[0][0]) < .9 else np.array((0, 1., 0)); fr = []
        for k in range(n): a = unit(a - t[k] * a.dot(t[k])); fr.append((a, np.cross(t[k], a)))
        th = np.linspace(0, 2 * math.pi, sides, endpoint=False); mod = 1 + depth * np.cos(th * ribs) if ribs else np.ones(sides); v = np.stack([path[k] + radius[k] * mod[:, None] * (np.cos(th)[:, None] * fr[k][0] + np.sin(th)[:, None] * fr[k][1]) for k in range(n)]).reshape(-1, 3)
        i = np.arange(sides); j = (i + 1) % sides; f = np.concatenate([np.stack([k * sides + i, k * sides + j, (k + 1) * sides + j, (k + 1) * sides + i], 1) for k in range(n - 1)]); col = np.asarray(col, float); c = np.repeat(col, sides, 0) if col.ndim == 2 else col
        if ribs and col.ndim == 1: c = np.tile(col * (.62 + .5 * (np.cos(th * ribs) * .5 + .5))[:, None], (n, 1))
        f = np.concatenate([f[:, (0, 1, 2)], f[:, (0, 2, 3)]]); (mesh or self.bark).add(v, f, c)
    def white(self, p, c, cell=.018, deep=.026, share=.88, lee=.10):
        """Leaves and needles that have nothing above them are under snow; a few others are white too."""
        k = np.floor(p[:, :2] / cell).astype(int); k = k[:, 0] * 100003 + k[:, 1]; _, k = np.unique(k, return_inverse=True); top = np.full(k.max() + 1, -9.); np.maximum.at(top, k, p[:, 2]); w = np.where(p[:, 2] > top[k] - deep, share, lee) > self.r.uniform(0, 1, len(p)); c[w] = lin((236, 241, 250)) * self.r.uniform(.84, 1, (int(w.sum()), 1)); return w
    def pillow(self, p, s, flat=.5, col=(243, 247, 255)):
        """Snow that lies on something: little round cushions."""
        n = len(p); u, w = np.meshgrid(np.linspace(0, 2 * math.pi, 7, endpoint=False), np.array((.25, .55, .8)) * math.pi / 1.6); u, w = u.ravel(), w.ravel(); ball = np.concatenate([[[0, 0, 1.]], np.stack([np.sin(w) * np.cos(u), np.sin(w) * np.sin(u), np.cos(w)], 1)]); m = len(ball); s = np.broadcast_to(s, n)
        wob = 1 + self.r.normal(0, .16, (n, m, 1)); v = p[:, None] + ball[None] * wob * s[:, None, None] * np.array((1, 1, flat)); tri = [(0, 1 + i, 1 + (i + 1) % 7) for i in range(7)]
        for k in range(2): a = 1 + k * 7; tri += [q for i in range(7) for q in ((a + i, a + 7 + i, a + 7 + (i + 1) % 7), (a + i, a + 7 + (i + 1) % 7, a + (i + 1) % 7))]
        self.snow.add(v.reshape(-1, 3), (np.arange(n)[:, None, None] * m + np.array(tri)[None]).reshape(-1, 3), lin(col))

    # ---- the ground around the foot
    def foot(self, kind='grass', r=.205, n=3600):
        R = self.r
        if kind == 'snow':
            n = 260; r *= .8
        a = R.uniform(0, 6.283, n); d = np.sqrt(R.uniform(0, 1, n)) * r * (1 + .22 * np.sin(a * 3 + self.q.uniform(0, 6)) + .14 * np.sin(a * 5)); keep = R.uniform(0, 1, n) > (d / r) ** 1.1; p = np.stack([np.cos(a) * d, np.sin(a) * d, np.zeros(n)], 1)[keep]; k = len(p)
        cols = {'grass': ((170, 156, 118), (146, 134, 94), (106, 118, 60)), 'jungle': ((116, 126, 70), (92, 112, 50), (152, 132, 100)), 'desert': ((176, 134, 82), (150, 116, 66), (142, 130, 74)), 'snow': ((150, 134, 92), (120, 104, 70), (128, 124, 82))}[kind]; pick = R.integers(0, 3, k); c = np.zeros((k, 3))
        for i in range(3): s = pick == i; c[s] = self.shades(int(s.sum()), cols[i], .22)
        if kind == 'desert': sp = R.uniform(0, 1, k) < .12; p, c = p[sp], c[sp]; k = len(p)
        lean = R.normal(0, .75, (k, 3)); lean[:, 2] = 1; dirs = unit(lean); side = unit(np.cross(dirs, R.normal(0, 1, (k, 3)))); self.blades(p, dirs, side, R.uniform(.012, .042, k) * (1.15 - .6 * np.linalg.norm(p, axis=1) / r), R.uniform(.003, .006, k), c, .35, .25)
        flat = R.uniform(0, 1, k) < .5; q = p[flat].copy(); m = len(q); q[:, 2] = .002; dd = unit(np.concatenate([R.normal(0, 1, (m, 2)), np.full((m, 1), .15)], 1)); self.blades(q, dd, unit(np.cross(dd, UP)), R.uniform(.012, .028, m), .0055, c[flat], .5, 0)
        for i in range(0 if kind == 'snow' else self.q.randint(3, 6) if kind != 'desert' else 12): self.stone(r * self.q.uniform(.35, 1.0), self.q.uniform(0, 6.283), self.q.uniform(.007, .016) * (.95 if kind == 'desert' else .9), (140, 106, 78) if kind == 'desert' else (128, 124, 116))
    def stone(self, d, a, s, col):
        u = np.linspace(0, 2 * math.pi, 9, endpoint=False); v = [[0, 0, s * .55]]; q = self.q
        for z, k in ((.38, .72), (0, 1.05)): v += [[math.cos(w) * s * k * q.uniform(.8, 1.2), math.sin(w) * s * k * q.uniform(.75, 1.1), z * s * q.uniform(.8, 1.2)] for w in u]
        f = [(0, 1 + i, 1 + (i + 1) % 9) for i in range(9)] + [t for i in range(9) for t in ((1 + i, 10 + i, 10 + (i + 1) % 9), (1 + i, 10 + (i + 1) % 9, 1 + (i + 1) % 9))]; self.bark.add(np.array(v) + (math.cos(a) * d, math.sin(a) * d, 0), f, lin(col) * q.uniform(.8, 1.2))

    # ---- trees with leaves: branches grow towards points in the crown, as in nature towards the light
    def broad(self, h, r, base, col, bark, stage=3, trunk=.022, leaf=.0225, n=24000, shape=1., lumps=9, lift=.0, snow=False, liana=False, light=None, round_=2.2, fork=None, top=False):
        R, q = self.r, self.q; g = (.47, .67, .85, 1, 1, .97, .90)[stage]; h *= g; r *= g; trunk *= g ** 1.35; n = int(n * g ** 1.7); z0 = base * h; cz = (z0 + h) / 2; hz = (h - z0) / 2
        # the crown: one large body, and lumps on it
        body = [(np.array((0, 0, cz)), np.array((r * .78, r * .78, hz * .88)))]
        for i in range(lumps): a, e = i * 2.4 + q.uniform(-.5, .5), math.asin(max(-.75, min(.95, -.7 + 1.65 * (i + .5) / lumps + q.uniform(-.15, .15)))); s = q.uniform(.36, .54); wide = 1 if e > 0 else shape; body.append((np.array((math.cos(a) * math.cos(e) * r * .69 * wide, math.sin(a) * math.cos(e) * r * .69 * wide, cz + math.sin(e) * hz * .76)), np.array((r * s, r * s, min(r, hz) * s * .72))))
        if top: body = [body[0]] + [(c * (1 - .30 * max(0, (c[2] - cz) / hz), 1 - .30 * max(0, (c[2] - cz) / hz), 1), z) for c, z in body[1:]]; lumps += 2; body += [(np.array((0, 0, cz + hz * .70)), np.array((r * .50, r * .50, hz * .32))), (np.array((0, 0, cz + hz * .30)), np.array((r * .80, r * .80, hz * .40)))]      # a crown that comes to a point
        na = int(1150 * g ** 1.1); at = []
        for i, (c, s) in enumerate(body): m = int(na * (.30 if i == 0 else .75 / lumps)); d = unit(R.normal(0, 1, (m, 3))); at.append(c + d * (R.uniform(.12, 1, m) ** (1 / round_))[:, None] * s)
        at = np.concatenate(at); at = at[at[:, 2] > z0 * .9]
        # the trunk, then the branches
        high = z0 + hz * .35; k = max(4, int(high / .03)); s = np.linspace(0, 1, k); bx, by = q.uniform(-.035, .035) * h, q.uniform(-.035, .035) * h; nodes = [np.array((bx * math.sin(t * 2.6), by * math.sin(t * 2.2), t * high)) for t in s]; par = [i - 1 for i in range(k)]
        if fork:                                      # a tall trunk that divides into a few strong branches below the crown
            i0 = int(k * fork); nodes, par = nodes[:i0], par[:i0]
            for j in range(3):
                a = j * 2.1 + q.uniform(-.3, .3); last = i0 - 1; p = nodes[last].copy(); m = max(4, int((z0 + hz * .55 - p[2]) / .03)); lean = q.uniform(.45, .7) * r / m
                for t in range(m): p = p + (math.cos(a) * lean, math.sin(a) * lean, .03); nodes.append(p); par.append(last); last = len(nodes) - 1
        P = np.array(nodes); near = np.full(len(at), 1e9); who = np.zeros(len(at), int); new = np.arange(len(P)); alive = np.ones(len(at), bool); step, kill, infl = .024, .034, .32 * max(1, h)
        P = list(P); par = list(par)
        for _ in range(90):
            A = np.array([P[i] for i in new]); d = np.linalg.norm(at[:, None] - A[None], axis=2); j = d.argmin(1); m = d[np.arange(len(at)), j]; b = m < near; near[b] = m[b]; who[b] = new[j[b]]; alive &= near > kill; use = alive & (near < infl)
            if not use.any(): break
            ids = np.unique(who[use]); new = []
            for i in ids:
                w = unit(at[use & (who == i)] - P[i]).sum(0); w = unit(unit(w) + R.normal(0, .11, 3) + UP * lift); c = P[i] + w * step
                P.append(c); par.append(i); new.append(len(P) - 1)
            new = np.array(new)
        P = np.array(P); par = np.array(par); N = len(P); kids = [[] for _ in range(N)]; load = np.zeros(N)
        for i in range(1, N): kids[par[i]].append(i)
        for i in range(N - 1, -1, -1): load[i] = max(load[i], 1); load[par[i]] += load[i] if i else 0
        rad = load ** .44; rad = rad / rad[1] * trunk; rad = np.maximum(rad, .0016)
        # every branch is one tube, from where it leaves the thicker one
        bcol = lin(bark); done = np.zeros(N, bool)
        for i in range(N):
            if done[i] or (i and not done[par[i]]): continue
            line = [par[i]] if i else []; j = i
            while True:
                done[j] = True; line.append(j); nx = [x for x in kids[j] if not done[x]]
                if not nx: break
                j = max(nx, key=lambda x: load[x])
            if len(line) > 1:
                pp = P[line].copy(); rr = rad[line].copy(); rr[0] = min(rr[0], rr[1] * 1.15)
                for _ in range(2 if len(pp) > 4 else 0): pp[1:-1] = pp[1:-1] * .5 + (pp[:-2] + pp[2:]) * .25
                if i == 0: low = pp[:, 2] / max(trunk, .001); rr = rr * (1 + .75 * np.exp(-low / 1.6))      # it spreads at the foot
                self.tube(pp, rr, (bcol if stage > 3 or rr.max() > trunk * .55 else bcol * .30 + lin((70, 62, 48)) * .5) * np.exp(R.normal(0, .10)), 10 if rr.max() > .008 else 5)
        # leaves in tufts on the thin branches
        out = P - np.array((0, 0, cz)); thin = np.nonzero((load < 14) & (P[:, 2] > z0 * .92))[0]; amount = (1, 1, 1, 1, .52, .20, 0)[stage]; leaves = int(n * amount)
        if stage in (4, 5): f = np.sin(P[thin, 0] * 13 / r * .3 + q.uniform(0, 6)) + np.sin(P[thin, 2] * 17 + q.uniform(0, 6)) + R.normal(0, .5, len(thin)) + P[thin, 2] / h * 1.4; thin = thin[f > np.quantile(f, 1 - (.62, .32)[stage - 4])]
        if leaves and len(thin):
            tuft = thin[R.integers(0, len(thin), leaves)]; p = P[tuft] + R.normal(0, 1, (leaves, 3)) * (.017, .017, .010); o = unit(out[tuft] / (r, r, hz)); nor = unit(o * .55 + UP * .95 + R.normal(0, .45, (leaves, 3))); d = unit(np.cross(nor, R.normal(0, 1, (leaves, 3))) + o * .5 - UP * .35); side = unit(np.cross(d, nor)); size = leaf * R.uniform(.65, 1.2, leaves)
            deep = np.clip(np.linalg.norm(out[tuft] / (r, r, hz), axis=1), .3, 1); c = self.shades(leaves, col, .17, .09) * (.50 + .56 * deep)[:, None]; tone = np.exp(R.normal(0, .16, N))[tuft]; c *= tone[:, None]
            if light is not None: w = (R.uniform(0, 1, leaves) < .06 + .42 * np.clip(deep * 2 - 1, 0, 1) * np.clip(.6 + o[:, 2], .2, 1))[:, None]; c = np.where(w, self.shades(leaves, light, .15) * tone[:, None], c)
            if stage in (4, 5): w = (R.uniform(0, 1, leaves) < (.16, .45)[stage - 4])[:, None]; c = np.where(w, self.shades(leaves, (150, 112, 52), .2), c)
            
            if snow: w = self.white(p, c); d[w] = unit(d[w] * (1, 1, .3)); e = p[w][R.uniform(0, 1, int(w.sum())) < .30]; self.pillow(e + (0, 0, .004), R.uniform(.005, .012, len(e)), .55)
            self.blades(p, d, side, size, size * .62, c, .45, .12, .22)
        if snow and amount < .9: on = np.nonzero((load < 40) & (R.uniform(0, 1, N) < .40))[0]; self.pillow(P[on] + np.stack([0 * on, 0 * on, rad[on] + .001], 1), rad[on] * .95 + .0011, .55)      # on the bare branches
        if liana:
            low = np.nonzero((load < 5) & (P[:, 2] < z0 + hz * .8) & (np.linalg.norm(P[:, :2], axis=1) > r * .35))[0]
            for i in (R.choice(low, min(len(low), 20), False) if len(low) else ()):
                L = q.uniform(.25, .62) * z0 + (P[i, 2] - z0) * .7; m = 12; t = np.linspace(0, 1, m); a = q.uniform(0, 6.28); sw = q.uniform(.0, .03); pp = P[i] + np.stack([np.cos(a) * np.sin(t * 3) * sw, np.sin(a) * np.sin(t * 3) * sw, -t * L], 1); self.tube(pp, .0030, self.shades(1, (118, 112, 58), .15)[0], 5)
                m = int(L * 160) if stage < 6 else 0; k = R.uniform(0, 1, m); p = np.stack([np.interp(k, t, pp[:, j]) for j in range(3)], 1) + R.normal(0, .004, (m, 3)); d = unit(R.normal(0, 1, (m, 3)) - UP); self.blades(p, d, unit(np.cross(d, R.normal(0, 1, (m, 3)))), .015, .009, self.shades(m, (96, 122, 48), .2), .45, .1)
        return P

    # ---- palms
    def bow(self, h, lean, k=26):
        a = self.q.uniform(-.35, .35) + math.radians(-45 if lean < 0 else 135); t = np.linspace(0, 1, k); return np.stack([np.cos(a) * abs(lean) * h * t ** 1.8, np.sin(a) * abs(lean) * h * t ** 1.8, h * t], 1)
    def stem(self, h, lean, r0, r1, col, rings=30, ring=.10, white=0., boots=0, bulge=0.):
        path = self.bow(h, lean, 150); t = np.linspace(0, 1, 150); s = t * rings; saw = s % 1; rad = (r0 + (r1 - r0) * t ** .7) * (1 + .55 * np.exp(-t * h / .035)) * (1 + ring * (saw - .5)) + bulge * np.exp(-((t - .35) / .3) ** 2); c = lin(col)[None] * (.72 + .42 * saw)[:, None] * np.exp(self.r.normal(0, .07, rings + 1))[s.astype(int)][:, None]
        if white: c = np.where((t < white)[:, None], lin((205, 202, 192))[None] * (.85 + .2 * saw)[:, None], c)
        self.tube(path, rad, c, 18)
        if boots:                                     # what the old leaves have left, in spirals around the trunk
            i = np.arange(boots); tt = (i + .5) / boots; a = i * 2.39996; at = np.stack([np.interp(tt, t, path[:, j]) for j in range(3)], 1); rr = np.interp(tt, t, rad); o = np.stack([np.cos(a), np.sin(a), 0 * a], 1); p = at + o * (rr * .82)[:, None]; d = unit(o * .75 + UP); side = unit(np.cross(d, o)); size = rr * .95 + .006
            self.blades(p, d, side, size * 1.15, size * 1.25, self.shades(boots, col, .16) * (.8 + .5 * tt)[:, None], .5, 0, .25)
        return path[-1], unit(path[-1] - path[-4])
    def fronds(self, top, n, L, col, stage=3, droop=1., pairs=62, wide=.10, dry=(126, 104, 74), e0=84, e1=-42, width=.0056, stiff=1.):
        """The crown of a palm with feathers: the youngest stand upright in the middle, the oldest hang."""
        R, q = self.r, self.q; kill = (0, 0, 0, 0, .28, .68, 1)[stage]; seg = 14; s = np.linspace(0, 1, seg)
        for i in range(n):
            t = (i + .5) / n; dead = t > 1 - kill if kill < 1 else True; a = i * 2.39996 + q.uniform(-.16, .16); e = math.radians(e0 + (e1 - e0) * t ** .85 + q.uniform(-7, 7)); l = L * q.uniform(.88, 1.08) * (.72 + .5 * min(1, t * 2.2) if t < .45 else 1.); bend = math.radians((66 + 24 * t + q.uniform(-14, 14)) * droop)
            if dead: e -= math.radians(34); bend *= 1.25; l *= .9
            if stage == 6: e -= math.radians(16)
            el = e - bend * s ** 1.35 / stiff; el = np.maximum(el, math.radians(-86)); st = np.stack([np.cos(el) * math.cos(a), np.cos(el) * math.sin(a), np.sin(el)], 1); mid = top + np.concatenate([[(0, 0, 0)], np.cumsum(st[:-1], 0)]) * l / (seg - 1)
            tone = q.gauss(0, .10); base = self.shades(1, dry if dead else col, .10)[0] * math.exp(tone) * (1.22 - .42 * t)
            self.tube(mid, np.linspace(.0052, .0012, seg), base * (1.25, 1.15, .9), 5)
            m = int(pairs * (.72 if dead else 1)); u = np.linspace(.10, .995, m); u = np.concatenate([u, u]); sg = np.repeat((1., -1.), m); u = np.clip(u + R.normal(0, .004, 2 * m), .06, 1); p = np.stack([np.interp(u, s, mid[:, j]) for j in range(3)], 1); d = unit(np.stack([np.interp(u, s, st[:, j]) for j in range(3)], 1)); sd = np.cross(d, UP); sd = unit(sd + 1e-6 * np.array((math.sin(a), -math.cos(a), 0))); nor = np.cross(sd, d)
            ang = np.radians(72 - 46 * u ** 1.6) + R.normal(0, .07, 2 * m); v = (.20 if not dead else -.25) + R.normal(0, .08, 2 * m); dd = unit(d * np.cos(ang)[:, None] + sd * (sg * np.sin(ang))[:, None] + nor * v[:, None]); ll = wide * np.sin(np.clip(u * .86 + .16, 0, 1) * math.pi) ** .6 * R.uniform(.88, 1.1, 2 * m)
            c = base[None] * np.exp(R.normal(0, .11, 2 * m))[:, None]; tip = u > .9; c[tip] *= (1.12, 1.08, .95)
            if stage in (4, 5) and not dead: w = R.uniform(0, 1, 2 * m) < .18; c[w] = lin(dry)
            h2 = p + dd * (ll * .55)[:, None]; wd = unit(np.cross(dd, nor)) * (width / 2); wv = wd * .9; dr = unit(dd - UP * (.55 + .5 * dead)[..., None] if not np.isscalar(dead) else dd - UP * (.95 if dead else .5)); tipp = h2 + dr * (ll * .5)[:, None]      # two halves, the outer one hangs
            k = np.arange(2 * m)[:, None] * 5; vv = np.stack([p + wv * .6, p - wv * .6, h2 - wd, h2 + wd, tipp], 1).reshape(-1, 3); self.leaf.add(vv, np.concatenate([k + (0, 1, 2), k + (0, 2, 3), k + (3, 2, 4)]), np.repeat(c, 5, 0) * np.tile(np.array((.85, .85, 1, 1, 1.08)), 2 * m)[:, None])
    def fans(self, top, n, L, col, stage=3, stalk=.6, segs=26, dry=(130, 108, 78), e0=84, e1=-48, width=.0105, skirt=0):
        """The crown of a palm with fans."""
        R, q = self.r, self.q; kill = (0, 0, 0, 0, .28, .68, 1)[stage]
        for i in range(n + skirt):
            old = i >= n; t = (i + .5) / n if not old else 1.; dead = old or t > 1 - kill or kill == 1; a = i * 2.39996 + q.uniform(-.2, .2); e = math.radians(e0 + (e1 - e0) * t ** .9 + q.uniform(-8, 8)); e = math.radians(-72 + q.uniform(-9, 9)) if old else e - math.radians(26) * dead; d = np.array((math.cos(e) * math.cos(a), math.cos(e) * math.sin(a), math.sin(e))); l = L * q.uniform(.9, 1.08) * (.62 + .38 * min(1, t * 2.4))
            stl = l * stalk; k = 6; s = np.linspace(0, 1, k); pp = top + d * (s * stl)[:, None] - UP * (stl * .22 * s ** 2)[:, None]; base = self.shades(1, dry if dead else col, .11)[0] * (1.1 - .2 * t); self.tube(pp, np.linspace(.0050, .0026, k), base * (1.3, 1.15, .8), 5); foot = pp[-1]; d2 = unit(pp[-1] - pp[-2]); sd = unit(np.cross(d2, UP) + (1e-6, 0, 0)); nor = np.cross(sd, d2)
            if nor[2] < 0: nor = -nor
            m = segs if not dead else int(segs * .75); th = np.linspace(-2.25, 2.25, m) + R.normal(0, .03, m); lh = l * (.50 + .12 * np.cos(th)) * R.uniform(.92, 1.06, m) * (.8 if dead else 1); cup = .30 + .12 * np.cos(th * 2); dd = unit(d2 * np.cos(th)[:, None] + sd * np.sin(th)[:, None] + nor * cup[:, None] * (.6 if not dead else -1.2)); wd = unit(np.cross(dd, nor)) * (width / 2)
            h2 = foot + dd * (lh * .58)[:, None]; tipp = h2 + unit(dd - UP * (.42 if not dead else 1.1)) * (lh * .45)[:, None]; c = base[None] * np.exp(R.normal(0, .10, m))[:, None]
            if stage in (4, 5) and not dead: w = R.uniform(0, 1, m) < .22; c[w] = lin(dry)
            kk = np.arange(m)[:, None] * 5; fp = np.repeat(foot[None], m, 0); self.leaf.add(np.stack([fp + wd * .5, fp - wd * .5, h2 - wd, h2 + wd, tipp], 1).reshape(-1, 3), np.concatenate([kk + (0, 1, 2), kk + (0, 2, 3), kk + (3, 2, 4)]), np.repeat(c, 5, 0) * np.tile(np.array((.8, .8, 1, 1, 1.1)), m)[:, None])
    def palm(self, h, stage, trunk, crown, fan=False):
        g = (.50, .68, .85, 1, .97, .93, .86)[stage]; lean = trunk.pop('lean', .10); tk = dict(trunk); r0, r1 = tk.pop('r0') * g ** .8, tk.pop('r1') * g ** .7; tk['rings'] = max(6, int(tk.get('rings', 30) * g)); tk['boots'] = int(tk.get('boots', 0) * g)
        if tk.get('bulge'): tk['bulge'] *= g
        top, d = self.stem(h * g, lean, r0, r1, tk.pop('col'), **tk); ck = dict(crown); L = ck.pop('L') * (g ** .75 if stage < 4 else (.97, .92, .82)[stage - 4]); n = max(12, int(ck.pop('n') * g ** .5)) if stage < 6 else int(ck.pop('n') * .55); (self.fans if fan else self.fronds)(top - d * .012, n, L, ck.pop('col'), stage, **ck)

    # ---- trees with needles
    def fir(self, h, r, base, col, bark, stage=3, trunk=.016, n=78, power=.85, droop=.35, needle=.021, dens=1., hang=.4, tipup=.35, snow=False, narrow=.10, tuft=.55, tips=None):
        R, q = self.r, self.q; g = (.45, .66, .85, 1, 1, .98, .93)[stage]; h *= g; r *= g ** .9; trunk *= g ** 1.2; base = base * (.35, .6, .85, 1, 1, 1.05, 1.05)[stage]; n = int(n * g ** .8); z0 = base * h; k = 30; t = np.linspace(0, 1, k); bx, by = q.uniform(-.012, .012) * h, q.uniform(-.012, .012) * h; path = np.stack([bx * np.sin(t * 4), by * np.sin(t * 3), t * h], 1)
        self.tube(path, trunk * (1 - t * .93) * (1 + .7 * np.exp(-t * h / .03)), lin(bark) * np.exp(R.normal(0, .08, (k, 1))), 10); P, D, S = [], [], []; caps = []
        green = (1, 1, 1, 1, .62, .22, 0)[stage]
        for i in range(int(z0 / h * 14)):                 # dry stubs below the crown
            z = q.uniform(.35, 1) * z0; a = q.uniform(0, 6.28); l = q.uniform(.02, .06) * g; p = np.array((0, 0, z)); d = np.array((math.cos(a), math.sin(a), q.uniform(-.3, .1))); self.tube(np.stack([p, p + d * l * .5, p + d * l]), (.0024, .0018, .0009), lin(bark) * .8, 4)
        for i in range(n):
            u = (i + q.uniform(.1, .9)) / n; u = u ** 1.12; z = z0 + (h - z0) * u * .985; a = i * 2.39996 + q.uniform(-.35, .35); prof = (1 - u) ** power * (1 - .35 * math.exp(-u / .07)) + narrow * (1 - u); l = r * prof * q.uniform(.76, 1.12) + .008; e = math.radians(48 * u ** 1.5 - 24 * droop * (1 - u) * 2.2 + q.uniform(-7, 7)); m = max(4, int(l / .018)); s = np.linspace(0, 1, m)
            el = e - droop * .55 * np.sin(s * math.pi) + tipup * s ** 2; st = np.stack([np.cos(el) * math.cos(a), np.cos(el) * math.sin(a), np.sin(el)], 1); o = np.array((np.interp(z, path[:, 2], path[:, 0]), np.interp(z, path[:, 2], path[:, 1]), z)); pp = o + np.concatenate([[(0, 0, 0)], np.cumsum(st[:-1], 0)]) * l / (m - 1); self.tube(pp, np.linspace(.0042, .0010, m) * g ** .4 * (.6 + .6 * (1 - u)), lin(bark) * .75, 4)
            bare = green == 0 or q.random() > green * (1.0 if stage < 4 else 1.25 if u > .35 else .8)
            lines = [(pp, st)]; w = max(2, int(l / .0135))
            for j in range(w):
                v = .16 + .80 * (j + .5) / w; sg = 1 if j % 2 else -1; f = np.stack([np.interp(v, s, pp[:, c]) for c in range(3)]); d0 = unit(np.stack([np.interp(v, s, st[:, c]) for c in range(3)])); sd = unit(np.cross(d0, UP)); ll = (l * .40 * (1 - v) ** .7 + .016) * q.uniform(.75, 1.15); d = unit(d0 * .72 + sd * sg * .75 - UP * hang * q.uniform(.5, 1.3)); mm = 4; tt = np.linspace(0, 1, mm)[:, None]; tw = f + d * ll * tt - UP * (hang * .35 * ll * tt ** 2); lines.append((tw, np.repeat(d[None], mm, 0)))
                if bare or ll > .03: self.tube(tw, np.linspace(.0015, .0007, mm), lin(bark) * .7, 3)
            if snow: caps += [x[0] for x in lines]
            if bare: continue
            for pts, ds in lines:
                L = np.linalg.norm(np.diff(pts, axis=0), axis=1).sum(); c = max(5, int(L * 1050 * dens)); v = R.uniform(.04, 1.03, c); ss = np.linspace(0, 1, len(pts)); P.append(np.stack([np.interp(v, ss, pts[:, j]) for j in range(3)], 1)); D.append(np.stack([np.interp(v, ss, ds[:, j]) for j in range(3)], 1)); S.append(np.stack([v, np.full(c, u), np.full(c, q.gauss(0, .13))], 1))
        if P:
            P, D, S = np.concatenate(P), unit(np.concatenate(D)), np.concatenate(S); c = len(P); x = R.normal(0, 1, (c, 3)); x = unit(x - D * (x * D).sum(1)[:, None]); d = unit(D * tuft + x * .8 + UP * .12); size = needle * R.uniform(.7, 1.15, c); co = self.shades(c, col, .16, .05) * np.exp(S[:, 2])[:, None] * (.60 + .62 * S[:, :1])
            if tips is not None: w = S[:, 0] > .84; co[w] = self.shades(int(w.sum()), tips, .12)
            if stage in (4, 5): w = R.uniform(0, 1, c) < (.28, .62)[stage - 4]; co[w] = self.shades(int(w.sum()), (146, 92, 50), .2)
            if snow: w = self.white(P, co, .016, .021, .84, .08); e = P[w][R.uniform(0, 1, int(w.sum())) < .11]; self.pillow(e + (0, 0, .002), R.uniform(.004, .0095, len(e)), .6)
            self.blades(P, d, unit(np.cross(d, R.normal(0, 1, (c, 3)))), size, .0042 * (1.5 if snow else 1), co, .4, .0)
        if snow and green < .9:                       # on the bare branches
            pts = np.concatenate([x for x in caps]); pts = pts[R.uniform(0, 1, len(pts)) < .40]; self.pillow(pts + (0, 0, .0012), R.uniform(.0014, .0036, len(pts)), .6)

    # ---- plants of the desert and of the ground
    def spines(self, p, o, n=5, l=.012, col=(226, 214, 176)):
        k = len(p); p = np.repeat(p, n, 0); o = np.repeat(o, n, 0); d = unit(o + self.r.normal(0, .55, (k * n, 3))); self.blades(p, d, unit(np.cross(d, self.r.normal(0, 1, (k * n, 3)))), l, .0016, self.shades(k * n, col, .1), .2)
    def column(self, path, r, col, ribs=13, tip=True, brown=0.):
        path = np.asarray(path, float); n = 60; t = np.linspace(0, 1, len(path)); s = np.linspace(0, 1, n); pp = np.stack([np.interp(s, t, path[:, j]) for j in range(3)], 1); L = np.linalg.norm(np.diff(pp, axis=0), axis=1).sum(); left = (1 - s) * L; cap = np.sqrt(np.clip(1 - (1 - np.clip(left / (r * 1.3), 0, 1)) ** 2, .0004, 1)) if tip else 1; rad = r * cap * (1 + .05 * np.sin(s * 9 + self.q.uniform(0, 6))) * (.88 + .12 * np.minimum(1, s * 5)); c = lin(col)
        self.tube(pp, rad, c, ribs * 6, self.leaf if False else self.bark, ribs, .13)
        if brown: c = np.array(self.bark.c[-1]); w = (np.sin(self.bark.v[-1][:, 2] * 37 + self.bark.v[-1][:, 0] * 60) * .5 + .5 + self.r.normal(0, .2, len(c))) < brown; c[w] = lin((126, 102, 74)) * self.r.uniform(.7, 1.1, (int(w.sum()), 1)); self.bark.c[-1] = c
        tg = unit(np.gradient(pp, axis=0)); a = np.array((1., 0, 0)) if abs(tg[0][0]) < .9 else np.array((0, 1., 0)); P, O = [], []
        for k in range(n):
            a = unit(a - tg[k] * a.dot(tg[k])); b = np.cross(tg[k], a)
            if k % 2: continue
            for j in range(ribs): th = 2 * math.pi * j / ribs; o = a * math.cos(th) + b * math.sin(th); P.append(pp[k] + o * rad[k] * 1.12); O.append(unit(o + tg[k] * (.0 if left[k] > r else 1.)))
        self.spines(np.array(P), np.array(O), 3, .010)
    def saguaro(self, h, r, stage, col=(92, 122, 66)):
        g = (.50, .70, .86, 1, .97, .90, .78)[stage]; h *= g; r *= g ** .7; q = self.q; brown = (0, 0, 0, 0, .30, .55, 1.4)[stage]; col = col if stage < 5 else (112, 112, 62); lean = np.array((q.uniform(-.02, .02), q.uniform(-.02, .02), 0)); self.column([lean * t * t + (0, 0, t * h) for t in np.linspace(0, 1, 9)], r, col, 14, brown=brown); arms = [(2.36, .40, .84), (-.78, .30, .62), (2.0, .20, .47)][:(1, 2, 3, 3, 3, 2, 2)[stage]]
        for a, z, up in arms:
            a += q.uniform(-.25, .25); z = z * h; l = r * 2.7; d = np.array((math.cos(a), math.sin(a), 0)); th = np.linspace(0, math.pi / 2, 7); R0 = l * .55; pts = [d * r * .4 + (0, 0, z)] + [d * (l - R0 + R0 * math.sin(w)) + (0, 0, z + R0 * (1 - math.cos(w))) for w in th] + [d * l + (0, 0, z + R0 + (up * h * q.uniform(.92, 1.06) - z - R0) * w) for w in (.4, .7, 1)]; self.column(pts, r * .70, col, 11, brown=brown)
    def barrel(self, h, r, stage):
        g = (.52, .70, .86, 1, .98, .90, .72)[stage]; h *= g; r *= g; n = 24; t = np.linspace(0, 1, n); path = np.stack([0 * t, 0 * t, t * h], 1); rad = r * np.sin(np.clip(t * .80 + .20, 0, .995) * math.pi) ** .55; col = (96, 124, 70) if stage < 5 else (116, 112, 70) if stage == 5 else (122, 102, 76); self.tube(path, rad, lin(col), 108, None, 18, .11); P, O = [], []
        if stage in (4, 5): c = np.array(self.bark.c[-1]); w = self.r.uniform(0, 1, len(c)) < (.18, .4)[stage - 4]; c[w] = lin((128, 104, 76)); self.bark.c[-1] = c
        for k in range(1, n):
            for j in range(18): th = 2 * math.pi * j / 18; o = np.array((math.cos(th), math.sin(th), 0)); P.append(path[k] + o * rad[k] * 1.10); O.append(unit(o + UP * max(0, t[k] * 2 - .8)))
        self.spines(np.array(P), np.array(O), 4, .013)
        if stage in (2, 3):
            for i in range(6): a = i * 1.05; p = np.array((math.cos(a) * r * .22, math.sin(a) * r * .22, h * .995)); m = 9; w = np.linspace(0, 6.283, m, endpoint=False); d = unit(np.stack([np.cos(w), np.sin(w), 0 * w + .9], 1)); self.blades(np.repeat(p[None], m, 0), d, unit(np.cross(d, UP)), .017, .008, self.shades(m, (232, 112, 122), .1))
    def rosette(self, n, L, width, col, stage, thick=False, e0=86, e1=6, curl=.5):
        """An agave, or with narrow leaves that hang a plant like a fern or a bromeliad."""
        R, q = self.r, self.q; g = (.5, .68, .85, 1, .98, .92, .78)[stage]; kill = (0, 0, 0, 0, .3, .68, 1)[stage]; L *= g; n = int(n * g ** .5)
        for i in range(n):
            t = (i + .5) / n; dead = t > 1 - kill if kill < 1 else True; a = i * 2.39996 + q.uniform(-.1, .1); e = math.radians(e0 + (e1 - e0) * t ** .8 + q.uniform(-5, 5)) - (.12 if dead else 0); l = L * (.62 + .4 * min(1, t * 1.8)) * q.uniform(.9, 1.08); m = 9; s = np.linspace(0, 1, m); el = e - curl * s ** 1.5 * (1.4 if dead else 1); st = np.stack([np.cos(el) * math.cos(a), np.cos(el) * math.sin(a), np.sin(el)], 1); mid = np.array((math.cos(a), math.sin(a), 0)) * .012 * g + np.concatenate([[(0, 0, 0)], np.cumsum(st[:-1], 0)]) * l / (m - 1) + (0, 0, .012)
            sd = np.array((-math.sin(a), math.cos(a), 0)); nor = np.cross(sd, st); nor *= np.sign(nor[:, 2:] + 1e-6); w = width * g ** .7 * np.sin(np.clip(s * .72 + .26, 0, 1) * math.pi) ** .8 * (1 - s ** 6) / 2 + .0004; up = w[:, None] * nor * (.55 if thick else .35); base = self.shades(1, (132, 118, 90) if dead else col, .09)[0] * (1.08 - .18 * t); v = np.stack([mid + sd * w[:, None] + up, mid, mid - sd * w[:, None] + up], 1).reshape(-1, 3); k = np.arange(m - 1)[:, None] * 3
            c = np.repeat(base[None], m * 3, 0) * np.tile(np.array((1.28, .84, 1.28)) if thick else np.array((1., .9, 1.)), m)[:, None] * (.72 + .4 * np.repeat(s, 3))[:, None]; self.leaf.add(v, np.concatenate([k + (0, 1, 4), k + (0, 4, 3), k + (1, 2, 5), k + (1, 5, 4)]), c)

# ---- the kinds of trees, in the order of the base graphics
def broad(foot='jungle', **k): return lambda t, s, snow=False: (t.broad(stage=s, snow=snow, **k), t.foot('snow' if snow else foot))
def fir(**k): return lambda t, s, snow=False: (t.fir(stage=s, snow=snow, **k), t.foot('snow' if snow else 'grass'))
def palm(h, trunk, crown, fan=False, foot='grass'): return lambda t, s, snow=False: (t.palm(h, s, dict(trunk), dict(crown), fan), t.foot(foot, .19, 3000))
PALE = (176, 170, 156)
COLD = [
    ('fir', fir(h=1.34, r=.235, base=.20, col=(84, 118, 46), bark=(92, 76, 62), trunk=.018, tips=(134, 162, 68))),
    ('autumn-ochre', broad('grass', top=True, h=1.14, r=.215, base=.20, col=(138, 118, 56), bark=(112, 92, 68), trunk=.020, light=(168, 146, 76), lumps=11, leaf=.019, n=20000)),
    ('autumn-red', broad('grass', top=True, h=1.02, r=.215, base=.17, col=(112, 52, 34), bark=(84, 72, 60), trunk=.018, light=(146, 72, 44), lumps=11, leaf=.019, n=20000)),
    ('blue-spruce', fir(h=1.42, r=.185, base=.32, col=(82, 112, 98), bark=(104, 96, 90), trunk=.019, tips=(130, 158, 144), hang=.25)),
    ('silver-fir', fir(h=1.21, r=.200, base=.21, col=(80, 112, 90), bark=(110, 102, 98), trunk=.017, tips=(134, 162, 138), hang=.1, droop=.1, tipup=.5, n=70, power=.6)),
    ('pine', fir(h=1.32, r=.235, base=.31, col=(108, 124, 64), bark=(114, 90, 70), trunk=.019, hang=.3, droop=.45, tips=(152, 164, 92))),
    ('dark-fir', fir(h=1.37, r=.215, base=.32, col=(88, 112, 52), bark=(100, 82, 66), trunk=.018, hang=.5, droop=.6, tips=(128, 150, 74))),
    ('slender-tree', broad('grass', top=True, h=1.22, r=.200, base=.28, col=(66, 104, 34), bark=(102, 84, 66), trunk=.019, light=(92, 132, 44), lumps=11, leaf=.018, n=20000)),
]
HOT = [
    ('blue-palm', palm(.88, dict(r0=.032, r1=.022, col=(156, 122, 98), rings=34, lean=.07), dict(n=46, L=.36, col=(78, 116, 96)))),
    ('fan-palm', palm(.86, dict(r0=.026, r1=.021, col=(160, 124, 98), rings=28, lean=.05, white=.17), dict(n=30, L=.30, col=(96, 116, 58), skirt=4), True)),
    ('grey-tree', broad(h=1.02, r=.315, base=.17, col=(84, 104, 58), bark=PALE, trunk=.034, light=(138, 154, 98), n=27000)),
    ('liana-tree', broad(h=1.30, r=.315, base=.27, col=(58, 98, 28), bark=PALE, trunk=.036, light=(96, 138, 42), liana=True, n=33000, lumps=10)),
    ('agave', lambda t, s, snow=False: (t.rosette(34, .235, .050, (112, 134, 98), s, True, curl=.35), t.foot('jungle', .16, 1800))),
    ('broad-herb', lambda t, s, snow=False: (t.rosette(52, .235, .026, (80, 120, 44), s, False, 88, 4, 1.0), t.foot('jungle', .16, 1800))),
    ('green-tree', broad(h=1.02, r=.315, base=.18, col=(58, 98, 28), bark=(112, 108, 102), trunk=.034, light=(108, 150, 50), n=27000, lumps=8)),
    ('giant-tree', broad(h=1.90, r=.300, base=.575, col=(92, 110, 58), bark=PALE, trunk=.034, light=(144, 156, 94), n=30000, lumps=10, fork=.72)),
    ('blue-tree', broad(h=1.04, r=.315, base=.17, col=(70, 104, 84), bark=PALE, trunk=.032, light=(122, 156, 132), n=27000, lumps=10)),
    ('scaly-palm', palm(.74, dict(r0=.070, r1=.034, col=(92, 104, 64), rings=12, ring=.04, lean=.02, boots=130), dict(n=32, L=.32, col=(74, 112, 94)), True)),
    ('small-palm', palm(.70, dict(r0=.026, r1=.024, col=(116, 92, 68), rings=16, ring=.16, lean=.02, boots=110), dict(n=40, L=.325, col=(98, 118, 62)))),
    ('royal-palm', palm(1.72, dict(r0=.032, r1=.019, col=(180, 176, 164), rings=54, ring=.05, lean=.11), dict(n=42, L=.35, col=(92, 114, 60)))),
    ('green-palm', palm(.86, dict(r0=.030, r1=.027, col=(122, 94, 66), rings=20, ring=.15, lean=.02, white=.22), dict(n=42, L=.33, col=(80, 116, 42)))),
    ('cactus', lambda t, s, snow=False: (t.saguaro(.64, .033, s), t.foot('desert', .15, 700))),
    ('round-cactus', lambda t, s, snow=False: (t.barrel(.21, .068, s), t.foot('desert', .13, 700))),
    ('tall-fan-palm', palm(1.36, dict(r0=.030, r1=.018, col=(164, 126, 100), rings=46, lean=-.10), dict(n=30, L=.30, col=(92, 112, 58), skirt=5), True)),
    ('bright-tree', broad(h=1.08, r=.305, base=.16, col=(86, 120, 38), bark=(116, 112, 106), trunk=.032, light=(136, 160, 64), n=27000, lumps=10)),
    ('golden-tree', broad(h=1.04, r=.305, base=.18, col=(132, 114, 50), bark=PALE, trunk=.030, light=(188, 166, 96), n=25000, lumps=10)),
]
KINDS = [(n, f, False) for n, f in COLD] + [(n + '-snow', f, True) for n, f in COLD] + [(n, f, False) for n, f in HOT]

def material(name, leaf):
    m = bpy.data.materials.new(name); m.use_nodes = True; t = m.node_tree; n, l = t.nodes, t.links; n.clear(); out = n.new('ShaderNodeOutputMaterial'); a = n.new('ShaderNodeAttribute'); a.attribute_name = 'col'
    if leaf == 'leaf':                                # the light goes through it, and the smooth side shines a little
        p = n.new('ShaderNodeBsdfPrincipled'); l.new(a.outputs[0], p.inputs['Base Color']); p.inputs['Roughness'].default_value = .52; p.inputs['Specular IOR Level'].default_value = .38; tr = n.new('ShaderNodeBsdfTranslucent'); mu = n.new('ShaderNodeMix'); mu.data_type = 'RGBA'; mu.blend_type = 'MULTIPLY'; mu.inputs['Factor'].default_value = 1; mu.inputs[7].default_value = (1.25, 1.2, .55, 1); l.new(a.outputs[0], mu.inputs[6]); l.new(mu.outputs[2], tr.inputs[0]); mx = n.new('ShaderNodeMixShader'); mx.inputs[0].default_value = .30; l.new(p.outputs[0], mx.inputs[1]); l.new(tr.outputs[0], mx.inputs[2]); l.new(mx.outputs[0], out.inputs[0])
    else:
        p = n.new('ShaderNodeBsdfPrincipled'); p.inputs['Roughness'].default_value = .9 if leaf == 'bark' else .6; p.inputs['Specular IOR Level'].default_value = .2
        if leaf == 'bark':
            tc = n.new('ShaderNodeTexCoord'); mp = n.new('ShaderNodeMapping'); mp.inputs['Scale'].default_value = (1, 1, .28); l.new(tc.outputs['Object'], mp.inputs[0]); no = n.new('ShaderNodeTexNoise'); no.inputs['Scale'].default_value = 95; no.inputs['Detail'].default_value = 5; l.new(mp.outputs[0], no.inputs['Vector']); mr = n.new('ShaderNodeMapRange'); mr.inputs[1].default_value = .3; mr.inputs[2].default_value = .7; mr.inputs[3].default_value = .48; mr.inputs[4].default_value = 1.25; l.new(no.outputs[0], mr.inputs[0])
            mu = n.new('ShaderNodeVectorMath'); mu.operation = 'SCALE'; l.new(a.outputs[0], mu.inputs[0]); l.new(mr.outputs[0], mu.inputs['Scale']); l.new(mu.outputs[0], p.inputs['Base Color']); bu = n.new('ShaderNodeBump'); bu.inputs['Strength'].default_value = .6; bu.inputs['Distance'].default_value = .006; l.new(no.outputs[0], bu.inputs['Height']); l.new(bu.outputs[0], p.inputs['Normal'])
        else: l.new(a.outputs[0], p.inputs['Base Color'])
        l.new(p.outputs[0], out.inputs[0])
    return m
def scene():
    bpy.ops.wm.read_factory_settings(use_empty=True); s = bpy.context.scene; r = s.render; c = s.cycles; r.engine = 'CYCLES'; c.device = 'CPU'; c.use_denoising = False; c.samples = int(os.environ.get('SAMPLES', 28)); c.max_bounces = 3; c.use_adaptive_sampling = True; c.adaptive_threshold = .05; c.adaptive_min_samples = 8; c.sample_clamp_indirect = 4; c.seed = 3; c.pixel_filter_type = 'BLACKMAN_HARRIS'; c.filter_width = 1.4; r.threads_mode = 'FIXED'; r.threads = int(os.environ.get('THREADS', 1))
    r.resolution_x, r.resolution_y = W * SS, H * SS; r.film_transparent = True; s.view_settings.view_transform = 'Standard'; r.image_settings.file_format = 'PNG'; r.image_settings.color_mode = 'RGBA'; r.image_settings.compression = 15
    cam = bpy.data.objects.new('cam', bpy.data.cameras.new('cam')); s.collection.objects.link(cam); s.camera = cam; cam.data.type = 'ORTHO'; cam.data.ortho_scale = max(W, H) / PX; cam.rotation_euler = (math.radians(60), 0, math.radians(135)); f = -np.array((math.cos(math.radians(30)) / math.sqrt(2),) * 2 + (.5,)); right = np.array((-1, 1, 0)) / math.sqrt(2); up = np.cross(right, f); cam.location = -f * 20 + right * (W / 2 - FOOT[0]) / PX + up * (FOOT[1] - H / 2) / PX; cam.data.clip_end = 100
    sun = bpy.data.objects.new('sun', bpy.data.lights.new('sun', 'SUN')); s.collection.objects.link(sun); sun.data.energy = float(os.environ.get('SUN', 5.6)); sun.data.angle = math.radians(1.3); sun.data.color = (1, .955, .87); sun.rotation_euler = Vector(SUN).to_track_quat('Z', 'Y').to_euler()
    w = bpy.data.worlds.new('w'); s.world = w; w.use_nodes = True; bg = w.node_tree.nodes['Background']; bg.inputs[0].default_value = (.80, .90, 1, 1); bg.inputs[1].default_value = float(os.environ.get('SKY', .72))
    g = bpy.data.objects.new('ground', bpy.data.meshes.new('g')); s.collection.objects.link(g); g.data.from_pydata([(-4, -4, 0), (4, -4, 0), (4, 4, 0), (-4, 4, 0)], [], [(0, 1, 2, 3)]); g.data.update(); gm = bpy.data.materials.new('gm'); gm.use_nodes = True; gm.node_tree.nodes['Principled BSDF'].inputs['Base Color'].default_value = (.10, .13, .05, 1); g.data.materials.append(gm); g.is_shadow_catcher = True; return s
def draw(folder, name, make, snow, picture):
    s = scene(); stage = picture if picture < 7 else 3; seed = sum(ord(c) * (i + 3) for i, c in enumerate(name.replace('-snow', ''))) * 11 + (0 if picture < 7 else picture); t = Tree(seed); make(t, stage, snow); t.leaf.build('leaf', material('leaf', 'leaf')); t.bark.build('bark', material('bark', 'bark'), True); t.snow.build('snow', material('snow', 'snow'), True)
    v = np.concatenate([q for m in (t.leaf, t.bark, t.snow) for q in m.v]); v = np.concatenate([v, v - SUN * (v[:, 2:] / SUN[2])]); x = FOOT[0] + (v[:, 1] - v[:, 0]) * 128; y = FOOT[1] + (v[:, 0] + v[:, 1]) * 64 - v[:, 2] * PX * math.cos(math.radians(30)); r = s.render; r.use_border = True      # only where there is something
    r.border_min_x, r.border_max_x, r.border_min_y, r.border_max_y = max(0, (x.min() - 14) / W), min(1, (x.max() + 14) / W), max(0, 1 - (y.max() + 14) / H), min(1, 1 - (y.min() - 14) / H)
    s.render.filepath = os.path.join(folder, '%s-%d.png' % (name, picture)); bpy.ops.render.render(write_still=True)
if __name__ == '__main__':
    import time
    a = sys.argv[sys.argv.index('--') + 1:]; os.makedirs(a[0], exist_ok=True)
    part, parts = (int(q) for q in os.environ.get('PART', '0/1').split('/'))
    for i, (name, make, snow) in enumerate(KINDS):
        for p in range(10):
            if (i * 10 + p) % parts != part: continue
            if len(a) > 1 and '%s-%d' % (name, p) not in a[1:] and name not in a[1:] and not ('grown' in a[1:] and p == 3): continue
            if os.environ.get('KEEP') and os.path.exists('%s/%s-%d.png' % (a[0], name, p)): continue
            t0 = time.time(); draw(a[0], name, make, snow, p); print('DONE %s-%d %.1f s' % (name, p, time.time() - t0), flush=True)

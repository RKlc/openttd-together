"""The four worlds of the window "World Generation", in Blender:

    blender -b --python-exit-code 1 -P worlds.py -- <folder> [name]...      SAMPLES=64 WIDE=980

The motifs are those of the pictures the game always had, seen from the ground: a river between trees, snow and mountains, a desert with a cactus, a chessboard lawn with ball trees."""
import os, sys, math, random
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import bpy
import objects as O
from menu_objects import *
W = int(os.environ.get('WIDE', 980)); H = round(W * 48 / 70); R_ = random.Random(3)
O.C |= {'stone_': ((176, 128, 92), .9, 0, 0), 'turf': ((92, 138, 50), .95, 0, 0), 'shore': ((150, 112, 70), .95, 0, 0), 'stream': ((44, 104, 168), .06, 0, .9), 'icy': ((40, 88, 140), .05, 0, .9), 'boulder': ((150, 152, 156), .8, 0, 0), 'boulder2': ((118, 120, 126), .85, 0, 0), 'bark': ((104, 74, 46), .9, 0, 0), 'g1': ((58, 122, 42), .85, 0, 0), 'g2': ((84, 152, 54), .85, 0, 0), 'g3': ((118, 176, 66), .85, 0, 0), 'o1': ((150, 104, 46), .85, 0, 0), 'o2': ((186, 134, 58), .85, 0, 0), 'o3': ((206, 160, 78), .85, 0, 0), 'r1_': ((140, 58, 44), .85, 0, 0),
        'snowy': ((244, 248, 252), .8, 0, 0), 'pine': ((30, 92, 66), .85, 0, 0), 'pine2': ((46, 112, 80), .85, 0, 0), 'rocky': ((112, 118, 130), .9, 0, 0), 'dune': ((222, 150, 78), .95, 0, 0), 'dune2': ((196, 122, 60), .95, 0, 0), 'cact': ((62, 128, 66), .7, 0, .05), 'cact2': ((88, 152, 78), .7, 0, .05), 'frond': ((74, 146, 60), .8, 0, 0), 'agave': ((96, 156, 104), .6, 0, .1), 'scrub': ((112, 138, 62), .95, 0, 0),
        'lawn1': ((72, 150, 52), .8, 0, 0), 'lawn2': ((156, 206, 98), .8, 0, 0), 'candy': ((214, 34, 44), .5, 0, .3), 'milk': ((248, 248, 246), .5, 0, .3), 'sky1': ((86, 170, 236), .4, 0, .4), 'lilac': ((156, 104, 214), .4, 0, .4), 'lemon': ((250, 206, 40), .4, 0, .4), 'balloon': ((40, 116, 46), .45, 0, .35), 'stick': ((172, 62, 40), .6, 0, .2), 'puff': ((255, 255, 255), .9, 0, 0)}
M1 = O.M
def grain(k, scale, lo, hi, bump):                   # a colour that is not even: patches and a rough surface
    m = M1(k); t = m.node_tree; b = t.nodes['Principled BSDF']; col = O.C[k][0]; c = t.nodes.new('ShaderNodeTexCoord'); a = t.nodes.new('ShaderNodeTexNoise'); a.inputs['Scale'].default_value = scale; a.inputs['Detail'].default_value = 8; a.inputs['Roughness'].default_value = .72; t.links.new(c.outputs['Object'], a.inputs['Vector']); r = t.nodes.new('ShaderNodeValToRGB'); e = r.color_ramp.elements; e[0].position, e[1].position = .30, .70
    e[0].color = (*[(v * lo / 255) ** 2.2 for v in col], 1); e[1].color = (*[(min(255, v * hi) / 255) ** 2.2 for v in col], 1); t.links.new(a.outputs['Fac'], r.inputs[0]); t.links.new(r.outputs[0], b.inputs['Base Color']); u = t.nodes.new('ShaderNodeBump'); u.inputs['Strength'].default_value = bump; u.inputs['Distance'].default_value = .06; t.links.new(a.outputs['Fac'], u.inputs['Height']); t.links.new(u.outputs[0], b.inputs['Normal']); return m
GRAIN = {'turf': (3.0, .66, 1.22, .5), 'shore': (6, .75, 1.2, .5), 'snowy': (2.2, .86, 1.04, .35), 'dune': (2.4, .80, 1.12, .4), 'dune2': (5, .75, 1.15, .5), 'boulder': (4, .70, 1.15, .7), 'boulder2': (4, .70, 1.15, .7), 'stone_': (4, .70, 1.15, .7), 'rocky': (1.6, .6, 1.2, .8), 'bark': (9, .6, 1.25, .7), 'stream': (3.2, .8, 1.25, .25), 'icy': (3.2, .8, 1.3, .25)} | {k: (7, .70, 1.25, .8) for k in ('g1', 'g2', 'g3', 'o1', 'o2', 'o3', 'r1_', 'pine', 'pine2', 'scrub', 'frond')}
O.M = lambda k: O.MATS[k] if k in O.MATS else grain(k, *GRAIN[k]) if k in GRAIN else M1(k)
def lin(k): return tuple((v / 255) ** 2.2 for v in (O.C[k][0] if isinstance(k, str) else k))
def mix(a, b, t): t = max(0, min(1, t)); return tuple(p * (1 - t) + q * t for p, q in zip(a, b))
def painted(kind):                                   # a material that takes its colour from the corners of the net; the ground also gets patches and a rough surface
    k = 'painted-' + kind
    if k in O.MATS: return O.MATS[k]
    m = bpy.data.materials.new(k); m.use_nodes = True; t = m.node_tree; b = t.nodes['Principled BSDF']; b.inputs['Roughness'].default_value = {'ground': .95, 'leaf': .62, 'snow': .7}[kind]; b.inputs['Specular IOR Level'].default_value = {'ground': .1, 'leaf': .25, 'snow': .3}[kind]; c = t.nodes.new('ShaderNodeAttribute'); c.attribute_name = 'c'; l = t.links.new
    if kind == 'leaf': l(c.outputs['Color'], b.inputs['Base Color'])
    else:
        x = t.nodes.new('ShaderNodeTexCoord'); prev = c.outputs['Color']
        for scale, lo, hi in ((1.1, .84, 1.12), (6.5, .74, 1.18)) if kind == 'ground' else ((1.4, .93, 1.02),):
            n = t.nodes.new('ShaderNodeTexNoise'); n.inputs['Scale'].default_value = scale; n.inputs['Detail'].default_value = 9; n.inputs['Roughness'].default_value = .7; l(x.outputs['Object'], n.inputs['Vector']); r = t.nodes.new('ShaderNodeMapRange'); r.inputs['From Min'].default_value, r.inputs['From Max'].default_value, r.inputs['To Min'].default_value, r.inputs['To Max'].default_value = .32, .68, lo, hi; l(n.outputs['Fac'], r.inputs['Value']); q = t.nodes.new('ShaderNodeVectorMath'); q.operation = 'SCALE'; l(prev, q.inputs[0]); l(r.outputs[0], q.inputs['Scale']); prev = q.outputs[0]
        l(prev, b.inputs['Base Color']); u = t.nodes.new('ShaderNodeBump'); u.inputs['Strength'].default_value = .55 if kind == 'ground' else .3; u.inputs['Distance'].default_value = .05; l(n.outputs['Fac'], u.inputs['Height']); l(u.outputs[0], b.inputs['Normal'])
    O.MATS[k] = m; return m
def net(v, f, cols, kind, smooth=True):              # a mesh with a colour at every corner
    me = bpy.data.meshes.new('n'); me.from_pydata(v, [], f); me.update(); o = bpy.data.objects.new('n', me); bpy.context.scene.collection.objects.link(o); o.parent = O.ROOT; me.materials.append(painted(kind)); a = me.color_attributes.new('c', 'FLOAT_COLOR', 'POINT'); a.data.foreach_set('color', [q for c in cols for q in (*c, 1)])
    if smooth: me.polygons.foreach_set('use_smooth', [True] * len(me.polygons))
    return o
def land_(f, col, x0=-14, x1=14, y0=-1, y1=46, nx=170, ny=230, kind='ground', river=None, half=None):       # the ground; finer near the viewer, and along a river. col(x, y, z): its colour there
    ys = [y0 + (y1 - y0) * (j / ny) ** 1.9 for j in range(ny + 1)]; xs = lambda y: [(x0 + (x1 - x0) * i / nx) * (.35 + .65 * min(1, (y + 3) / 22)) for i in range(nx + 1)]
    if river: T = [0, .3, .6, .8, .92]; E_ = [(i / (nx // 2 - 5)) ** 2.3 for i in range(nx // 2 - 4)]; xs = lambda y: (lambda H_, W_: [river(y) - H_ - e * W_ for e in E_[::-1]] + [river(y) - H_ * t for t in T[:0:-1]] + [river(y) + H_ * t for t in T] + [river(y) + H_ + e * W_ for e in E_])(half(y), 16 * (.35 + .65 * min(1, (y + 3) / 22))); nx = len(xs(1)) - 1
    v = [(x, y, f(x, y)) for y in ys for x in xs(y)]
    net(v, [(j * (nx + 1) + i, j * (nx + 1) + i + 1, (j + 1) * (nx + 1) + i + 1, (j + 1) * (nx + 1) + i) for j in range(ny) for i in range(nx)], [col(*p) for p in v], kind)
def wob(x, y, s=1.0): return .5 * math.sin(x * .9 * s + 1.3 * math.sin(y * .7 * s)) + .3 * math.sin(y * 1.7 * s + x * .6 * s) + .2 * math.sin(x * 3.1 * s + y * 2.3 * s)
def rock(x, y, z, r, m='boulder'):                   # not round: a ball with dents
    n = 22; v = []; a, b = R_.uniform(0, 9), R_.uniform(0, 9); t = R_.uniform(0, 3)
    for i in range(12):
        for j in range(n):
            u, w = math.pi * i / 11, math.tau * j / n; d = Vector((math.sin(u) * math.cos(w), math.sin(u) * math.sin(w), math.cos(u))); k = r * (1 + .20 * math.sin(3.1 * d.x + a) * math.cos(2.7 * d.y + b) + .10 * math.sin(6 * d.z + a + 5 * d.x)); v.append((x + k * (d.x * math.cos(t) - d.y * .82 * math.sin(t)), y + k * (d.x * math.sin(t) + d.y * .82 * math.cos(t)), z + k * .66 * d.z))
    mesh(v, [(i * n + j, (i + 1) * n + j, (i + 1) * n + (j + 1) % n, i * n + (j + 1) % n) for i in range(11) for j in range(n)], m, True)
def leaves(blobs, count, size, tones):               # leaves on the outside of round clumps, darker inside and below; one net for a whole tree
    v, f, c = [], [], []; zs = [p[2] for p, r in blobs]; z0, z1 = min(zs), max(zs); tone = [lin(q) for q in tones]; up = Vector((-.35, -.35, .85)).normalized()
    for p, r in blobs:
        shade = R_.uniform(.82, 1.12)
        for _ in range(count):
            d = Vector((R_.gauss(0, 1), R_.gauss(0, 1), R_.gauss(0, 1))).normalized(); q = Vector(p) + d * r * R_.uniform(.58, 1.14); n = (d + Vector((R_.uniform(-.8, .8), R_.uniform(-.8, .8), R_.uniform(-.8, .8)))).normalized(); a = n.orthogonal().normalized(); a.rotate(__import__('mathutils').Quaternion(n, R_.uniform(0, 6.28))); b = n.cross(a); s = size * R_.uniform(.7, 1.3); i = len(v); v += [tuple(q - a * s), tuple(q + b * s * .55), tuple(q + a * s), tuple(q - b * s * .55)]; f.append((i, i + 1, i + 2, i + 3))
            t = max(0, min(.999, .5 * (q.z - z0) / max(.01, z1 - z0) + .32 * (d.dot(up) + 1) / 2 + R_.uniform(-.08, .26))); g = tone[int(t * len(tone))]; c += [tuple(min(1, h * shade * R_.uniform(.88, 1.14)) for h in g)] * 4
    net(v, f, c, 'leaf', False)
def tree_(x, y, h, greens, z=0, wide_=1.0, n=26, fine=60):
    pipe([(x, y, z - .1), (x + .03 * h, y, z + .28 * h), (x, y, z + .55 * h)], .029 * h, 'bark'); [pipe([(x, y, z + (.34 + .08 * i) * h), (x + s * .20 * h * wide_, y - .02 * h, z + (.56 + .06 * i) * h)], .015 * h, 'bark') for i, s in enumerate((-1, 1))]; blobs = []
    for i in range(n): a = R_.uniform(0, 6.283); t = R_.random(); q = math.sin(math.pi * min(1, .12 + .88 * t)) ** .7 * .30 * h * wide_ * math.sqrt(R_.uniform(.15, 1)); blobs.append(((x + q * math.cos(a), y + q * math.sin(a), z + (.42 + .52 * t) * h), R_.uniform(.080, .125) * h))
    [ball(p, r * .62, greens[0], .95, 10) for p, r in blobs]; leaves(blobs, fine * 3, .0215 * h * (60 / fine) ** .38, greens)
def grass(pts, h, tones, blades=9):                  # tufts
    v, f, c = [], [], []; tone = [lin(q) for q in tones]
    for x, y, z in pts:
        for _ in range(blades): a = R_.uniform(0, 6.28); q = h * R_.uniform(.6, 1.25); w = .045 * q; i = len(v); d = Vector((math.cos(a), math.sin(a), 0)); s = Vector((-d.y, d.x, 0)); o = Vector((x, y, z)) + d * .10 * q * R_.random(); v += [tuple(o - s * w), tuple(o + s * w), tuple(o + d * q * R_.uniform(.15, .55) + Vector((0, 0, q)))]; f.append((i, i + 1, i + 2)); g = R_.choice(tone); c += [tuple(k * .6 for k in g)] * 2 + [tuple(min(1, k * 1.25) for k in g)]
    net(v, f, c, 'leaf', False)
def pine_(x, y, h, z=0, snow=True, fine=24):         # boughs that hang, with snow on them
    turned([(.028 * h, 0), (.02 * h, .5 * h)], 'bark', (x, y, z), 'z', 10); v, f, c = [], [], []; sv, sf, sc = [], [], []; k = 10; g0, g1, w0, w1 = lin((22, 66, 50)), lin((62, 128, 90)), lin((206, 222, 240)), lin((252, 254, 255))
    def bough(V, F, C, a, r0, r, zt, zb, w, ca, cb): d = Vector((math.cos(a), math.sin(a), 0)); s = Vector((-d.y, d.x, 0)); o = Vector((x, y, 0)); i = len(V); V += [tuple(o + d * r0 + Vector((0, 0, zt))), tuple(o + d * (r0 + (r - r0) * .55) - s * w + Vector((0, 0, zt + (zb - zt) * .52))), tuple(o + d * r + Vector((0, 0, zb))), tuple(o + d * (r0 + (r - r0) * .55) + s * w + Vector((0, 0, zt + (zb - zt) * .52))), tuple(o + d * (r0 + (r - r0) * .55) + Vector((0, 0, zt + (zb - zt) * .38)))]; F += [(i, i + 1, i + 4), (i + 1, i + 2, i + 4), (i + 2, i + 3, i + 4), (i + 3, i, i + 4)]; C += [ca, cb, cb, cb, mix(ca, cb, .5)]
    for i in range(k):
        t = i / k; r = (.215 * (1 - t) ** .9 + .022) * h; zt = z + (.15 + .82 * t) * h + .05 * h; n = max(9, round(fine * (1 - .55 * t)))
        for j in range(n):
            a = math.tau * (j + R_.uniform(-.25, .25)) / n + i; q = r * R_.uniform(.82, 1.12); drop = .115 * h * (1 - .35 * t) * R_.uniform(.85, 1.15); w = 1.25 * math.pi * q * .55 / n; bough(v, f, c, a, .01 * h, q, zt, zt - drop, w, g0, tuple(m * R_.uniform(.8, 1.15) for m in g1))
            if snow and R_.random() < .82: bough(sv, sf, sc, a + R_.uniform(-.05, .05), .01 * h, q * R_.uniform(.62, .95), zt + .012 * h, zt - drop * .80 + .014 * h, w * .80, w1, mix(w0, w1, R_.random()))
    net(v, f, c, 'leaf', False); snow and net(sv, sf, sc, 'snow', False)
def temperate():
    river = lambda y: -.25 + 1.5 * math.sin(y * .34 + .4) * min(1, y / 7) + .06 * y; half = lambda y: max(.30, 1.50 - .085 * y); d = lambda x, y: abs(x - river(y)) - half(y); G, S_, T_ = lin((104, 156, 54)), lin((150, 112, 72)), lin((74, 124, 42)); up = lambda y: .012 * max(0, y - 14) ** 1.25
    g = lambda x, y: (-.36 + .36 * min(1, max(0, d(x, y) + .12) / .62) ** .55) + .06 * wob(x, y) * min(1, max(0, d(x, y))) + up(y)
    land_(g, lambda x, y, z: mix(S_, mix(T_, G, .5 + .5 * wob(x, y, 1.4)), (d(x, y) - .24 + .10 * wob(x, y, 2.6)) / .16), river=river, half=half); box(-9, 9, -1, 34, -.30, -.20, 'stream')
    for x, y, r in ((-.95, 1.75, .30), (.10, 2.35, .34), (.80, 1.55, .22), (-1.45, 2.6, .25), (1.15, 2.9, .28), (-.35, 3.7, .22), (.85, 4.2, .19), (-1.85, 1.55, .34), (1.70, 2.1, .25), (-.55, 5.1, .17), (.45, 5.6, .16)): rock(x, y, -.15, r, R_.choice(('boulder', 'boulder2')))
    A, B, C_ = ((34, 78, 28), (78, 146, 46), (118, 184, 60), (170, 216, 96)), ((104, 66, 30), (176, 122, 50), (214, 164, 74), (242, 206, 120)), ((92, 34, 30), (158, 62, 44), (204, 104, 60)); O.C.update({'dg': (A[0], .9, 0, 0), 'db': (B[0], .9, 0, 0), 'dr': (C_[0], .9, 0, 0)}); D_ = ((52, 104, 44), (70, 140, 66), (104, 178, 86), (150, 206, 116))
    T = lambda x, y, h, tones, inner, **k: tree_(x, y, h, (inner,) + tones, g(x, y), **k)
    T(-2.75, 3.3, 3.2, A[1:], 'dg', wide_=1.12, n=48, fine=150); T(2.35, 4.2, 3.8, B[1:], 'db', wide_=1.0, n=54, fine=150); T(4.3, 5.6, 3.0, A[1:], 'dg', n=36, fine=80); T(-4.6, 5.9, 3.1, A[1:], 'dg', n=36, fine=80); T(-1.9, 8.8, 2.5, C_[1:], 'dr', n=30, fine=70)
    for i in range(52): x = R_.uniform(-13, 13); y = R_.uniform(10.5, 22); abs(x - river(y)) > .9 and T(x, y, R_.uniform(2.3, 3.5), *R_.choice(((A[1:], 'dg'), (A[1:], 'dg'), (D_[1:], 'dg'), (B[1:], 'db'))), wide_=1.2, n=20, fine=34)
    grass([(x, y, g(x, y)) for x, y in ((R_.uniform(-3.5, 3.5) * (.5 + y / 6), y) for y in (R_.uniform(.5, 7) for _ in range(900))) if d(x, y) > .34], .085, ((112, 166, 60), (84, 138, 46), (140, 186, 78)))
def arctic():
    river = lambda y: 1.15 - .10 * y + .9 * math.sin(y * .28 + 2.2); half = lambda y: max(.25, 1.0 - .045 * y); d = lambda x, y: abs(x - river(y)) - half(y); W_, B_, K = lin((250, 252, 255)), lin((222, 234, 248)), lin((112, 104, 98))
    g = lambda x, y: (-.36 + .42 * min(1, max(0, d(x, y) + .10) / .42) ** .5) + .07 * wob(x, y) * min(1, max(0, d(x, y)))
    land_(g, lambda x, y, z: mix(K, mix(B_, W_, .5 + .5 * wob(x, y, 1.2)), (d(x, y) - .02 + .05 * wob(x, y, 3)) / .10), kind='snow', river=river, half=half); box(-9, 9, -1, 40, -.30, -.20, 'icy')
    for x, y, r in ((-1.0, 1.9, .28), (-.5, 2.6, .23), (-1.6, 2.7, .27), (2.6, 2.2, .25), (2.9, 3.0, .30), (.35, 1.9, .2), (1.0, 2.7, .17), (.2, 3.4, .16), (2.2, 1.7, .2)): rock(x, y, g(x, y) + .02, r, 'boulder'); keep = R_.getstate(); rock(x - .015, y + .02, g(x, y) + .05 + r * .24, r * .84, 'snowy'); R_.setstate(keep)
    for x, y, h in ((-2.9, 3.0, 3.7), (-2.0, 4.7, 3.2), (-3.9, 4.4, 3.6), (-3.1, 6.4, 3.3), (3.9, 5.2, 3.2), (3.0, 7.0, 3.0), (4.9, 7.2, 3.4), (2.3, 9.4, 2.8), (-1.9, 9.0, 2.9)): pine_(x, y, h, g(x, y), True, 34)
    for i in range(40): x = R_.uniform(-13, 13); y = R_.uniform(11, 24); abs(x - river(y)) > .9 and pine_(x, y, R_.uniform(2.3, 3.2), g(x, y), True, 15)
    peak = lambda x, y: sum(h * max(0, 1 - math.hypot((x - cx) / w, (y - 40) / 7)) ** 1.15 for cx, h, w in ((-9, 9.5, 11), (3, 12.0, 12), (14, 9.0, 10), (-19, 7.5, 10))) * (1 + .16 * wob(x, y, 1.6) + .05 * wob(x, y, 5)) + .5 * wob(x, y, .8) - .4; R0, R1 = lin((92, 100, 116)), lin((138, 146, 160))
    land_(peak, lambda x, y, z: mix(mix(R0, R1, .5 + .5 * wob(x, y, 3.3)), W_, (z - 3.6 - 1.9 * wob(x, y, 1.7) - 1.2 * wob(x, y, 5.1)) / .8), -30, 30, 31, 49, 230, 90, 'snow')
def cactus(x, y, h):
    ribs = lambda p, r: (pipe(p, r, 'cact'), [pipe([(a + r * .93 * math.cos(q), b + r * .93 * math.sin(q), c) for a, b, c in p], r * .16, 'cact2') for q in (math.tau * i / 11 for i in range(11))]); ribs([(x, y, -.1), (x, y, h)], .105 * h)
    for s, a, b in ((-1, .38, .74), (1, .52, .92)): bend = [(x + s * h * (.27 - .19 * math.cos(q)) if q < 1.5 else x + s * .27 * h, y - .02, a * h + .10 * h * (1 - math.cos(q))) for q in (1.571 * i / 8 for i in range(9))]; pipe([(x, y, a * h)] + [(x + s * .27 * h * math.sin(q), y - .02, a * h + .11 * h * (1 - math.cos(q))) for q in (1.571 * i / 9 for i in range(10))], .064 * h, 'cact'); ribs([(x + s * .27 * h, y - .02, a * h + .11 * h), (x + s * .27 * h, y - .02, b * h)], .066 * h)
def palm(x, y, h, z=0):                              # leaves with fingers
    pipe([(x, y, z), (x + .04 * h, y, z + .5 * h), (x + .02 * h, y, z + h)], .024 * h, 'bark'); v, f, c = [], [], []; g0, g1 = lin((44, 104, 40)), lin((122, 178, 70))
    for i in range(13):
        a = math.tau * i / 13 + .2; L = .42 * h * R_.uniform(.85, 1.1); n = Vector((-math.sin(a), math.cos(a), 0)); at = lambda t: Vector((x + .02 * h + L * t * math.cos(a), y + L * t * math.sin(a), z + h + .17 * h * math.sin(t * 2.4) - .34 * h * t * t)); m = 15
        for j in range(1, m + 1):
            t = j / m; p, q = at(t - .07), at(t + .02); w = .13 * h * math.sin(math.pi * min(.97, .12 + .86 * t)) ** .6
            for s in (-1, 1): k = len(v); tip = q + n * s * w + (q - p) * 1.1 - Vector((0, 0, .055 * h)); v += [tuple(p), tuple(q), tuple(tip)]; f.append((k, k + 1, k + 2)); e = mix(g0, g1, R_.uniform(.2, 1)); c += [g0, g0, e]
    net(v, f, c, 'leaf', False)
def tropic():
    E_, F_, G_ = lin((226, 156, 84)), lin((196, 120, 62)), lin((128, 146, 70)); g = lambda x, y: .10 * wob(x, y, .6) + .05 * wob(x, y, 1.7) + (.45 * math.exp(-((y - 16) / 4) ** 2)); green = lambda x, y: max((wob(x * 1.3 + 4, y * .9, .9) - .40) / .35 if y > 3.0 else 0, (y - 14.5) / 4)
    land_(g, lambda x, y, z: mix(mix(E_, F_, .5 + .9 * wob(x, y, 1.3) - .2), G_, green(x, y))); cactus(-.55, 3.9, 2.35)
    part(lambda: ([ball((0, 0, .36), .34, 'cact', 1.25, 26)], [pipe([(.34 * math.cos(q) * math.cos(t), .34 * math.sin(q) * math.cos(t), .36 + .425 * math.sin(t)) for t in (-1.2 + 2.6 * j / 10 for j in range(11))], .022, 'cact2') for q in (math.tau * i / 14 for i in range(14))]), Matrix.Translation((-2.0, 3.0, 0)) @ Matrix.Diagonal((1.0, 1.0, 1.15, 1)))
    for cx, cy, k in ((1.85, 2.35, 1.0), (2.9, 3.7, .8), (-3.3, 5.2, .7)):
        v, f, c = [], [], []; g0, g1 = lin((52, 104, 74)), lin((150, 200, 150))
        for i in range(24): a = 2.39996 * i; e = 1.35 - 1.15 * math.sqrt(i / 24); L = (.45 + .30 * math.sqrt(i / 24)) * k; t_ = Vector((math.cos(a) * math.cos(e), math.sin(a) * math.cos(e), math.sin(e))); n = Vector((-math.sin(a), math.cos(a), 0)); u = t_.cross(n); o = Vector((cx, cy, g(cx, cy) + .02)); j = len(v); W5 = .070 * k; v += [tuple(o + n * W5 * .5), tuple(o - n * W5 * .5), tuple(o + t_ * L * .42 + n * W5 - u * .02), tuple(o + t_ * L * .40 + u * .028 * k), tuple(o + t_ * L * .42 - n * W5 - u * .02), tuple(o + t_ * L)]; f += [(j, j + 3, j + 2), (j, j + 1, j + 3), (j + 1, j + 4, j + 3), (j + 2, j + 3, j + 5), (j + 3, j + 4, j + 5)]; c += [g0, g0, g1, mix(g0, g1, .45), g1, mix(g0, g1, .8)]
        net(v, f, c, 'leaf', False)
    for x, y, r in ((.6, 2.0, .10), (.95, 2.3, .13), (-1.2, 2.0, .09), (3.2, 2.6, .14), (-2.9, 2.2, .12), (.3, 5.2, .15), (.75, 2.15, .06)): rock(x, y, g(x, y) + .02, r, 'stone_')
    grass([(x, y, g(x, y)) for x, y in ((R_.uniform(-1, 1) * (1.2 + y * .8), y) for y in (R_.uniform(1.4, 13) for _ in range(2600))) if green(x, y) > R_.uniform(.15, .9)], .13, ((150, 158, 78), (116, 140, 62), (176, 170, 92)), 7); grass([(R_.uniform(-3, 3), R_.uniform(1.4, 6), .02) for _ in range(26)], .16, ((158, 156, 78), (126, 144, 66)), 12)
    [palm(x, y, h, g(x, y)) for x, y, h in ((3.4, 13, 3.4), (4.5, 14, 2.9), (6.0, 15, 3.2), (2.2, 15, 2.6), (7.4, 14, 2.8), (-6.8, 15, 3.0))]; A, B = ((72, 134, 44), (104, 166, 56), (148, 198, 84)), ((104, 122, 50), (140, 152, 70), (176, 180, 92)); O.C.update({'dg': ((44, 92, 34), .9, 0, 0)})
    for i in range(34): x, y = R_.uniform(-14, 14), R_.uniform(17, 24); tree_(x, y, R_.uniform(1.5, 2.3), ('dg',) + R_.choice((A, A, B)), g(x, y), 1.4, 13, 34)
def balltree(x, y, h, m, r=.33):
    turned([(.050 * h, 0), (.042 * h, .52 * h)], 'stick', (x, y, 0), 'z', 24); c = .72 * h; q = r * h; ball((x, y, c), q, 'balloon', 1, 48)
    for a, b, g in ((-.36, -.04, m), (.32, .56, m), (.60, .68, 'milk')): turned([(math.sqrt(max(0, 1 - t * t)) * q * 1.012, c + t * q) for t in (a + (b - a) * i / 8 for i in range(9))], g, (x, y, 0), 'z', 56)
def toyland():
    for i in range(-16, 17):
        for j in range(0, 30):
            red = 2 <= i <= 5 and 11 <= j <= 13; m = ('candy' if (i + j) % 2 else 'milk') if red else ('lawn1' if (i + j) % 2 else 'lawn2'); X = i * 1.15 + .30; Y = j * 1.15 - .4; box(X, X + 1.15, Y, Y + 1.15, -.1, 0, m)
    for a in ((-2.55, 3.5, 2.55, 'sky1'), (-1.05, 4.6, 2.95, 'lilac'), (.75, 8.2, 2.5, 'lemon'), (5.2, 9.2, 2.5, 'sky1'), (-5.2, 8.6, 2.8, 'candy'), (3.3, 14.5, 2.6, 'lilac'), (-2.6, 15, 2.7, 'lemon'), (8.6, 15, 2.6, 'lemon')): balltree(*a)
    part(lambda: (box(0, 1.7, 0, 1.4, 0, 1.0, 'lemon', .06), prism([(-.12, 1.0), (.70, 1.75), (1.52, 1.0)], 'x', -.12, 1.82, 'candy'), box(.65, 1.05, -.02, .0, 0, .62, 'sky1')), Matrix.Translation((-.6, 17, 0)))
    for x, z, k in ((-10, 8.6, 2.0), (-3.2, 9.9, 1.6), (4.2, 8.9, 2.0), (12, 9.6, 1.9)): [ball((x + dx * k, 28, z + dz * k), r * k, 'puff', 1, 32) for dx, dz, r in ((-.85, -.05, .42), (-.30, .12, .56), (.35, .06, .50), (.90, -.08, .38))]
#          what, eye height, looks down, lens, sky above and at the horizon, sun: strength, from where
SET = {'temperate': (temperate, 1.55, 3.4, 30, ((58, 134, 222), (186, 220, 246)), 3.6, (-.55, -.50, .72)), 'arctic': (arctic, 1.75, 2.6, 30, ((52, 126, 214), (204, 228, 246)), 3.2, (-.60, -.45, .62)), 'tropic': (tropic, 1.45, 3.6, 30, ((36, 118, 216), (188, 220, 240)), 4.0, (.50, -.55, .75)), 'toyland': (toyland, 1.95, 6.0, 30, ((52, 136, 232), (170, 216, 250)), 3.6, (-.50, -.55, .72))}
CLOUDS = {'temperate': ((3.1, 1.7, .4), .52, .60), 'arctic': ((7.3, 2.2, .1), .55, .66), 'tropic': ((1.3, 5.2, .7), .60, .70)}
def view(name):
    f, eye, tilt, lens_, sky_, power, sun_ = SET[name]; R_.seed(7); bpy.ops.wm.read_factory_settings(use_empty=True); O.MATS.clear(); s = bpy.context.scene; s.render.engine = 'CYCLES'; s.cycles.device = 'CPU'; s.cycles.use_denoising = False; s.cycles.samples = int(os.environ.get('SAMPLES', 48)); s.cycles.max_bounces = 4; s.cycles.seed = 5; s.render.threads_mode = 'FIXED'; s.render.threads = int(os.environ.get('THREADS', 1)); s.render.resolution_x, s.render.resolution_y = W, H; s.view_settings.view_transform = 'Standard'; s.render.image_settings.file_format = 'PNG'
    O.ROOT = bpy.data.objects.new('root', None); s.collection.objects.link(O.ROOT); f(); cam = bpy.data.objects.new('cam', bpy.data.cameras.new('cam')); s.collection.objects.link(cam); s.camera = cam; cam.data.lens = lens_; cam.data.clip_end = 300; cam.location = (0, -1.6, eye); cam.rotation_euler = (math.radians(90 - tilt), 0, 0)
    sun = bpy.data.objects.new('sun', bpy.data.lights.new('sun', 'SUN')); s.collection.objects.link(sun); sun.data.color = (1, .96, .88); sun.data.energy = power; sun.data.angle = math.radians(2.5); sun.rotation_euler = Vector(sun_).to_track_quat('Z', 'Y').to_euler()
    w = bpy.data.worlds.new('w'); s.world = w; w.use_nodes = True; n, l = w.node_tree.nodes, w.node_tree.links; bg = n['Background']; tc = n.new('ShaderNodeTexCoord'); sp = n.new('ShaderNodeSeparateXYZ'); l.new(tc.outputs['Generated'], sp.inputs[0]); r = n.new('ShaderNodeValToRGB'); e = r.color_ramp.elements; e[0].position, e[1].position = .0, .42; e[0].color = (*[(v / 255) ** 2.2 for v in sky_[1]], 1); e[1].color = (*[(v / 255) ** 2.2 for v in sky_[0]], 1); l.new(sp.outputs['Z'], r.inputs[0]); bg.inputs[1].default_value = 1.0; last = r.outputs[0]
    if name in CLOUDS:                               # clouds from noise, flatter than high, grey where they are thin
        at_, lo, hi = CLOUDS[name]; mp = n.new('ShaderNodeMapping'); mp.inputs['Scale'].default_value = (1, 1, 2.6); mp.inputs['Location'].default_value = at_; l.new(tc.outputs['Generated'], mp.inputs[0]); no = n.new('ShaderNodeTexNoise'); no.inputs['Scale'].default_value = 3.1; no.inputs['Detail'].default_value = 10; no.inputs['Roughness'].default_value = .52; l.new(mp.outputs[0], no.inputs['Vector']); mr = n.new('ShaderNodeMapRange'); mr.interpolation_type = 'SMOOTHSTEP'; mr.inputs['From Min'].default_value, mr.inputs['From Max'].default_value = lo, hi; l.new(no.outputs['Fac'], mr.inputs['Value'])
        cr = n.new('ShaderNodeValToRGB'); q = cr.color_ramp.elements; q[0].position, q[1].position = lo, hi + .10; q[0].color = (.60, .70, .82, 1); q[1].color = (1, 1, 1, 1); l.new(no.outputs['Fac'], cr.inputs[0]); mx = n.new('ShaderNodeMix'); mx.data_type = 'RGBA'; l.new(mr.outputs[0], mx.inputs['Factor']); l.new(last, mx.inputs[6]); l.new(cr.outputs[0], mx.inputs[7]); last = mx.outputs[2]
    l.new(last, bg.inputs[0]); return s
if __name__ == '__main__':
    a = sys.argv[sys.argv.index('--') + 1:]; os.makedirs(a[0], exist_ok=True); part_, parts = (int(q) for q in os.environ.get('PART', '0/1').split('/')); todo = [n for n in SET if len(a) < 2 or n in a[1:]]
    for name in todo[part_::parts]: s = view(name); s.render.filepath = os.path.join(a[0], name + '.png'); bpy.ops.render.render(write_still=True); print('DONE', name, flush=True)

"""Builds and renders the five headquarters of a company in Blender, seen as the game sees them.

    blender -b -P headquarters.py -- <folder> [part of a name]...          SIZE=2 renders twice as large, SAMPLES=64 is enough for a look

One tile is one unit, and the place is two by two of them; x runs to the lower left on the screen, y to the lower right, as in the game. Writes <name>@ground.png, <name>@body.png and <name>@cc.png (where the
company's colour goes); pack.py cuts them into the pictures of the four tiles. The materials and shapes come from the airports, ../airports/buildings.py.
"""
import bpy, math, os, random, sys
sys.path.insert(0, os.environ.get('AIRPORTS', os.path.join(os.path.dirname(os.path.abspath(__file__)), '..', 'airports')))
import buildings as b
from buildings import box, tube, bar, panel, obj, prism, mat, side
W, H = 512, 1120                                     # the picture in points of the largest size: two tiles across, and room for a tower
MIDDLE = 128 + 16                                    # how far the middle of the place lies above the lower edge of the picture
SIZE = int(os.environ.get('SIZE', 1)); F = .138      # a storey of the houses in the towns is about 22 points high
R = random.Random(7)

# ---- materials of their own
def nodes(name, build, cc=False):
    if name in b.MATS: return b.MATS[name]
    m = bpy.data.materials.new(name); m.use_nodes = True; t = m.node_tree; n, l = t.nodes, t.links; n.clear(); out = n.new('ShaderNodeOutputMaterial'); s = build(n, l); l.new(s.outputs[0], out.inputs[0])
    e = n.new('ShaderNodeEmission'); e.inputs[0].default_value = (1, 1, 1, 1) if cc else (0, 0, 0, 1); m['real'] = s.name; m['flat'] = e.name; b.MATS[name] = m; return m
def lin(c): return (*[(v / 255) ** 2.2 for v in c], 1)
def math_(n, l, op, a, c=None, clamp=False):
    q = n.new('ShaderNodeMath'); q.operation = op; q.use_clamp = clamp
    for i, w in enumerate((a, c)):
        if w is None: continue
        if isinstance(w, (int, float)): q.inputs[i].default_value = w
        else: l.new(w, q.inputs[i])
    return q.outputs[0]
def glass(name, col, wide, high, z0=0., lit=.10, blinds=.30, rough=.07, metal=.55):
    """A glass front: every pane has its own shade, some have a blind, and in a few there is light."""
    def build(n, l):
        M = lambda op, a, c=None, k=False: math_(n, l, op, a, c, k)
        tc = n.new('ShaderNodeTexCoord'); sp = n.new('ShaderNodeSeparateXYZ'); l.new(tc.outputs['Object'], sp.inputs[0])
        a = M('FLOOR', M('DIVIDE', M('ADD', sp.outputs[0], sp.outputs[1]), wide)); q = M('DIVIDE', M('SUBTRACT', sp.outputs[2], z0), high); f = M('FLOOR', q); fr = M('FRACT', q)
        c = n.new('ShaderNodeCombineXYZ'); l.new(a, c.inputs[0]); l.new(f, c.inputs[1]); w = n.new('ShaderNodeTexWhiteNoise'); w.noise_dimensions = '2D'; l.new(c.outputs[0], w.inputs['Vector']); s2 = n.new('ShaderNodeSeparateColor'); l.new(w.outputs['Color'], s2.inputs[0])
        shade = M('ADD', .72, M('MULTIPLY', s2.outputs[0], .50)); blind = M('MULTIPLY', M('LESS_THAN', s2.outputs[1], blinds), M('GREATER_THAN', fr, M('ADD', .25, M('MULTIPLY', s2.outputs[2], .6)))); light = M('LESS_THAN', s2.outputs[2], lit)
        col1 = n.new('ShaderNodeMix'); col1.data_type = 'RGBA'; col1.blend_type = 'MULTIPLY'; col1.inputs['Factor'].default_value = 1; col1.inputs[6].default_value = lin(col); cc_ = n.new('ShaderNodeCombineColor'); [l.new(shade, cc_.inputs[i]) for i in range(3)]; l.new(cc_.outputs[0], col1.inputs[7])
        col2 = n.new('ShaderNodeMix'); col2.data_type = 'RGBA'; l.new(M('MULTIPLY', blind, .55), col2.inputs['Factor']); l.new(col1.outputs[2], col2.inputs[6]); col2.inputs[7].default_value = lin((206, 204, 196))
        p = n.new('ShaderNodeBsdfPrincipled'); l.new(col2.outputs[2], p.inputs['Base Color']); l.new(M('ADD', rough, M('MULTIPLY', blind, .35)), p.inputs['Roughness']); l.new(M('MULTIPLY', M('SUBTRACT', 1., blind), metal), p.inputs['Metallic']); p.inputs['Specular IOR Level'].default_value = .8
        p.inputs['Emission Color'].default_value = lin((255, 226, 170)); l.new(M('MULTIPLY', light, .16), p.inputs['Emission Strength']); return p
    return nodes(name, build)
def leaves(name, col):
    def build(n, l):
        g = n.new('ShaderNodeObjectInfo'); w = n.new('ShaderNodeTexWhiteNoise'); w.noise_dimensions = '3D'; ge = n.new('ShaderNodeNewGeometry'); l.new(ge.outputs['Position'], w.inputs['Vector']); no = n.new('ShaderNodeTexNoise'); no.inputs['Scale'].default_value = 26; tc = n.new('ShaderNodeTexCoord'); l.new(tc.outputs['Object'], no.inputs['Vector'])
        M = lambda op, a, c=None: math_(n, l, op, a, c); f = M('ADD', .55, M('MULTIPLY', no.outputs['Fac'], .95)); mx = n.new('ShaderNodeMix'); mx.data_type = 'RGBA'; mx.blend_type = 'MULTIPLY'; mx.inputs['Factor'].default_value = 1; mx.inputs[6].default_value = lin(col); c = n.new('ShaderNodeCombineColor'); [l.new(f, c.inputs[i]) for i in range(3)]; l.new(c.outputs[0], mx.inputs[7])
        d = n.new('ShaderNodeBsdfDiffuse'); l.new(mx.outputs[2], d.inputs[0]); t = n.new('ShaderNodeBsdfTranslucent'); l.new(mx.outputs[2], t.inputs[0]); m = n.new('ShaderNodeMixShader'); m.inputs[0].default_value = .35; l.new(d.outputs[0], m.inputs[1]); l.new(t.outputs[0], m.inputs[2]); return m
    return nodes(name, build)
def K(k):
    T = {'stone': lambda: mat('stone', (206, 202, 192), .85, dirt=.16, dirt_size=9), 'paving': lambda: mat('paving', (196, 193, 184), .9, dirt=.22, dirt_size=14), 'plaza': lambda: mat('plaza', (178, 174, 166), .9, dirt=.25, dirt_size=10),
         'asphalt': lambda: mat('asphalt', (92, 92, 92), .95, dirt=.3, dirt_size=20), 'grass': lambda: mat('grass', (86, 120, 52), .95, dirt=.55, dirt_size=46), 'hedge': lambda: leaves('hedge', (62, 96, 44)), 'leaf': lambda: leaves('leaf', (92, 128, 54)), 'leaf2': lambda: leaves('leaf2', (74, 112, 52)),
         'trunk': lambda: mat('trunk', (92, 74, 56), .95, dirt=.4, dirt_size=30), 'white2': lambda: mat('white2', (232, 232, 228), .5, dirt=.08, grime=.05), 'alu': lambda: mat('alu', (188, 192, 196), .32, .75, dirt=.10), 'dark2': lambda: mat('dark2', (44, 47, 52), .45, .3, dirt=.15), 'roofing': lambda: mat('roofing', (158, 156, 150), .95, dirt=.35, dirt_size=6),
         'wood': lambda: mat('wood', (150, 104, 66), .7, planks=('Z', .028), dirt=.2), 'water': lambda: mat('water', (92, 150, 170), .04, .1, dirt=.05), 'solar': lambda: mat('solar', (26, 34, 66), .12, .5, dirt=.1), 'tyre': lambda: mat('tyre', (24, 24, 25), .9, dirt=.1), 'carglass': lambda: mat('carglass', (18, 24, 30), .05, .4, dirt=.05), 'pad': lambda: mat('pad', (84, 88, 92), .9, dirt=.2, dirt_size=12),
         'lobby': lambda: glass('lobby', (92, 120, 132), .062, F, lit=.85, blinds=0., rough=.05, metal=.25), 'deck': lambda: mat('deck', (168, 128, 88), .8, planks=('X', .024), dirt=.2), 'line': lambda: mat('line', (238, 238, 232), .6, dirt=.1), 'yline': lambda: mat('yline', (240, 200, 40), .6, dirt=.1), 'brick': lambda: mat('brick', (150, 84, 62), .9, ribs=('Z', .0125, .002), dirt=.30, dirt_size=16)}
    return T[k]() if k in T else b.M(k)
def bx(x0, x1, y0, y1, z0, z1, m): return box(x0, x1, y0, y1, z0, z1, K(m) if isinstance(m, str) else m)
def on_ground(f):                                     # what it builds lies flat on the ground, which the game draws before everything that stands on it
    def g(*a, **k): b.on('ground'); f(*a, **k); b.on('body')
    return g

# ---- what stands around
def tree(x, y, h=.42, r=.13, m='leaf', n=520, q0=0.):
    tube(x, y, .012, q0, q0 + h * .55, K('trunk'), 8, .007); v, f = [], []; k = random.Random(int(x * 977 + y * 7919))
    for i in range(n):
        while True:
            p = [k.uniform(-1, 1) for _ in range(3)]; d = math.sqrt(sum(q * q for q in p))
            if .35 < d < 1: break
        lump = 1 + .16 * math.sin(5 * p[0] + 3 * p[1]) + .12 * math.sin(7 * p[2] + 2 * p[0]); cx, cy, cz = x + p[0] * r * lump, y + p[1] * r * lump, q0 + h * .66 + p[2] * h * .36 * lump; s = k.uniform(.010, .019); a, c = k.uniform(0, 6.283), k.uniform(-.9, .9)
        u = (math.cos(a) * s, math.sin(a) * s, 0); w = (-math.sin(a) * math.sin(c) * s, math.cos(a) * math.sin(c) * s, math.cos(c) * s); o = len(v)
        v += [(cx + i_ * u[0] + j_ * w[0], cy + i_ * u[1] + j_ * w[1], cz + i_ * u[2] + j_ * w[2]) for i_, j_ in ((-1, -1), (1, -1), (1, 1), (-1, 1))]; f.append((o, o + 1, o + 2, o + 3))
    obj(v, f, K(m))
def hedge(x0, x1, y0, y1, h=.055):
    v, f = [], []; k = random.Random(int(x0 * 991 + y0 * 1777)); n = int((x1 - x0 + y1 - y0) * 420)
    bx(x0 + .008, x1 - .008, y0 + .008, y1 - .008, 0, h * .85, 'hedge')
    for i in range(n):
        x, y, q = k.uniform(x0, x1), k.uniform(y0, y1), k.uniform(.2, 1) * h; s = k.uniform(.006, .011); a, c = k.uniform(0, 6.283), k.uniform(-.8, .8); u = (math.cos(a) * s, math.sin(a) * s, 0); w = (-math.sin(a) * math.sin(c) * s, math.cos(a) * math.sin(c) * s, math.cos(c) * s); o = len(v)
        v += [(x + i_ * u[0] + j_ * w[0], y + i_ * u[1] + j_ * w[1], q + j_ * w[2]) for i_, j_ in ((-1, -1), (1, -1), (1, 1), (-1, 1))]; f.append((o, o + 1, o + 2, o + 3))
    obj(v, f, K('hedge'))
def car(x, y, along, col):                            # along: 'x' or 'y'
    m = nodes('car%d' % sum(c * (i + 1) for i, c in enumerate(col)), lambda n, l: (lambda p: ([p.inputs['Base Color'].__setattr__('default_value', lin(col)), p.inputs['Roughness'].__setattr__('default_value', .22), p.inputs['Metallic'].__setattr__('default_value', .2)], p)[1])(n.new('ShaderNodeBsdfPrincipled')))
    P = lambda a0, a1, c0, c1, q0, q1, k: box(x + a0, x + a1, y + c0, y + c1, q0, q1, k) if along == 'x' else box(x + c0, x + c1, y + a0, y + a1, q0, q1, k)
    P(-.115, .115, -.047, .047, .018, .052, m); P(-.070, .062, -.041, .041, .052, .082, K('carglass')); P(-.058, .050, -.039, .039, .080, .086, m)
    for a in (-.075, .072):
        for c in (-.044, .044): P(a - .019, a + .019, c - .007, c + .007, 0, .036, K('tyre'))
CARS = ((196, 40, 36), (228, 228, 226), (40, 62, 110), (60, 62, 66), (180, 184, 188), (222, 178, 44))
def flags(x, y, along, n=3, h=.52, gap=.10):
    for i in range(n):
        px, py = (x + i * gap, y) if along == 'x' else (x, y + i * gap); tube(px, py, .006, 0, h, K('alu'), 10, .004); v, f = [], []
        for j in range(9): t = j / 8; w = .010 * math.sin(t * 7 + i); a = (px + w, py + .008 + t * .115) if along == 'x' else (px + .008 + t * .115, py + w); v += [(a[0], a[1], h - .008 - t * .010), (a[0], a[1], h - .080 - t * .014)]
        obj(v, [(2 * j, 2 * j + 2, 2 * j + 3, 2 * j + 1) for j in range(8)], K('cc'), smooth=True)
def helipad(cx, cy, q, r=.30, legs=True):
    """A round deck with a rim, a yellow ring, an H and lights."""
    if legs: [bar((cx + r * .62 * math.cos(a), cy + r * .62 * math.sin(a), q - .11), (cx + r * .80 * math.cos(a), cy + r * .80 * math.sin(a), q), .016, K('alu')) for a in [i * math.pi / 4 for i in range(8)]]
    tube(cx, cy, r, q, q + .020, K('alu'), 64); tube(cx, cy, r * .97, q + .020, q + .024, K('pad'), 64)
    ring(cx, cy, r * .80, r * .87, q + .0245, 'yline'); s = r * .30
    for a, c, d, e in ((-s, -s * .62, -s, s), (s * .62, s, -s, s), (-s * .62, s * .62, -s * .17, s * .17)): flat([(cx + (u + v) * .7071, cy + (u - v) * .7071) for u, v in ((a, d), (c, d), (c, e), (a, e))], q + .0255, 'line')
    for i in range(12): a = i * math.pi / 6; tube(cx + r * .93 * math.cos(a), cy + r * .93 * math.sin(a), .008, q + .022, q + .034, K('lamp' if i % 3 == 0 else 'warm'), 8)
def ring(cx, cy, r0, r1, q, m, n=64):
    v = [(cx + r * math.cos(2 * math.pi * i / n), cy + r * math.sin(2 * math.pi * i / n), q) for r in (r0, r1) for i in range(n)]; obj(v, [(i, (i + 1) % n, n + (i + 1) % n, n + i) for i in range(n)], K(m))
def flat(pts, q, m): obj([(x, y, q) for x, y in pts], [tuple(range(len(pts)))], K(m) if isinstance(m, str) else m)
def aircon(x, y, q, s=1.):
    bx(x, x + .13 * s, y, y + .10 * s, q, q + .055 * s, 'alu')
    for a in (.036, .094): tube(x + a * s, y + .05 * s, .026 * s, q + .055 * s, q + .062 * s, K('dark2'), 20)
def solar(x0, x1, y0, y1, q, n=4):
    d = (x1 - x0) / n
    for i in range(n): a = x0 + i * d; prism([(a + .006, q + .004), (a + d - .010, q + .034), (a + d - .010, q + .038), (a + .006, q + .008)], 'y', y0, y1, K('solar'))
def railing(x0, x1, y0, y1, q, h=.030, m='alu'):
    for z_ in (.55, 1.): [bar(p, r_, .0035, K(m)) for p, r_ in (((x0, y0, q + h * z_), (x1, y0, q + h * z_)), ((x1, y0, q + h * z_), (x1, y1, q + h * z_)), ((x1, y1, q + h * z_), (x0, y1, q + h * z_)), ((x0, y1, q + h * z_), (x0, y0, q + h * z_)))]

# ---- a block of storeys with a glass front
def block(x0, x1, y0, y1, z0, floors, look, fh=F, bay=.062, roof=True, band=.030, fin=.012, faces=('sw', 'se')):
    """look: (glass, colour of the storeys' edges, colour of the posts or None, every how many bays a post)"""
    gl, edge, post, every = look; top = z0 + floors * fh; bx(x0 + .004, x1 - .004, y0 + .004, y1 - .004, z0, top, gl)
    for i in range(floors + 1):
        q = z0 + i * fh; bx(x0 - .004, x1 + .004, y0 - .004, y1 + .004, max(z0, q - band * .5), q + band * .5, edge)
    if post:
        for face in faces:
            a0, a1 = (y0, y1) if face == 'sw' else (x0, x1); n = max(1, round((a1 - a0) / (bay * every)))
            for i in range(n + 1):
                a = a0 + (a1 - a0) * i / n
                if face == 'sw': bx(x1 - .002, x1 + fin, a - .0035, a + .0035, z0, top, post)
                else: bx(a - .0035, a + .0035, y1 - .002, y1 + fin, z0, top, post)
    if roof:
        bx(x0 + .012, x1 - .012, y0 + .012, y1 - .012, top, top + .006, 'roofing')
        for r_ in ((x0 - .004, x1 + .004, y0 - .004, y0 + .010), (x0 - .004, x1 + .004, y1 - .010, y1 + .004), (x0 - .004, x0 + .010, y0, y1), (x1 - .010, x1 + .004, y0, y1)): bx(*r_, top, top + .034, edge)
    return top
# ---- the family: round corners, white bands around every storey, and glass between them
def around(x0, x1, y0, y1, r, n=9):
    """The outline of a house with round corners."""
    out = []
    for cx, cy, a0 in ((x1 - r, y1 - r, 0), (x0 + r, y1 - r, 90), (x0 + r, y0 + r, 180), (x1 - r, y0 + r, 270)): out += [(cx + r * math.cos(math.radians(a0 + 90 * i / n)), cy + r * math.sin(math.radians(a0 + 90 * i / n))) for i in range(n + 1)]
    return out
def turned(pts, deg, k=1., c=None):
    cx, cy = c or (sum(p[0] for p in pts) / len(pts), sum(p[1] for p in pts) / len(pts)); a = math.radians(deg); return [(cx + ((x - cx) * math.cos(a) - (y - cy) * math.sin(a)) * k, cy + ((x - cx) * math.sin(a) + (y - cy) * math.cos(a)) * k) for x, y in pts]
def grown(pts, d):                                    # the outline moved outward by d
    n = len(pts); out = []
    for i, (x, y) in enumerate(pts):
        (xa, ya), (xb, yb) = pts[i - 1], pts[(i + 1) % n]; tx, ty = xb - xa, yb - ya; k = math.hypot(tx, ty) or 1; out.append((x + ty / k * d, y - tx / k * d))
    return out
def slab(pts, z0, z1, m, smooth=False): return prism(pts, 'z', z0, z1, K(m) if isinstance(m, str) else m, smooth=smooth)
def posts(rows, m, w=.0045, deep=.006, step=.040):
    """rows: [(outline, from height, to height)]. The posts of all storeys in one piece, evenly along each outline."""
    v, f = [], []
    for pts, z0, z1 in rows:
        n = len(pts); lens = [math.dist(pts[i], pts[(i + 1) % n]) for i in range(n)]; total = sum(lens); count = max(4, round(total / step)); i, gone = 0, 0.
        for k in range(count):
            t = total * k / count
            while t > gone + lens[i]: gone += lens[i]; i += 1
            (xa, ya), (xb, yb) = pts[i], pts[(i + 1) % n]; q = (t - gone) / (lens[i] or 1); dx, dy = (xb - xa) / (lens[i] or 1), (yb - ya) / (lens[i] or 1); x, y = xa + (xb - xa) * q, ya + (yb - ya) * q; nx, ny = dy, -dx; o = len(v)
            for z_ in (z0, z1): v += [(x + dx * s_ * w / 2 + nx * d_, y + dy * s_ * w / 2 + ny * d_, z_) for s_, d_ in ((-1, 0), (1, 0), (1, deep), (-1, deep))]
            f += [(o + 1, o + 2, o + 6, o + 5), (o + 2, o + 3, o + 7, o + 6), (o + 3, o, o + 4, o + 7)]
    obj(v, f, K(m))
def house(shape, z0, floors, gl, edge='white2', post='alu', fh=F, band=.036, out=.016, step=.040, ground_floor=None, last=True):
    """shape(i): the outline of the storey i. Returns the height of its roof."""
    rows = []
    for i in range(floors):
        q = z0 + i * fh; pts = shape(i); slab(pts, q, q + fh, gl if not (i == 0 and ground_floor) else ground_floor); slab(grown(pts, out), q + fh - band / 2, q + fh + band / 2, edge); rows.append((pts, q, q + fh))
    if post: posts(rows, post, step=step)
    top = z0 + floors * fh
    if last: slab(grown(shape(floors - 1), -.012), top, top + band / 2 + .003, 'roofing')
    return top + band / 2
def crown(pts, q, h, m='cc', out=.016, w=.012):       # a wall around the roof
    n = len(pts); a, c = grown(pts, out), grown(pts, out - w); v = [(x, y, z_) for z_ in (q, q + h) for x, y in a + c]; k = 2 * n
    obj(v, [(i, (i + 1) % n, k + (i + 1) % n, k + i) for i in range(n)] + [(n + (i + 1) % n, n + i, k + n + i, k + n + (i + 1) % n) for i in range(n)] + [(k + i, k + (i + 1) % n, k + n + (i + 1) % n, k + n + i) for i in range(n)], K(m))
def pane(name, cx, cy, n, col=(58, 92, 116), high=F, z0=0., **kw): return glass_round(name, col, cx, cy, n, high, z0, **kw)
def glass_round(name, col, cx, cy, n_, high, z0, lit=.08, blinds=.22, rough=.06, metal=.60):
    """The same glass, its panes counted around a middle."""
    def build(n, l):
        M = lambda op, a, c=None, k=False: math_(n, l, op, a, c, k); tc = n.new('ShaderNodeTexCoord'); sp = n.new('ShaderNodeSeparateXYZ'); l.new(tc.outputs['Object'], sp.inputs[0])
        a = M('FLOOR', M('MULTIPLY', M('ARCTAN2', M('SUBTRACT', sp.outputs[1], cy), M('SUBTRACT', sp.outputs[0], cx)), n_ / 6.28319)); q = M('DIVIDE', M('SUBTRACT', sp.outputs[2], z0), high); f = M('FLOOR', q); fr = M('FRACT', q)
        c = n.new('ShaderNodeCombineXYZ'); l.new(a, c.inputs[0]); l.new(f, c.inputs[1]); w = n.new('ShaderNodeTexWhiteNoise'); w.noise_dimensions = '2D'; l.new(c.outputs[0], w.inputs['Vector']); s2 = n.new('ShaderNodeSeparateColor'); l.new(w.outputs['Color'], s2.inputs[0])
        shade = M('ADD', .70, M('MULTIPLY', s2.outputs[0], .55)); blind = M('MULTIPLY', M('LESS_THAN', s2.outputs[1], blinds), M('GREATER_THAN', fr, M('ADD', .30, M('MULTIPLY', s2.outputs[2], .5)))); light = M('LESS_THAN', s2.outputs[2], lit)
        c1 = n.new('ShaderNodeMix'); c1.data_type = 'RGBA'; c1.blend_type = 'MULTIPLY'; c1.inputs['Factor'].default_value = 1; c1.inputs[6].default_value = lin(col); k_ = n.new('ShaderNodeCombineColor'); [l.new(shade, k_.inputs[i]) for i in range(3)]; l.new(k_.outputs[0], c1.inputs[7])
        c2 = n.new('ShaderNodeMix'); c2.data_type = 'RGBA'; l.new(M('MULTIPLY', blind, .5), c2.inputs['Factor']); l.new(c1.outputs[2], c2.inputs[6]); c2.inputs[7].default_value = lin((206, 204, 196))
        p = n.new('ShaderNodeBsdfPrincipled'); l.new(c2.outputs[2], p.inputs['Base Color']); l.new(M('ADD', rough, M('MULTIPLY', blind, .35)), p.inputs['Roughness']); l.new(M('MULTIPLY', M('SUBTRACT', 1., blind), metal), p.inputs['Metallic']); p.inputs['Specular IOR Level'].default_value = .8
        p.inputs['Emission Color'].default_value = lin((255, 226, 170)); l.new(M('MULTIPLY', light, .16), p.inputs['Emission Strength']); return p
    return nodes(name, build)
def sign(x, y, h=.17):                                # a slab in the colour of the company before the house
    bx(x - .018, x + .018, y - .052, y + .052, 0, h, 'cc'); bx(x - .022, x + .022, y - .056, y + .056, 0, .014, 'dark2'); bx(x + .018, x + .0195, y - .030, y + .030, h * .62, h * .80, 'line')

@on_ground
def lot(paved):
    bx(.0, 2., .0, 2., -.012, .0, 'grass')
    for x0, x1, y0, y1, m in paved: bx(x0, x1, y0, y1, -.006, .004 if m != 'asphalt' else .003, m)
def rows_of(a0, a1, n): return [a0 + (a1 - a0) * i / n for i in range(n + 1)]
@on_ground
def plate(x0, x1, y0, y1, z0, z1, m): bx(x0, x1, y0, y1, z0, z1, m)
@on_ground
def bays(x0, x1, y0, y1, n, along):                    # parking: lines, and the ends of the places
    bx(x0, x1, y0, y1, -.006, .003, 'asphalt')
    for q in rows_of(*((y0, y1) if along == 'x' else (x0, x1)), n): (bx(x0 + .01, x1 - .01, q - .004, q + .004, .003, .0045, 'line') if along == 'x' else bx(q - .004, q + .004, y0 + .01, y1 - .01, .003, .0045, 'line'))

def hq1():                                            # a small house with an office in it
    lot([(1.22, 1.98, 1.12, 1.30, 'paving'), (.30, 1.22, .28, 1.30, 'paving')]); bays(1.42, 1.98, 1.36, 1.92, 3, 'x')
    low = around(.42, 1.08, .40, 1.10, .10); up_ = around(.34, 1.16, .32, .92, .10); g = pane('g1', .75, .75, 44)
    slab(low, 0, F, K('lobby')); posts([(low, 0, F)], 'dark2', step=.075); slab(grown(low, .003), .02, F - .001, 'wood') if False else [bx(.418, .60, 1.099, 1.104, 0, F, 'wood'), bx(.416, .421, .50, 1.00, 0, F, 'wood')]
    slab(grown(low, .010), F - .010, F + .012, 'white2'); slab(grown(low, -.012), F + .012, F + .016, 'deck'); railing(.46, 1.05, .93, 1.085, F + .014, .045, 'white2')
    slab(grown(up_, .012), F, F + .030, 'white2'); slab(up_, F + .03, 2 * F + .02, g); posts([(up_, F + .03, 2 * F + .02)], 'alu', step=.052); slab(grown(up_, .020), 2 * F + .014, 2 * F + .052, 'white2'); slab(grown(up_, .004), 2 * F + .052, 2 * F + .056, 'roofing')
    solar(.46, .82, .42, .80, 2 * F + .056, 3); aircon(.92, .50, 2 * F + .056, .8); crown(up_, 2 * F + .052, .014, 'cc', .020)
    bx(1.00, 1.30, .93, 1.13, F - .012, F + .006, 'cc'); [tube(x, 1.11, .007, 0, F - .012, K('alu'), 10) for x in (1.08, 1.27)]      # the roof over the entrance
    plate(1.24, 1.62, .34, .80, -.004, .010, 'deck'); plate(1.33, 1.55, .42, .72, .010, .014, 'water')
    sign(1.84, 1.05); flags(1.72, .98, 'y', 1, .40); car(1.72, 1.455, 'x', CARS[1]); car(1.70, 1.83, 'x', CARS[2])
    hedge(.04, 1.96, .03, .09); hedge(.03, .09, .09, 1.96); hedge(.09, 1.26, 1.90, 1.96); [tree(x, y, h, r, m) for x, y, h, r, m in ((.22, 1.45, .46, .14, 'leaf'), (.62, 1.62, .38, .12, 'leaf2'), (1.05, 1.55, .30, .09, 'leaf'), (1.78, .30, .44, .13, 'leaf2'), (.20, .22, .40, .12, 'leaf'))]
def hq2():                                            # four storeys and a hall at the corner
    lot([(.16, 1.98, .16, 1.62, 'paving')]); bays(.30, 1.98, 1.66, 1.96, 9, 'y')
    main = around(.30, 1.42, .30, 1.12, .16); g = pane('g2', .86, .71, 60); t = house(lambda i: main, 0, 4, g, step=.05, ground_floor=K('lobby'))
    hall = around(1.02, 1.62, .82, 1.44, .16); g2 = pane('g2b', 1.32, 1.13, 32, (70, 112, 134), F * 1.0); t2 = house(lambda i: hall, 0, 2, g2, post='white2', step=.05); [tree(x, y, .16, .06, 'leaf') for x, y in ()]
    slab(grown(hall, -.03), t2, t2 + .012, 'deck'); railing(1.08, 1.56, .90, 1.38, t2 + .01)
    crown(main, t, .050); aircon(.45, .42, t); aircon(.45, .60, t); solar(.74, 1.24, .46, .92, t, 5); bx(1.62, 1.80, 1.02, 1.26, F - .010, F + .010, 'cc'); [tube(1.78, y, .007, 0, F - .01, K('alu'), 10) for y in (1.05, 1.23)]
    sign(1.86, .72); flags(1.84, .28, 'y', 3); [car(x, 1.80, 'y', CARS[i]) for x, i in ((.40, 0), (.77, 1), (.955, 4), (1.51, 2), (1.70, 3))]
    [tree(*q) for q in ((1.66, .26, .42, .12, 'leaf'), (.16, 1.40, .44, .13, 'leaf2'), (.44, 1.38, .36, .11, 'leaf'), (.76, 1.42, .40, .12, 'leaf2'))]; hedge(.14, .92, 1.54, 1.60); hedge(.03, .09, .03, 1.62)
def hq3():                                            # nine storeys, a wing with a garden on its roof
    lot([(.06, 1.98, .06, 1.98, 'paving')]); plate(1.50, 1.94, 1.52, 1.94, -.004, .010, 'stone'); plate(1.55, 1.89, 1.57, 1.89, .010, .014, 'water')
    wing = around(.26, 1.74, .84, 1.52, .16); gw = pane('g3b', 1.0, 1.18, 64, (70, 112, 134)); t2 = house(lambda i: wing, 0, 3, gw, step=.05, ground_floor=K('lobby')); slab(grown(wing, -.03), t2, t2 + .010, 'grass')
    main = around(.26, 1.26, .24, 1.14, .20); g = pane('g3', .76, .69, 60); t = house(lambda i: main, 0, 9, g, step=.05)
    bx(1.36, 1.68, 1.16, 1.44, t2 + .010, t2 + .016, 'deck'); hedge_up(1.32, 1.70, 1.44, 1.48, t2 + .01); hedge_up(.40, 1.20, 1.42, 1.47, t2 + .01); crown(wing, t2 - .004, .030, 'white2')
    crown(main, t, .075); aircon(.42, .40, t, 1.2); aircon(.42, .62, t, 1.2); bx(.72, 1.04, .44, .74, t, t + .12, 'white2'); solar(.40, 1.10, .82, 1.02, t, 6)
    bx(1.74, 1.92, 1.02, 1.32, F - .008, F + .014, 'cc'); [tube(1.90, y, .008, 0, F, K('alu'), 10) for y in (1.05, 1.29)]; sign(1.88, .74, .20); flags(1.86, .22, 'y', 3, .60)
    [tree(*q) for q in ((1.56, .30, .44, .13, 'leaf'), (1.58, .58, .40, .12, 'leaf2'), (.22, 1.76, .44, .13, 'leaf2'), (.56, 1.78, .40, .12, 'leaf'), (.90, 1.76, .44, .13, 'leaf2'), (1.24, 1.78, .38, .11, 'leaf'))]
def hedge_up(x0, x1, y0, y1, q): bx(x0, x1, y0, y1, q, q + .030, 'hedge')
def hq4():                                            # a tower with a place for helicopters
    lot([(.03, 1.98, .03, 1.98, 'paving')]); base = around(.20, 1.78, .20, 1.70, .20); gw = pane('g4b', 1.0, .95, 84, (70, 112, 134)); t2 = house(lambda i: base, 0, 3, gw, step=.05, ground_floor=K('lobby')); slab(grown(base, -.03), t2, t2 + .010, 'grass'); crown(base, t2 - .004, .030, 'white2')
    main = around(.34, 1.36, .32, 1.30, .24); g = pane('g4', .85, .81, 64); t = house(lambda i: main, t2 - F, 18, g, step=.05, last=True); crown(main, t, .10); bx(.50, .78, .46, 1.16, t, t + .10, 'white2'); aircon(.54, .52, t + .10); aircon(.54, .74, t + .10); aircon(.54, .96, t + .10)
    helipad(1.02, .81, t + .20, .34)
    [tree(x, y, .20, .062, m, 260, t2) for x, y, m in ((.36, 1.46, 'leaf'), (.62, 1.48, 'leaf2'), (.90, 1.47, 'leaf'), (1.18, 1.48, 'leaf2'), (1.60, 1.50, 'leaf'), (1.56, 1.32, 'leaf2'))]; bx(1.46, 1.70, .34, 1.20, t2 + .010, t2 + .016, 'deck'); hedge_up(.40, 1.30, 1.56, 1.61, t2 + .01); hedge_up(1.66, 1.70, .34, 1.20, t2 + .016)
    bx(1.78, 1.96, .82, 1.16, F - .008, F + .014, 'cc'); [tube(1.94, y, .008, 0, F, K('alu'), 10) for y in (.86, 1.12)]; sign(1.90, .60, .20); flags(1.88, .16, 'y', 3, .62); [tree(*q) for q in ((.30, 1.86, .36, .10, 'leaf'), (.66, 1.86, .36, .10, 'leaf2'), (1.02, 1.86, .36, .10, 'leaf'), (1.38, 1.86, .36, .10, 'leaf2'), (1.86, 1.50, .36, .10, 'leaf'), (1.84, 1.82, .30, .09, 'leaf2'))]
def hq5():                                            # the skyscraper: every storey is turned a little against the one below it
    lot([(.03, 1.98, .03, 1.98, 'paving')]); base = around(.16, 1.82, .16, 1.82, .26); gw = pane('g5b', 1., 1., 92, (70, 112, 134)); t2 = house(lambda i: base, 0, 3, gw, step=.05, ground_floor=K('lobby')); slab(grown(base, -.03), t2, t2 + .010, 'grass'); crown(base, t2 - .004, .030, 'white2')
    [tree(x, y, .20, .062, m, 260, t2) for x, y, m in ((.36, 1.62, 'leaf'), (.66, 1.64, 'leaf2'), (.98, 1.65, 'leaf'), (1.30, 1.64, 'leaf2'), (1.62, 1.58, 'leaf'), (1.64, 1.26, 'leaf2'), (1.65, .92, 'leaf'), (1.64, .58, 'leaf2'))]
    n = 29; first = around(.44, 1.52, .44, 1.52, .26); shape = lambda i: turned(first, -90 * i / n, 1 - .20 * (i / n) ** 1.3, (.98, .98)); g = pane('g5', .98, .98, 68)
    t = house(shape, t2 - F, n, g, step=.05); last = shape(n - 1); crown(last, t, .16); slab(grown(last, -.05), t, t + .05, 'white2'); helipad(.98, .98, t + .22, .33)
    tube(.70, .70, .020, t, t + .34, K('white2'), 16, .012); tube(.70, .70, .010, t + .34, t + .62, K('alu'), 12, .003); tube(.70, .70, .013, t + .615, t + .640, K('lamp'), 10)
    hedge_up(.40, 1.60, 1.70, 1.74, t2 + .01); hedge_up(1.70, 1.74, .40, 1.60, t2 + .01); bx(1.80, 1.97, .84, 1.20, F - .008, F + .014, 'cc'); [tube(1.95, y, .008, 0, F, K('alu'), 10) for y in (.88, 1.16)]; sign(1.92, .62, .20); flags(1.90, .16, 'y', 3, .62)
    [tree(*q) for q in ((.34, 1.91, .30, .08, 'leaf'), (.70, 1.91, .30, .08, 'leaf2'), (1.06, 1.91, .30, .08, 'leaf'), (1.42, 1.91, .30, .08, 'leaf2'), (1.90, 1.50, .32, .09, 'leaf'), (1.88, 1.86, .28, .08, 'leaf2'))]
MODELS = {'hq1': hq1, 'hq2': hq2, 'hq3': hq3, 'hq4': hq4, 'hq5': hq5}

# ---- the scene
def light(s):                                        # the sun stands to the lower left, as over the airports, under a sky with clouds that the glass reflects
    from mathutils import Vector
    sun = bpy.data.objects.new('sun', bpy.data.lights.new('sun', 'SUN')); s.collection.objects.link(sun); sun.data.energy = 3.1; sun.data.angle = math.radians(1.6); sun.data.color = (1, .965, .90); sun.rotation_euler = Vector((.74, .10, .66)).to_track_quat('Z', 'Y').to_euler()
    w = bpy.data.worlds.new('w'); s.world = w; w.use_nodes = True; n, l = w.node_tree.nodes, w.node_tree.links; bg = n['Background']; tc = n.new('ShaderNodeTexCoord'); sp = n.new('ShaderNodeSeparateXYZ'); l.new(tc.outputs['Generated'], sp.inputs[0]); q = n.new('ShaderNodeValToRGB'); l.new(sp.outputs['Z'], q.inputs[0]); e = q.color_ramp.elements
    e[0].position = 0; e[0].color = (.40, .42, .42, 1); e[1].position = .8; e[1].color = (.30, .46, .74, 1); k = e.new(.06); k.color = (.62, .68, .74, 1); k = e.new(.28); k.color = (.78, .84, .92, 1)
    ns = n.new('ShaderNodeTexNoise'); ns.inputs['Scale'].default_value = 2.2; ns.inputs['Detail'].default_value = 5; l.new(tc.outputs['Generated'], ns.inputs['Vector']); mx = n.new('ShaderNodeMix'); mx.data_type = 'RGBA'; mx.blend_type = 'MULTIPLY'; mx.inputs['Factor'].default_value = .75; l.new(q.outputs[0], mx.inputs[6]); cr = n.new('ShaderNodeValToRGB'); cr.color_ramp.elements[0].position = .38; cr.color_ramp.elements[1].position = .62; cr.color_ramp.elements[0].color = (.42, .50, .60, 1); l.new(ns.outputs['Fac'], cr.inputs[0]); l.new(cr.outputs[0], mx.inputs[7]); l.new(mx.outputs[2], bg.inputs[0]); bg.inputs[1].default_value = .95
def scene(model):
    b.on('body'); bpy.ops.wm.read_factory_settings(use_empty=True); b.MATS.clear(); s = bpy.context.scene; r = s.render; c = s.cycles; r.engine = 'CYCLES'; c.device = 'CPU'; c.use_denoising = False; c.samples = int(os.environ.get('SAMPLES', 256)); c.max_bounces = 6; c.seed = 3; c.sample_clamp_indirect = 4
    r.threads_mode = 'FIXED'; r.threads = int(os.environ.get('THREADS', 8)); r.resolution_x, r.resolution_y = W * SIZE, H * SIZE; r.film_transparent = True; s.view_settings.view_transform = 'Standard'; r.image_settings.file_format = 'PNG'; r.image_settings.color_mode = 'RGBA'; r.image_settings.compression = 15; c.pixel_filter_type = 'BLACKMAN_HARRIS'; c.filter_width = 1.3
    b.ROOT = bpy.data.objects.new('root', None); s.collection.objects.link(b.ROOT); MODELS[model]()
    cam = bpy.data.objects.new('cam', bpy.data.cameras.new('cam')); s.collection.objects.link(cam); s.camera = cam; cam.data.type = 'ORTHO'; cam.data.ortho_scale = max(W, H) / b.PX; cam.rotation_euler = (math.radians(60), 0, math.radians(135)); f = (-math.cos(math.radians(30)) / math.sqrt(2),) * 2 + (-.5,)
    cam.location = (1 - 30 * f[0], 1 - 30 * f[1], (H / 2 - MIDDLE) / b.HZ - 30 * f[2]); cam.data.clip_end = 200
    light(s); return s
def shoot(s, path):
    """The ground with all shadows on it, what stands on it, and where the company's colour goes. What the camera does not see in one of them still gives shade and light."""
    for show in ('ground', 'body'):
        for o in s.objects:
            if o.type == 'MESH': o.visible_camera = o.get('layer') == show
        s.render.filepath = path + '@%s.png' % show; bpy.ops.render.render(write_still=True)
    s.cycles.samples = 24
    for m in b.MATS.values(): t = m.node_tree; t.links.new(t.nodes[m['flat']].outputs[0], [q for q in t.nodes if q.type == 'OUTPUT_MATERIAL'][0].inputs[0])
    s.render.filepath = path + '@cc.png'; bpy.ops.render.render(write_still=True)
if __name__ == '__main__':
    a = sys.argv[sys.argv.index('--') + 1:]; os.makedirs(a[0], exist_ok=True)
    for name in MODELS:
        if len(a) > 1 and not any(w in name for w in a[1:]): continue
        shoot(scene(name), os.path.join(a[0], name)); print('DONE', name, flush=True)

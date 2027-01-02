"""Builds and renders the buildings of an airport in Blender, seen as the game sees them.

    blender -b -P buildings.py -- <folder> [part of a name]...

One tile is one unit; x runs to the south-west, y to the south-east, as in the game. A model faces south-east and is turned for
the other directions, so the light stays where it is. Writes <name>@raw.png (512 x 768, colour), <name>@cc.png (where the
company's colour goes); pack.py cuts and places them.
"""
import bpy, math, os, sys, random
W, H, RAISE = 512, 768, 200                         # picture size, and how far the ground's middle lies below the picture's middle
PX = 128 * math.sqrt(2); HZ = PX * math.cos(math.radians(30))   # pixels for one unit across, and for one unit of height
def z(px): return px * 4 / HZ                       # height given in the game's height units
SUN = (-.34, .74, .62)                              # it stands to the right, as on the houses of the towns, so the right side of a building is the bright one and its shadow falls to the left
SNOW = False; MATS = {}; ROOT = None; LAYER = 'body'
def on(layer):                                       # what is built from here on belongs to this part of the building
    global LAYER; LAYER = layer

# ---- materials
def mat(name, col, rough=.6, metal=0., ribs=None, planks=None, dirt=.25, dirt_size=6., spec=.4, grime=0., cc=False, glow=0.):
    """ribs = (axis, period, depth): folded metal; planks = (axis, period): boards with their own shades."""
    key = (name, SNOW)
    if key in MATS: return MATS[key]
    m = bpy.data.materials.new(name); m.use_nodes = True; n, l = m.node_tree.nodes, m.node_tree.links; n.clear()
    out = n.new('ShaderNodeOutputMaterial'); b = n.new('ShaderNodeBsdfPrincipled'); tc = n.new('ShaderNodeTexCoord')
    b.inputs['Roughness'].default_value = rough; b.inputs['Metallic'].default_value = metal; b.inputs['Specular IOR Level'].default_value = spec
    def val(op, a, c=None, clamp=False):
        q = n.new('ShaderNodeMath'); q.operation = op; q.use_clamp = clamp
        for i, w in enumerate((a, c)):
            if w is None: continue
            if isinstance(w, (int, float)): q.inputs[i].default_value = w
            else: l.new(w, q.inputs[i])
        return q.outputs[0]
    def noise(scale, detail=4, stretch=None):
        q = n.new('ShaderNodeTexNoise'); q.inputs['Scale'].default_value = scale; q.inputs['Detail'].default_value = detail
        if stretch:
            mp = n.new('ShaderNodeMapping'); mp.inputs['Scale'].default_value = stretch; l.new(tc.outputs['Object'], mp.inputs[0]); l.new(mp.outputs[0], q.inputs['Vector'])
        else: l.new(tc.outputs['Object'], q.inputs['Vector'])
        return q.outputs['Fac']
    shade = val('ADD', 1 - dirt / 2 * 1.0, val('MULTIPLY', val('SUBTRACT', noise(dirt_size), .5), dirt * 2.2))
    fine = val('ADD', .94, val('MULTIPLY', noise(90, 2), .12)); shade = val('MULTIPLY', shade, fine); height = None
    if ribs:
        ax, per, depth = ribs; wv = n.new('ShaderNodeTexWave'); wv.wave_type = 'BANDS'; wv.bands_direction = ax; wv.inputs['Scale'].default_value = .314159 / per; l.new(tc.outputs['Object'], wv.inputs['Vector'])
        height = val('MULTIPLY', wv.outputs['Fac'], depth); shade = val('MULTIPLY', shade, val('ADD', .80, val('MULTIPLY', wv.outputs['Fac'], .26)))
    if planks:
        ax, per = planks; sp = n.new('ShaderNodeSeparateXYZ'); l.new(tc.outputs['Object'], sp.inputs[0]); c = val('DIVIDE', sp.outputs[ax], per)
        wn = n.new('ShaderNodeTexWhiteNoise'); wn.noise_dimensions = '1D'; l.new(val('FLOOR', c), wn.inputs['W']); fr = val('FRACT', c); gap = val('MULTIPLY', val('MULTIPLY', fr, val('SUBTRACT', 1., fr)), 4.)
        st = {'X': (40, 40, 5), 'Y': (40, 40, 5), 'Z': (5, 5, 40)}[ax]; grain = val('ADD', .80, val('MULTIPLY', noise(1., 5, st), .42))
        shade = val('MULTIPLY', val('MULTIPLY', shade, grain), val('MULTIPLY', val('ADD', .70, val('MULTIPLY', wn.outputs['Value'], .52)), val('ADD', .55, val('MULTIPLY', val('POWER', gap, .25), .45)))); height = val('MULTIPLY', val('POWER', gap, .2), .004)
    if grime:                                       # rain streaks that start at the top
        shade = val('MULTIPLY', shade, val('SUBTRACT', 1., val('MULTIPLY', val('SUBTRACT', noise(1., 4, (22, 22, 1.4)), .42, True), grime * 2)))
    rgb = n.new('ShaderNodeRGB'); rgb.outputs[0].default_value = (*[(c / 255) ** 2.2 for c in col], 1); hs = n.new('ShaderNodeMix'); hs.data_type = 'RGBA'; hs.blend_type = 'MULTIPLY'; hs.inputs['Factor'].default_value = 1
    cmb = n.new('ShaderNodeCombineColor'); [l.new(shade, cmb.inputs[i]) for i in range(3)]; l.new(rgb.outputs[0], hs.inputs[6]); l.new(cmb.outputs[0], hs.inputs[7]); base = hs.outputs[2]
    if height is not None: bp = n.new('ShaderNodeBump'); bp.inputs['Strength'].default_value = 1; bp.inputs['Distance'].default_value = 1; l.new(height, bp.inputs['Height']); l.new(bp.outputs[0], b.inputs['Normal'])
    if glow: b.inputs['Emission Color'].default_value = (*[(c / 255) ** 2.2 for c in col], 1); b.inputs['Emission Strength'].default_value = glow
    l.new(base, b.inputs['Base Color']); shader = b.outputs[0]
    if SNOW and name not in ('glass', 'glass2'):
        s = n.new('ShaderNodeBsdfPrincipled'); s.inputs['Base Color'].default_value = (.56, .60, .66, 1); s.inputs['Roughness'].default_value = .7; g = n.new('ShaderNodeNewGeometry'); sp = n.new('ShaderNodeSeparateXYZ'); l.new(g.outputs['True Normal'], sp.inputs[0])
        f = val('MULTIPLY', val('SUBTRACT', sp.outputs['Z'], .42), 5., True); f = val('MULTIPLY', f, val('ADD', .80, val('MULTIPLY', noise(9, 5), .42)), True); mx = n.new('ShaderNodeMixShader'); l.new(f, mx.inputs[0]); l.new(shader, mx.inputs[1]); l.new(s.outputs[0], mx.inputs[2]); shader = mx.outputs[0]
    l.new(shader, out.inputs[0]); e = n.new('ShaderNodeEmission'); e.inputs[0].default_value = (1, 1, 1, 1) if cc else (0, 0, 0, 1); m['real'] = shader.node.name; m['flat'] = e.name; MATS[key] = m; return m
def M(k):
    T = {
     'wallx': lambda: mat('wallx', (226, 226, 222), .55, 0, ('X', .026, .006), dirt=.16, grime=.10), 'wally': lambda: mat('wally', (226, 226, 222), .55, 0, ('Y', .026, .006), dirt=.16, grime=.10),
     'roof': lambda: mat('roof', (92, 93, 95), .55, .15, ('Y', .034, .006), dirt=.30, dirt_size=5), 'roofx': lambda: mat('roofx', (92, 93, 95), .55, .15, ('X', .034, .006), dirt=.30, dirt_size=5),
     'flatroof': lambda: mat('flatroof', (196, 193, 186), .9, dirt=.40, dirt_size=4), 'felt': lambda: mat('felt', (112, 112, 112), .95, dirt=.4, dirt_size=5),
     'concrete': lambda: mat('concrete', (190, 187, 180), .85, dirt=.25, grime=.22), 'white': lambda: mat('white', (236, 236, 232), .5, dirt=.12, grime=.08), 'steel': lambda: mat('steel', (150, 154, 158), .4, .6, dirt=.2),
     'dark': lambda: mat('dark', (52, 54, 57), .6, dirt=.2), 'glass': lambda: mat('glass', (44, 82, 104), .10, .35, dirt=.25, dirt_size=3, spec=.8), 'glass2': lambda: mat('glass2', (26, 44, 54), .10, .35, dirt=.2, dirt_size=3, spec=.8),
     'sky': lambda: mat('sky', (178, 200, 210), .25, .1, dirt=.18), 'cc': lambda: mat('cc', (128, 128, 128), .5, dirt=.10, cc=True), 'inside': lambda: mat('inside', (150, 150, 146), .8, dirt=.3), 'yellow': lambda: mat('yellow', (232, 190, 40), .6), 'red': lambda: mat('red', (196, 44, 34), .5, dirt=.15),
     'lamp': lambda: mat('lamp', (255, 60, 40), .5, glow=2.0), 'warm': lambda: mat('warm', (255, 214, 150), .5, glow=.7), 'green': lambda: mat('green', (70, 104, 52), .9, dirt=.6, dirt_size=30),
     'timberx': lambda: mat('timberx', (112, 74, 48), .85, planks=('X', .030), dirt=.3), 'timbery': lambda: mat('timbery', (112, 74, 48), .85, planks=('Y', .030), dirt=.3), 'boards': lambda: mat('boards', (128, 88, 56), .85, planks=('Z', .030), dirt=.3),
     'tin': lambda: mat('tin', (168, 156, 140), .55, .25, ('Y', .030, .006), dirt=.55, dirt_size=4, grime=.25), 'tinx': lambda: mat('tinx', (168, 156, 140), .55, .25, ('X', .030, .006), dirt=.55, dirt_size=4, grime=.25), 'orange': lambda: mat('orange', (206, 122, 44), .7, planks=('X', .022), dirt=.2), 'orangey': lambda: mat('orangey', (206, 122, 44), .7, planks=('Y', .022), dirt=.2),
     'beam': lambda: mat('beam', (74, 48, 32), .9, dirt=.3), 'frame': lambda: mat('frame', (214, 206, 188), .7, dirt=.15), 'tank': lambda: mat('tank', (186, 190, 192), .35, .5, dirt=.35, grime=.3), 'pad': lambda: mat('pad', (120, 118, 114), .85, dirt=.25)}
    return T[k]()

# ---- shapes
def obj(verts, faces, m, layer='body', smooth=False):
    me = bpy.data.meshes.new('m'); me.from_pydata(verts, [], faces); me.update(); o = bpy.data.objects.new('o', me); bpy.context.scene.collection.objects.link(o); o.data.materials.append(M(m) if isinstance(m, str) else m); o.parent = ROOT; o['layer'] = LAYER if layer == 'body' else layer
    if smooth: [setattr(p, 'use_smooth', True) for p in me.polygons]
    return o
def box(x0, x1, y0, y1, z0, z1, m, layer='body'):
    v = [(x, y, q) for q in (z0, z1) for x, y in ((x0, y0), (x1, y0), (x1, y1), (x0, y1))]; return obj(v, [(3, 2, 1, 0), (4, 5, 6, 7), (0, 1, 5, 4), (1, 2, 6, 5), (2, 3, 7, 6), (3, 0, 4, 7)], m, layer)
def prism(pts, axis, a0, a1, m, layer='body', smooth=False):   # an outline given in (across, height), stretched along an axis
    k = len(pts); v = [((p, a, q) if axis == 'y' else (a, p, q) if axis == 'x' else (p, q, a)) for a in (a0, a1) for p, q in pts]; return obj(v, [tuple(range(k)), tuple(range(2 * k - 1, k - 1, -1))] + [(i, (i + 1) % k, k + (i + 1) % k, k + i) for i in range(k)], m, layer, smooth)
def tube(cx, cy, r0, z0, z1, m, seg=32, r1=None, layer='body', turn=0, smooth=True):
    r1 = r0 if r1 is None else r1; v = []; 
    for r, q in ((r0, z0), (r1, z1)): v += [(cx + r * math.cos(2 * math.pi * (i + turn) / seg), cy + r * math.sin(2 * math.pi * (i + turn) / seg), q) for i in range(seg)]
    o = obj(v, [(i, (i + 1) % seg, seg + (i + 1) % seg, seg + i) for i in range(seg)] + [tuple(range(seg - 1, -1, -1)), tuple(range(seg, 2 * seg))], m, layer)
    if smooth and seg > 12: [setattr(p, 'use_smooth', len(p.vertices) == 4) for p in o.data.polygons]
    return o
def bar(p, q, w, m, layer='body'):                  # a square bar from one point to another
    from mathutils import Vector
    p, q = Vector(p), Vector(q); d = (q - p).normalized(); a = d.cross(Vector((0, 0, 1)) if abs(d.z) < .9 else Vector((1, 0, 0))).normalized() * w / 2; b = d.cross(a).normalized() * w / 2
    v = [tuple(e + s * a + t * b) for e in (p, q) for s, t in ((-1, -1), (1, -1), (1, 1), (-1, 1))]; return obj(v, [(3, 2, 1, 0), (4, 5, 6, 7), (0, 1, 5, 4), (1, 2, 6, 5), (2, 3, 7, 6), (3, 0, 4, 7)], m, layer)
def ball(cx, cy, cz, r, m, layer='body', squash=1):
    v, f, N, K = [], [], 24, 12
    for i in range(K + 1): t = math.pi * i / K; v += [(cx + r * math.sin(t) * math.cos(2 * math.pi * j / N), cy + r * math.sin(t) * math.sin(2 * math.pi * j / N), cz + r * squash * math.cos(t)) for j in range(N)]
    for i in range(K): f += [(i * N + j, (i + 1) * N + j, (i + 1) * N + (j + 1) % N, i * N + (j + 1) % N) for j in range(N)]
    return obj(v, f, m, layer, True)
def side(face, a, off, q):                          # a point on one side of a building: a along it, off outward, q height
    x0, x1, y0, y1 = face[1:]; return {'sw': (x1 + off, a, q), 'ne': (x0 - off, a, q), 'se': (a, y1 + off, q), 'nw': (a, y0 - off, q)}[face[0]]
def panel(face, a0, a1, z0, z1, m, out=.004, thick=.012):   # a flat piece on a side: a window, a door, a band
    (xa, ya, _), (xb, yb, _) = side(face, a0, out, 0), side(face, a1, out - thick, 0); return box(min(xa, xb), max(xa, xb), min(ya, yb), max(ya, yb), z0, z1, m)
def window(face, a0, a1, z0, z1, bars=1, m='glass2', fr='frame', w=.006):
    panel(face, a0 - w, a1 + w, z0 - w, z1 + w, fr, .004); panel(face, a0, a1, z0, z1, m, .0055)
    for i in range(1, bars + 1): c = a0 + (a1 - a0) * i / (bars + 1); panel(face, c - w / 3, c + w / 3, z0, z1, fr, .007)
def glazing(face, a0, a1, z0, z1, n, rows=1, m='glass', post='white', w=.007):   # a glass front with posts
    panel(face, a0, a1, z0, z1, m, .002)
    for i in range(n + 1): c = a0 + (a1 - a0) * i / n; panel(face, max(a0, c - w / 2), min(a1, c + w / 2), z0, z1, post, .010)
    for i in range(1, rows): c = z0 + (z1 - z0) * i / rows; panel(face, a0, a1, c - w / 2, c + w / 2, post, .008)
def rail(pts, z0, h, m='steel', w=.005):
    for (xa, ya), (xb, yb) in zip(pts, pts[1:]):
        for k in (.5, 1): bar((xa, ya, z0 + h * k), (xb, yb, z0 + h * k), w, m)
        n = max(1, round(math.hypot(xb - xa, yb - ya) / .05)); [bar((xa + (xb - xa) * i / n, ya + (yb - ya) * i / n, z0), (xa + (xb - xa) * i / n, ya + (yb - ya) * i / n, z0 + h), w, m) for i in range(n + 1)]
def box4(a, b, c, d): return [(k, a, b, c, d) for k in ('sw', 'ne', 'se', 'nw')]

# ---- hangars, open to the south-east (y = 1). Parts: the gate side (body), the far gable (far), the walls at x = 1 and x = 0
def hangar():
    x0, x1, y0, y1, e, r = .035, .965, .04, .94, .47, .63; c = .5; s = (r - e) / (c - x0); w = .02; o0, o1, oh = .13, .87, .385
    roof = lambda x: e + (min(x, 1 - x) - x0) * s
    on('far'); prism([(x0, 0), (x1, 0), (x1, e), (c, r), (x0, e)], 'y', y0, y0 + w, 'wallx')                              # the far gable
    back = ('nw', x0, x1, y0, y1); panel(back, x0 + .004, x1 - .004, e - .052, e - .004, 'cc', .006); [window(back, .20 + i * .23, .34 + i * .23, .27, .345, 2) for i in range(3)]; panel(back, .44, .56, 0, .20, 'frame', .006); panel(back, .45, .55, 0, .19, 'cc', .008); panel(back, x0, x1, 0, .022, 'concrete', .006)
    for i in range(5): q = x0 + .10 + i * .18; box(q, q + .012, y0 + w, y0 + w + .012, 0, e, 'steel')
    for part, face, xw, xf, g0, g1 in (('x1', 'sw', x1 - w, x1 - w - .012, x1, x1 + .02), ('x0', 'ne', x0, x0 + w, x0 - .02, x0)):   # the two long walls
        on(part); f = (face, x0, x1, y0, y1); box(xw, xw + w, y0, y1, 0, e, 'wally'); panel(f, y0, y1, e - .040, e - .012, 'cc', .005); box(g0, g1, y0 - .01, y1 + .015, e - .012, e + .003, 'dark')
        for i in range(5): window(f, .13 + i * .165, .23 + i * .165, .30, .355, 1)
        panel(f, .16, .235, 0, .17, 'frame', .006); panel(f, .168, .227, 0, .162, 'dark', .008); panel(f, y0, y1, 0, .022, 'concrete', .006)
        for a in (.06, .90): bar(side(f, a, .010, 0), side(f, a, .010, e - .01), .010, 'dark')
        for i in range(6): q = y0 + .06 + i * .15; box(xf, xf + .012, q, q + .012, 0, e, 'steel')                        # frames inside
        k = (lambda a, d: (x0 + w + a, x0 + w + d)) if part == 'x0' else (lambda a, d: (x1 - w - d, x1 - w - a)); box(*k(0, .06), y0 + .10, y0 + .34, 0, .10, 'red'); box(*k(0, .045), y0 + .40, y0 + .62, 0, .13, 'steel')   # a bench and shelves
    on('body'); g = [(o1, 0), (x1, 0), (x1, e), (c, r), (x0, e), (x0, 0), (o0, 0), (o0, oh), (o1, oh)]; prism(g, 'y', y1 - w, y1, 'wallx')   # the gable with the gate
    for a, b in ((x0 - .022, c), (c, x1 + .022)):                                                                         # the roof, a thin fold of metal
        za, zb = e + (min(a, 1 - a) - x0) * s, e + (min(b, 1 - b) - x0) * s; prism([(a, za), (b, zb), (b, zb + .018), (a, za + .018)], 'y', y0 - .015, y1 + .022, 'roof')
    box(c - .012, c + .012, y0 - .015, y1 + .022, r + .008, r + .026, 'dark')
    for k in range(4):                                                                                                   # skylights
        ya = y0 + .10 + k * .20
        for sg in (-1, 1):
            a, b = c + sg * .14, c + sg * .33; pa, pb = roof(a) + .0195, roof(b) + .0195; obj([(a, ya, pa), (b, ya, pb), (b, ya + .07, pb), (a, ya + .07, pa), (a, ya, pa + .004), (b, ya, pb + .004), (b, ya + .07, pb + .004), (a, ya + .07, pa + .004)], [(0, 1, 2, 3), (4, 7, 6, 5), (0, 4, 5, 1), (1, 5, 6, 2), (2, 6, 7, 3), (3, 7, 4, 0)], 'sky')
    for ya in (.22, .50, .78): tube(c, ya, .024, r + .02, r + .06, 'steel', 20); tube(c, ya, .034, r + .058, r + .070, 'dark', 20, .020)
    panel(('se', x0, x1, y0, y1), x0 + .004, x1 - .004, e - .052, e - .004, 'cc', .006)                                   # the company's band
    for a, b in ((x0 + .012, o0 + .018), (o1 - .018, x1 - .012)): box(a, b, y1, y1 + .012, .004, oh + .012, 'steel'); box(a + .012, b - .012, y1 + .003, y1 + .022, .004, oh - .004, 'wallx')   # open gate leaves
    box(x0 + .012, x1 - .012, y1, y1 + .026, oh + .004, oh + .022, 'dark')
def old_hangar():
    x0, x1, y0, y1, e = .04, .96, .05, .93, .20; c = .5; w = .018; o0, o1, oh = .17, .83, .36; N = 22
    arc = [(c + (x1 - c + .012) * math.cos(math.pi * i / N), e + .40 * math.sin(math.pi * i / N)) for i in range(N + 1)]; inner = [(c + (p - c) * .965, e + (q - e) * .955) for p, q in arc]
    on('far'); prism([(x0, 0), (x1, 0)] + inner, 'y', y0, y0 + w, 'timberx'); back = ('nw', x0, x1, y0, y1); [window(back, a, a + .11, .22, .31, 2) for a in (.25, .445, .64)]; panel(back, .43, .57, 0, .17, 'orange', .008); panel(back, .42, .58, 0, .18, 'beam', .005)
    for i in range(5): q = x0 + .12 + i * .17; box(q, q + .014, y0 + w, y0 + w + .014, 0, e + .2, 'beam')
    for part, face, xw, xf in (('x1', 'sw', x1 - w, x1 - w - .014), ('x0', 'ne', x0, x0 + w)):
        on(part); f = (face, x0, x1, y0, y1); box(xw, xw + w, y0, y1, 0, e, 'timbery'); [window(f, .14 + i * .20, .24 + i * .20, .075, .15, 2) for i in range(4)]; panel(f, y0, y1, 0, .016, 'beam', .006)
        for i in range(5): q = y0 + .08 + i * .18; box(xf, xf + .014, q, q + .014, 0, e, 'beam')
    on('body')
    for i in range(N): prism([arc[i], arc[i + 1], inner[i + 1], inner[i]], 'y', y0 - .02, y1 + .02, 'tin')
    for q in (y0 - .02, (y0 + y1) / 2 - .006, y1 + .008): [prism([(c + (p[0] - c) * 1.012, e + (p[1] - e) * 1.02) for p in (arc[i], arc[i + 1])] + [arc[i + 1], arc[i]], 'y', q, q + .012, 'beam') for i in range(N)]
    prism([(o1, 0), (x1, 0)] + inner + [(x0, 0), (o0, 0), (o0, oh), (o1, oh)], 'y', y1 - w, y1, 'timberx')
    for a, b in ((o0 - .10, o0 + .012), (o1 - .012, o1 + .10)): box(a, b, y1 + .002, y1 + .016, .004, oh + .006, 'orange'); bar((a + .008, y1 + .018, .02), (b - .008, y1 + .018, oh - .01), .010, 'beam')
    box(o0 - .10, o1 + .10, y1, y1 + .022, oh + .004, oh + .020, 'beam'); panel(('se', x0, x1, y0, y1), .36, .64, oh + .045, oh + .125, 'cc', .010); panel(('se', x0, x1, y0, y1), .35, .65, oh + .035, oh + .135, 'frame', .006); tube(.72, .34, .018, .5, .70, 'dark', 16)

# ---- the terminal family: glass, white frames, light flat roofs; side by side they join
def parapet(x0, x1, y0, y1, q, m='white', h=.022, w=.014):
    e = .0015; x0, x1, y0, y1 = x0 - e, x1 + e, y0 - e, y1 + e; box(x0, x1, y0, y0 + w, q, q + h, m); box(x0, x1, y1 - w, y1, q, q + h, m); box(x0, x0 + w, y0 + w, y1 - w, q, q + h, m); box(x1 - w, x1, y0 + w, y1 - w, q, q + h, m)
def hall(x0, x1, y0, y1, h, floors=2, plinth=.03):
    box(x0, x1, y0, y1, 0, h, 'white'); f = [k for k in box4(x0, x1, y0, y1)]; fh = (h - plinth - .03) / floors
    for k in f:
        a0, a1 = (y0, y1) if k[0] in ('sw', 'ne') else (x0, x1)
        for i in range(floors): glazing(k, a0 + .012, a1 - .012, plinth + i * fh + .012, plinth + (i + 1) * fh - .014, max(3, round((a1 - a0) / .085)))
    box(x0 - .012, x1 + .012, y0 - .012, y1 + .012, h - .006, h + .022, 'white'); box(x0, x1, y0, y1, h + .018, h + .026, 'flatroof'); parapet(x0 - .012, x1 + .012, y0 - .012, y1 + .012, h + .02)
def unit(x, y, q, s=1.): box(x, x + .13 * s, y, y + .10 * s, q, q + .055 * s, 'steel'); tube(x + .038 * s, y + .05 * s, .028 * s, q + .054 * s, q + .066 * s, 'dark', 20); tube(x + .094 * s, y + .05 * s, .028 * s, q + .054 * s, q + .066 * s, 'dark', 20)
def canopy(x0, x1, y1, q, d=.085, m='cc'): box(x0, x1, y1, y1 + d, q, q + .016, m); [bar((a, y1 + d - .012, 0), (a, y1 + d - .012, q), .009, 'steel') for a in (x0 + .012, (x0 + x1) / 2, x1 - .012)]
def building1():
    h = .43; hall(.005, .995, .08, .88, h); q = h + .026; unit(.14, .20, q, 1.2); unit(.40, .22, q); box(.62, .86, .22, .48, q, q + .07, 'white'); box(.60, .88, .20, .50, q + .07, q + .082, 'felt')
    for i in range(4): box(.12 + i * .17, .23 + i * .17, .60, .72, q, q + .020, 'sky')
    canopy(.18, .82, .885, .19); panel(('se', .005, .995, .08, .88), .03, .97, h - .030, h + .002, 'cc', .010); panel(('nw', .005, .995, .08, .88), .03, .97, h - .030, h + .002, 'cc', .010)
def building2():
    h = .36; hall(.005, .995, .08, .90, h); q = h + .026; x0, x1, y0, y1, t = .30, .78, .24, .70, .92; box(x0, x1, y0, y1, q, t, 'white')
    for k in box4(x0, x1, y0, y1):
        a0, a1 = (y0, y1) if k[0] in ('sw', 'ne') else (x0, x1)
        for i in range(5): glazing(k, a0 + .014, a1 - .014, q + .018 + i * .102, q + .098 + i * .102, 6)
        panel(k, a0, a1, t - .035, t - .004, 'cc', .012)
    box(x0 - .012, x1 + .012, y0 - .012, y1 + .012, t - .004, t + .016, 'white'); box(x0, x1, y0, y1, t + .012, t + .020, 'flatroof'); parapet(x0 - .012, x1 + .012, y0 - .012, y1 + .012, t + .014); unit(x0 + .08, y0 + .08, t + .02); box(x0 + .27, x0 + .41, y0 + .20, y0 + .38, t + .02, t + .09, 'white')
    [bar((x0 + a, y1 - .08, t + .02), (x0 + a, y1 - .08, t + g), .006, 'dark') for a, g in ((.08, .20), (.13, .26), (.18, .17))]; unit(.07, .18, q); unit(.08, .62, q); canopy(.24, .76, .905, .17)
def building3():
    x0, x1, y0, y1, t = .16, .84, .16, .84, .84; box(x0, x1, y0, y1, 0, t, 'concrete'); fh = .135
    for k in box4(x0, x1, y0, y1):
        a0, a1 = (y0, y1) if k[0] in ('sw', 'ne') else (x0, x1)
        for i in range(6):
            if i == 0: glazing(k, a0 + .03, a1 - .03, .012, .115, 6); continue
            glazing(k, a0 + .012, a1 - .012, i * fh + .022, i * fh + .104, 8, m='glass2', post='steel', w=.005); panel(k, a0 - .004, a1 + .004, i * fh - .012, i * fh + .016, 'white', .014)
        panel(k, a0 - .008, a1 + .008, t - .03, t + .02, 'cc', .012)
    box(x0, x1, y0, y1, t, t + .008, 'felt'); parapet(x0 - .008, x1 + .008, y0 - .008, y1 + .008, t); unit(.26, .26, t + .008, 1.2); box(.52, .70, .50, .72, t, t + .085, 'concrete'); tube(.30, .66, .045, t, t + .10, 'tank', 24); canopy(.36, .64, .84, .125, .07)
def building_flat():
    h = .205; x0, x1, y0, y1 = .005, .995, .12, .86; box(x0, x1, y0, y1, 0, h, 'wallx'); box(x0 - .008, x1 + .008, y0 - .012, y1 + .012, h - .004, h + .016, 'white'); box(x0, x1, y0, y1, h + .012, h + .020, 'felt'); parapet(x0 - .008, x1 + .008, y0 - .012, y1 + .012, h + .012, h=.016)
    f = ('se', x0, x1, y0, y1)
    for i in range(4): a = .06 + i * .175; panel(f, a, a + .145, 0, .152, 'dark', .003); [panel(f, a + .008, a + .137, .010 + j * .028, .032 + j * .028, 'steel', .006) for j in range(5)]
    panel(f, .775, .845, 0, .14, 'cc', .006); window(f, .87, .96, .07, .14, 1); panel(f, x0, x1, .170, .196, 'cc', .008); b = ('nw', x0, x1, y0, y1); [window(b, .08 + i * .18, .20 + i * .18, .075, .145, 2) for i in range(5)]; panel(b, x0, x1, .170, .196, 'cc', .008)
    for k in ('sw', 'ne'): [window((k, x0, x1, y0, y1), a, a + .14, .075, .145, 2) for a in (.24, .56)]
    q = h + .02
    for i in range(3):                              # solar panels
        for j in range(4): xa, ya = .08 + j * .155, .19 + i * .20; obj([(xa, ya, q + .012), (xa + .14, ya, q + .012), (xa + .14, ya + .12, q + .055), (xa, ya + .12, q + .055)], [(0, 1, 2, 3)], 'glass'); bar((xa, ya, q + .012), (xa + .14, ya, q + .012), .005, 'steel'); bar((xa, ya + .12, q + .055), (xa + .14, ya + .12, q + .055), .005, 'steel'); [bar((xa + a, ya + .12, q), (xa + a, ya + .12, q + .055), .005, 'steel') for a in (.01, .13)]
    unit(.76, .22, q); unit(.76, .50, q)
def building_terminal():
    c = .5; hall(.005, .995, .30, .70, .24, 1); q = .245; tube(c, c, .40, 0, .05, 'concrete', 48); tube(c, c, .385, .05, .31, 'glass', 48); tube(c, c, .43, .305, .335, 'white', 48); tube(c, c, .432, .315, .328, 'cc', 48); tube(c, c, .425, .335, .43, 'flatroof', 48, .16); tube(c, c, .16, .425, .50, 'glass', 32); tube(c, c, .185, .498, .515, 'white', 32); tube(c, c, .18, .515, .56, 'flatroof', 32, .03)
    for i in range(32): a = 2 * math.pi * i / 32; bar((c + .388 * math.cos(a), c + .388 * math.sin(a), .05), (c + .388 * math.cos(a), c + .388 * math.sin(a), .31), .011, 'white')
    for i in range(12): a = 2 * math.pi * i / 12; bar((c + .425 * math.cos(a), c + .425 * math.sin(a), .337), (c + .16 * math.cos(a), c + .16 * math.sin(a), .432), .010, 'white')
    tube(c, c, .390, .178, .190, 'white', 48); bar((c, c, .55), (c, c, .70), .008, 'steel'); canopy(.38, .62, .885, .15, .07)
def tower():
    x0, x1, y0, y1 = .20, .80, .20, .80; hall(x0, x1, y0, y1, .26, 1); c = .5; tube(c, c, .115, .28, 1.45, 'concrete', 8, .098, turn=.5, smooth=False); tube(c, c, .1035, 1.12, 1.20, 'cc', 8, .1025, turn=.5, smooth=False)
    for i in range(5): q = .42 + i * .19; box(c + .09, c + .118 - i * .0025, c - .018, c + .018, q, q + .085, 'glass2'); box(c - .018, c + .018, c + .09, c + .118 - i * .0025, q, q + .085, 'glass2')
    tube(c, c, .098, 1.42, 1.54, 'white', 8, .20, turn=.5, smooth=False); tube(c, c, .235, 1.54, 1.565, 'white', 8, turn=.5, smooth=False)
    P = [(c + .225 * math.cos(2 * math.pi * (i + .5) / 8), c + .225 * math.sin(2 * math.pi * (i + .5) / 8)) for i in range(9)]; rail(P, 1.565, .055)
    tube(c, c, .165, 1.565, 1.72, 'glass', 8, .205, turn=.5, smooth=False)
    for i in range(8): a = 2 * math.pi * (i + .5) / 8; bar((c + .166 * math.cos(a), c + .166 * math.sin(a), 1.565), (c + .206 * math.cos(a), c + .206 * math.sin(a), 1.72), .012, 'white')
    tube(c, c, .225, 1.72, 1.75, 'white', 8, turn=.5, smooth=False); tube(c, c, .226, 1.725, 1.745, 'cc', 8, turn=.5, smooth=False); tube(c, c, .215, 1.75, 1.785, 'felt', 8, .15, turn=.5, smooth=False); tube(c, c, .06, 1.785, 1.83, 'white', 24)
    for a, b, g in ((.07, .05, 2.02), (-.06, .08, 1.96), (.02, -.09, 1.94)): bar((c + a, c + b, 1.76), (c + a, c + b, g), .007, 'dark')
    ball(c + .07, c + .05, 2.02, .011, 'lamp'); unit(.24, .26, .286, .8); canopy(.38, .62, .80, .13, .06)
def mast():
    c, t = .5, 2.32; N = 16
    def r(q): return .115 * (1 - q / t) + .016
    for k in range(4):
        a = math.pi / 4 + k * math.pi / 2; b = a + math.pi / 2
        for i in range(N):
            q0, q1 = t * i / N, t * (i + 1) / N; m = 'red' if (i // 2) % 2 == 0 else 'white'; p = lambda g, q: (c + r(q) * math.sqrt(2) * math.cos(g) * .7, c + r(q) * math.sqrt(2) * math.sin(g) * .7, q)
            bar(p(a, q0), p(a, q1), .014 - .005 * i / N, m); bar(p(a, q0), p(b, q1), .006, m); bar(p(b, q0), p(a, q1), .006, m); bar(p(a, q1), p(b, q1), .006, m)
    bar((c, c, t), (c, c, t + .16), .010, 'white'); ball(c, c, t + .165, .016, 'lamp'); ball(c, c, t * .5, .012, 'lamp')
    for q, s in ((1.55, .075), (1.2, .095)):
        for g in (.3, 2.2): x, y = c + (r(q) + .035) * math.cos(g), c + (r(q) + .035) * math.sin(g); tube(x, y, s, q - .02, q + .02, 'white', 24); tube(x, y, s * .93, q + .02, q + .024, 'steel', 24)
    for g in (0, 1, 2, 3): a = math.pi / 4 + g * math.pi / 2; e = (c + .60 * math.cos(a), c + .60 * math.sin(a), 0); bar((c, c, t * .80), e, .0035, 'steel'); bar((c, c, t * .45), e, .0035, 'steel'); box(e[0] - .025, e[0] + .025, e[1] - .025, e[1] + .025, 0, .03, 'concrete')
    box(.38, .62, .38, .62, 0, .035, 'concrete'); box(.66, .86, .16, .36, 0, .15, 'white'); box(.645, .875, .145, .375, .15, .165, 'felt'); panel(('se', .66, .86, .16, .36), .72, .79, 0, .125, 'dark', .005)
def heliport():
    d = z(60) - .004; x0, x1, y0, y1 = .14, .86, .14, .86; q = d - .10; box(x0, x1, y0, y1, 0, q, 'white'); n = 9; fh = (q - .12) / n; c = .5
    for k in box4(x0, x1, y0, y1):
        a0, a1 = x0, x1; glazing(k, a0 + .02, a1 - .02, .012, .112, 7)
        for i in range(n): glazing(k, a0 + .035, a1 - .035, .128 + i * fh, .128 + i * fh + fh * .66, 9, w=.006)
        panel(k, a0, a1, q - .032, q - .004, 'cc', .010)
        for a in (a0, a1 - .035): panel(k, a, a + .035, 0, q, 'concrete', .012)
    box(x0 - .012, x1 + .012, y0 - .012, y1 + .012, q, q + .016, 'white'); box(x0, x1, y0, y1, q + .014, q + .020, 'felt')
    tube(c, c, .30, q + .02, d - .03, 'steel', 8, .36, turn=.5, smooth=False); tube(c, c, .475, d - .03, d, 'pad', 8, turn=.5, smooth=False); tube(c, c, .480, d - .026, d - .008, 'white', 8, turn=.5, smooth=False)
    v, f, N = [], [], 64                              # the ring and the letter lie on the deck
    for r in (.330, .362): v += [(c + r * math.cos(2 * math.pi * i / N), c + r * math.sin(2 * math.pi * i / N), d + .001) for i in range(N)]
    obj(v, [(i, (i + 1) % N, N + (i + 1) % N, N + i) for i in range(N)], 'white'); [box(c + a - .022, c + a + .022, c - .17, c + .17, d, d + .001, 'white') for a in (-.11, .11)]; box(c - .088, c + .088, c - .022, c + .022, d, d + .001, 'white')
    for i in range(8): a = 2 * math.pi * i / 8; tube(c + .42 * math.cos(a), c + .42 * math.sin(a), .010, d, d + .014, 'lamp' if i % 2 else 'yellow', 12)
    canopy(.34, .66, .86, .115, .08)

# ---- the buildings of an old airfield: timber, tin roofs
def gable(x0, x1, y0, y1, e, r, walls=('timberx', 'timbery'), roof='tinx', over=.022):   # the ridge runs along x
    c = (y0 + y1) / 2; prism([(y0, 0), (y1, 0), (y1, e), (c, r), (y0, e)], 'x', x0, x1, walls[1]); box(x0 + .001, x1 - .001, y0 - .002, y1 + .002, 0, e, walls[0]); s = (r - e) / (c - y0)
    for a, b in ((y0 - over, c), (c, y1 + over)): h = lambda q: e + (min(q, 2 * c - q) - y0) * s; prism([(a, h(a)), (b, h(b)), (b, h(b) + .014), (a, h(a) + .014)], 'x', x0 - over * .5, x1 + over * .5, roof)
    box(x0 - over * .5, x1 + over * .5, c - .012, c + .012, r + .004, r + .020, 'beam')
def porch(x0, x1, y1, q, d=.10): obj([(x0, y1, q + .045), (x1, y1, q + .045), (x1, y1 + d, q), (x0, y1 + d, q), (x0, y1, q + .055), (x1, y1, q + .055), (x1, y1 + d, q + .01), (x0, y1 + d, q + .01)], [(0, 1, 2, 3), (4, 7, 6, 5), (0, 4, 5, 1), (1, 5, 6, 2), (2, 6, 7, 3), (3, 7, 4, 0)], 'tin'); [bar((a, y1 + d - .012, 0), (a, y1 + d - .012, q), .012, 'beam') for a in (x0 + .012, (x0 + x1) / 2, x1 - .012)]
def shed1():
    x0, x1, y0, y1 = -.002, 1.002, .22, .80; gable(x0, x1, y0, y1, .235, .43); f = ('se', x0, x1, y0, y1); [window(f, a, a + .10, .10, .185, 2) for a in (.07, .23, .67, .83)]; panel(f, .42, .58, 0, .19, 'frame', .006); panel(f, .43, .57, 0, .18, 'orange', .008); b = ('nw', x0, x1, y0, y1); [window(b, a, a + .10, .10, .185, 2) for a in (.10, .32, .56, .78)]
    for k in ('sw', 'ne'): window((k, x0, x1, y0, y1), .44, .58, .12, .20, 2); window((k, x0, x1, y0, y1), .47, .55, .29, .345, 1)
    tube(.28, .42, .020, .35, .50, 'dark', 16); panel(f, .33, .67, .200, .228, 'cc', .010)
def shed2():
    shed1(); lookout(.32, .68, .33, .69, .78); panel(('se', .32, .68, .33, .69), .36, .64, .66, .73, 'cc', .010)
def shed3():
    x0, x1, y0, y1 = .10, .66, .20, .74; gable(x0, x1, y0, y1, .19, .345); f = ('se', x0, x1, y0, y1); window(f, .15, .27, .085, .155, 2); panel(f, .36, .50, 0, .165, 'orange', .008); panel(f, .35, .51, 0, .175, 'frame', .005); b = ('nw', x0, x1, y0, y1); [window(b, a, a + .10, .085, .155, 2) for a in (.18, .46)]; [window((k, x0, x1, y0, y1), .40, .54, .095, .165, 2) for k in ('sw', 'ne')]
    for a in (.36, .62): box(.755, .895, a, a + .03, 0, .07, 'concrete')                        # a fuel tank on two feet
    v, F, N = [], [], 28
    for y, r in ((.27, .02), (.30, .075), (.32, .088), (.70, .088), (.72, .075), (.75, .02)): v += [(.825 + r * math.cos(2 * math.pi * i / N), y, .155 + r * math.sin(2 * math.pi * i / N)) for i in range(N)]
    for k in range(5): F += [(k * N + i, k * N + (i + 1) % N, (k + 1) * N + (i + 1) % N, (k + 1) * N + i) for i in range(N)]
    obj(v, F, 'tank', smooth=True); [prism([(.825 + g * math.cos(2 * math.pi * i / 24), .155 + g * math.sin(2 * math.pi * i / 24)) for i in range(24)], 'y', y, y + .018, 'beam') for y, g in ((.38, .092), (.62, .092))]; box(.72, .765, .80, .845, 0, .12, 'red'); box(.725, .76, .846, .849, .06, .10, 'white')
def shed_flat():
    x0, x1, y0, y1 = .02, .98, .20, .78; box(x0, x1, y0, y1, 0, .17, 'boards'); obj([(x0 - .02, y0 - .02, .215), (x1 + .02, y0 - .02, .215), (x1 + .02, y1 + .03, .165), (x0 - .02, y1 + .03, .165), (x0 - .02, y0 - .02, .232), (x1 + .02, y0 - .02, .232), (x1 + .02, y1 + .03, .182), (x0 - .02, y1 + .03, .182)], [(0, 1, 2, 3), (4, 7, 6, 5), (0, 4, 5, 1), (1, 5, 6, 2), (2, 6, 7, 3), (3, 7, 4, 0)], 'tinx')
    f = ('se', x0, x1, y0, y1); [window(f, a, a + .13, .065, .135, 2) for a in (.08, .27, .60, .79)]; panel(f, .45, .55, 0, .145, 'orange', .008); b = ('nw', x0, x1, y0, y1); [window(b, a, a + .13, .065, .135, 2) for a in (.12, .43, .74)]; [window((k, x0, x1, y0, y1), .40, .58, .065, .135, 2) for k in ('sw', 'ne')]
    porch(.06, .94, y1, .125, .11); box(.04, .96, y1, y1 + .12, 0, .012, 'boards'); tube(.74, .34, .018, .2, .31, 'dark', 16)
def shed_terminal():
    gable(.02, .98, .24, .78, .25, .47); x0, x1, y1 = .30, .70, .90; c = .5; prism([(x0, 0), (x1, 0), (x1, .25), (c, .42), (x0, .25)], 'y', .30, y1, 'timberx'); s = .17 / .20
    for a, b in ((x0 - .025, c), (c, x1 + .025)): h = lambda q: .25 + (min(q, 1 - q) - x0) * s; prism([(a, h(a)), (b, h(b)), (b, h(b) + .014), (a, h(a) + .014)], 'y', .40, y1 + .025, 'tin')
    f = ('se', x0, x1, .3, y1); panel(f, .42, .58, 0, .18, 'orange', .008); panel(f, .41, .59, 0, .19, 'frame', .005); window(f, .44, .56, .27, .335, 1); panel(f, .33, .67, .200, .235, 'cc', .010); g = ('se', .02, .98, .24, .78); [window(g, a, a + .10, .10, .19, 2) for a in (.06, .18, .73, .85)]; b = ('nw', .02, .98, .24, .78); [window(b, a, a + .11, .10, .19, 2) for a in (.10, .30, .58, .78)]
    for k in ('sw', 'ne'): window((k, .02, .98, .24, .78), .44, .58, .12, .20, 2)
    bar((c, .42, .42), (c, .42, .74), .010, 'frame'); box(c - .003, c + .003, .42, .54, .67, .74, 'cc'); tube(.18, .44, .020, .38, .54, 'dark', 16)

def lookout(x0, x1, y0, y1, t):                      # the timber tower with its glass room, also part of shed2
    box(x0, x1, y0, y1, 0, t, 'timberx'); box(x0 - .002, x1 + .002, y0 + .001, y1 - .001, 0, t, 'timbery'); cx, cy = (x0 + x1) / 2, (y0 + y1) / 2
    for k in box4(x0, x1, y0, y1): m = cx if k[0] in ('se', 'nw') else cy; window(k, m - .08, m + .08, t - .28, t - .18, 2)
    box(x0 - .055, x1 + .055, y0 - .055, y1 + .055, t, t + .020, 'boards'); rail([(x0 - .05, y0 - .05), (x1 + .05, y0 - .05), (x1 + .05, y1 + .05), (x0 - .05, y1 + .05), (x0 - .05, y0 - .05)], t + .02, .07, 'beam', .007)
    a, b, g, h = x0 + .03, x1 - .03, y0 + .03, y1 - .03; box(a, b, g, h, t + .02, t + .20, 'glass2')
    for k in box4(a, b, g, h): s0, s1 = (g, h) if k[0] in ('sw', 'ne') else (a, b); panel(k, s0, s1, t + .02, t + .07, 'timberx' if k[0] in ('se', 'nw') else 'timbery', .006); [panel(k, s0 + (s1 - s0) * i / 3 - .006, s0 + (s1 - s0) * i / 3 + .006, t + .02, t + .20, 'frame', .009) for i in range(4)]
    o = .05; obj([(a - o, g - o, t + .20), (b + o, g - o, t + .20), (b + o, h + o, t + .20), (a - o, h + o, t + .20), (cx, cy, t + .315)], [(3, 2, 1, 0), (0, 1, 4), (1, 2, 4), (2, 3, 4), (3, 0, 4)], 'tin'); bar((cx, cy, t + .31), (cx, cy, t + .52), .008, 'dark')
def old_tower():
    x0, x1, y0, y1, t = .31, .69, .31, .69, 1.05; lookout(x0, x1, y0, y1, t); f = ('se', x0, x1, y0, y1); panel(f, .43, .57, 0, .18, 'orange', .008); panel(f, .42, .58, 0, .19, 'frame', .005); panel(f, .37, .63, t - .11, t - .04, 'cc', .010); [window(k, .44, .56, .38, .47, 2) for k in box4(x0, x1, y0, y1)]
    gable(.69, .97, .36, .64, .17, .28); window(('se', .69, .97, .36, .64), .76, .88, .07, .13, 2); box(x0 - .02, x1 + .02, y0 - .02, y1 + .02, 0, .03, 'concrete')

# ---- things that move: a radar in twelve positions, a windsock in four
def radar(k):
    c = .5; box(.24, .76, .24, .76, 0, .03, 'concrete'); box(.32, .68, .32, .68, .03, .20, 'white')
    for q in box4(.32, .68, .32, .68): [panel(q, .32 + i * .09, .32 + (i + 1) * .09, .03 + (j * .0567), .03 + (j + 1) * .0567, 'red', .003) for i in range(4) for j in range(3) if (i + j) % 2 == 0]
    panel(('se', .32, .68, .32, .68), .46, .54, .03, .165, 'dark', .008); box(.30, .70, .30, .70, .20, .215, 'steel'); rail([(.305, .305), (.695, .305), (.695, .695), (.305, .695), (.305, .305)], .215, .055, 'yellow', .005)
    for a, b in ((-1, -1), (1, -1), (1, 1), (-1, 1)): bar((c + a * .10, c + b * .10, .215), (c + a * .035, c + b * .035, .40), .012, 'steel')
    tube(c, c, .050, .39, .43, 'steel', 24); g = math.radians(-30 * k); ca, sa = math.cos(g), math.sin(g); R = lambda u, v, q: (c + u * ca - v * sa, c + u * sa + v * ca, q)   # u across the dish, v the way it looks
    bar(R(0, 0, .43), R(0, 0, .50), .030, 'dark'); bar(R(0, -.02, .50), R(0, .16, .50), .014, 'steel'); box(*[f(w) for w in ([R(-.02, .15, 0)[0], R(.02, .17, 0)[0]], [R(-.02, .15, 0)[1], R(.02, .17, 0)[1]]) for f in (min, max)], .49, .52, 'dark')
    P = lambda u, q: R(u, -.05 + .55 * u * u + .9 * (q - .53) ** 2, q); U = [i * .05 for i in range(-6, 7)]; Z = [.44, .47, .50, .53, .56, .59, .62]                    # a curved lattice
    for q in Z: [bar(P(a, q), P(b, q), .008 if q in (.44, .62) else .005, 'red') for a, b in zip(U, U[1:])]
    for u in U: [bar(P(u, a), P(u, b), .009 if abs(u) > .29 else .005, 'red') for a, b in zip(Z, Z[1:])]
    for u in (-.2, 0, .2): bar(P(u, .53), R(u * .2, -.03, .48), .010, 'steel')
    bar(R(-.26, -.02, .655), R(.26, -.02, .655), .022, 'white'); [bar(R(u, -.02, .62), R(u, -.02, .655), .008, 'steel') for u in (-.15, .15)]
def windsock(k):                                    # stands at the tile's point (0, 0); the sock blows to the north-east and swings
    bar((0, 0, 0), (0, 0, .46), .014, 'white'); [bar((0, 0, a), (0, 0, a + .055), .0155, 'red') for a in (.05, .17, .29)]; tube(0, 0, .035, 0, .012, 'concrete', 20); tube(0, 0, .012, .455, .468, 'dark', 12)
    dip = (.035, .055, .025, .070)[k]; sw = (.02, -.015, -.03, .025)[k]; pts = [(-.012 - .20 * i / 5, sw * (i / 5) ** 1.5, .435 - dip * (i / 5) ** 1.3) for i in range(6)]; from mathutils import Vector
    for i in range(5):
        a, b = Vector(pts[i]), Vector(pts[i + 1]); ra, rb = .034 - .0036 * i, .034 - .0036 * (i + 1); d = (b - a).normalized(); s1 = d.cross(Vector((0, 0, 1))).normalized(); s2 = s1.cross(d); N = 14
        v = [tuple(p + s1 * r * math.cos(2 * math.pi * j / N) + s2 * r * math.sin(2 * math.pi * j / N)) for p, r in ((a, ra), (b, rb)) for j in range(N)]; obj(v, [(j, (j + 1) % N, N + (j + 1) % N, N + j) for j in range(N)], 'red' if i % 2 == 0 else 'white', smooth=True)

# ---- the scene
MODELS = {'hangar': hangar, 'old-hangar': old_hangar, 'building-1': building1, 'building-2': building2, 'building-3': building3, 'building-flat': building_flat, 'building-terminal': building_terminal, 'tower': tower, 'mast': mast, 'heliport': heliport,
          'old-tower': old_tower, **{'radar-%02d' % k: (lambda k=k: radar(k)) for k in range(12)}, **{'windsock-%d' % k: (lambda k=k: windsock(k)) for k in range(4)},
          'shed-1': shed1, 'shed-2': shed2, 'shed-3': shed3, 'shed-flat': shed_flat, 'shed-terminal': shed_terminal}
def scene(model, d, snow):
    global SNOW, ROOT; on('body')
    bpy.ops.wm.read_factory_settings(use_empty=True); MATS.clear(); SNOW = snow; s = bpy.context.scene; s.render.engine = 'CYCLES'; s.cycles.device = 'CPU'; s.cycles.use_denoising = False; s.cycles.samples = int(os.environ.get('SAMPLES', 384)); s.cycles.max_bounces = 5; s.cycles.seed = 3
    s.render.threads_mode = 'FIXED'; s.render.threads = int(os.environ.get('THREADS', 4)); s.render.resolution_x, s.render.resolution_y = W, H; s.render.film_transparent = True; s.view_settings.view_transform = 'Standard'; s.render.image_settings.file_format = 'PNG'; s.render.image_settings.color_mode = 'RGBA'; s.render.image_settings.compression = 15; s.cycles.pixel_filter_type = 'BLACKMAN_HARRIS'; s.cycles.filter_width = 1.25
    ROOT = bpy.data.objects.new('root', None); s.collection.objects.link(ROOT); MODELS[model](); a = math.radians(-90 * (d - 1))
    from mathutils import Matrix
    ROOT.matrix_world = Matrix.Translation((.5, .5, 0)) @ Matrix.Rotation(a, 4, 'Z') @ Matrix.Translation((-.5, -.5, 0))
    cam = bpy.data.objects.new('cam', bpy.data.cameras.new('cam')); s.collection.objects.link(cam); s.camera = cam; cam.data.type = 'ORTHO'; cam.data.ortho_scale = max(W, H) / PX; cam.rotation_euler = (math.radians(60), 0, math.radians(135)); f = (-math.cos(math.radians(30)) / math.sqrt(2),) * 2 + (-.5,); cam.location = (.5 - 20 * f[0], .5 - 20 * f[1], RAISE / HZ - 20 * f[2]); cam.data.clip_end = 100
    sun = bpy.data.objects.new('sun', bpy.data.lights.new('sun', 'SUN')); s.collection.objects.link(sun); sun.data.energy = 3.1; sun.data.angle = math.radians(2.5); sun.data.color = (1, .965, .90)
    from mathutils import Vector
    sun.rotation_euler = Vector(SUN).to_track_quat('Z', 'Y').to_euler()
    w = bpy.data.worlds.new('w'); s.world = w; w.use_nodes = True; n, l = w.node_tree.nodes, w.node_tree.links; bg = n['Background']; tc = n.new('ShaderNodeTexCoord'); sp = n.new('ShaderNodeSeparateXYZ'); l.new(tc.outputs['Generated'], sp.inputs[0]); r = n.new('ShaderNodeValToRGB'); l.new(sp.outputs['Z'], r.inputs[0]); e = r.color_ramp.elements; e[0].position = 0; e[0].color = (.72, .74, .74, 1); e[1].position = .8; e[1].color = (.42, .56, .78, 1); q = e.new(.25); q.color = (.80, .84, .88, 1)
    ns = n.new('ShaderNodeTexNoise'); ns.inputs['Scale'].default_value = 3; l.new(tc.outputs['Generated'], ns.inputs['Vector']); mx = n.new('ShaderNodeMix'); mx.data_type = 'RGBA'; mx.blend_type = 'MULTIPLY'; mx.inputs['Factor'].default_value = .55; l.new(r.outputs[0], mx.inputs[6]); cr = n.new('ShaderNodeValToRGB'); cr.color_ramp.elements[0].position = .35; cr.color_ramp.elements[1].position = .65; cr.color_ramp.elements[0].color = (.45, .5, .55, 1); l.new(ns.outputs['Fac'], cr.inputs[0]); l.new(cr.outputs[0], mx.inputs[7]); l.new(mx.outputs[2], bg.inputs[0]); bg.inputs[1].default_value = .95
    g = bpy.data.objects.new('ground', bpy.data.meshes.new('g')); s.collection.objects.link(g); g.data.from_pydata([(0, 0, 0), (1, 0, 0), (1, 1, 0), (0, 1, 0)], [], [(0, 1, 2, 3)]); g.data.update(); gm = bpy.data.materials.new('gm'); gm.use_nodes = True; gm.node_tree.nodes['Principled BSDF'].inputs['Base Color'].default_value = (.35, .34, .32, 1); g.data.materials.append(gm); g.is_shadow_catcher = True; g['layer'] = 'ground'; return s
def shoot(s, path, show):                            # show: the layers the camera sees; the others still give shade
    for o in s.objects:
        if o.type == 'MESH': o.visible_camera = o.get('layer') in show
    s.render.filepath = path + '@raw.png'; bpy.ops.render.render(write_still=True); smp = s.cycles.samples; s.cycles.samples = 24; gr = bpy.data.objects['ground']; keep = gr.visible_camera; gr.visible_camera = False
    if any(m.name.startswith('cc') for m in MATS.values()):
        for m in MATS.values(): t = m.node_tree; t.links.new(t.nodes[m['flat']].outputs[0], [q for q in t.nodes if q.type == 'OUTPUT_MATERIAL'][0].inputs[0])
        s.render.filepath = path + '@cc.png'; bpy.ops.render.render(write_still=True)
        for m in MATS.values(): t = m.node_tree; t.links.new(t.nodes[m['real']].outputs[0], [q for q in t.nodes if q.type == 'OUTPUT_MATERIAL'][0].inputs[0])
    s.cycles.samples = smp; gr.visible_camera = keep
D = ('ne', 'se', 'sw', 'nw')
def jobs():
    for name in MODELS:
        for snow in (False, True) if os.environ.get('SNOW') else (False,):      # the game has snow slots for airports but never sets them
            for d in ((1,) if name == 'mast' or name[-1].isdigit() and name[0] in 'rw' else range(4)): yield name, d, snow, '%s-%s%s' % (name, D[d], '-snow' if snow else '')
if __name__ == '__main__':
    a = sys.argv[sys.argv.index('--') + 1:]; out = a[0]; os.makedirs(out, exist_ok=True); part, parts = (int(q) for q in os.environ.get('PART', '0/1').split('/')); todo = [j for j in jobs() if len(a) < 2 or any(w in j[3] for w in a[1:])]
    for i, (name, d, snow, file) in enumerate(todo):
        p = os.path.join(out, file)
        if i % parts != part or os.path.exists(p + '.done'): continue           # a second run goes on where the first one stopped
        s = scene(name, d, snow)
        if 'hangar' in name and d in (1, 2):
            near, far = ('x1', 'x0') if d == 1 else ('x0', 'x1'); shoot(s, p + '-front', ('body', near))
            if not snow: shoot(s, p + '-back', ('far', far)); shoot(s, p + '-floor', ('ground',))
        else: shoot(s, p, ('body', 'far', 'x0', 'x1', 'ground'))
        open(p + '.done', 'w').close(); print('DONE', file, flush=True)

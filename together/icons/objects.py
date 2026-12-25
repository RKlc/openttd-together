"""Models and renders the icons of the ribbon that are drawn new, in Blender.

    blender -b --python-exit-code 1 -P objects.py -- <folder> [name]...      PART=0/4 renders every fourth of them, SAMPLES=64, SIZE=448

Symbols stand upright, are seen from the front and are turned a little, so that their thickness shows; the light comes from the upper
left, as on the buttons. Things of the game are seen as the game sees them: x runs to the lower left, y to the lower right, z up.
Writes <name>.png, square, with a transparent background; compose.py makes the icons of it.
"""
import bpy, math, os, random, sys
from mathutils import Matrix, Vector
R = int(os.environ.get('SIZE', 448)); MATS = {}; ROOT = None; TURN = (-14, -16)

# ---- materials: colour, roughness, metal, coat of varnish
C = {'gold': ((255, 184, 40), .24, .75, .5), 'amber': ((255, 188, 0), .13, 0, .6), 'steel': ((128, 142, 160), .30, .45, .3), 'iron': ((74, 82, 94), .38, .5, .3), 'dark': ((38, 42, 50), .45, 0, .3),
     'blue': ((14, 82, 200), .13, 0, .6), 'sky': ((120, 190, 240), .3, 0, .6), 'navy': ((24, 44, 96), .13, 0, .5), 'red': ((214, 26, 20), .13, 0, .6), 'orange': ((236, 70, 10), .13, 0, .6), 'green': ((22, 146, 50), .13, 0, .5),
     'white': ((244, 245, 246), .4, 0, .4), 'paper': ((250, 248, 240), .7, 0, 0), 'cream': ((250, 226, 150), .13, 0, .3), 'ink': ((58, 64, 76), .7, 0, 0), 'pale': ((168, 174, 184), .7, 0, 0), 'note': ((66, 150, 78), .6, 0, .1), 'note2': ((186, 222, 172), .6, 0, .1),
     'wood': ((186, 124, 66), .7, 0, 0), 'wood2': ((228, 176, 110), .7, 0, 0), 'leather': ((138, 52, 34), .13, 0, .4), 'land': ((190, 214, 140), .75, 0, 0), 'forest': ((104, 162, 84), .75, 0, 0), 'water': ((48, 134, 214), .2, 0, .5), 'road': ((250, 200, 70), .7, 0, 0),
     'plan': ((34, 98, 190), .13, 0, .2), 'plan2': ((210, 226, 246), .6, 0, .1), 'glass': ((206, 232, 246), .1, 0, 1), 'pane': ((52, 84, 112), .15, .2, .8), 'brick': ((176, 74, 50), .8, 0, 0), 'brick2': ((206, 104, 70), .8, 0, 0), 'tile': ((196, 58, 36), .65, 0, .1), 'tile2': ((116, 62, 48), .7, 0, 0), 'slate': ((86, 98, 116), .6, 0, .1),
     'plaster': ((246, 238, 220), .75, 0, 0), 'ochre': ((242, 200, 116), .75, 0, 0), 'mint': ((174, 208, 214), .75, 0, 0), 'smoke': ((226, 228, 232), .9, 0, 0), 'fir': ((26, 104, 62), .85, 0, 0), 'fir2': ((38, 126, 74), .85, 0, 0), 'leaf3': ((126, 184, 72), .85, 0, 0), 'leaf': ((70, 132, 48), .85, 0, 0), 'leaf2': ((104, 164, 62), .85, 0, 0), 'soil': ((118, 82, 52), .95, 0, 0), 'grass': ((92, 142, 48), .95, 0, 0), 'stone': ((188, 186, 178), .85, 0, 0), 'stone2': ((142, 140, 134), .9, 0, 0), 'foam': ((232, 244, 250), .6, 0, 0), 'front': ((30, 78, 134), .12, .2, .8), 'engine': ((14, 110, 54), .13, 0, .5), 'ballast': ((190, 178, 162), .95, 0, 0), 'sleeper': ((92, 58, 38), .85, 0, 0), 'rail': ((226, 232, 240), .3, .3, .2), 'asphalt': ((74, 78, 86), .9, 0, 0), 'line': ((250, 250, 246), .6, 0, 0), 'curb': ((206, 204, 196), .85, 0, 0), 'paving': ((170, 166, 158), .9, 0, 0), 'yellow': ((250, 196, 40), .6, 0, 0)}
C |= {'wood-a': ((136, 82, 46), .75, 0, 0), 'wood-b': ((112, 66, 38), .8, 0, 0), 'wood-c': ((92, 60, 42), .85, 0, 0), 'wood-d': ((176, 112, 60), .75, 0, 0), 'steel-side': ((62, 72, 88), .35, .5, .3), 'steel-top': ((142, 158, 178), .25, .35, .5),
      'cream2': ((250, 236, 200), .3, 0, .4), 'glow': ((255, 232, 140), .2, 0, .4), 'wire': ((52, 58, 68), .5, 0, 0), 'wave': ((150, 206, 246), .35, 0, .3), 'deep': ((30, 116, 206), .2, 0, .5),
      'iron-side': ((44, 50, 60), .35, .5, .3), 'iron-top': ((132, 146, 164), .25, .4, .5), 'rust-side': ((116, 58, 32), .85, 0, 0), 'rust-top': ((172, 184, 196), .2, .4, .5), 'gravel-dark': ((104, 100, 96), .95, 0, 0), 'gravel-grey': ((146, 140, 132), .95, 0, 0), 'earth': ((112, 84, 58), .95, 0, 0)}
C |= {'coal': ((40, 42, 47), .55, 0, .1), 'coal2': ((66, 70, 78), .5, .1, .1), 'bottle': ((22, 92, 60), .45, 0, .15), 'wheel': ((206, 34, 26), .45, 0, .15), 'brass': ((222, 160, 58), .32, .7, .2), 'tyre': ((168, 176, 188), .35, .4, .2), 'lit': ((255, 244, 200), .4, 0, 0), 'soot': ((16, 17, 20), .9, 0, 0),
      'brick3': ((188, 88, 60), .85, 0, 0), 'joint': ((214, 196, 170), .9, 0, 0), 'hill': ((94, 142, 56), .95, 0, 0), 'hill2': ((84, 128, 50), .95, 0, 0), 'inside': ((58, 56, 54), .95, 0, 0), 'inner': ((34, 34, 36), .95, 0, 0), 'signblue': ((22, 86, 186), .35, 0, .2)}
def M(k):
    if k in MATS: return MATS[k]
    col, rough, metal, coat = C[k]; m = bpy.data.materials.new(k); m.use_nodes = True; b = m.node_tree.nodes['Principled BSDF'].inputs
    b['Base Color'].default_value = (*[(v / 255) ** 2.2 for v in col], 1); b['Roughness'].default_value = rough; b['Metallic'].default_value = metal; b['Coat Weight'].default_value = coat * .35; b['Coat Roughness'].default_value = .12; b['Specular IOR Level'].default_value = .5 if metal else .22
    if k in ('gravel-dark', 'gravel-grey', 'earth'):                             # single stones, each a little lighter or darker
        t = m.node_tree; v = t.nodes.new('ShaderNodeTexVoronoi'); v.inputs['Scale'].default_value = 17; o = t.nodes.new('ShaderNodeTexCoord'); t.links.new(o.outputs['Object'], v.inputs['Vector']); h = t.nodes.new('ShaderNodeSeparateColor'); t.links.new(v.outputs['Color'], h.inputs[0])
        r = t.nodes.new('ShaderNodeValToRGB'); r.color_ramp.elements[0].color = (*[(v_ * .68 / 255) ** 2.2 for v_ in col], 1); r.color_ramp.elements[1].color = (*[(min(255, v_ * 1.28) / 255) ** 2.2 for v_ in col], 1); t.links.new(h.outputs[0], r.inputs[0]); t.links.new(r.outputs[0], m.node_tree.nodes['Principled BSDF'].inputs['Base Color'])
    if k in ('hill', 'hill2'):                                                   # a meadow: lighter and darker patches, and a little rough
        t = m.node_tree; b = t.nodes['Principled BSDF']; c = t.nodes.new('ShaderNodeTexCoord'); a = t.nodes.new('ShaderNodeTexNoise'); a.inputs['Scale'].default_value = 7; a.inputs['Detail'].default_value = 6; a.inputs['Roughness'].default_value = .7; t.links.new(c.outputs['Object'], a.inputs['Vector'])
        r = t.nodes.new('ShaderNodeValToRGB'); e = r.color_ramp.elements; e[0].position, e[1].position = .32, .68; e[0].color = (*[(v * .66 / 255) ** 2.2 for v in col], 1); e[1].color = (*[(min(255, v * 1.16) / 255) ** 2.2 for v in col], 1); t.links.new(a.outputs['Fac'], r.inputs[0]); t.links.new(r.outputs[0], b.inputs['Base Color'])
        f = t.nodes.new('ShaderNodeTexNoise'); f.inputs['Scale'].default_value = 34; f.inputs['Detail'].default_value = 3; t.links.new(c.outputs['Object'], f.inputs['Vector']); u = t.nodes.new('ShaderNodeBump'); u.inputs['Strength'].default_value = .55; u.inputs['Distance'].default_value = .02; t.links.new(f.outputs['Fac'], u.inputs['Height']); t.links.new(u.outputs[0], b.inputs['Normal'])
    MATS[k] = m; return m

# ---- shapes. Upright ones: an outline in x and y, thick in z
def link(o, m=None):
    bpy.context.scene.collection.objects.link(o); o.parent = ROOT
    if m: o.data.materials.append(M(m))
    return o
def rounded(pts, r, n=7):                            # an outline with round corners
    out = []; k = len(pts)
    for i, p in enumerate(pts):
        p = Vector(p); a = Vector(pts[i - 1]) - p; b = Vector(pts[(i + 1) % k]) - p; q = r[i] if isinstance(r, (list, tuple)) else r
        if q <= 0: out.append(tuple(p)); continue
        w = a.angle(b); d = min(q / math.tan(w / 2), a.length * .49, b.length * .49); q = d * math.tan(w / 2); a.normalize(); b.normalize(); c = p + (a + b).normalized() * (q / math.sin(w / 2)); v, e = p + a * d - c, p + b * d - c
        t = math.atan2(v.x * e.y - v.y * e.x, v.dot(e)); out += [(c.x + v.x * math.cos(t * j / n) - v.y * math.sin(t * j / n), c.y + v.x * math.sin(t * j / n) + v.y * math.cos(t * j / n)) for j in range(n + 1)]
    return out
def smooth(pts, n=8):                                # a soft line through the points
    P = [pts[0], *pts, pts[-1]]; out = []
    for a, b, c, d in zip(P, P[1:], P[2:], P[3:]): out += [tuple(.5 * (2 * q + (r - p) * t + (2 * p - 5 * q + 4 * r - s) * t * t + (3 * q - p - 3 * r + s) * t ** 3) for p, q, r, s in zip(a, b, c, d)) for t in (i / n for i in range(n))]
    return out + [pts[-1]]
def rect(x0, x1, y0, y1): return [(x0, y0), (x1, y0), (x1, y1), (x0, y1)]
def ring(cx, cy, r, n=64, a0=0, a1=360): return [(cx + r * math.cos(math.radians(a0 + (a1 - a0) * i / n)), cy + r * math.sin(math.radians(a0 + (a1 - a0) * i / n))) for i in range(n + (a1 - a0 < 360))]
def shape(outline, z0, z1, m, holes=(), bevel=.04):
    bevel = min(bevel, (z1 - z0) / 2 - .001); c = bpy.data.curves.new('c', 'CURVE'); c.dimensions = '2D'; c.fill_mode = 'BOTH'; c.extrude = (z1 - z0) / 2 - bevel; c.bevel_depth = bevel; c.bevel_resolution = 4; c.offset = -bevel
    for pts in (outline, *holes):
        s = c.splines.new('POLY'); s.points.add(len(pts) - 1); s.use_cyclic_u = True
        for i, p in enumerate(pts): s.points[i].co = (p[0], p[1], 0, 1)
    o = link(bpy.data.objects.new('o', c), m); o.location.z = (z0 + z1) / 2; return o
def pipe(pts, r, m, closed=False):                   # a round bar along points in space, with round ends
    c = bpy.data.curves.new('p', 'CURVE'); c.dimensions = '3D'; c.bevel_depth = r; c.bevel_resolution = 6; s = c.splines.new('POLY'); s.points.add(len(pts) - 1); s.use_cyclic_u = closed
    for i, p in enumerate(pts): s.points[i].co = (*p, 1)
    link(bpy.data.objects.new('p', c), m)
    if not closed: [ball(pts[e], r, m) for e in (0, -1)]
def mesh(v, f, m, smooth=False, bevel=0):
    me = bpy.data.meshes.new('m'); me.from_pydata(v, [], f); me.update(); o = link(bpy.data.objects.new('m', me), m)
    if smooth: [setattr(p, 'use_smooth', True) for p in me.polygons]
    if bevel: b = o.modifiers.new('b', 'BEVEL'); b.width = bevel; b.segments = 3; b.limit_method = 'ANGLE'
    return o
def ball(p, r, m, squash=1, n=24):
    v = [(p[0] + r * math.sin(math.pi * i / 12) * math.cos(2 * math.pi * j / n), p[1] + r * math.sin(math.pi * i / 12) * math.sin(2 * math.pi * j / n), p[2] + r * squash * math.cos(math.pi * i / 12)) for i in range(13) for j in range(n)]
    mesh(v, [(i * n + j, (i + 1) * n + j, (i + 1) * n + (j + 1) % n, i * n + (j + 1) % n) for i in range(12) for j in range(n)], m, True)
def turned(prof, m, at=(0, 0, 0), axis='y', n=56, sharp=False):   # a profile of (radius, height) turned around an axis
    def P(r, h, a): p, q = r * math.cos(a), r * math.sin(a); return {'y': (p, h, q), 'z': (p, q, h), 'x': (h, p, q)}[axis]
    v = [tuple(s + t for s, t in zip(P(r, h, 2 * math.pi * j / n), at)) for r, h in prof for j in range(n)]; k = len(prof)
    o = mesh(v, [(i * n + j, (i + 1) * n + j, (i + 1) * n + (j + 1) % n, i * n + (j + 1) % n) for i in range(k - 1) for j in range(n)] + [tuple(range(n)), tuple(range((k - 1) * n, k * n))], m, True)
    if sharp: o.modifiers.new('e', 'EDGE_SPLIT').split_angle = math.radians(35)
    return o
COUNT = [0]
def box(x0, x1, y0, y1, z0, z1, m, bevel=0):         # each a hair larger than the one before it: where two surfaces lie in the same place, Cycles draws black
    COUNT[0] += 1; e = 1.5e-4 * (COUNT[0] % 8); x0, x1, y0, y1, z0, z1 = x0 - e, x1 + e, y0 - e, y1 + e, z0 - e, z1 + e
    return mesh([(x, y, z) for z in (z0, z1) for x, y in rect(x0, x1, y0, y1)], [(3, 2, 1, 0), (4, 5, 6, 7), (0, 1, 5, 4), (1, 2, 6, 5), (2, 3, 7, 6), (3, 0, 4, 7)], m, bevel=bevel)
def prism(pts, axis, a0, a1, m):                     # an outline in (across, height), stretched along x or y
    k = len(pts); return mesh([((a, p, q) if axis == 'x' else (p, a, q)) for a in (a0, a1) for p, q in pts], [tuple(range(k)), tuple(range(2 * k - 1, k - 1, -1))] + [(i, (i + 1) % k, k + (i + 1) % k, k + i) for i in range(k)], m)
def sheet(f, x0, x1, y0, y1, m, n=28, thick=.02, slant=0.):      # a bent sheet: z = f(x)
    xs = [x0 + (x1 - x0) * i / n for i in range(n + 1)]; v = [(x, y + slant * (x - x0), f(x) - t) for t in (0, thick) for y in (y0, y1) for x in xs]; w = n + 1; q = []
    for i in range(n): q += [(i, i + 1, w + i + 1, w + i), (2 * w + i, 3 * w + i, 3 * w + i + 1, 2 * w + i + 1), (i, 2 * w + i, 2 * w + i + 1, i + 1), (w + i, w + i + 1, 3 * w + i + 1, 3 * w + i)]
    return mesh(v, q + [(0, w, 3 * w, 2 * w), (n, 2 * w + n, 3 * w + n, w + n)], m, True).modifiers.new('e', 'EDGE_SPLIT')

# ---- symbols
def pause(): [shape(rounded(rect(x - .27, x + .27, -.80, .80), .10), -.15, .15, 'amber', bevel=.07) for x in (-.43, .43)]
def forward(): [shape(rounded([(d - .44, -.78), (d + .50, 0), (d - .44, .78)], .10), -.15, .15, 'amber', bevel=.07) for d in (-.44, .42)]
def options():
    o = []
    for i in range(8):
        a = 45 * i; o += [((r * math.cos(math.radians(a + w)), r * math.sin(math.radians(a + w)))) for r, w in ((.64, -13.5), (.93, -8.5), (.93, 8.5), (.64, 13.5))]
    shape(rounded(o, .035, 3), -.15, .15, 'steel', [ring(0, 0, .30)], .05); shape(ring(0, 0, .47), .10, .19, 'iron', [ring(0, 0, .36)], .03)
def save():
    shape(rounded([(-.84, -.84), (.84, -.84), (.84, .56), (.56, .84), (-.84, .84)], .09), -.12, .12, 'blue', bevel=.05)
    shape(rounded(rect(-.46, .46, .26, .85), .04), .10, .18, 'steel', [rect(.10, .32, .36, .76)], .02); shape(rounded(rect(-.62, .62, -.85, .06), .05), .10, .16, 'white', bevel=.02); [shape(rect(-.44, .44, y - .045, y + .045), .15, .17, 'pale', bevel=.004) for y in (-.18, -.40, -.62)]
def fold(x): x = (x + .93) / .62; i = min(2, max(0, int(x))); u = x - i; return .30 * (u if i % 2 == 0 else 1 - u)
def band(pts, w, m, lift=.012):                      # a line on the map, laid over its folds
    P = []
    for (xa, ya), (xb, yb) in zip(pts, pts[1:]): P += [(xa + (xb - xa) * i / 24, ya + (yb - ya) * i / 24) for i in range(24)]
    P.append(pts[-1]); v = []
    for i, p in enumerate(P):
        a, b = P[max(0, i - 1)], P[min(len(P) - 1, i + 1)]; d = Vector((b[0] - a[0], b[1] - a[1])).normalized(); s = Vector((-d.y, d.x)) * w / 2
        v += [(q[0], q[1], fold(max(-.93, min(.93, q[0]))) + lift) for q in ((p[0] + s.x, p[1] + s.y), (p[0] - s.x, p[1] - s.y))]
    mesh(v, [(2 * i, 2 * i + 1, 2 * i + 3, 2 * i + 2) for i in range(len(P) - 1)], m)
def map_():
    global TURN; TURN = (-24, -4); sheet(fold, -.93, .93, -.70, .70, 'land', 60, .03)
    band([(-.93, .44), (-.55, .44)], .52, 'forest', .006); band([(.42, -.52), (.93, -.52)], .36, 'forest', .006); band([(-.62, .70), (-.40, .30), (-.05, .05), (.10, -.30), (.02, -.70)], .22, 'water'); band([(-.93, -.36), (-.30, -.22), (.30, .10), (.93, .16)], .10, 'road', .018)
    c = (.42, .52); o = ring(*c, .30, 40, -32, 212) + [(c[0], c[1] - .72)]; shape(o, .34, .54, 'red', bevel=.07); shape(ring(*c, .12), .50, .57, 'white', bevel=.02)
def coin(x, y, z, r, m='gold', face=True):           # a coin that faces the viewer
    shape(ring(x, y, r), z, z + .12, m, bevel=.035); shape(ring(x, y, r * .74), z + .08, z + .145, m, [ring(x, y, r * .60)], .02); shape(rounded([(x + r * k * math.cos(math.radians(90 + 36 * i)), y + r * k * math.sin(math.radians(90 + 36 * i))) for i in range(10) for k in ((.44 if i % 2 == 0 else .19),)], .02), z + .08, z + .15, m, bevel=.015)
def crate(x0, x1, y0, y1, z0, z1):
    box(x0, x1, y0, y1, z0, z1, 'wood', .02); w = .15; t = .035
    for k, (a, b, c, d) in enumerate(((x0, x1, y0, y0 + w), (x0, x1, y1 - w, y1), (x0, x0 + w, y0 + w, y1 - w), (x1 - w, x1, y0 + w, y1 - w))): box(a, b, c, d, z1 - .01, z1 + t, 'wood2', .010)
    mesh([(x0 + w, y0 + w, z1 + .002), (x0 + w + .16, y0 + w, z1 + .002), (x1 - w, y1 - w - .12, z1 + .002), (x1 - w, y1 - w, z1 + .002), (x1 - w - .16, y1 - w, z1 + .002), (x0 + w, y0 + w + .12, z1 + .002)], [(0, 1, 2, 3, 4, 5)], 'wood2')
    for a, b, c, d in ((x0, x1, z0, z0 + w), (x0, x1, z1 - w, z1), (x0, x0 + w, z0 + w, z1 - w), (x1 - w, x1, z0 + w, z1 - w)): box(a, b, y1 - .01, y1 + t, c, d, 'wood2', .010)
    for a, b, c, d in ((z0, z1 + t, y0, y0 + w), (z0, z1 + t, y1 - w, y1), (z0, z0 + w, y0 + w, y1 - w), (z1 - w, z1, y0 + w, y1 - w)): box(x1 - .01, x1 + t, c, d, a, b, 'wood2', .010)
def subsidies():
    global TURN; TURN = (24, -30); crate(-.80, .40, -.66, .52, -.8, .22); coin(.30, -.36, .46, .46, 'amber')
def stack(x, z, r, y0, n):
    for i in range(n): turned([(r - .03, 0), (r, .03), (r, .13), (r - .03, .16)], 'gold', (x + .02 * (-1) ** i, y0 + .17 * i, z + .015 * (i % 3)), sharp=True); turned([(r * .70, .0), (r * .70, .012)], 'amber', (x + .02 * (-1) ** i, y0 + .17 * i + .155, z + .015 * (i % 3)), sharp=True)
def finances():
    global TURN; TURN = (26, -12); a = math.radians(9); T = lambda pts: [(x * math.cos(a) - y * math.sin(a), x * math.sin(a) + y * math.cos(a) + .34) for x, y in pts]
    shape(T(rounded(rect(-.98, .92, -.50, .56), .06)), -.32, -.26, 'note', bevel=.012); shape(T(rounded(rect(-.86, .80, -.38, .44), .05)), -.27, -.245, 'note2', [T(rounded(rect(-.76, .70, -.28, .34), .04))], .004); shape(T(ring(-.03, .03, .25)), -.27, -.23, 'note2', bevel=.01)
    stack(.46, .30, .40, -.80, 5); stack(-.36, .46, .40, -.80, 3)
def story():
    global TURN; TURN = (-38, -6); f = lambda x: .30 * math.exp(-((abs(x) - .30) / .30) ** 2) + .10 * (1 - abs(x)) if abs(x) > .02 else .0
    shape(rounded(rect(-1.0, 1.0, -.70, .70), .06), -.12, -.03, 'leather', bevel=.03)
    for s in (-1, 1):
        g = lambda x, s=s: .26 * math.sin(min(1, abs(x) / .34) * math.pi / 2) * (1 - .62 * max(0, abs(x) - .34) / .58)
        a, b = (-.92, -.012) if s < 0 else (.012, .92); sheet(g, a, b, -.62, .62, 'paper', 30, .10)
        for i in range(6): y = .40 - .165 * i; sheet(lambda x, g=g: g(x) + .008, *((-.80, -.20) if s < 0 else (.20, .80 - .22 * (i == 5))), y - .034, y + .034, 'ink' if i == 0 else 'pale', 14, .004)
    mesh([(.62, .62, .20), (.76, .62, .18), (.76, -.80, .16), (.69, -.70, .17), (.62, -.80, .18)], [(4, 3, 2, 1, 0)], 'red')
def goal():
    global TURN; TURN = (-8, -10); pipe([(-.62, -.86, 0), (-.62, .88, 0)], .06, 'steel'); ball((-.62, .92, 0), .11, 'gold'); shape(rounded(rect(-.90, -.34, -.96, -.82), .05), -.22, .22, 'iron', bevel=.04)
    f = lambda x: .15 * math.sin((x + .6) * 4.6)
    for i in range(4):
        for j in range(3): x = -.58 + .385 * i; y = -.16 + .33 * j - .07 * (x + .58); sheet(f, x, x + .385, y, y + .33, 'white' if (i + j) % 2 else 'dark', 12, .05, -.07)
def graphs():
    global TURN; TURN = (-12, -18)
    for x, h, m in ((-.62, .52, 'blue'), (-.06, .86, 'green'), (.50, 1.22, 'amber')): shape(rounded(rect(x - .22, x + .22, -.80, -.80 + h), .04), -.18, .18, m, bevel=.035)
    shape(rounded(rect(-.98, .92, -.95, -.80), .04), -.24, .24, 'iron', bevel=.03); p = [(-.84, .04), (-.34, .42), (.02, .26), (.60, .78)]; pipe([(x, y, .26) for x, y in p], .062, 'red'); d = (Vector(p[3]) - Vector(p[2])).normalized(); n = Vector((-d.y, d.x)); t = Vector(p[3]); shape(rounded([tuple(t + n * .21), tuple(t - n * .21), tuple(t + d * .36)], .03), .18, .34, 'red', bevel=.03)
def league():
    global TURN; TURN = (-16, -10); turned([(.46, -.96), (.46, -.84), (.36, -.80), (.36, -.68), (.30, -.64)], 'dark', sharp=True); turned([(.26, -.66), (.12, -.56), (.09, -.42), (.15, -.34), (.10, -.28), (.24, -.20), (.46, .02), (.56, .34), (.60, .80), (.64, .84), (.64, .90), (.56, .90), (.50, .40), (.10, .0)], 'gold')
    for s in (-1, 1): pipe([(s * x, y, 0) for x, y in smooth([(.56, .70), (.78, .76), (.92, .62), (.90, .38), (.74, .14), (.44, .0)])], .062, 'gold')
    shape(rounded([(k * math.cos(math.radians(90 + 36 * i)), .36 + k * math.sin(math.radians(90 + 36 * i))) for i in range(10) for k in ((.24 if i % 2 == 0 else .10),)], .01), .54, .62, 'amber', bevel=.02)
def lens(sign):
    global TURN; TURN = (-8, -10); c = (-.20, .22); shape(ring(*c, .60), -.03, .02, 'glass', bevel=.01); pipe([(x, y, 0) for x, y in ring(*c, .62)], .105, 'steel', True); pipe([(.27, -.25, 0), (.40, -.38, 0)], .10, 'steel'); pipe([(.44, -.42, 0), (.80, -.78, 0)], .155, 'dark'); m = 'green' if sign == '+' else 'red'
    o = rounded(rect(c[0] - .36, c[0] + .36, c[1] - .105, c[1] + .105), .03); shape(o, .02, .14, m, bevel=.03)
    if sign == '+': shape(rounded(rect(c[0] - .105, c[0] + .105, c[1] - .36, c[1] + .36), .03), .02, .141, m, bevel=.03)
def copy():
    global TURN; TURN = (-12, -14); shape(rounded(rect(-.92, .40, -.48, .92), .05), -.20, -.13, 'plan2', bevel=.02); [shape(rect(-.76, .24, y - .03, y + .03), -.14, -.12, 'pale', bevel=.004) for y in (.72, .54)]
    shape(rounded(rect(-.46, .92, -.92, .50), .05), .10, .18, 'plan', bevel=.02); c = (.84, -.84); A = lambda r, a: (c[0] + r * math.cos(math.radians(a)), c[1] + r * math.sin(math.radians(a)))
    for i in range(6): a = 96 + 15.6 * i; d = 2.9; shape([A(.52, a - d * 1.5), A(1.18, a - d * .75), A(1.18, a + d * .75), A(.52, a + d * 1.5)], .17, .205, 'sky', bevel=.004)
    for r in (.70, 1.00): shape(ring(*c, r + .045, 30, 90, 180) + ring(*c, r - .045, 30, 90, 180)[::-1], .18, .24, 'white', bevel=.012)
def undo():
    a = (-62, 158); o = ring(0, -.04, .80, 48, *a) + ring(0, -.04, .46, 48, a[1], a[0] + .001) if False else ring(0, -.04, .80, 48, *a) + ring(0, -.04, .46, 48, *a)[::-1]; shape(o, -.14, .14, 'orange', bevel=.05)
    p = lambda r, w: (r * math.cos(math.radians(w)), -.04 + r * math.sin(math.radians(w))); shape(rounded([p(1.02, 156), p(.24, 156), p(.74, 219)], .05), -.14, .141, 'orange', bevel=.05)
def wave(cx, r, w, a, m, z0=-.13, z1=.13): shape(rounded(ring(cx, 0, r + w / 2, 26, -a, a) + ring(cx, 0, r - w / 2, 26, -a, a)[::-1], .045, 4), z0, z1, m, bevel=.045)
def sound():                                         # flat and cut like the cog wheel
    global TURN; TURN = (-12, -14); shape(rounded([(-.90, -.28), (-.52, -.28), (.02, -.78), (.02, .78), (-.52, .28), (-.90, .28)], .045, 4), -.15, .15, 'steel', bevel=.05); shape(rounded(rect(-.90, -.60, -.28, .28), .045, 4), -.16, .17, 'iron', bevel=.05); [wave(.06, r, .155, 42, 'iron') for r in (.40, .76)]
def news():
    global TURN; TURN = (-14, -14); shape(rounded(rect(-.90, .56, -.80, .94), .04), -.16, -.10, 'pale', bevel=.015); shape(rounded(rect(-.68, .84, -.94, .82), .04), .0, .07, 'paper', bevel=.015); z = (.065, .085)
    shape(rect(-.56, .72, .50, .70), *z, 'ink', bevel=.004); shape(rect(-.56, .06, -.14, .36), *z, 'blue', bevel=.004); mesh([(-.56, -.14, .088), (.06, -.14, .088), (-.10, .10, .088), (-.24, -.02, .088), (-.40, .16, .088)], [(0, 1, 2, 3, 4)], 'plan2')
    for y in (.30, .11, -.08): shape(rect(.18, .72, y - .045, y + .045), *z, 'ink', bevel=.004)
    for y in (-.34, -.53, -.72): shape(rect(-.56, .72 - .4 * (y < -.7), y - .045, y + .045), *z, 'pale', bevel=.004)
def help_():
    shape(ring(0, 0, .95), -.16, .10, 'white', bevel=.07); shape(ring(0, 0, .82), .02, .15, 'blue', bevel=.05); c = bpy.data.curves.new('t', 'FONT'); c.body = '?'; c.font = bpy.data.fonts.load('/usr/share/fonts/truetype/dejavu/DejaVuSans-Bold.ttf'); c.size = 1.72; c.extrude = .045; c.bevel_depth = .022; c.offset = .012; c.align_x = 'CENTER'; c.align_y = 'CENTER'
    o = link(bpy.data.objects.new('t', c), 'white'); o.location = (.02, .02, .20)
def ticket():
    global TURN; TURN = (-14, -12); a = math.radians(16); T = lambda pts: [(x * math.cos(a) - y * math.sin(a), x * math.sin(a) + y * math.cos(a)) for x, y in pts]
    o = [(-.96, -.54), (.96, -.54)] + ring(.96, 0, .17, 16, 270, 90) + [(.96, .54), (-.96, .54)] + ring(-.96, 0, .17, 16, 90, -90); shape(T(o), -.07, .07, 'cream', bevel=.02); shape(T(rect(-.94, .94, .30, .52)), .05, .088, 'red', bevel=.004)
    [shape(T(rect(.44, .50, y - .05, y + .05)), .06, .08, 'leather', bevel=.004) for y in (.16, -.02, -.20, -.38)]; [shape(T(rect(-.68, x, y - .055, y + .055)), .06, .085, 'ink', bevel=.004) for x, y in ((.28, .08), (.06, -.13), (.18, -.34))]

# ---- things of the game
def house(x0, x1, y0, y1, h, roof, wall, tile, along='x', rows=1, cols=2):
    box(x0, x1, y0, y1, 0, h, wall); e = .03
    if along == 'x': c = (y0 + y1) / 2; prism([(y0 - .001, h - .001), (y1 + .001, h - .001), (c, h + roof)], 'x', x0, x1, wall); [mesh([(x0 - e, y, h - .03 * 1), (x1 + e, y, h - .03), (x1 + e, c, h + roof + .02), (x0 - e, c, h + roof + .02)], [(0, 1, 2, 3)], tile).modifiers.new('s', 'SOLIDIFY').__setattr__('thickness', .03) for y in (y0 - e, y1 + e)]
    else: c = (x0 + x1) / 2; prism([(x0 - .001, h - .001), (x1 + .001, h - .001), (c, h + roof)], 'y', y0, y1, wall); [mesh([(x, y0 - e, h - .03), (x, y1 + e, h - .03), (c, y1 + e, h + roof + .02), (c, y0 - e, h + roof + .02)], [(0, 1, 2, 3)], tile).modifiers.new('s', 'SOLIDIFY').__setattr__('thickness', .03) for x in (x0 - e, x1 + e)]
    for r in range(rows):
        z = .07 + r * (h - .04) / rows; t = (h - .04) / rows * .52
        for i in range(cols): a = y0 + (y1 - y0) * (i + .5) / cols; w = (y1 - y0) / cols * .27; box(x1, x1 + .008, a - w, a + w, z, z + t, 'pane')
        for i in range(cols): a = x0 + (x1 - x0) * (i + .5) / cols; w = (x1 - x0) / cols * .27; box(a - w, a + w, y1, y1 + .008, z, z + t, 'pane')
def tree(x, y, s=1):
    turned([(.02 * s, 0), (.015 * s, .16 * s)], 'wood', (x, y, 0), 'z', 10); [ball((x + dx * s, y + dy * s, z * s), r * s, m, n=16) for dx, dy, z, r, m in ((0, 0, .26, .12, 'leaf'), (.05, .05, .22, .09, 'leaf2'), (-.05, .04, .30, .09, 'leaf2'), (.02, -.02, .36, .08, 'leaf'))]
def towns():
    house(.04, .46, .02, .42, .62, .20, 'ochre', 'tile2', 'y', 3); house(.50, .96, -.02, .36, .36, .22, 'mint', 'slate', 'x', 2); house(.06, .44, .52, .96, .34, .22, 'plaster', 'slate', 'y', 2); house(.54, .98, .50, .92, .26, .24, 'plaster', 'tile', 'y', 1); box(.62, .69, .60, .67, .38, .60, 'brick'); tree(.50, 1.02, .9)
def industries():                                    # without smoke: compose.py lays that over the icon
    box(.10, 1.02, .02, .98, 0, .30, 'brick2')
    for i in range(3):                               # the roof with its teeth: glass on one side
        y = .02 + .32 * i; prism([(y, .30), (y + .32, .30), (y + .32, .52)], 'x', .10, 1.02, 'brick2'); mesh([(.07, y - .01, .31), (1.05, y - .01, .31), (1.05, y + .33, .545), (.07, y + .33, .545)], [(0, 1, 2, 3)], 'slate').modifiers.new('s', 'SOLIDIFY').__setattr__('thickness', .02); box(.16, .96, y + .32, y + .326, .335, .50, 'pane')
    [box(1.02, 1.03, .10 + .30 * i, .28 + .30 * i, .08, .22, 'pane') for i in range(3)]; [box(.20 + .29 * i, .38 + .29 * i, .98, .99, .08, .22, 'pane') for i in range(2)]; box(.76, .94, .98, .992, 0, .20, 'iron')
    for x, y, h in ((-.04, .18, .96), (-.04, .60, .84)):
        turned([(.120, 0), (.088, h)], 'brick', (x, y, 0), 'z', 28); [turned([(.120 - .032 * (z / h) + .006, z), (.120 - .032 * ((z + .11) / h) + .006, z + .11)], 'white', (x, y, 0), 'z', 28) for z in (h - .28,)]; turned([(.102, h), (.102, h + .035)], 'dark', (x, y, 0), 'z', 28, True)
def hull(k, z0, z1, m, grow=0., rise=0.):            # a hull with its bow at x = +
    P = lambda s, w, z, up: [(x * s, y * w + (0 if y == 0 else math.copysign(grow, y)), z + (up * max(0, x / .8) ** 2)) for x, y in ((-.80, .10), (-.74, .17), (-.40, .20), (.20, .20), (.50, .15), (.70, .07), (.84, 0), (.70, -.07), (.50, -.15), (.20, -.20), (-.40, -.20), (-.74, -.17), (-.80, -.10))]
    a, b = P(*k[0], z0, 0 if z0 <= .1 else rise * .5), P(*k[1], z1, rise); n = len(a); mesh(a + b, [tuple(range(n))[::-1], tuple(range(n, 2 * n))] + [(i, (i + 1) % n, n + (i + 1) % n, n + i) for i in range(n)], m)
def ship(water=True):
    if water: hull(((1.03, 1.0), (1.03, 1.0)), -.012, -.006, 'foam', .05); hull(((1.12, 1.1), (1.12, 1.1)), -.03, -.02, 'water', .13)
    hull(((.95, .90), (.96, .94)), 0, .07, 'red'); hull(((.96, .94), (1.0, 1.0)), .07, .20, 'navy', 0, .07); hull(((1.0, .99), (1.006, 1.0)), .20, .222, 'white', .004, .07)
    box(-.62, .30, -.145, .145, .19, .33, 'white', .01); box(-.50, .20, -.12, .12, .33, .43, 'white', .01); box(.02, .17, -.125, .125, .43, .53, 'white', .01); box(.168, .176, -.11, .11, .465, .515, 'pane'); [box(-.56, .24, s * .146 - .003, s * .146 + .003, .245, .29, 'pane') for s in (-1, 1)]; [box(-.44, .14, s * .121 - .003, s * .121 + .003, .36, .40, 'pane') for s in (-1, 1)]; box(.30, .306, -.10, .10, .245, .29, 'pane')
    turned([(.085, .43), (.075, .70)], 'red', (-.22, 0, 0), 'z', 24, True); turned([(.077, .70), (.075, .755)], 'dark', (-.22, 0, 0), 'z', 24, True); pipe([(.56, 0, .24), (.56, 0, .56)], .012, 'white'); pipe([(-.68, 0, .20), (-.68, 0, .46)], .010, 'white')
def company():
    box(.04, 1.0, .04, 1.0, 0, .17, 'white', .01); [box(1.0, 1.007, .10 + .22 * i, .27 + .22 * i, .035, .13, 'front') for i in range(4)]; [box(.10 + .22 * i, .27 + .22 * i, 1.0, 1.007, .035, .13, 'front') for i in range(4)]
    box(.20, .82, .20, .82, .17, 1.06, 'front'); [box(.185, .835, .185, .835, .17 + .148 * i, .222 + .148 * i, 'white') for i in range(7)]; [box(a - .012, a + .012, b - .012, b + .012, .17, 1.10, 'white') for a in (.20, .82) for b in (.20, .82)]
    box(.40, .62, .40, .62, 1.10, 1.17, 'steel'); pipe([(.51, .51, 1.17), (.51, .51, 1.52)], .014, 'iron'); mesh([(.51, .51, 1.33), (.51, .51, 1.52), (.28, .60, 1.50), (.28, .60, 1.31)], [(0, 1, 2, 3)], 'red').modifiers.new('s', 'SOLIDIFY').__setattr__('thickness', .02)
    turned([(.17, 0), (.17, .03)], 'white', (.51, .83, .69), 'y', 32, True); turned([(.140, .03), (.140, .045)], 'amber', (.51, .83, .69), 'y', 32, True)
def drive(x, y, r, m='wheel', out=1):                # a tyre of steel, the wheel in it, a hub
    turned([(r, -.026), (r, .026)], 'tyre', (x, y, r), 'y', 40, True); turned([(r * .84, .0), (r * .84, out * .034)], m, (x, y, r), 'y', 40, True); turned([(r * .24, .0), (r * .24, out * .046)], 'coal2', (x, y, r), 'y', 20, True)
def roof(x0, x1, w, z, h, m, n=14): prism([(-w + 2 * w * i / n, z + h * math.sin(math.pi * i / n) ** .8) for i in range(n + 1)] + [(w, z - .02), (-w, z - .02)], 'x', x0, x1, m)
def engine():                                        # a steam engine, heading to the lower left like the other vehicles. Few and large shapes: round front, tall chimney, long boiler, cab, large wheels with their rod
    body = dome = 'bottle'; line = edge = 'brass'; bands = (.565,)
    for x in (-.40, .02, .44): [drive(x, s * .19, .185, out=s) for s in (-1, 1)]
    [drive(.84, s * .17, .10, out=s) for s in (-1, 1)]; [drive(-.80, s * .17, .115, out=s) for s in (-1, 1)]
    box(-1.0, .98, -.13, .13, .14, .30, 'coal'); [box(-.44, .48, s * .240 - .014, s * .240 + .014, .150, .200, 'tyre', .006) for s in (-1, 1)]; [turned([(.085, -.15), (.085, .15)], 'coal2', (.80, s * .235, .235), 'x', 28, True) for s in (-1, 1)]; [box(.44, .66, s * .243 - .010, s * .243 + .010, .19, .235, 'tyre') for s in (-1, 1)]
    box(-1.0, 1.0, -.25, .25, .375, .41, 'coal', .006); [box(-1.0, 1.0, s * .2525 - .004, s * .2525 + .004, .374, .411, edge) for s in (-1, 1)]
    turned([(.205, -.55), (.205, .58)], body, (0, 0, .625), 'x', 48, True); [turned([(.211, x), (.211, x + .026)], line, (0, 0, .625), 'x', 48, True) for x in bands]
    turned([(.210, .585), (.210, .93), (.19, .955)], 'coal', (0, 0, .625), 'x', 48, True); turned([(.165, .955), (.150, .975), (.02, .985)], 'coal2', (0, 0, .625), 'x', 40, True); turned([(.035, .98), (.035, 1.01)], line, (0, 0, .625), 'x', 20, True)
    turned([(.100, .80), (.076, .87), (.082, 1.12), (.128, 1.16), (.128, 1.22)], 'coal', (.77, 0, 0), 'z', 32, True); turned([(.094, 1.216), (.094, 1.222)], 'soot', (.77, 0, 0), 'z', 28, True)
    turned([(.115, .80), (.115, .885), (.090, .935), (.045, .962), (.004, .968)], dome, (.36, 0, 0), 'z', 32); turned([(.095, .80), (.095, .865), (.070, .90), (.004, .915)], body, (.02, 0, 0), 'z', 32)
    box(-1.0, -.52, -.255, .255, .41, .93, body, .012); roof(-1.07, -.45, .315, .93, .075, 'coal2'); [box(-.90, -.64, s * .2565 - .004, s * .2565 + .004, .64, .85, 'pane') for s in (-1, 1)]; [box(-.519, -.512, y - .062, y + .062, .74, .87, 'pane') for y in (-.155, .155)]; [box(-.96, -.56, s * .2565 - .003, s * .2565 + .003, .50, .525, line) for s in (-1, 1)]
    box(.98, 1.05, -.29, .29, .19, .325, 'wheel', .010); [turned([(.032, 0), (.032, .055), (.062, .058), (.062, .080)], 'tyre', (1.05, s * .185, .258), 'x', 24, True) for s in (-1, 1)]
    [turned([(.050, 0), (.050, .035)], 'lit', (1.0, y, z), 'x', 24, True) for y, z in ((-.20, .455), (.20, .455), (0, .865))]; [turned([(.060, -.03), (.060, .012)], 'coal', (1.0, y, z), 'x', 24, True) for y, z in ((-.20, .455), (.20, .455), (0, .865))]; box(.90, .99, -.03, .03, .80, .84, 'coal')
def plane():
    prof = [(.004, .84), (.040, .82), (.080, .76), (.112, .66), (.128, .52), (.130, .30), (.130, -.34), (.112, -.52), (.078, -.70), (.040, -.86), (.014, -.92)]; k = lambda x: .34 + (.06 * max(0, (-x - .3) / .6))
    n = 32; v = [(h, r * math.cos(2 * math.pi * j / n), k(h) + r * math.sin(2 * math.pi * j / n)) for r, h in prof for j in range(n)]; mesh(v, [(i * n + j, i * n + (j + 1) % n, (i + 1) * n + (j + 1) % n, (i + 1) * n + j) for i in range(len(prof) - 1) for j in range(n)] + [tuple(range(n)), tuple(range((len(prof) - 1) * n, len(prof) * n))], 'white', True)
    def wing(p, z, t, m): mesh([(x, y, z + dz + s) for s in (0, t) for x, y, dz in p], [(3, 2, 1, 0), (4, 5, 6, 7), (0, 1, 5, 4), (1, 2, 6, 5), (2, 3, 7, 6), (3, 0, 4, 7)], m)
    for s in (-1, 1):
        wing([(.30, s * .06, 0), (-.12, s * .80, .08), (-.32, s * .80, .08), (-.20, s * .06, 0)], .27, .034, 'white'); wing([(-.66, s * .03, 0), (-.84, s * .36, .04), (-.96, s * .36, .04), (-.89, s * .03, 0)], .395, .022, 'blue')
        turned([(.04, .27), (.074, .25), (.080, .12), (.056, -.04)], 'blue', (.03, s * .36, .225), 'x', 20, True); wing([(.016, s * .56, .055), (-.12, s * .80, .081), (-.32, s * .80, .081), (-.282, s * .56, .055)], .2705, .036, 'blue')
    box(-.50, .60, .1285, .1315, .345, .385, 'pane'); mesh([(x, y, z) for y in (-.018, .018) for x, z in ((-.50, .44), (-.78, .80), (-.96, .80), (-.88, .43))], [(0, 1, 2, 3), (7, 6, 5, 4), (0, 4, 5, 1), (1, 5, 6, 2), (2, 6, 7, 3), (3, 7, 4, 0)], 'blue'); mesh([(.79, -.055, .375), (.79, .055, .375), (.68, .095, .425), (.68, -.095, .425)], [(0, 1, 2, 3)], 'dark')
# A track along x. TRACK is the version: what lies under the wood and how wide it is beside it, wood, side and top of the rails, half the width of a sleeper and of a rail, height of a rail, sleepers for every five of the first drawing
TRACK = os.environ.get('TRACK', '1')
TRACKS = {'1': (None, 0, 'wood-a', 'steel-side', 'steel-top', .054, .046, .090, 5), '2': (None, 0, 'wood-d', 'iron-side', 'iron-top', .076, .056, .100, 4),
          '3': ('gravel-dark', .05, 'wood-a', 'steel-side', 'steel-top', .058, .044, .085, 5), '4': ('gravel-dark', .05, 'wood-c', 'rust-side', 'rust-top', .058, .046, .085, 5)}
def way(x0, x1, y=0, w=.34, n=5, z=0, gauge=.54, bed=True, only=None, over=.03, thin=1, deep=.045):
    under, more, wood, side, top, sw, rw, rh, five = TRACKS[TRACK]; n = max(2, round(n * five / 5)); step = (x1 - x0) / n; sw, rw, rh = sw * thin, rw * thin, rh * thin
    if under and bed: box(x0, x1, y - w - more, y + w + more, z - .10, z, under, .02)
    for x in (x0 + step * (i + .5) for i in range(n)):
        if only is None or only(x): box(x - sw, x + sw, y - w, y + w, z - (.01 if under or not bed else deep), z + .035, wood, .010)
    for k in (-1, 1):
        c = y + k * gauge * w; box(x0 - over, x1 + over, c - rw, c + rw, z + .035, z + .035 + rh, side, .006); box(x0 - over + .004, x1 + over - .004, c - rw * .72, c + rw * .72, z + .034 + rh, z + .043 + rh, top)
def under_track(): return TRACKS[TRACK][0] or 'stone2'
def tram_rail(x0, x1, y, z=.012): box(x0, x1, y - .042, y + .042, z - .02, z + .010, 'dark'); box(x0, x1, y - .024, y + .024, z, z + .024, 'steel-top')      # steel in its groove in the street
def ground(strips, deep=.30):                        # a piece of land cut out, one tile large: (from, to, height, material) across it
    for a, b, z, m in strips:
        box(0, 1, a, b, -deep, z - .02 if m in ('grass',) else z - .012, 'soil' if m != 'water' else 'water'); box(0, 1, a, b, z - .02, z, m)
def waterways():                                     # a canal between two walls of stone; a ship on it would be too small to see
    ground(((-.06, .07, 0, 'grass'), (.93, 1.06, 0, 'grass'))); [box(0, 1, a, b, -.30, .03, 'stone', .008) for a, b in ((.07, .14), (.86, .93))]; box(0, 1, .14, .86, -.30, -.06, 'deep')
    for x, y, l in ((.16, .30, .26), (.56, .44, .28), (.18, .58, .24), (.60, .72, .26)): pipe([(x + l * t / 12, y + .028 * math.sin(2 * math.pi * t / 6), -.054) for t in range(13)], .015, 'wave')
def rail():
    u = TRACKS[TRACK][0]; ground(((0, .12, 0, 'grass'), (.12, .88, .010, u), (.88, 1, 0, 'grass')) if u else ((0, 1, 0, 'grass'),)); way(0, 1, .5, .33, 5, .010 if u else .005, bed=False, over=0)
def road():
    ground(((0, .07, 0, 'grass'), (.07, .13, .035, 'curb'), (.13, .87, .01, 'asphalt'), (.87, .93, .035, 'curb'), (.93, 1, 0, 'grass'))); [box(x, x + .22, .46, .54, .01, .014, 'line') for x in (.03, .39, .75)]; [box(0, 1, y - .018, y + .018, .01, .014, 'line') for y in (.20, .80)]
def street():                                        # with the rails of a tramway
    ground(((0, .10, .03, 'paving'), (.10, .14, .035, 'curb'), (.14, .86, .01, 'asphalt'), (.86, .90, .035, 'curb'), (.90, 1, .03, 'paving'))); box(0, 1, .30, .70, .01, .016, 'paving'); [tram_rail(0, 1, y, .016) for y in (.38, .62)]
def tramcar(x0, x1, y=.5, w=.20, z=.05):              # plain and bold, because it is small in the end: red below, cream above, one band of windows
    box(x0 + .05, x1 - .05, y - w + .03, y + w - .03, z - .03, z + .04, 'dark'); box(x0, x1, y - w, y + w, z + .03, z + .21, 'red', .035); box(x0, x1, y - w, y + w, z + .20, z + .47, 'cream2', .035); box(x0 + .02, x1 - .02, y - w + .02, y + w - .02, z + .46, z + .52, 'iron', .02)
    n = 5; d = (x1 - x0 - .08) / n; [box(x0 + .04 + d * i + .018, x0 + .04 + d * (i + 1) - .018, y + w - .004, y + w + .006, z + .245, z + .415, 'pane') for i in range(n)]; box(x1 - .004, x1 + .006, y - w + .035, y + w - .035, z + .235, z + .425, 'pane'); [box(x1 - .004, x1 + .014, y + k * .115 - .035, y + k * .115 + .035, z + .09, z + .15, 'glow') for k in (-1, 1)]
    c = (x0 + x1) / 2; [pipe([(c - k * .15, y, z + .52), (c + k * .07, y, z + .64), (c - k * .09, y, z + .75)], .020, 'wire') for k in (-1, 1)]; pipe([(c, y - .16, z + .76), (c, y + .16, z + .76)], .024, 'wire')
def tramway(): street(); tramcar(.0, 1.0)
def land():
    ground(((0, 1, 0, 'grass'),)); f = [(x / 16, y / 16) for y in range(17) for x in range(17)]; mesh([(x, y, .002 + .20 * max(0, math.sin(math.pi * x) * math.sin(math.pi * y)) ** 1.5) for x, y in f], [(i + 17 * j, i + 1 + 17 * j, i + 18 + 17 * j, i + 17 + 17 * j) for i in range(16) for j in range(16)], 'grass', True)
def airport():
    ground(((-.05, .30, 0, 'grass'), (.30, 1.05, .01, 'asphalt'))); [box(.66, .96, .37 + .13 * i, .44 + .13 * i, .01, .016, 'line') for i in range(5)]; [box(x, x + .20, .63, .70, .01, .016, 'line') for x in (.04, .36)]
    x, y = .36, .22; T = lambda prof, m, n=8, turn=0: turned(prof, m, (x, y, 0), 'z', n, n == 8)
    box(x - .24, x + .24, y - .17, y + .17, 0, .17, 'white', .01); [box(x - .20 + .11 * i, x - .13 + .11 * i, y + .17, y + .176, .045, .125, 'front') for i in range(4)]; [box(x + .24, x + .246, y - .13 + .11 * i, y - .06 + .11 * i, .045, .125, 'front') for i in range(3)]
    T([(.150, .16), (.130, .52)], 'white', 24); T([(.156, .27), (.149, .40)], 'red', 24); T([(.14, .50), (.30, .58), (.30, .63)], 'white'); T([(.275, .63), (.415, .99)], 'navy'); T([(.43, .99), (.43, 1.03)], 'white'); T([(.40, 1.03), (.30, 1.10)], 'iron'); pipe([(x, y, 1.06), (x, y, 1.26)], .026, 'red')
    [pipe([(x + .282 * math.cos(k), y + .282 * math.sin(k), .63), (x + .422 * math.cos(k), y + .422 * math.sin(k), .99)], .017, 'white') for k in (math.pi / 4 * i for i in range(8))]
def slab(pts, z0, z1, m, bevel=0):                   # an outline on the ground, as thick as z1 - z0
    k = len(pts); return mesh([(x, y, z) for z in (z0, z1) for x, y in pts], [tuple(range(k))[::-1], tuple(range(k, 2 * k))] + [(i, (i + 1) % k, k + (i + 1) % k, k + i) for i in range(k)], m, bevel=bevel)
def fir(x, y, z, k):
    turned([(.035 * k, z), (.03 * k, z + .14 * k)], 'wood', (x, y, 0), 'z', 12); [turned([(r * k, z + a * k), (.012 * k, z + b * k)], m, (x, y, 0), 'z', 18) for r, a, b, m in ((.23, .10, .46, 'fir'), (.19, .30, .66, 'fir2'), (.14, .50, .86, 'fir'))]
def landscape():
    land(); fir(.26, .40, .10, 1.42); fir(.10, .74, .02, 1.05); turned([(.05, .06), (.04, .34)], 'wood', (.70, .64, 0), 'z', 12)
    [ball((.70 + dx, .64 + dy, z), r, m, n=20) for dx, dy, z, r, m in ((0, 0, .56, .25, 'leaf2'), (.13, .02, .47, .17, 'leaf2'), (-.02, .14, .48, .17, 'leaf2'), (-.06, .02, .74, .17, 'leaf2'), (.10, .10, .62, .15, 'leaf3'))]
def station():
    box(-.02, 1.02, .02, 1.02, -.06, 0, 'stone2'); box(.04, .96, .06, .40, 0, .34, 'plaster'); e = .03; c = .23
    prism([(.06, .339), (.40, .339), (c, .52)], 'x', .04, .96, 'plaster'); [mesh([(.01, y, .32), (.99, y, .32), (.99, c, .55), (.01, c, .55)], [(0, 1, 2, 3)], 'tile').modifiers.new('s', 'SOLIDIFY').__setattr__('thickness', .03) for y in (.02, .44)]
    box(.33, .67, .04, .46, 0, .56, 'ochre'); prism([(.33, .559), (.67, .559), (.50, .74)], 'y', .04, .46, 'ochre'); [mesh([(x, .00, .54), (x, .50, .54), (.50, .50, .775), (.50, .00, .775)], [(0, 1, 2, 3)], 'tile').modifiers.new('s', 'SOLIDIFY').__setattr__('thickness', .03) for x in (.29, .71)]
    global ROOT; keep = ROOT; ROOT = bpy.data.objects.new('clock', None); bpy.context.scene.collection.objects.link(ROOT); ROOT.parent = keep; turned([(.125, 0), (.125, .03)], 'dark', (0, 0, 0), 'y', 32, True); turned([(.100, .03), (.100, .036)], 'line', (0, 0, 0), 'y', 32, True); box(-.012, .012, .036, .044, 0, .080, 'dark'); box(-.060, .0, .036, .044, -.012, .012, 'dark'); ROOT.location = (.50, .46, .50); ROOT = keep
    box(.42, .58, .46, .468, 0, .26, 'leather'); [box(a, a + .10, .40, .407, .09, .25, 'pane') for a in (.09, .21, .69, .81)]; [box(.96, .967, a, a + .10, .09, .25, 'pane') for a in (.10, .26)]
    box(-.02, 1.02, .47, .66, 0, .07, 'curb'); box(-.02, 1.02, .625, .65, .07, .074, 'yellow'); box(-.02, 1.02, .66, 1.02, 0, .012, under_track()); way(-.02, 1.02, .84, .14, 7, .012, bed=False, over=0, thin=.52)

# ---- for the lists that open from the ribbon, and for the scenario editor
def leafy(x, y, k, z=0):
    turned([(.05 * k, z), (.04 * k, z + .30 * k)], 'wood', (x, y, 0), 'z', 12)
    [ball((x + dx * k, y + dy * k, z + h * k), r * k, m, n=20) for dx, dy, h, r, m in ((0, 0, .52, .25, 'leaf2'), (.13, .02, .43, .17, 'leaf2'), (-.02, .14, .44, .17, 'leaf2'), (-.06, .02, .70, .17, 'leaf2'), (.10, .10, .58, .15, 'leaf3'))]
def trees(): fir(.18, .50, 0, 1.30); leafy(.62, .30, 1.12); fir(.52, .84, 0, .86)
def sign():
    box(-.075, .075, -1.0, .10, -.075, .075, 'wood', .02); shape(rounded(rect(-.86, .86, -.06, .82), .08), -.10, .12, 'wood', bevel=.05); shape(rounded(rect(-.74, .74, .05, .71), .05), .12, .15, 'paper', bevel=.01)
    [box(-.56, x, y - .045, y + .045, .15, .165, 'ink') for x, y in ((.56, .53), (.40, .36), (.10, .19))]
def lighthouse():
    for x, y, r, m in ((.02, .06, .27, 'stone2'), (.20, -.16, .20, 'stone'), (-.14, .22, .18, 'stone'), (.24, .20, .17, 'stone2')): ball((x, y, .02), r, m, .62, 16)
    r = lambda z: .205 - .085 * z; [turned([(r(z), .10 + z), (r(z + .215), .10 + z + .215)], m, (0, 0, 0), 'z', 32, True) for z, m in ((0, 'white'), (.215, 'red'), (.43, 'white'), (.645, 'red'), (.86, 'white'))]
    turned([(.10, 1.16), (.20, 1.18), (.20, 1.23)], 'dark', (0, 0, 0), 'z', 32, True); turned([(.095, 1.23), (.095, 1.42)], 'yellow', (0, 0, 0), 'z', 24, True); [pipe([(.115 * math.cos(a), .115 * math.sin(a), 1.23), (.115 * math.cos(a), .115 * math.sin(a), 1.42)], .012, 'dark') for a in (math.pi / 3 * i for i in range(6))]
    turned([(.165, 1.42), (.02, 1.58)], 'red', (0, 0, 0), 'z', 32, True); ball((0, 0, 1.59), .035, 'dark')
def arcs(r0, r1, h, a0, a1, x0, x1, m): prism([(.5 + r * math.cos(math.radians(a)), h + r * math.sin(math.radians(a))) for r, aa in ((r0, (a0, (a0 + a1) / 2, a1)), (r1, (a1, (a0 + a1) / 2, a0))) for a in aa], 'x', x0, x1, m)
def portal(x, r=.30, h=.24, wall=.50, ring_m=('stone', 'stone2'), face='brick3', edge='stone', n=11, thick=.10, back=(-.30, -.06)):       # the front of a tunnel: a round wall, in it the ring of stones round the opening
    k = 24; [prism([(.5 + s * r, 0), (.5 + s * r, h), (.5 + s * wall, h), (.5 + s * wall, 0)][::s], 'x', x, x + thick, face) for s in (-1, 1)]; [arcs(r + .001, wall, h, 180 * i / k, 180 * (i + 1) / k, x, x + thick, face) for i in range(k)]
    if face.startswith('brick'):                     # the courses of the bricks, as fine light lines
        for z in [.06 * i + .03 for i in range(12)]:
            for s in (-1, 1):
                q = math.sqrt(max(0, (wall - .012) ** 2 - max(0, z - h) ** 2)); p = r + .09 if z <= h else math.sqrt(max(0, (r + .09) ** 2 - (z - h) ** 2)); q > p + .03 and box(x + thick, x + thick + .002, *sorted((.5 + s * p, .5 + s * q)), z - .004, z + .004, 'joint')
    for i in range(n): arcs(r - .004, r + .088, h, 180 * i / n + .8, 180 * (i + 1) / n - .8, x + .01, x + thick + (.045 if i == n // 2 else .028), ring_m[i % 2])
    for s in (-1, 1): [box(x + .01, x + thick + .028, *sorted((.5 + s * (r - .004), .5 + s * (r + .088))), z + .004, z + .116, ring_m[(j + (0 if s > 0 else 0)) % 2]) for j, z in enumerate((0, .12))]
    for i in range(k): arcs(wall - .004, wall + .045, h, 180 * i / k, 180 * (i + 1) / k, x - .02, x + thick + .035, edge)
    [box(x - .02, x + thick + .035, *sorted((.5 + s * (wall - .004), .5 + s * (wall + .045))), 0, h, edge) for s in (-1, 1)]
    prism([(.5 - r, 0), (.5 - r, h), *[(.5 - r * math.cos(math.pi * i / 16), h + r * math.sin(math.pi * i / 16)) for i in range(1, 16)], (.5 + r, h), (.5 + r, 0)], 'x', x + back[0], x + back[1], 'soot')
def hill(cx, cy, rx, ry, H, front, half, m='hill', n=56, p=.62, bumps=.010):      # a round hill; free where the front of the tunnel stands: beyond x = front, half as wide on each side
    rnd = random.Random(4); f = lambda x, y: H * max(0, 1 - ((x - cx) / rx) ** 2 - ((y - cy) / ry) ** 2) ** p; v = [(cx + rx * q * math.cos(a), cy + ry * q * math.sin(a)) for q in [math.sin(math.pi / 2 * i / n) for i in range(n + 1)] for a in (math.tau * j / 96 for j in range(96))]
    z = [f(x, y) for x, y in v]; v = [(x, y, h + (rnd.uniform(-bumps, bumps) if h > .06 else 0)) for (x, y), h in zip(v, z)]; free = lambda q: any(v[i][0] > front and abs(v[i][1] - cy) < half for i in q)
    mesh(v, [q for q in ((i * 96 + j, (i + 1) * 96 + j, (i + 1) * 96 + (j + 1) % 96, i * 96 + (j + 1) % 96) for i in range(n) for j in range(96)) if not free(q)], m, True)
def lawn(cx, cy, rx, ry, m='hill2', t=.045): slab([(cx + rx * math.cos(a), cy + ry * math.sin(a)) for a in (math.tau * i / 72 for i in range(72))], -t, 0, m, .02)
def vault(r=.30, h=.24, x0=.18, x1=.585):             # the vault inside, dark, so that nothing is seen through the hill
    [arcs(r - .002, r + .07, h, 180 * i / 16, 180 * (i + 1) / 16, x0, x1, 'inner') for i in range(16)]; [box(x0, x1, *sorted((.5 + s * (r - .002), .5 + s * (r + .07))), -.02, h + .01, 'inner') for s in (-1, 1)]
def tunnel(lane): lawn(.60, .5, .80, .70); hill(.14, .5, .70, .66, .90, .63, .47); portal(.56); lane(.68, 1.32); vault()        # a real arch in a round hill, no cut ground
def underground(): tunnel(lambda x0, x1: (box(.26, .70, .20, .80, -.045, .004, 'inside', .002), box(.68, x1, .24, .76, -.045, .004, 'gravel-grey', .012), way(.30, x1, .5, .30, 7, .0, bed=False, over=0)))      # the lane runs into the tunnel as far as its dark end
def switch(): [shape(rounded([(s * -.90, y - .15), (s * .20, y - .15), (s * .20, y - .40), (s * .92, y), (s * .20, y + .40), (s * .20, y + .15), (s * -.90, y + .15)], .05), -.14, .14, 'amber', bevel=.06) for s, y in ((1, .44), (-1, -.44))]

FRONT = {'pause': pause, 'forward': forward, 'options': options, 'save': save, 'map': map_, 'subsidies': subsidies, 'finances': finances, 'story': story, 'goal': goal, 'graphs': graphs, 'league': league, 'zoom-in': lambda: lens('+'), 'zoom-out': lambda: lens('-'),
         'copy': copy, 'undo': undo, 'sound': sound, 'news': news, 'help': help_, 'ticket': ticket, 'sign': sign, 'switch': switch}
GAME = {'towns': (towns, 1.95, (.50, .50, .34)), 'industries': (industries, 2.15, (.46, .46, .52)), 'ship': (ship, 2.15, (0, 0, .22)), 'plane': (plane, 2.35, (-.04, 0, .38)), 'engine': (engine, 2.35, (0, 0, .48)), 'company': (company, 2.20, (.51, .51, .60)), 'waterways': (waterways, 1.95, (.5, .5, -.06)),
        'rail': (rail, 1.75, (.5, .5, -.06)), 'road': (road, 1.75, (.5, .5, -.06)), 'tramway': (tramway, 1.95, (.5, .5, .10)), 'landscape': (landscape, 2.05, (.5, .5, .26)), 'airport': (airport, 2.00, (.5, .5, .46)), 'station': (station, 1.80, (.5, .5, .22)),
        'trees': (trees, 1.75, (.42, .54, .52)), 'object': (lighthouse, 1.85, (0, 0, .76)), 'underground': (underground, 2.25, (.52, .5, .34))}

HIGH = dict.fromkeys(('rail', 'road', 'tramway', 'waterways'), 42) | {'landscape': 34, 'airport': 20}      # these lie flat: seen from higher up than the game does, or little of them is left

# ---- the picture
def scene(name):
    global ROOT, TURN; bpy.ops.wm.read_factory_settings(use_empty=True); MATS.clear(); TURN = (-14, -16); s = bpy.context.scene; s.render.engine = 'CYCLES'; s.cycles.device = 'CPU'; s.cycles.use_denoising = False; s.cycles.samples = int(os.environ.get('SAMPLES', 64)); s.cycles.max_bounces = 4; s.cycles.seed = 5
    s.render.threads_mode = 'FIXED'; s.render.threads = int(os.environ.get('THREADS', 1)); s.render.resolution_x = s.render.resolution_y = R; s.render.film_transparent = True; s.view_settings.view_transform = 'Standard'; s.render.image_settings.file_format = 'PNG'; s.render.image_settings.color_mode = 'RGBA'
    ROOT = bpy.data.objects.new('root', None); s.collection.objects.link(ROOT); cam = bpy.data.objects.new('cam', bpy.data.cameras.new('cam')); s.collection.objects.link(cam); s.camera = cam; cam.data.type = 'ORTHO'; game = name in GAME
    sun = bpy.data.objects.new('sun', bpy.data.lights.new('sun', 'SUN')); s.collection.objects.link(sun); sun.data.color = (1, .97, .92)
    w = bpy.data.worlds.new('w'); s.world = w; w.use_nodes = True; n, l = w.node_tree.nodes, w.node_tree.links; bg = n['Background']; tc = n.new('ShaderNodeTexCoord'); sp = n.new('ShaderNodeSeparateXYZ'); l.new(tc.outputs['Generated'], sp.inputs[0]); r = n.new('ShaderNodeValToRGB'); e = r.color_ramp.elements
    mp = n.new('ShaderNodeMath'); mp.operation = 'MULTIPLY_ADD'; mp.inputs[1].default_value = .5; mp.inputs[2].default_value = .5; l.new(sp.outputs['Z' if game else 'Y'], mp.inputs[0]); l.new(mp.outputs[0], r.inputs[0]); e[0].color = (.20, .19, .18, 1); e[0].position = .30; e[1].color = (1, 1, 1, 1); e[1].position = .80; q = e.new(.52); q.color = (.50, .54, .60, 1); l.new(r.outputs[0], bg.inputs[0])
    if game:
        f, size, mid = GAME[name]; f(); cam.data.ortho_scale = size; up = math.radians(HIGH.get(name, 30)); cam.rotation_euler = (math.pi / 2 - up, 0, math.radians(135)); d = Vector((-math.cos(up) / math.sqrt(2), -math.cos(up) / math.sqrt(2), -math.sin(up))); cam.location = Vector(mid) - d * 20
        sun.rotation_euler = Vector((.20, .72, .74)).to_track_quat('Z', 'Y').to_euler(); sun.data.energy = 2.6; sun.data.angle = math.radians(3); bg.inputs[1].default_value = .80
    else:
        FRONT[name](); ROOT.rotation_euler = (math.radians(-TURN[0] * -1), math.radians(TURN[1]), 0); cam.data.ortho_scale = 2.5; cam.location = (0, 0, 20); sun.rotation_euler = Vector((-.50, .62, .62)).to_track_quat('Z', 'Y').to_euler(); sun.data.energy = 1.8; sun.data.angle = math.radians(9); bg.inputs[1].default_value = .74
    return s
if __name__ == '__main__':
    a = sys.argv[sys.argv.index('--') + 1:]; os.makedirs(a[0], exist_ok=True); part, parts = (int(q) for q in os.environ.get('PART', '0/1').split('/')); todo = [n for n in (*GAME, *FRONT) if len(a) < 2 or n in a[1:]]
    for name in todo[part::parts]: s = scene(name); s.render.filepath = os.path.join(a[0], name + '.png'); bpy.ops.render.render(write_still=True); print('DONE', name, flush=True)

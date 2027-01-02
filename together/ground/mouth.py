"""The mouth of a tunnel: only its masonry, without the hill around it. In an excavation a railway has a straight wall with the vault behind it; on the surface the wall has round shoulders, and goes on to the next mouth.

    blender -b -P mouth.py -- <folder> [0 1 2 3]          KIND=road: the concrete tube of a road instead of the stone mouth of a railway; TUBE=0: only the wall, without the vault behind it; HILL=1: the mouth on the surface, in the bank of hill.py, which the program paints, and then ROW=<0..3>: what stands beside it, see there; SAMPLES=64 is enough for a look

One square is one unit, x to the lower left, y to the lower right, 256 points to a square. The directions are those of the game: 0 the tunnel goes to the upper right, 1 lower right, 2 lower left, 3 upper left.
Writes <d>-under.png, which lies below a train, and <d>-over.png, which covers it. The top corner of the square, on the level of the track, is at OX, OY. The sizes are those of the mouths of the CZTR rails and roads.
The light comes from the right, as on the houses of the towns.
"""
import bpy, math, os, sys
HERE = os.path.dirname(os.path.abspath(__file__)); CODE = os.path.dirname(HERE)
sys.path[:0] = [HERE, os.path.join(CODE, 'rendered'), os.path.join(CODE, 'airports')]
import headquarters as h, buildings as b, hill as form
import numpy as np
from buildings import obj
W, H, OX, OY = 384, 224, 224, 88; h.W, h.H = W, H
HILL, ROW = os.environ.get('HILL', '0') != '0', int(os.environ.get('ROW', 0)); TUBE = os.environ.get('TUBE', '1') != '0' and not HILL; ROAD = os.environ.get('KIND', 'rail') == 'road'; SHADOW = .80
XW, T, Y0, Y1, TOP = .570, .060, .130, .870, .490                                 # the wall: its front, its thickness, from where to where, its height without the coping
R, SPRING, C = .158, .232, .5                                                      # the arch: half its width, where it begins to bend, its middle
if ROAD: XW, R, SPRING = .600, .290, .130
OUT = R + .050                                                                     # the vault from outside
MORTAR, COURSE, LONG = .0026, .0225, .047

def stone(name, col, how, course=COURSE, long=LONG, rough=.045, dark=.62, glow=0.):
    """Squared stones in courses. how: 'flat' takes the plane from the direction a face looks to, 'arch' runs around the arch, 'vault' runs along the tunnel."""
    def build(n, l):
        M = lambda *a, **k: h.math_(n, l, *a, **k)
        tc = n.new('ShaderNodeTexCoord'); sp = n.new('ShaderNodeSeparateXYZ'); l.new(tc.outputs['Object'], sp.inputs[0]); x, y, z = sp.outputs
        ge = n.new('ShaderNodeNewGeometry'); tr = n.new('ShaderNodeVectorTransform'); tr.vector_type = 'NORMAL'; tr.convert_from, tr.convert_to = 'WORLD', 'OBJECT'; l.new(ge.outputs['True Normal'], tr.inputs[0]); ns = n.new('ShaderNodeSeparateXYZ'); l.new(tr.outputs[0], ns.inputs[0])
        if how == 'flat':
            fx = M('GREATER_THAN', M('ABSOLUTE', ns.outputs[0]), .7); fz = M('GREATER_THAN', M('ABSOLUTE', ns.outputs[2]), .35)
            u = M('ADD', M('MULTIPLY', y, fx), M('MULTIPLY', x, M('SUBTRACT', 1, fx))); v = M('ADD', M('MULTIPLY', z, M('SUBTRACT', 1, fz)), M('MULTIPLY', M('ADD', y, .007), fz))
        else:
            a = M('ARCTAN2', M('SUBTRACT', y, C), M('MAXIMUM', M('SUBTRACT', z, SPRING), .0001)); round_ = M('ADD', M('MULTIPLY', a, OUT), M('MULTIPLY', M('SIGN', M('SUBTRACT', y, C)), M('MAXIMUM', M('SUBTRACT', SPRING, z), 0)))
            d = M('SQRT', M('ADD', M('POWER', M('SUBTRACT', y, C), 2), M('POWER', M('MAXIMUM', M('SUBTRACT', z, SPRING), 0), 2)))
            u, v = (d, round_) if how == 'arch' else (x, round_)
        cv = n.new('ShaderNodeCombineXYZ'); l.new(u, cv.inputs[0]); l.new(v, cv.inputs[1])
        wob = n.new('ShaderNodeTexNoise'); wob.inputs['Scale'].default_value = 26; wob.inputs['Detail'].default_value = 3; l.new(tc.outputs['Object'], wob.inputs['Vector']); mv = n.new('ShaderNodeVectorMath'); mv.operation = 'MULTIPLY_ADD'; l.new(wob.outputs['Color'], mv.inputs[0]); mv.inputs[1].default_value = (.006, .006, 0); l.new(cv.outputs[0], mv.inputs[2])
        br = n.new('ShaderNodeTexBrick'); br.offset = .5; br.inputs['Scale'].default_value = 1; br.inputs['Brick Width'].default_value = long; br.inputs['Row Height'].default_value = course; br.inputs['Mortar Size'].default_value = MORTAR; br.inputs['Mortar Smooth'].default_value = .6; br.inputs['Bias'].default_value = 0
        br.inputs['Color1'].default_value = (.74, .74, .74, 1); br.inputs['Color2'].default_value = (1.10, 1.10, 1.10, 1); br.inputs['Mortar'].default_value = (dark,) * 3 + (1,); l.new(mv.outputs[0], br.inputs['Vector'])
        big = n.new('ShaderNodeTexNoise'); big.inputs['Scale'].default_value = 7; big.inputs['Detail'].default_value = 5; l.new(tc.outputs['Object'], big.inputs['Vector']); fine = n.new('ShaderNodeTexNoise'); fine.inputs['Scale'].default_value = 85; fine.inputs['Detail'].default_value = 4; l.new(tc.outputs['Object'], fine.inputs['Vector'])
        sh = M('MULTIPLY', M('ADD', .62, M('MULTIPLY', big.outputs['Fac'], .76)), M('ADD', .70, M('MULTIPLY', fine.outputs['Fac'], .60))); sh = M('MULTIPLY', sh, M('ADD', .66, M('MULTIPLY', M('MINIMUM', M('DIVIDE', z, .16), 1), .34)))        # damp at the foot
        rgb = n.new('ShaderNodeVectorMath'); rgb.operation = 'MULTIPLY'; l.new(br.outputs['Color'], rgb.inputs[0]); rgb.inputs[1].default_value = h.lin(col)[:3]; sc = n.new('ShaderNodeVectorMath'); sc.operation = 'SCALE'; l.new(rgb.outputs[0], sc.inputs[0]); l.new(sh, sc.inputs['Scale'])
        p = n.new('ShaderNodeBsdfPrincipled'); p.inputs['Roughness'].default_value = .93; p.inputs['Specular IOR Level'].default_value = .2; l.new(sc.outputs[0], p.inputs['Base Color'])
        ht = M('ADD', M('MULTIPLY', M('SUBTRACT', 1, br.outputs['Fac']), .006), M('MULTIPLY', fine.outputs['Fac'], rough * .1)); p.inputs['Emission Strength'].default_value = glow; l.new(sc.outputs[0], p.inputs['Emission Color']); bp = n.new('ShaderNodeBump'); bp.inputs['Strength'].default_value = .9; bp.inputs['Distance'].default_value = 1; l.new(ht, bp.inputs['Height']); l.new(bp.outputs[0], p.inputs['Normal']); return p
    return h.nodes('mouth-' + name, build)
WALL = lambda: stone('wall', (150, 133, 108), 'flat'); RING = lambda: stone('ring', (162, 143, 115), 'arch', .026, .200); VAULT = lambda: stone('vault', (141, 123, 98), 'vault', .026, .060); CAP = lambda: stone('cap', (206, 187, 152), 'flat', .150, .150, .03, .9); INSIDE = lambda: stone('inside', (158, 140, 116), 'vault', glow=.085)

def arch(r, n=28, foot=0.):                            # the outline of the opening from the left foot over the crown to the right one, in (y, z)
    return [(C - r, foot)] + [(C - r * math.cos(math.pi * i / n), SPRING + r * math.sin(math.pi * i / n)) for i in range(n + 1)] + [(C + r, foot)]
def strip(a, c, xa, xc, m, smooth=True):              # a band between two outlines, each in its own plane
    k = len(a); v = [(xa, y, z) for y, z in a] + [(xc, y, z) for y, z in c]; return obj(v, [(i, i + 1, k + i + 1, k + i) for i in range(k - 1)], m, smooth=smooth)
def only_hides(o): o.is_holdout = True; o.visible_shadow = o.visible_diffuse = o.visible_glossy = False      # it is not seen itself, and throws no shadow
def slab(pts, x0, x1, m):                              # a flat piece of wall, given in (y, z)
    k = len(pts); v = [(x, y, z) for x in (x0, x1) for y, z in pts]; return obj(v, [tuple(range(k - 1, -1, -1)), tuple(range(k, 2 * k))] + [(i, (i + 1) % k, k + (i + 1) % k, k + i) for i in range(k)], m)

def outside(near, xa, xc, m, r=None):                  # the vault from outside: only what the eye can see of it, or its far side would be seen from within
    q = arch(r or OUT); k = int(len(q) * .27); q = q[k:] if near == 'b' else q[:-k]; b.on('over'); strip(q, q, xa, xc, m)
def tube(near, front):                                 # the mouth of a road: a tube of concrete with a collar, and two low walls
    wall = lambda: b.mat('m-concrete', (200, 188, 164), .9, dirt=.34, dirt_size=7, grime=.20); dark = lambda: b.mat('m-inside', (146, 138, 120), .95, dirt=.3, glow=.045); light = lambda: b.mat('m-collar', (222, 212, 188), .9, dirt=.26, dirt_size=9, grime=.14)
    x1 = XW + .045; B = OUT + .030; b.on('under'); strip(arch(R), arch(R), .37 if HILL else 0., x1, dark()); HILL or outside(near, XW, 0., wall()); outside(near, x1, XW, light(), B)
    if HILL and front: b.on('under'); o = arch(R); obj([(.37, *p) for p in o], [tuple(range(len(o)))], b.mat('black', (7, 7, 7), 1.))
    for x, inner, outer, m in ((x1, R, B, light), (XW, OUT, B, light), (0., R, OUT, wall))[:2 if HILL else 3]:
        g = list(zip(arch(inner), arch(outer)))
        for i, ((p, q), (p2, q2)) in enumerate(zip(g, g[1:])):
            s = 'a' if i < len(g) // 2 else 'b'; over = s == near or min(p[1], p2[1]) >= SPRING + R * .55; face = lambda: obj([(x, *p), (x, *q), (x, *q2), (x, *p2)], [(0, 1, 2, 3)], m()); b.on('over' if over else 'under'); face()
            if ROW and not over: b.on('over'); only_hides(face())                         # the wall stands behind it
    if ROW:
        road_wall(near, wall, light); q = arch(R); k = len(q) // 2; b.on('over')
        for p, p2 in list(zip(q, q[1:]))[k if near == 'a' else 0:None if near == 'a' else k]:
            if min(p[1], p2[1]) < SPRING + R * .55: only_hides(strip([p, p2], [p, p2], .37, x1, dark()))           # the inner side of the vault hides the wall around it
    for s, y in (('a', C - R - .070), ('b', C + R + .020)):
        b.on('over' if s == near else 'under'); v = [(x, yy, z) for yy in (y, y + .050) for x, z in ((x1, 0), (.985, 0), (.985, .050), (x1, .120))]; obj(v, [(0, 1, 2, 3), (7, 6, 5, 4), (1, 5, 6, 2), (2, 6, 7, 3)], light())
def road_wall(near, wall, light):                      # beside other mouths a wall stands between the tubes, and its top runs out along the last of them
    top = lambda y: float(form.wall_top(y, True, ROW)); end = form.END[True]; x0, x1 = form.WALL; B = OUT + .020
    for s, sign, far in (('a', -1, 0. if ROW & 1 else C - end), ('b', 1, 1. if ROW & 2 else C + end)):
        o = [(C + sign * B * math.sin(math.pi / 2 * i / 20), SPRING + B * math.cos(math.pi / 2 * i / 20)) for i in range(21)]; ys = line(C + sign * B, far, 8)
        for (ya, za), (yc, zc) in zip(o, o[1:]): b.on('over'); slab([(ya, za), (yc, zc), (yc, top(yc)), (ya, top(ya))][::sign], x0, x1, wall())
        for ya, yc in zip(ys, ys[1:]): b.on('over' if s == near else 'under'); slab([(ya, 0), (yc, 0), (yc, SPRING), (ya, SPRING)][::sign], x0, x1, wall()); b.on('over'); slab([(ya, SPRING), (yc, SPRING), (yc, top(yc)), (ya, top(ya))][::sign], x0, x1, wall())
        ys = line(C, far, 24); b.on('over')
        for ya, yc in zip(ys, ys[1:]): slab([(ya, top(ya) - .004), (yc, top(yc) - .004), (yc, top(yc) + .024), (ya, top(ya) + .024)][::sign], x0 - .008, x1 + .010, light())
def line(p, q, n): return [p + (q - p) * i / n for i in range(n + 1)]
def round_mouth(near, front):                          # the wall on the surface: its top runs along the curve of the bank
    def side(s): b.on('over' if s == near else 'under')
    top = lambda y: float(form.wall_top(y, False, ROW)); end = form.END[False]; x0, x1 = XW - T, XW; ya, yb = 0. if ROW & 1 else C - end, 1. if ROW & 2 else C + end
    for s, p, q in (('a', ya, C - R), ('b', C + R, yb)):                              # on both sides of the arch
        ys = line(p, q, 10)
        for u, v in zip(ys, ys[1:]): side(s); slab([(u, 0), (v, 0), (v, SPRING), (u, SPRING)], x0, x1, WALL()); b.on('over'); slab([(u, SPRING), (v, SPRING), (v, top(v)), (u, top(u))], x0, x1, WALL())       # above a train it lies before the earth behind it
    b.on('over'); o = arch(R); half = len(o) // 2; a = [p for p in o if p[1] >= SPRING - 1e-6]
    for p, q in zip(a, a[1:]): slab([p, q, (q[0], top(q[0])), (p[0], top(p[0]))], x0, x1, WALL())
    ys = line(ya, yb, (9, 11, 11, 12)[ROW])                                            # the stones on top
    for u, v in zip(ys, ys[1:]):
        w = line(u + .0015, v - .0015, 4)
        for p, q in zip(w, w[1:]): slab([(p, top(p) - .004), (q, top(q) - .004), (q, top(q) + .026), (p, top(p) + .026)], x0 - .008, x1 + .011, CAP())
    for s in 'ab':                                                                    # the ring around the opening
        g = list(zip(arch(R - .002), arch(R + .030))); g = g[:half + 1] if s == 'a' else g[half:]
        for (p, q), (p2, q2) in zip(g, g[1:]): b.on('over' if s == near or min(p[1], p2[1]) >= SPRING - 1e-6 else 'under'); [obj([(x, *p), (x, *q), (x, *q2), (x, *p2)][::d], [(0, 1, 2, 3)], RING()) for x, d in ((x1 + .004, 1), (x0 - .004, -1))]
    for s, y, next_ in (('a', C - end, ROW & 1), ('b', C + end - .040, ROW & 2)):           # the two low walls in front, bent like the bank behind them
        if s == near and not front: continue                                          # seen from behind the bank hides it, but for a few points of its end
        hi = (.300 if next_ else top(C - end if s == 'a' else C + end) - .026); lo = .030; n = 8; pts = []
        for i in range(n + 1): t = i / n; pts.append((x1 + (.965 - x1) * t, lo + (hi - lo) * (1 - t) ** (1.0 if next_ else 1.35)))
        if s != near and hi > SPRING:                                                 # what is higher than a train lies before the big wall behind it: one more point where it begins
            k = next(k for k, p in enumerate(pts) if p[1] < SPRING); (xa, za), (xc, zc) = pts[k - 1:k + 1]; pts.insert(k, (xa + (xc - xa) * (za - SPRING) / (za - zc), SPRING))
        for (xa, za), (xc, zc) in zip(pts, pts[1:]):
            high = s != near and max(za, zc) > SPRING + 1e-6; box = lambda p, q, r, t: [(x, yy, z) for yy in (y, y + .040) for x, z in ((xa, p), (xc, q), (xc, r), (xa, t))]; sides = [(0, 1, 2, 3), (7, 6, 5, 4)]
            side(s); obj(box(0, 0, min(zc, SPRING) if high else zc, min(za, SPRING) if high else za), sides, WALL())
            if high: b.on('over'); obj(box(SPRING, SPRING, zc, za), sides, WALL())
            t = .018; last = xc > .96; v = [(x, yy, z) for yy in (y - .004, y + .044) for x, z in ((xa, za), (xc, zc), (xc, zc + t), (xa, za + t))]; obj(v, sides + [(2, 6, 7, 3), (0, 4, 5, 1)] + ([(1, 5, 6, 2)] if last else []) + ([(0, 3, 7, 4)] if xa <= x1 + 1e-6 else []), CAP())
            if s != near and not high: b.on('over'); only_hides(obj(v, sides + [(2, 6, 7, 3), (0, 4, 5, 1)], CAP()))      # in the upper layer
        side(s); v = [(.965, yy, z) for yy, z in ((y, 0), (y + .040, 0), (y + .040, lo), (y, lo))]; obj(v, [(0, 1, 2, 3)], WALL())
    if front: deep = x0 - .10; b.on('under'); strip(arch(R), arch(R), deep, x0 + .001, INSIDE()); obj([(deep, C - R, 0), (deep, C + R, 0), (deep, C + R, SPRING + R), (deep, C - R, SPRING + R)], [(0, 1, 2, 3)], b.mat('black', (10, 9, 8), 1.))
def mouth(near, front):                                # front: whether one looks into it. near: which side of the track lies nearer to the eye, 'a' (small y) or 'b'. That side and everything above the track covers a train
    if ROAD: return tube(near, front)
    if HILL: return round_mouth(near, front)
    def side(s): b.on('over' if s == near else 'under')
    x0, x1 = XW - T, XW; o = arch(R); half = len(o) // 2
    for s, y0, y1 in (('a', Y0, C - R), ('b', C + R, Y1)):                       # the two sides of the wall up to where the arch begins
        side(s); slab([(y0, 0), (y1, 0), (y1, SPRING), (y0, SPRING)], x0, x1, WALL())
        slab([(y0, SPRING), (y1, SPRING), (y1, TOP), (y0, TOP)], x0, x1, WALL())
    b.on('over'); a = [p for p in o if p[1] >= SPRING - 1e-6]
    for p, q in zip(a, a[1:]): slab([p, q, (q[0], TOP), (p[0], TOP)], x0, x1, WALL())                                            # above the arch
    b.box(x0 - .006, x1 + .009, Y0 - .006, Y1 + .006, TOP, TOP + .026, CAP())
    for s in 'ab':                                     # a ring of longer stones around the opening
        side(s); g = [p for p in zip(arch(R - .002), arch(R + .030))]; g = g[:half + 1] if s == 'a' else g[half:]
        for (p, q), (p2, q2) in zip(g, g[1:]):
            b.on('over' if s == near or min(p[1], p2[1]) >= SPRING - 1e-6 else 'under')
            for x, d in ((x1 + .004, 1),) + (() if TUBE else ((x0 - .004, -1),)): obj([(x, *p), (x, *q), (x, *q2), (x, *p2)][::d], [(0, 1, 2, 3)], RING())
    for s, y, d in (('a', Y0, 1), ('b', Y1 - .040, 1)):                           # the two walls in front, which hold the earth
        side(s); e, hi, lo = .965, .300, .030; v = [(x, yy, z) for yy in (y, y + .040) for x, z in ((x1, 0), (e, 0), (e, lo), (x1, hi))]; obj(v, [(0, 1, 2, 3), (7, 6, 5, 4), (1, 5, 6, 2), (0, 3, 7, 4)], WALL())
        t = .018; v = [(x, yy, z) for yy in (y - .004, y + .044) for x, z in ((x1, hi), (e + .004, lo), (e + .004, lo + t), (x1, hi + t))]; obj(v, [(0, 1, 2, 3), (7, 6, 5, 4), (1, 5, 6, 2), (2, 6, 7, 3), (0, 4, 5, 1)], CAP())
    end = 0. if TUBE else x0 - .10
    b.on('under')
    if TUBE or front: strip(arch(R), arch(R), end, x0 + .001, INSIDE())
    if TUBE:
        outside(near, x0, end, VAULT())
        g = list(zip(arch(R), arch(OUT)))
        for i, ((p, q), (p2, q2)) in enumerate(zip(g, g[1:])):                     # its end, where the earth was taken away
            s = 'a' if i < len(g) // 2 else 'b'; b.on('over' if s == near or min(p[1], p2[1]) >= SPRING + R * .5 else 'under'); obj([(end, *p), (end, *q), (end, *q2), (end, *p2)], [(0, 1, 2, 3)], RING())
    elif front:
        b.on('under'); obj([(end, C - R, 0), (end, C + R, 0), (end, C + R, SPRING + R), (end, C - R, SPRING + R)], [(0, 1, 2, 3)], b.mat('black', (10, 9, 8), 1.))

TURN = (0, -90, 180, 90); NEAR = 'bbaa'
def shoot(d, out):
    h.MODELS = {'m': lambda: mouth(NEAR[d], d in (0, 3))}; s = h.scene('m'); r = s.render; sun = s.objects['sun']
    from mathutils import Vector, Matrix
    sun.rotation_euler = Vector((-.34, .74, .62)).to_track_quat('Z', 'Y').to_euler(); sun.data.energy = 1.5
    b.ROOT.matrix_world = Matrix.Translation((.5, .5, 0)) @ Matrix.Rotation(math.radians(TURN[d]), 4, 'Z') @ Matrix.Translation((-.5, -.5, 0)); b.ROOT = None
    dx, dy = (W / 2 - OX) / b.PX / math.sqrt(2), H / 2 - OY; f = (-math.cos(math.radians(30)) / math.sqrt(2),) * 2 + (-.5,); s.camera.location = (-dx - 30 * f[0], dx - 30 * f[1], -dy / b.HZ - 30 * f[2])
    b.on('ground')
    if HILL:
        n = 120; q = [form.turned(i / n, j / n, d) + (float(form.hill(np.float64(i / n), np.float64(j / n), ROAD, ROW)),) for i in range(n + 1) for j in range(n + 1)]; c = lambda i, j: bool(form.cut(np.float64((i + .5) / n), np.float64((j + .5) / n), ROAD))
        low = [form.turned(i / n, j / n, d) + (0.,) for i in range(n + 1) for j in range(n + 1)]; k = len(q); face = lambda o, i, j: (o + i * (n + 1) + j, o + (i + 1) * (n + 1) + j, o + (i + 1) * (n + 1) + j + 1, o + i * (n + 1) + j + 1)
        g = obj(q + low, [face(0, i, j) if not c(i, j) else face(k, i, j) for i in range(n) for j in range(n) if not form.gone(np.float64((i + .5) / n), np.float64((j + .5) / n), ROAD, ROW)], b.mat('floor', (120, 88, 58), 1.), smooth=True)
        edge = [(u, v, z) for u, v, z in q if max(u, v) > 1 - 1e-6]; edge.sort(key=lambda p: p[0] - p[1]); edge = [(u + .002 * (u > 1 - 1e-6), v + .002 * (v > 1 - 1e-6), z) for u, v, z in edge]; m = len(edge); b.on('edge')        # the land goes on beside the square: one does not see below it from there
        only_hides(obj(edge + [(u, v, -.4) for u, v, z in edge], [(i, i + 1, m + i + 1, m + i) for i in range(m - 1)], b.mat('floor', (120, 88, 58), 1.)))
    else: g = obj([(-.4, -1, 0), (1.8, -1, 0), (1.8, 1, 0), (-.4, 1, 0)], [(0, 1, 2, 3)], b.mat('floor', (120, 88, 58), 1.))
    def take(show):
        if HILL: g.is_shadow_catcher = 'ground' in show; g.is_holdout = 'ground' not in show; show = show + ('ground', 'edge')          # what the hill hides is not there
        else: g.is_shadow_catcher = True
        for o in s.objects:
            if o.type == 'MESH': o.visible_camera = o.get('layer') in show
        p = os.path.join(out, 'x.png'); r.filepath = p; bpy.ops.render.render(write_still=True); im = bpy.data.images.load(p, check_existing=False); a = np.empty(len(im.pixels), 'f4'); im.pixels.foreach_get(a); return im, a.reshape(-1, 4)
    im, over = take(('over',)); _, body = take(('under',)); _, all_ = take(('under', 'ground'))
    al, a = all_[:, 3], body[:, 3]; sh = np.clip((al - a) / np.maximum(1 - a, 1e-3), 0, 1); sh = np.clip(sh - .03, 0, 1) * SHADOW * (a < .99); o = a + sh * (1 - a)
    under = np.zeros_like(body); under[:, :3] = body[:, :3] * (a / np.maximum(o, 1e-4))[:, None]; under[:, 3] = o
    for n, p in (('under', under), ('over', over)):
        p[p[:, 3] < .01] = 0; im.pixels.foreach_set(p.ravel()); im.file_format = 'PNG'; im.filepath_raw = os.path.join(out, '%d-%s.png' % (d, n)); im.save()
if __name__ == '__main__':
    a = sys.argv[sys.argv.index('--') + 1:]; out = os.path.abspath(a[0]); os.makedirs(out, exist_ok=True)
    for d in map(int, a[1:] or '0123'): shoot(d, out); print('DONE', d, flush=True)

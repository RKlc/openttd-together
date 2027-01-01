"""What stands at an excavation for the player to drag: a surveyor's pole at each corner, and an excavator.

    blender -b -P handle.py -- <folder> [digger] [pole-top] [pole-left] [pole-right] [pole-bottom]          SAMPLES=64 is enough for a look

Each pole has its boards at the side of the pit, and for each of them <name>-flag.png, where the flag is white and everything else black: there the game puts the colour of the company.
Writes <name>.png, straight alpha, 256 points to a square, with its shadow on the ground, and handles.json. The corner of the pit is the origin; the pit lies towards +x (lower left) and +y (lower right). Camera and materials are those of the headquarters; the sun stands to the right, as on the houses of the towns.
"""
import bpy, json, math, os, sys
HERE = os.path.dirname(os.path.abspath(__file__)); CODE = os.path.dirname(HERE)
sys.path[:0] = [os.path.join(CODE, 'rendered'), os.path.join(CODE, 'airports')]
import headquarters as h, buildings as b
from buildings import box, tube, bar, obj, prism, mat, ball
SHADOW = .72                                          # how strong the shadow is
W, H, OX, OY = 400, 352, 160, 272                     # the picture, and where the corner lies in it
h.W, h.H = W, H

def C(k):
    T = {'yel': ((246, 178, 16), .42, 0, .10), 'yel2': ((214, 146, 14), .5, 0, .12), 'track': ((52, 50, 48), .85, 0, .3), 'lug': ((84, 80, 76), .7, .3, .3), 'black': ((34, 35, 38), .5, 0, .15), 'pane': ((70, 128, 160), .08, .35, .1), 'chrome': ((210, 214, 218), .25, .7, .05),
         'bucket': ((92, 88, 84), .55, .4, .3), 'earth': ((122, 88, 56), .95, 0, .6), 'red2': ((214, 34, 26), .45, 0, .06), 'wht': ((244, 244, 240), .45, 0, .05), 'flag': ((150, 150, 150), .6, 0, .06), 'plank': ((206, 158, 96), .8, 0, .25), 'post': ((168, 120, 70), .85, 0, .3),
         'string': ((255, 250, 225), .6, 0, 0), 'conc': ((196, 193, 186), .85, 0, .25), 'amber': ((255, 140, 20), .3, 0, 0)}
    col, rough, metal, dirt = T[k]; return mat('h-' + k, col, rough, metal, dirt=dirt, dirt_size=14, glow=.5 if k == 'amber' else 0)
def turned(x, y, deg):                                # what is built from here on stands at (x, y), turned
    o = bpy.data.objects.new('t', None); bpy.context.scene.collection.objects.link(o); o.location = (x, y, 0); o.rotation_euler[2] = math.radians(deg); b.ROOT = o
def P(pts, x0, x1, m): return prism([(-f, q) for f, q in pts], 'x', x0, x1, C(m))          # a side view (forward, height), x0 to x1 wide
def disc(f, q, r, x0, x1, m, n=20): return P([(f + r * math.cos(2 * math.pi * i / n), q + r * math.sin(2 * math.pi * i / n)) for i in range(n)], x0, x1, m)
def rod(p, q, r, m, n=10):                            # a round bar
    from mathutils import Vector
    p, q = Vector(p), Vector(q); d = (q - p).normalized(); a = d.cross(Vector((0, 0, 1)) if abs(d.z) < .9 else Vector((1, 0, 0))).normalized(); c = d.cross(a)
    v = [tuple(e + r * (a * math.cos(2 * math.pi * i / n) + c * math.sin(2 * math.pi * i / n))) for e in (p, q) for i in range(n)]
    return obj(v, [(i, (i + 1) % n, n + (i + 1) % n, n + i) for i in range(n)] + [tuple(range(n - 1, -1, -1)), tuple(range(n, 2 * n))], C(m))
def mound(x, y, r, q): return ball(x, y, 0, r, C('earth'), squash=q / r)

def digger():                                         # forward is -y before it is turned; its left side, with the cab, lies in the sun
    turned(-.15, -.20, 10); R, L, n = .050, .145, 14
    for x0, x1 in ((-.142, -.072), (.072, .142)):
        out = [(L + R * math.sin(math.pi * i / n), R + .002 + R * math.cos(math.pi * i / n)) for i in range(n + 1)]; out += [(-f, 2 * (R + .002) - q) for f, q in out]; P(out, x0, x1, 'track')
        for k in range(15):
            f = -L + 2 * L * k / 14
            for q in (.002, 2 * R + .002): box(x0 - .003, x1 + .003, -f - .006, -f + .006, max(0, q - .004), q + .005, C('lug'))
        for s in (-1, 1):
            for a in (25, 58, 90, 122, 155): a = math.radians(a); bar((x0 - .003, -s * (L + R * math.sin(a)), R + R * math.cos(a)), (x1 + .003, -s * (L + R * math.sin(a)), R + R * math.cos(a)), .013, C('lug'))
        xo = x1 if x0 > 0 else x0 - .006
        for s in (-1, 1): disc(s * L, R, .034, xo, xo + .006, 'yel2'); disc(s * L, R, .013, xo, xo + .010, 'black')
        box(xo, xo + .005, -.105, .105, .036, .066, C('yel2')); [disc(f, .022, .014, xo, xo + .005, 'lug', 12) for f in (-.09, -.045, 0, .045, .09)]
    box(-.075, .075, -.11, .11, .04, .09, C('black')); tube(0, 0, .085, .09, .118, C('black'))
    P([(-.19, .116), (.135, .116), (.135, .138), (-.19, .138)], -.132, .132, 'black')
    P([(-.235, .150), (-.215, .124), (-.02, .124), (-.02, .252), (-.195, .246), (-.235, .215)], -.135, .135, 'yel')                  # engine and counterweight
    P([(-.238, .158), (-.238, .186), (-.10, .186), (-.10, .158)], -.1365, .1365, 'black'); box(-.09, .09, .05, .17, .250, .256, C('yel2')); tube(-.07, .09, .012, .25, .30, C('black'), 14)
    P([(-.02, .124), (.10, .124), (.10, .20), (-.02, .22)], -.135, -.045, 'yel')                                                    # the tank on the right
    x0, x1 = .030, .135                                                                                                          # the cab
    P([(-.015, .136), (.150, .136), (.158, .19), (-.015, .19)], x0, x1, 'yel'); P([(-.008, .188), (.152, .188), (.118, .318), (-.008, .318)], x0 + .006, x1 - .006, 'pane')
    for x in (x0 + .006, x1 - .006):
        for p, q in (((-.008, .18), (-.008, .322)), ((.155, .18), (.120, .322)), ((.060, .14), (.060, .322))): bar((x, -p[0], p[1]), (x, -q[0], q[1]), .014, C('yel'))
    P([(-.026, .316), (.134, .316), (.126, .338), (-.018, .338)], x0 - .006, x1 + .006, 'yel'); tube(.085, .005, .014, .336, .362, C('amber'), 14)
    a, c = -.036, .022                                                                                                          # boom, stick, bucket
    P([(.03, .135), (.09, .125), (.145, .24), (.235, .345), (.425, .385), (.440, .420), (.405, .435), (.215, .410), (.135, .345), (.05, .19)], a, c, 'yel')
    P([(.37, .455), (.405, .475), (.445, .425), (.475, .150), (.445, .140), (.405, .375)], a + .008, c - .008, 'yel2')
    for x in (a - .008, c + .008): rod((x, -.12, .15), (x, -.19, .27), .013, 'black'); rod((x, -.19, .27), (x, -.225, .345), .008, 'chrome')
    m = (a + c) / 2; rod((m, -.22, .425), (m, -.33, .462), .013, 'black'); rod((m, -.33, .462), (m, -.385, .462), .008, 'chrome'); rod((m, -.455, .36), (m, -.487, .22), .011, 'black'); rod((m, -.487, .22), (m, -.495, .16), .007, 'chrome')
    for f, q in ((.42, .405), (.46, .155)): disc(f, q, .014, a - .003, c + .003, 'black')
    P([(.435, .165), (.495, .170), (.525, .115), (.510, .050), (.455, .012), (.375, .028), (.395, .060), (.420, .080)], a - .034, c + .034, 'bucket')
    for i in range(4): x = a - .026 + i * (c - a + .052) / 3; bar((x, -.385, .032), (x, -.348, .016), .014, C('chrome'))
    mound(m + .02, -.37, .075, .030); mound(m - .05, -.50, .07, .028)

def pole(sx=1, sy=1):                                 # sx, sy: to which side of the corner the pit lies
    n, hi, r = 7, .84, .021
    tube(0, 0, .004, -.0, .02, C('black'), 16, r)
    for i in range(n): tube(0, 0, r, .02 + (hi - .02) * i / n, .02 + (hi - .02) * (i + 1) / n, C('red2' if i % 2 == 0 else 'wht'), 24)
    ball(0, 0, hi + .008, .028, C('wht')); mound(0, 0, .062, .026)
    k, l, t, q = 16, .34, .215, hi - .225; v = []                                  # the flag blows to the right of the screen and a little towards us
    for j in range(2):
        for i in range(k + 1): a = i / k; w = .030 * math.sin(a * 7.2) * (.25 + a); s = r * .8 + a * l; v.append((-s * .62 + w, s * .78 + w, q + j * t * (1 - .0 * a) - .030 * a + .010 * math.sin(a * 6)))
    f = obj(v, [(i, i + 1, k + 2 + i, k + 1 + i) for i in range(k)], C('flag'), smooth=True); f.modifiers.new('s', 'SOLIDIFY').thickness = .004
    d, e, s_ = -.135, .235, .175                                                      # the boards, and the string over both edges
    def bx(x0, x1, y0, y1, *a): x0, x1 = sorted((x0 * sx, x1 * sx)); y0, y1 = sorted((y0 * sy, y1 * sy)); box(x0, x1, y0, y1, *a)
    for x, y in ((d, d), (e - .03, d), (d, e - .03)): bx(x - .017, x + .017, y - .017, y + .017, 0, s_ + .030, C('post'))
    bx(d - .03, e, d + .017, d + .033, s_ - .050, s_ + .010, C('plank')); bx(d + .017, d + .033, d - .03, e, s_ - .050, s_ + .010, C('plank'))
    for i, (x, y) in enumerate(((.56 * sx, 0), (0, .56 * sy))):
        bar((x, y, 0), (x, y, s_ + .035), .026, C('post')); tube(x, y, .016, s_ + .020, s_ + .045, C('red2'), 12); o = .024
        rod(((d + o) * sx, 0, s_ + .014) if i == 0 else (0, (d + o) * sy, s_ + .014), (x, y, s_ + .010), .0062, 'string', 8)

CORNERS = {'pole-top': (1, 1), 'pole-left': (-1, 1), 'pole-right': (1, -1), 'pole-bottom': (-1, -1)}
h.MODELS = {'digger': digger, **{n: (lambda c=c: pole(*c)) for n, c in CORNERS.items()}}
def shoot(name, path):
    s = h.scene(name); r = s.render; r.filepath = path; b.ROOT = None
    from mathutils import Vector; s.objects['sun'].rotation_euler = Vector((-.34, .74, .62)).to_track_quat('Z', 'Y').to_euler()          # from the right, as on the houses of the towns
    dx, dy = (W / 2 - OX) / b.PX / math.sqrt(2), H / 2 - OY; f = (-math.cos(math.radians(30)) / math.sqrt(2),) * 2 + (-.5,); s.camera.location = (-dx - 30 * f[0], dx - 30 * f[1], -dy / b.HZ - 30 * f[2])
    sx, sy = CORNERS.get(name, (1, 1)); pts = [(-6, -6, 0), (6, -6, 0), (6, 0, 0), (0, 0, 0), (0, 6, 0), (-6, 6, 0)]; faces = [(0, 1, 2, 3), (0, 3, 4, 5)]
    g = obj([(x * sx, y * sy, z) for x, y, z in pts], [f if sx * sy > 0 else f[::-1] for f in faces], C('conc')); g.is_shadow_catcher = True       # the land, without the pit: only its shadow is seen
    import numpy as np; got = []                      # once with the shadow and once without it, so that the shadow alone can be made lighter
    for seen in (True, False):
        g.visible_camera = seen; bpy.ops.render.render(write_still=True); im = bpy.data.images.load(path, check_existing=False); p = np.empty(len(im.pixels), 'f4'); im.pixels.foreach_get(p); got.append(p.reshape(-1, 4))
    al, a = got[0][:, 3], got[1][:, 3]; sh = np.clip((al - a) / np.maximum(1 - a, 1e-3), 0, 1); sh = np.clip(sh - .04, 0, 1) * SHADOW * (a < .99); o = a + sh * (1 - a)
    p = np.zeros_like(got[1]); p[:, :3] = got[1][:, :3] * (a / np.maximum(o, 1e-4))[:, None]; p[:, 3] = o; p[o < .008] = 0
    im.pixels.foreach_set(p.ravel()); im.file_format = 'PNG'; im.filepath_raw = path; im.save()
    if name not in CORNERS: return
    for m in bpy.data.materials:                      # once more: the flag white, all else black
        m.use_nodes = True; t = m.node_tree; t.nodes.clear(); e = t.nodes.new('ShaderNodeEmission'); k = 1 if m.name.startswith('h-flag') else 0; e.inputs['Color'].default_value = (k, k, k, 1); t.links.new(e.outputs[0], t.nodes.new('ShaderNodeOutputMaterial').inputs['Surface'])
    g.hide_render = True; r.filepath = path[:-4] + '-flag.png'; s.cycles.samples = 32; bpy.ops.render.render(write_still=True)
if __name__ == '__main__':
    a = sys.argv[sys.argv.index('--') + 1:]; out = os.path.abspath(a[0]); os.makedirs(out, exist_ok=True)
    for name in h.MODELS:
        if a[1:] and name not in a[1:]: continue
        shoot(name, os.path.join(out, name + '.png')); print('DONE', name, flush=True)
    k = h.SIZE; json.dump({'origin': [OX * k, OY * k], 'square': [256 * k, 128 * k]}, open(os.path.join(out, 'handles.json'), 'w'))

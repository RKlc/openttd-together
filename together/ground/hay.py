"""Hay on the meadows and straw on the fields, in their true size: four haycocks, four round bales and a large stack around a pole.

    blender -b -t <threads> -P hay.py -- <folder> [<name>]...          SAMPLES=64 is enough

One square is one unit and ten metres long. Each picture is 320 x 320 points, that of the stack 640 x 640, at twice the nearest zoom; the foot of the thing stands in its middle. What is dark and see-through is its shadow on the
ground. The light comes from the right, as on the houses of the towns. things.py packs them for the program."""
import bpy, math, os, random, sys
from mathutils import Vector
N, M = 320, .1                                                                       # points of a picture; one metre
HAY = [(196, 176, 104), (178, 158, 90), (210, 190, 120), (160, 146, 82), (186, 170, 110), (150, 140, 76)]; STRAW = [(216, 184, 112), (200, 166, 94), (228, 200, 134), (186, 152, 84), (210, 180, 120), (172, 142, 82)]
lin = lambda c: (*[(v / 255) ** 2.2 for v in c], 1)
def mat(name, col, rough=.95):
    m = bpy.data.materials.new(name); m.use_nodes = True; p = m.node_tree.nodes['Principled BSDF']; p.inputs['Base Color'].default_value = lin(col); p.inputs['Roughness'].default_value = rough; p.inputs['Specular IOR Level'].default_value = .15; return m
def mesh(name, v, f, mats, which=None, smooth=False):
    d = bpy.data.meshes.new(name); d.from_pydata(v, [], f); [d.materials.append(m) for m in mats]
    if which: d.polygons.foreach_set('material_index', which)
    if smooth: d.polygons.foreach_set('use_smooth', [True] * len(f))
    o = bpy.data.objects.new(name, d); bpy.context.scene.collection.objects.link(o); return o
def strands(rows, cols):                                                             # thin blades: (start, direction, length, width, colour)
    v, f, w = [], [], []
    for p, d, l, t, c in rows:
        d = d.normalized(); s = d.cross(Vector((.3, .2, 1))).normalized() * t / 2; k = len(v); mid = p + d * l * .5 + Vector((0, 0, -.06 * l)); v += [p - s, p + s, mid + s, mid - s, p + d * l + Vector((0, 0, -.22 * l))]; f += [(k, k + 1, k + 2, k + 3), (k + 3, k + 2, k + 4)]; w += [c, c]
    return mesh('strands', v, f, [mat('s%d' % i, c) for i, c in enumerate(cols)], w)
def round_heap(g, R, H, n, bulge=.62, cols=HAY, lean=(0, 0), rough=.10):              # a heap that is steep below and round above
    def at(a, t): r = R * (1 - t ** 1.9) ** bulge * (1 + rough * math.sin(3 * a + 1.3 * g0) + rough * .7 * math.sin(7 * a + 2 * g0)); return Vector((r * math.cos(a) + lean[0] * t, r * math.sin(a) + lean[1] * t, H * t))
    g0 = g.uniform(0, 6); q = [at(i / 40 * 2 * math.pi, j / 16) for j in range(17) for i in range(40)]; mesh('heap', q, [(j * 40 + i, j * 40 + (i + 1) % 40, (j + 1) * 40 + (i + 1) % 40, (j + 1) * 40 + i) for j in range(16) for i in range(40)], [mat('inside', tuple(c * .62 for c in cols[1]))], smooth=True)
    rows = []
    for _ in range(n):
        a, t = g.uniform(0, 2 * math.pi), 1 - g.random() ** .75; p = at(a, t); d = at(a, max(0, t - .05)) - p + Vector((g.gauss(0, .020), g.gauss(0, .020), g.gauss(.004, .016))) * (R / .11); out = Vector((math.cos(a), math.sin(a), .5)) * .004; rows.append((p + out, d + out * 3, g.uniform(.16, .42) * M, g.uniform(.018, .042) * M, g.randrange(len(cols))))
    strands(rows, cols)
def bale(g, turn, R=.75, W=1.25, n=5200, cols=STRAW):                                 # a round bale on its side
    c, s = math.cos(turn), math.sin(turn); axis, side = Vector((c, s, 0)), Vector((-s, c, 0)); R *= M; W *= M; at = lambda x, a, r=1.: axis * x + side * (r * R * math.sin(a)) + Vector((0, 0, R * .97 + r * R * math.cos(a)))
    k = 48; q = [at(x, i / k * 2 * math.pi, r) for x, r in ((-W / 2, .0), (-W / 2, .96), (-W / 2 * .96, 1.), (W / 2 * .96, 1.), (W / 2, .96), (W / 2, .0)) for i in range(k)]; mesh('bale', q, [(j * k + i, j * k + (i + 1) % k, (j + 1) * k + (i + 1) % k, (j + 1) * k + i) for j in range(5) for i in range(k)], [mat('inside', tuple(v * .66 for v in cols[1]))])
    rows = []
    for _ in range(n):
        if g.random() < .6: x, a = g.uniform(-.5, .5) * W, g.uniform(0, 2 * math.pi); rows.append((at(x, a, 1.004), at(x + g.gauss(0, .004), a + .22, 1.006) - at(x, a), g.uniform(.15, .38) * M, g.uniform(.016, .034) * M, g.randrange(6)))
        else: e, a, r = g.choice((-1, 1)), g.uniform(0, 2 * math.pi), math.sqrt(g.random()) * .97; rows.append((at(e * W * .503, a, r), at(e * W * .507, a + .25, r * 1.01) - at(e * W * .503, a, r), g.uniform(.10, .26) * M, g.uniform(.016, .036) * M, g.randrange(6) if int(r * 9) % 2 else 3))
    strands(rows, cols)
def stack(g):                                                                        # a large stack around a pole
    round_heap(g, 2.3 * M, 4.3 * M, 15000, bulge=.50, rough=.05); k = 10; r = .07 * M; q = [Vector((r * math.cos(i / k * 6.283), r * math.sin(i / k * 6.283), z)) for z in (3.6 * M, 5.2 * M) for i in range(k)]; mesh('pole', q, [(i, (i + 1) % k, k + (i + 1) % k, k + i) for i in range(k)] + [tuple(range(k, 2 * k))], [mat('wood', (120, 96, 70))])
THINGS = dict(cock0=lambda g: round_heap(g, 1.15 * M, 1.75 * M, 6500), cock1=lambda g: round_heap(g, 1.25 * M, 1.55 * M, 6500, lean=(.012, .004)), cock2=lambda g: round_heap(g, 1.05 * M, 1.85 * M, 6500, lean=(-.008, .010)), cock3=lambda g: round_heap(g, 1.2 * M, 1.65 * M, 6500, bulge=.7),
    bale0=lambda g: bale(g, 0), bale1=lambda g: bale(g, math.pi / 2), bale2=lambda g: bale(g, math.pi / 4 * 1.1), bale3=lambda g: bale(g, -math.pi / 4 * .8), stack=stack)
def take(name, out):
    bpy.ops.wm.read_factory_settings(use_empty=True); s = bpy.context.scene; r = s.render; c = s.cycles; r.engine = 'CYCLES'; c.device = 'CPU'; c.samples = int(os.environ.get('SAMPLES', 64)); c.use_denoising = False; c.max_bounces = 4; n = N * 2 if name == 'stack' else N; r.resolution_x = r.resolution_y = n; r.film_transparent = True; s.view_settings.view_transform = 'Standard'; r.image_settings.file_format = 'PNG'; r.image_settings.color_mode = 'RGBA'
    cam = bpy.data.objects.new('cam', bpy.data.cameras.new('cam')); s.collection.objects.link(cam); s.camera = cam; cam.data.type = 'ORTHO'; cam.data.ortho_scale = n / 2 / (256 / math.sqrt(2)); cam.rotation_euler = (math.radians(60), 0, math.radians(135)); f = (-math.cos(math.radians(30)) / math.sqrt(2),) * 2 + (-.5,); cam.location = [-30 * v for v in f]; cam.data.clip_end = 200
    sun = bpy.data.objects.new('sun', bpy.data.lights.new('sun', 'SUN')); s.collection.objects.link(sun); sun.data.energy = 2.9; sun.data.angle = math.radians(2); sun.data.color = (1, .965, .90); sun.rotation_euler = Vector((-.34, .74, .62)).to_track_quat('Z', 'Y').to_euler()
    w = bpy.data.worlds.new('w'); s.world = w; w.use_nodes = True; w.node_tree.nodes['Background'].inputs[0].default_value = (.62, .70, .80, 1); w.node_tree.nodes['Background'].inputs[1].default_value = .62
    g = random.Random(name); THINGS[name](g); p = mesh('ground', [(-2, -2, 0), (2, -2, 0), (2, 2, 0), (-2, 2, 0)], [(0, 1, 2, 3)], [mat('ground', (110, 118, 66))]); p.is_shadow_catcher = True
    r.filepath = os.path.join(out, name + '.png'); bpy.ops.render.render(write_still=True); print('DONE', name, flush=True)
if __name__ == '__main__':
    a = sys.argv[sys.argv.index('--') + 1:]; os.makedirs(a[0], exist_ok=True)
    for n in a[1:] or THINGS: take(n, os.path.abspath(a[0]))

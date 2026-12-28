"""The small train that runs on the bar of the loading screen: the locomotive of the ribbon from the side, and wagons with what a new world gets.

    blender -b --python-exit-code 1 -P side_train.py -- drawings/loading/train.png      SAMPLES=160 UNIT=190 pixels for each unit of the model

It is modelled with its front to x = + and seen from y = +, so it heads to the left; the picture is turned round for languages from left to right.
"""
import bpy, math, os, sys
sys.path.insert(0, os.environ.get('ICONS', '/opt/px/src/together/icons'))
import objects as O
from objects import *
from mathutils import Matrix, Vector
O.C |= {'planks': ((176, 116, 66), .75, 0, 0), 'turf': ((104, 164, 62), .9, 0, 0), 'frame': ((52, 56, 64), .5, .2, .1)}
def wheels(xs, r=.135):
    for x in xs: [drive(x, s * .18, r, out=s) for s in (-1, 1)]
def coupling(x): box(x - .08, x + .08, -.04, .04, .24, .31, 'coal2', .01)
def tender():                                        # water, and coal on top of it
    box(-2.02, -1.20, -.13, .13, .20, .30, 'coal'); wheels((-1.38, -1.84), .13); box(-2.06, -1.17, -.25, .25, .34, .42, 'coal', .006); box(-2.04, -1.19, -.25, .25, .42, .86, 'bottle', .015)
    box(-2.04, -1.19, .2505, .2545, .74, .765, 'brass'); box(-2.04, -1.19, .2505, .2545, .50, .525, 'brass')
    import random; rnd = random.Random(3); [ball((rnd.uniform(-1.94, -1.29), rnd.uniform(-.16, .16), .86 + rnd.uniform(-.01, .05)), rnd.uniform(.06, .10), 'coal2' if i % 3 else 'coal', n=8) for i in range(34)]
def wagon(c, half=.80):                              # an open one: wheels, a frame, a floor of planks
    box(c - half + .04, c + half - .04, -.12, .12, .21, .31, 'frame'); wheels((c - half * .62, c + half * .62)); box(c - half, c + half, -.26, .26, .31, .37, 'frame', .006); box(c - half, c + half, -.27, .27, .37, .43, 'planks', .008)
    [box(c - half + w, c - half + w + .03, .268, .274, .30, .44, 'coal2') for w in (.02, .50, 1.07, 1.55)]
def at(x, y, z, k=1.0): return Matrix.Translation((x, y, z)) @ Matrix.Scale(k, 4)
def part(f, m):
    keep = O.ROOT; O.ROOT = bpy.data.objects.new('part', None); bpy.context.scene.collection.objects.link(O.ROOT); O.ROOT.parent = keep; f(); O.ROOT.matrix_local = m; O.ROOT = keep
def wood():
    box(-.74, .74, -.22, .22, 0, .07, 'turf', .03); fir(-.50, .02, .06, .92); leafy(.02, .02, .98, .05); fir(.47, .04, .06, .74); fir(-.20, -.10, .06, .62)
def houses():
    house(-.72, -.24, -.20, .20, .52, .17, 'ochre', 'tile2', 'x', 3, 2); house(-.20, .30, -.18, .20, .30, .20, 'mint', 'slate', 'x', 1, 2); house(.36, .74, -.20, .18, .36, .21, 'plaster', 'tile', 'x', 2, 2); box(.44, .51, -.03, .04, .44, .68, 'brick')
def works():
    box(-.70, .40, -.21, .21, 0, .30, 'brick2')
    for i in range(3):                               # the teeth of the roof, seen from the side: the steep face of each is glass
        x = -.70 + i * 1.10 / 3; prism([(x, .30), (x + 1.10 / 3, .30), (x, .50)], 'y', -.21, .21, 'brick2'); mesh([(q, y, z) for y in (-.225, .225) for q, z in ((x - .02, .515), (x + 1.10 / 3, .305))], [(0, 1, 3, 2)], 'slate').modifiers.new('s', 'SOLIDIFY').__setattr__('thickness', .022)
    [box(-.62 + .27 * i, -.45 + .27 * i, .21, .218, .09, .22, 'pane') for i in range(4)]
    for x, h in ((.56, .92),): turned([(.105, 0), (.080, h)], 'brick', (x, 0, 0), 'z', 28); turned([(.096, h - .26), (.092, h - .15)], 'white', (x, 0, 0), 'z', 28); turned([(.094, h), (.094, h + .035)], 'dark', (x, 0, 0), 'z', 28, True)
def train():
    engine(); tender(); coupling(-1.13); [coupling(x) for x in (-2.10, -3.86, -5.62)]
    for c, f in ((-2.98, wood), (-4.74, houses), (-6.50, works)): wagon(c); part(f, at(c, 0, .43, 1.0))
UNIT = int(os.environ.get('UNIT', 190)); X0, X1, Z0, Z1 = -7.36, 1.16, -.05, 1.46
O.GAME['side'] = (train, X1 - X0, (0, 0, 0)); s = scene('side'); cam = s.camera; up = math.radians(9); s.render.resolution_x = round((X1 - X0) * UNIT); s.render.resolution_y = round((Z1 - Z0) * UNIT); s.render.threads = int(os.environ.get('THREADS', 8))
cam.data.ortho_scale = X1 - X0; cam.data.sensor_fit = 'HORIZONTAL'; cam.rotation_euler = (math.pi / 2 - up, 0, math.pi); mid = Vector(((X0 + X1) / 2, 0, (Z0 + Z1) / 2)); cam.location = mid + Vector((0, math.cos(up), math.sin(up))) * 20
for o in bpy.data.objects:
    if o.type == 'LIGHT': o.rotation_euler = Vector((-.42, .60, .74)).to_track_quat('Z', 'Y').to_euler()
s.render.filepath = sys.argv[sys.argv.index('--') + 1]; bpy.ops.render.render(write_still=True)

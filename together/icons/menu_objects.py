"""The second round of drawings: the main menu, the menus that open from the ribbon, and the building windows. In Blender, like objects.py:

    blender -b --python-exit-code 1 -P menu_objects.py -- <folder> [name]...      PART=0/4 SAMPLES=20 SIZE=448

Same materials, same light, same two views as objects.py. The names that begin with b- are marks (plus, clock, arrows): menu_compose.py
puts them on a drawing, so that "found a town" is the town with a plus.
"""
import math, os, sys
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import bpy
import objects as O
from objects import *
from mathutils import Matrix, Vector
O.C |= {'rose': ((236, 92, 84), .13, 0, .5), 'folder': ((238, 178, 60), .5, 0, .2), 'folder2': ((255, 206, 100), .45, 0, .2), 'sand': ((246, 214, 130), .95, 0, 0), 'bomb': ((96, 102, 114), .42, .35, .2), 'shine': ((206, 216, 232), .6, 0, 0), 'rope': ((196, 124, 52), .6, 0, 0), 'spark': ((226, 36, 12), .2, 0, .4), 'yellow2': ((206, 144, 10), .4, 0, .2), 'cab': ((92, 100, 142), .16, .1, .6), 'lamp': ((255, 104, 0), .2, 0, .5), 'blade': ((92, 104, 128), .42, .25, .2), 'edge': ((176, 184, 194), .4, .3, .2), 'lime': ((120, 200, 60), .3, 0, .3), 'violet': ((134, 82, 190), .13, 0, .5), 'screen': ((20, 34, 64), .15, 0, .6), 'term': ((22, 26, 32), .3, 0, .4), 'dirt': ((150, 106, 68), .95, 0, 0), 'snow': ((250, 251, 253), .7, 0, 0), 'copper': ((196, 116, 60), .3, .6, .3), 'plum': ((90, 40, 60), .4, 0, .2)}
FRONT, GAME = {}, {}
def front(name, tilt=(-12, -14)):
    def d(f): FRONT[name] = lambda: (setattr(O, 'TURN', tilt), f()); return f
    return d
def game(name, size=1.75, mid=(.5, .5, -.06), high=None):
    def d(f):
        GAME[name] = (f, size, mid)
        if high: O.HIGH[name] = high
        return f
    return d
def part(f, m):                                      # a group of shapes, moved or turned together
    keep = O.ROOT; O.ROOT = bpy.data.objects.new('part', None); bpy.context.scene.collection.objects.link(O.ROOT); O.ROOT.parent = keep; f(); O.ROOT.matrix_local = m; O.ROOT = keep
def about(a, c=(.5, .5, 0)): return Matrix.Translation(c) @ Matrix.Rotation(math.radians(a), 4, 'Z') @ Matrix.Translation([-q for q in c])
def text(t, size, m, at, extrude=.045, turn=0):
    c = bpy.data.curves.new('t', 'FONT'); c.body = t; c.font = bpy.data.fonts.load('/usr/share/fonts/truetype/dejavu/DejaVuSans-Bold.ttf'); c.size = size; c.extrude = extrude; c.bevel_depth = min(.022, extrude / 2); c.offset = .010; c.align_x = 'CENTER'; c.align_y = 'CENTER'; o = link(bpy.data.objects.new('t', c), m); o.location = at; o.rotation_euler = (0, 0, math.radians(turn)); return o
def arrow(x0, y0, x1, y1, w, head, z0, z1, m, bevel=.04):         # a straight arrow from one point to the other, w wide, its head as wide as head
    d = Vector((x1 - x0, y1 - y0)); L = d.length; d.normalize(); n = Vector((-d.y, d.x)); p, q = Vector((x0, y0)), Vector((x1, y1)); h = min(head * .62, L * .7); r = q - d * h
    shape(rounded([tuple(v) for v in (p + n * w / 2, p - n * w / 2, r - n * w / 2, r - n * head / 2, q, r + n * head / 2, r + n * w / 2)], max(.03, bevel * 1.25)), z0, z1, m, bevel=bevel)
def bow(cx, cy, r, w, a0, a1, z0, z1, m, head=.5, bevel=.04):      # a bent arrow from angle a0 to a1
    s = 1 if a1 > a0 else -1; e = a1 - s * math.degrees(head * .62 / r); o = [(cx + q * math.cos(math.radians(a)), cy + q * math.sin(math.radians(a))) for q, k in ((r + w / 2, 1), (r - w / 2, -1)) for a in [a0 + (e - a0) * i / 28 for i in range(29)][::k]]; shape(o, z0, z1, m, bevel=bevel)
    P = lambda q, a: (cx + q * math.cos(math.radians(a)), cy + q * math.sin(math.radians(a))); shape(rounded([P(r + head / 2, e), P(r - head / 2, e), P(r * 1.01, a1 + s * 4)], max(.03, bevel * 1.25)), z0, z1 + .002, m, bevel=bevel)
TICK = [(-.62, -.02), (-.18, -.50), (.70, .42), (.46, .64), (-.18, -.06), (-.38, .20)]
def tick(x, y, k, z0, z1, m='green'): shape(rounded([(x + k * a, y + k * b) for a, b in TICK], .04 * k), z0, z1, m, bevel=.03 * min(1, 2 * k))
def cross(x, y, k, z0, z1, m='red', w=.20):
    c = math.sqrt(.5); o = [(a * c - b * c, a * c + b * c) for a, b in ((-1, -w), (-w, -w), (-w, -1), (w, -1), (w, -w), (1, -w), (1, w), (w, w), (w, 1), (-w, 1), (-w, w), (-1, w))]; shape(rounded([(x + k * a, y + k * b) for a, b in o], .05 * k), z0, z1, m, bevel=.03)
def star(x, y, r, z0, z1, m='amber', inner=.44): shape(rounded([(x + k * r * math.cos(math.radians(90 + 36 * i)), y + k * r * math.sin(math.radians(90 + 36 * i))) for i in range(10) for k in ((1 if i % 2 == 0 else inner),)], .04 * r), z0, z1, m, bevel=.05 * r)
def pencil(p, q, r=.11, m='amber'):                  # from the point p to its end q
    d = Vector(q) - Vector(p); L = d.length; rot = d.to_track_quat('Y', 'Z').to_matrix().to_4x4()
    def f(): turned([(.012, 0), (r * .34, .13)], 'dark', n=6, sharp=True); turned([(r * .34, .13), (r, .36)], 'wood2', n=24, sharp=True); turned([(r, .36), (r, L - .24)], m, n=6, sharp=True); turned([(r * 1.05, L - .24), (r * 1.05, L - .12)], 'steel', n=24, sharp=True); turned([(r, L - .12), (r, L)], 'rose', n=24, sharp=True)
    part(f, Matrix.Translation(p) @ rot)

# ---- marks
@front('b-plus', (0, 0))
def b_plus(): shape(ring(0, 0, .95), -.14, .06, 'green', bevel=.06); shape(rounded(rect(-.58, .58, -.18, .18), .05), .04, .16, 'white', bevel=.03); shape(rounded(rect(-.18, .18, -.58, .58), .05), .04, .161, 'white', bevel=.03)
@front('b-ok', (0, 0))
def b_ok(): shape(ring(0, 0, .95), -.14, .06, 'green', bevel=.06); tick(0, 0, .86, .04, .16, 'white')
@front('b-no', (0, 0))
def b_no(): shape(ring(0, 0, .95), -.14, .06, 'red', bevel=.06); cross(0, 0, .56, .04, .16, 'white', .28)
@front('b-clock', (0, 0))
def b_clock(): shape(ring(0, 0, .95), -.14, .04, 'navy', bevel=.06); shape(ring(0, 0, .74), .0, .08, 'white', bevel=.02); pipe([(0, 0, .14), (0, .50, .14)], .085, 'ink'); pipe([(0, 0, .14), (.36, -.16, .14)], .085, 'ink')
@front('b-star', (0, 0))
def b_star(): star(0, -.06, 1.0, -.16, .10, 'amber', .48)
@front('b-play', (0, 0))
def b_play(): shape(ring(0, 0, .95), -.14, .06, 'green', bevel=.06); shape(rounded([(-.32, -.56), (.62, 0), (-.32, .56)], .06), .04, .16, 'white', bevel=.03)
@front('b-swap', (0, 0))
def b_swap(): [bow(0, 0, .66, .34, a, a + 158, -.14, .14, 'amber', .80, .05) for a in (12, 192)]
@front('b-list', (0, 0))
def b_list(): shape(rounded(rect(-.78, .78, -.92, .92), .10), -.14, .06, 'paper', bevel=.05); [(shape(ring(-.46, y, .13), .04, .10, 'blue', bevel=.02), shape(rounded(rect(-.20, .58, y - .10, y + .10), .03), .04, .09, 'ink', bevel=.02)) for y in (.52, 0, -.52)]
@front('b-up', (0, 0))
def b_up(): arrow(0, -.92, 0, .95, .62, 1.50, -.14, .14, 'green', .06)
@front('b-down', (0, 0))
def b_down(): arrow(0, .92, 0, -.95, .62, 1.50, -.14, .14, 'red', .06)
@front('b-next', (0, 0))
def b_next(): arrow(-.92, 0, .95, 0, .62, 1.50, -.14, .14, 'amber', .06)
@front('b-info', (0, 0))
def b_info(): shape(ring(0, 0, .95), -.14, .04, 'white', bevel=.05); shape(ring(0, 0, .80), .0, .09, 'blue', bevel=.04); shape(ring(0, .40, .17), .08, .16, 'white', bevel=.03); shape(rounded(rect(-.15, .15, -.54, .14), .05), .08, .16, 'white', bevel=.03)
@front('b-coin', (0, 0))
def b_coin(): coin(0, 0, -.06, .95, 'amber')
@front('b-pencil', (0, 0))
def b_pencil(): pencil((-.86, -.86, 0), (.80, .80, 0), .26)
@front('b-level', (0, 0))
def b_level(): arrow(-.14, 0, .97, 0, .44, 1.10, -.14, .14, 'blue', .05); arrow(.14, 0, -.97, 0, .44, 1.10, -.141, .141, 'blue', .05)      # they overlap in the middle

# ---- the main menu
@front('load', (-12, -14))
def load():
    shape(rounded([(-.92, -.74), (.80, -.74), (.80, .46), (.02, .46), (-.14, .66), (-.84, .66), (-.92, .58)], .07), -.24, -.12, 'folder', bevel=.04)
    shape(rounded(rect(-.52, .56, -.40, .92), .06), -.08, .02, 'blue', bevel=.03); shape(rounded(rect(-.24, .30, .50, .93), .03), .01, .05, 'steel', [rect(.06, .20, .58, .84)], .012)
    shape(rounded([(-.92, -.78), (.80, -.78), (1.0, .22), (-.66, .22)], .07), .08, .20, 'folder2', bevel=.05)
@front('multiplayer', (-8, -8))
def multiplayer():
    def pawn(x, z, k, m): turned([(.50, 0), (.50, .10), (.44, .17), (.29, .56), (.21, .98), (.21, 1.02)], m, (0, 0, 0)); turned([(.20, 1.00), (.34, 1.06), (.34, 1.12), (.20, 1.18)], m, (0, 0, 0)); ball((0, 1.42, 0), .33, m)
    for x, y, z, k, m in ((.40, -.68, -.50, .88, 'red'), (-.36, -.94, .30, 1.04, 'blue')): part(lambda: pawn(0, 0, 1, m), Matrix.Translation((x, y, z)) @ Matrix.Diagonal((k, k, k, 1)))
@front('online', (-16, -20))
def online():
    c = Vector((-.10, .10, 0)); r = .80; ball(c, r, 'water', n=48)
    for a in (0, 60, 120): pipe([tuple(c + Vector((r * 1.004 * math.cos(t) * math.cos(math.radians(a)), r * 1.004 * math.sin(t), r * 1.004 * math.cos(t) * math.sin(math.radians(a))))) for t in (math.pi * 2 * i / 56 for i in range(56))], .026, 'plan2', True)
    for h in (-.42, 0, .42): q = math.sqrt(1 - h * h) * r * 1.004; pipe([tuple(c + Vector((q * math.cos(t), h * r, q * math.sin(t)))) for t in (math.pi * 2 * i / 56 for i in range(56))], .026, 'plan2', True)
    arrow(.52, .16, .52, -.96, .34, .86, .84, 1.04, 'green', .05)
@front('exit', (-6, -20))
def exit_():
    shape(rounded(rect(-.90, .34, -.94, .94), .05), -.14, .02, 'iron', [rect(-.72, .16, -.90, .76)], .03); shape(rect(-.74, .18, -.92, .78), -.14, -.10, 'cream', bevel=.004)
    def leaf(): box(0, .86, -.90, .76, 0, .07, 'wood', .015); box(.10, .76, -.76, -.10, .07, .09, 'wood2', .008); box(.10, .76, .04, .62, .07, .09, 'wood2', .008); ball((.76, -.05, .12), .055, 'gold')
    part(leaf, Matrix.Translation((-.72, 0, -.02)) @ Matrix.Rotation(math.radians(-34), 4, 'Y')); arrow(.02, -.10, 1.10, -.10, .32, .84, .62, .80, 'red', .05)
@game('heightmap', 1.75, (.5, .5, .12))
def heightmap():
    box(0, 1, 0, 1, -.26, 0, 'soil'); box(0, 1, 0, 1, -.02, .012, 'grass')
    for i, (r, m) in enumerate(((.46, 'leaf2'), (.37, 'lime'), (.285, 'yellow'), (.20, 'orange'), (.12, 'snow'))):
        slab([(.5 - .02 * i + r * (1 + .10 * math.sin(3 * a + 1) + .06 * math.cos(2 * a + i)) * math.cos(a), .5 - .02 * i + r * (1 + .10 * math.sin(3 * a + 1) + .06 * math.cos(2 * a + i)) * math.sin(a)) for a in (math.pi * 2 * k / 48 for k in range(48))], .012 + .115 * i, .012 + .115 * (i + 1), m, .012)

# ---- the menus of the ribbon
@front('ai', (-10, -16))
def ai():
    shape(rounded(rect(-.74, .74, -.72, .46), .22), -.36, .34, 'steel', bevel=.10); shape(rounded(rect(-.56, .56, -.26, .28), .12), .30, .40, 'screen', bevel=.03); [ball((x, .01, .40), .14, 'sky', .5) for x in (-.27, .27)]; shape(rounded(rect(-.32, .32, -.56, -.42), .04), .32, .39, 'iron', bevel=.02)
    pipe([(0, .46, 0), (0, .74, 0)], .05, 'iron'); ball((0, .84, 0), .13, 'red'); [shape(rounded(rect(s * .86 - .09, s * .86 + .09, -.34, .10), .05), -.18, .18, 'iron', bevel=.04) for s in (-1, 1)]
@front('script', (-12, -14))
def script():
    shape(rounded([(-.72, -.94), (.72, -.94), (.72, .52), (.32, .94), (-.72, .94)], .05), -.08, .04, 'paper', bevel=.03); mesh([(.32, .94, .045), (.72, .52, .045), (.34, .54, .10)], [(0, 1, 2)], 'pale').modifiers.new('s', 'SOLIDIFY').__setattr__('thickness', .02)
    text('{ }', .92, 'blue', (-.02, -.18, .06), .03)
@front('newgrf', (-18, -12))
def newgrf():
    o = [(.94 * math.cos(t) * (1 - .10 * math.exp(-((t - 5.35) / .35) ** 2)), .74 * math.sin(t) * (1 - .34 * math.exp(-((t - 5.25) / .30) ** 2))) for t in (math.pi * 2 * i / 72 for i in range(72))]; shape(o, -.08, .06, 'wood2', [ring(.14, -.42, .12, 24)], .04)
    [ball((x, y, .06), .17, m, .5) for x, y, m in ((-.60, .02, 'red'), (-.40, .40, 'yellow'), (.02, .50, 'green'), (.44, .38, 'blue'), (-.42, -.36, 'violet'))]
    a, b = Vector((.10, -.06, .22)), Vector((.96, .94, .40)); d = (b - a).normalized(); pipe([tuple(a + d * .34), tuple(b)], .060, 'wood'); pipe([tuple(a + d * .22), tuple(a + d * .42)], .078, 'steel'); part(lambda: turned([(.004, 0), (.075, .14), (.080, .26)], 'orange', n=20), Matrix.Translation(a) @ d.to_track_quat('Y', 'Z').to_matrix().to_4x4())
@front('sandbox', (20, -12))
def sandbox():
    turned([(.46, -.92), (.66, .22), (.74, .22), (.74, .36), (.64, .36), (.62, .20), (.40, .18)], 'red', sharp=True); turned([(.63, .26), (.52, .44), (.30, .56), (.02, .60)], 'sand'); star(0, -.36, .24, .56, .66, 'amber')
    pipe([(.70 * math.cos(t), .28 + .30 * math.sin(t) * 0 - .34 * math.sin(t), .70 * math.sin(t)) for t in (math.pi * i / 24 for i in range(25))], .040, 'steel'); pipe([(.16, .40, -.10), (.50, .96, -.16)], .065, 'blue'); pipe([(.36, 1.02, -.16), (.64, .88, -.16)], .070, 'blue')
@game('zoning', 1.75, (.5, .5, -.04))
def zoning(): ground(((0, 1, 0, 'grass'),)); [slab(rounded(rect(x + .045, x + .455, y + .045, y + .455), .05, 4), .0, .07, m, .015) for x, y, m in ((0, 0, 'blue'), (.5, 0, 'green'), (0, .5, 'amber'), (.5, .5, 'red'))]
@front('transparency', (-8, -10))
def transparency():
    o = ring(0, -.66, 1.18, 28, 35, 145) + ring(0, .66, 1.18, 28, 215, 325); shape(o, -.10, .06, 'white', bevel=.04); pipe([(x, y, .04) for x, y in o], .075, 'navy', True); ball((0, 0, .02), .43, 'water', .5); ball((0, 0, .14), .22, 'dark', .6); ball((.12, .13, .25), .075, 'white', .5)
@front('abandon', (-8, -10))
def abandon():
    pipe([(-.66, -.90, 0), (-.66, .88, 0)], .065, 'wood'); ball((-.66, .94, 0), .10, 'gold'); f = lambda x: .16 * math.sin((x + .66) * 4.4); sheet(f, -.62, .90, -.14, .80, 'white', 40, .05, -.07)
@front('viewport', (-10, -14))
def viewport():
    shape(rounded(rect(-.95, .95, -.76, .78), .08), -.14, .04, 'iron', bevel=.04); shape(rounded(rect(-.84, .84, .48, .68), .04), .02, .07, 'blue', bevel=.01); shape(rect(-.84, .84, -.65, .42), .02, .05, 'sky', bevel=.004); shape(ring(.44, .16, .15), .05, .08, 'amber', bevel=.01); cross(.72, .58, .07, .06, .09, 'white', .3)
    shape([(-.84, -.65), (.84, -.65), (.84, -.20)] + ring(.30, -1.02, .98, 14, 56, 124) + [(-.84, -.06)], .05, .09, 'leaf2', bevel=.004); shape([(-.84, -.65), (.30, -.65), (-.20, -.16), (-.50, .04), (-.84, -.10)], .09, .12, 'leaf', bevel=.004)
@front('cargoflow', (-10, -12))
def cargoflow():
    n = ((-.64, -.50), (.68, -.38), (-.02, .66)); a = lambda p, q, b: [(p[0] + (q[0] - p[0]) * t - (q[1] - p[1]) * b * 4 * t * (1 - t), p[1] + (q[1] - p[1]) * t + (q[0] - p[0]) * b * 4 * t * (1 - t), 0) for t in (i / 20 for i in range(21))]
    pipe(a(n[0], n[1], -.16), .105, 'amber'); pipe(a(n[1], n[2], -.14), .080, 'red'); pipe(a(n[2], n[0], -.14), .125, 'green'); [(turned([(.27, -.13), (.27, .13)], 'navy', (x, y, 0), 'z', 32, True), turned([(.19, .13), (.19, .19)], 'white', (x, y, 0), 'z', 32, True)) for x, y in n]
@front('plans', (-14, -14))
def plans():
    shape(rounded(rect(-.94, .84, -.76, .76), .05), -.08, .02, 'plan', bevel=.02); [shape(rect(-.86, .76, y - .012, y + .012), .02, .03, 'sky', bevel=.003) for y in (-.38, 0, .38)]; [shape(rect(x - .012, x + .012, -.68, .68), .02, .03, 'sky', bevel=.003) for x in (-.50, -.05, .40)]
    p = [(-.70, -.50), (-.30, .10), (.10, -.10), (.52, .48)]; pipe([(x, y, .05) for x, y in p], .050, 'white'); [shape(ring(x, y, .11, 24), .03, .12, 'amber', bevel=.02) for x, y in p]; pencil((.16, -.56, .20), (.98, .30, .44), .10, 'red')
@front('orders', (-12, -14))
def orders():
    shape(rounded(rect(-.76, .76, -.94, .80), .08), -.12, .0, 'wood', bevel=.03); shape(rect(-.62, .62, -.82, .66), .0, .03, 'paper', bevel=.004); shape(rounded(rect(-.30, .30, .62, .94), .06), .02, .15, 'steel', bevel=.03); [(tick(-.36, y, .20, .03, .08), shape(rect(-.08, .48, y - .05, y + .05), .03, .05, 'ink', bevel=.004)) for y in (.34, -.08, -.50)]
@game('cities', 1.95, (.5, .5, .30))
def cities():
    turned([(.78, -.12), (.78, 0)], 'grass', (.5, .5, 0), 'z', 48, True); n = 16
    for i in range(n): a = 2 * math.pi * i / n; part(lambda: box(-.10, .10, -.022, .022, 0, .05, 'red', .008), Matrix.Translation((.5 + .70 * math.cos(a), .5 + .70 * math.sin(a), 0)) @ Matrix.Rotation(a + math.pi / 2, 4, 'Z'))
    def tower(x, y, w, h, m, k): box(x, x + w, y, y + w, 0, h, m, .008); [box(x - .008, x + w + .008, y - .008, y + w + .008, .07 + (h - .04) * i / k, .10 + (h - .04) * i / k, 'white') for i in range(k)]
    tower(.22, .20, .26, 1.02, 'front', 7); tower(.56, .30, .24, .74, 'pane', 5); tower(.26, .60, .24, .50, 'brick2', 3); box(.60, .82, .62, .84, 0, .26, 'plaster', .01); box(.58, .84, .60, .86, .26, .30, 'tile', .01)
@game('house', 1.62, (.5, .5, .26))
def house1(): ground(((0, 1, 0, 'grass'),), .16); house(.14, .82, .20, .82, .44, .36, 'plaster', 'tile', 'y', 1); box(.30, .40, .30, .40, .60, .92, 'brick'); tree(.90, .90, 1.0)
def plate(): shape(rounded(rect(-.98, .94, -.95, -.80), .04), -.26, .26, 'iron', bevel=.03)
@front('g-profit', (-12, -18))
def g_profit():
    plate(); shape(rounded(rect(-.98, -.84, -.90, .90), .04), -.10, .10, 'iron', bevel=.03); p = [(-.72, -.46), (-.30, .06), (.06, -.14), (.52, .52)]; pipe([(x, y, .02) for x, y in p], .095, 'green'); d = (Vector(p[3]) - Vector(p[2])).normalized(); arrow(*(Vector(p[3]) - d * .06), *(Vector(p[3]) + d * .46), .20, .60, -.10, .14, 'green'); coin(.56, -.36, .10, .40, 'amber')
@front('g-income', (4, -18))
def g_income(): plate(); [stack(x, 0, .30, -.80, n) for x, n in ((-.62, 2), (.02, 5), (.62, 8))]
@front('g-cargo', (4, -22))
def g_cargo():
    plate()
    for x, n in ((-.62, 1), (.0, 2), (.62, 3)):
        for i in range(n): y = -.80 + .52 * i; box(x - .25, x + .25, y, y + .50, -.25, .25, 'wood', .02); [box(x - .25, x + .25, q, q + .10, .24, .28, 'wood2', .008) for q in (y, y + .40)]; [box(q, q + .10, y, y + .50, .24, .281, 'wood2', .008) for q in (x - .25, x + .15)]; [box(x + .24, x + .28, q, q + .10, -.25, .25, 'wood2', .008) for q in (y, y + .40)]
@front('gauge', (-10, -12))
def gauge():
    c = (0, -.42); [shape(ring(*c, .95, 16, a, b) + ring(*c, .56, 16, a, b)[::-1], -.12, .10, m, bevel=.03) for a, b, m in ((182, 124, 'red'), (120, 64, 'amber'), (60, -2, 'green'))]; pipe([(*c, .20), (.42, .26, .20)], .070, 'dark'); turned([(.19, .10), (.19, .30)], 'dark', (*c, 0), 'z', 32, True); shape(rounded(rect(-.98, .98, -.78, -.60), .05), -.12, .12, 'iron', bevel=.03)
@front('g-coin', (-10, -14))
def g_coin(): coin(0, 0, -.06, .94, 'amber')
@front('podium', (6, -18))
def podium():
    for x, h, m, n in ((0, .98, 'amber', '1'), (-.62, .66, 'steel', '2'), (.62, .44, 'copper', '3')): box(x - .31, x + .31, -.92, -.92 + h, -.32, .32, m, .03); text(n, .56, 'white', (x, -.92 + h - .30, .34), .03)
    part(lambda: star(0, 0, .40, -.10, .10), Matrix.Translation((0, .48, 0)))
@front('trash', (18, -14))
def trash():
    turned([(.50, -.94), (.64, .34)], 'steel', sharp=True); [pipe([(.51 * math.cos(a), -.88, .51 * math.sin(a)), (.635 * math.cos(a), .26, .635 * math.sin(a))], .035, 'iron') for a in (math.pi * 2 * i / 12 for i in range(12))]; turned([(.74, .36), (.74, .48), (.40, .60), (.02, .64)], 'steel', sharp=True); pipe([(x, y, 0) for x, y in ring(0, .60, .22, 12, 0, 180)], .060, 'iron')
@game('landinfo', 1.75, (.5, .5, -.02))
def landinfo(): ground(((0, 1, 0, 'grass'),)); house(.10, .46, .12, .46, .26, .20, 'plaster', 'tile', 'y', 1); fir(.24, .80, 0, .62); fir(.80, .22, 0, .56)
@front('picker', (-6, -8))
def picker():
    d = Vector((1, 1, 0)).normalized(); P = lambda t: tuple(d * t); pipe([P(-.98), P(-.60)], .065, 'sky'); pipe([P(-.62), P(.22)], .165, 'sky'); pipe([P(-.60), P(-.18)], .172, 'red'); part(lambda: turned([(.34, 0), (.34, .16)], 'steel', n=32, sharp=True), Matrix.Translation(P(.20)) @ d.to_track_quat('Y', 'Z').to_matrix().to_4x4()); pipe([P(.44), P(.98)], .235, 'dark'); ball((-.78, -.90, .0), .10, 'red')
def monitor(f): shape(rounded(rect(-.95, .95, -.46, .86), .08), -.14, .06, 'dark', bevel=.04); shape(rounded(rect(-.82, .82, -.33, .73), .03), .04, .08, 'screen', bevel=.008); f(); shape([(-.18, -.44), (.18, -.44), (.26, -.80), (-.26, -.80)], -.10, .0, 'iron', bevel=.02); shape(rounded(rect(-.52, .52, -.94, -.78), .05), -.20, .20, 'iron', bevel=.03)
@front('screensaver', (-10, -14))
def screensaver(): monitor(lambda: (shape([(x - .08, y) for x, y in ring(0, .20, .36, 40, 52, 308)] + [(x + .14, y) for x, y in ring(0, .20, .30, 40, 292, 68)], .08, .14, 'amber', bevel=.02), [star(x, y, r, .08, .11, 'white', .40) for x, y, r in ((.46, .46, .15), (.56, -.04, .10), (-.62, .50, .09))]))
@front('console', (-10, -14))
def console(): shape(rounded(rect(-.95, .95, -.78, .80), .09), -.14, .04, 'term', bevel=.04); shape(rounded(rect(-.95, .95, .50, .80), .08), .0, .07, 'steel', bevel=.02); [ball((x, .65, .08), .07, m, .5) for x, m in ((-.74, 'red'), (-.52, 'amber'), (-.30, 'green'))]; pipe([(-.66, .22, .08), (-.32, -.06, .08), (-.66, -.34, .08)], .072, 'lime'); shape(rounded(rect(-.12, .48, -.44, -.30), .03), .04, .12, 'lime', bevel=.02)
@front('debug', (14, -14))
def debug():
    for s in (-1, 1): [pipe([(s * .36, y, .02), (s * .72, y + e, .10), (s * .94, y + 2.0 * e, -.06)], .055, 'dark') for y, e in ((.30, .14), (-.06, .0), (-.42, -.14))]; pipe([(s * .12, .66, .0), (s * .34, .94, .10)], .040, 'dark')
    part(lambda: ball((0, 0, 0), .60, 'red', .62, 40), Matrix.Translation((0, -.16, 0)) @ Matrix.Diagonal((1.0, 1.22, 1, 1))); ball((0, .56, .02), .32, 'dark', .8); pipe([(0, .42, .35), (0, -.16, .40), (0, -.84, .14)], .035, 'dark'); [ball((x, y, z), .135, 'dark', .4) for x, y, z in ((-.28, .14, .30), (.28, .14, .30), (-.30, -.34, .27), (.30, -.34, .27))]
@front('screenshot', (-10, -18))
def screenshot():
    shape(rounded([(-.95, -.62), (.95, -.62), (.95, .44), (.46, .44), (.32, .68), (-.32, .68), (-.46, .44), (-.95, .44)], .08), -.26, .20, 'iron', bevel=.06); shape(rounded(rect(-.95, .95, -.10, .10), .02), -.27, .215, 'steel', bevel=.01); T = lambda p, m, z=.20: turned([(r, h) for r, h in p], m, (0, -.08, z), 'z', 40, True); T([(.50, 0), (.50, .16)], 'steel'); T([(.42, .16), (.42, .24)], 'dark'); T([(.32, .24), (.20, .28), (.02, .30)], 'water'); ball((.12, .06, .48), .06, 'white', .5)
    shape(rounded(rect(.56, .82, .18, .34), .03), .20, .23, 'white', bevel=.01); shape(rounded(rect(-.84, -.58, .42, .56), .03), -.12, .08, 'red', bevel=.03)
@front('framerate', (-10, -14))
def framerate():
    c = (0, -.12); shape(ring(*c, .80), -.14, .06, 'steel', bevel=.06); shape(ring(*c, .64), .04, .10, 'white', bevel=.01); [shape(rect(x - .035, x + .035, y - .035, y + .035), .10, .115, 'ink', bevel=.003) for x, y in ((0, .40), (.52, -.12), (0, -.64), (-.52, -.12))]; pipe([(*c, .16), (.30, .24, .16)], .062, 'red'); turned([(.10, .10), (.10, .20)], 'dark', (*c, 0), 'z', 24, True); shape(rounded(rect(-.12, .12, .64, .86), .03), -.10, .06, 'iron', bevel=.03); shape(rounded(rect(-.22, .22, .82, .96), .04), -.14, .10, 'red', bevel=.04)
    part(lambda: shape(rounded(rect(-.09, .09, -.12, .12), .03), -.10, .06, 'iron', bevel=.03), Matrix.Translation((.62, .56, 0)) @ Matrix.Rotation(math.radians(-45), 4, 'Z'))
@front('keys', (22, -16))
def keys():
    def key(x, y, w): shape(rounded(rect(x - w, x + w, y - .40, y + .40), .10), -.26, .04, 'pale', bevel=.06); shape(rounded(rect(x - w + .10, x + w - .10, y - .28, y + .32), .08), .0, .12, 'white', bevel=.03)
    key(-.44, .44, .48); key(.52, .44, .40); key(0, -.46, .90); arrow(-.44, .24, -.44, .70, .18, .44, .12, .16, 'blue', .01); star(.52, .46, .22, .12, .16, 'amber'); shape(rounded(rect(-.50, .50, -.50, -.40), .02), .12, .15, 'ink', bevel=.01)
@front('about', (-14, -16))
def about_(): shape(ring(0, 0, .95), -.16, .10, 'white', bevel=.07); shape(ring(0, 0, .82), .02, .15, 'green', bevel=.05); shape(ring(0, .42, .16), .14, .23, 'white', bevel=.03); shape(rounded(rect(-.14, .14, -.56, .14), .04), .14, .23, 'white', bevel=.03)

# ---- the building windows. A piece of track, road or water lies on a strip of land; a is its direction, 0 runs like the ribbon's track
def track(L=1.24, w=.40, n=5, **k): O.way(-L / 2, L / 2, 0, .86 * w, n, **k)
def street(L=1.24, w=.40):
    box(-L / 2, L / 2, -w, w, -.16, 0, 'asphalt', .012); [box(-L / 2, L / 2, s * (w - .045) - .045, s * (w - .045) + .045, -.03, .035, 'curb', .008) for s in (-1, 1)]; [box(x - .12, x + .12, -.038, .038, 0, .006, 'line') for x in ((-L / 2 + .16), 0, L / 2 - .16)]
def tramline(L=1.24, w=.40):
    box(-L / 2, L / 2, -w, w, -.16, 0, 'asphalt', .012); box(-L / 2, L / 2, -.20, .20, 0, .008, 'paving'); [box(-L / 2, L / 2, s * (w - .045) - .045, s * (w - .045) + .045, -.03, .035, 'curb', .008) for s in (-1, 1)]; [O.tram_rail(-L / 2, L / 2, y) for y in (-.15, .15)]
def lying(f, a, x=.5, y=.5, z=0): part(f, Matrix.Translation((x, y, z)) @ Matrix.Rotation(math.radians(a), 4, 'Z'))
NS = tuple(float(q) if '.' in q else int(q) for q in os.environ.get('NS', '4 .012').split())      # the track that runs straight up: seen along its sleepers' long sides, they need more room between them
for kind, f in (('rail', track), ('road', street), ('tram', tramline)):
    for d, a in (('x', 0), ('y', 90)) + ((('ns', 45), ('ew', 135)) if kind == 'rail' else ()): game('%s-%s' % (kind, d), 1.60, (.5, .5, -.04), 38)(lambda f=f, a=a, d=d: lying((lambda: track(n=NS[0], deep=NS[1])) if d == 'ns' else f, a))
def crossing(f):
    lying(f, 0); lying(f, 90, z=.002)
game('auto-rail', 1.62, (.5, .5, -.04), 38)(lambda: [lying(lambda: track(1.30, .33, 7, only=lambda x: abs(x) > .30), a, z=z) for a, z in ((0, 0), (90, .003))])
game('auto-road', 1.62, (.5, .5, -.04), 38)(lambda: (lying(lambda: box(-.65, .65, -.30, .30, -.16, 0, 'asphalt', .012), 0), lying(lambda: box(-.65, .65, -.30, .30, -.16, .001, 'asphalt', .012), 90), [lying(lambda: box(-.12, .12, -.035, .035, .0, .008, 'line'), a, .5 + x, .5 + y) for a, x, y in ((0, -.46, 0), (0, .46, 0), (90, 0, -.46), (90, 0, .46))], [box(.5 + sx * .30 - (.0 if sx > 0 else .35), .5 + sx * .30 + (.35 if sx > 0 else 0), .5 + sy * .30 - .035, .5 + sy * .30 + .035, -.03, .035, 'curb', .006) for sx in (-1, 1) for sy in (-1, 1)], [box(.5 + sx * .30 - .035, .5 + sx * .30 + .035, .5 + sy * .30 - (.0 if sy > 0 else .35), .5 + sy * .30 + (.35 if sy > 0 else 0), -.03, .035, 'curb', .006) for sx in (-1, 1) for sy in (-1, 1)]))
game('auto-tram', 1.62, (.5, .5, -.04), 38)(lambda: (lying(lambda: box(-.65, .65, -.30, .30, -.16, 0, 'asphalt', .012), 0), lying(lambda: box(-.65, .65, -.30, .30, -.16, .001, 'asphalt', .012), 90), [lying(lambda: [O.tram_rail(-.65, .65, y) for y in (-.13, .13)], a, z=.002 * (a > 0)) for a in (0, 90)]))
@game('poly-rail', 1.72, (.5, .5, .02), 38)
def poly_rail():
    p = [(1.12, .10), (.62, .22), (.34, .58), (.20, 1.10)]; q = [Vector((x, y)) for x, y in p]; s = smooth(p, 10); w = .20
    L, R = [], []
    for i, v in enumerate(s): d = (Vector(s[min(i + 1, len(s) - 1)]) - Vector(s[max(i - 1, 0)])).normalized(); n_ = Vector((-d.y, d.x)); L.append(Vector(v) + n_ * w); R.append(Vector(v) - n_ * w)
    under, more, wood, side, top, sw, rw, rh, five = O.TRACKS[O.TRACK]; at = lambda i, t: L[i] * (1 - t) + R[i] * t; lane = lambda a, b, z0, z1, m: slab([tuple(at(i, a)) for i in range(len(s))] + [tuple(at(i, b)) for i in range(len(s))][::-1], z0, z1, m)
    if under: lane(-.12, 1.12, -.10, 0, under)
    for i in range(1, len(s) - 1, 4 if five == 5 else 5):
        a, b = at(i, 0), at(i, 1); d = (b - a).normalized(); q_ = Vector((-d.y, d.x)) * sw * .8; slab([tuple(v) for v in (a + q_, a - q_, b - q_, b + q_)], -.01 if under else -.045, .035, wood, .006)
    for t in (.23, .77): lane(t - .10, t + .10, .035, .035 + rh * .9, side); lane(t - .072, t + .072, .034 + rh * .9, .043 + rh * .9, top)
    [ball((v.x, v.y, .18), .115, 'blue') for v in q]
def bomb(iron, shine, neck):                         # the bomb of this game: a ball of iron with a thick neck, a fuse and a spark
    r = .80; c = (-.14, -.20, 0); turned([(r * math.sin(math.radians(a)) + 1e-4, -r * math.cos(math.radians(a))) for a in range(0, 181, 5)], iron, c, n=96)
    n = Vector((-.47, .52, .71)).normalized(); part(lambda: ball((0, 0, 0), .15, shine, .10, 48), Matrix.Translation(Vector(c) + n * r * .992) @ Matrix.Rotation(math.radians(41), 4, n) @ n.to_track_quat('Z', 'Y').to_matrix().to_4x4() @ Matrix.Diagonal((1.75, 1, 1, 1)))     # a soft shine, so that it looks round when it is small
    part(lambda: (turned([(.05, r - .12), (.31, r - .12), (.31, r + .10), (.05, r + .12)], neck, n=48, sharp=True), turned([(.325, r - .08), (.325, r - .03)], 'dark', n=48, sharp=True), turned([(.05, r + .08), (.21, r + .10), (.21, r + .17), (.05, r + .18)], 'dark', n=48, sharp=True)), Matrix.Translation(c) @ Matrix.Rotation(math.radians(-36), 4, 'Z'))
    pipe([(x, y, 0) for x, y in smooth([(.42, .55), (.50, .70), (.62, .80), (.76, .76)])], .055, 'rope')
    x, y = .80, .74; k = 9; shape(rounded([(x + q * math.cos(math.radians(80 + 180 * i / k)), y + q * math.sin(math.radians(80 + 180 * i / k))) for i in range(2 * k) for q in (((.36 if i % 4 else .44) if i % 2 == 0 else .19),)], .015), .02, .12, 'spark', bevel=.02); star(x, y, .25, .10, .20, 'amber', .50); ball((x, y, .19), .085, 'white')
@front('demolish', (-10, -14))
def demolish(): bomb('bomb', 'shine', 'steel')
def shed(ground_, wall, roof, door=None):
    ground_(); house(.02, .66, .14, .86, .46, .24, wall, roof, 'x', 0); box(.655, .668, .26, .74, 0, .40, 'dark'); [box(.655, .69, a, b, 0, h, 'white') for a, b, h in ((.22, .27, .42), (.73, .78, .42))]; box(.655, .69, .22, .78, .40, .45, 'white')
    [box(x, x + .10, .86, .868, .16, .30, 'pane') for x in (.12, .30, .48)]
@game('depot-rail', 1.72, (.58, .5, .16))
def depot_rail(): shed(lambda: (box(-.02, .72 if not O.TRACKS[O.TRACK][0] else 1.12, .08, .92, -.13, 0, O.under_track(), .012), O.way(.72, 1.12, .5, .27, 3, 0, bed=not O.TRACKS[O.TRACK][0], over=0, thin=.9), O.way(.60, .74, .5, .27, 2, 0, bed=False, over=0, only=lambda x: False, thin=.9)), 'brick2', 'slate')
@game('depot-road', 1.72, (.58, .5, .16))
def depot_road(): shed(lambda: (box(-.02, 1.10, .08, .92, -.16, 0, 'asphalt', .012), [box(x, x + .14, .47, .53, 0, .008, 'line') for x in (.74, .94)]), 'plaster', 'tile'); box(.668, .676, .27, .73, .24, .40, 'steel')
@game('depot-ship', 1.72, (.58, .5, .16))
def depot_ship(): shed(lambda: (box(-.02, 1.10, .02, .98, -.20, -.04, 'water', .012), box(-.02, .68, .08, .92, -.20, .0, 'stone', .012)), 'wood2', 'navy'); part(lambda: ship(False), Matrix.Translation((.86, .50, -.05)) @ Matrix.Diagonal((.40, .60, .60, 1)))
@game('waypoint', 1.70, (.5, .5, .24), 34)
def waypoint():
    lying(lambda: track(1.24, .36), 0); turned([(.012, .10), (.17, .56), (.235, .74), (.20, .90), (.10, .98), (.01, 1.0)], 'red', (.5, .5, 0), 'z', 40); ball((.62, .62, .76), .115, 'white')
def canopy(x0, x1, y0, y1, h, m): box(x0, x1, y0, y1, h, h + .05, m, .015); [box(x - .022, x + .022, (y0 + y1) / 2 - .022, (y0 + y1) / 2 + .022, .10, h, 'steel') for x in (x0 + .16, (x0 + x1) / 2, x1 - .16)]
@game('rail-station', 2.75, (.5, .5, .30))
def rail_station():
    box(-.42, 1.56, -.20, 1.20, -.16, 0, O.under_track(), .012); [box(-.42, 1.56, a, b, 0, .10, 'curb', .012) for a, b in ((-.20, .04), (.40, .60), (.96, 1.20))]; [box(-.42, 1.56, y - .016, y + .016, .10, .106, 'yellow') for y in (.02, .42, .58, .98)]
    for c in (.22, .78): O.way(-.42, 1.56, c, .16, 11, 0, bed=False, over=0, thin=.62)
    arc = lambda r, k=.86: [(.5 + r * math.cos(t), .10 + k * r * math.sin(t)) for t in (math.pi * i / 28 for i in range(29))]; prism(arc(.72) + arc(.665)[::-1], 'x', -.36, 1.10, 'tile'); [prism(arc(.735) + arc(.655)[::-1], 'x', x, x + .05, 'white') for x in (-.36, .12, .60, 1.06)]
    prism([(.5 + .67 * math.cos(t), .10 + .86 * .67 * math.sin(t)) for t in (math.pi * i / 28 for i in range(29))], 'x', -.35, -.33, 'pane')

@front('signals', (-8, -18))
def signals():
    pipe([(0, -.96, 0), (0, .0, 0)], .075, 'iron'); shape(rounded(rect(-.36, .36, -.94, -.80), .05), -.24, .24, 'stone2', bevel=.04); shape(rounded(rect(-.36, .36, -.36, .95), .30), -.14, .10, 'dark', bevel=.05)
    for y, m in ((.62, 'red'), (.30, 'amber'), (-.02, 'green')): turned([(.15, .08), (.15, .18), (.12, .18)], 'iron', (0, y, 0), 'z', 28, True); ball((0, y, .12), .125, m, .7)
@front('bridge', (6, -14))
def bridge():
    def b():
        f = lambda x: .80 * (1 - (x / 1.62) ** 2); box(-1.96, 1.96, -.20, -.04, -.30, .30, 'iron', .02); box(-1.96, 1.96, -.04, .0, -.24, .24, 'asphalt')
        for z in (-.28, .28): pipe([(x, f(x), z) for x in (-1.62 + 3.24 * i / 28 for i in range(29))], .085, 'red'); [pipe([(x, -.05, z), (x, f(x), z)], .045, 'red') for x in (-1.2, -.8, -.4, 0, .4, .8, 1.2)]; pipe([(-1.62, -.06, z), (1.62, -.06, z)], .065, 'red')
        [box(x - .20, x + .20, -.86, -.18, -.34, .34, 'stone', .03) for x in (-1.62, 1.62)]; box(-1.98, 1.98, -.96, -.80, -.42, .42, 'water', .02)
    part(b, Matrix.Diagonal((.58, .58, .58, 1)))

@game('tunnel-road', 2.25, (.52, .5, .34))
def tunnel_road(): tunnel(lambda x0, x1: (box(.26, x1, .195, .805, -.045, .010, 'asphalt', .004), [box(x, x + .14, .470, .530, .010, .014, 'line') for x in (.50, x0 + .10, x0 + .36)], [box(.69, x1, a, b, -.04, .035, 'curb', .006) for a, b in ((.16, .20), (.80, .84))]))
@game('remove', 1.80, (.54, .5, .36))
def remove():                                        # the bulldozer of the original game: all yellow, two lamps on its roof, a blade of steel, black tracks with a yellow arm along them
    for y0, y1 in ((.02, .25), (.75, .98)):
        o = rounded(rect(-.04, .84, 0, .29), .144, 10); prism(o, 'y', y0, y1, 'dark'); q = [Vector(a) for a in o]; L = [(b - a).length for a, b in zip(q, q[1:] + q[:1])]; T = sum(L); n = 26
        for k in range(n):                           # the plates of the track
            d = T * k / n; e = 0
            while d > L[e]: d -= L[e]; e += 1
            v = q[e] + (q[(e + 1) % len(q)] - q[e]) * (d / L[e]); pipe([(v.x, y0 + .01, v.y), (v.x, y1 - .01, v.y)], .019, 'ink')
        s_ = y1 if y0 > .5 else y0; [turned([(.092, -.02), (.092, .02)], 'yellow', (x, s_, .145), 'y', 28, True) for x in (.11, .69)]; [turned([(.035, -.032), (.035, .032)], 'dark', (x, s_, .145), 'y', 20, True) for x in (.11, .69)]
    box(.10, .99, .985, 1.045, .11, .19, 'yellow', .014); box(.10, .99, -.045, .015, .11, .19, 'yellow', .014)                                          # the arms that hold the blade
    box(.0, .84, .26, .74, .10, .34, 'yellow2', .02); box(.40, .86, .27, .73, .32, .60, 'yellow', .035)                                                 # the frame and the bonnet
    box(.47, .80, .725, .736, .33, .52, 'dark'); [box(x, x + .035, .73, .748, .32, .53, 'yellow', .006) for x in (.535, .625, .715)]                    # its open side
    box(.855, .866, .31, .69, .30, .55, 'dark'); [box(.86, .884, y, y + .055, .29, .565, 'yellow', .008) for y in (.30, .395, .49, .585, .655)]         # the grille
    pipe([(.66, .40, .58), (.66, .40, .80)], .036, 'dark')
    box(-.02, .42, .22, .78, .32, .60, 'yellow', .03); [box(x, x + .06, y, y + .06, .56, .97, 'yellow', .012) for x in (-.02, .36) for y in (.22, .72)]                    # the cab
    box(.0, .40, .24, .76, .58, .95, 'cab'); box(.17, .22, .765, .782, .58, .95, 'yellow', .006); box(.395, .412, .475, .525, .58, .95, 'yellow', .006); box(.03, .15, .775, .79, .37, .57, 'cab')
    box(-.06, .46, .18, .82, .95, 1.05, 'yellow', .035); [(turned([(.045, 1.03), (.045, 1.10), (.025, 1.13)], 'lamp', (x, y, 0), 'z', 24)) for x, y in ((.38, .28), (.38, .72))]
    a = [(1.13, .0), (1.05, .10), (1.02, .22), (1.03, .34), (1.09, .47)]; a = [tuple(v) for v in smooth(a, 6)]; prism(a + [(x - .05, z) for x, z in a[::-1]], 'y', -.06, 1.06, 'blade'); prism([(1.155, -.02), (1.085, .085), (1.055, .085), (1.115, -.02)], 'y', -.06, 1.06, 'edge')
    k = [(1.17, -.03), (1.075, .10), (1.045, .22), (1.055, .35), (1.115, .50), (.97, .50), (.95, .10), (1.0, -.03)]; prism(k, 'y', 1.055, 1.105, 'yellow'); prism(k, 'y', -.105, -.055, 'yellow')
    pipe([(.90, .16, .34), (.90, .16, .66)], .045, 'yellow'); pipe([(.90, .16, .62), (.99, .16, .40)], .028, 'steel-top')
@game('bus-stop', 1.78, (.5, .5, .24))
def bus_stop():                                      # a shelter with a tilted roof, the sign beside it
    box(0, 1, .0, .62, -.16, .035, 'paving', .012); box(0, 1, .62, 1.0, -.16, 0, 'asphalt', .012); box(0, 1, .56, .62, -.16, .04, 'curb', .008); [box(x, x + .16, .795, .825, 0, .006, 'line') for x in (.10, .42, .74)]
    z = lambda y: .56 + (y - .06) * .36; box(.06, .68, .08, .105, .035, z(.08), 'glass'); box(.045, .07, .10, .40, .035, .56, 'glass')
    for x in (.07, .67): [box(x - .020, x + .020, y - .020, y + .020, .035, z(y), 'iron') for y in (.095, .43)]
    prism([(.0, z(.0)), (.56, z(.56)), (.56, z(.56) + .055), (.0, z(.0) + .055)], 'x', .0, .74, 'blue'); prism([(.545, z(.545) - .004), (.572, z(.572) - .004), (.572, z(.572) + .062), (.545, z(.545) + .062)], 'x', -.005, .745, 'white')
    box(.16, .58, .15, .27, .16, .20, 'wood', .01); [box(x, x + .03, .18, .24, .035, .16, 'iron') for x in (.22, .49)]
    pipe([(.95, .30, .03), (.95, .30, .76)], .024, 'steel'); box(.936, .964, .18, .42, .50, .80, 'signblue', .008); box(.964, .972, .215, .385, .565, .735, 'white'); box(.972, .977, .245, .355, .61, .69, 'coal')
@game('truck-stop', 1.72, (.5, .5, .16))
def truck_stop():
    box(0, 1, 0, .60, -.16, .16, 'stone', .012); box(0, 1, .60, 1.0, -.16, 0, 'asphalt', .012); [box(x, x + .125, .600, .608, .02, .13, 'yellow' if i % 2 else 'dark') for i, x in enumerate(k / 8 for k in range(8))]
    for x, y, z in ((.06, .10, .16), (.06, .10, .44), (.42, .16, .16)): box(x, x + .28, y, y + .28, z, z + .28, 'wood', .012); [box(x - .008, x + .288, y + .282, y + .290, z + q, z + q + .05, 'wood2') for q in (.0, .23)]; [box(x + .282, x + .290, y - .008, y + .288, z + q, z + q + .05, 'wood2') for q in (.0, .23)]
    part(lambda: (box(0, .24, 0, .22, 0, .20, 'blue', .02), box(.24, .27, .02, .20, 0, .22, 'iron')), Matrix.Translation((.74, .16, .16)))
@front('one-way', (-8, -14))
def one_way(): pipe([(0, -.96, -.05), (0, .10, -.05)], .070, 'steel'); shape(rounded(rect(-.86, .86, -.24, .94), .14), -.02, .08, 'white', bevel=.03); shape(rounded(rect(-.77, .77, -.15, .85), .10), .06, .12, 'blue', bevel=.02); arrow(-.58, .35, .62, .35, .24, .66, .11, .16, 'white', .02)
@game('canal', 1.75, (.5, .5, -.06), 42)
def canal():
    ground(((-.02, .12, 0, 'grass'), (.88, 1.02, 0, 'grass'))); [box(0, 1, a, b, -.30, .03, 'stone', .008) for a, b in ((.12, .20), (.80, .88))]; box(0, 1, .20, .80, -.30, -.06, 'water'); [pipe([(x + .30 * t, y + .035 * math.sin(t * math.pi * 2), -.055) for t in (i / 12 for i in range(13))], .013, 'foam') for x, y in ((.10, .36), (.55, .50), (.18, .66), (.62, .30))]
@game('lock', 1.75, (.5, .5, .0), 38)
def lock():
    ground(((-.02, .12, 0, 'grass'), (.88, 1.02, 0, 'grass'))); [box(0, 1, a, b, -.30, .10, 'stone', .008) for a, b in ((.12, .22), (.78, .88))]; box(0, .44, .22, .78, -.30, .04, 'water'); box(.44, 1, .22, .78, -.30, -.16, 'water')
    for s in (-1, 1): part(lambda: (box(0, .335, -.035, .035, -.30, .14, 'wood', .008), box(-.10, .36, -.045, .045, .14, .20, 'dark', .008), box(.02, .32, .036, .044, -.10, -.05, 'iron')), Matrix.Translation((.40, .5 - s * .30, 0)) @ Matrix.Rotation(math.radians(s * 66), 4, 'Z'))
@game('dock', 1.85, (.5, .5, .14))
def dock():
    box(0, 1, 0, 1, -.24, -.06, 'water', .01); box(0, 1, 0, .46, -.24, .06, 'stone', .015); box(0, 1, .40, .46, .06, .075, 'yellow'); part(lambda: ship(False), Matrix.Translation((.48, .74, -.06)) @ Matrix.Diagonal((.56, .68, .68, 1)))
    pipe([(.16, .20, .06), (.16, .20, .86)], .040, 'orange'); pipe([(.16, .06, .80), (.16, .74, .80)], .032, 'orange'); pipe([(.16, .20, .98), (.16, .74, .80)], .016, 'iron'); pipe([(.16, .20, .86), (.16, .20, .98)], .026, 'orange'); pipe([(.16, .70, .80), (.16, .70, .52)], .012, 'dark'); box(.08, .24, .62, .78, .38, .52, 'wood', .01); box(.60, .86, .10, .32, .06, .26, 'blue', .012)
@game('buoy', 1.55, (0, 0, .34))
def buoy():
    turned([(.62, -.10), (.62, 0)], 'water', (0, 0, 0), 'z', 48, True); turned([(.40, .0), (.40, .012)], 'foam', (0, 0, 0), 'z', 40, True); turned([(.27, 0), (.33, .10), (.33, .24), (.27, .32)], 'red', (0, 0, 0), 'z', 40, True); turned([(.27, .32), (.20, .54)], 'white', (0, 0, 0), 'z', 40, True); turned([(.20, .54), (.13, .76)], 'red', (0, 0, 0), 'z', 40, True); turned([(.15, .76), (.15, .80)], 'dark', (0, 0, 0), 'z', 32, True); ball((0, 0, .88), .10, 'yellow'); turned([(.12, .95), (.02, 1.02)], 'dark', (0, 0, 0), 'z', 32, True)
@game('river', 1.75, (.5, .5, -.06), 42)
def river():
    box(0, 1, 0, 1, -.26, -.07, 'soil'); c = lambda t: .5 + .20 * math.sin(t * math.pi * 2 + .3); w = .15; n = 24; L = [(i / n, c(i / n) - w) for i in range(n + 1)]; R = [(i / n, c(i / n) + w) for i in range(n + 1)]; far = lambda q: [(x * 1.006, y) for x, y in q]
    slab([(0, 0), (1, 0)] + L[::-1], -.03, 0, 'grass'); slab(R + [(1, 1), (0, 1)], -.03, 0, 'grass'); slab(far(L) + far(R)[::-1], -.255, -.045, 'water'); [slab([(x, y) for x, y in e] + [(x, y + d) for x, y in e][::-1], -.03, .006, 'sand') for e, d in ((L, -.05), (R, .05))]; [pipe([(t + .08 * k, c(t + .08 * k) + o, -.040) for k in (0, .5, 1, 1.5, 2)], .012, 'foam') for t, o in ((.10, -.04), (.45, .05), (.74, -.03))]
    tree(.16, .12, .9); tree(.88, .92, .9)
@game('aqueduct', 1.95, (.5, .5, .24))
def aqueduct():
    for x in (-.16, .42, 1.0): box(x, x + .16, .24, .76, 0, .50, 'stone', .012)
    for x in (.0, .58): prism([(x, .50), *[(x + .21 - .21 * math.cos(math.pi * i / 14), .28 + .21 * math.sin(math.pi * i / 14)) for i in range(15)], (x + .42, .50)], 'y', .24, .76, 'stone2')
    box(-.18, 1.18, .20, .80, .49, .58, 'stone', .012); [box(-.18, 1.18, a, b, .58, .70, 'stone', .010) for a, b in ((.20, .28), (.72, .80))]; box(-.17, 1.17, .28, .72, .58, .65, 'water'); [pipe([(x + .24 * t, .5 + y + .025 * math.sin(t * 6.3), .655) for t in (i / 10 for i in range(11))], .011, 'foam') for x, y in ((-.05, .06), (.40, -.08), (.82, .05))]; box(-.24, 1.24, .10, .90, -.05, 0, 'grass', .01)
def relief(h):                                       # land with a hill, or with a hollow whose bottom is bare earth
    box(0, 1, 0, 1, -.46, min(0, h) - .012, 'soil'); n = 40; g = lambda x, y: max(0, 1 - ((x - .5) ** 2 + (y - .5) ** 2) / .20); f = (lambda x, y: h * max(0, math.sin(math.pi * x) * math.sin(math.pi * y)) ** 1.3) if h > 0 else (lambda x, y: h * min(1, 2.2 * g(x, y) ** 1.2)); P = [(i / n, j / n) for j in range(n + 1) for i in range(n + 1)]
    F = [(i + (n + 1) * j, i + 1 + (n + 1) * j, i + n + 2 + (n + 1) * j, i + n + 1 + (n + 1) * j) for i in range(n) for j in range(n)]; low = lambda q: sum(f(*P[k]) for k in q) / 4 < -.03
    [mesh([(x, y, f(x, y)) for x, y in P], [q for q in F if low(q) == t], m, True) for t, m in ((False, 'grass'), (True, 'dirt')) if any(low(q) == t for q in F)]; [box(a, b, c, d, min(0, h) - .02, .0, 'soil') for a, b, c, d in ((0, 1, .985, 1.0), (.985, 1.0, 0, 1))]
game('raise', 1.70, (.5, .5, .06), 34)(lambda: relief(.46))
game('lower', 1.70, (.5, .5, -.12), 42)(lambda: relief(-.34))
game('flat', 1.70, (.5, .5, -.10), 38)(lambda: ground(((0, 1, 0, 'grass'),)))
@front('ruler', (-10, -10))
def ruler():
    a = math.radians(38); T = lambda pts: [(x * math.cos(a) - y * math.sin(a), x * math.sin(a) + y * math.cos(a)) for x, y in pts]; shape(T(rounded(rect(-1.16, 1.16, -.30, .30), .05)), -.08, .08, 'yellow', bevel=.03); [shape(T(rect(-1.04 + .16 * i - .018, -1.04 + .16 * i + .018, .28 - (.30 if i % 4 == 0 else .16), .28)), .08, .092, 'ink', bevel=.003) for i in range(14)]
def tarmac(): ground(((0, 1, 0, 'asphalt'),))
game('air-tile', 1.70, (.5, .5, -.10), 38)(lambda: (tarmac(), box(.485, .515, 0, 1, 0, .006, 'paving'), box(0, 1, .485, .515, 0, .006, 'paving')))
@game('air-tracks', 1.70, (.5, .5, -.10), 38)
def air_tracks(): tarmac(); [pipe(p, .042, 'yellow') for p in ([(0, .5, .004), (.5, .5, .004), (1, .5, .004)], [(x, y, .005) for x, y in smooth([(.10, .5), (.36, .54), (.47, .70), (.5, 1.0)], 8)], [(x, y, .005) for x, y in smooth([(.90, .5), (.64, .54), (.53, .70), (.5, 1.0)], 8)])]
def terminal(): box(.08, .92, .08, .62, 0, .40, 'white', .02); box(.08, .928, .60, .628, .08, .30, 'front'); box(.915, .928, .12, .58, .08, .30, 'front'); box(.04, .96, .04, .68, .40, .46, 'navy', .015); box(.30, .70, .16, .44, .46, .60, 'white', .015); box(.30, .708, .16, .448, .50, .56, 'front')
@game('air-infra', 1.90, (.5, .5, .10))
def air_infra(): turned([(.80, -.08), (.80, 0)], 'asphalt', (.5, .5, 0), 'z', 48, True); pipe([(.5 + .74 * math.cos(t), .5 + .74 * math.sin(t), .02) for t in (math.pi * 2 * i / 60 for i in range(60))], .045, 'blue', True); terminal()
@game('air-infra-no', 1.70, (.5, .5, .06))
def air_infra_no(): tarmac(); terminal()
@game('runway', 1.75, (.5, .5, -.08), 38)
def runway(): ground(((-.02, .14, 0, 'grass'), (.14, .86, .01, 'asphalt'), (.86, 1.02, 0, 'grass'))); [box(.72, .98, .20 + .12 * i, .27 + .12 * i, .01, .018, 'line') for i in range(6) if i != 5]; [box(x, x + .20, .465, .535, .01, .018, 'line') for x in (.04, .38)]; [box(0, 1, y - .012, y + .012, .01, .018, 'line') for y in (.165, .835)]
@game('apron', 1.70, (.5, .5, .02))
def apron(): tarmac(); [pipe([(.5, 0, .004), (.5, 1, .004)], .022, 'yellow')]; part(plane, Matrix.Translation((.48, .50, .06)) @ Matrix.Diagonal((.56, .56, .62, 1)))
def letter_h(z, k=1.0): turned([(.40 * k, z), (.40 * k, z + .008)], 'line', (.5, .5, 0), 'z', 48, True); turned([(.335 * k, z), (.335 * k, z + .010)], 'asphalt', (.5, .5, 0), 'z', 48, True); [part(lambda: [box(a, b, c, d, z, z + .016, 'line') for a, b, c, d in ((-.17 * k, .17 * k, -.155 * k, -.085 * k), (-.17 * k, .17 * k, .085 * k, .155 * k), (-.035 * k, .035 * k, -.10 * k, .10 * k))], Matrix.Translation((.5, .5, 0)) @ Matrix.Rotation(math.radians(45), 4, 'Z'))]
game('helipad', 1.70, (.5, .5, -.10), 42)(lambda: (tarmac(), letter_h(0, 1.12)))
@game('heliport', 1.75, (.5, .5, .22), 36)
def heliport(): box(.16, .84, .16, .84, 0, .46, 'plaster', .015); [box(.84, .848, a, a + .12, .12, .32, 'front') for a in (.24, .44, .64)]; [box(a, a + .12, .84, .848, .12, .32, 'front') for a in (.24, .44, .64)]; box(.02, .98, .02, .98, .46, .54, 'asphalt', .012); [box(a, b, c, d, .54, .556, 'yellow') for a, b, c, d in ((.02, .98, .02, .06), (.02, .98, .94, .98), (.02, .06, .02, .98), (.94, .98, .02, .98))]; letter_h(.54, .98); box(-.06, 1.06, -.06, 1.06, -.10, 0, 'grass', .01)
@game('hangar', 1.78, (.56, .5, .20))
def hangar():
    box(-.04, 1.12, .0, 1.0, -.16, 0, 'asphalt', .012); [pipe([(.72, .5, .004), (1.12, .5, .004)], .020, 'yellow')]; arc = lambda r, k=1.05: [(.5 + r * math.cos(t), k * r * math.sin(t)) for t in (math.pi * i / 28 for i in range(29))]
    prism(arc(.46) + arc(.42)[::-1], 'x', .0, .66, 'mint'); prism(arc(.425), 'x', .0, .60, 'dark'); [prism(arc(.472) + arc(.44)[::-1], 'x', x, x + .04, 'white') for x in (.0, .20, .40, .623)]; box(.60, .67, .06, .16, 0, .30, 'steel', .008); box(.60, .67, .84, .94, 0, .30, 'steel', .008)
    part(plane, Matrix.Translation((.62, .5, .02)) @ Matrix.Diagonal((.34, .38, .46, 1)))
@front('routes', (-12, -14))
def routes():
    shape(rounded(rect(-.94, .94, -.80, .80), .08), -.10, .0, 'land', bevel=.03); [pipe([(x, y, .05) for x, y in p], .075, m) for p, m in (([(-.76, -.50), (-.20, -.50), (.30, .10), (.76, .10)], 'red'), ([(-.70, .50), (-.10, .50), (.36, -.16), (.36, -.60)], 'blue'))]
    [(turned([(.165, .02), (.165, .15)], 'dark', (x, y, 0), 'z', 28, True), turned([(.105, .15), (.105, .18)], 'white', (x, y, 0), 'z', 28, True)) for x, y in ((-.76, -.50), (.76, .10), (-.70, .50), (.36, -.60), (.21, .02))]
@front('catenary', (-8, -16))
def catenary():
    pipe([(-.62, -.94, 0), (-.62, .90, 0)], .075, 'iron'); pipe([(-.62, .70, 0), (.52, .70, 0)], .050, 'iron'); pipe([(-.62, .20, 0), (.30, .70, 0)], .040, 'iron'); [turned([(.10, a), (.10, a + .07)], 'brick2', (.40, 0, 0), 'y', 20, True) for a in (.42, .53)]; pipe([(.40, .70, 0), (.40, .38, 0)], .030, 'iron'); pipe([(-.96, .36, .0), (.40, .36, 0), (.98, .36, 0)], .040, 'copper')
    shape(rounded([(.36, .16), (-.12, -.42), (.18, -.42), (-.06, -.94), (.62, -.22), (.30, -.22), (.62, .16)], .03), -.10, .12, 'amber', bevel=.04)
TRI = lambda x, s=1: rounded([(x - s * .42, -.70), (x + s * .42, 0), (x - s * .42, .70)][::s], .09)
@front('m-play', (-14, -16))
def m_play(): shape(rounded([(-.58, -.84), (.86, 0), (-.58, .84)], .12), -.15, .15, 'amber', bevel=.07)
@front('m-stop', (-14, -16))
def m_stop(): shape(rounded(rect(-.70, .70, -.70, .70), .12), -.15, .15, 'amber', bevel=.07)
@front('m-next', (-14, -16))
def m_next(): shape(TRI(-.46), -.15, .15, 'amber', bevel=.07); shape(TRI(.30), -.15, .15, 'amber', bevel=.07); shape(rounded(rect(.70, .94, -.72, .72), .07), -.15, .15, 'amber', bevel=.06)
@front('m-prev', (-14, -16))
def m_prev(): shape(TRI(.46, -1), -.15, .15, 'amber', bevel=.07); shape(TRI(-.30, -1), -.15, .15, 'amber', bevel=.07); shape(rounded(rect(-.94, -.70, -.72, .72), .07), -.15, .15, 'amber', bevel=.06)
# blueprints
def sheet_(): shape(rounded(rect(-.90, .90, -.90, .90), .08), -.08, .04, 'plan', bevel=.03)
@front('bp-paste', (-12, -14))
def bp_paste():
    shape(rounded(rect(-.84, .56, -.86, .82), .08), -.14, -.02, 'wood', bevel=.03); shape(rounded(rect(-.42, .14, .64, .96), .06), .0, .13, 'steel', bevel=.03); shape(rounded(rect(-.36, .92, -.96, .46), .06), .04, .14, 'plan', bevel=.02); c = (.82, -.86); A = lambda r, a: (c[0] + r * math.cos(math.radians(a)), c[1] + r * math.sin(math.radians(a)))
    for i in range(6): a = 96 + 15.6 * i; d = 2.9; shape([A(.44, a - d * 1.5), A(1.06, a - d * .75), A(1.06, a + d * .75), A(.44, a + d * 1.5)], .13, .165, 'sky', bevel=.004)
    for r in (.61, .89): shape(ring(*c, r + .042, 30, 90, 180) + ring(*c, r - .042, 30, 90, 180)[::-1], .14, .20, 'white', bevel=.012)
@front('bp-f', (0, 0))
def bp_f(): sheet_(); shape(rounded([(-.42, -.66), (-.12, -.66), (-.12, -.10), (.34, -.10), (.34, .16), (-.12, .16), (-.12, .42), (.50, .42), (.50, .68), (-.42, .68)], .04), .04, .14, 'white', bevel=.03)
@front('rotate-ccw', (-6, -8))
def rotate_ccw(): shape(rounded(rect(-.36, .36, -.44, .28), .06), -.10, .10, 'plan', bevel=.04); bow(0, -.08, .74, .26, -40, 226, -.13, .13, 'amber', .66, .05)
@front('rotate-cw', (-6, 8))
def rotate_cw(): shape(rounded(rect(-.36, .36, -.44, .28), .06), -.10, .10, 'plan', bevel=.04); bow(0, -.08, .74, .26, 220, -46, -.13, .13, 'amber', .66, .05)
def mirror_(s):                                      # a triangle and its paler image on the other side of a slanting line
    g = lambda p: [(s * x, y) for x, y in p][::s]; shape(rounded(g([(.93, .62), (-.52, .93 - .02), (.93, .93)][::-1]) if False else g([(.93, -.50), (.93, .93), (-.50, .93)]), .06), -.10, .10, 'plan', bevel=.05); shape(rounded(g([(-.93, .50), (-.93, -.93), (.50, -.93)]), .06), -.10, .10, 'sky', bevel=.05)
    [pipe([(s * t, -t, .04), (s * (t + .22), -t - .22, .04)], .055, 'amber') for t in (-.95, -.53, -.11, .31, .73)]
@front('reflect-nwse', (0, 0))
def reflect_a(): mirror_(1)
@front('reflect-nesw', (0, 0))
def reflect_b(): mirror_(-1)
@front('transfer', (-10, -12))
def transfer(): arrow(-.46, -.86, -.46, .90, .38, .94, -.14, .14, 'blue', .06); arrow(.46, .86, .46, -.90, .38, .94, -.14, .14, 'green', .06)
@front('sliders', (-8, -10))
def sliders(): [(shape(rounded(rect(-.94, .94, y - .085, y + .085), .06), -.08, .06, 'pale', bevel=.03), shape(rounded(rect(-.94, x, y - .085, y + .085), .06), -.08, .065, 'blue', bevel=.03), shape(ring(x, y, .23), -.12, .16, 'white', bevel=.05)) for x, y in ((.34, .60), (-.40, 0), (.08, -.60))]
@front('frame', (-8, -10))
def frame():
    for i in range(4): part(lambda: [shape(rounded(rect(x, x + .32, .78, .92), .03), -.08, .08, 'amber', bevel=.03) for x in (-.92, -.42, .08)] + [shape(rounded(rect(.60, .92, .78, .92), .03), -.08, .08, 'amber', bevel=.03)], Matrix.Rotation(math.radians(90 * i), 4, 'Z'))
    shape(rounded(rect(-.54, .54, -.54, .54), .08), -.12, .06, 'plan', bevel=.03); [shape(rect(-.40, .40, y - .05, y + .05), .06, .08, 'plan2', bevel=.004) for y in (.24, -.24)]
# ---- the windows of vehicles, depots and groups
@front('signal-red', (-8, -18))
def signal_red():                                    # it says stop, and nothing else
    pipe([(0, -.96, 0), (0, -.10, 0)], .085, 'iron'); shape(rounded(rect(-.40, .40, -.96, -.80), .05), -.24, .24, 'stone2', bevel=.04); shape(rounded(rect(-.44, .44, -.44, .96), .34), -.16, .10, 'dark', bevel=.06)
    turned([(.27, .08), (.27, .20), (.22, .20)], 'iron', (0, .52, 0), 'z', 32, True); ball((0, .52, .12), .235, 'red', .7); turned([(.27, .08), (.27, .20), (.22, .20)], 'iron', (0, -.02, 0), 'z', 32, True); ball((0, -.02, .10), .21, 'ink', .5)
@front('crate', (24, -30))
def crate_(): O.crate(-.72, .72, -.72, .72, -.72, .72)
@game('wagons', 2.30, (0, 0, .30))
def wagons():
    O.way(-1.22, 1.22, 0, .30, 9)
    for x, m, d in ((-.60, 'tile', 'rose'), (.60, 'navy', 'blue')):
        box(x - .52, x + .52, -.26, .26, .20, .76, m, .03); box(x - .54, x + .54, -.28, .28, .76, .83, 'steel', .03); box(x - .20, x + .20, -.275, .275, .24, .72, d, .02); box(x - .46, x + .46, -.20, .20, .12, .20, 'dark')
        [turned([(.115, -.24), (.115, .24)], 'ink', (x + q, 0, .135), 'y', 28, True) for q in (-.32, .32)]
    box(-.09, .09, -.05, .05, .20, .28, 'dark', .01)
@front('turn', (-10, -14))
def turn():                                          # the traffic sign that allows it
    shape(ring(0, 0, .95), -.14, .04, 'white', bevel=.05); shape(ring(0, 0, .84), .0, .09, 'blue', bevel=.04)
    o = [(.46, -.56), (.46, .10)] + ring(0, .10, .46, 20, 0, 180) + [(-.46, -.10), (-.70, -.10), (-.34, -.62), (.02, -.10), (-.22, -.10), (-.22, .10)] + ring(0, .10, .22, 20, 0, 180)[::-1] + [(.22, -.56)]; shape(o, .07, .17, 'white', bevel=.02)
def figure(x, y, k, m, z0, z1, b=.05): shape([(x + a * k, y + c * k) for a, c in ring(0, .44, .285, 40)], z0, z1, m, bevel=b); shape(rounded([(x + a * k, y + c * k) for a, c in [(.56, -.74)] + ring(0, -.42, .56, 30, 0, 180) + [(-.56, -.74)]], .04, 3), z0, z1, m, bevel=b)
@front('group')
def group():                                         # figures as a sign, in the steel of the cog wheel, so that the mark on them is what is seen first
    [figure(q * .54, .16, .80, 'iron', -.16, .04) for q in (-1, 1)]; figure(0, -.12, 1.0, 'steel', .06, .26)
@front('paint', (-14, -16))
def paint():                                         # a roller with fresh paint
    turned([(.10, -.74), (.27, -.72), (.29, -.68), (.29, .56), (.27, .60), (.10, .62)], 'red', (-.12, .56, 0), 'x', 48, True); turned([(.12, -.78), (.12, .68)], 'steel', (-.12, .56, 0), 'x', 32, True)
    pipe([(.52, .56, 0), (.84, .56, 0), (.84, .08, 0), (-.02, .08, 0), (-.02, -.20, 0)], .055, 'steel'); turned([(.12, -.96), (.17, -.90), (.13, -.40), (.15, -.24), (.09, -.20)], 'wood', (-.02, 0, 0), sharp=True)
@front('shield', (-10, -14))
def shield():
    o = lambda k: [(k * x, k * y + .01) for x, y in smooth([(-.80, .70), (-.36, .78), (0, .94), (.36, .78), (.80, .70), (.78, .10), (.56, -.44), (0, -.96), (-.56, -.44), (-.78, .10), (-.80, .70)], 8)[:-1]]
    shape(o(1.0)[::-1], -.14, .04, 'white', bevel=.05); shape(o(.84)[::-1], .0, .12, 'blue', bevel=.05)
@game('desert', 1.75, (.5, .5, .10))
def desert():
    ground(((0, 1, 0, 'sand'),)); pipe([(.5, .5, 0), (.5, .5, .74)], .095, 'leaf'); [pipe([(.5, .5, h), (.5 + d, .5 - d, h), (.5 + d, .5 - d, t)], .068, 'leaf') for d, h, t in ((.21, .30, .56), (-.21, .22, .46))]; [ball((x, y, 0), r, 'stone', .55) for x, y, r in ((.84, .30, .10), (.24, .80, .08))]
@game('rocks', 1.75, (.5, .5, .04))
def rocks(): ground(((0, 1, 0, 'grass'),)); [part(lambda: ball((0, 0, 0), 1, m, .74, 9), Matrix.Translation((x, y, .02)) @ Matrix.Rotation(q, 4, 'Z') @ Matrix.Diagonal((r, r * .84, r * 1.1, 1))) for x, y, r, q, m in ((.42, .46, .27, .3, 'stone2'), (.72, .66, .19, 1.1, 'stone'), (.70, .28, .15, 2.0, 'stone2'), (.24, .78, .13, .8, 'stone'), (.20, .24, .10, .1, 'stone2'))]
# ---- closer to the pictures the game always had
@front('b-cross', (0, 0))
def b_cross(): cross(0, 0, .92, -.14, .14, 'red', .27)
front('b-next-red', (0, 0))(lambda: arrow(-.92, 0, .95, 0, .62, 1.50, -.14, .14, 'red', .06))
front('b-down-amber', (0, 0))(lambda: arrow(0, .92, 0, -.95, .62, 1.50, -.14, .14, 'amber', .06))
front('b-up-amber', (0, 0))(lambda: arrow(0, -.92, 0, .95, .62, 1.50, -.14, .14, 'amber', .06))
@front('b-paint', (0, 0))
def b_paint():                                       # the roller once more, stouter, so that it is seen beside a vehicle
    turned([(.12, -.78), (.33, -.76), (.37, -.70), (.37, .48), (.33, .54), (.12, .56)], 'red', (-.14, .55, 0), 'x', 48, True)
    pipe([(.42, .55, 0), (.86, .55, 0), (.86, -.04, 0), (.0, -.04, 0), (.0, -.26, 0)], .10, 'iron'); turned([(.17, -.97), (.23, -.90), (.19, -.44), (.21, -.32), (.13, -.26)], 'wood', (.0, 0, 0), sharp=True)
@front('b-back', (0, 0))
def b_back(): bow(0, -.30, .62, .36, 0, 186, -.14, .14, 'amber', .92, .05)
@front('b-tag', (0, 0))
def b_tag():
    part(lambda: (shape(rounded([(-.96, -.52), (.46, -.52), (.98, 0), (.46, .52), (-.96, .52)], .10), -.10, .06, 'paper', [ring(.58, 0, .14, 24)], .04), [shape(rounded(rect(-.76, .22, y - .07, y + .07), .02), .05, .09, 'ink', bevel=.01) for y in (.20, -.20)]), Matrix.Rotation(math.radians(38), 4, 'Z'))
@front('sheet', (-12, -14))
def sheet_of_text():
    shape(rounded(rect(-.74, .74, -.94, .94), .06), -.10, .04, 'paper', bevel=.03); shape(rounded(rect(-.56, .56, .58, .76), .03), .03, .07, 'blue', bevel=.01); [shape(rounded(rect(-.56, w, y - .05, y + .05), .02), .03, .065, 'ink', bevel=.008) for y, w in ((.34, .50), (.12, .56), (-.10, .36), (-.32, .54), (-.54, .44), (-.76, .20))]
if __name__ == '__main__':
    O.FRONT = FRONT; O.GAME = GAME; a = sys.argv[sys.argv.index('--') + 1:]; os.makedirs(a[0], exist_ok=True); part_, parts = (int(q) for q in os.environ.get('PART', '0/1').split('/')); todo = [n for n in (*GAME, *FRONT) if len(a) < 2 or n in a[1:]]
    for name in todo[part_::parts]: s = O.scene(name); s.render.filepath = os.path.join(a[0], name + '.png'); bpy.ops.render.render(write_still=True); print('DONE', name, flush=True)

"""The drawings since version 5.1, in Blender:   blender -b --python-exit-code 1 -P more_objects.py -- <folder> [name]...      needs menu_objects.py and objects.py beside it
What can be done for a town: advertising in three sizes, road works, a statue, a contract, an envelope. Waypoints, depot, stations and tunnel with the track of a tramway, and its crossing with the paving of the single
track. The lorry station as a loading dock. A tramway for the ribbon without its tram. The arrow for levelling, the land that can be bought, with its sign, a house of glass, and what is simpler or white on the mouse pointer.
A bookmark and two padlocks. For the zoning toolbar: the area of a station within a blue ring, the face that says what a town thinks of you, and the two grids for the streets of a town.
Where a name is here and in menu_objects.py, this one counts. menu_order.py and menu_compose.py make the icons of them."""
import os, sys
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import menu_objects as MO
from menu_objects import *
MO_FRONT, MO_GAME = dict(MO.FRONT), dict(MO.GAME); FRONT, GAME = {}, {}; MO.FRONT, MO.GAME = FRONT, GAME
O.C |= {'horn': ((222, 38, 28), .16, 0, .5), 'bell': ((250, 244, 232), .45, 0, .2), 'throat': ((120, 18, 14), .6, 0, .1), 'bronze': ((236, 176, 84), .34, .45, .25), 'bronze2': ((150, 92, 34), .38, .45, .2), 'granite': ((198, 202, 208), .75, 0, .05), 'granite2': ((158, 164, 174), .8, 0, .05), 'seal': ((250, 186, 28), .18, .15, .5), 'flap': ((226, 220, 206), .7, 0, 0), 'fold': ((206, 198, 180), .75, 0, 0), 'pit': ((92, 62, 38), .95, 0, 0), 'heap': ((150, 106, 64), .95, 0, 0)}
# ---- advertising: a red megaphone, and one, two or three waves. The megaphone is as large in all three
def megaphone(n):
    turned([(.20, -.60), (.22, -.36), (.32, -.06), (.50, .20), (.70, .38), (.76, .41), (.76, .47)], 'horn', (0, 0, 0), 'x', 64, True); turned([(.75, .472), (.68, .474), (.46, .22), (.26, .0), (.12, -.14)], 'bell', (0, 0, 0), 'x', 64); turned([(.125, -.139), (.0, -.138)], 'throat', (0, 0, 0), 'x', 32)
    turned([(.24, -.96), (.30, -.92), (.30, -.60), (.24, -.56)], 'steel', (0, 0, 0), 'x', 40, True); turned([(.12, -1.02), (.19, -.99), (.19, -.94)], 'iron', (0, 0, 0), 'x', 32, True); pipe([(-.62, -.20, 0), (-.54, -.78, 0)], .125, 'iron')
    [O.wave(.02, .96 + .33 * i, .135, 34 - 2 * i, 'edge', -.09, .09) for i in range(n)]
for n_ in (1, 2, 3): front('ad-%d' % n_, (-8, -20))(lambda n=n_: part(lambda: megaphone(n), Matrix.Translation((-.24, 0, 0)) @ Matrix.Scale(.80, 4)))
# ---- road works: a street with a hole, the earth beside it, and a red and white barrier in front
@game('road-works', 1.62, (.5, .5, .10))
def road_works():
    ground(((0, .10, 0, 'grass'), (.90, 1.0, 0, 'grass')), .16); [box(0, 1, a, b, -.16, .03, 'curb', .006) for a, b in ((.10, .15), (.85, .90))]; box(0, 1, .15, .85, -.16, 0, 'asphalt'); [box(x, x + .15, .485, .515, 0, .006, 'line') for x in (.02, )]
    slab([(.30 + .20 * math.cos(a) * (1 + .12 * math.sin(3 * a)), .40 + .17 * math.sin(a) * (1 + .10 * math.cos(2 * a))) for a in (math.tau * i / 40 for i in range(40))], .0, .012, 'pit'); turned([(.24, 0), (.17, .13), (.07, .24), (.01, .27)], 'heap', (.26, .66, 0), 'z', 20)
    [box(.70, .76, y - .035, y + .035, 0, .56, 'steel', .008) for y in (.10, .90)]; [box(.60, .86, y - .045, y + .045, 0, .045, 'iron', .010) for y in (.10, .90)]
    w = 1.0 / 5
    for z in (.20, .42):                             # two boards, each in five fields
        for i in range(5): prism([(.0 + w * i, z), (.0 + w * (i + 1), z), (.0 + w * (i + 1), z + .165), (.0 + w * i, z + .165)], 'x', .755, .80, 'red' if i % 2 == 0 else 'white')
    [ball((.775, y, .66), .070, 'lamp') for y in (.10, .90)]
# ---- a statue: the owner of the company with a top hat, in bronze on a plinth of stone
@front('statue', (12, -20))
def statue():
    for x, y0, y1, z, m in ((.74, -1.0, -.84, .50, 'granite2'), (.54, -.86, -.36, .38, 'granite'), (.64, -.38, -.25, .46, 'granite2')): box(-x, x, y0, y1, -z, z, m, .025)
    box(-.34, .34, -.74, -.48, .37, .405, 'bronze2', .012)
    turned([(.24, -.26), (.24, -.20), (.15, -.16), (.15, -.10)], 'bronze2', (0, 0, 0), 'y', 48, True)                                # a round foot, then the bust: broad shoulders, cut off below
    part(lambda: turned([(.13, -.14), (.22, -.11), (.40, .0), (.55, .13), (.60, .24), (.54, .34), (.34, .41), (.16, .45), (.13, .50)], 'bronze2', (0, 0, 0), 'y', 56), Matrix.Diagonal((1, 1, .62, 1)))
    part(lambda: shape(rounded([(-.15, .30), (.15, .30), (.0, -.10)], .02), .0, .05, 'bronze', bevel=.015), Matrix.Translation((0, .10, .335)) @ Matrix.Rotation(math.radians(-8), 4, 'X')); [ball((0, y, .40), .026, 'bronze2') for y in (.24, .14)]      # his shirt
    ball((0, .66, 0), .225, 'bronze', 1.0, 32); ball((0, .64, .225), .045, 'bronze'); [part(lambda: shape(rounded([(0, .03), (.10, .035), (.17, -.02), (.09, -.045), (0, -.02)], .015), .0, .05, 'bronze2', bevel=.018), Matrix.Translation((0, .565, .190)) @ Matrix.Diagonal((s, 1, 1, 1))) for s in (-1, 1)]      # nose and moustache
    turned([(.35, .765), (.365, .790), (.35, .815)], 'bronze2', (0, 0, 0), 'y', 48, True); turned([(.215, .81), (.203, .93), (.226, 1.13), (.218, 1.15)], 'bronze2', (0, 0, 0), 'y', 48, True); turned([(.219, .815), (.213, .885)], 'bronze', (0, 0, 0), 'y', 48, True)
# ---- the right to be the only one: a contract with a golden seal
@front('contract', (-12, -14))
def contract():
    shape(rounded(rect(-.80, .58, -.92, .96), .05), -.10, -.02, 'paper', bevel=.02); shape(rounded(rect(-.62, .40, .62, .78), .02), -.02, .0, 'navy', bevel=.006); [shape(rounded(rect(-.62, x, y - .045, y + .045), .02), -.02, -.002, 'pale', bevel=.006) for x, y in ((.40, .42), (.40, .22), (.40, .02), (.02, -.18), (-.10, -.38), (-.16, -.58))]
    for s in (-1, 1): part(lambda: shape([(-.13, .0), (.13, .0), (.15, -.66), (.0, -.54), (-.15, -.66)], .02, .07, 'red', bevel=.02), Matrix.Translation((.36 + s * .10, -.44, 0)) @ Matrix.Rotation(math.radians(s * 17), 4, 'Z'))
    c = (.36, -.34); shape([(c[0] + r * math.cos(math.radians(a)), c[1] + r * math.sin(math.radians(a))) for i in range(16) for r, a in ((.52, 22.5 * i - 5), (.52, 22.5 * i + 5), (.45, 22.5 * i + 11.25))], .06, .16, 'seal', bevel=.03); shape(ring(*c, .36), .15, .19, 'seal', [ring(*c, .30)], .012); star(*c, .25, .15, .21, 'seal', .46)
# ---- a bribe: notes in an envelope
@front('envelope', (-12, -14))
def envelope():
    def note(z, a, x, y): part(lambda: (shape(rounded(rect(-.66, .66, -.36, .36), .04), z, z + .03, 'note', bevel=.008), shape(rounded(rect(-.58, .58, -.28, .28), .03), z + .028, z + .036, 'note2', [rounded(rect(-.53, .53, -.23, .23), .02)], .002), shape(ring(0, 0, .16), z + .028, z + .040, 'note2', bevel=.004)), Matrix.Translation((x, y, 0)) @ Matrix.Rotation(math.radians(a), 4, 'Z'))
    shape(rounded(rect(-.95, .95, -.84, .40), .05), -.16, -.10, 'fold', bevel=.02); note(-.08, 10, .08, .48); note(-.03, -5, -.06, .40)
    shape(rounded([(-.95, -.84), (.95, -.84), (.95, .40), (.0, -.30), (-.95, .40)], .04), .04, .10, 'white', bevel=.02); shape(rounded([(-.95, -.84), (.95, -.84), (.10, -.06), (-.10, -.06)], .05), .105, .16, 'flap', bevel=.025)
# ---- a waypoint on a road and on a tramway: the red pin of the railway's, on the very lanes of the other tools
def pin(): turned([(.012, .10), (.17, .56), (.235, .74), (.20, .90), (.10, .98), (.01, 1.0)], 'red', (.5, .5, 0), 'z', 40); ball((.62, .62, .76), .115, 'white')
game('waypoint-road', 1.70, (.5, .5, .24), 34)(lambda: (lying(MO.street, 0), pin())); game('waypoint-tram', 1.70, (.5, .5, .24), 34)(lambda: (lying(MO.tramline, 0), pin()))
game('pin', 1.05, (.5, .5, .56), 24)(pin)                                         # the pin alone, for a pointer that says nothing about the lane
# ---- the crossing of two tramways: the same light paving between the rails and the same kerbs as on the single track
def tram_crossing(L, w, pave, rail):
    lying(lambda: box(-L, L, -w, w, -.16, 0, 'asphalt', .012), 0); lying(lambda: box(-L, L, -w, w, -.16, .001, 'asphalt', .012), 90); lying(lambda: box(-L, L, -pave, pave, 0, .008, 'paving'), 0); lying(lambda: box(-L, L, -pave, pave, 0, .009, 'paving'), 90)
    for sx in (-1, 1):
        for sy in (-1, 1):                           # the kerbs meet at each inner corner
            box(*sorted((.5 + sx * (w - .035), .5 + sx * L)), *sorted((.5 + sy * (w - .035), .5 + sy * (w + .035))), -.03, .035, 'curb', .006); box(*sorted((.5 + sx * (w - .035), .5 + sx * (w + .035))), *sorted((.5 + sy * (w - .035), .5 + sy * L)), -.03, .036, 'curb', .006)
    [lying(lambda: [O.tram_rail(-L, L, y) for y in (-rail, rail)], a, z=.002 * (a > 0)) for a in (0, 90)]
game('auto-tram', 1.62, (.5, .5, -.04), 38)(lambda: tram_crossing(.65, .30, .17, .13))
# ---- the rest of the palette for tramways: depot, both stations and the tunnel with rails in the street. Everything else is as on the palette for roads
def rails(x0, x1, y=.5, g=.15, pave=.20, z=.0): box(x0, x1, y - pave, y + pave, z, z + .008, 'paving'); [O.tram_rail(x0, x1, y + s * g, z + .010) for s in (-1, 1)]
@game('depot-tram', 1.72, (.58, .5, .16))
def depot_tram(): MO.shed(lambda: (box(-.02, 1.10, .08, .92, -.16, 0, 'asphalt', .012), rails(.60, 1.10)), 'plaster', 'tile'); box(.668, .676, .27, .73, .24, .40, 'steel')
def without_lines(f):                                # a drawing of the road without the white lines on it; the rails come in their place
    keep = O.box; b = lambda x0, x1, y0, y1, z0, z1, m, bevel=0: None if m == 'line' and z1 <= .02 else keep(x0, x1, y0, y1, z0, z1, m, bevel)
    O.box = MO.box = b
    try: f()
    finally: O.box = MO.box = keep
@game('bus-stop-tram', 1.78, (.5, .5, .24))
def bus_stop_tram(): without_lines(MO.bus_stop); rails(0, 1, .81, .085, .115)
@game('truck-stop-tram', 1.72, (.5, .5, .16))
def truck_stop_tram(): without_lines(MO.truck_stop); rails(0, 1, .80, .090, .120)
@game('tunnel-tram', 2.25, (.52, .5, .34))
def tunnel_tram(): without_lines(MO.tunnel_road); rails(.30, 1.32, .5, .14, .185, .010)
# ---- the tramway in the ribbon without its tram: seen exactly like the railway and the road beside it
O.HIGH |= {'tramway-a': 42, 'tramway-b': 42}
game('tramway-a', 1.75, (.5, .5, -.06))(O.street)                                  # the street that lies under the tram today, with pavements
@game('tramway-b', 1.75, (.5, .5, -.06))                                           # the road of the second icon, rails and paving instead of its lines
def tramway_b(): ground(((0, .07, 0, 'grass'), (.07, .13, .035, 'curb'), (.13, .87, .01, 'asphalt'), (.87, .93, .035, 'curb'), (.93, 1, 0, 'grass'))); box(0, 1, .29, .71, .01, .016, 'paving'); [O.tram_rail(0, 1, y, .016) for y in (.36, .64)]
# ---- the pointer of the picker tool: a dropper on a round blue sign, the brother of the blue i (b-info)
@front('b-drop', (0, 0))
def b_drop():
    shape(ring(0, 0, .95), -.14, .04, 'white', bevel=.05); shape(ring(0, 0, .80), .0, .09, 'blue', bevel=.04); T = lambda pts: [((x - y) * math.sqrt(.5), (x + y) * math.sqrt(.5)) for x, y in pts]      # along the diagonal, its tip at the lower left
    shape(T(rounded([(-.66, -.035), (-.44, -.115), (.10, -.115), (.10, .115), (-.44, .115), (-.66, .035)], .03)), .08, .16, 'white', bevel=.025); shape(T(rounded(rect(.07, .19, -.25, .25), .05)), .08, .18, 'white', bevel=.03); shape(T(rounded(rect(.17, .62, -.155, .155), .14)), .08, .17, 'white', bevel=.03)
# ---- two pictures that are yellow, for the golden sign of the pointer only: white there
def recoloured(f, swap):                             # a drawing with other materials: {old: new}
    keep = O.shape; g = lambda outline, z0, z1, m, holes=(), bevel=.04: keep(outline, z0, z1, swap.get(m, m), holes, bevel)
    O.shape = MO.shape = g
    try: f()
    finally: O.shape = MO.shape = keep
for n_ in ('frame', 'ruler'): FRONT[n_ + '-sign'] = (lambda n=n_: recoloured(MO_FRONT[n], {'amber': 'white', 'yellow': 'white', 'gold': 'white'}))
# ---- the arrow for levelling: yellow, both ways, as heavy as the arrows for raising and lowering
def both_ways(L, half, head, long): return [(-L, 0), (-L + long, head), (-L + long, half), (L - long, half), (L - long, head), (L, 0), (L - long, -head), (L - long, -half), (-L + long, -half), (-L + long, -head)]
@front('b-level-amber', (0, 0))
def b_level_amber(): shape(rounded(both_ways(1.12, .29, .74, .70), .06), -.14, .14, 'amber', bevel=.06)
# ---- the lorry station as a loading dock, for a road and for a tramway: A a brick warehouse with two gates as in the original, B a roof over the goods like the bus station, C a vehicle at the dock
def dock_lane(kind, y0=.62): box(0, 1, y0, 1.0, -.16, 0, 'asphalt', .012); [box(x, x + .16, .795, .825, 0, .006, 'line') for x in (.10, .42, .74)] if kind == 'road' else rails(0, 1, .81, .085, .115)
def stripes(y, z0, z1, n=8): [box(k / n, (k + 1) / n, y, y + .008, z0, z1, 'yellow' if k % 2 else 'dark') for k in range(n)]
def goods(x, y, z, k, m='wood'): box(x, x + k, y, y + k, z, z + k, m, .012); [box(x - .006, x + k + .006, y + k, y + k + .010, z + q, z + q + .16 * k, 'wood2') for q in (.02 * k, .82 * k)]; [box(x + k, x + k + .010, y - .006, y + k + .006, z + q, z + q + .16 * k, 'wood2') for q in (.02 * k, .82 * k)]
def gate(x, y, w, z0, z1, open_=False):              # a light roller gate in the black cushions of a dock; open: the goods stand in it
    box(x - .045, x + w + .045, y, y + .022, z0, z1 + .05, 'dark', .004); box(x, x + w, y + .012, y + .030, z0, z1, 'soot' if open_ else 'white')
    if open_: box(x, x + w, y + .014, y + .036, z1 - .08, z1, 'white'); goods(x + .055, y - .10, z0, .23)
    else: [box(x, x + w, y + .030, y + .036, z0 + (z1 - z0) * q, z0 + (z1 - z0) * q + .014, 'steel') for q in (.18, .38, .58, .78)]
def warehouse(y1, h, gates):
    box(.0, 1.0, .0, y1, 0, h, 'brick2', .008); box(-.025, 1.025, -.025, y1 + .025, h, h + .06, 'stone', .012); box(.04, .96, .04, y1 - .04, h + .03, h + .066, 'slate'); box(1.0, 1.010, .12, y1 - .12, .28, .46, 'white'); box(1.010, 1.014, .15, y1 - .15, .31, .43, 'pane')
def dock_a(kind):
    dock_lane(kind); box(0, 1, 0, .62, -.16, .02, 'paving', .012); warehouse(.40, .74, 2); box(0, 1, .40, .60, 0, .12, 'stone', .008); stripes(.600, .010, .110); gate(.10, .40, .34, .12, .52); gate(.56, .40, .34, .12, .52, True); box(.02, .98, .40, .52, .635, .675, 'blue', .012)
def dock_b(kind):
    dock_lane(kind); box(0, 1, 0, .62, -.16, .12, 'paving', .012); stripes(.620, .010, .110); z = lambda y: .70 + (y - .06) * .30
    for x in (.06, .74): [box(x - .022, x + .022, y - .022, y + .022, .12, z(y), 'iron') for y in (.08, .46)]
    prism([(-.02, z(-.02)), (.60, z(.60)), (.60, z(.60) + .055), (-.02, z(-.02) + .055)], 'x', -.02, .84, 'orange'); prism([(.585, z(.585) - .004), (.612, z(.612) - .004), (.612, z(.612) + .062), (.585, z(.585) + .062)], 'x', -.025, .845, 'white')
    goods(.10, .12, .12, .27); goods(.42, .14, .12, .27); goods(.24, .12, .39, .22)
    pipe([(.95, .34, .12), (.95, .34, .86)], .024, 'steel'); box(.936, .964, .20, .48, .58, .90, 'signblue', .008); box(.964, .972, .240, .440, .64, .84, 'white'); box(.972, .977, .275, .405, .675, .805, 'wood')
def lorry(): box(.02, .66, .60, .93, .13, .53, 'white', .02); box(.02, .66, .926, .934, .20, .27, 'blue'); box(.02, .95, .63, .90, .07, .13, 'iron'); box(.69, .95, .61, .92, .10, .42, 'red', .035); box(.945, .953, .65, .88, .25, .37, 'pane'); box(.75, .90, .914, .922, .25, .37, 'pane'); [O.drive(x, .905, .085) for x in (.15, .33, .82)]
def freight_tram():                                  # no windows but at the front, two sliding doors, goods on its open end
    y, w = .77, .165; box(.02, .98, y - w + .02, y + w - .02, .0, .07, 'dark'); box(.0, 1.0, y - w, y + w, .06, .13, 'iron', .01); box(.36, .99, y - w, y + w, .13, .50, 'navy', .03); box(.38, .97, y - w + .02, y + w - .02, .49, .54, 'steel', .015); [box(x, x + .17, y + w - .002, y + w + .008, .16, .44, 'steel-top', .003) for x in (.42, .62)]; box(.84, .95, y + w - .002, y + w + .006, .29, .43, 'pane'); box(.986, .996, y - w + .035, y + w - .035, .28, .44, 'pane'); [box(.986, 1.000, y + k * .10 - .03, y + k * .10 + .03, .16, .21, 'glow') for k in (-1, 1)]
    goods(.05, y - .13, .13, .26); pipe([(.62, y, .54), (.74, y, .66), (.60, y, .77)], .020, 'wire'); pipe([(.60, y - .14, .775), (.60, y + .14, .775)], .024, 'wire')
def dock_c(kind):
    dock_lane(kind, .50); box(0, 1, 0, .50, -.16, .02, 'paving', .012); warehouse(.30, .74, 2); box(0, 1, .30, .44, 0, .13, 'stone', .008); stripes(.440, .015, .120); [gate(x, .30, .34, .13, .52) for x in (.09, .57)]; box(.02, .98, .30, .52, .60, .645, 'blue', .012); lorry() if kind == 'road' else freight_tram()
for l_, f_ in (('a', dock_a), ('b', dock_b), ('c', dock_c)):
    for k_ in ('road', 'tram'): game('dock-%s-%s' % (l_, k_), 1.90, (.5, .5, .27))(lambda f=f_, k=k_: f(k))
# ---- bought land: the sign that the game puts on it, a blue board with two light lines on a light post with a dark foot. k: how large; the coin comes by icons
def land_sign(x, y, k=1.0, h=.34):
    turned([(.115 * k, .0), (.115 * k, .022), (.10 * k, .030)], 'dark', (x, y, 0), 'z', 40, True); turned([(.045 * k, .02), (.045 * k, h + .05)], 'pale', (x, y, 0), 'z', 24, True); w, t = .30 * k, .035 * k
    box(x - w, x + w, y - t, y + t, h, h + .40 * k, 'blue', .012); [box(x - w * .72, x + w * .72, y + t, y + t + .008, h + q * k, h + (q + .065) * k, 'white') for q in (.10, .235)]
def bought(x, y, k, h): ground(((0, 1, 0, 'grass'),)); land_sign(x, y, k, h)
for l_, a_ in (('a', (.60, .40, 1.0, .30)), ('b', (.62, .40, 1.40, .30)), ('c', (.50, .50, 1.55, .34))): game('land-' + l_, 1.95, (.5, .5, .20), 34)(lambda a=a_: bought(*a))
# ---- the two states of transparency: an eye that is closed, the brother of the open one, and a house of glass, the brother of the solid one
ALMOND = ring(0, -.66, 1.18, 28, 35, 145), ring(0, .66, 1.18, 28, 215, 325)
@front('eye-closed', (-8, -10))
def eye_closed():
    up, low = ALMOND; shape(up + low, -.10, .06, 'plan2', bevel=.04); pipe([(x, y, .03) for x, y in up], .050, 'steel'); pipe([(x, y, .05) for x, y in low], .100, 'navy')
    for a in (228, 249, 270, 291, 312): c, s = math.cos(math.radians(a)), math.sin(math.radians(a)); pipe([(1.18 * c, .66 + 1.18 * s, .05), (1.46 * c, .66 + 1.46 * s, .05)], .070, 'navy')
def glass_material(k, alpha):                        # a material that lets the ground through
    m = O.M(k); m.node_tree.nodes['Principled BSDF'].inputs['Alpha'].default_value = alpha; return k
O.C |= {'gwall': ((150, 196, 236), .2, 0, .4), 'groof': ((96, 156, 216), .2, 0, .4), 'gline': ((26, 82, 158), .4, 0, .1)}
@game('house-glass', None, None)
def house_glass():
    ground(((0, 1, 0, 'grass'),), .16); glass_material('gwall', .34); glass_material('groof', .42); x0, x1, y0, y1, h, r = .14, .82, .20, .82, .44, .36; O.house(x0, x1, y0, y1, h, r, 'gwall', 'groof', 'y', 0); c = (x0 + x1) / 2; e = .03; top = h + r + .02
    for a, b in [((x, y, 0), (x, y, h)) for x in (x0, x1) for y in (y0, y1)] + [((x0, y, 0), (x1, y, 0)) for y in (y0, y1)] + [((x, y0, 0), (x, y1, 0)) for x in (x0, x1)] + [((x, y, h), (c, y, top)) for x in (x0 - e, x1 + e) for y in (y0 - e, y1 + e)] + [((x, y0 - e, h), (x, y1 + e, h)) for x in (x0 - e, x1 + e)] + [((c, y0 - e, top), (c, y1 + e, top))]: pipe([a, b], .013, 'gline')
_, *seen = MO_GAME['house']; GAME['house-glass'] = (house_glass, *seen); O.HIGH |= {'house-glass': O.HIGH['house']} if 'house' in O.HIGH else {}
# ---- the zoning toolbar: what a button shows of the ten kinds of zoning. The other kinds are put together from drawings that exist
O.C |= {'zone': ((26, 122, 226), .30, 0, .35), 'street': ((92, 96, 104), .8, 0, 0), 'smile': ((112, 206, 92), .16, 0, .5)}
def area(inside, k):                                 # a round piece of land with the ring of the external cities, but blue, as the lines on the map
    turned([(.80, -.12), (.80, 0)], 'grass', (.5, .5, 0), 'z', 48, True); n = 14
    for i in range(n): a = 2 * math.pi * i / n; part(lambda: box(-.115, .115, -.036, .036, 0, .06, 'zone', .010), Matrix.Translation((.5 + .70 * math.cos(a), .5 + .70 * math.sin(a), 0)) @ Matrix.Rotation(a + math.pi / 2, 4, 'Z'))
    part(inside, Matrix.Translation((.5, .5, 0)) @ Matrix.Scale(k, 4) @ Matrix.Translation((-.5, -.5, 0)))
@front('b-face', (0, 0))
def b_face():                                        # what the town thinks of you: the good one of the three faces in its window
    shape(ring(0, 0, .95), -.14, .06, 'smile', bevel=.07); [ball((x, .24, .06), .135, 'ink', .7) for x in (-.33, .33)]; pipe([(.54 * math.cos(math.radians(a)), -.02 + .54 * math.sin(math.radians(a)), .085) for a in range(205, 336, 10)], .085, 'ink')
@game('zone-catch', 1.95, (.5, .5, .22))
def zone_catch(): area(O.station, .88)
def grid(n):                                         # a block of n by n tiles with streets on all sides
    box(-.10, 1.10, -.10, 1.10, -.16, 0, 'street', .01); a, b = .10, .90; w = (b - a) / n
    [box(a + w * i + .018, a + w * (i + 1) - .018, a + w * j + .018, a + w * (j + 1) - .018, 0, .075, 'grass', .012) for i in range(n) for j in range(n)]
    [box(x, x + .16, y - .012, y + .012, 0, .006, 'line') for y in (0, 1.0) for x in (.12, .42, .72)]; [box(x - .012, x + .012, y, y + .16, 0, .006, 'line') for x in (0, 1.0) for y in (.12, .42, .72)]
@game('zone-grid2', 1.90, (.5, .5, -.04), 40)
def zone_grid2(): grid(2)
@game('zone-grid3', 1.90, (.5, .5, -.04), 40)
def zone_grid3(): grid(3)
# ---- keeping a place: a bookmark for the map. A padlock for what belongs to one company alone; open, and green, where everybody may use it
@front('b-bookmark', (0, 0))
def b_bookmark(): shape(rounded([(-.56, -.95), (0, -.44), (.56, -.95), (.56, .95), (-.56, .95)], .07), -.14, .08, 'amber', bevel=.06)
def padlock(x, bow, lift, m):
    pipe([(bow - .36, -.10, 0), (bow - .36, .34 + lift, 0)] + [(bow - .36 * math.cos(math.pi * i / 24), .34 + lift + .36 * math.sin(math.pi * i / 24), 0) for i in range(1, 24)] + [(bow + .36, .34 + lift, 0), (bow + .36, .10 if bow > x else -.10, 0)], .125, 'steel')
    shape(rounded(rect(x - .66, x + .66, -.94, .10), .16), -.22, .22, m, bevel=.07); shape(ring(x, -.32, .15), .20, .235, 'dark', bevel=.01); shape(rounded([(x - .075, -.34), (x + .075, -.34), (x + .12, -.66), (x - .12, -.66)], .03), .20, .236, 'dark', bevel=.01)
front('padlock')(lambda: padlock(0, 0, 0, 'amber')); front('padlock-open')(lambda: padlock(-.28, .50, .12, 'green'))
if __name__ == '__main__':
    O.FRONT = FRONT; O.GAME = GAME; a = sys.argv[sys.argv.index('--') + 1:]; os.makedirs(a[0], exist_ok=True); part_, parts = (int(q) for q in os.environ.get('PART', '0/1').split('/')); todo = [n for n in (*GAME, *FRONT) if len(a) < 2 or n in a[1:]]
    for name in todo[part_::parts]: s = O.scene(name); s.render.filepath = os.path.join(a[0], name + '.png'); bpy.ops.render.render(write_still=True); print('DONE', name, flush=True)

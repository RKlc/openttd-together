#!/usr/bin/env python3
"""The four buildings that a player can choose for a train depot, each complete on one tile and, for two depots back to back, as one long building with a gate at each end:

    uv run --with pillow --with numpy python3 designs.py <CZTR_Rails.grf, version 2.2.4> <ogfx21_base_32ez.grf of OpenGFX2 High Def 0.9> <out folder>

It writes two files, because their pictures are under different licences:
 OpenGFX2_depots.grf   the depot of the original game: complete, and long
 CZTR_Rails_depots.grf the old shed: complete, long, and as the set has it; the large hall: complete, and as the set has it; the grey one
Six pictures each time, in the order of the base graphics: the gate to the south-east (behind the train, before it), to the south-west (the same two), to the north-east, to the
north-west. src/depot_design.cpp knows this order.

CZTR Rails draws one long building over two depots that stand back to back. A depot alone is therefore cut open at its rear. Here each half gets its end: the far end from the
picture of the opposite direction, the near end from the building seen the other way round. The two halves of the hall as they are, are the long hall; those of the shed need a few
strokes. The original depot was never meant to be longer. All its walls and roofs run along the track, so the piece between comes from the building itself.

The set paints a lawn around the shed. It is taken out here, and only its shadow stays: a depot stands on the ground that the map has there. The other three bring no ground of their own.
"""
import os, sys
import numpy as np
from PIL import Image, ImageDraw
from grf import O, ORDER, PLACES, S, Set, X, Y, write
CZTR_RAILS, SHED, HALL, GREY = "481fc51ba37508dd84164f5f9d0306b8", 1819, 1999, 1647      # the fingerprint, and the number of the first picture of each building; the grey one has only every second number
ORIGINAL = 1063                                                                          # the entry of the first picture in the base graphics

def over(*layers):
    out = np.zeros((S, S, 5))
    for l in layers: a = l[..., 3:4] / 255; out[..., :3] = l[..., :3] * a + out[..., :3] * (1 - a); out[..., 3] = np.maximum(out[..., 3], l[..., 3])
    return out.round().astype(np.uint8)
def pick(where, a, b): return np.where(where[..., None], a, b)
def only(a, where): out = a.copy(); out[~where] = 0; return out
def flip(a): return np.concatenate([np.zeros_like(a[:, :1]), a[:, :0:-1]], 1)            # left and right exchanged about the corner of the tile
def move(a, dx, dy):
    out = np.zeros_like(a); y0, y1, x0, x1 = max(dy, 0), min(S + dy, S), max(dx, 0), min(S + dx, S); out[y0:y1, x0:x1] = a[y0 - dy:y1 - dy, x0 - dx:x1 - dx]; return out
def mirror(k, n): k = np.abs(k) % (2 * n - 2); return np.where(k >= n, 2 * n - 2 - k, k)
def complete(half, fronts): return {way: half[way][:-1] + [fronts[way]] for way in PLACES}

def finish_hall(half):
    """back: the half with the gate at the far end; front: the half with the gate towards us; side: the building the other way round, whose long wall stands where the missing one is"""
    out = {}
    for far, near, turned in (("NW", "SE", "SW"), ("NE", "SW", "SE")):
        x = X * (1 if far == "NW" else -1); back, front, side = half[far][0], half[near][-1], half[turned][-1]      # as seen from the north-west pair; the other pair is the same from the other side
        first = np.where(Y - .5 * x < 43.5, Y + .5 * x < -13, x < -82)                  # the part of the far half: on the roof up to the gap between two skylights, on the wall up to the gap between two windows
        body = pick(first, back, front); wide = x[(front[..., 3] > 200) & (x > 60)].max()      # where the building ends on the right
        rear = pick((x > 3) & (Y + .5 * x > 45), only(side, x <= wide), body); rear[(x > wide - 4) & (Y + .5 * x < 47) & (Y - .5 * x < -83)] = 0
        out[near], out[far] = body, rear
    return complete(half, out)

SHED_WAYS = {
    "NW": dict(near="SE", turned="SW", shift=(4, 3), cut=-14, slant=True, corner=23, base=105, right=85, side=(-9, 104), plain=((2, 10), (26, 38), (55, 67)), window=(39, 54), light=(-27, -2), top=-39),
    "NE": dict(near="SW", turned="SE", shift=(-6, 1), cut=-23, slant=False, corner=12, base=104, right=75, side=(-22, 104), plain=((3, 13), (28, 42), (57, 70)), window=(43, 56), light=(-32, -2), top=-36)}
def finish_shed(half):
    """The same for the narrow shed. Along one axis x runs to the right, for the other one the pictures are turned round and back again."""
    out = {}
    for far, c in SHED_WAYS.items():
        f = (lambda a: a) if far == "NW" else flip
        back0, front, floor, side = f(half[far][0]), f(half[c["near"]][-1]), f(half[c["near"]][0]), f(half[c["turned"]][-1]); back = move(back0, *c["shift"])
        u = X - c["corner"]; v = Y - (c["base"] - np.floor(u / 2))                      # on the gable: from its corner to the right, and up from the ground (negative)
        eaves = c["base"] - 40.5 + .5 * u; ground = c["base"] + .5 * u                   # the long wall lies between these two lines
        up = np.clip(eaves - Y, 0, None) / 1.35; x0 = X - .7 * up if c["slant"] else X  # on the roof the seam runs up along the slope
        ridge = Y < c["base"] - 88 + .47 * (X - 57 - c["corner"] + 23); x0 = np.where(ridge, X - 34, x0) if c["slant"] else x0
        house_b, lawn_b = only(back, Y <= ground + 1.5), only(back0, Y > ground - 1); house_f, lawn_f = only(front, Y <= ground + 1.5), only(front, Y > ground - 1)
        body = over(pick(X < c["cut"], lawn_b, lawn_f), pick(x0 < c["cut"], house_b, house_f))
        # the far end, closed: no leaves of the gate
        edge = c["shift"][0] - 90 + np.clip(9 + c["shift"][1] - Y, 0, None) * .70
        leaf = (X < edge - 1) & (Y < 9 + c["shift"][1]) | (X < c["shift"][0] - 81) & (Y >= 18 + c["shift"][1]) & (Y < ground - 1.5); near = body.copy(); near[leaf & (X < -60)] = 0
        # the gable, closed: plaster and windows from the long wall that faces the same way
        cs, bs = c["side"]; vs = np.arange(-60, 4); lo, _ = c["light"]; cols = [k for a, b in c["plain"] for k in range(a, b)]
        tex = np.stack([side[(bs - np.floor(np.full(vs.shape, k) / 2) + vs).astype(int) + O[1], np.full(vs.shape, cs + k + O[0])] for k in cols], 1)      # rows: height, columns: plain pieces of the wall
        high = only(floor, (u > 38) & (v < -40) & (floor[..., :3].astype(int).mean(2) > 105) & (Y < c["base"] - 60)); gable = over(high, body)
        H = np.where(v > -12, v, -12 - mirror(-12 - v, -12 - lo)); K = mirror(u.astype(int) - 1, len(cols))
        inside = (u >= 1) & (X <= c["right"]) & (v >= np.where((u > 24) & (u < 38), -51, -54)) & (v <= 1) & (v >= -38 - .9 * u) & (v >= -65 + .84 * (u - 34))      # under the two edges of the roof, and below the hatch
        fill = tex[np.clip(H.astype(int) + 60, 0, 63), K]; old = gable[..., :3].astype(float); hatch = (u > 24) & (u < 38) & (v < -51)
        plaster = np.median(old.mean(2)[(u > 40) & (u < 55) & (v < -56) & (v > -62)]); dark = (gable[..., 3] < 250) | (old.mean(2) < .86 * plaster) & ~hatch
        fade = np.where(dark, 1, np.clip((v + 54) / 14, 0, 1))[..., None]; mixed = fill.copy(); mixed[..., :3] = (old * (1 - fade) + fill[..., :3] * fade).round()
        seam = ~hatch & (v > -57) & (v < -44) & (mixed[..., :3].mean(2) < .95 * fill[..., :3].mean(2)); mixed[seam] = fill[seam]; gable[inside] = mixed[inside]; gable[inside, 3] = 255
        for mid in (16, 46):                                                             # two windows, as far apart as those of the long wall
            a, b = c["window"]; n = b - a; w0 = mid - n // 2; w0 += (w0 + a) % 2; m = (u >= w0) & (u < w0 + n) & (v >= c["top"]) & (v <= -10)
            gable[m] = side[(bs - np.floor((a + u - w0) / 2) + v).astype(int).clip(-O[1], S - 1 - O[1])[m] + O[1], (cs + a + u - w0 + O[0])[m]]; gable[m & (v < c["top"] + 2)] = (66, 62, 56, 255, 0)
        gable[(X > c["right"]) & (v > -37) | (u > 0) & (v > 1)] = 0                      # what was seen of the gate and its floor
        ys = (bs - np.floor(u / 2) + v).astype(int); lawn = (u > 0) & (v > 1) & (Y + .5 * np.abs(X) < 127.6) & (Y > .5 * np.abs(X) - 1) & (ys < S - 1 - O[1])
        ys = ys.clip(-O[1], S - 1 - O[1]); xs = (cs + u).clip(-O[0], S - 1 - O[0]); gable[lawn] = side[ys[lawn] + O[1], xs[lawn] + O[0]]      # the ground before the gable, from beside the long wall: the same light
        end = np.clip((c["right"] + 20 - X - .8 * v) / 9, 0, 1); gable[..., 3] = np.where((u > 0) & (v > 1) & (X > c["right"] - 12), (gable[..., 3] * end).astype(np.uint8), gable[..., 3])
        beside = (X > c["right"]) & (Y + .5 * np.abs(X) < 127.6) & (Y > .5 * X - 1); src = np.where(X < c["right"] + 7, X + 8, X).clip(-O[0], S - 1 - O[0])
        g = floor[Y + O[1], src + O[0]]; beside &= g[..., 3] > 0; gable = over(np.where(beside[..., None], g, 0).astype(np.uint8), only(gable, ~beside | (v < -37)))
        for _ in range(6):                                                               # the last points without grass take it from their neighbours
            hole = (gable[..., 3] < 128) & (u > 0) & (v > -30) & (Y > .5 * np.abs(X) + 1) & (Y + .5 * np.abs(X) < 126.5)
            if not hole.any(): break
            for dy, dx in ((0, -1), (0, 1), (-1, 0), (1, 0)): n = np.roll(gable, (dy, dx), (0, 1)); m = hole & (gable[..., 3] < 128) & (n[..., 3] > 200); gable[m] = n[m]
        out[c["near"]], out[far] = f(near), f(gable)
    return complete(half, out)
def join_sheds(half):
    """Two sheds back to back as one building: without the board on the ridge, the half window and, along the other axis, the gap."""
    out = {}; nw, se, ne, sw = half["NW"][0], half["SE"][-1], half["NE"][0], half["SW"][-1]
    up = np.clip(65 + .5 * (X - 23) - 1.5 - Y, 0, None) / 1.35; top = Y < 17 + .47 * (X - 57) - 4; x0 = X - .7 * up      # the seam on the roof runs along the slope, on the wall upright, between two windows
    wall, lawn = Y > 65 + .5 * (X - 23) - 1.5, Y > 92.5 + .5 * X
    out["SE"] = only(se, np.where(lawn, True, np.where(wall, X > -50, np.where(top, X > -16 + 2 * (Y < -22), x0 > -53)))); out["NW"] = only(nw, np.where(wall, X < 80, np.where(top, X < 128, x0 < 79)))
    down = Y - 105 - np.floor(.5 * (X - 23)); slit = (X >= -95) & (X <= -49) & (down >= -3) & (down < 1); out["SE"][slit] = np.roll(se, (-29, -58), (0, 1))[slit]      # the foot of the wall ends a little higher in the other half: two windows further on it is as it has to be
    out["SW"] = only(sw, ~((X >= 120) & (Y < -73.5 - .47 * (X - 121)))); ne = only(ne, ~((X > 12) & (X < 22) & (Y < -31 - .47 * (X - 17))))      # the end of a wire whose chimney stands further on
    a = move(only(ne, (X >= 17) | (Y > 92.5 - .5 * X + 2)), 4, 2); grass = a[..., 1] > a[..., 0].astype(int) + 8; a[(Y + .5 * np.abs(X) > 127.6) & (np.abs(X) < 200) & grass] = 0      # no grass on the tile before it
    strip, y = np.zeros_like(a), np.arange(-120, 130)
    for x in range(-4, 22):                                                              # the missing piece, from the same side of the other half: the wall one window further on, the roof two
        s = x + 128; w = s - 29 - (5 if x > 17 else 0); q = s - 62; eave = int(round(72.5 - .47 * (s - 100)))      # in the half to the north-east everything lies 64 lower
        sy = np.where(y > eave, y - 64 + round(.47 * (s - w)), y - 64 + round(.47 * (s - q))); sx = np.where(y > eave, w, q); g = sw[(sy + O[1]).clip(0, S - 1), sx + O[0]]; keep = (y <= eave) | (sy < 98.5 - .49 * w)
        strip[y + O[1], x + O[0]] = np.where(keep[:, None], g, 0)
    out["NE"] = over(strip, a); return complete(half, out)

END = [(17.5, 70), (51, 36.5), (51, 26), (59, 18), (72, 18), (72, 25), (112, 25)]        # where wall, roof and skylight of the original depot end at its gate to the south-east
def behind_the_gate(shift):
    """How far every point lies behind that line, along the track. 0 is the end with the gate, 999 is beyond it."""
    m = Image.new("L", (S + 700, S + 500), 0); p = [(x + shift + O[0], y + O[1]) for x, y in END]; ImageDraw.Draw(m).polygon([(p[0][0], 2000)] + p + [(3000, p[-1][1]), (3000, 2000)], fill=1)
    m = np.array(m) > 0; ys, xs = np.mgrid[0:S, 0:S]; out = np.full((S, S), 999)
    for k in range(320): out[(out == 999) & m[ys + k // 2, xs + k]] = k
    return out
def join_originals(single):
    """Every point of the wall and the roof further back is the point 32 pixels (one window) nearer to the gate, as often as needed. The long building is then cut where the two tiles
    meet. No point is in both halves: the overlap would show as a dark crack when the player looks through the buildings."""
    out = {"SE": single["SE"][:1], "SW": single["SW"][:1]}; ys, xs = np.mgrid[0:S, 0:S]
    for near, far, shift, border in (("SE", "NW", 0, 122), ("SW", "NE", -15, 106)):
        f = (lambda a: a) if near == "SE" else flip; s = behind_the_gate(shift); n = np.where(s < 60, 0, np.where(s < 188, (s - 28) // 32, 4))
        long = f(single[near][-1])[(ys + 16 * n).clip(0, S - 1), (xs + 32 * n).clip(0, S - 1)]; long[s == 999] = 0
        out[near] = out[near] + [f(only(long, s < border))]; out[far] = [f(move(only(long, s >= border), 128, 64))]
    return out

def mean(a, where, n):
    """The mean of the points around each point that are in a mask, in a square of n x n."""
    def box(v): c = np.pad(v.astype(float), ((n // 2 + 1, n // 2), (n // 2 + 1, n // 2))).cumsum(0).cumsum(1); return c[n:, n:] - c[:-n, n:] - c[n:, :-n] + c[:-n, :-n]
    return box(a * where) / np.maximum(box(where), 1)
def around(m): m = np.pad(m, 1).astype(int); return sum(m[1 + dy:m.shape[0] - 1 + dy, 1 + dx:m.shape[1] - 1 + dx] for dy in (-1, 0, 1) for dx in (-1, 0, 1) if dy or dx)
def green(a, by): r, g, b = (a[..., k].astype(int) for k in range(3)); return (a[..., 3] > 0) & (g > r + by) & (g > b + by + 2)
def as_earth(a, where):
    """What is green in a mask gets the brown of the earth, as light as it was."""
    out = a.copy(); m = where & green(a, 0); light = a[..., :3].astype(float).mean(2); out[m, :3] = (light[..., None] * (1.10, 1, .86)).round().clip(0, 255).astype(np.uint8)[m]; return out

SHADE, GLASS, LIT, DARK = 122, 70, 62, 50                                                # how solid the shadow and the glass of a window are; the lawn is lighter than the third number in the sun and darker than the fourth in the shadow
# Where the walls of the shed meet the ground: from x to x, the point of the corner, which way the line runs, and how far below it the ground begins. First for the shed alone, then for the long one and the one of the set
LEFT, RIGHT, LEFT_END, RIGHT_END = (-77, 22, 23, 105, .5), (-9, 87, -10, 104, -.5), (-75, -12, -12, 104, .5), (23, 85, 23, 105, -.5)
FEET = {"SE": (((*LEFT, 1),), ((-240, *LEFT[1:], 1),), ((-240, *LEFT[1:], 1),)), "SW": (((*RIGHT, -1),), ((-9, 239, *RIGHT[2:], -1),), ((-9, 239, *RIGHT[2:], -1),)),
    "NW": (((*LEFT, 1), (*RIGHT_END, -1)), ((-81, 239, *LEFT[2:], 0),), ((-81, 239, *LEFT[2:], 0),)), "NE": (((*RIGHT, 0), (*LEFT_END, 1)), ((-30, 85, *RIGHT[2:], 0),), ((-30, 81, *RIGHT[2:], -4),))}
def without_lawn(sheet, feet, window):
    """The lawn around the shed becomes transparent, so that the ground of the map shows: grass, desert or snow. The shadow on it stays, as black that is half solid.
    feet: where the walls end; none for the pictures of the gate behind the train, where the lawn is seen beside the leaf and, inside this strip of x, through the window"""
    below, house, foot, sunny = np.zeros((S, S), bool), np.zeros((S, S), bool), np.zeros((S, S), bool), np.zeros((S, S), bool)
    for x0, x1, cx, cy, way, v in feet:
        here = (X >= x0) & (X <= x1); down = Y - cy - np.floor(way * (X - cx)); below |= here & (down >= v); house |= here & (down < v)
        if way > 0: foot |= here & (down >= v) & (down < 7); sunny |= (x1 <= cx) & (X <= cx + 40) & (down >= v) & (X > cx + 1 - 1.9 * down)      # the sun comes from the right: the shadow begins at the corner and lies along the whole wall
    seen, solid = ~house if feet else np.ones((S, S), bool), sheet[..., 3] > 0; glass = (X >= window[0]) & (X <= window[1]) & (Y < 60) & (not feet)
    light = sheet[..., :3].astype(float).mean(2); excess = sheet[..., 1].astype(int) - np.maximum(sheet[..., 0], sheet[..., 2])
    grass = seen & (green(sheet, 4) & (mean(excess, solid, 3) > 4) | green(sheet, 1) & (light < 50) & (excess > .06 * light) | green(sheet, 0) & (sheet[..., 3] < 128))
    lawn = solid & below if feet else grass & (around(grass) > 3) & ~glass
    while True:                                                                          # from there on over all that is green, and over single points between
        more = solid & seen & ~glass & ~lawn & (grass & (around(lawn) > 0) | (around(lawn) > 4))
        if not more.any(): break
        lawn |= more
    lawn |= grass & (sheet[..., 3] < 128) | solid & seen & ~glass & (around(solid & ~lawn) == 0) & (around(lawn) > 3)      # and single blades
    out = as_earth(sheet, ~lawn & (around(around(lawn) > 0) > 0))
    along = np.floor(.5 * X).astype(int) if any(f[4] > 0 for f in feet) else np.zeros((S, S), int); rows = Y + O[1]      # the edge of the shadow runs along the wall: the mean is taken in that direction
    def lean(a, d): return a[(rows + d * along) % S, X + O[0]]
    shadow = lean(mean(lean(light, 1), lean(lawn, 1), 7), -1); t = ((LIT - shadow) / (LIT - DARK)).clip(0, 1); t[foot] = 1; t[sunny] = 0
    t = np.where(lawn, mean(t, lawn, 3), 0); there = sheet[..., 3] / 255; ground = lawn
    if len(feet) == 2:                                                                   # a shed with a closed end: the shadow goes on where its lawn has a gap or ends before the border of the tile
        ground = lawn | (sheet[..., 3] < 160) & (Y >= .5 * np.abs(X) - 1) & (Y + .5 * np.abs(X) < 127.6) & ~house; there = np.ones((S, S))
        ends, step = ((X > -96) & (X < -77) & (Y < 57), -1) if feet[0][:5] == LEFT else ((X > -103) & (X < -60) & (Y > 60), 1)
        for _ in range(9): t = np.where(ground & ends, np.maximum(t, np.roll(t, step, 0)), t)
        there[(sheet[..., 3] < 40) & (t < .5)] = 0
    if any(f[4] > 0 and f[1] > 128 for f in feet):                                       # the far half of a long one: the shadow goes on to the very border of the tile, where that of the near half begins
        edge = Y + .5 * X; seam = (X > 0) & below & (edge >= 120) & (edge < 127) & ~solid; ground = ground | seam; there[seam] = 1
        for _ in range(4): t = np.where(seam, np.maximum(t, np.roll(t, (1, 2), (0, 1))), t)
    out[ground] = 0; out[ground, 3] = (SHADE * t * t * (3 - 2 * t) * there).round().astype(np.uint8)[ground]
    pane = glass & (sheet[..., 3] > 200) & (excess > 2) & (sheet[..., 1] > 24); out[pane] = 0; out[pane, 3] = GLASS; return out
def bare(shed, kind):
    """kind: 0 the shed alone, 1 the long one, 2 the one of the set"""
    return {way: [without_lawn(a, FEET[way][kind] if n == len(pictures) - 1 else (), (-69, -56) if way == "SW" else (56, 68)) for n, a in enumerate(pictures)] for way, pictures in shed.items()}

def in_order(*buildings): return [(b[way][n], PLACES[way][n]) for b in buildings for way, n in ORDER]
if __name__ == "__main__":
    cztr, base = Set(sys.argv[1], CZTR_RAILS), Set(sys.argv[2]); out = sys.argv[3]; os.makedirs(out, exist_ok=True)
    original = {way: [] for way in PLACES}
    for i, (way, n) in enumerate(ORDER): original[way].append(base.sheet(base.numbers[ORIGINAL + i], PLACES[way][n]))
    shed, hall, grey = cztr.depot(SHED), cztr.depot(HALL), cztr.depot(GREY, 2)
    for way in ("SE", "SW"): grey[way][0] = as_earth(grey[way][0], Y > 40)               # a few blades of grass at the leaves of its gate
    write(out + "/OpenGFX2_depots.grf", in_order(original, join_originals(original))); write(out + "/CZTR_Rails_depots.grf", in_order(bare(finish_shed(shed), 0), bare(join_sheds(shed), 1), bare(shed, 2), finish_hall(hall), hall, grey))

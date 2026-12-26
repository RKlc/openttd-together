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
    out["SE"] = only(se, np.where(lawn, True, np.where(wall, X > -50, np.where(top, X > -14, x0 > -53)))); out["NW"] = only(nw, np.where(wall, X < 80, np.where(top, X < 128, x0 < 79)))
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

def in_order(*buildings): return [(b[way][n], PLACES[way][n]) for b in buildings for way, n in ORDER]
if __name__ == "__main__":
    cztr, base = Set(sys.argv[1], CZTR_RAILS), Set(sys.argv[2]); out = sys.argv[3]; os.makedirs(out, exist_ok=True)
    original = {way: [] for way in PLACES}
    for i, (way, n) in enumerate(ORDER): original[way].append(base.sheet(base.numbers[ORIGINAL + i], PLACES[way][n]))
    shed, hall, grey = cztr.depot(SHED), cztr.depot(HALL), cztr.depot(GREY, 2)
    write(out + "/OpenGFX2_depots.grf", in_order(original, join_originals(original))); write(out + "/CZTR_Rails_depots.grf", in_order(finish_shed(shed), join_sheds(shed), shed, finish_hall(hall), hall, grey))

#!/usr/bin/env python3
"""The bank of earth around the mouth of a tunnel on the surface: its shape, for the render of the masonry (mouth.py with HILL=1) and for the program, which paints it with the ground that lies around it.

    python3 hill.py <hills.dat> [<look.png>]          needs numpy, and Pillow for the look

One square is one unit, the tunnel goes towards x = 0, where the land is a level higher; the track comes in at x = 1. The bank has a round back and runs out softly into the land. What stands beside the mouth is its row: 0 nothing, 1 a
mouth of the same kind at the side of less y, 2 one at the other side, 3 both; there wall and bank go on to the neighbour without a dip.
A point of the picture says which place of the square one sees there: red and green how far along x and y of the map (0 to 255), blue the light (128 is flat land), alpha 0 nothing, 50 the floor below the track, 100 the land below a
vehicle, 200 the land that covers it. 32 pictures of 384 x 224 one below the other: the mouths of a railway towards upper right, lower right, lower left and upper left, each in its four rows, then those of a road. The top corner of the
square lies at 224, 88."""
import sys, numpy as np
W, H, OX, OY = 384, 224, 224, 88
LEVEL = 32 / 156.77                                                                  # how high one level of the land is, in squares
TOP, END, POWER = {False: .470, True: .486}, {False: .370, True: .385}, {False: 2.2, True: 2.15}        # for rails, and for roads: how high the bank is, how far the wall goes from its middle to both sides, and how round the back is
def smooth(t): t = np.clip(t, 0, 1); return t * t * (3 - 2 * t)
def crown(x, road): return LEVEL + (TOP[road] - LEVEL) * smooth(x / .46)               # the height above the middle of the track
def beside(y, row, there, else_): return np.where(((row & 1) > 0) & (y < .5) | ((row & 2) > 0) & (y > .5), there, else_)          # towards a neighbour, or not
def across(y, road, row):                                                             # how high the bank is across the track, as a part of its height in the middle
    d = np.minimum(np.abs(y - .5), .5); p, end = POWER[road], END[road]; w0 = 1 - (2 * end) ** p; down = -2 * p * (2 * end) ** (p - 1) * (.5 - end); t = np.clip((d - end) / (.5 - end), 0, 1)
    return beside(y, row, 1., np.where(d > end, w0 * (2 * t ** 3 - 3 * t ** 2 + 1) + max(down, -2.6 * w0) * (t ** 3 - 2 * t ** 2 + t), 1 - (2 * d) ** p))       # beside the wall it runs out flat, or its foot would be a hard line
def wall_top(y, road, row): s = LEVEL * .49; return s + (crown(np.float64(.51), road) - s) * across(np.asarray(y, 'float64'), road, row) + .016
def hill(x, y, road, row):                                                            # how high the land is, without the cutting
    s = LEVEL * (1 - x); back = s + (crown(x, road) - s) * across(y, road, row)
    if road: return back + (s - back) * (smooth((x - WALL[0] + .005) / (WALL[1] - WALL[0])) if row else smooth((x - .570) / .095))
    side = beside(y, row, 1., smooth((.5 - np.abs(y - .5)) / (.505 - END[road]))); hi = wall_top(.5 - END[road], road, 0) - .035; wing = beside(y, row, .284 - .684 * (x - .57), hi - (hi - .012) / .40 * (x - .57)); front = s + np.maximum(wing - s, 0) * side
    return back + (front - back) * smooth((x - .500) / .080)
def cut(x, y, road): return (x > .640) & (y > .170) & (y < .830) if road else (x > .565) & (y > .150) & (y < .850)       # the cutting in front of the mouth, as low as the track
WALL = (.535, .600)                                                               # from where to where the wall between the tubes of roads stands
RING = .390                                                                       # the renderer keeps the earth away from the ring of a road's mouth, or its coarse land would cut into it; in the picture of the bank it reaches up to it
def gone(x, y, road, row, ring=RING):                                                 # where the masonry stands
    wide = beside(y, row, True, np.abs(y - .5) < END[road] + .002)
    if not road: return (x > .505) & (x <= .565) & wide
    tube = (x > .575) & (x <= .640) & (hill(x, y, road, row) < np.where(np.abs(y - .5) < ring, ring - .25 + np.sqrt(np.maximum(ring ** 2 - (y - .5) ** 2, 0)), 0))
    return tube | (row > 0) & (x > WALL[0]) & (x <= WALL[1]) & wide
def inside(x, y, road): return (x > .36) & (x <= .645) & (np.abs(y - .5) < (.292 if road else .160))                        # the floor below the vault, which one sees through the opening
def covers(x, y, d, road):                                                           # what lies before a vehicle: the bank above the tunnel, and the land on the side of the eye
    near = y > .5 if d in (0, 1) else y < .5; return (x < (.60 if road else .54)) | (near & ~cut(x, y, road))
TURN = (0, -90, 180, 90)
def turned(x, y, d):
    a = np.radians(TURN[d]); c, s = round(np.cos(a)), round(np.sin(a)); return .5 + (x - .5) * c - (y - .5) * s, .5 + (x - .5) * s + (y - .5) * c
def picture(d, road, row, n=1800):
    g = (np.arange(n) + .5) / n; x, y = np.meshgrid(g, g, indexing='ij'); z = hill(x, y, road, row); gx, gy = np.gradient(z, 1 / n); c = cut(x, y, road); z = np.where(c, 0, z); gx, gy = np.where(c, 0, gx), np.where(c, 0, gy)
    a = np.radians(TURN[d]); co, si = round(np.cos(a)), round(np.sin(a)); u, v = turned(x, y, d); gu, gv = gx * co - gy * si, gx * si + gy * co; light = 1 + .40 * np.tanh((.98 * gu - 1.18 * gv) / .40)
    if not road: near = np.minimum(np.abs(y - .150), np.abs(y - .850)); light = np.where(c, light * (.80 + .20 * smooth(near / .12)), light)            # darker at the foot of the walls
    hole, deep = gone(x, y, road, row, .360), inside(x, y, road)
    if road: t = np.maximum(.640 - x, 0); off = np.abs(y + (co - si) * t - .5); deep &= (co + si > 0) & (t * 128 / 156.77 < .130 + np.sqrt(np.maximum(.335 ** 2 - off ** 2, 0))) & (off < .335)            # only what one sees through the opening
    im = np.zeros((H, W, 4), 'uint8'); k = np.where(c, 50, np.where(covers(x, y, d, road), 200, 100))
    u, v, z, light, k = (np.concatenate([a_[~hole], b_[deep]]) for a_, b_ in ((u, u), (v, v), (z, np.zeros_like(z)), (light, np.clip(.16 + 1.5 * (x - .36), 0, .62)), (k, np.full_like(k, 50))))
    sx = np.floor((v - u) * 128 + OX + .5).astype(int); sy = np.floor((u + v) * 64 - z * 156.77 + OY + .5).astype(int); o = np.argsort(u + v, kind='stable')
    val = np.stack([np.clip(u * 255, 0, 255), np.clip(v * 255, 0, 255), np.clip(light * 128, 1, 255), k], 1).astype('uint8'); im[sy[o], sx[o]] = val[o]; return im
if __name__ == '__main__':
    all_ = np.concatenate([picture(d, road, row) for road in (False, True) for d in range(4) for row in range(4)], 0); all_.tofile(sys.argv[1]); print(sys.argv[1], all_.shape)
    if len(sys.argv) > 2:
        from PIL import Image; a = all_.reshape(32, H, W, 4); s = np.zeros((8 * H, 4 * W, 3), 'uint8')
        for i in range(32): r = a[i]; s[i // 4 * H:(i // 4 + 1) * H, i % 4 * W:(i % 4 + 1) * W] = np.where(r[..., 3:] > 0, np.stack([r[..., 2]] * 3, 2) * (r[..., 3:] / 200. * .5 + .5), 30).astype('uint8')
        Image.fromarray(s).save(sys.argv[2])

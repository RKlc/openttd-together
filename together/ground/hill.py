#!/usr/bin/env python3
"""The small hill around the mouth of a tunnel on the surface: its shape, for the render of the masonry (mouth.py with HILL=1) and for the program, which paints it with the ground that lies around it.

    python3 hill.py <mouth-hills.dat> [<look.png>]

One square is one unit, the tunnel goes towards x = 0, where the land is a level higher; the track comes in at x = 1. A point of the picture says which place of the square one sees there:
red and green how far along x and y of the map (0 to 255), blue the light (128 is flat land), alpha 0 nothing, 100 the land below a train, 200 the land that covers it.
Eight pictures of 384 x 224 one below the other: the mouths of a railway towards upper right, lower right, lower left, upper left, then those of a road. The top corner of the square lies at 224, 88."""
import sys, numpy as np
W, H, OX, OY = 384, 224, 224, 88
def smooth(t): t = np.clip(t, 0, 1); return t * t * (3 - 2 * t)
LEVEL = 32 / 156.77                                                                  # how high one level of the land is, in squares
def hill(x, y, road):                                                                # how high the land is, without the cutting
    s = LEVEL * (1 - x); a = np.minimum(y, 1 - y); side = smooth(a / (.19 if road else .145)); top = LEVEL + ((.486 if road else .470) - LEVEL) * smooth(x / (.44 if road else .38)); back = s + (top - s) * side
    if road: return back + (s - back) * smooth((x - .570) / .095)
    wing = .284 - .684 * (x - .57); front = s + np.maximum(wing - s, 0) * side; return back + (front - back) * smooth((x - .500) / .080)
def cut(x, y, road): return (x > .640) & (y > .170) & (y < .830) if road else (x > .565) & (y > .150) & (y < .850)       # the cutting in front of the mouth, as low as the track
RING = .390                                                                       # the renderer keeps the earth away from the ring of a road's mouth, or its coarse land would cut into it; in the picture of the hill it reaches up to it
def gone(x, y, road): return (x > .575) & (x <= .640) & (hill(x, y, road) < np.where(np.abs(y - .5) < RING, RING - .25 + np.sqrt(np.maximum(RING ** 2 - (y - .5) ** 2, 0)), 0)) if road else (x > .505) & (x <= .565) & (y > .128) & (y < .872)        # where the masonry stands
def inside(x, y, road): return (x > .36) & (x <= .645) & (np.abs(y - .5) < (.292 if road else .160))                        # the floor below the vault, which one sees through the opening
def covers(x, y, d, road):                                                           # what lies before a train: the hill above the tunnel, and the land on the side of the eye
    near = y > .5 if d in (0, 1) else y < .5; return (x < (.60 if road else .54)) | (near & ~cut(x, y, road))
TURN = (0, -90, 180, 90)
def turned(x, y, d):
    a = np.radians(TURN[d]); c, s = round(np.cos(a)), round(np.sin(a)); return .5 + (x - .5) * c - (y - .5) * s, .5 + (x - .5) * s + (y - .5) * c
def picture(d, road, n=1800):
    g = (np.arange(n) + .5) / n; x, y = np.meshgrid(g, g, indexing='ij'); z = hill(x, y, road); gx, gy = np.gradient(z, 1 / n); c = cut(x, y, road); z = np.where(c, 0, z); gx, gy = np.where(c, 0, gx), np.where(c, 0, gy)
    a = np.radians(TURN[d]); co, si = round(np.cos(a)), round(np.sin(a)); u, v = turned(x, y, d); gu, gv = gx * co - gy * si, gx * si + gy * co; light = 1 + .40 * np.tanh((.98 * gu - 1.18 * gv) / .40)
    if not road: near = np.minimum(np.abs(y - .150), np.abs(y - .850)); light = np.where(c, light * (.80 + .20 * smooth((1 - x) / .05 * 0 + near / .12)), light)            # darker at the foot of the walls
    hole, deep = gone(x, y, road), inside(x, y, road)
    if road: t = np.maximum(.640 - x, 0); off = np.abs(y + (co - si) * t - .5); deep &= (co + si > 0) & (t * 128 / 156.77 < .130 + np.sqrt(np.maximum(.335 ** 2 - off ** 2, 0))) & (off < .335)            # only what one sees through the opening
    im = np.zeros((H, W, 4), 'uint8'); k = covers(x, y, d, road)
    k = np.where(c, 50, np.where(k, 200, 100))                                                  # 50: the floor in front of the mouth and in it, below the track
    u, v, z, light, k = (np.concatenate([a_[~hole], b_[deep]]) for a_, b_ in ((u, u), (v, v), (z, np.zeros_like(z)), (light, np.clip(.16 + 1.5 * (x - .36), 0, .62)), (k, np.full_like(k, 50))))
    sx = np.floor((v - u) * 128 + OX + .5).astype(int); sy = np.floor((u + v) * 64 - z * 156.77 + OY + .5).astype(int); o = np.argsort(u + v, kind='stable')
    val = np.stack([np.clip(u * 255, 0, 255), np.clip(v * 255, 0, 255), np.clip(light * 128, 1, 255), k], 1).astype('uint8'); im[sy[o], sx[o]] = val[o]; return im
if __name__ == '__main__':
    RING = .360
    all_ = np.concatenate([picture(d, road) for road in (False, True) for d in range(4)], 0); all_.tofile(sys.argv[1]); print(sys.argv[1], all_.shape)
    if len(sys.argv) > 2:
        from PIL import Image; a = all_.reshape(8, H, W, 4); s = np.zeros((2 * H, 4 * W, 3), 'uint8')
        for i in range(8): r = a[i]; s[i // 4 * H:(i // 4 + 1) * H, i % 4 * W:(i % 4 + 1) * W] = np.where(r[..., 3:] > 0, np.stack([r[..., 2]] * 3, 2) * (r[..., 3:] / 200. * .5 + .5), 30).astype('uint8')
        Image.fromarray(s).save(sys.argv[2])

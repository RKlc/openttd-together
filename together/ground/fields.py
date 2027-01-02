#!/usr/bin/env python3
"""The crops on the fields of a farm, in their true size: grain in dense rows, and crops such as maize and potatoes in wide ones, both at five moments of the year.
    python3 fields.py <folder> [<grain|rows>_<ploughed|young|green|ripe|harvested>]... [look]          needs numpy, SciPy and Pillow
The rows run along x of the map; the program mirrors a picture for fields whose rows run the other way. ground.py says how such a picture is made. These are the same after eight squares, for hardly a field is larger.
field_<name>.dat: 2048 x 1024, as those of ground.py. Bales of straw are small pictures of their own, see hay.py."""
import os, sys
os.environ['SQUARES'] = '8'; sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import ground as g
from ground import *
Y = np.mgrid[0:P, 0:P][1].astype('float32')                                         # across the rows
SOIL, DRY = np.array((103, 85, 64)), np.array((136, 110, 80))
def wheels(c, tone, much):                                                           # where the tractor drives: two narrow lanes on every square
    d = (Y + .31 * Q) % Q; l = np.clip(1.2 - np.abs(d - 30) / 3.2, 0, 1) + np.clip(1.2 - np.abs(d - 58) / 3.2, 0, 1); w = soft(np.minimum(l, 1), .8) * (.75 + .25 * step(cloud(Q * .5, 301), -1, 1)); return mix(c, tone, w * much), w
def crop(wide, phase):
    low, mid, near = cloud(Q * 2.4, 312 if wide else 311), cloud(Q * .6, 311), band(20, .5, 312); gap = Q / (10 if wide else 18); row = .5 + .5 * np.cos(2 * np.pi * (Y + .6 * near) / gap)
    c = flat(SOIL) * (1 + .035 * low + .03 * mid)[..., None]
    if phase == 'ploughed':                                                          # furrows with clods, and damp places
        f = np.cos(2 * np.pi * (Y + 1.1 * near) / (Q / 14)); clods = band(6, .5, 313); h = 1.15 * f + .55 * clods; c *= (1 + .46 * (np.clip(light(h), .55, 1.4) - 1))[..., None]; c = mix(c, DRY, step(mid + .4 * clods, .5, 2.2) * .35); c = mix(c, SOIL * .84, step(-low + .5 * mid, .7, 2.2) * .5); return grain(c, 314, .045), .5 + .08 * f, None
    young, green, ripe = [np.array(v) for v in (((106, 130, 58), (70, 102, 50), (168, 142, 84)) if wide else ((116, 142, 62), (102, 140, 54), (202, 172, 104)))]
    if phase == 'harvested':                                                         # stubble, and the straw in rows
        c = flat((192, 168, 112)) * (1 + .03 * low + .035 * mid)[..., None]; c = mix(c, DRY * 1.05, (1 - row) * .35); sw = .5 + .5 * np.cos(2 * np.pi * (Y + 2 * mid) / (Q / 2)); c = mix(c, (212, 188, 130), step(sw, .55, 1.) * .35); c, _ = wheels(c, (168, 142, 98), .35); c = grain(c, 315, .045)
        def more(o): u = coarser(o); blades(o, u[..., :3].copy(), turned(row[..., None])[..., 0] * .6 + .3, 316, (.7, 1.6), 3.6e6, (.82, 1.16), .5)
        return c, .5 + .1 * row, more
    col, cover, dense, long = dict(young=(young, .58, -.12, (.8, 2.0)), green=(green, .92, .45, (1.4, 3.0)), ripe=(ripe, .95, .5, (1.4, 3.2)))[phase]; grown = phase != 'young'
    where = np.clip(row * (1. if wide else 1.15) + dense * (.62 if wide else 1), 0, 1) * cover; tint = flat(col) * (1 + .035 * low + .035 * mid + .02 * near)[..., None]
    if phase == 'ripe': tint = mix(tint, ripe * (1.05, 1.03, .96), step(mid + .5 * low, .2, 2.) * .5); tint = mix(tint, ripe * (.94, .95, .90), step(-mid + .5 * low, .2, 2.) * .5)
    c = mix(c, tint, where * .8); c, w = wheels(c, DRY if phase == 'ripe' else SOIL, .55 if grown else .3); where = where * (1 - .8 * w); c *= (1 + .30 * (np.clip(light((1.3 if wide else .5) * row * grown), .7, 1.3) - 1))[..., None]; c = grain(c, 317, .03); long = tuple(1.5 * v for v in long) if wide else long
    def more(o): f = turned(np.concatenate([tint, where[..., None]], 2)); blades(o, f[..., :3], f[..., 3], {'young': 319, 'green': 320, 'ripe': 321}[phase], long, 5.0e6, (.72, 1.20), .5)
    return c, .5 + .12 * row, more
ALL = {'%s_%s' % (k, p): (lambda k=k, p=p: crop(k == 'rows', p)) for k in ('grain', 'rows') for p in ('ploughed', 'young', 'green', 'ripe', 'harvested')}
if __name__ == '__main__':
    os.makedirs(sys.argv[1], exist_ok=True); names = [a for a in sys.argv[2:] if a != 'look']
    for name in names or ALL: write(sys.argv[1], 'field_' + name, ALL[name], 'look' in sys.argv)

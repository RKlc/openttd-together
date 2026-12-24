#!/usr/bin/env python3
"""Puts the painted and the rendered pictures into one graphics set for the PX patch: Airport_Parts.grf.

    python3 pack.py <flat folder> <cut folder> <work folder>        then, in the work folder: grfcodec -e Airport_Parts.grf

The set only replaces pictures (action 5, type 1C, "airtype graphics"). It has no behaviour, so it may be loaded as a static set:
it works in every game, also in a saved one, and changes nothing the other players must know.
"""
import json, os, sys
import numpy as np
from PIL import Image
NAME, VERSION = 'Airport parts', 1
flat, cutd, work = sys.argv[1:4]; F, C = json.load(open(flat + '/places.json')), json.load(open(cutd + '/places.json')); os.makedirs(work + '/sprites', exist_ok=True)
D = ('ne', 'se', 'sw', 'nw'); DIRS8 = ('cross', 'x', 'cross', 'y', 'cross', 'x', 'cross', 'y')
OPP = {'ne': 'sw', 'se': 'nw', 'sw': 'ne', 'nw': 'se'}
def load(name):                                    # zoom -> (picture, mask or None, offset)
    d, P = (cutd, C) if name in C else (flat, F); out = {}
    for z in (4, 2, 1):
        im = np.asarray(Image.open('%s/%s@%d.png' % (d, name, z)).convert('RGBA')).copy(); m = '%s/%s@%d.mask.png' % (d, name, z); out[z] = [im, np.asarray(Image.open(m)).copy() if os.path.exists(m) else None, list(P[name][str(z)])]
    return out
def lay(*names):                                   # several pictures of one tile laid over each other become one
    parts = [load(n) for n in names]; out = {}
    for z in (4, 2, 1):
        x0 = min(p[z][2][0] for p in parts); y0 = min(p[z][2][1] for p in parts); x1 = max(p[z][2][0] + p[z][0].shape[1] for p in parts); y1 = max(p[z][2][1] + p[z][0].shape[0] for p in parts); c = np.zeros((y1 - y0, x1 - x0, 4)); mk = np.zeros((y1 - y0, x1 - x0), np.uint8)
        for p in parts:
            im, m, (ox, oy) = p[z]; h, w = im.shape[:2]; s = np.s_[oy - y0:oy - y0 + h, ox - x0:ox - x0 + w]; a = im[..., 3:4] / 255.; b = c[s]; ao = a + b[..., 3:4] / 255 * (1 - a); rgb = (im[..., :3] * a + b[..., :3] * b[..., 3:4] / 255 * (1 - a)) / np.maximum(ao, 1e-6); c[s] = np.concatenate([rgb, ao * 255], 2); q = mk[s]; q[a[..., 0] > .5] = 0
            if m is not None: q[m > 0] = m[m > 0]
        out[z] = [np.clip(np.round(c), 0, 255).astype(np.uint8), mk if mk.any() else None, [x0, y0]]
    return out
def behind(back, front):                           # of the inside of a hangar only what is seen through the gate
    """In the landscape the game sorts the parts by their place. In its windows it draws them one after the other, the inside last.
    So the inside must not have anything where the front stands."""
    for z in (4, 2, 1):
        b, bm, (bx, by) = back[z]; f, _, (fx, fy) = front[z]; h, w = b.shape[:2]; hide = np.zeros((h, w), bool); x0, y0 = max(bx, fx), max(by, fy); x1, y1 = min(bx + w, fx + f.shape[1]), min(by + h, fy + f.shape[0])
        if x1 > x0 and y1 > y0: hide[y0 - by:y1 - by, x0 - bx:x1 - bx] = f[y0 - fy:y1 - fy, x0 - fx:x1 - fx, 3] > 200
        b[hide, 3] = 0
        if bm is not None: bm[hide] = 0
    return back
def shift(pic, dx, dy):                            # the part of a building that is drawn from another point of the tile (sixteenths)
    for z in (4, 2, 1): pic[z][2][0] -= (dy - dx) * 2 * z; pic[z][2][1] -= (dx + dy) * z
    return pic
N = {}; LINES = []; count = 0
def sprite(pic, key):                              # writes the sheets once for each different picture and the lines that point to them
    global count
    if key not in N:
        ref = []
        for z, zoom in ((4, 'zi4'), (2, 'zi2'), (1, 'normal')):
            im, m, (ox, oy) = pic[z]; f = 'sprites/%03d-%d.png' % (len(N), z); im = im.copy(); im[im[..., 3] == 0] = 0; Image.fromarray(im, 'RGBA').save('%s/%s' % (work, f)); h, w = im.shape[:2]; ref.append('    | %s 32bpp 0 0 %d %d %d %d %s nocrop' % (f, w, h, ox, oy, zoom))
            if m is not None: g = 'sprites/%03d-%dm.png' % (len(N), z); p = Image.fromarray(m, 'P'); p.putpalette(DOS); p.save('%s/%s' % (work, g)); ref.append('    | %s mask 0 0' % g)
        N[key] = ref
    LINES.append('   -1 sprites/none.png 8bpp 0 0 1 1 0 0 normal'); LINES.extend(N[key]); count += 1
def text(s): return ' '.join('%02X' % b for b in s.encode('utf-8')) + ' 00'
def raw(b): LINES.append('   -1 * %d\t %s' % (len(b.split()), b))
def w16(n): return '%02X %02X' % (n & 255, n >> 8)
def block(offset, pics):                           # action 5, airtype graphics, from a certain slot on
    raw('05 9C FF %s FF %s' % (w16(len(pics)), w16(offset)))
    for key in pics: k = key if isinstance(key, tuple) else (key,); s = [q for q in k if isinstance(q, str)]; at = [q for q in k if not isinstance(q, str)]; p = lay(*s); p = behind(p, load(s[0].replace('-back', '-front'))) if s[0].endswith('-back') else p; sprite(shift(p, *at[0]) if at else p, k)
def surface(kind):                                 # the 107 pictures of one air type, in the order of table/airtypes.h
    paved = kind in ('asphalt', 'dark', 'yellow'); L = []; g = kind + '-ground-0' if kind != 'water' else 'nothing'
    L += [g] + ([kind + '-half-' + k for k in ('left', 'right', 'upper', 'lower')] if kind != 'water' else ['nothing'] * 4)
    r = 'runway-' if paved else 'grass-' if kind == 'gravel' else 'water-'; L += [r + k for k in DIRS8]
    L += [r + OPP[d] for d in D] + [r + OPP[d] + '-start' for d in D]                          # a start lies at the end the aircraft comes from
    L += [r + d for d in D] * 2
    h = 'hangar' if paved else 'old-hangar'; floor = [(('deck',) if kind == 'water' else ()) + (('hangar-line-' + d,) if paved else ()) + ('%s-%s-floor' % (h, d),) for d in ('se', 'sw')]
    # the closed views stand on the tile's point; the open ones are drawn in two parts, from (14, 0) and from (0, 14)
    under = ('deck',) if kind == 'water' else (); order = [(h + '-se-front', (14, 0)), (h + '-sw-front', (0, 14)), under + (h + '-nw',), under + (h + '-ne',)]; L += order * 2
    L += floor + [h + '-se-back', h + '-sw-back']
    L += ['stand', 'helipad'] if paved else ['grass-stand', 'grass-helipad'] if kind == 'gravel' else ['water-stand', 'water-helipad']
    L += [under + ('heliport-' + d,) for d in D] * 2
    L += [under + ('mast-se', (7, 7))] * 8 + [under + (('tower-' if paved else 'old-tower-') + d, (7, 7)) for d in D] * 2
    b = ['building-1', 'building-2', 'building-3', 'building-flat', 'building-terminal'] if paved else ['shed-1', 'shed-2', 'shed-3', 'shed-flat', 'shed-terminal']
    L += [under + ('%s-%s' % (k, d),) for k in b for d in D] * 2; assert len(L) == 107, len(L); return L
DOS = None
if __name__ == '__main__':
    DOS = sum(([i, i, i] for i in range(256)), []); im = Image.new('P', (1, 1), 0); im.putpalette(DOS); im.save(work + '/sprites/none.png')
    v = '%02X 00 00 00' % VERSION
    raw('14 43 49 4E 46 4F 42 4E 50 41 52 01 00 00 42 50 41 4C 53 01 00 44 42 42 4C 54 52 01 00 33 42 56 52 53 4E 04 00 %s 42 4D 49 4E 56 04 00 %s 00 00' % (v, v))
    raw('08 08 4F 32 41 01 %s %s' % (text('%s %d.0, 32bpp' % (NAME, VERSION)), text('Taxiways, runways, stands, hangars and buildings for airports that are changed tile by tile or turned, in full detail and in all four directions. For the PX patch. Drawn for one private installation; no picture is taken from another set.')))
    T = ('gravel', 'asphalt', 'water', 'dark', 'yellow')
    for i, k in enumerate(T): block(i * 129 + 22, surface(k))
    dr = ['drawn-' + k for k in ('x', 'y', 'cross', 'upper', 'lower', 'left', 'right', 't0', 't1', 't2', 't3')] + ['slant-' + k for k in ('upper', 'lower', 'left', 'right')] + ['drawn-end%d' % i for i in range(4)]; block(5 * 129, dr)
    ov = ['line-' + d for d in D] + ['line-' + k for k in ('upper', 'lower', 'left', 'right')] + ['hold-' + d for d in D] + ['exit-' + d for d in D] + ['worn-' + d for d in D] + ['worn-' + k for k in ('upper', 'lower', 'left', 'right')]
    ov += ['%s-ground-%d' % (k, v) if k != 'water' else 'nothing' for k in T for v in (1, 2, 3)] + [('radar-%02d-se' % i, (7, 7)) for i in range(12)] + ['windsock-%d-se' % i for i in range(4)]; assert len(ov) == 55; block(700, ov)
    head = ['// Automatically generated by GRFCODEC. Do not modify!', '// (Info version 32)', '// Escapes: 2+ 2- 2< 2> 2u< 2u> 2/ 2% 2u/ 2u% 2* 2& 2| 2^ 2sto = 2s 2rst = 2r 2psto 2ror = 2rot 2cmp 2ucmp 2<< 2u>> 2>>', '// Format: spritenum pcxfile depth xpos ypos xsize ysize xrel yrel zoom flags', '    0 * 4\t %s 00 00' % w16(len([l for l in LINES if l.startswith('   -1')]))]
    os.makedirs(work + '/sprites', exist_ok=True); open(work + '/sprites/Airport_Parts.nfo', 'w').write('\n'.join(head + LINES) + '\n'); print(count, 'sprites,', len(N), 'different pictures')

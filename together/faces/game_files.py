#!/usr/bin/env python3
"""Makes the two files that the game draws the faces of the managers from, out of a kit that cut.py has made:

    game_files.py <folder of the kit> <source folder>          needs numpy and PIL, a minute on six cores

media/baseset/painted_faces.dat    the pictures, each one packed by itself without any loss
src/table/painted_faces.h          everything that is not a picture: which parts there are, where they hang, their colours, and the finished people

The file with the pictures: "OTPF", the number of its version (2 bytes), how many pictures (2 bytes), the checksum of all that follows (4 bytes). Then for each picture 20 bytes: where it lies on the canvas
(x and y, 2 bytes each), width and height (2 bytes each), how many values a pixel has (1 byte), three bytes without a meaning, where it begins and how long it is (4 bytes each). All numbers begin with their lowest byte.
A picture is packed as .xz. Its values lie plane by plane, for pictures in colour: how much a pixel covers, green, red less green, blue less green. Of every value only the difference to what its neighbours at the left and above let expect is kept.
A colour of which nothing is seen is not kept: it becomes that of a neighbour, which costs the least room."""
import json, lzma, os, struct, sys, zlib
from concurrent.futures import ProcessPoolExecutor
import numpy as np
from PIL import Image

KIT, SOURCE = sys.argv[1:3]
MASK, COVER, TWO, SOFT, COLOUR, CELL = range(6)      # one value; one value that is how much it covers; two values; a soft shadow in a quarter of the size; colours with their cover; a few colours without

NAMES = {'neckl': 'NeckLeft', 'neckr': 'NeckRight', 'neckl2': 'NeckLeft2', 'neckr2': 'NeckRight2'}      # what the program calls the points that a coat holds on to
POINTS = ['eye1', 'eye2', 'root', 'nose', 'mouth', 'mouth1', 'mouth2', 'lip', 'chin', 'jaw1', 'jaw2', 'jawear', 'eartop', 'earback', 'earlow', 'forehead', 'temple1', 'temple2', 'cheek1', 'cheek2', 'nape',
          'neckl', 'neckr', 'neckl2', 'neckr2', 'pit', 'skull-70', 'skull-50', 'skull-30', 'skull-10', 'skull10', 'skull30', 'skull48', 'skull65']
PARTS = ['brows', 'eyes', 'nose', 'mouth', 'beard', 'hair', 'glasses', 'hat', 'clothes']
SIZES = ['eyes', 'nose', 'noselong', 'mouth', 'lips', 'jaw', 'chin', 'ears', 'browup', 'frown']


def fill(rgb, seen):
    """The colour of a pixel of which nothing is seen: that of the last seen one at the left, or else of the first at the right, or else what stands above."""
    h, w = seen.shape; at = np.where(seen, np.arange(w), -1); at = np.maximum.accumulate(at, 1); first = seen.argmax(1); at = np.where(at < 0, first[:, None], at)
    out = np.take_along_axis(rgb, at[..., None], 1); some = seen.any(1); rows = np.maximum.accumulate(np.where(some, np.arange(h), -1)); rows[rows < 0] = some.argmax(); return out[rows]


def expected_away(p):
    p = p.astype(np.int16); a = np.zeros_like(p); a[:, 1:] = p[:, :-1]; b = np.zeros_like(p); b[1:] = p[:-1]; c = np.zeros_like(p); c[1:, 1:] = p[:-1, :-1]
    a[1:, 0] = p[:-1, 0]; c[1:, 0] = p[:-1, 0]; b[0] = a[0]; c[0] = a[0]
    return ((p - np.where(c >= np.maximum(a, b), np.minimum(a, b), np.where(c <= np.minimum(a, b), np.maximum(a, b), a + b - c))) & 255).astype(np.uint8)


def pack(job):
    name, kind, (x, y) = job; im = Image.open(os.path.join(KIT, name)); a = np.asarray(im.convert('RGBA'))
    if kind == COVER: a = a[..., 3:]
    if kind in (COLOUR, MASK, COVER, TWO):    # only what is not empty. It begins at even places, so that it can be halved as the whole one would be
        seen = a[..., 3] > 0 if kind == COLOUR else (a[..., :1 + (kind == TWO)] > 0).any(-1); r, c = np.nonzero(seen)
        x0, y0, x1, y1 = (c.min() & ~1, r.min() & ~1, c.max() + 1, r.max() + 1) if len(r) else (0, 0, 1, 1); a = a[y0:y1, x0:x1]; x += int(x0); y += int(y0)
    if kind not in (COLOUR, COVER): assert (a[..., 3] == 255).all(), name
    if kind == COLOUR:
        rgb = fill(a[..., :3], a[..., 3] > 0).astype(np.int16); planes = [a[..., 3], rgb[..., 1], (rgb[..., 0] - rgb[..., 1]) & 255, (rgb[..., 2] - rgb[..., 1]) & 255]
    elif kind == CELL: rgb = a.astype(np.int16); planes = [rgb[..., 1], (rgb[..., 0] - rgb[..., 1]) & 255, (rgb[..., 2] - rgb[..., 1]) & 255]
    else: planes = [a[..., i] for i in range(1 + (kind == TWO))]
    raw = b''.join(expected_away(p).tobytes() for p in planes); filters = lambda lc: [{'id': lzma.FILTER_LZMA2, 'preset': 9 | lzma.PRESET_EXTREME, 'lc': lc, 'lp': 0, 'pb': 0, 'dict_size': 1 << 22}]
    return x, y, a.shape[1], a.shape[0], len(planes), min((lzma.compress(raw, lzma.FORMAT_XZ, lzma.CHECK_CRC32, filters=filters(lc)) for lc in (0, 3, 4)), key=len)


def main():
    kit = json.load(open(os.path.join(KIT, 'kit.json'))); jobs, where = [], {}

    def picture(name, kind, box=(0, 0)):
        if name is None: return 'NO_FACE_PICTURE'
        key = name; where.setdefault(key, len(jobs))
        if where[key] == len(jobs): jobs.append((name, kind, tuple(box[:2])))
        return str(where[key])

    ids = [h['id'] for h in kit['heads']]; number = lambda v: ('%.4f' % v).rstrip('0').rstrip('.'); spot = lambda p: '{%s, %s}' % (number(p[0]), number(p[1])); rgb = lambda c: '{%d, %d, %d}' % tuple(c)
    floats = lambda l: '{' + ', '.join(number(v) + ('' if '.' in number(v) else '.0') + 'f' for v in l) + '}'
    out = []; put = out.append
    put('''/*
 * This file is part of OpenTTD.
 * OpenTTD is free software; you can redistribute it and/or modify it under the terms of the GNU General Public License as published by the Free Software Foundation, version 2.
 * OpenTTD is distributed in the hope that it will be useful, but WITHOUT ANY WARRANTY; without even the implied warranty of MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.
 * See the GNU General Public License for more details. You should have received a copy of the GNU General Public License along with OpenTTD. If not, see <https://www.gnu.org/licenses/old-licenses/gpl-2.0>.
 */

/** @file painted_faces.h The parts of the painted faces of the managers, and where they hang. Made by together/faces/game_files.py, never by hand. The order of the parts is kept in saved games: new ones come last. */

#ifndef TABLE_PAINTED_FACES_H
#define TABLE_PAINTED_FACES_H
''')
    heads = []
    for h in kit['heads']:
        p = h['pts']; heads.append('\t{\n\t\t%s, %s, %s, %s, %s,\n\t\t{\n\t\t\t{{%s}},\n\t\t\t{{%s}},\n\t\t},\n\t},' % ('true' if h['group'] == 'f' else 'false', picture(h['blank'], COLOUR), picture(h['jaw'], MASK), picture(h['shirt'], COLOUR), floats(h['neck']),
            ', '.join(spot(p[n]) for n in POINTS), ', '.join(spot(q) for q in p['brow'])))
    put('/** The bare heads: whether it is a woman, the skin, how much of a pixel belongs to the chin, a shirt, the colour of the neck, the points in the order of #FacePoint, and the points along both brows. */\nstatic constexpr FaceHead _face_heads[] = {\n%s\n};\n' % '\n'.join(heads))
    roles = [('picture', 'file', COLOUR), ('around', 'around', CELL), ('keep', 'keep', TWO), ('shade', 'shade', SOFT), ('behind', 'behind', COLOUR), ('trim', 'trim', MASK), ('hide', 'hide', COVER), ('far_lens', 'far', COLOUR), ('under', 'under', COLOUR), ('cut', 'cut', MASK),
             ('inside', 'inside', COLOUR), ('chest', 'chest', COLOUR), ('jewel', 'with', COLOUR), ('jewel_behind', 'withfar', COLOUR)]
    boxes = []                                # the place and size of the picture as it was cut: colours of the surrounding skin and shadows go by it
    for l in PARTS:
        rows = []
        for e in kit[l]:
            f = []
            if not e.get('file'): rows.append('\t{},'); continue
            f.append('.wearer = %d' % ids.index(e['by']))
            if e.get('needs'): f.append('.needs_hat = true')
            if e.get('hang') == 'moustache': f.append('.moustache = true')
            for member, key, kind in roles:
                v = e.get(key)
                if v is None: continue
                name, box = (v['file'], v['box']) if isinstance(v, dict) else (v, e['box'] if key in ('file', 'around', 'keep') else (0, 0))
                f.append('.%s = %s' % (member, picture(name, kind, box)))
            if l in ('eyes', 'nose', 'mouth'): x, y, w, h = e['box']; f.append('.box = {%d, %d, %d, %d}' % (x, y, x + w - 1, y + h - 1))
            if e.get('grey'): f.append('.light = %s' % floats(e['grey']))
            if e.get('neck'): f.append('.neck = %s' % floats(e['neck']))
            if e.get('line'): f.append('.line = _nose_line_%s' % e['by'].replace('-', '_')); out.append('static constexpr FacePosition _nose_line_%s[] = {%s};' % (e['by'].replace('-', '_'), ', '.join(spot(q) for q in e['line'])))
            if e.get('hold'): f.append('.hold = _hold_%s' % e['by']); out.append('\nstatic constexpr FaceHold _hold_%s[] = {%s};' % (e['by'], ', '.join('{%s, FacePoint::%s, %s}' % (spot(q['at']), NAMES[q['to']], spot(q['off'])) for q in e['hold'])))
            rows.append('\t{%s},' % ', '.join(f))
        put('\n/** The %s, in the order in which a face knows them. */\nstatic constexpr FacePartSpec _face_%s[] = {\n%s\n};' % ({'brows': 'eyebrows', 'nose': 'noses', 'mouth': 'mouths', 'beard': 'beards', 'hat': 'hats'}.get(l, l), l, '\n'.join(rows)))
    put('\n/** What the light and dark of hair becomes: the darkest, the middle and the lightest colour. The first one leaves it as it is painted. */\nstatic constexpr FaceHairColour _face_hair_colours[] = {')
    hexa = lambda s: [int(s[i:i + 2], 16) for i in (1, 3, 5)]
    for c in kit['haircolours']: put('\t{STR_PAINTED_FACE_HAIR_%s, %s},' % (c['name'].upper().replace(' ', '_'), '{' + ', '.join('Colour' + rgb(hexa(q)) for q in c['ramp']) + '}' if c['ramp'] else '{}'))
    put('};\n\n/** The colours of the eyes. */\nstatic constexpr FaceEyeColour _face_eye_colours[] = {')
    for c in kit['eyecolours']: put('\t{STR_PAINTED_FACE_EYES_%s, Colour%s},' % (c['name'].upper().replace(' ', '_'), rgb(c['rgb'])))
    put('};\n\n/** The finished people. Their heads come after the four that belong to nobody. The parts stand in the order of #FacePart. */')
    put('static constexpr FacePerson _face_people[] = {')
    for i, p in enumerate(kit['people']):
        f = p['face']; assert f['head'] == len(kit['heads']) - len(kit['people']) + i and not f['s'] and f['hairc'] == 0 and f['eyec'] == -1
        put('\t{STR_PAINTED_FACE_%s, {{{%s}}}},' % (p['name'].upper().replace(' ', '_'), ', '.join(str(f[l]) for l in ['head'] + PARTS)))
    put('};\n')

    with ProcessPoolExecutor(6) as pool: packed = list(pool.map(pack, jobs, chunksize=2))
    start = 12 + 20 * len(packed); table, body = b'', b''
    for x, y, w, h, planes, data in packed: table += struct.pack('<hhHHB3xII', x, y, w, h, planes, start + len(body), len(data)); body += data
    check = zlib.crc32(table + body)
    put('static constexpr size_t FACE_PICTURE_COUNT = %d; ///< How many pictures there are.\nstatic constexpr uint32_t FACE_PICTURES_CHECKSUM = 0x%08X; ///< The checksum that the file with the pictures begins with. Another one belongs to another version.\n\n#endif /* TABLE_PAINTED_FACES_H */' % (len(packed), check))
    open(os.path.join(SOURCE, 'media/baseset/painted_faces.dat'), 'wb').write(b'OTPF' + struct.pack('<HHI', 1, len(packed), check) + table + body)
    open(os.path.join(SOURCE, 'src/table/painted_faces.h'), 'w').write('\n'.join(out) + '\n')
    print('%d pictures, %d bytes, unpacked %.1f MB' % (len(packed), start + len(body), sum(p[2] * p[3] * p[4] for p in packed) / 1e6))


if __name__ == '__main__': main()

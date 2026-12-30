#!/usr/bin/env python3
"""Makes src/table/face_icons.h, the small drawings of the window in which a player puts a face together:   icons.py <source folder>
Every icon is drawn below as in an SVG picture of 26 by 26, one colour, lines 1.7 thick with round ends. The program gets their lines and shapes and draws them for every size by itself."""
import math, os, re, sys
INK = 'fill="#20242c"'
ICONS = [
    ('People', '<circle cx="9.5" cy="9" r="4"/><path d="M2.5 22c0-5 3-7.5 7-7.5s7 2.5 7 7.5"/><path d="M16.5 5.6a4 4 0 0 1 0 6.9M19 15.3c2.9.9 4.5 3.2 4.5 6.7"/>'),
    ('Head', '<path d="M7 11c0-5 2.5-8 6-8s6 3 6 8c0 6-3 11.5-6 11.5S7 17 7 11Z"/><path d="M7 11.5c-2-.7-2.3 3.5.4 4M19 11.5c2-.7 2.3 3.5-.4 4"/>'),
    ('Eyes', '<path d="M2.5 13.5S5 9.5 8 9.5s4.5 4 4.5 4-2 3-4.5 3-5.5-3-5.5-3ZM13.5 13.5s2-4 5-4 5 4 5 4-2.5 3-5 3-5-3-5-3Z"/><circle cx="7.8" cy="13" r="1.4" INK/><circle cx="18.3" cy="13" r="1.4" INK/><path d="M3.5 6.5c2-1.7 5-1.9 7.5-.5M15 6c2.5-1.4 5.5-1.2 7.5.5"/>'),
    ('Brows', '<path d="M2.5 11.5C4.5 7.5 7.5 6.5 11.5 8.5L11 11C8 9.8 5.5 10 2.5 11.5ZM23.5 11.5C21.5 7.5 18.5 6.5 14.5 8.5L15 11C18 9.8 20.5 10 23.5 11.5Z" INK stroke-width="1"/><circle cx="7.5" cy="17" r="2.3"/><circle cx="18.5" cy="17" r="2.3"/>'),
    ('Nose', '<path d="M14 3c-.5 5.5-5.5 10-5.5 14 0 3 2.5 3 4.5 2.6 2 .8 5.5 1 5.5-1.9 0-1.7-1.3-2.5-1.3-2.5"/><path d="M11 20.5c.7 1 2.3 1.3 3.3.7"/>'),
    ('Mouth', '<path d="M3 12.5c3-1.5 6-4 8-4 1 0 1.3.7 2 .7s1-.7 2-.7c2 0 5 2.5 8 4-2.5 4-6 6-10 6s-7.5-2-10-6Z"/><path d="M3 12.5c4 1.2 7 .8 10 .8s6 .4 10-.8"/>'),
    ('Hair', '<path d="M5 15C3 7 7 3 13.5 3S23 7 21 15c-1-4-2.5-5.5-4-6.5-3 1.5-7 1.8-9.5 1C6.500 11 5.500 12.500 5 15Z" INK/><path d="M6.5 14c.5 5.5 3.5 9 6.5 9s6-3.5 6.5-9"/>'),
    ('Beard', '<path d="M4 9c0 8.5 3.5 14 9 14s9-5.5 9-14c-1.5 3-3 4-5 4-1.5 0-2.5-1-4-1s-2.5 1-4 1c-2 0-3.5-1-5-4Z" INK/><path d="M10 17h6" stroke="#fff"/>'),
    ('Glasses', '<circle cx="7" cy="14" r="4.5"/><circle cx="19" cy="14" r="4.5"/><path d="M11.5 13.5c1-.8 2-.8 3 0M2.5 13 4 9M23.5 13 22 9"/>'),
    ('Clothes', '<path d="m9 4 4 5 4-5 6 3v16H3V7Z"/><path d="m13 9-2 3 1 9h2l1-9Z" INK/>'),
    ('Hat', '<path d="M2.5 19c6 2.5 15 2.5 21 0"/><path d="M6.5 19.5 7.5 7c3-1.5 8-1.5 11 0l1 12.5"/><path d="M7 14.5c4 1.3 8 1.3 12 0"/>'),
    ('Dice', '<rect x="4" y="4" width="18" height="18" rx="3.5"/>' + ''.join('<circle cx="%d" cy="%d" r="1.7" INK stroke="none"/>' % p for p in ((9, 9), (17, 9), (13, 13), (9, 17), (17, 17)))),
    ('Undo', '<path d="M9 5 4 10l5 5"/><path d="M4.5 10H16c4 0 6 2.5 6 5.5S20 21 16 21h-4"/>'),
    ('Redo', '<path d="m17 5 5 5-5 5"/><path d="M21.5 10H10c-4 0-6 2.5-6 5.5S6 21 10 21h4"/>'),
]


def curve(a, b, c, d, n=8): return [tuple((1 - t) ** 3 * a[i] + 3 * (1 - t) ** 2 * t * b[i] + 3 * (1 - t) * t * t * c[i] + t ** 3 * d[i] for i in (0, 1)) for t in (k / n for k in range(1, n + 1))]


def circle(x, y, r, n=20, start=0, turn=2 * math.pi): return [(x + r * math.cos(start + turn * k / n), y + r * math.sin(start + turn * k / n)) for k in range(n + 1)]


def arc(p, r, large, sweep, q):               # a part of a circle from p to q
    d = math.dist(p, q); h = math.sqrt(max(r * r - d * d / 4, 0)) * (1 if large != sweep else -1); m = ((p[0] + q[0]) / 2 + h * (p[1] - q[1]) / d, (p[1] + q[1]) / 2 + h * (q[0] - p[0]) / d)
    a, b = (math.atan2(s[1] - m[1], s[0] - m[0]) for s in (p, q)); turn = (b - a) % (2 * math.pi) - (0 if sweep else 2 * math.pi); return circle(*m, r, 10, a, turn)[1:]


def lines(d):
    t = re.findall(r'[a-zA-Z]|-?(?:\d+\.?\d*|\.\d+)', d); out, at, i, c, last = [], (0.0, 0.0), 0, None, None
    def take(n):
        nonlocal i; v = [float(x) for x in t[i:i + n]]; i += n; return v
    while i < len(t):
        if t[i].isalpha(): c = t[i]; i += 1
        rel = c.islower(); k = c.upper(); base = at if rel else (0.0, 0.0); move = lambda v: [(v[j] + base[0], v[j + 1] + base[1]) for j in range(0, len(v), 2)]
        if k == 'M': at = move(take(2))[0]; out.append([at]); c = 'l' if rel else 'L'
        elif k == 'L': at = move(take(2))[0]; out[-1].append(at)
        elif k == 'H': at = (take(1)[0] + base[0], at[1]); out[-1].append(at)
        elif k == 'V': at = (at[0], take(1)[0] + base[1]); out[-1].append(at)
        elif k in 'CS':
            p = move(take(6 if k == 'C' else 4)); p = p if k == 'C' else [(2 * at[0] - last[0], 2 * at[1] - last[1]) if last else at] + p; out[-1] += curve(at, *p); last, at = p[1], p[2]; continue
        elif k == 'A': v = take(5); q = move(take(2))[0]; out[-1] += arc(at, v[0], bool(v[3]), bool(v[4]), q); at = q
        elif k == 'Z': out[-1].append(out[-1][0]); at = out[-1][0]
        last = None
    return out


def shapes(svg):
    for tag, a in re.findall(r'<(\w+) (.*?)/>', svg.replace('INK', INK)):
        v = dict(re.findall(r'([\w-]+)="(.*?)"', a)); n = lambda k: float(v[k])
        if tag == 'circle': paths = [circle(n('cx'), n('cy'), n('r'))]
        elif tag == 'rect':
            x, y, X, Y, r = n('x'), n('y'), n('x') + n('width'), n('y') + n('height'), n('rx')
            q = [p for cx, cy, s in ((X - r, y + r, -.5), (X - r, Y - r, 0), (x + r, Y - r, .5), (x + r, y + r, 1)) for p in circle(cx, cy, r, 6, s * math.pi, .5 * math.pi)]; paths = [q + [q[0]]]
        else: paths = lines(v['d'])
        for p in paths:
            if 'fill' in v: yield 'Filled', 0, p
            if v.get('stroke') != 'none': yield 'Erased' if v.get('stroke') == '#fff' else 'Line', float(v.get('stroke-width', 1.7)), p


def main():
    head = open(__file__.replace('icons.py', 'game_files.py')).read(); head = head[head.index("put('''/*") + 7:]; head = head[:head.index('*/') + 2]; num = lambda v: ('%.2f' % v).rstrip('0').rstrip('.') + ('' if '.' in ('%.2f' % v).rstrip('0').rstrip('.') else '.0') + 'f'
    out = [head, '\n/** @file face_icons.h The small drawings of the window in which a player puts a face together. Made by together/faces/icons.py, never by hand. */\n\n#ifndef TABLE_FACE_ICONS_H\n#define TABLE_FACE_ICONS_H\n']; rows = []
    for name, svg in ICONS:
        l, known = [], {}
        for kind, width, p in shapes(svg):
            key = known.setdefault(tuple(p), '_face_icon_%s_%d' % (name.lower(), len(known)))
            if not l or key not in ''.join(l): out.append('static constexpr FaceIconPoint %s[] = {%s};' % (key, ', '.join('{%s, %s}' % (num(x), num(y)) for x, y in p))); l.append('\t{FaceIconShape::Kind::%s, %s, %s},' % (kind, num(width), key))
        rows.append('/** What the icon %s is drawn with. */\nstatic constexpr FaceIconShape _face_icon_%s[] = {\n%s\n};' % (name, name.lower(), '\n'.join(l)))
    out += ['', '\n\n'.join(rows), '\n/** The icons in the order of #FaceIcon. */\nstatic constexpr std::span<const FaceIconShape> _face_icons[] = {%s};\n\n#endif /* TABLE_FACE_ICONS_H */' % ', '.join('_face_icon_' + n.lower() for n, _ in ICONS)]
    open(os.path.join(sys.argv[1], 'src/table/face_icons.h'), 'w').write('\n'.join(out) + '\n')


main()

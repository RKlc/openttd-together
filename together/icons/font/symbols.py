"""The symbols of the game that stand between letters: vehicles, a town, a city, arrows, a tick. Drawn anew, in the size of the old ones.

One unit is a tenth of the height of the letters' line: a pixel at an interface of 100 %, so that straight edges lie on whole pixels at 100 % and 200 %.
y runs up from the line that the letters stand on; capitals are 8 units high. A shape is a list of outlines; the one that starts with 0 is a hole.
"""
import math
K = .5523                                            # a quarter of a circle as a curve
def poly(*p): return [("l", q) for q in p]
def rect(x0, y0, x1, y1): return poly((x0, y0), (x0, y1), (x1, y1), (x1, y0))
def hole(x0, y0, x1, y1): return [0] + poly((x0, y0), (x1, y0), (x1, y1), (x0, y1))
def rrect(x0, y0, x1, y1, r):                        # with round corners, clockwise
    c = lambda cx, cy, a: ("c", (cx + r * math.cos(a), cy + r * math.sin(a)), (cx + r * math.cos(a) + r * K * math.sin(a), cy + r * math.sin(a) - r * K * math.cos(a)), (cx + r * math.cos(a - math.pi / 2) - r * K * math.sin(a - math.pi / 2), cy + r * math.sin(a - math.pi / 2) + r * K * math.cos(a - math.pi / 2)), (cx + r * math.cos(a - math.pi / 2), cy + r * math.sin(a - math.pi / 2)))
    return [c(x0 + r, y1 - r, math.pi), c(x1 - r, y1 - r, math.pi / 2), c(x1 - r, y0 + r, 0), c(x0 + r, y0 + r, -math.pi / 2)]
def disc(x, y, r): return rrect(x - r, y - r, x + r, y + r, r)
def shift(shape, dx, dy=0): return [[q if q == 0 else (q[0], *[(x + dx, y + dy) for x, y in q[1:]]) for q in o] for o in shape]
TRAIN = [rect(.6, 2, 10.4, 3.2), rrect(1, 3, 7, 6, .6), rect(7, 3, 10, 8), rect(6.4, 7.1, 10.6, 8), hole(7.9, 5, 9.2, 7.1), poly((2.2, 5.6), (1.8, 8), (4.2, 8), (3.8, 5.6)), disc(2.4, 1.2, 1.2), disc(5.2, 1.2, 1.2), disc(8.5, 1.45, 1.45), poly((0, .6), (.8, 2.6), (1.3, 2.6), (1.3, .6))]
LORRY = [rect(4.1, 2.2, 10.2, 8), poly((.4, 1.4), (.4, 3.9), (1.5, 6.6), (3.7, 6.6), (3.7, 1.4)), [0] + poly((1.25, 4), (2.9, 4), (2.9, 5.8), (2.0, 5.8)), rect(.4, 1.4, 10.2, 2.4), disc(2.5, 1.2, 1.2), disc(8.1, 1.2, 1.2)]
BUS = [rrect(.4, 1.4, 11, 8, 1)] + [hole(x, 4.4, x + 1.4, 6.6) for x in (1.3, 3.4, 5.5, 7.6)] + [hole(9.7, 3.2, 10.3, 6.6), disc(2.8, 1.2, 1.2), disc(8.4, 1.2, 1.2)]
PLANE = [poly((11.2, 4), (10.7, 4.55), (9.7, 4.9), (7.3, 4.9), (4.9, 8.2), (3.5, 8.2), (4.9, 4.9), (2.7, 4.9), (1.5, 6.4), (.5, 6.4), (1.2, 4), (.5, 1.6), (1.5, 1.6), (2.7, 3.1), (4.9, 3.1), (3.5, -.2), (4.9, -.2), (7.3, 3.1), (9.7, 3.1), (10.7, 3.45))]
SHIP = [poly((.2, 3.4), (11.4, 3.4), (9.8, 0), (2.1, 0)), rect(3, 3, 9, 5), hole(4, 3.7, 5, 4.4), hole(6, 3.7, 7, 4.4), rect(4.2, 4.8, 7.8, 6.2), rect(5.2, 6, 6.9, 8)]
TOWN = [poly((.2, 4.2), (.2, 4.9), (4.5, 8.3), (8.8, 4.9), (8.8, 4.2)), rect(1.3, 0, 7.7, 4.6), hole(3.7, 0, 5.3, 2.6)]
CITY = [rect(.4, 0, 3.4, 6), rect(4, 0, 7, 8), rect(7.6, 0, 10, 5)] + [hole(x, y, x + .7, y + 1) for x, t in ((1.05, 2), (2.05, 2), (4.65, 3), (5.65, 3)) for y in [1.2 + 2 * i for i in range(t)]] + [hole(8.45, 1.2, 9.15, 2.2), hole(8.45, 3.2, 9.15, 4.2)]
LEFT = [poly((.2, 4), (4.2, 7.4), (4.2, .6))]; RIGHT = [poly((.4, .6), (.4, 7.4), (4.4, 4))]
UP = [poly((.2, 2), (3.7, 6), (7.2, 2))]; DOWN = [poly((.2, 6), (7.2, 6), (3.7, 2))]
def stroke(p, w):                                    # a bent line of even width, square at its ends
    L, R = [], []
    for i, (x, y) in enumerate(p):
        d = [(p[k + 1][0] - p[k][0], p[k + 1][1] - p[k][1]) for k in (i - 1, i) if 0 <= k < len(p) - 1]; u = [(a / math.hypot(a, b), b / math.hypot(a, b)) for a, b in d]; tx, ty = sum(a for a, _ in u), sum(b for _, b in u); l = math.hypot(tx, ty); nx, ny = -ty / l, tx / l; k = w / 2 / max(.35, nx * -u[0][1] + ny * u[0][0]); L.append((x + nx * k, y + ny * k)); R.append((x - nx * k, y - ny * k))
    return poly(*(L + R[::-1]))
TICK = [stroke([(.8, 3.9), (3.0, 1.5), (7.4, 7.2)], 1.6)]
CROSS = [stroke([(.8, .9), (6.6, 7.1)], 1.7), stroke([(.8, 7.1), (6.6, .9)], 1.7)]
SMALL_UP = [poly((.2, 2.6), (2.7, 5.6), (5.2, 2.6))]; SMALL_DOWN = [poly((.2, 5.4), (5.2, 5.4), (2.7, 2.4))]
def stem(way, n=8, b=8, w=1.7):                      # an arrow with a shaft, for the small letters: n long, its head b wide
    a = [(b / 2 - w / 2, 0), (b / 2 - w / 2, n - b * .55), (0, n - b * .55), (b / 2, n), (b, n - b * .55), (b / 2 + w / 2, n - b * .55), (b / 2 + w / 2, 0)]; f = {"up": lambda x, y: (x, y), "down": lambda x, y: (b - x, n - y), "right": lambda x, y: (y, b - x), "left": lambda x, y: (n - y, x)}[way]; return [poly(*[f(*q) for q in a])]
#            what: shape, width of the space it takes; for the normal letters and those of the headlines
SYMBOLS = {0xE29B: (TOWN, 10), 0xE29C: (CITY, 11), 0xE29D: (LEFT, 5), 0xE2A0: (UP, 8), 0xE2AA: (DOWN, 8), 0xE2AC: (TICK, 9), 0xE2AD: (CROSS, 8), 0xE2AF: (RIGHT, 5), 0xE2B4: (TRAIN, 12), 0xE2B5: (LORRY, 11), 0xE2B6: (BUS, 12), 0xE2B7: (PLANE, 12), 0xE2B8: (SHIP, 12), 0xE2BC: (SMALL_UP, 6), 0xE2BD: (SMALL_DOWN, 6)}
SMALL_SYMBOLS = {0xE29D: (shift(stem("left"), .3), 9), 0xE2A0: (shift(stem("up"), .3), 9), 0xE2AA: (shift(stem("down"), .3), 9), 0xE2AC: (TICK, 9), 0xE2AD: (CROSS, 8), 0xE2AF: (shift(stem("right"), .3), 9), 0xE2BC: (shift(stem("up", 8, 5.2), .4), 6), 0xE2BD: (shift(stem("down", 8, 5.2), .4), 6)}
def add(font, table, unit):
    """Puts the symbols into a font: unit is how many units of the font one unit of a symbol is."""
    from fontTools.pens.ttGlyphPen import TTGlyphPen
    from fontTools.pens.cu2quPen import Cu2QuPen
    from fontTools.pens.transformPen import TransformPen
    glyphs, hmtx, order = font["glyf"], font["hmtx"], font.getGlyphOrder(); cmaps = [t for t in font["cmap"].tables if t.isUnicode()]; best = font.getBestCmap()
    def put(code, name, glyph, width):
        glyphs[name] = glyph; glyph.recalcBounds(glyphs); hmtx[name] = (round(width), getattr(glyph, "xMin", 0) or 0)
        for t in cmaps: t.cmap[code] = name
    for code, (shape, width) in table.items():
        pen = TTGlyphPen(None); curve = Cu2QuPen(pen, 1.0)
        for o in shape:
            q = [e for e in o if e != 0]; T = lambda p: (p[0] * unit, p[1] * unit); curve.moveTo(T(q[0][1]))
            for e in q: curve.lineTo(T(e[1])); e[0] == "c" and curve.curveTo(*[T(p) for p in e[2:]])
            curve.closePath()
        put(code, "game%04X" % code, pen.glyph(), width * unit)
    for code, letter in ((0xE23C, "<"), (0xE23E, ">")): put(code, best[ord(letter)], glyphs[best[ord(letter)]], hmtx[best[ord(letter)]][0])
    pen = TTGlyphPen(None); s = .62; x = 0                                                  # minus one, raised
    from fontTools.pens.recordingPen import DecomposingRecordingPen
    gs = font.getGlyphSet()
    for ch in "-1": r = DecomposingRecordingPen(gs); gs[best[ord(ch)]].draw(r); r.replay(TransformPen(pen, (s, 0, 0, s, x, 3.2 * unit))); x += hmtx[best[ord(ch)]][0] * s
    put(0xE2B9, "gameE2B9", pen.glyph(), x)
    font.setGlyphOrder(glyphs.glyphOrder)

#!/usr/bin/env python3
"""Draws the small marks of the windows: the corners of a window, arrows, ticks, dots, flags.   marks.py <out folder> [size ...]

The other icons are pictures of solid things; at ten pixels nothing would be left of them. A mark is drawn for each size on its own, and its
edges lie on whole pixels wherever they run straight. Each is drawn into a box with room around it, measured in pixels; the picture is what is
drawn there without that room, and its longer side has the size asked for.

Where the original had a good idea of its own, the mark keeps it: the green ball and the red cross for running and stopped, coins for profit,
three dots for what is not known. The marks in LIGHT are there once more in white, for the coloured title of a window.
"""
import math, os, sys
import numpy as np
from PIL import Image, ImageDraw
K = 16                                               # drawn so much larger, then made smaller in linear light
INK, RIM = (34, 38, 46), (26, 30, 38)
RED, GREEN, AMBER, BLUE, GREY, WHITE, PAPER = (214, 40, 30), (40, 158, 62), (252, 190, 20), (24, 92, 208), (150, 156, 166), (248, 249, 250), (255, 255, 255)
EARTH, DARK_EARTH = (158, 110, 64), (92, 54, 24)
class Box:
    def __init__(s, n): s.n = n; s.im = Image.new("RGBA", (n * K, n * K), (0, 0, 0, 0)); s.t = max(1, round(n * .125)); s.rim = max(1, round(n * .055))
    def lay(s, draw, c):                             # one shape over what is there already
        m = Image.new("L", s.im.size, 0); draw(ImageDraw.Draw(m)); s.im = Image.alpha_composite(s.im, Image.merge("RGBA", [Image.new("L", s.im.size, v) for v in c] + [m])); return s
    def poly(s, p, c): return s.lay(lambda d: d.polygon([(x * K, y * K) for x, y in p], fill=255), c)
    def rect(s, x0, y0, x1, y1, c, r=0): return s.lay(lambda d: d.rounded_rectangle((x0 * K, y0 * K, x1 * K - 1, y1 * K - 1), r * K, fill=255), c)
    def ball(s, x, y, r, c): return s.lay(lambda d: d.ellipse(((x - r) * K, (y - r) * K, (x + r) * K - 1, (y + r) * K - 1), fill=255), c) if r * K >= 1 else s
    def ring(s, x, y, r, w, c): return s.lay(lambda d: (d.ellipse(((x - r) * K, (y - r) * K, (x + r) * K - 1, (y + r) * K - 1), fill=255), d.ellipse(((x - r + w) * K, (y - r + w) * K, (x + r - w) * K - 1, (y + r - w) * K - 1), fill=0)), c)
    def line(s, p, w, c, closed=False):              # with round ends and corners
        def d_(d):
            q = list(p) + ([p[0]] if closed else [])
            for (x0, y0), (x1, y1) in zip(q, q[1:]):
                l = math.hypot(x1 - x0, y1 - y0) or 1; nx, ny = -(y1 - y0) / l * w / 2, (x1 - x0) / l * w / 2; d.polygon([(x * K, y * K) for x, y in ((x0 + nx, y0 + ny), (x1 + nx, y1 + ny), (x1 - nx, y1 - ny), (x0 - nx, y0 - ny))], fill=255)
            for x, y in q: d.ellipse(((x - w / 2) * K, (y - w / 2) * K, (x + w / 2) * K, (y + w / 2) * K), fill=255)
        return s.lay(d_, c)
    def done(s):
        a = np.array(s.im).astype(float) / 255; a[..., :3] = a[..., :3] ** 2.2 * a[..., 3:]; n = s.n; a = a.reshape(n, K, n, K, 4).mean((1, 3)); al = a[..., 3:]; rgb = np.where(al > 0, a[..., :3] / np.maximum(al, 1e-6), 0) ** (1 / 2.2); return Image.fromarray((np.concatenate([rgb, al], 2) * 255).round().astype(np.uint8), "RGBA")
def inner(n, k):                                     # a square of about k parts of the box, in its middle, on whole pixels
    w = max(3, round(n * k)); w += (n - w) % 2; return (n - w) // 2, (n + w) // 2
def close(b, c=INK): m, e = inner(b.n, .50); w = max(1.4, b.n * .135); q = w * .36; b.line([(m + q, m + q), (e - q, e - q)], w, c); b.line([(m + q, e - q), (e - q, m + q)], w, c)
def bar(b, m, e, y): b.rect(m, y, e, y + b.t, INK)
def chevron(b, x, y, w, up, c=INK):                  # a full angle, its tip at (x, y)
    s = 1 if up else -1; b.poly([(x, y), (x + w, y + s * w * .95), (x - w, y + s * w * .95)], c)
def unshade(b): m, e = inner(b.n, .56); bar(b, m, e, m); chevron(b, b.n / 2, m + b.t * 1.9, (e - m) * .42, True)
def shade(b): m, e = inner(b.n, .56); bar(b, m, e, m); chevron(b, b.n / 2, e, (e - m) * .42, False)
def frame(b, x0, y0, x1, y1, w, c=INK): b.lay(lambda d: (d.rectangle((x0 * K, y0 * K, x1 * K - 1, y1 * K - 1), fill=255), d.rectangle(((x0 + w) * K, (y0 + w) * K, (x1 - w) * K - 1, (y1 - w) * K - 1), fill=0)), c)
def defsize(b): m, e = inner(b.n, .58); w = max(1, round(b.n * .07)); frame(b, m, m, e, e, w); b.rect(m, m, e, m + w + b.t, INK)
def resize(b, left=False):
    n = b.n; w = max(1., n * .085)
    for k in (.24, .47, .70): a = n * .92 - k * n * .92; p = [(n * .92, a + n * .06), (a + n * .06, n * .92)]; b.line([((n - x) if left else x, y) for x, y in p], w, INK)
def tri(b, way):                                     # a full triangle for scroll bars and lists
    n = b.n; w = n * .29; h = n * .17; c = n / 2; p = [(c - w, c + h), (c + w, c + h), (c, c - h)]; f = {"up": lambda x, y: (x, y), "down": lambda x, y: (x, n - y), "left": lambda x, y: (y, x), "right": lambda x, y: (n - y, x)}[way]; b.poly([f(*q) for q in p], INK)
def pin(b, down):
    n = b.n; u = n / 14; T = (lambda x, y: (x, y)) if down else (lambda x, y: (n / 2 + (x - n / 2) * .7071 - (y - n / 2) * .7071, n / 2 + (x - n / 2) * .7071 + (y - n / 2) * .7071)); c = n / 2; col = RED if down else INK
    b.line([T(c, c + .6 * u), T(c, c + 4.6 * u)], max(1., .95 * u), INK); b.poly([T(*q) for q in ((c - 3.1 * u, c + 1.5 * u), (c + 3.1 * u, c + 1.5 * u), (c + 1.7 * u, c - .7 * u), (c + 1.5 * u, c - 3.0 * u), (c + 2.2 * u, c - 4.2 * u), (c - 2.2 * u, c - 4.2 * u), (c - 1.5 * u, c - 3.0 * u), (c - 1.7 * u, c - .7 * u))], col)
def rimmed(b, f, c, rim=RIM):                        # a coloured shape with a dark rim: f(widening, colour)
    f(b.rim, rim); f(0, c)
def location(b):
    n = b.n; u = n / 14; c = n / 2; r = 3.1 * u; y = 5.4 * u
    def drop(g, col): b.ball(c, y, r + g, col); a = math.radians(32); q = r + g; b.poly([(c - q * math.cos(a), y + q * math.sin(a)), (c + q * math.cos(a), y + q * math.sin(a)), (c, y + 6.6 * u + g * 1.6)], col)
    rimmed(b, drop, RED); b.ball(c, y, 1.25 * u, WHITE)
def below(b):                                        # its sister for what lies below the ground: the same drop, smaller, under a piece of ground. In the small sizes the ground has no rim, or nothing would be left for the drop
    n = b.n; u = n / 14; c = n / 2; side = round(1.4 * u); top = round(.7 * u); small = round(2.3 * u) < 2 * b.rim + 1; foot = top + max(2, round(2.3 * u)); r = min(2.8 * u, (n - foot - .2 * u - 2.6 * b.rim) / 3); y = foot + .2 * u + b.rim + r
    b.rect(side, top, n - side, foot, DARK_EARTH if small else RIM); small or b.rect(side + b.rim, top + b.rim, n - side - b.rim, foot - b.rim, EARTH)
    def drop(g, col): b.ball(c, y, r + g, col); a = math.radians(32); q = r + g; b.poly([(c - q * math.cos(a), y + q * math.sin(a)), (c + q * math.cos(a), y + q * math.sin(a)), (c, y + 2 * r + g * 1.6)], col)
    rimmed(b, drop, RED); b.ball(c, y, .4 * r, WHITE)
def rename(b):
    n = b.n; u = n / 14; d = .7071; o = lambda a, s: (2.6 * u + (a * d + s * d) * u, 11.4 * u - (a * d - s * d) * u); w = 1.75
    b.poly([o(-1.0, 0), o(2.4, -w - .85), o(12.0, -w - .85), o(12.0, w + .85), o(2.4, w + .85)], RIM); b.poly([o(3.0, -w), o(9.0, -w), o(9.0, w), o(3.0, w)], AMBER); b.poly([o(9.6, -w), o(11.2, -w), o(11.2, w), o(9.6, w)], (236, 96, 88)); b.poly([o(.6, 0), o(3.0, -w), o(3.0, w)], (242, 214, 170)); b.poly([o(.2, 0), o(1.3, -.75), o(1.3, .75)], RIM)
def bigger(b):                                       # two windows
    m, e = inner(b.n, .80); w = max(1, round(b.n * .07)); k = round((e - m) * .62)
    for x, y in ((e - k, m), (m, e - k)): b.rect(x, y, x + k, y + k, (178, 178, 178)); frame(b, x, y, x + k, y + k, w); b.rect(x, y, x + k, y + w + max(1, round(b.n * .10)), INK)
def menu(b): n = b.n; r = n * .10; [b.ball(n / 2, n * q, r, INK) for q in (.20, .50, .80)]
def running(b): n = b.n; h = n / 2; r = n * .42; b.ball(h, h, r, RIM); b.ball(h, h, r - b.rim, (70, 160, 40)); b.ball(h - r * .28, h - r * .34, r * .32, (170, 224, 130))
def stopped(b): n = b.n; m, e = inner(n, .60); [b.line(q, w, c) for w, c in ((n * .20 + 2 * b.rim, RIM), (n * .20, RED)) for q in ([(m, m), (e, e)], [(m, e), (e, m)])]
def dots(b): n = b.n; u = n / 14; [(b.ball((3.0 + 4.0 * i) * u, 7 * u, 2.05 * u, RIM), b.ball((3.0 + 4.0 * i) * u, 7 * u, 2.05 * u - b.rim, (40, 110, 220))) for i in range(3)]
def coin(b, y=7, w=6.5, h=3.95):                     # seen from above, as wide as the box; its lower edge is darker
    u = b.n / 14; x = 7; e = lambda g, y1, c: b.lay(lambda d: d.ellipse(((x - w) * u * K + g * K, (y - h) * u * K + g * K, (x + w) * u * K - g * K, y1 * u * K - g * K), fill=255), c)
    e(0, y + h, RIM); e(b.rim, y + h, (214, 150, 10)); b.lay(lambda d: d.ellipse(((x - w) * u * K + b.rim * K, (y - h) * u * K + b.rim * K, (x + w) * u * K - b.rim * K, (y + h * .56) * u * K), fill=255), (255, 206, 50))
def sign(b, x, y, r, c, plus):                       # plus and minus: the same bar
    u = b.n / 14; w = max(1.6, 2.0 * u); bars = [((x - r) * u, y * u, (x + r) * u, y * u)] + ([(x * u, (y - r) * u, x * u, (y + r) * u)] if plus else [])
    for ww, col in ((w + 2 * b.rim, RIM), (w, c)): [b.line([(x0, y0), (x1, y1)], ww, col) for x0, y0, x1, y1 in bars]
AT = (9.7, 9.35, 2.4)                                # the middle and half the length of the sign on the coins
def loss(b): coin(b); sign(b, *AT, RED, False)
def some(b): coin(b, 7, 5.4, 3.3)
def lot(b): [coin(b, y) for y in (9.75, 7.2, 4.65)]; sign(b, *AT, GREEN, True)
def warning(b):                                      # white inside a narrow red border; the border is the outline. The sign in it touches nothing, as on a road
    n = b.n; u = n / 14; c = n / 2; p = lambda g: [(c, .7 * u + 2.13 * g), (13.6 * u - 1.664 * g, 13.1 * u - g), (.4 * u + 1.664 * g, 13.1 * u - g)]; e = lambda g, r, col: (b.line(p(g + r), 2 * r, col, True), b.poly(p(g + r), col))
    t = max(.45, .42 * u); e(0, 1.1 * u, RIM); e(t, .9 * u, RED); e(t + max(.9, 1.2 * u), .25 * u, WHITE); w = max(1, round(1.3 * u)); w += (n - w) % 2; top, end = round(6.4 * u), round(9.0 * u)
    b.poly([((n - w) / 2, top), ((n + w) / 2, top), ((n + w) / 2 - .16 * w, end), ((n - w) / 2 + .16 * w, end)], RIM); b.rect((n - w) / 2, round(9.6 * u), (n + w) / 2, round(9.6 * u) + max(1, w * .8), RIM)
def lock(b):
    n = b.n; u = n / 14; c = n / 2; b.lay(lambda d: (d.rounded_rectangle(((c - 3.2 * u) * K, 1.4 * u * K, (c + 3.2 * u) * K, 11 * u * K), 3.2 * u * K, fill=255), d.rounded_rectangle(((c - 1.5 * u) * K, 3.1 * u * K, (c + 1.5 * u) * K, 11 * u * K), 1.5 * u * K, fill=0)), RIM); x0, x1 = round(2.3 * u), n - round(2.3 * u); y0, y1 = round(6.2 * u), round(12.8 * u); b.rect(x0, y0, x1, y1, RIM, .9 * u); b.rect(x0 + b.rim, y0 + b.rim, x1 - b.rim, y1 - b.rim, AMBER, .5 * u); b.ball(c, 9.0 * u, 1.15 * u, RIM); b.rect(c - .55 * u, 9.0 * u, c + .55 * u, 11.2 * u, RIM)
def fold(b, plus):
    n = b.n; h = n / 2; r = n * .40; b.ball(h, h, r, RIM); b.ball(h, h, r - b.rim, WHITE); m, e = inner(n, .42); w = b.t + (n - b.t) % 2; q = (n - w) // 2; b.rect(m, q, e, q + w, INK)
    if plus: b.rect(q, m, q + w, e, INK)
def tickbox(b, on):
    m, e = inner(b.n, .74); w = b.rim; b.rect(m, m, e, e, RIM, w); b.rect(m + w, m + w, e - w, e - w, WHITE)
    if on: k = e - m; b.line([(m + k * .24, m + k * .52), (m + k * .43, m + k * .72), (m + k * .78, m + k * .28)], max(1.6, k * .17), GREEN)
def erase(b, left):
    n = b.n; u = n / 14; f = (lambda x: x) if left else (lambda x: n - x); b.poly([(f(1.0 * u), n / 2), (f(4.8 * u), 3.0 * u), (f(13 * u), 3.0 * u), (f(13 * u), 11 * u), (f(4.8 * u), 11 * u)], INK); w = max(1.2, 1.3 * u); [b.line([(f(6.7 * u), y), (f(10.7 * u), n - y)], w, WHITE) for y in (5.0 * u, 9.0 * u)]
def bubble(b): n = b.n; u = n / 14; [(b.rect(1.2 * u + g, 2.2 * u + g, 12.8 * u - g, 9.8 * u - g, c, 2.2 * u - g), b.poly([(3.4 * u + g, 8.8 * u), (7.4 * u - g * 1.4, 8.8 * u), (3.4 * u + g, 12.9 * u - g * 2.6)], c)) for g, c in ((0, RIM), (b.rim, WHITE))]; [b.ball(x * u, 6.0 * u, .85 * u, BLUE) for x in (4.2, 7.0, 9.8)]
def gear(b):
    n = b.n; h = n / 2; r = n * .40; g = lambda k, c: (b.ball(h, h, r * .78 + k, c), [b.line([(h, h), (h + (r * .92) * math.cos(a), h + (r * .92) * math.sin(a))], r * .40 + 2 * k, c) for a in (math.pi / 4 * i for i in range(8))]); g(b.rim * .8, RIM); g(0, (196, 204, 214)); b.ball(h, h, r * .36 + b.rim * .6, RIM); b.ball(h, h, r * .30, (92, 104, 122))
def person(b, c, x=7, y=0, w=5.0, r=2.9):            # head and shoulders
    n = b.n; u = n / 14
    for g, k in ((0, RIM), (b.rim, c)): b.ball(x * u, (4.6 + y) * u, r * u - g, k); b.lay(lambda d, g=g: (d.ellipse(((x - w) * u * K + g * K, (7.9 + y) * u * K + g * K, (x + w) * u * K - g * K, (19 + y) * u * K), fill=255), d.rectangle((0, ((12.9 + y) * u - g) * K, n * K, n * K), fill=0)), k)
def join(b):
    n = b.n; u = n / 14; x = 4.75; [(b.ball(x * u, 4.6 * u, 2.6 * u - g, k), b.lay(lambda d, g=g: (d.ellipse(((x - 4.4) * u * K + g * K, 7.6 * u * K + g * K, (x + 4.4) * u * K - g * K, 18.2 * u * K), fill=255), d.rectangle((0, (12.6 * u - g) * K, n * K, n * K), fill=0)), k)) for g, k in ((0, RIM), (b.rim, BLUE))]; sign(b, 9.9, 5.0, 2.2, GREEN, True)
def host(b):                                         # with a crown
    n = b.n; u = n / 14; h = n / 2; y = .9 * u; [(b.ball(h, 4.6 * u + y, 2.75 * u - g, k), b.lay(lambda d, g=g: (d.ellipse(((h - 5.0 * u + g) * K, (7.7 * u + y + g) * K, (h + 5.0 * u - g) * K, (19 * u + y) * K), fill=255), d.rectangle((0, (12.7 * u + y - g) * K, n * K, n * K), fill=0)), k)) for g, k in ((0, RIM), (b.rim, BLUE))]
    p = [(h - 2.9 * u, 3.4 * u + y), (h - 3.3 * u, .75 * u + y), (h - 1.5 * u, 2.0 * u + y), (h, .35 * u + y), (h + 1.5 * u, 2.0 * u + y), (h + 3.3 * u, .75 * u + y), (h + 2.9 * u, 3.4 * u + y)]; b.line(p, b.rim * 1.5, RIM, True); b.poly(p, AMBER)
def face(b, c, mood):
    n = b.n; h = n / 2; r = n * .42; u = n / 14; b.ball(h, h, r, RIM); b.ball(h, h, r - b.rim, c); [b.ball(h + s * 2.0 * u, h - 1.5 * u, .85 * u, RIM) for s in (-1, 1)]; w = max(1, 1.05 * u)
    b.line([(h + 2.8 * u * math.cos(a), h + (1.9 if mood > 0 else 4.4) * u - mood * -1.9 * u * math.sin(a) * (1 if mood else 0) - (2.2 * u if mood == 0 else 0) + (0 if mood >= 0 else 0)) for a in (math.pi * i / 12 for i in range(13))], w, RIM)
def sad(b):                                          # as face(), but the mouth keeps its distance from the rim
    n = b.n; h = n / 2; r = n * .42; u = n / 14; b.ball(h, h, r, RIM); b.ball(h, h, r - b.rim, (236, 84, 60)); [b.ball(h + s * 2.0 * u, h - 1.5 * u, .85 * u, RIM) for s in (-1, 1)]
    b.line([(h + 2.35 * u * math.cos(t), h + 2.95 * u - 1.5 * u * math.sin(t)) for t in (math.pi * i / 16 for i in range(17))], max(1, 1.05 * u), RIM)
def page(b, x0, y0, x1, y1): u = b.n / 14; b.rect(x0 * u, y0 * u, x1 * u, y1 * u, RIM); b.rect(x0 * u + b.rim, y0 * u + b.rim, x1 * u - b.rim, y1 * u - b.rim, WHITE); h = max(1, round(.9 * u)); [b.rect(round((x0 + 1.9) * u), round(y * u), round((x1 - 1.9) * u), round(y * u) + h, BLUE) for y in [y0 + 2.4 + 2.3 * i for i in range(int((y1 - y0 - 3) / 2.3) + 1)]]
def link(b): page(b, 4.6, 1.2, 12.8, 10.4); page(b, 1.2, 3.6, 9.4, 12.8)      # two sheets: they share one list
def guard(b, c=BLUE):
    n = b.n; u = n / 14; h = n / 2; o = lambda g: [(h, 1.2 * u + g), (12.2 * u - g, 2.9 * u + g * .8), (12.0 * u - g, 7.0 * u), (10.2 * u - g * .8, 10.4 * u - g * .5), (h, 13.0 * u - g * 1.3), (3.8 * u + g * .8, 10.4 * u - g * .5), (2.0 * u + g, 7.0 * u), (1.8 * u + g, 2.9 * u + g * .8)]; b.poly(o(0), RIM); b.poly(o(b.rim), WHITE); b.poly(o(b.rim + max(1, .8 * u)), c)
def swap(b):                                         # two arrows round a circle
    n = b.n; u = n / 14; h = n / 2; r = 4.15 * u; g0 = max(.5, .7 * u); P = lambda t, q=0: (h + (r + q) * math.cos(t), h - (r + q) * math.sin(t))
    for g, c in ((g0, RIM), (0, AMBER)):
        for a0 in (32, 212):
            t = [math.radians(a0 + 7 * i) for i in range(15)]; e = t[-1]; head = [P(e, 2.05 * u), P(e, -2.05 * u), P(e + 3.3 * u / r)]; b.line([P(q) for q in t], 1.75 * u + 2 * g, c); g and b.line(head, 2 * g, c, True); b.poly(head, c)
def lens(b):                                         # the beetle of the original: a tool for people who make graphics sets
    n = b.n; u = n / 14; [b.line([(7 * u, y * u), ((7 + s * 5.4) * u, (y + e) * u)], max(1, 1.0 * u), INK) for s in (-1, 1) for y, e in ((5.4, -1.8), (7.6, 0), (9.8, 1.8))]; b.lay(lambda d: d.ellipse((3.8 * u * K, 3.8 * u * K, 10.2 * u * K, 12.6 * u * K), fill=255), INK); b.ball(7 * u, 3.4 * u, 1.9 * u, INK)
def unread(b): u = b.n / 14; b.rect(1.6 * u, 1.2 * u, 12.4 * u, 12.8 * u, RIM); b.rect(1.6 * u + b.rim, 1.2 * u + b.rim, 12.4 * u - b.rim, 12.8 * u - b.rim, WHITE); b.rect(round(3.2 * u), round(2.8 * u), round(10.8 * u), round(2.8 * u) + max(1, round(1.8 * u)), RED); h = max(1, round(.9 * u)); [b.rect(round(3.2 * u), round(y * u), round(10.8 * u), round(y * u) + h, RIM) for y in (6.2, 8.2, 10.2)]      # a newspaper
def home(b): n = b.n; u = n / 14; h = n / 2; b.poly([(h, .9 * u), (13.4 * u, 7.4 * u), (.6 * u, 7.4 * u)], RIM); b.rect(2.4 * u, 6.4 * u, 11.6 * u, 12.8 * u, RIM); b.poly([(h, 2.4 * u), (11.2 * u, 6.7 * u), (2.8 * u, 6.7 * u)], RED); b.rect(2.4 * u + b.rim, 7.4 * u, 11.6 * u - b.rim, 12.8 * u - b.rim, WHITE); b.rect(5.7 * u, 8.6 * u, 8.3 * u, 12.8 * u - b.rim, BLUE)
SMOKE, STEAM = (198, 205, 214), (52, 56, 62)
def steam(b):                                        # an old locomotive from the side: the chimney wide at its top, a dome, the cab with its roof, the wheels with their rod, and the smoke trailing back over it
    n = b.n; u = n / 17; c = n / 2; b.ball(c, c, c, STEAM); q = lambda v: round(v * u) if n < 40 else v * u; h = lambda v: round(v * u * 2) / 2 if n < 40 else v * u      # edges on whole pixels, as long as one sees them
    R = lambda x0, y0, x1, y1, col=PAPER, r=0: b.rect(q(x0), q(y0), max(q(x1), q(x0) + 1), max(q(y1), q(y0) + 1), col, r * u); O = lambda x, y, s, col: b.ball(x * u, y * u, s * u, col)
    if n < 19:                                       # only what still tells the train
        for x, y, s in ((6.9, 4.1, 1.0), (9.2, 3.3, 1.45), (11.6, 3.2, 1.2)): O(x, y, s, SMOKE)
        for x0, y0, x1, y1 in ((3.6, 5.0, 7.0, 6.1), (4.6, 6.0, 6.1, 8.6), (3.6, 8.4, 11, 11.2), (9.8, 5.8, 14.4, 7.1), (10.8, 7.0, 13.4, 11.2), (2.6, 10.9, 14.4, 12.2)): R(x0, y0, x1, y1)
        for x in (4.6, 8.5, 12.4): b.rect(q(x - .6) - (n > 15), q(12.1), q(x - .6) + max(2, round(1.9 * u)), q(12.1) + max(1, round(1.7 * u)), PAPER, .5 * u)
        return
    for x, y, s in ((6.7, 4.4, 1.15), (8.9, 3.4, 1.6), (11.6, 3.0, 1.85)): O(x, y, s, SMOKE)
    R(3.7, 5.9, 7.0, 7.0); R(4.5, 6.9, 6.2, 9.0); R(3.2, 8.6, 11, 11.8, r=.9); O(8.4, 8.7, .95, PAPER); R(9.8, 5.9, 14.7, 7.0); R(10.5, 6.9, 14.0, 12.2); R(11.5, 8.0, 13.0, 9.7, STEAM)
    R(2.8, 11.2, 14.4, 12.3); b.poly([(x * u, y * u) for x, y in ((2.8, 12), (4.2, 12), (3.4, 14.2), (1.9, 14.2))], PAPER); g = max(.8, .45 * u) if n < 40 else .5 * u
    for x, y, s in ((11.7, 12.9, 1.8), (7.7, 12.9, 1.8), (4.7, 13.4, 1.2)): b.ball(h(x), h(y), s * u + g, STEAM); b.ball(h(x), h(y), s * u, PAPER)
    if n >= 24: b.rect(h(7.7) - .4 * u, h(12.9) - max(.5, .35 * u), h(11.7) + .4 * u, h(12.9) + max(.5, .35 * u), STEAM)
def drive(b, kind):                                  # what drives an engine: an old locomotive, a drop of fuel, a flash
    n = b.n; u = n / 17; c = n / 2
    if kind == "steam": return steam(b)
    b.ball(c, c, c, {"diesel": (38, 104, 184), "electric": (206, 36, 28)}[kind])
    if kind == "electric": b.poly([(x * u, y * u) for x, y in ((10.2, 1.9), (4.1, 9.5), (7.6, 9.5), (6.4, 15.1), (12.9, 7.3), (9.2, 7.3))], (255, 226, 70))
    else: a = math.radians(28); q = 3.9 * u; y = 10.2 * u; b.ball(c, y, q, PAPER); b.poly([(c - q * math.cos(a), y - q * math.sin(a)), (c + q * math.cos(a), y - q * math.sin(a)), (c, 2.3 * u)], PAPER)
MARKS = {"close": close, "shade": shade, "unshade": unshade, "defsize": defsize, "pin-off": lambda b: pin(b, False), "pin-on": lambda b: pin(b, True), "lens": lens, "location": location, "location-below": below, "rename": rename, "bigger": bigger, "menu": menu, "resize-left": lambda b: resize(b, True), "resize-right": resize,
         "arrow-up": lambda b: tri(b, "up"), "arrow-down": lambda b: tri(b, "down"), "arrow-left": lambda b: tri(b, "left"), "arrow-right": lambda b: tri(b, "right"),
         "running": running, "stopped": stopped, "profit-none": dots, "profit-negative": loss, "profit-some": some, "profit-lot": lot, "warning": warning, "lock-mark": lock,
         "fold-out": lambda b: fold(b, True), "fold-in": lambda b: fold(b, False), "tick-off": lambda b: tickbox(b, False), "tick-on": lambda b: tickbox(b, True), "erase-left": lambda b: erase(b, True), "erase-right": lambda b: erase(b, False),
         "chat": bubble, "admin": gear, "join": join, "host": host, "self": lambda b: person(b, GREEN), "face-none": dots, "face-bad": sad, "face-fair": lambda b: face(b, AMBER, 0), "face-good": lambda b: face(b, (96, 190, 84), 1), "unread": unread, "home": home, "link": link, "guard": guard, "swap": swap,
         "drive-steam": lambda b: drive(b, "steam"), "drive-diesel": lambda b: drive(b, "diesel"), "drive-electric": lambda b: drive(b, "electric")}
LIGHT = ["close", "shade", "unshade", "defsize", "pin-off", "pin-on", "lens", "location", "location-below", "rename", "bigger", "menu"]      # what stands in the title of a window
MARKS |= {n + "-light": MARKS[n] for n in LIGHT}
MARK_SIZES = [7, 8, 10, 12, 14, 15, 16, 18, 20, 21, 24, 28, 30, 32, 36, 40, 48, 60]
def cut(im): return im.crop(im.getchannel("A").point(lambda v: 255 if v > 40 else 0).getbbox())
def draw(name, n):
    def at(box): b = Box(box); MARKS[name](b); return cut(b.done())
    box = max(4, int(n * 40 / max(at(40).size))); im = at(box)      # the largest box whose mark is not larger than asked for
    while max(im.size) > n and box > 4: box -= 1; im = at(box)
    for box in range(box + 1, 4 * n):
        more = at(box)
        if max(more.size) > n: break
        im = more
    if name.endswith("-light"): a = np.array(im); a[..., :3] = 255; im = Image.fromarray(a, "RGBA")
    out = Image.new("RGBA", (n, n), (0, 0, 0, 0)); out.paste(im, ((n - im.width) // 2, (n - im.height) // 2)); return out
if __name__ == "__main__":
    os.makedirs(sys.argv[1], exist_ok=True)
    for name in MARKS:
        for n in ([int(v) for v in sys.argv[2:]] or MARK_SIZES): draw(name, n).save(os.path.join(sys.argv[1], "%s-%d.png" % (name, n)))
    print(len(MARKS), "marks")

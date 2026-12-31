#!/usr/bin/env python3
"""Draws the pictures of the cargoes.   cargoes.py <out/cargo_icons.grf>     cargoes.py sheet <out.png>     cargoes.py header <src/table/cargo_pictures.h>

Each picture is a drawing of lines and faces on a sheet of 48 x 48, made anew for every size, with an outline that never gets thinner than a
pixel. It has the colours that people expect of the thing, not those of the game's graphs. Needs resvg-py, numpy and pillow.

PICTURES holds the drawings in their order: the name, the drawing, its main colour, and the colour of the ground when it stands on a button. After a change
of that list: `header` for the program's own list, and the number of the pictures in src/table/sprites.h. Which cargo has which picture: src/cargo_icons.cpp.
"""
import io, re, struct, sys
SIZES = (12, 14, 16, 18, 20, 22, 24, 28, 32, 36, 40, 48, 56)      # as in src/cargo_icons.cpp
INK = "#10141c"
SHADES = dict(b=((.62, .38), (.94, .05), (.74, 0)), l=((.35, .63), (.60, .39), (.76, .18)), d=((.74, .04), (.60, 0), (.46, 0)))      # how much of the colour and how much white, from the upper left to the lower right
FLAT = dict(m=(1, 0), h=(.45, .55), s=(.55, 0))
GREYS = dict(p=("#ffffff", "#f7f8fa", "#ccd2d9"), g=("#d3dae2", "#a0a9b4", "#707a86"), k=("#5c6169", "#3c4148", "#23272d"))      # paper, metal, dark things
def rgb(c): return [int(c[i:i + 2], 16) for i in (1, 3, 5)]
def tone(c, w, g): return "#" + "".join("%02x" % min(255, round(v * w + 255 * g)) for v in rgb(c))
SKIN, SKIN2, WOOD, LEAF, CREAM, PANE = "#f3c39b", "#dd9f74", "#b27a42", "#64ad3a", "#fbeecb", "#c3e6f7"
class Sheet:
    """b, l, d: a face in the main colour, a lighter one, a darker one; m, h, s: the plain colour, light, shaded. With a colour behind the letter, such as b#ffcc00, that one counts.
    p, g, k: paper, metal, dark things; i the dark of the lines, w white, n nothing; or a plain colour."""
    def __init__(s, size, main): s.size, s.main, s.out, s.defs, s.o, s.small = size, main, [], {}, max(2.0, 1.15 * 48 / size), size < 22
    def fill(s, f):
        if f in "nwi": return dict(n="none", w="#ffffff", i=INK)[f]
        if f[0] == "#": return f
        kind, colour = f[0], f[1:] or s.main
        if kind in FLAT: return tone(colour, *FLAT[kind])
        stops = GREYS[kind] if kind in GREYS else [tone(colour, *x) for x in SHADES[kind]]; name = "f%d" % len(s.defs)
        return "url(#%s)" % s.defs.setdefault(tuple(stops), name)
    def raw(s, tag, f, o): s.out.append('<%s fill="%s"%s/>' % (tag, s.fill(f), ' stroke="%s" stroke-width="%.2f" stroke-linejoin="round" stroke-linecap="round"' % (INK, s.o * o) if o else "")); return s
    def P(s, d, f="b", o=1): return s.raw('path d="%s"' % d, f, o)
    def R(s, x, y, w, h, r=0, f="b", o=1): return s.raw('rect x="%s" y="%s" width="%s" height="%s" rx="%s"' % (x, y, w, h, r), f, o)
    def C(s, x, y, r, f="b", o=1): return s.raw('circle cx="%s" cy="%s" r="%s"' % (x, y, r), f, o)
    def E(s, x, y, a, b, f="b", o=1): return s.raw('ellipse cx="%s" cy="%s" rx="%s" ry="%s"' % (x, y, a, b), f, o)
    def L(s, d, w=1, f="i"): s.out.append('<path d="%s" fill="none" stroke="%s" stroke-width="%.2f" stroke-linejoin="round" stroke-linecap="round"/>' % (d, s.fill(f), max(w * 2.0, w * 48 / s.size))); return s
    def T(s, d, w, f): return s.L(d, w + .95).L(d, w, f)      # a rod or a rope: a line in a colour, with an outline
    def G(s, how, f): s.out.append('<g transform="%s">' % how); f(s); s.out.append("</g>"); return s
    def svg(s):
        defs = "".join('<linearGradient id="%s" x1=".15" y1="0" x2=".75" y2="1"><stop offset="0" stop-color="%s"/><stop offset=".5" stop-color="%s"/><stop offset="1" stop-color="%s"/></linearGradient>' % (n, *c) for c, n in s.defs.items())
        return '<svg xmlns="http://www.w3.org/2000/svg" viewBox="0 0 48 48"><defs>' + defs + "</defs>" + "".join(s.out) + "</svg>"
PICTURES = {}
def picture(main, ground): return lambda f: (PICTURES.__setitem__(f.__name__, (f, main, ground)), f)[1]
def variant(name, of, main, ground): PICTURES[name] = (PICTURES[of][0], main, ground)

# ---- people
def hair(s, x, y, r, f): s.P("M%s %sa%s %s 0 0 1 %s 0c%s %s %s %s %s %sc%s %s %s %s %s %sz" % tuple(round(v, 2) for v in (x - r, y, r, r, 2 * r, -.3 * r, -.42 * r, -.6 * r, -.5 * r, -r, -.46 * r, -.42 * r, .03 * r, -.75 * r, .12 * r, -r, .46 * r)), f)
def bust(s, f, x=24, y=17, r=8): s.P("M%s 44v-4c0-8 5-11.500 13-11.500s13 3.500 13 11.500v4z" % (x - 13), f).C(x, y, r, "b" + SKIN)
@picture("#2f63b3", "#8ac6f4")
def passengers(s): s.P("M25 40v-4c0-7 4-10 10.500-10s10.500 3 10.500 10v4z", "b#dc5a4c").C(35.5, 16.5, 6.6, "b" + SKIN2); hair(s, 35.5, 16.5, 6.6, "b#33292a"); s.P("M3 44v-4.500c0-8.500 5.500-12 14-12s14 3.500 14 12v4.500z").C(17, 16, 8.4, "b" + SKIN); hair(s, 17, 16, 8.4, "b#8a5630")
@picture("#f7c21e", "#6fa4dc")
def workers(s): bust(s, "b#f07f2a", y=19); s.L("M17.500 32v11M30.500 32v11", 1.8, "#ffe98a").P("M12.500 17c0-8 5-12.500 11.500-12.500s11.500 4.500 11.500 12.500z").R(9.5, 15.5, 29, 4.2, 2.1, "l"); s.small or s.L("M24 5v8", 1)
@picture("#34467f", "#b7a4ea")
def students(s): bust(s, "b", y=20); s.L("M18 32l6 6.500l6-6.500", 1.5, "w").P("M15 13v6c3 3 15 3 18 0v-6z", "d").P("M24 3.500l20 8l-20 8l-20-8z").T("M40 13v9", .9, "#f6bd2e").C(40, 24.5, 2.4, "b#f6bd2e", .7)
@picture("#bd7638", "#5cc8cc")
def tourists(s): s.P("M17 14v-5.500c0-2 1.200-3.500 3.200-3.500h7.600c2 0 3.200 1.500 3.200 3.500v5.500", "n", 1.8).R(4, 13, 40, 29, 5).R(9.5, 13, 5, 29, 0, "d", .6).R(33.5, 13, 5, 29, 0, "d", .6); s.C(24, 27.5, 6.6, "b#ffd64f", .7); s.small or s.P("M24 23.200l1.300 2.900l3.200.300l-2.400 2.100l.700 3.100l-2.800-1.600l-2.800 1.600l.700-3.100l-2.400-2.100l3.200-.300z", "#df4a36", 0)
@picture("#f0812c", "#a5b1bf")
def prisoners(s):
    s.R(4, 4, 40, 40, 4, "#39424e"); s.P("M12 43v-4c0-7 4.500-10.500 12-10.500s12 3.500 12 10.500v4z", "b", .7).C(24, 19, 7.6, "b" + SKIN, .7); hair(s, 24, 19, 7.6, "b#5a3b28")
    for x in (13.2, 24, 34.8): s.L("M%s 6v36" % x, 2.7 if not s.small else 2.2).L("M%s 6v36" % x, 1.4 if not s.small else 1.1, "#cfd6de")
    s.R(4, 4, 40, 40, 4, "n", 1.6)
@picture("#262b33", "#6cb84f")
def players(s):
    s.C(24, 24, 20, "p"); s.P("M24 15.500l8 5.800l-3 9.400h-10l-3-9.400z", "k", .7)
    for a in range(0, 360, 72): s.G("rotate(%d 24 24)" % a, lambda q: q.L("M24 15.500v-5", .9).P("M17.500 5.200l6.500 5.300l6.500-5.300c-4-1.500-9-1.500-13 0z", "k", .6))
    s.C(24, 24, 20, "n")

# ---- post and money
@picture("#ffffff", "#f8cf4e")
def mail(s): s.R(3, 9.5, 42, 29, 3.5, "p").L("M5 37l14.500-13.500M43 37l-14.500-13.500", .9).P("M4.200 11.500c.5-1.200 1.500-2 2.800-2h34c1.300 0 2.300.800 2.800 2l-17.600 15c-1.300 1.100-3.100 1.100-4.400 0z", "p").C(24, 26, 4.6 if not s.small else 4, "b#dc4638", .8)
DOLLAR = "M28.700 26.300c-.900-1.900-2.700-2.700-4.700-2.700c-2.700 0-4.700 1.300-4.700 3.500c0 2.300 2 3 4.700 3.600c2.800.600 5 1.300 5 3.700c0 2.300-2.200 3.600-5 3.600c-2.200 0-4.300-.900-5.100-2.900M24 20.800v20"
@picture("#2f68c4", "#f5c64a")
def valuables(s): s.P("M17 13.500c-9 5.500-13 13.500-13 20.500c0 7 5 10.500 20 10.500s20-3.500 20-10.500c0-7-4-15-13-20.500z").P("M17.500 13l-4-7.500c3-2 5.200 1 7-.500c1.600-1.300 5.400-1.300 7 0c1.800 1.500 4-1.500 7 .500l-4 7.500z", "l").R(14.5, 11.6, 19, 4, 2, "b#f2b02c").T(DOLLAR, 1.25, "#ffdd66")
@picture("#f5b61c", "#6d8fd8")
def gold(s):
    bar = lambda x, y: s.P("M%s %sl3.500-12.500h11l3.500 12.500z" % (x, y)).P("M%s %sl1.200-4h8.600l1.200 4z" % (x + 3.5, y - 8.5), "h", 0)
    bar(15, 24.5); bar(4.5, 41); bar(25.5, 41)
variant("copper", "gold", "#d5773c", "#a9cfd0"); variant("aluminium", "gold", "#c3ced9", "#7f9cc4")
@picture("#4fb0f2", "#3f6cc4")
def gems(s): s.P("M13 7h22l10 12l-21 24l-21-24z").P("M13 7l-10 12h12.500z", "h", 0).P("M15.500 19l8.500-12l8.500 12z", "h", 0).P("M32.500 19h12.500l-21 24z", "d", 0).L("M3 19h42M13 7l2.500 12l8.500 24l8.500-24l2.500-12M15.500 19l8.500-12l8.500 12", .8).P("M13 7h22l10 12l-21 24l-21-24z", "n")

# ---- from the mine

# ---- from the mine
@picture("#454a53", "#b4bac3")
def coal(s): s.P("M2.500 42.500l2-9l7-4.500l6.500 3l2.500 10.500z", "d").P("M31 42.500l1.500-9.500l7-3.500l5 5l1 8z", "d").P("M11 42.500l-1.500-13l4.500-14.500l11.500-8.500l11 7l3.500 14.500l-5 14.500z").P("M25.500 6.500l-11.500 8.500l8 4.500l10-2.500l4.500-3.500z", "h", 0).P("M22 19.500l-3 13l16 10l5-14.500l-8-11z", "d", 0).L("M14 15l8 4.500l10-2.500l4.500-3.500M22 19.500l-3 13l-9.500-3M19 32.500l16 10M32 17l8 11", .7).P("M11 42.500l-1.500-13l4.500-14.500l11.500-8.500l11 7l3.500 14.500l-5 14.500z", "n")
def cart(s, load): load(s); s.P("M4 21h40l-5 16h-30z", "g").L("M7 26.500h34", .8).C(15.5, 39.5, 4.6, "k").C(32.5, 39.5, 4.6, "k"); s.small or s.C(15.5, 39.5, 1.4, "g", 0).C(32.5, 39.5, 1.4, "g", 0)
@picture("#b9532a", "#eeb79a")
def iron_ore(s): cart(s, lambda s: s.P("M7 23l1.500-7.500l6.500-3l5 3l1 7.500z", "d").P("M28 23l1-8l6-3l6 4.500l.500 6.500z", "d").P("M14.500 23l1-11.500l7.500-6.500l8.500 4l2.500 14z").P("M23 5l-7.500 6.500l6 3l10-5.500z", "h", 0))
def pickaxe(q): q.T("M24 8v32", 2.2, WOOD).P("M3 19c3-9 11.500-14.500 21-14.500s18 5.500 21 14.500c-6-5-13-7-21-7s-15 2-21 7z", "g").R(20.8, 3, 6.4, 10.5, 1.5, "k", .8)
@picture("#8d8578", "#d9d0bf")
def ore(s): s.G("rotate(16 24 24)", pickaxe); s.P("M3 44l2-9l8.500-5.500l7 4l2.500 10.500z").P("M20 44l2-11.500l9-6l9.500 5l3.500 12.500z").P("M13.500 29.500l-8.500 5.500l6 2l9.500-3.500zM31 26.500l-9 6l7 2.500l11.500-3.500z", "h", 0).P("M3 44l2-9l8.500-5.500l7 4l2.500 10.500zM20 44l2-11.500l9-6l9.500 5l3.500 12.500z", "n")
@picture("#d2703a", "#f3c49d")
def copper_ore(s): ore(s); s.P("M26 37l4.500 1.500l-1 4h-5zM35.500 34l3.500-1l1.500 4l-4 1zM8 38l4 .500l-.500 4h-4.500z", "#4fb8a0", 0)
variant("bauxite", "ore", "#b5583f", "#e9c3a6")
@picture("#a4917a", "#d8cbb6")
def heap(s): s.P("M3 42c4-3 8-15 13-23c3-5 6-8 9-8s6 4 9 9c4 7 8 19 11 22z").P("M25 11c-3 0-6 3-9 8c-2 3-4 7-5.500 11c5-1 7-8 14.500-8c4 0 6 3 9-2c-3-5-6-9-9-9z", "h", 0); [s.C(x, y, 1.5, "s", 0) for x, y in ((18, 31), (26, 28), (33, 33), (13, 37), (24, 37), (38, 38))] if not s.small else 0
variant("peat", "heap", "#66452e", "#c9a981"); variant("sulphur", "heap", "#f3d23a", "#a8bfd4"); variant("slag", "heap", "#737a84", "#cdd3da")
@picture("#edc56b", "#a8d5ee")
def sand(s): s.P("M3 42.500c5-2 9-11 14-17c3-3.500 5.500-5 8-5s5 2 8 6c4 5.500 8 14 12 16z").P("M25 20.500c-2.500 0-5 1.500-8 5c-2 2.500-4 5.500-6 8.500c6 1 7-6 13-6c5 0 6 3 9-1.500c-3-4-5.500-6-8-6z", "h", 0); s.G("rotate(28 30 18)", lambda q: q.L("M30 4v18", 3).L("M30 4v18", 1.4, WOOD).L("M26 3.500h8", 2).P("M24.500 20h11v8c0 4-3 6.500-5.500 8c-2.500-1.500-5.500-4-5.500-8z", "g"))
variant("clay", "sand", "#c9764a", "#e8cdb2"); variant("kaolin", "sand", "#efe8db", "#b9c9d8")
@picture("#a9b0b9", "#dfe3e8")
def stone(s): s.P("M4 28l8-5h12l-6 5z", "l").R(4, 28, 14, 15, 1).P("M20 28l7-5h17l-7 5z", "l").R(20, 28, 17, 15, 1).P("M37 28l7-5v14l-7 6z", "d").P("M12 13l7-5h18l-7 5z", "l").R(12, 13, 18, 13, 1).P("M30 13l7-5v12l-7 6z", "d")
variant("limestone", "stone", "#e5dcc6", "#b8c4a6")
@picture("#c44e34", "#f3cdb0")
def bricks(s):
    for x, y, w in ((3, 33, 20), (25, 33, 20), (3, 22, 9), (14, 22, 20), (36, 22, 9), (9, 11, 20)): s.R(x, y, w, 10, 1.2); s.small or s.R(x + 2.2, y + 2, w - 4.4, 1.8, .9, "h", 0)
@picture("#4a86cf", "#a9c7ea")
def salt(s): s.P("M14 17h20l3.500 24c.200 2-1 3.500-3 3.500h-21c-2 0-3.200-1.500-3-3.500z", "p").P("M13.500 14c.500-6.500 4.700-10.500 10.500-10.500s10 4 10.500 10.500z", "g").R(11.5, 13, 25, 5.5, 2, "g").P("M13 24.500h22l1.700 12h-25.400z", "b", .7).L("M27.500 27.800c-1-1-2.200-1.200-3.500-1.200c-1.800 0-3 .700-3 2c0 2.900 6.300 1.200 6.300 4.200c0 1.300-1.300 2.100-3.200 2.100c-1.500 0-2.800-.500-3.500-1.500", 1.1, "w"); [s.C(x, y, 1.2, "i", 0) for x, y in ((19.5, 10), (24, 7.8), (28.5, 10))]
@picture("#f7d322", "#8f98a3")
def uranium(s): s.C(24, 24, 20, "b"); [s.G("rotate(%d 24 24)" % a, lambda q: q.P("M24 24l-7.500-13a15 15 0 0 1 15 0z", "k", 0)) for a in (0, 120, 240)]; s.C(24, 24, 4.6, "b", .9)

# ---- liquids

# ---- liquids
def barrel(s, f="b"): s.P("M8 9v30c0 3 7 5.500 16 5.500s16-2.500 16-5.500v-30z", f).E(24, 9.5, 16, 5.500, "l").L("M8.500 20c2 3 8 4.500 15.500 4.500s13.500-1.500 15.500-4.500M8.500 31c2 3 8 4.500 15.500 4.500s13.500-1.500 15.500-4.500", .9)
def drop(s, x, y, k, f="p", o=1): s.G("translate(%s %s) scale(%s)" % (x, y, k), lambda q: q.P("M0-13c5 7 9 11 9 16a9 9 0 0 1-18 0c0-5 4-9 9-16z", f, o / k))
@picture("#d2453a", "#aab4c0")
def oil(s): barrel(s); s.C(24, 29.5, 9.6, "p", .8); drop(s, 24, 30, .62, "k", 0)
@picture("#5f86b5", "#c5d3e3")
def barrels(s): barrel(s)
@picture("#df4b3c", "#f8c56a")
def fuel(s): s.R(5, 5, 25, 38, 3).R(10, 10, 15, 11, 1.5, "b" + PANE, .8).R(2.5, 40, 30, 4.5, 1.5, "k").T("M31 24h3c2 0 3 1 3 3v8c0 5 7 5 7 0v-16l-7-8", 1.2, "#6a7480"); s.P("M17.500 24.500c3 4 4.500 5.500 4.500 8a4.500 4.500 0 0 1-9 0c0-2.500 1.500-4 4.500-8z", "#ffe27a", 0)
@picture("#2e8ce8", "#b3defb")
def water(s): s.P("M24 3c8 11 15 18 15 26.500a15 15 0 0 1-30 0c0-8.500 7-15.500 15-26.500z").L("M15 30c0 5 3 8.500 7 9.500", 1.8, "w")
@picture("#d3dbe4", "#8dc5ee")
def milk(s): s.P("M17 5h14v7c6 3 8 7 8 12v16c0 2.500-1.500 4-4 4h-22c-2.500 0-4-1.500-4-4v-16c0-5 2-9 8-12z", "b").R(14, 4, 20, 6, 2, "l").L("M9.500 24h29", .9).L("M9.500 37h29", .9).P("M24 26c3 4 4.500 5.500 4.500 7.500a4.500 4.500 0 0 1-9 0c0-2 1.500-3.500 4.500-7.500z", "w", .7).L("M9 23c-4 0-5 3-5 5.500s1 5 5 5M39 23c4 0 5 3 5 5.500s-1 5-5 5", 1.4)
@picture("#25b3a0", "#a6e3d8")
def chemicals(s): s.P("M18 5h12v12l11 20c2 4 0 7-4 7h-26c-4 0-6-3-4-7l11-20z", "p").P("M14.300 28h19.400l5.800 10.500c1 2.500 0 3.800-2.500 3.800h-26c-2.500 0-3.500-1.300-2.500-3.800z", "b", 0).P("M18 5h12v12l11 20c2 4 0 7-4 7h-26c-4 0-6-3-4-7l11-20z", "n").R(15.5, 3.5, 17, 4.5, 2, "g"); s.small or s.C(20, 36, 2.2, "h", 0).C(28, 33, 1.7, "h", 0).C(27, 39, 1.3, "h", 0)
@picture("#f4a71d", "#b98850")
def beer(s): s.P("M33 19h5c4 0 6 2 6 6v6c0 4-2 6-6 6h-5", "n", 1.7).P("M8 14h26v26c0 2.500-1.500 4-4 4h-18c-2.500 0-4-1.500-4-4z").L("M16 23v14M26 23v14", 1.2, "h").P("M8 18c-4-1-5-8 1-9c1-5 8-6 11-3c4-3 10-1 11 3c6 0 7 8 2 9c-2 1-4 0-5-1c-2 4-7 4-9 0c-2 3-8 4-11 1z", "p")
@picture("#2f7048", "#e3a3b2")
def wine(s):
    s.P("M9.800 9h6.400v5c0 3.500 4.800 4.500 4.800 10.500v17c0 1.900-1.100 3-2.800 3h-10.400c-1.700 0-2.800-1.100-2.800-3v-17c0-6 4.800-7 4.800-10.500z").R(8.8, 3.5, 8.4, 8, 1.2, "b#97203f").R(5, 27, 16, 10.5, 0, "b" + CREAM, .7)
    s.L("M34.500 30v13", 1.7).L("M28 44h13", 1.7).P("M25.500 14h18c1.500 10-1.500 17.500-9 17.500s-10.500-7.500-9-17.500z", "p").P("M25.600 20.500h17.800c-.300 6-3.300 9.500-8.900 9.500s-8.600-3.500-8.900-9.500z", "b#a81c45", 0).P("M25.500 14h18c1.500 10-1.500 17.500-9 17.500s-10.500-7.500-9-17.500z", "n")
@picture("#f2c02b", "#c3d27a")
def edible_oil(s): s.P("M19.500 10h9v4c0 3.500 6.500 4.500 6.500 10.500v16.500c0 2.200-1.300 3.500-3.500 3.500h-15c-2.200 0-3.500-1.300-3.500-3.500v-16.500c0-6 6.500-7 6.500-10.500z").R(18, 3.5, 12, 7, 1.6, "b#4b7f2f").C(24, 31, 8, "b" + CREAM, .7).G("rotate(24 24 31)", lambda q: q.E(24, 32, 3.4, 4.6, "b#73952c", .7).P("M24 27c0-2.500 1.500-4 4.500-4c0 2.500-1.500 4-4.500 4z", "#73952c", .5)).L("M17 21.500c1-1.500 2.200-2.500 3.300-3.500", 1.2, "w")

# ---- farms
def leaf(s, x, y, a, f="b"): s.G("translate(%s %s) rotate(%s)" % (x, y, a), lambda q: q.P("M0 0c-4.500-3-4.500-9 0-13c4.500 4 4.500 10 0 13z", f, .8))
@picture("#efa823", "#fbe36f")
def grain(s):
    s.T("M24 44.500v-20", 1.1, "#cf8c1a")
    for y in (36, 28.5, 21): leaf(s, 22.5, y, -38, "b"); leaf(s, 25.5, y, 38, "d")
    leaf(s, 24, 15.5, 0, "l")
@picture("#ffd22b", "#b5da7c")
def maize(s): s.P("M24 3c7 5 9 13 9 21s-3 15-9 17c-6-2-9-9-9-17s2-16 9-21z"); s.L("M15.800 17h16.400M15.200 24h17.600M16 31h16M24 6v30M19.700 9v26M28.300 9v26" if not s.small else "M16 16h16M15.500 26h17M24 6v28", .6); s.P("M5 19c9 2 16 10 18 25c-10-1-18-10-18-25z", "b" + LEAF).P("M43 19c-9 2-16 10-18 25c10-1 18-10 18-25z", "d" + LEAF)
@picture("#8c5532", "#dcb48a")
def cattle(s): s.T("M10 12c-6-1-6-6-4.500-8M38 12c6-1 6-6 4.500-8", 1.3, "#f6e7c4"); s.P("M12 14c-5-2-9 1-10 5c4 3 8 2 11-1zM36 14c5-2 9 1 10 5c-4 3-8 2-11-1z").P("M11 11c4-4 22-4 26 0c2 7-1 14-3 20c-2 5-18 5-20 0c-2-6-5-13-3-20z", "p").P("M20.500 8.200c1 5.800 0 13-4 15c-3 .500-5-3-5.700-6c-.500-2.300-.500-4.200.200-6.200c2-1.700 5.500-2.500 9.500-2.800zM37.400 14c-3-.500-6.900 1-7.400 5c-.300 4 2 7.500 5 8.500c1.500-4.500 3-9 2.400-13.500z", "b", 0).P("M11 11c4-4 22-4 26 0c2 7-1 14-3 20c-2 5-18 5-20 0c-2-6-5-13-3-20z", "n").E(24, 35.5, 11, 8, "b#f3aa9f").C(17, 20.5, 2.6, "w", 0).C(31, 20.5, 2.6, "w", 0).C(17.3, 20.8, 1.7, "i", 0).C(30.7, 20.8, 1.7, "i", 0).E(20, 35, 1.7, 2.1, "i", 0).E(28, 35, 1.7, 2.1, "i", 0)
@picture("#f8f3e6", "#96cb74")
def sheep(s): s.P("M12 35c-6 .500-9.500-5-7.500-10c-4-5-1-11.500 4.500-12c1-6 8-8.500 12-5.500c4-4 11.500-3 13.500 2c6-1 10.500 4.500 8.500 10c3 5 .500 11-5 12c-1 3-4 4-7 3.500h-19z").G("rotate(-16 10 25)", lambda q: q.E(9.5, 25.5, 6, 3, "b#5a4a40")).G("rotate(16 38 25)", lambda q: q.E(38.500, 25.5, 6, 3, "b#5a4a40")).P("M14.500 22c0-4 4-6 9.500-6s9.500 2 9.500 6c0 8-2.500 22.500-9.500 22.500s-9.500-14.500-9.500-22.500z", "b#5a4a40").P("M14 21c-2.500-3 0-6.500 3-5.500c.800-3 5-3.500 6.800-1.500c2.200-2 6-.800 6.200 2c3.500-.300 5 3 2.500 5.500c-4 2.500-14 2.500-18.500-.500z", "b", .8).C(19.800, 27, 2.3, "w", 0).C(28.200, 27, 2.3, "w", 0).C(20.200, 27.300, 1.2, "i", 0).C(27.800, 27.300, 1.2, "i", 0).L("M21.800 38.500l2.200 1.600l2.200-1.600", .9, "#e9b9aa")
@picture("#f1e7d3", "#cdbb9a")
def wool(s): s.P("M11 38c-7-1-10-8-6-13c-3-6 2-12 8-11c2-6 10-8 14-4c5-3 12 0 12 6c6 2 7 9 3 13c1 6-5 10-10 8c-4 5-13 6-16 1z").L("M15 22c0-5 7-6 9-2c1 3-2 6-5 4M28 30c0-5 7-6 8-2c0 3-3 5-5 3M13 32c1-3 5-3 6 0", 1)
@picture("#4a9ee2", "#b7e2f2")
def fish(s): s.P("M33 24l12-10c-2 7-2 13 0 20z", "d").P("M2.500 24c6-10 14-13 20-13c7 0 12 6 14 13c-2 7-7 13-14 13c-6 0-14-3-20-13z").L("M16 13.500c4 6 4 15 0 21", .9).C(10, 21.5, 2, "i", 0).L("M23 19c2 3 2 7 0 10M29 20c1.500 3 1.500 5 0 8", .8)
@picture("#7cc542", "#f6e39a")
def fruit(s): s.P("M24 15c-4-4-19-4-19 11c0 10 7 18 13 18c3 0 4-1.500 6-1.500s3 1.500 6 1.500c6 0 13-8 13-18c0-15-15-15-19-11z").L("M24 15c0-4 1-7 3.500-10", 1.800).P("M27 11c1-6 7-8 13-7c0 6-6 9-13 7z", "d" + LEAF).L("M11 24c0-3 2-5 5-5", 1.6, "w")
@picture("#a9582f", "#f4a596")
def food(s): s.C(24, 25, 15.5, "p").C(24, 25, 10.6, "#e6eaef", 0).P("M16.500 22.500c1.500-4.500 9-5 11-1c1.500 3.500-1.500 6.500-5.500 6.300c-3.500-.200-6.500-2.300-5.500-5.300z", "b", .7).C(29.5, 28, 3.6, "b" + LEAF, .7).C(22.5, 31.2, 2.8, "b#ffcf3f", .6).T("M7 5v11M4 5v7c0 5 6 5 6 0v-7M7 16v27", 1.0, "#d5dce4").L("M41.500 43v-17l-4-2c0-9 1-16 4-19z", 3).P("M41.500 43v-17l-4-2c0-9 1-16 4-19z", "g", 0)
@picture("#8f5429", "#e3c19c")
def coffee(s): s.G("rotate(-32 24 24)", lambda q: q.E(24, 24, 14.5, 20).L("M25 5.500c-6 8 5 12 0 19c-5 6 3 12-1 18.500", 1.5))
@picture("#74b83e", "#d3ea9f")
def beans(s): s.P("M8 7c-4 14 6 32 32 35c5 0 5-6 1-7c-14-4-22-14-24-27c-1-5-7-6-9-1z").C(15.5, 18, 4.2, "l", .7).C(21, 27, 4.4, "l", .7).C(30, 34, 4.2, "l", .7)
@picture("#c9508e", "#f3c6dc")
def beet(s): s.P("M20 17c-4-7-9-8-11-13c6-1 11 2 14 7c0-4 0-6 2-8c3 3 3 6 2 9c3-4 7-6 12-6c-2 6-8 7-10 11z", "b" + LEAF).P("M24 45c-3-6-15-9-15-19c0-7 7-11 15-11s15 4 15 11c0 10-12 13-15 19z").L("M12 27c5 3 10 3 14 2M22 36c4 0 7-1 10-3", 1)
@picture("#9cc443", "#f2e6a4")
def cane(s): s.P("M24 15c-4-8-12-11-19-9c3 5 9 9 19 11zM24 15c4-8 12-11 19-9c-3 5-9 9-19 11z", "b" + LEAF); [s.R(x, y, 9, 45 - y, 1.5, f).L("M%s %sh7M%s %sh7" % (x + 1, y + 10, x + 1, y + 20), 1) for x, y, f in ((9, 19, "d"), (30, 19, "d"), (19.5, 13, "b"))]
@picture("#ffffff", "#c9b48c")
def cotton(s): s.L("M24 45v-12", 2.2).P("M24 38c-6 1-11-1-14-7c6-1 12 1 14 7zM24 38c6 1 11-1 14-7c-6-1-12 1-14 7z", "b" + LEAF).P("M13 28c-7-2-7-12 1-13c1-8 12-12 17-5c8-2 13 6 8 12c3 7-6 12-11 8c-4 5-12 4-15-2z", "p").L("M24 16v9M18 19c0 4 2 6 5 7M31 18c0 5-3 7-7 8", 1.1)
@picture("#91603a", "#9ed3a0")
def rubber(s): s.P("M8 3h21v42h-21z").P("M8 3h5.500v42h-5.500z", "h", 0).P("M8 3h21v42h-21z", "n").L("M10 8l14 6M10 15.500l14 6M10 23l14 6", 1.5, "#fbf3df").L("M24.500 14v17", 1.7, "w").P("M17 31h27l-3.500 12c-.500 1.700-1.500 2.500-3.200 2.500h-13.600c-1.700 0-2.700-.800-3.200-2.500z", "b#4f8fd0").E(30.5, 31, 13.5, 3.7, "w", .9)

# ---- wood and paper
@picture("#80502c", "#9ccb82")
def wood(s): s.G("translate(.3 1) scale(.955)", lambda s: [(s.P("M%s %sl13-6h1a7.600 7.600 0 0 1 4 13.500l-12 7z" % (x, y - 7.6), "b"), s.C(x, y, 7.7, "b#efc78f"), s.L("M%s %sa4.300 4.300 0 1 1-.01 0" % (x, y - 4.3), .75, "#a9713c"), s.C(x, y, 1.3, "#a9713c", 0)) for x, y in ((20, 15.5), (11, 34), (27.5, 34))])
@picture("#dea65f", "#bf9468")
def timber(s): s.P("M4 36.500l12-7h28l-12 7z", "l").R(4, 36.5, 28, 7.5, .8).P("M32 36.500l12-7v7l-12 7.500z", "d").P("M8 25.500l11-6h25l-12 6z", "l").R(8, 25.5, 24, 7.5, .8).P("M32 25.500l12-6v7l-12 6.500z", "d").P("M4 14l12-7h28l-12 7z", "l").R(4, 14, 28, 7.5, .8).P("M32 14l12-7v7l-12 7.500z", "d")
@picture("#7f9dbd", "#a9c8e8")
def paper(s): s.G("rotate(-9 24 44)", lambda q: q.R(9, 6, 27, 36, 1.5, "p")).P("M12 5.500c0-1 .700-1.700 1.700-1.700h16.300l9 9v29.500c0 1-.700 1.700-1.700 1.700h-23.600c-1 0-1.700-.700-1.700-1.700z", "p").P("M30 3.800v9h9z", "#c3d2e2", .8).L("M17 19h17M17 25h17M17 31h17M17 37h10" if not s.small else "M17 20h17M17 28h17M17 36h10", 1, "m")
@picture("#a25fd6", "#f2cfe8")
def textiles(s): s.P("M17 6c2 4 12 4 14 0l8 3l6 10l-7 5l-3-3v22h-22v-22l-3 3l-7-5l6-10z").L("M13 21v-5M35 21v-5", .9)

# ---- made in a factory

# ---- made in a factory
@picture("#cf9350", "#f9b54f")
def goods(s): s.P("M4 14.500l20-9.500l20 9.500l-20 9.500z", "l").P("M4 14.500l20 9.500v20.500l-20-9.500z").P("M44 14.500l-20 9.500v20.500l20-9.500z", "d").P("M12.500 10.500l20 9.500v8l4-2v-8l-20-9.500z", "b#f6e2b3", .7)
@picture("#c08443", "#ecd6b3")
def crate(s): s.R(4, 7, 40, 35, 2.5).L("M9 36l30-23M9 13l30 23", 3).L("M9 36l30-23M9 13l30 23", 1.4, "h").R(4, 7, 40, 6.5, 2, "l").R(4, 35.5, 40, 6.5, 2, "d")
@picture("#3f9de0", "#bfe3f8")
def cooled(s): s.R(4, 6, 40, 37, 4).R(9, 11, 30, 27, 2, "d", 0); [s.G("rotate(%d 24 24.500)" % a, lambda q: q.L("M24 13v11.500M20.500 15l3.500 3.500l3.500-3.500", 1.7, "w")) for a in range(0, 360, 60)]
@picture("#4583d6", "#e6d3b1")
def covered(s): s.R(10, 27, 28, 17.5, 1.5, "b#cf9350").R(21, 27, 6, 17.5, 0, "b#f6e2b3", .6).L("M24 20v7", 1.5).P("M3 23c1-11.500 10-18.500 21-18.500s20 7 21 18.500q-4.200-4-8.400 0q-4.200-4-8.400 0q-4.200-4-8.400 0q-4.200-4-8.400 0q-4.200-4-8.400 0z").P("M24 4.500c-4 4-7.800 11-8.400 18.500q4.200-4 8.400-0q4.200-4 8.400 0c-.600-7.500-4.400-14.500-8.400-18.500z", "l", 0).L("M24 4.500c-4 4-7.800 11-8.400 18.500M24 4.500c4 4 7.800 11 8.400 18.500", .8).P("M3 23c1-11.500 10-18.500 21-18.500s20 7 21 18.500q-4.200-4-8.400 0q-4.200-4-8.400 0q-4.200-4-8.400 0q-4.200-4-8.400 0q-4.200-4-8.400 0z", "n")
@picture("#bcc3cc", "#d6dbe1")
def cement(s): s.P("M8 10c-1.700 10-1.700 24 0 34.500h29c1.700-10.500 1.700-24.500 0-34.500z").R(7.5, 4, 30, 6.2, .8, "l").P("M7 16.500h31.300c.200 3 .300 6 .300 9h-31.900c0-3 .100-6 .300-9z", "b#ec8a2b", .7); s.small or s.L("M11 7.100h1.500M16 7.100h1.500M21 7.100h1.500M26 7.100h1.500M31 7.100h1.500", .8); s.P("M16.500 44l8-15.500l10.500 9.500z", "g").T("M31 32.500l3.500-3.500", 1.1, "#9aa4b0").T("M35 28.500l7-7", 2.4, "#c4582f")
@picture("#f7a81b", "#b9dd8b")
def honey(s):
    s.P("M7 19h21c3 1.500 4.500 4 4.500 7.500v12.500c0 3.500-2 5.500-5.500 5.500h-19c-3.500 0-5.500-2-5.500-5.500v-12.500c0-3.500 1.500-6 4.500-7.500z").R(4.5, 12, 26, 7.5, 2.2, "b#d99a55").R(8, 26.5, 19, 11, 2, "b" + CREAM, .7); s.small or s.P("M17.500 28l3.500 2v4l-3.500 2l-3.500-2v-4z", "b", .6)
    s.G("rotate(-14 37 14)", lambda q: q.E(33.5, 7.5, 3.4, 5.2, "#e9f5fd", .8).E(40, 7, 3.4, 5.2, "#e9f5fd", .8).E(37, 14.5, 8.6, 5.7, "b#ffcf2e").L("M34.200 10v9M38.600 9.500v10", 1.5).C(30.8, 13.5, 1.1, "i", 0))
@picture("#6fbf3f", "#ecd7a8")
def sprout(s): s.T("M24 34v-14", 1.2, LEAF).P("M24 23c-9.500 0-15-5-15-14c9.500 0 15 5 15 14z").P("M24 19c0-8 5-13 14-13c0 8-5 13-14 13z", "l").P("M4 44c2-8.500 9.500-13 20-13s18 4.500 20 13z", "b#855632"); [s.C(x, y, 1.6, "#f4efe2", 0) for x, y in ((13, 40), (20, 36.5), (28, 39.5), (35, 38.5))]
@picture("#5b92d2", "#cfdaea")
def supplies(s): s.P("M20.500 3.500h7l1 5l4 1.700l4.300-2.900l5 5l-2.900 4.300l1.700 4l5 1v7l-5 1l-1.700 4l2.900 4.300l-5 5l-4.300-2.900l-4 1.700l-1 5h-7l-1-5l-4-1.700l-4.300 2.900l-5-5l2.900-4.300l-1.700-4l-5-1v-7l5-1l1.700-4l-2.900-4.300l5-5l4.300 2.900l4-1.700z").C(24, 25, 7.5, "p")
def beam(s, x, y): s.G("translate(%s %s)" % (x, y), lambda q: q.P("M17 0l14-7l0 4l-4 2v8l4-1.500v4.500l-14 7z", "d").P("M0 0h17l14-7h-17z", "l").P("M0 0h17v4.500h-5.500v8h5.500v4.500h-17v-4.500h5.500v-8h-5.500z"))
@picture("#b7c3d0", "#8fabc9")
def steel(s): beam(s, 14, 10.5); beam(s, 3, 27)
@picture("#8794a3", "#d3dbe4")
def pipes(s): s.G("translate(.3 1) scale(.955)", lambda s: [(s.P("M%s %sl13-6h1a7.500 7.500 0 0 1 4 13.500l-12 7z" % (x, y - 7.5), "d"), s.C(x, y, 7.6, "l"), s.C(x, y, 4, "k", .7)) for x, y in ((20, 15.5), (11, 34), (27.5, 34))])
@picture("#de4335", "#cfd6dd")
def scrap(s): s.P("M8 4h9v13a7 7 0 0 0 14 0v-13h9v13a16 16 0 0 1-32 0z").P("M8 4h9v6h-9zM31 4h9v6h-9z", "p"); s.P("M4 43l5-8l8 3l4-6l7 5l8-5l3 6l6 5z", "g")
@picture("#6e7f8b", "#c4ced6")
def trash(s): s.P("M18 7v-3h12v3", "n", 1.6).P("M9 14h30l-3 27c-.300 2-1.500 3-3.500 3h-17c-2 0-3.200-1-3.500-3z").R(5.5, 7.5, 37, 6.5, 2, "l").L("M17.500 20l1.200 17.500M24 20v17.500M30.500 20l-1.200 17.500", 1.2)
@picture("#8fd3ee", "#c9ecd9")
def glass(s): s.G("skewY(-9) translate(0 5)", lambda q: q.R(7, 6, 34, 34, 2, "l").P("M12 34l20-24h6l-22 26h-4z", "w", 0).P("M22 36l16-19v6l-11 13z", "w", 0))
@picture("#3fb0ee", "#f7b0cf")
def plastics(s): s.P("M19.500 9h9v4c0 4 7 6 7 12c0 3-2 4-2 6s2 3 2 5v4.500c0 2.300-1.300 3.500-3.500 3.500h-16c-2.200 0-3.500-1.200-3.500-3.500v-4.500c0-2 2-3 2-5s-2-3-2-6c0-6 7-8 7-12z", "l").P("M12.500 23.500h23l.300 1.500c0 3-2 4-2 6h-19.600c0-2-2-3-2-6z", "w", .7).L("M13.500 37.500h21", .8).R(18, 3.5, 12, 6, 1.6, "b#2560c4").L("M18.300 18.500c-1 .800-1.800 1.500-2.300 2.500", 1.2, "w")
@picture("#464c56", "#d2d7dd")
def tyres(s):
    import math
    s.P("M17.500 3.500h13a14.500 20.500 0 0 1 0 41h-13z", "d", 0)
    for a in range(-66, 67, 22 if not s.small else 33): x, y = 14.5 * math.cos(math.radians(a)), 24 + 20.5 * math.sin(math.radians(a)); s.L("M%.1f %.1fh12.500" % (18 + x, y), .8, "#868e99")
    s.P("M17.500 3.500h13a14.500 20.500 0 0 1 0 41h-13z", "n").E(17.5, 24, 14.5, 20.5).L("M17.500 8a11 16 0 1 1-.01 0", .7, "#868e99").E(17.5, 24, 7.6, 11, "g").E(17.5, 24, 2.4, 3.6, "k", .6)
@picture("#dd3f34", "#a9c6e4")
def car(s): s.P("M3 34v-7c0-3 2-4 5-4.500l5-1l6-8c1-1.500 2-2 4-2h8c2 0 3 .500 4 2l5 8c3 .500 5 2 5 5v7.500z").P("M17 21.500l4.500-6c.500-.700 1-1 2-1h1.500v7zM28 14.500h2.500c1 0 1.500.300 2 1l3.500 6h-8z", "b" + PANE, .7).C(13.5, 34.5, 5.6, "k").C(35.5, 34.5, 5.6, "k").C(13.5, 34.5, 2, "g", 0).C(35.5, 34.5, 2, "g", 0).C(5.6, 27.3, 1.8, "#ffe27a", .5).L("M26.500 26h3", .9)
variant("car_blue", "car", "#2f78d0", "#f5d7a1")
@picture("#f5aa1f", "#a3b9d0")
def truck(s): s.P("M30 15h7c1.500 0 2.500.500 3.300 2l4.200 8v11h-14.500z", "l").P("M34 18.500h3.500l3.500 7h-7z", "b" + PANE, .7).P("M2.500 11h26.500v18l-3 6h-20.500z").L("M9.500 15v14M16 15v14M22.500 15v14", 1, "s").R(3.5, 33.5, 41, 4, 1.5, "k", .7).C(11.5, 38, 5.400, "k").C(35, 38, 5.400, "k").C(11.5, 38, 1.900, "g", 0).C(35, 38, 1.900, "g", 0)
@picture("#d43b33", "#c7d9a8")
def train(s): s.L("M14 38l-6 7M34 38l6 7", 2.6).P("M10 10c0-4 6-6.500 14-6.500s14 2.500 14 6.500v23c0 4-3 6-6 6h-16c-3 0-6-2-6-6z").P("M14 11h20v11h-20z", "b" + PANE, .8).L("M24 11v11", .9).R(10, 25, 28, 4, 0, "b" + CREAM, .6).C(16, 33.500, 2.500, "#fff3b0", .7).C(32, 33.500, 2.500, "#fff3b0", .7)
@picture("#383d46", "#ffdf7e")
def battery(s): s.R(17, 3.5, 14, 7, 2, "g").R(10, 8.5, 28, 36, 4).P("M10 20v-7.500c0-2.500 1.500-4 4-4h20c2.500 0 4 1.500 4 4v7.500z", "b#ec9a37").P("M26 21l-8 11h5.500l-2 9l8.500-12h-5.500z", "b#ffe04a", .8)

# ---- sweets and toys
@picture("#e4ebf5", "#a9c3ee")
def sugar(s): s.P("M4 27l10-5l10 5l-10 5zM24 27l10-5l10 5l-10 5zM14 12l10-5l10 5l-10 5z", "p").P("M4 27l10 5v11l-10-5zM24 27l10 5v11l-10-5zM14 12l10 5v11l-10-5z", "l").P("M24 27l-10 5v11l10-5zM44 27l-10 5v11l10-5zM34 12l-10 5v11l10-5z", "b")
@picture("#f58a25", "#fbc6dc")
def sweets(s): s.P("M12 24l-9.500-9v18zM36 24l9.500-9v18z", "l").C(24, 24, 13.5).P("M20 11c5 6 5 20 0 26c-3-1-5-2.500-6.500-4.500c3-5 3-12 0-17c1.500-2 3.500-3.500 6.500-4.500z", "p", .7).P("M31 12.500c4 6 4 17 0 23c2-1 6.500-5.500 6.500-11.500s-4.500-10.500-6.500-11.500z", "p", .7)
@picture("#d98a2f", "#fbe6a2")
def toffee(s): s.P("M9 17l-6-8l3 17zM39 31l6 8l-3-17z", "b#ffd976").G("rotate(18 24 24)", lambda q: q.R(9, 14, 30, 20, 4).L("M16 14.500v19M32 14.500v19", 1).L("M20 20h8", 1.6, "h"))
@picture("#f78fc3", "#b9e3fa")
def candyfloss(s): s.P("M20 28h8l-4 17.500z", "p").P("M12 31c-8 0-10-9-4-12c-2-8 6-13 11-10c4-7 14-5 15 1c8 0 11 8 6 12c3 6-3 11-9 9c-5 4-14 4-19 0z").L("M15 22c4-6 15-6 18 0M19 26c3-2 8-2 11 0", 1.1, "h")
@picture("#6fc1f6", "#d5eefc")
def bubbles(s): [(s.C(x, y, r, "l"), s.L("M%s %sa%s %s 0 0 1 %s -%s" % (x - r * .55, y - r * .05, r * .6, r * .6, r * .5, r * .5), 1.2, "w")) for x, y, r in ((17, 29, 13.5), (35, 14, 9), (38, 36, 6), (13, 8.5, 4.5))]
@picture("#5a2c19", "#ee6a5c")
def cola(s): s.P("M20 8h8v5c0 4 6 7 6 13c0 3-2 4-2 6.500s2 4 2 7c0 3-1.500 5-4 5h-12c-2.500 0-4-2-4-5c0-3 2-4.500 2-7s-2-3.500-2-6.500c0-6 6-9 6-13z").P("M14.300 22h19.400c.300 1.200 .400 2.600 .300 4c0 3-2 4-2 7.500h-16c0-3.500-2-4.500-2-7.500c0-1.400 0-2.800 .300-4z", "b#e23c31", .7).C(24, 27.600, 3.5, "w", 0).R(18.5, 3.5, 11, 5.5, 1.3, "b#dd3a30").L("M19.500 16.500c-1 1.200-2 2.200-2.600 3.300", 1.1, "#c08a6e")
@picture("#f68d20", "#ffe98c")
def fizzy(s): s.P("M13 9l3-5h16l3 5v30l-3 5h-16l-3-5z").P("M13 9l3-5h16l3 5z", "g").P("M13 39h22l-3 5h-16z", "g").P("M13 28c7-9 14 3 22-8v9c-8 10-15-2-22 7z", "p", .7)
@picture("#bb7c3f", "#d3bdf5")
def toys(s): s.C(12, 12, 6.5).C(36, 12, 6.5).C(24, 21, 15).E(24, 26.5, 7, 5.5, "b#f3d8aa", .8).C(17.5, 18, 2, "i", 0).C(30.5, 18, 2, "i", 0).E(24, 24.5, 2.6, 1.9, "i", 0).P("M8 45c1-7 6-10 16-10s15 3 16 10z", "d")

def drawn(name, size):
    import numpy as np, resvg_py
    from PIL import Image
    f, main, _ = PICTURES[name]; s = Sheet(size, main); f(s); png = resvg_py.svg_to_bytes(svg_string=s.svg(), width=size * 4, height=size * 4)      # four times as large, then made smaller
    a = np.array(Image.open(io.BytesIO(bytes(png))).convert("RGBA")).astype(float) / 255; a[..., :3] *= a[..., 3:]; a = a.reshape(size, 4, size, 4, 4).mean((1, 3)); n = a[..., 3:]
    a[..., :3] = np.where(n > 0, a[..., :3] / np.maximum(n, 1e-6), 0); a = (a * 255).round().astype(np.uint8); a[a[..., 3] == 0] = 0; return a
def on(a, ground):                                   # the picture on a plain ground
    import numpy as np
    f = a.astype(float); return (f[..., :3] * f[..., 3:] / 255 + np.array(ground) * (1 - f[..., 3:] / 255)).round().astype(np.uint8)
def grey(a, ground, much=.6):                        # as the program draws a cargo that is switched off
    import numpy as np
    f = a.astype(float); y = (f[..., :3] @ [.3, .59, .11])[..., None] * [1, 1, 1]; c = f[..., 3:] / 255 * much; return (y * c + np.array(ground) * (1 - c)).round().astype(np.uint8)
def grf(out):
    from toolbar_icons import packed
    data, pics, i = b"", b"", 0
    for size in SIZES:
        for name in PICTURES: i += 1; body = struct.pack("<BBHHhh", 3, 0, size, size, 0, 0) + packed(drawn(name, size).tobytes()); data += struct.pack("<IBI", 4, 0xFD, i); pics += struct.pack("<II", i, len(body)) + body
    data += struct.pack("<I", 0); open(out, "wb").write(b"\0\0GRF\x82\r\n\x1a\n" + struct.pack("<IB", len(data) + 1, 0) + data + pics + struct.pack("<I", 0)); print(out, len(PICTURES), "pictures in", len(SIZES), "sizes")
def camel(n): return "".join(p.capitalize() for p in n.split("_"))
def header(out):
    head = open(re.sub(r"[^/]*$", "", __file__) + "../../src/cargo_type.h", encoding="utf-8").read().split("*/")[0] + "*/\n\n"
    names = [camel(n) for n in PICTURES]; rows = ["\t" + ", ".join(names[i:i + 8]) + "," for i in range(0, len(names), 8)]
    text = head + "/** @file cargo_pictures.h The pictures of the cargoes and the colours of their buttons, written by together/icons/cargoes.py. */\n\n#ifndef CARGO_PICTURES_H\n#define CARGO_PICTURES_H\n\n#include \"../gfx_type.h\"\n\n/** The pictures in cargo_icons.grf, in their order. */\nenum class CargoPicture : uint8_t {\n" + "\n".join(rows) + "\n\n\tEnd, ///< End marker.\n};\n\n/** The ground of the button of each picture. */\nstatic constexpr Colour CARGO_PICTURE_GROUNDS[] = {\n"
    text += "\n".join("\t{%d, %d, %d}, // %s" % (*rgb(PICTURES[n][2]), camel(n)) for n in PICTURES) + "\n};\n\n#endif /* CARGO_PICTURES_H */\n"; open(out, "w", encoding="utf-8").write(text); print(out, len(names), "pictures; SPR_CARGO_ICONS_COUNT = 13 *", len(names))
def sheet(out, only=()):                             # for looking at them: large, on a light ground, on its button, switched off, and small
    from PIL import Image, ImageDraw, ImageFont
    names = [n for n in PICTURES if not only or n in only]; w = 9; light = (244, 246, 249); im = Image.new("RGB", (w * 210, (len(names) + w - 1) // w * 134), light); d = ImageDraw.Draw(im); font = ImageFont.load_default(13); put = lambda a, x, y: im.paste(Image.fromarray(a), (x, y))
    for i, n in enumerate(names):
        x, y = i % w * 210 + 8, i // w * 134 + 6; g = tuple(rgb(PICTURES[n][2])); big = Image.fromarray(on(drawn(n, 56), light)).resize((112, 112), Image.LANCZOS if 0 else Image.NEAREST); im.paste(big, (x, y))
        def tile(tx, ty, room, size, ground, f=on): d.rounded_rectangle((tx, ty, tx + room - 1, ty + room - 1), 4, ground, tuple(int(v * .6) for v in ground)); put(f(drawn(n, size), ground), tx + (room - size) // 2, ty + (room - size) // 2)
        tile(x + 118, y, 42, 36, g); tile(x + 118, y + 46, 42, 36, (226, 231, 236), grey); tile(x + 164, y, 34, 28, g); tile(x + 164, y + 38, 26, 20, g); put(on(drawn(n, 28), light), x + 164, y + 66); put(on(drawn(n, 20), light), x + 118, y + 92); put(on(drawn(n, 16), light), x + 144, y + 94); d.text((x, y + 114), n.replace("_", " "), (20, 24, 32), font=font)
    im.save(out); print(im.size, len(names), "pictures")
if __name__ == "__main__": {"sheet": lambda: sheet(sys.argv[2], sys.argv[3:]), "header": lambda: header(sys.argv[2])}.get(sys.argv[1], lambda: grf(sys.argv[1]))()

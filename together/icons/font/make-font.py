#!/usr/bin/env python3
"""Makes the font of the main menu from Overpass:  uv run --with fonttools python3 make-font.py <Overpass[wght].ttf> <OpenTTD-Menu.ttf>

Overpass is by The Overpass Project Authors, under the SIL Open Font License 1.1, without a reserved name; the copyright and the licence stay in the file.
One weight of the variable font, under a name of its own so that it never meets an Overpass of the computer, and as a plain style, so that Windows
does not make it bold a second time. The line is so high above and below the letters that capitals stand in the middle of a button.
"""
import sys
from fontTools.ttLib import TTFont
from fontTools.varLib.instancer import instantiateVariableFont
from fontTools import subset
f = TTFont(sys.argv[1]); print(len(f.getGlyphOrder()), "glyphs, weights", [(a.axisTag, a.minValue, a.maxValue) for a in f["fvar"].axes]); f = instantiateVariableFont(f, {"wght": 700})
o = subset.Options(); o.layout_features = ["kern", "mark", "mkmk", "ccmp"]; o.name_IDs = ["*"]; o.hinting = False; o.notdef_outline = True; o.glyph_names = False
s = subset.Subsetter(o); s.populate(unicodes=[c for c in f.getBestCmap() if c >= 32]); s.subset(f)
em = f["head"].unitsPerEm; cap = f["OS/2"].sCapHeight; up, down = round(cap / 2 + .60 * em), round(.60 * em - cap / 2); f["hhea"].ascent, f["hhea"].descent, f["hhea"].lineGap = up, -down, 0
t = f["OS/2"]; t.sTypoAscender, t.sTypoDescender, t.sTypoLineGap, t.usWinAscent, t.usWinDescent = up, -down, 0, up, down; t.usWeightClass = 400; t.fsSelection = (t.fsSelection & ~0x21) | 0x40; f["head"].macStyle &= ~3; f["head"].lowestRecPPEM = 6
n = f["name"]; old = {i: n.getDebugName(i) for i in (0, 9, 13, 14)}
for r in list(n.names): n.removeNames(nameID=r.nameID)
for i, v in {0: old[0], 1: "OpenTTD-Menu", 2: "Regular", 3: "OpenTTD-Menu, from Overpass Bold", 4: "OpenTTD-Menu", 5: "Version 1.0", 6: "OpenTTD-Menu", 10: "Overpass Bold as one file, with other line heights, for the main menu of a game. Changed from the original.", 13: old[13], 14: old[14]}.items():
    if v: n.setName(v, i, 3, 1, 0x409); n.setName(v, i, 1, 0, 0) if all(ord(c) < 256 for c in v) else None
f.save(sys.argv[2]); g = TTFont(sys.argv[2]); print("saved:", len(g.getBestCmap()), "characters; line", up, "+", down, "of", em, "; capitals", cap); [print(r.nameID, str(r)[:140]) for r in g["name"].names if r.platformID == 3]

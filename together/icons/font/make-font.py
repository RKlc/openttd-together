#!/usr/bin/env python3
"""Makes the letters of the game from Overpass:
    uv run --with fonttools --with ttfautohint-py python3 make-font.py <Overpass[wght].ttf> <../../../media/baseset> [<OverpassMono[wght].ttf>]

Overpass is by The Overpass Project Authors, under the SIL Open Font License 1.1, without a reserved name; the copyright and the licence stay in the files.
Each file is one weight of the variable font, under a name of its own so that it never meets an Overpass of the computer, and as a plain style, so that
Windows does not make it bold a second time.

    OpenTTD-Menu.ttf         the main menu. The line is so high above and below the letters that capitals stand in the middle of a button.
    OpenTTD-Clear.ttf        all windows. Its capitals and lines are as high as those of OpenTTD-Sans.ttf, which it stands in for, and it is as wide, so no window changes its size.
    OpenTTD-ClearSmall.ttf   the smallest letters, for OpenTTD-Small.ttf; bolder, because thin strokes would fade
    OpenTTD-ClearLarge.ttf   headlines, for OpenTTD-Serif.ttf
    OpenTTD-ClearMono.ttf    letters of equal width for the windows with long texts, for OpenTTD-Mono.ttf; from Overpass Mono, only made when its file is given
The clear ones also hold the symbols of the game (symbols.py), all but the last, and instructions that keep them sharp when they are small (ttfautohint).
None of them says how to place a single accent over a letter, because letters with accents are whole characters here: under Wine that table ended the game at a text like "haha ^^".
"""
import os, sys, tempfile
from fontTools import subset
from fontTools.ttLib import TTFont
from fontTools.varLib.instancer import instantiateVariableFont
import symbols

def one_weight(source, weight, features):
    f = instantiateVariableFont(TTFont(source), {"wght": weight}); o = subset.Options(); o.layout_features = features; o.name_IDs = ["*"]; o.hinting = False; o.notdef_outline = True; o.glyph_names = False
    s = subset.Subsetter(o); s.populate(unicodes=[c for c in f.getBestCmap() if c >= 32]); s.subset(f)
    for t in f["cmap"].tables:                       # the dash as wide as a figure, which Overpass lacks. Catalan has it in one text, and one missing letter sends a whole language to other letters
        if 0x2013 in t.cmap: t.cmap.setdefault(0x2012, t.cmap[0x2013])
    return f
def lines(f, **heights):                             # how high a line is above and below the letters, for every system
    for table, names in (("hhea", ("ascent", "descent", "lineGap")), ("OS/2", ("sTypoAscender", "sTypoDescender", "sTypoLineGap", "usWinAscent", "usWinDescent"))):
        for n in names: setattr(f[table], n, heights[n])
    o = f["OS/2"]; up, down = o.usWinAscent, o.usWinDescent; o.sTypoAscender, o.sTypoDescender, o.sTypoLineGap = up, -down, 0      # the height of a line; src/os/windows/font_win32.cpp reads it here, FreeType too
    f["OS/2"].usWeightClass = 400; f["OS/2"].fsSelection = (f["OS/2"].fsSelection & ~0x21) | 0x40; f["head"].macStyle &= ~3; f["head"].lowestRecPPEM = 6
def names(f, name, what):
    n = f["name"]; old = {i: n.getDebugName(i) for i in (0, 13, 14)}
    for r in list(n.names): n.removeNames(nameID=r.nameID)
    for i, v in {0: old[0], 1: name, 2: "Regular", 3: "%s, from Overpass" % name, 4: name, 5: "Version 1.0", 6: name, 10: what, 13: old[13], 14: old[14]}.items():
        if v: n.setName(v, i, 3, 1, 0x409); n.setName(v, i, 1, 0, 0) if all(ord(c) < 256 for c in v) else None
def without_accents(path):                           # the last step, so that nothing else in the file changes
    f = TTFont(path); g = f["GPOS"].table; kern = [i for i, r in enumerate(g.FeatureList.FeatureRecord) if r.FeatureTag == "kern"]
    if kern:
        for s in g.ScriptList.ScriptRecord:
            for l in [s.Script.DefaultLangSys] + [x.LangSys for x in s.Script.LangSysRecord]:
                if l is not None: l.FeatureIndex = [kern.index(i) for i in l.FeatureIndex if i in kern]; l.FeatureCount = len(l.FeatureIndex)
        g.FeatureList.FeatureRecord = [g.FeatureList.FeatureRecord[i] for i in kern]; g.FeatureList.FeatureCount = len(kern); used = sorted({i for r in g.FeatureList.FeatureRecord for i in r.Feature.LookupListIndex})
        for r in g.FeatureList.FeatureRecord: r.Feature.LookupListIndex = [used.index(i) for i in r.Feature.LookupListIndex]
        g.LookupList.Lookup = [g.LookupList.Lookup[i] for i in used]; g.LookupList.LookupCount = len(used)
    for t in ("GSUB", "STAT") if kern else ("GSUB", "GPOS", "GDEF", "STAT"): del f[t]
    f["OS/2"].usWinAscent, f["OS/2"].usWinDescent = f["head"].yMax, -f["head"].yMin      # Windows cuts off what is above or below these two: they have to hold the highest letter with its accents, not a line of text
    f.save(path)
def menu(source, out):
    f = one_weight(source, 700, ["kern", "mark", "mkmk", "ccmp"]); em = f["head"].unitsPerEm; cap = f["OS/2"].sCapHeight; up, down = round(cap / 2 + .60 * em), round(.60 * em - cap / 2)
    lines(f, ascent=up, descent=-down, lineGap=0, sTypoAscender=up, sTypoDescender=-down, sTypoLineGap=0, usWinAscent=up, usWinDescent=down)
    names(f, "OpenTTD-Menu", "Overpass Bold as one file, with other line heights, for the main menu of a game. Changed from the original."); f.save(out); without_accents(out)
def clear(source, weight, like, table, name, what, out):
    """The letters in the size of another font: as high capitals, as high lines. Without kerning, which would only be noise in whole pixels."""
    from ttfautohint import ttfautohint
    f = one_weight(source, weight, ["mark", "mkmk", "ccmp"]); old = TTFont(like); e = old["head"].unitsPerEm; cap = old["glyf"][old.getBestCmap()[ord("H")]].yMax / e
    em = round(f["OS/2"].sCapHeight / cap); f["head"].unitsPerEm = em; k = lambda v: round(v / e * em); h, t = old["hhea"], old["OS/2"]
    lines(f, ascent=k(h.ascent), descent=k(h.descent), lineGap=k(h.lineGap), sTypoAscender=k(t.sTypoAscender), sTypoDescender=k(t.sTypoDescender), sTypoLineGap=k(t.sTypoLineGap), usWinAscent=k(t.usWinAscent), usWinDescent=k(t.usWinDescent))
    symbols.add(f, table, em * cap / 8); names(f, name, what)
    with tempfile.TemporaryDirectory() as d:
        f.save(d + "/raw.ttf"); ttfautohint(in_file=d + "/raw.ttf", out_file=out, hinting_range_min=6, hinting_range_max=40, hinting_limit=200, no_info=True)
    without_accents(out)

if __name__ == "__main__":
    source, base = sys.argv[1:3]; mono = next((a for a in sys.argv[3:] if a.endswith(".ttf")), None); W = "Overpass in one weight, in the size of the letters that OpenTTD has always had, with the symbols of the game. Changed from the original."
    if "--menu" in sys.argv: menu(source, base + "/OpenTTD-Menu.ttf")
    clear(source, 600, base + "/OpenTTD-Sans.ttf", symbols.SYMBOLS, "OpenTTD-Clear", W, base + "/OpenTTD-Clear.ttf")
    clear(source, 700, base + "/OpenTTD-Small.ttf", symbols.SMALL_SYMBOLS, "OpenTTD-ClearSmall", W, base + "/OpenTTD-ClearSmall.ttf")
    clear(source, 700, base + "/OpenTTD-Serif.ttf", symbols.SYMBOLS, "OpenTTD-ClearLarge", W, base + "/OpenTTD-ClearLarge.ttf")
    if mono: clear(mono, 500, base + "/OpenTTD-Mono.ttf", {}, "OpenTTD-ClearMono", "Overpass Mono in one weight, in the size of the letters that OpenTTD has always had. Changed from the original.", base + "/OpenTTD-ClearMono.ttf")
    for n in ("Menu", "Clear", "ClearSmall", "ClearLarge", "ClearMono"): p = "%s/OpenTTD-%s.ttf" % (base, n); g = TTFont(p); print("%-24s %6d bytes, %d characters" % (os.path.basename(p), os.path.getsize(p), len(g.getBestCmap())))

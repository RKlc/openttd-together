#!/usr/bin/env python3
"""Writes the program's list of icons from order.py, menu_order.py and marks.py, so that the file with the icons and the program cannot differ:
    header.py <the program's source>/src/table/toolbar_icons.h
"""
import re, sys
from order import ORDER, MORE, SIZES
from menu_order import everything, FLIPS, MAIN
from marks import MARKS, MARK_SIZES
from pointers import POINTERS, SCALES
LARGE = ORDER + MORE + [n for n, _, _ in MAIN if n not in ORDER + MORE] + ["picker"]     # the ribbon and the main menu follow the screen: drawn for every size
MOST = 53                                                                                # all others follow the interface: not drawn larger than this
SMALL = 16                                                                               # and once more, for buttons that are smaller than the smallest of SIZES
NAMES = LARGE + [n for n in [*everything(), *FLIPS] if n not in LARGE]
def camel(n): return "".join(w[:1].upper() + w[1:] for w in re.split("-", n))
if __name__ == "__main__":
    head = open(sys.argv[1].replace("table/toolbar_icons.h", "toolbar_icons.h")).read(); licence = head[:head.index("/** @file")]
    open(sys.argv[1], "w").write(licence + '''/** @file toolbar_icons.h The icons and marks in toolbar_icons.grf, in the order of that file: all of them in the smallest size, then all in the next one, and so on. */

#ifndef TABLE_TOOLBAR_ICONS_H
#define TABLE_TOOLBAR_ICONS_H

/** The icons that are drawn separately for every size. */
enum class ToolbarIcon : uint16_t {
%s
	End, ///< End marker.
};

/** Width and height in pixels which the icons are drawn for. */
static constexpr uint TOOLBAR_ICON_SIZES[] = {%s};

/** Number of icons, from the first one, for the main toolbar and the main menu. Only these are drawn for every size. */
static constexpr uint TOOLBAR_ICONS_IN_ALL_SIZES = %d;

/** Largest size of all other icons. In the larger sizes the file holds an empty picture for them. */
static constexpr uint TOOLBAR_OTHER_ICONS_MAX_SIZE = %d;

/** Width and height in pixels of the icons for buttons that are too small for those above. They come after all others. */
static constexpr uint SMALL_ICON_SIZE = %d;

/** The small marks of windows and lists. */
enum class SmallMark : uint8_t {
%s
	End, ///< End marker.
};

/** The longer side in pixels which the marks are drawn for. */
static constexpr uint SMALL_MARK_SIZES[] = {%s};

/** The mouse pointers. */
enum class SharpPointer : uint8_t {
%s
	End, ///< End marker.
};

/** The sizes of the interface in percent which the pointers are drawn for. */
static constexpr uint SHARP_POINTER_SCALES[] = {%s};

#endif /* TABLE_TOOLBAR_ICONS_H */
''' % ("\n".join("\t%s," % camel(n) for n in NAMES), ", ".join(map(str, SIZES)), len(LARGE), MOST, SMALL, "\n".join("\t%s," % camel(n) for n in MARKS), ", ".join(map(str, MARK_SIZES)), "\n".join("\t%s," % camel(n) for n in POINTERS), ", ".join(map(str, SCALES)))); print(len(NAMES), "icons,", len(SIZES), "sizes;", len(MARKS), "marks,", len(MARK_SIZES), "sizes")

#!/usr/bin/env python3
"""For tests only, never in a program that is handed out. Usage: <this> <source folder> [undo]

Finds places for a line that goes from the land through a hill. Console command:
  find-through <rail|road> <length> <fewest corners> [<most>]   writes to the log every place of this length where a line with two new mouths can be built and so many corners of the land are moved, with what it costs
PX_SECOND=1 shows the mouths of a line that is dragged as if they were of glass.
"""
import sys
undo = "undo" in sys.argv; p = sys.argv[1] + "/src/console_cmds.cpp"; s = open(p, encoding="utf-8").read()
CODE = r'''
#include "through_hill.h"
/* PX_THROUGH */
static bool ConFindThrough(std::span<std::string_view> argv)
{
	if (argv.size() < 4) return false;
	const bool road = argv[1] == "road"; const auto number = [](std::string_view s) { int n = 0; for (char c : s) n = n * 10 + c - '0'; return n; };
	const int length = number(argv[2]); const size_t fewest = number(argv[3]), most = argv.size() > 4 ? number(argv[4]) : fewest; int found = 0;
	for (uint y = 4; y < Map::MaxY() - length - 4; y++) for (uint x = 4; x < Map::MaxX() - length - 4; x++) for (bool along_x : {true, false}) {
		const TileIndex a = TileXY(x, y), b = TileXY(x + (along_x ? length - 1 : 0), y + (along_x ? 0 : length - 1));
		if (GetTileSlope(a) != SLOPE_FLAT || GetTileMaxZ(b) > GetTileZ(a)) continue;
		const WayThroughHillTool tool{road, static_cast<uint8_t>(road ? to_underlying(ROADTYPE_ROAD) : to_underlying(RAILTYPE_RAIL)), static_cast<int16_t>(GetTileZ(a)), TileXY(1, 1), TileXY(Map::MaxX() - 1, Map::MaxY() - 1)};
		const auto plan = PlanWayThroughHill(a, b, tool);
		if (!plan.has_value() || plan->problem != INVALID_STRING_ID || plan->mouths.size() != 2 || plan->below.size() < 4 || plan->corners.size() < fewest || plan->corners.size() > most || plan->mouths[0].there || plan->mouths[1].there) continue;
		const CommandCost cost = TryWayThroughHill(DoCommandFlag::Auto, a, b, *plan, tool);
		if (cost.Failed()) continue;
		Debug(misc, 0, "THROUGH {}x{} to {}x{} level {} below {} corners {} mouths {}x{} {}x{} cost {}", x, y, TileX(b), TileY(b), tool.level, plan->below.size(), plan->corners.size(), TileX(plan->mouths[0].tile), TileY(plan->mouths[0].tile), TileX(plan->mouths[1].tile), TileY(plan->mouths[1].tile), static_cast<int64_t>(cost.GetCost()));
		if (++found >= 60) return true;
	}
	return true;
}
/* PX_THROUGH end */
'''
A = "void IConsoleStdLibRegister()\n{\n"; CALL = "	IConsole::CmdRegister(\"find-through\", ConFindThrough); // PX_THROUGH\n"
if undo: s = s.replace(CODE, "").replace(CALL, "")
else:
    assert s.count(A) == 1, "console_cmds.cpp has changed"
    i = s.index(A); j = s.rfind("\n\n", 0, i) + 1; s = s[:j] + CODE + s[j:].replace(A, A + CALL, 1)
open(p, "w", encoding="utf-8").write(s)
p = sys.argv[1] + "/src/through_hill_gui.cpp"; s = open(p, encoding="utf-8").read()
PAIRS = [("	DrawSelectionSprite(image, PAL_NONE, &land,", "	if (std::getenv(\"PX_SECOND\") != nullptr) { AddSortableSpriteToDraw(image, PALETTE_TO_TRANSPARENT, land, _own_mouth_bounds[dir], true); AddSortableSpriteToDraw(image + 1, PALETTE_TO_TRANSPARENT, land, _own_mouth_bounds[dir], true); return; } // PX_THROUGH\n")]
for a, b in PAIRS:
    if undo: s = s.replace(b, "")
    else: assert s.count(a) == 1, "through_hill_gui.cpp has changed: " + a; s = s.replace(a, b + a)
open(p, "w", encoding="utf-8").write(s); print("undone" if undo else "done")

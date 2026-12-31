#!/usr/bin/env python3
"""For tests only, never in a program that is handed out. Usage: <this> <source folder> [undo]. Goes on top of debug-network.py and debug-recount.py.

A tile that says that there is a bridge above it, while no bridge begins and ends there, throws everybody out of the game who looks at it: the search for the
end of the bridge runs out of the map. A dedicated server draws nothing and plays on. So the whole map is looked at after every order:
  of the random player, with PX_RECOUNT=1 (debug-recount.py): "RECOUNT ... a mark of a bridge without a bridge"
  of a recording that is played back, with PX_GHOSTS=1: "GHOST", with the order that left it so
"HALF" is logged when a part of a paste is refused in earnest after its test went well. Such a part can leave half of itself behind.

PX_REFUSE=<n>: while a copy is pasted or a paste is undone, every n-th tile cannot be cleared in earnest, as if a town refused or the limit was reached. It
happens to a random player hardly ever by itself.

PX_WATCH_TILE=<step>,<x>,<y> while a recording is played back: before the orders of that step TestWatchTile is called with the address of the tile's first
byte. In a debugger: break TestWatchTile, run, watch *(unsigned char *)$rdi, continue. It shows every function that touches the tile.
"""
import sys
undo = "undo" in sys.argv; root = sys.argv[1]
def sub(path, a, b):
    p = root + "/" + path; s = open(p, encoding="utf-8").read()
    if undo: a, b = b, a
    assert s.count(a) == 1, (path, s.count(a), a[:70]); open(p, "w", encoding="utf-8").write(s.replace(a, b))
sub("src/bridge_map.cpp", '''/**
 * Finds the northern end of a bridge starting at a middle tile
''', '''static bool TestIsGhostBridge(TileIndex t, Axis axis)
{
	if (!HasBit(_m[t].type, 2 + to_underlying(axis))) return false;
	for (int step : {-1, 1}) {
		int x = TileX(t), y = TileY(t);
		while (true) {
			(axis == Axis::X ? x : y) += step;
			if (x < 0 || y < 0 || x >= static_cast<int>(Map::SizeX()) || y >= static_cast<int>(Map::SizeY())) return true;
			const TileIndex other = TileXY(x, y);
			if (IsBridgeTile(other) && DiagDirToAxis(GetTunnelBridgeDirection(other)) == axis) {
				/* The slope at this end leads up towards the tile. */
				if (GetTunnelBridgeDirection(other) != (axis == Axis::X ? (step < 0 ? DiagDirection::SW : DiagDirection::NE) : (step < 0 ? DiagDirection::SE : DiagDirection::NW))) return true;
				break;
			}
			if (!HasBit(_m[other].type, 2 + to_underlying(axis))) return true;
		}
	}
	return false;
}

/** The tiles with a mark of a bridge without a bridge that were not there the last time. */
std::vector<TileIndex> TestFindGhosts()
{
	static std::set<TileIndex> known;
	std::set<TileIndex> now;
	std::vector<TileIndex> fresh;
	for (TileIndex t{}; t < Map::Size(); ++t) {
		if ((_m[t].type & 0xC) == 0 || (!TestIsGhostBridge(t, Axis::X) && !TestIsGhostBridge(t, Axis::Y))) continue;
		now.insert(t);
		if (!known.contains(t)) fresh.push_back(t);
	}
	known = std::move(now);
	return fresh;
}

/**
 * Finds the northern end of a bridge starting at a middle tile
''')
sub("src/misc.cpp", '''	static uint faults = 0;
	if (!on || faults > 40) return;
''', '''	static uint faults = 0;
	if (!on || faults > 40) return;
	extern std::vector<TileIndex> TestFindGhosts();
	for (TileIndex t : TestFindGhosts()) {
		faults++;
		Debug(misc, 0, "RECOUNT {} order {} company 0: a mark of a bridge without a bridge at {}x{} (kind {})", when, what, TileX(t), TileY(t), to_underlying(GetTileType(t)));
	}
''')
sub("src/game_recording.cpp", '''/** Execute a recorded command. @param line The line of the recording. */
''', '''[[gnu::noinline]] void TestWatchTile(uint8_t *type)
{
	Debug(misc, 0, "WATCH the tile's first byte is {}", *type);
}

static void TestGhosts(const RecordedGameLine *line, bool succeeded)
{
	static const bool on = std::getenv("PX_GHOSTS") != nullptr;
	if (!on) return;
	extern std::vector<TileIndex> TestFindGhosts();
	for (TileIndex t : TestFindGhosts()) {
		Debug(misc, 0, "GHOST {}x{} (kind {}, marks {}) at step {}, {}: {}", TileX(t), TileY(t), to_underlying(GetTileType(t)), (_m[t].type >> 2) & 3,
				line == nullptr ? 0 : line->step, RecordingDate(), line == nullptr ? "at the start" :
				fmt::format("{} of company {} at tile {}x{}{}", line->text, line->company.base() + 1, line->tile % Map::SizeX(), line->tile / Map::SizeX(), succeeded ? "" : " (refused)"));
	}
}

/** Execute a recorded command. @param line The line of the recording. */
''')
sub("src/game_recording.cpp", '''	bool succeeded = false;
	if (payload != nullptr && !buffer.error) {
		_current_company = line.company;
''', '''	bool succeeded = false;
	if (_playback_commands == 0) TestGhosts(nullptr, true);
	if (static const char *at = std::getenv("PX_WATCH_TILE"); at != nullptr) {
		uint step = 0, x = 0, y = 0;
		if (sscanf(at, "%u,%u,%u", &step, &x, &y) == 3 && line.step == step) TestWatchTile(&_m[TileXY(x, y)].type);
	}
	if (payload != nullptr && !buffer.error) {
		_current_company = line.company;
''')
sub("src/game_recording.cpp", '''	_playback_commands++;
	if (!succeeded''', '''	_playback_commands++;
	TestGhosts(&line, succeeded);
	if (!succeeded''')
sub("src/blueprint.cpp", '''	auto result = build(flags);
	const CommandCost &cost = BlueprintCmdCost(result);
	if (cost.Failed()) return failed(cost);

	state.money -=''', '''	extern bool _test_in_paste;
	_test_in_paste = true;
	auto result = build(flags);
	_test_in_paste = false;
	const CommandCost &cost = BlueprintCmdCost(result);
	if (cost.Failed()) {
		Debug(misc, 0, "HALF a part of a paste: its test went well, and then it was refused: {}", GetString(cost.GetErrorMessage()));
		return failed(cost);
	}

	state.money -=''')
sub("src/landscape.cpp", '#include "safeguards.h"\n', '#include "safeguards.h"\n\nbool _test_in_paste = false;\n')
sub("src/landscape.cpp", '''	if (flags.Test(DoCommandFlag::Town) && !MayTownModifyRoad(tile)) return CMD_ERROR;
''', '''	static const uint refuse = [] {
		uint n = 0;
		for (const char *e = std::getenv("PX_REFUSE"); e != nullptr && *e >= '0' && *e <= '9'; e++) n = n * 10 + (*e - '0');
		return n;
	}();
	if (refuse != 0 && _test_in_paste && c != nullptr && flags.Test(DoCommandFlag::Execute) && (tile.base() * 2654435761U + static_cast<uint>(_state_ticks.base()) * 40503U) % 65521 % refuse == 0) {
		return CommandCost(STR_ERROR_CLEARING_LIMIT_REACHED);
	}

	if (flags.Test(DoCommandFlag::Town) && !MayTownModifyRoad(tile)) return CMD_ERROR;
''')
print("undone" if undo else "done")

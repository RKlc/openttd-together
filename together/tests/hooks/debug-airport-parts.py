#!/usr/bin/env python3
"""For tests only, never in a program that is handed out. Usage: <this> <source folder> [undo]

PX_PARTS=<file>  once, right after a game has started or was loaded, builds airports tile by tile the way a player would.
The file has one command on a line; x and y are counted from the last "at":
  at X Y | new | airport TYPE ROTATION x y | tiles AIRTYPE x y x2 y2 | track XYULlr x y x2 y2 | runway land|start x y x2 y2
  water x y x2 y2 | apron|helipad|heliport|hangar DIR x y | build N DIR x y | infra N DIR x y | ground x y x2 y2 | gfx N x y x2 y2 | untrack ... | unrunway ...
A line that fails is logged as "PARTS line N failed", the end as "PARTS done".
"""
import sys
undo = "undo" in sys.argv; root = sys.argv[1]
def sub(path, a, b):
    p = root + "/" + path; s = open(p, encoding="utf-8").read()
    if undo: a, b = b, a
    assert s.count(a) == 1, (path, s.count(a), a[:70]); open(p, "w", encoding="utf-8").write(s.replace(a, b))
sub("src/station_cmd.cpp", '#include "station_cmd.h"\n', '#include "station_cmd.h"\n#include "airport_cmd.h"\n#include "core/backup_type.hpp"\n#include "strings_func.h"\n#include <fstream>\n#include <sstream>\n')
sub("src/station_cmd.cpp", '''void OnTick_Station()
{
''', '''static void BuildAirportParts()
{
	static bool done = std::getenv("PX_PARTS") == nullptr;
	if (done) return;
	done = true;
	Company *c = nullptr;
	for (Company *i : Company::Iterate()) { c = i; break; }
	if (c == nullptr) { Debug(misc, 0, "PARTS: no company"); return; }
	AutoRestoreBackup company(_current_company, c->index);
	std::ifstream file(std::getenv("PX_PARTS"));
	int ox = 0, oy = 0, number = 0;
	StationID st = StationID::Invalid();
	AirType at = AIRTYPE_ASPHALT;
	for (std::string line; std::getline(file, line);) {
		number++;
		std::istringstream in(line);
		std::string what; in >> what;
		if (what.empty() || what[0] == '#') continue;
		const auto tile = [&] { int x = 0, y = 0; in >> x >> y; return TileXY(ox + x, oy + y); };
		const auto num = [&] { int n = 0; in >> n; return n; };
		std::function<CommandCost(DoCommandFlags)> run;
		if (what == "at") { in >> ox >> oy; continue; }
		if (what == "new") { st = StationID::Invalid(); continue; }
		if (what == "airport") { const int type = num(), rot = num(); const TileIndex t = tile(); run = [=](DoCommandFlags f) { return CmdBuildAirport(f, t, type, 0, INVALID_AIRTYPE, static_cast<DiagDirection>(rot), StationID::Invalid(), true); };
			CommandCost r = run(DoCommandFlag::Execute); if (r.Failed()) { Debug(misc, 0, "PARTS line {} failed: {}", number, GetString(r.GetErrorMessage())); continue; }
			for (TileIndex i : TileArea(t, 11, 11)) if (IsValidTile(i) && IsAirportTile(i)) { st = GetStationIndex(i); at = GetAirType(i); break; }
			continue; }
		if (what == "water") { const TileIndex a = tile(), b = tile(); for (TileIndex i : TileArea(a, b)) { DoClearSquare(i); MakeWater(i, OWNER_WATER, WaterClass::Sea, 0); MarkTileDirtyByTile(i); } continue; }
		if (what == "tiles") { at = static_cast<AirType>(num()); const TileIndex a = tile(), b = tile(); CommandCost r = CmdAddRemoveAirportTiles(DoCommandFlag::Execute, a, b, true, at, st, true); if (r.Failed()) Debug(misc, 0, "PARTS line {} failed: {}", number, GetString(r.GetErrorMessage())); else st = GetStationIndex(b); continue; }
		if (what == "track" || what == "untrack") { std::string kinds; in >> kinds; const TileIndex a = tile(), b = tile(); for (char k : kinds) { const Track track = k == 'X' ? TRACK_X : k == 'Y' ? TRACK_Y : k == 'U' ? TRACK_UPPER : k == 'L' ? TRACK_LOWER : k == 'l' ? TRACK_LEFT : TRACK_RIGHT; CommandCost r = CmdAddRemoveTracksToAirport(DoCommandFlag::Execute, a, b, at, what == "track", track); if (r.Failed()) Debug(misc, 0, "PARTS line {} track {} failed: {}", number, k, GetString(r.GetErrorMessage())); } continue; }
		if (what == "runway" || what == "unrunway") { std::string kind; in >> kind; const TileIndex a = tile(), b = tile(); run = [=](DoCommandFlags f) { return CmdChangeAirportTiles(f, a, b, at, kind == "land" ? ATT_RUNWAY_START_ALLOW_LANDING : ATT_RUNWAY_START_NO_LANDING, ATTG_DEFAULT_GFX, DiagDirection::NE, what == "runway", false); }; }
		if (what == "apron" || what == "helipad" || what == "heliport" || what == "hangar") { const DiagDirection d = static_cast<DiagDirection>(num()); const TileIndex a = tile(); const AirportTileType type = what == "apron" ? ATT_APRON_NORMAL : what == "helipad" ? ATT_APRON_HELIPAD : what == "heliport" ? ATT_APRON_HELIPORT : ATT_HANGAR_STANDARD; run = [=](DoCommandFlags f) { return CmdChangeAirportTiles(f, a, a, at, type, ATTG_DEFAULT_GFX, d, true, false); }; }
		if (what == "build" || what == "infra") { const AirportTiles n = static_cast<AirportTiles>(num()); const DiagDirection d = static_cast<DiagDirection>(num()); const TileIndex a = tile(); run = [=](DoCommandFlags f) { return CmdChangeAirportTiles(f, a, a, at, what == "build" ? ATT_INFRASTRUCTURE_WITH_CATCH : ATT_INFRASTRUCTURE_NO_CATCH, n, d, true, false); }; }
		if (what == "ground") { const TileIndex a = tile(), b = tile(); run = [=](DoCommandFlags f) { return CmdAirportToggleGround(f, a, b, at, false); }; }
		if (what == "gfx") { const uint8_t n = num(); const TileIndex a = tile(), b = tile(); run = [=](DoCommandFlags f) { return CmdAirportChangeTrackGFX(f, a, b, at, n, false); }; }
		if (!run) { Debug(misc, 0, "PARTS line {} is not understood", number); continue; }
		CommandCost test = run({});
		if (test.Succeeded()) test = run(DoCommandFlag::Execute);
		if (test.Failed()) Debug(misc, 0, "PARTS line {} failed: {}", number, GetString(test.GetErrorMessage()));
	}
	Debug(misc, 0, "PARTS done");
}

void OnTick_Station()
{
	BuildAirportParts();
''')
print("undone" if undo else "done")

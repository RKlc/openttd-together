#!/usr/bin/env python3
"""For tests only, never in a program that is handed out. Usage: <this> <source folder> [undo]

What becomes of the tracks and roads of a world that meets other graphics sets than before? New commands of the console:
  sets                         the sets of this world, with their numbers
  sets-move <number> <place>   the running game gets the same sets in another order, so that kinds of track and road change their numbers
  sets-out <number>            and one set less
  sets-go-on                   a world that has lost a set is paused, and only a click on a warning lets it go on; this does so without the question
  track-types                  how many tiles there are of every kind of track and road, by its label: on the surface (a second kind of track on the same tile apart), below the ground, and of the mouths.
                               The same world before and after must give the same lines, apart from kinds that are gone: they are RAIL, ROAD or ELRL (trams) then. The lines NUMBERS say which number each kind has at the moment, with a t behind those of trams"""
import sys
undo = "undo" in sys.argv; root = sys.argv[1]
def sub(path, a, b):
    p = root + "/" + path; s = open(p, encoding="utf-8").read()
    if undo: a, b = b, a
    assert s.count(a) == 1, (path, s.count(a), a[:70]); open(p, "w", encoding="utf-8").write(s.replace(a, b))
sub("src/console_cmds.cpp", '''/** List the locations of all of the game's different sub directories. @copydoc IConsoleCmdProc */
''', '''#include "newgrf_config.h"
#include "rail_map.h"
#include "road_map.h"
#include "station_map.h"
#include "tunnelbridge_map.h"
#include "underground_rail.h"
#include "underground_road.h"
#include <map>
static int PxSetNumber(std::string_view s) { int n = 0; for (char c : s) n = n * 10 + c - '0'; return n; }

static void PxReloadSets()
{
	ReloadNewGRFData();
	Debug(misc, 0, "SETS changed");
}

static bool ConPxSets(std::span<std::string_view>)
{
	for (size_t i = 0; i < _grfconfig.size(); i++) Debug(misc, 0, "SETS {} {}{}", i, _grfconfig[i]->GetName(), _grfconfig[i]->status == GRFStatus::Activated ? "" : " (not active)");
	return true;
}

static bool ConPxSetsMove(std::span<std::string_view> argv)
{
	if (argv.size() < 3) return false;
	const size_t from = PxSetNumber(argv[1]), to = PxSetNumber(argv[2]);
	if (from >= _grfconfig.size() || to >= _grfconfig.size()) return false;
	auto set = std::move(_grfconfig[from]);
	_grfconfig.erase(_grfconfig.begin() + from);
	_grfconfig.insert(_grfconfig.begin() + to, std::move(set));
	PxReloadSets();
	return true;
}

static bool ConPxSetsOut(std::span<std::string_view> argv)
{
	if (argv.size() < 2 || static_cast<size_t>(PxSetNumber(argv[1])) >= _grfconfig.size()) return false;
	_grfconfig.erase(_grfconfig.begin() + PxSetNumber(argv[1]));
	PxReloadSets();
	return true;
}

static bool ConPxSetsGoOn(std::span<std::string_view>)
{
	_pause_mode = {};
	Debug(misc, 0, "SETS the game goes on");
	return true;
}

static bool ConPxTrackTypes(std::span<std::string_view>)
{
	std::map<std::pair<std::string, std::string>, uint> count;
	auto name = [](auto label) { std::string s; const uint32_t n = FlattenNewGRFLabel(label); for (int i = 0; i < 4; i++) s += static_cast<char>(GB(n, i * 8, 8) >= 32 ? GB(n, i * 8, 8) : '_'); return s; };
	auto rail = [&](const char *what, RailType rt) { if (rt != INVALID_RAILTYPE) count[{what, name(GetRailTypeInfo(rt)->label)}]++; };
	auto road = [&](const char *what, RoadType rt) { if (rt < ROADTYPE_END) count[{what, name(GetRoadTypeInfo(rt)->label)}]++; };
	for (TileIndex t(0); t < Map::Size(); t++) {
		const bool tunnel = IsTileType(t, TileType::TunnelBridge);
		if (IsTileType(t, TileType::Railway) || IsLevelCrossingTile(t) || (IsTileType(t, TileType::Station) && HasStationRail(t)) || (tunnel && GetTunnelBridgeTransportType(t) == TransportType::Rail)) {
			rail("surface-rail", GetRailType(t));
			rail("surface-rail-2nd", GetTileSecondaryRailTypeIfValid(t));
		}
		if (IsTileType(t, TileType::Road) || (IsTileType(t, TileType::Station) && IsAnyRoadStop(t)) || (tunnel && GetTunnelBridgeTransportType(t) == TransportType::Road)) {
			road("surface-road", GetRoadTypeRoad(t));
			road("surface-tram", GetRoadTypeTram(t));
		}
	}
	for (const auto &[key, track] : _buried_tracks) rail("below-rail", GetRailTypeByLabel(UnflattenNewGRFLabel<RailTypeLabel>(track.label)));
	for (const auto &[tile, label] : _unfinished_portals) rail("mouth-rail", GetRailTypeByLabel(UnflattenNewGRFLabel<RailTypeLabel>(label)));
	for (const auto &[key, r] : _buried_roads) road("below-road", static_cast<RoadType>(r.roadtype));
	for (const auto &[tile, roadtype] : _unfinished_road_portals) road("mouth-road", static_cast<RoadType>(roadtype));
	for (const auto &[what, n] : count) Debug(misc, 0, "TYPES {} {} {}", what.first, what.second, n);
	std::string numbers;
	for (RailType rt : EnumRange(RAILTYPE_END)) if (!GetRailTypeInfo(rt)->label.Empty()) numbers += fmt::format(" {}={}", name(GetRailTypeInfo(rt)->label), to_underlying(rt));
	Debug(misc, 0, "NUMBERS rail{}", numbers);
	numbers.clear();
	for (RoadType rt : EnumRange(ROADTYPE_END)) if (!GetRoadTypeInfo(rt)->label.Empty()) numbers += fmt::format(" {}={}{}", name(GetRoadTypeInfo(rt)->label), to_underlying(rt), RoadTypeIsTram(rt) ? "t" : "");
	Debug(misc, 0, "NUMBERS road{}", numbers);
	Debug(misc, 0, "TYPES end");
	return true;
}

/** List the locations of all of the game's different sub directories. @copydoc IConsoleCmdProc */
''')
sub("src/console_cmds.cpp", '''	IConsole::CmdRegister("scrollto",                ConScrollToTile);
''', '''	IConsole::CmdRegister("scrollto",                ConScrollToTile);
	IConsole::CmdRegister("sets",                    ConPxSets);
	IConsole::CmdRegister("sets-move",               ConPxSetsMove);
	IConsole::CmdRegister("sets-out",                ConPxSetsOut);
	IConsole::CmdRegister("sets-go-on",              ConPxSetsGoOn);
	IConsole::CmdRegister("track-types",             ConPxTrackTypes);
''')

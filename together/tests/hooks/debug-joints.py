#!/usr/bin/env python3
"""For tests only, never in a program that is handed out. Usage: <this> <source folder> [undo]

Builds depots or stops at every free place beside a road, the way the button of the player does, and says which of them are not joined to it. Everything is taken away again.
  joints <x> <y> <radius> <depot|tram|bay|through|train|below-depot|below-bay|below-through> [<steps>] [<company>]      a console command; "below" beside the roads below the ground, whatever level; in <steps> steps of the game, 1500 without it, each of them has to be joined. Then the next side has its turn: four rounds
Every line begins with JOINT. "silent" is a place that is not joined, and the player was told nothing."""
import sys
undo = "undo" in sys.argv; root = sys.argv[1]
def sub(path, a, b):
    p = root + "/" + path; s = open(p, encoding="utf-8").read()
    if undo: a, b = b, a
    assert s.count(a) == 1, (path, s.count(a), a[:70]); open(p, "w", encoding="utf-8").write(s.replace(a, b))
J = "src/building_joint.cpp"
sub(J, '''static void TellAboutJoint(const BuildingJoint &joint, StringID message, CommandCost &refusal)
{
''', '''static std::map<TileIndex, std::string> _test_told;
static void TellAboutJoint(const BuildingJoint &joint, StringID message, CommandCost &refusal)
{
	_test_told[joint.building] = GetString(message) + ": " + (refusal.GetErrorMessage() == INVALID_STRING_ID ? std::string("no reason") : GetString(refusal.GetErrorMessage()));
''')
sub(J, '#include "safeguards.h"\n', '''#include "bridge_map.h"
#include "core/backup_type.hpp"
#include "console_func.h"
#include "debug.h"
#include "landscape_cmd.h"
#include "roadstop_base.h"
#include "newgrf_roadstop.h"
#include "slope_func.h"
#include "rail_map.h"
#include "depot_design.h"
#include "station_cmd.h"
#include "station_map.h"
#include "tunnelbridge_map.h"
#include "timer/timer_game_tick.h"
#include "town.h"
#include <map>
#include <set>
#include "safeguards.h"
''')
s = open(root + "/" + J, encoding="utf-8").read()
tail = '''
/*PXJOINTS*/
struct TestSite { TileIndex tile, front; DiagDirection dir; int16_t level = INT16_MIN; std::string kind, more; RoadBits before; TrackBits tracks = TRACK_BIT_NONE; bool built = false, done = false; uint after = 0; };
static std::vector<TestSite> _test_sites;
static uint _test_step = 0, _test_steps = 1500, _test_round = 4, _test_x = 0, _test_y = 0, _test_radius = 0;
static std::string _test_what;
static std::map<std::string, uint> _test_sum;

static RoadTramType TestSort() { return _test_what == "tram" ? RoadTramType::Tram : RoadTramType::Road; }
static bool TestBelow() { return _test_what.starts_with("below"); }
static RoadType TestType() { return TestSort() == RoadTramType::Tram ? ROADTYPE_TRAM : ROADTYPE_ROAD; }

static std::string TestKind(TileIndex t, DiagDirection dir)
{
	const std::string side = [&]() -> std::string { const RoadBits b = GetAnyRoadBits(t, TestSort()); return b.All(DiagDirToRoadBits(ReverseDiagDir(dir))) ? "comes to the door" : ""; }();
	if (!side.empty()) return "a road that " + side;
	if (IsNormalRoadTile(t)) {
		const bool one_way = TestSort() == RoadTramType::Road && GetDisallowedRoadDirections(t).Any();
		const std::string slope = GetTileSlope(t) == SLOPE_FLAT ? "flat" : GetFoundationSlope(t).first == SLOPE_FLAT ? "levelled" : "a slope";
		return fmt::format("road, {}{}{}", slope, one_way ? ", one-way" : "", HasRoadWorks(t) ? ", road works" : "");
	}
	if (IsTileType(t, TileType::Road)) return IsLevelCrossingTile(t) ? "level crossing" : "another depot";
	if (IsTileType(t, TileType::Station)) return IsDriveThroughStopTile(t) ? "a stop that one drives through" : "a stop with a bay";
	if (IsTileType(t, TileType::TunnelBridge)) return IsBridge(t) ? (HasBridgeFlatRamp(GetTileSlope(t), DiagDirToAxis(GetTunnelBridgeDirection(t))) ? "a bridge on a flat ramp" : "a bridge on a slope") : "a tunnel";
	return "something else";
}

static bool TestBuild(TileIndex t, DiagDirection dir, int16_t level, bool really)
{
	const RoadType rt = TestType();
	if (_test_what == "train") {
		if (!really) return Command<Commands::BuildRailDepot>::Do(CommandFlagsToDCFlags(GetCommandFlags<Commands::BuildRailDepot>()), t, GetRailType(TileAddByDiagDir(t, dir)), dir, DepotDesign::Shed, BuildRailDepotFlags::None).Succeeded();
		return Command<Commands::BuildRailDepot>::Post(STR_ERROR_CAN_T_BUILD_TRAIN_DEPOT, CommandCallback::RailDepot, t, GetRailType(TileAddByDiagDir(t, dir)), dir, DepotDesign::Shed, BuildRailDepotFlags::None);
	}
	if (_test_what == "below-depot") {
		if (!really) return Command<Commands::BuildBuriedRoadDepot>::Do(CommandFlagsToDCFlags(GetCommandFlags<Commands::BuildBuriedRoadDepot>()), t, level, rt, dir).Succeeded();
		return Command<Commands::BuildBuriedRoadDepot>::Post(STR_ERROR_CAN_T_BUILD_ROAD_DEPOT, CommandCallback::BuriedRoadDepot, t, level, rt, dir);
	}
	if (TestBelow()) {
		const uint8_t kind = _test_what == "below-bay" ? 2 : 1;
		if (!really) return Command<Commands::BuriedRoadStation>::Do(CommandFlagsToDCFlags(GetCommandFlags<Commands::BuriedRoadStation>()), t, t, level, kind, uint8_t(rt), uint8_t(RoadStopType::Truck), uint8_t(dir), false, ROADSTOP_CLASS_DFLT, 0, NEW_STATION).Succeeded();
		return Command<Commands::BuriedRoadStation>::Post(STR_ERROR_CAN_T_BUILD_TRUCK_STATION, CommandCallback::BuriedRoadStop, t, t, level, kind, uint8_t(rt), uint8_t(RoadStopType::Truck), uint8_t(dir), false, ROADSTOP_CLASS_DFLT, 0, NEW_STATION);
	}
	if (_test_what == "depot" || _test_what == "tram") {
		if (!really) return Command<Commands::BuildRoadDepot>::Do(CommandFlagsToDCFlags(GetCommandFlags<Commands::BuildRoadDepot>()), t, rt, dir).Succeeded();
		return Command<Commands::BuildRoadDepot>::Post(STR_ERROR_CAN_T_BUILD_ROAD_DEPOT, CommandCallback::RoadDepot, t, rt, dir);
	}
	const bool through = _test_what == "through";
	if (!really) return Command<Commands::BuildRoadStop>::Do(CommandFlagsToDCFlags(GetCommandFlags<Commands::BuildRoadStop>()), t, 1, 1, RoadStopType::Bus, through, dir, rt, ROADSTOP_CLASS_DFLT, 0, NEW_STATION, true).Succeeded();
	return Command<Commands::BuildRoadStop>::Post(STR_ERROR_CAN_T_BUILD_BUS_STATION, CommandCallback::RoadStop, t, 1, 1, RoadStopType::Bus, through, dir, rt, ROADSTOP_CLASS_DFLT, 0, NEW_STATION, true);
}

static bool TestIsJoined(const TestSite &s)
{
	if (TestBelow()) return CanConnectToBuriedRoad(s.tile, s.dir, s.level, uint8_t(TestType()));
	if (_test_what == "train") return (GetTrackBits(s.front) & DiagdirReachesTracks(s.dir)) != TRACK_BIT_NONE;
	return GetAnyRoadBits(s.front, TestSort()).All(DiagDirToRoadBits(ReverseDiagDir(s.dir)));
}

static void TestBegin()
{
	const DiagDirection dir = static_cast<DiagDirection>(3 - _test_round);
	std::set<TileIndex> used;
	_test_sites.clear(); _test_told.clear(); ClearBuildingJoints();
	uint built = 0;
	const auto count = [&] { Debug(misc, 0, "JOINT round {}: {} of {} joined at once", 4 - _test_round, std::ranges::count_if(_test_sites, [](const TestSite &s) { return s.done; }), built); _test_step = 0; };
	if (TestBelow()) {
		const auto roads = _buried_roads; // It grows meanwhile.
		for (const auto &[key, road] : roads) {
			const TileIndex f = road.tile, t = TileAddByDiagDir(f, ReverseDiagDir(dir));
			if (road.bits == 0 || used.contains(t) || used.contains(f) || _buried_roads.contains({road.level, t}) || !TestBuild(t, dir, road.level, false)) continue;
			TestSite s{t, f, dir, road.level, road.IsDepot() ? "another depot" : road.stop_kind != 0 ? "a stop" : road.uphill != DiagDirection::Invalid ? "a ramp" : road.portal_mouth ? "a mouth" : "road", "", static_cast<RoadBits>(road.bits)};
			if (road.owner != _local_company.base()) s.kind += " of somebody else";
			s.more = fmt::format("level {}, bits {:#x}", road.level, road.bits);
			if (!TestBuild(t, dir, road.level, true)) { Debug(misc, 0, "JOINT not built at {}x{} although it could be", TileX(t), TileY(t)); continue; }
			used.insert(t); used.insert(f); built++;
			for (DiagDirection d : EnumRange(DiagDirection::End)) used.insert(TileAddByDiagDir(t, d));
			s.done = TestIsJoined(s);
			_test_sites.push_back(s);
		}
		count();
		return;
	}
	if (_test_what == "train") {
		for (uint y = std::max<int>(1, _test_y - _test_radius); y < std::min(Map::SizeY() - 2, _test_y + _test_radius); y++) for (uint x = std::max<int>(1, _test_x - _test_radius); x < std::min(Map::SizeX() - 2, _test_x + _test_radius); x++) {
			const TileIndex t = TileXY(x, y), f = TileAddByDiagDir(t, dir);
			if (used.contains(t) || used.contains(f) || !IsPlainRailTile(f) || IsTileType(t, TileType::Railway) || !IsTileOwner(f, _local_company) || !TestBuild(t, dir, 0, false)) continue;
			TestSite s{t, f, dir, INT16_MIN, fmt::format("track, {}{}", GetTileSlope(f) == SLOPE_FLAT ? "flat" : "a slope", HasSignals(f) ? ", with signals" : ""), fmt::format("tracks {:#x}", to_underlying(GetTrackBits(f))), {}, GetTrackBits(f)};
			if ((s.tracks & DiagdirReachesTracks(dir)) != TRACK_BIT_NONE) s.kind += ", leads to the gate";
			if (!TestBuild(t, dir, 0, true)) { Debug(misc, 0, "JOINT not built at {}x{} although it could be", x, y); continue; }
			used.insert(t); used.insert(f); built++;
			for (DiagDirection d : EnumRange(DiagDirection::End)) used.insert(TileAddByDiagDir(t, d));
			s.done = TestIsJoined(s);
			_test_sites.push_back(s);
		}
		count();
		return;
	}
	for (uint y = std::max<int>(1, _test_y - _test_radius); y < std::min(Map::SizeY() - 2, _test_y + _test_radius); y++) {
		for (uint x = std::max<int>(1, _test_x - _test_radius); x < std::min(Map::SizeX() - 2, _test_x + _test_radius); x++) {
			const TileIndex t = TileXY(x, y), f = TileAddByDiagDir(t, dir);
			if (used.contains(t) || used.contains(f) || GetAnyRoadBits(f, TestSort()).None()) continue;
			if (GetAnyRoadBits(t, RoadTramType::Road).Any() || GetAnyRoadBits(t, RoadTramType::Tram).Any() || !TestBuild(t, dir, 0, false)) continue;
			TestSite s{t, f, dir, INT16_MIN, TestKind(f, dir), "", GetAnyRoadBits(f, TestSort())};
			s.more = fmt::format("bits {:#x}, slope {:#x}, owner {}", s.before.base(), to_underlying(GetTileSlope(f)), IsTileType(f, TileType::Road) ? GetRoadOwner(f, TestSort()).base() : 255);
			s.built = TestBuild(t, dir, 0, true);
			if (!s.built) { Debug(misc, 0, "JOINT not built at {}x{} although it could be", x, y); continue; }
			used.insert(t); used.insert(f); built++;
			for (DiagDirection d : EnumRange(DiagDirection::End)) used.insert(TileAddByDiagDir(t, d));
			if (TestIsJoined(s)) { s.done = true; }
			_test_sites.push_back(s);
		}
	}
	count();
}

static void TestEnd()
{
	for (TestSite &s : _test_sites) {
		std::string result = s.done ? (s.after == 0 ? "joined at once" : "joined later") : _test_told.contains(s.tile) ? "told" : "SILENT";
		if (!s.done || s.after != 0) Debug(misc, 0, "JOINT {}x{} to {}x{}: {}, {}: {}{}{}", TileX(s.tile), TileY(s.tile), TileX(s.front), TileY(s.front), s.kind, s.more, result, s.after == 0 ? "" : fmt::format(" after {} steps", s.after), _test_told.contains(s.tile) ? ": " + _test_told[s.tile] : "");
		_test_sum[s.kind + " | " + result]++;
		if (TestBelow()) {
			if (_test_what == "below-depot") Command<Commands::RemoveBuriedRoadDepot>::Do(DoCommandFlag::Execute, s.tile, s.level, false);
			else Command<Commands::BuriedRoadStation>::Do(DoCommandFlag::Execute, s.tile, s.tile, s.level, _test_what == "below-bay" ? 2 : 1, uint8_t(TestType()), uint8_t(RoadStopType::Truck), uint8_t(s.dir), true, ROADSTOP_CLASS_DFLT, 0, StationID::Invalid());
			_buried_roads.erase({s.level, s.tile});
			if (const auto it = _buried_roads.find({s.level, s.front}); it != _buried_roads.end()) it->second.bits = s.before.base();
			continue;
		}
		Command<Commands::LandscapeClear>::Do(DoCommandFlag::Execute, s.tile);
		if (_test_what == "train") {
			for (Track track : SetTrackBitIterator(GetTrackBits(s.front) & ~s.tracks)) Command<Commands::RemoveRail>::Do(DoCommandFlag::Execute, s.front, track);
			continue;
		}
		if (GetAnyRoadBits(s.front, TestSort()) != s.before && IsNormalRoadTile(s.front)) { const RoadBits piece = DiagDirToRoadBits(ReverseDiagDir(s.dir)); const bool upper = piece.Any(ROAD_N); Command<Commands::RemoveRoadLong>::Do(DoCommandFlag::Execute, s.front, s.front, TestType(), DiagDirToAxis(s.dir), !upper, upper); }
	}
	_test_sites.clear();
}

static const IntervalTimer<TimerGameTick> _test_joints({TimerGameTick::Priority::None, 1}, [](auto) {
	if (_test_round > 3) return;
	AutoRestoreBackup<CompanyID> cur_company(_current_company, _local_company);
	_test_step++;
	if (_test_step % 8 == 0) RetryBuildingJoints();
	for (TestSite &s : _test_sites) if (!s.done && TestIsJoined(s)) { s.done = true; s.after = _test_step; }
	if (_test_step < _test_steps) return;
	TestEnd();
	if (_test_round == 0) {
		_test_round = 4;
		for (const auto &[what, n] : _test_sum) Debug(misc, 0, "JOINT SUM {} | {} | {}", _test_what, what, n);
		_test_sum.clear();
		return;
	}
	_test_round--; TestBegin();
});

bool ConTestJoints(std::span<std::string_view> argv)
{
	const auto number = [](std::string_view t) { uint n = 0; for (char c : t) if (c >= '0' && c <= '9') n = n * 10 + c - '0'; return n; };
	if (argv.size() < 5) return false;
	_test_x = number(argv[1]); _test_y = number(argv[2]); _test_radius = number(argv[3]); _test_what = argv[4]; _test_steps = argv.size() > 5 ? number(argv[5]) : 1500;
	AutoRestoreBackup<CompanyID> cur_company(_current_company, _local_company);
	if (argv.size() > 6) { SetLocalCompany(CompanyID(number(argv[6]) - 1)); _current_company = _local_company; }
	_settings_client.gui.persistent_buildingtools = true;
	_test_round = 3; TestBegin();
	return true;
}
'''
if undo: assert s.endswith(tail); s = s[:-len(tail)]
else: s += tail
open(root + "/" + J, "w", encoding="utf-8").write(s)
sub("src/console_cmds.cpp", '''	IConsole::CmdRegister("zoomto",                  ConZoomToLevel);
''', '''	{ extern bool ConTestJoints(std::span<std::string_view> argv); IConsole::CmdRegister("joints", ConTestJoints); }
	IConsole::CmdRegister("zoomto",                  ConZoomToLevel);
''')

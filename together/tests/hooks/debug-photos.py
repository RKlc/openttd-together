#!/usr/bin/env python3
"""For tests only, never in a program that is handed out. After debug-windows.py and debug-scene.py. Usage: <this> <source folder> [undo]

Photographs out of a list, as many as one likes in one game. The variable PHOTOS names a file with lines for the console. They are carried out one after the other, as soon as the world is there; before a line that begins with
"screenshot" all windows are closed, and it waits until every large picture has been read. "wait" lets a moment pass.
"until <trams> <others> <x1> <y1> <x2> <y2>" lets the world go on until so many trams in each direction and so many other road vehicles are between these tiles, and stops it there; "unpause" comes before it. At the end the log says PHOTOS over. Console commands:
  tool <none|build|sign|order|vehicle>      puts a tool onto the mouse, as if a window had done so: one that builds, a sign, one that looks for the next stop of a train, one that looks for a vehicle
  crops <0..8|own>                          lets all fields look as if that much time had passed since they were ploughed
  hills                                     says in the log where tracks and roads climb over open hills, and where many crops, much hay, many mouths of tunnels, airports, headquarters, docks and rivers are
"""
import sys
undo = "undo" in sys.argv; root = sys.argv[1]
def sub(path, a, b):
    p = root + "/" + path; s = open(p, encoding="utf-8").read()
    if undo: a, b = b, a
    assert s.count(a) == 1, (path, s.count(a), a[:70]); open(p, "w", encoding="utf-8").write(s.replace(a, b))

sub("src/large_picture.cpp", '''void LargePicture::Start(bool whole)
{
''', '''std::atomic<int> _photos_reading = 0; /*PX_PARTS*/
void LargePicture::Start(bool whole)
{
	_photos_reading++;
''')
sub("src/large_picture.cpp", '''			state.store(result, std::memory_order_release);
		}
''', '''			state.store(result, std::memory_order_release);
		}
		_photos_reading--; /*PX_PARTS*/
''')
sub("src/console_cmds.cpp", '''static bool ConStorm(std::span<std::string_view> argv)
{
''', '''/* PX_PARTS debug-photos */
#include <deque>
#include <fstream>
#include <sstream>
#include "roadveh.h"
#include "road_cmd.h"
#include "road_map.h"
#include "engine_base.h"
#include "engine_func.h"
#include "object_map.h"
#include "own_mouth.h"
#include "station_map.h"
#include "water_map.h"
#include "tilehighlight_func.h"
#include "timer/timer_window.h"
#include "table/sprites.h"
extern std::atomic<int> _photos_reading;
static bool ConTool(std::span<std::string_view> argv)
{
	const std::string_view what = argv.size() > 1 ? argv[1] : "none";
	if (what == "build") SetObjectToPlace(SPR_CURSOR_QUERY, PAL_NONE, HT_RECT, WindowClass::BuildToolbar, 0);
	else if (what == "sign") SetObjectToPlace(SPR_CURSOR_SIGN, PAL_NONE, HT_RECT, WindowClass::MainToolbar, 0);
	else if (what == "order") SetObjectToPlace(SPR_CURSOR_QUERY, PAL_NONE, HT_RECT | HT_VEHICLE, WindowClass::VehicleOrders, 0);
	else if (what == "vehicle") SetObjectToPlace(SPR_CURSOR_CLONE_TRAIN, PAL_NONE, HT_VEHICLE, WindowClass::VehicleDepot, 0);
	else ResetObjectToPlace();
	return true;
}
static bool ConCrops(std::span<std::string_view> argv)
{
	static std::map<TileIndex, uint> own;
	const auto type = argv.size() > 1 ? ParseInteger(argv[1]) : std::nullopt;
	for (TileIndex t{}; t < Map::Size(); ++t) {
		if (!IsTileType(t, TileType::Clear) || !IsClearGround(t, ClearGround::Fields)) continue;
		own.try_emplace(t, GetFieldType(t));
		SetFieldType(t, type.has_value() ? *type : own[t]);
	}
	MarkWholeScreenDirty();
	return true;
}
static bool ConHills(std::span<std::string_view>)
{
	struct Place { int score; uint x, y; };
	std::array<std::vector<Place>, 10> places;
	static constexpr std::array<std::string_view, 10> NAMES{"rails on hills", "roads on hills", "fields", "hay", "mouths", "airports", "headquarters", "docks", "rivers", "track by the road"};
	for (uint x = 4; x + 14 < Map::SizeX(); x += 6) for (uint y = 4; y + 14 < Map::SizeY(); y += 6) {
		std::array<int, 10> count{};
		int track = 0, road = 0;
		for (uint a = 0; a < 12; a++) for (uint b = 0; b < 12; b++) {
			const TileIndex t = TileXY(x + a, y + b);
			const bool slope = GetTileSlope(t) != SLOPE_FLAT;
			if (IsTileType(t, TileType::Railway) && slope) count[0]++;
			if (IsTileType(t, TileType::Road) && slope) count[1]++;
			if (IsTileType(t, TileType::Clear) && IsClearGround(t, ClearGround::Fields)) count[2]++;
			if (IsTileType(t, TileType::Clear) && IsClearGround(t, ClearGround::Rocks)) count[3]++;
			if (GetMouthOnLand(t) != DiagDirection::Invalid) count[4]++;
			if (IsTileType(t, TileType::Station) && IsAirport(t)) count[5]++;
			if (IsObjectTypeTile(t, OBJECT_HQ)) count[6]++;
			if (IsTileType(t, TileType::Station) && IsDock(t)) count[7]++;
			if (IsTileType(t, TileType::Water) && IsRiver(t)) count[8]++;
			track += IsTileType(t, TileType::Railway);
			road += IsTileType(t, TileType::Road);
		}
		count[9] = std::min(track, road);
		for (size_t i = 0; i < count.size(); i++) if (count[i] > 0) places[i].push_back({count[i], x + 6, y + 6});
	}
	for (const Company *c : Company::Iterate()) if (c->location_of_HQ != INVALID_TILE) Debug(misc, 0, "HILLS headquarters of {} at {} {}, picture {}", c->index, TileX(c->location_of_HQ), TileY(c->location_of_HQ), GetAnimationFrame(c->location_of_HQ));
	for (size_t i = 0; i < places.size(); i++) {
		std::ranges::sort(places[i], [](const Place &a, const Place &b) { return a.score > b.score; });
		for (size_t k = 0; k < std::min<size_t>(places[i].size(), 8); k++) Debug(misc, 0, "HILLS {}: {} at {} {}", NAMES[i], places[i][k].score, places[i][k].x, places[i][k].y);
	}
	return true;
}
/* traffic <x> <y> <NE|SE|SW|NW> "<part of a name>" <number> ...: a depot for road vehicles beside a street, out of which so many of each kind drive into the town without orders.
 * traffic find <x1> <y1> <x2> <y2>: where such a depot may stand there, and what may be bought. */
static bool ConTraffic(std::span<std::string_view> argv)
{
	AutoRestoreBackup<CompanyID> as(_current_company, _local_company);
	auto name = [](const Engine *e) { return StrMakeValid(GetString(STR_ENGINE_NAME, e->index)); };
	auto may = [](const Engine *e) { return IsEngineBuildable(e->index, VehicleType::Road, _local_company) && GetRoadTramType(e->VehInfo<RoadVehicleInfo>().roadtype) == RoadTramType::Road; };
	static constexpr std::array<std::string_view, 4> WAYS{"NE", "SE", "SW", "NW"};
	if (argv.size() == 6 && argv[1] == "find") {
		for (int x = SceneNumber(argv[2]); x <= SceneNumber(argv[4]); x++) for (int y = SceneNumber(argv[3]); y <= SceneNumber(argv[5]); y++) for (uint d = 0; d < WAYS.size(); d++) {
			const TileIndex t = TileXY(x, y), street = t + TileOffsByDiagDir(static_cast<DiagDirection>(d));
			if (!IsTileType(t, TileType::Clear) && !IsTileType(t, TileType::Trees)) continue;
			if (IsNormalRoadTile(street) && Command<Commands::BuildRoadDepot>::Do(DoCommandFlag::Auto, t, GetRoadTypeRoad(street), static_cast<DiagDirection>(d)).Succeeded()) Debug(misc, 0, "PHOTOS depot: {} {} {}", x, y, WAYS[d]);
		}
		for (const Engine *e : Engine::IterateType(VehicleType::Road)) if (may(e)) Debug(misc, 0, "PHOTOS to buy: {}", name(e));
		return true;
	}
	if (argv.size() < 6) return false;
	const TileIndex depot = SceneTile(argv[1], argv[2]);
	const DiagDirection way = static_cast<DiagDirection>(std::ranges::find(WAYS, argv[3]) - WAYS.begin());
	const TileIndex street = depot + TileOffsByDiagDir(way);
	if (Command<Commands::BuildRoadDepot>::Do(_scene_go, depot, GetRoadTypeRoad(street), way).Failed()) Debug(misc, 0, "PHOTOS no depot there");
	for (size_t i = 4; i + 1 < argv.size(); i += 2) for (int k = SceneNumber(argv[i + 1]); k > 0; k--) {
		std::set<VehicleID> had;
		for (const RoadVehicle *v : RoadVehicle::Iterate()) had.insert(v->index);
		for (const Engine *e : Engine::IterateType(VehicleType::Road)) {
			if (!may(e) || name(e).find(argv[i]) == std::string::npos || Command<Commands::BuildVehicle>::Do(_scene_go, depot, e->index, false, INVALID_CARGO, ClientID{}).Failed()) continue;
			for (RoadVehicle *v : RoadVehicle::Iterate()) if (v->IsFrontEngine() && v->tile == depot && !had.contains(v->index)) Command<Commands::StartStopVehicle>::Do(_scene_go, v->index, false);
			break;
		}
	}
	return true;
}
/* until <trams in each direction> <other road vehicles> <x1> <y1> <x2> <y2>: the world goes on until so many are between these tiles, and then it stands still. */
static bool PhotosMoment(const std::string &line)
{
	static int tries = 0;
	std::array<int, 6> want{};
	std::istringstream in(line.substr(6));
	for (int &w : want) in >> w;
	std::array<int, to_underlying(DiagDirection::End)> trams{};
	int others = 0;
	for (const RoadVehicle *v : RoadVehicle::Iterate()) {
		if (!v->IsFrontEngine()) continue;
		const int x = TileX(v->tile), y = TileY(v->tile);
		if (x < want[2] || y < want[3] || x > want[4] || y > want[5]) continue;
		if (GetRoadTramType(v->roadtype) == RoadTramType::Tram) trams[to_underlying(DirToDiagDir(v->direction))]++; else others++;
	}
	const bool there = (std::min(trams[0], trams[2]) >= want[0] || std::min(trams[1], trams[3]) >= want[0]) && others >= want[1];
	if (tries % 200 == 100) {
		int all = 0, out = 0;
		for (const RoadVehicle *v : RoadVehicle::Iterate()) if (v->IsFrontEngine() && GetRoadTramType(v->roadtype) == RoadTramType::Road) { all++; out += !v->vehstatus.Test(VehState::Hidden); }
		for (const RoadVehicle *v : RoadVehicle::Iterate()) if (v->IsFrontEngine() && v->owner == _local_company) Debug(misc, 0, "PHOTOS   {} at {} {}{}", v->unitnumber, TileX(v->tile), TileY(v->tile), v->vehstatus.Test(VehState::Hidden) ? ", hidden" : "");
		Debug(misc, 0, "PHOTOS waits: trams {} {} {} {}, others {}; in the whole world {} road vehicles, {} of them on the road; step {}", trams[0], trams[1], trams[2], trams[3], others, all, out, _tick_counter);
	}
	ChangeGameSpeed(!there && tries < 3000);
	if (!there && tries++ < 3000) return false;
	Debug(misc, 0, "PHOTOS moment: trams {} {} {} {}, others {}, after {}", trams[0], trams[1], trams[2], trams[3], others, tries);
	tries = 0;
	if (!_pause_mode.Any()) IConsoleCmdExec("pause");
	return true;
}
static std::deque<std::string> _photos;
static int _photos_state = 0;
static const IntervalTimer<TimerWindow> _photos_timer(TimeType::Milliseconds{90}, [](auto) {
	if (_photos_state == 2 || _game_mode != GameMode::Normal) return;
	if (_photos_state == 0) {
		_photos_state = 2;
		const char *name = std::getenv("PHOTOS");
		if (name == nullptr) return;
		std::ifstream f(name);
		for (std::string line; std::getline(f, line);) _photos.push_back(line);
		_photos_state = 1;
		return;
	}
	if (_photos.empty()) { Debug(misc, 0, "PHOTOS over"); _photos_state = 2; return; }
	static int settled = 0;
	const std::string line = _photos.front();
	if (line.starts_with("screenshot")) {
		if (_photos_reading > 0) { settled = 0; return; }
		if (settled++ < 2) { CloseNonVitalWindows(); MarkWholeScreenDirty(); return; }
		settled = 0;
	}
	if (line.starts_with("until ") && !PhotosMoment(line)) return;
	_photos.pop_front();
	if (!line.empty() && line != "wait" && !line.starts_with("until ")) IConsoleCmdExec(line);
});
/* PX_PARTS debug-photos end */
static bool ConStorm(std::span<std::string_view> argv)
{
''')
sub("src/console_cmds.cpp", '''void IConsoleStdLibRegister()
{
''', '''void IConsoleStdLibRegister()
{
	IConsole::CmdRegister("tool", ConTool); /*PX_PARTS*/
	IConsole::CmdRegister("traffic", ConTraffic); /*PX_PARTS*/
	IConsole::CmdRegister("hills", ConHills); /*PX_PARTS*/
	IConsole::CmdRegister("crops", ConCrops); /*PX_PARTS*/
''')

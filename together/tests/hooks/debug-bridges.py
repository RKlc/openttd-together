#!/usr/bin/env python3
"""For tests only, never in a program that is handed out. Usage: <this> <source folder> [undo]

bridges-show <road|tram|rail|elrail|mono|maglev, or the four letters of a kind of track> [length] [valley]    empties the map and builds every type of bridge there is, in both directions, one below the other. "valley": over a valley two levels deep, so that the pillars are seen.
bridges-traffic <engine>|<engine>|...                                 depots at both ends of the two suspension bridges, and out of each come engines whose names hold these words
bridges-film <x> <y> <first tick> <step> <count>                      pictures in full size, film-<tick>.png, with the tile x, y in the middle

The log says for every piece of every bridge which graphics set its far side, its near side and its pillars come from, and in one line how many do not belong together. It has to say 0.
"""
import sys
undo = "undo" in sys.argv; root = sys.argv[1]
def sub(path, a, b):
    p = root + "/" + path; s = open(p, encoding="utf-8").read()
    if undo: a, b = b, a
    assert s.count(a) == 1, (path, s.count(a), a[:70]); open(p, "w", encoding="utf-8").write(s.replace(a, b))
sub("src/console_cmds.cpp", '''static bool ConZoomToLevel(std::span<std::string_view> argv)
{
''', '''static bool ConBridgesShow(std::span<std::string_view> argv)
{
	extern void TestShowBridges(std::string_view kind, uint length, bool valley);
	if (argv.size() < 2) return false;
	TestShowBridges(argv[1], argv.size() > 2 ? ParseInteger<uint>(argv[2]).value_or(11) : 11, argv.size() > 3);
	return true;
}

static bool ConBridgesTraffic(std::span<std::string_view> argv)
{
	extern void TestBridgeTraffic(std::string_view names);
	if (argv.size() < 2) return false;
	TestBridgeTraffic(argv[1]);
	return true;
}

static bool ConBridgesFilm(std::span<std::string_view> argv)
{
	extern void TestBridgeFilm(uint x, uint y, uint tick, uint step, uint count);
	if (argv.size() < 6) return false;
	auto n = [&](size_t i) { return ParseInteger<uint>(argv[i]).value_or(0); };
	TestBridgeFilm(n(1), n(2), n(3), n(4), n(5));
	return true;
}

static bool ConZoomToLevel(std::span<std::string_view> argv)
{
''')
sub("src/console_cmds.cpp", '''	IConsole::CmdRegister("zoomto",                  ConZoomToLevel);
''', '''	IConsole::CmdRegister("zoomto",                  ConZoomToLevel);
	IConsole::CmdRegister("bridges-show",            ConBridgesShow);
	IConsole::CmdRegister("bridges-traffic",         ConBridgesTraffic);
	IConsole::CmdRegister("bridges-film",            ConBridgesFilm);
''')
sub("src/tunnelbridge_cmd.cpp", '''/** @copydoc GetSlopePixelZProc */
static int GetSlopePixelZ_TunnelBridge(''', '''#include "clear_map.h"
#include "industry.h"
#include "animated_tile.h"
#include "core/backup_type.hpp"
#include "landscape_cmd.h"
#include "spritecache.h"
#include "spriteloader/sprite_file_type.hpp"
#include "rail_cmd.h"
#include "road_cmd.h"
/** Every type of bridge, for a photograph. */
void TestShowBridges(std::string_view kind, uint length, bool valley)
{
	const DoCommandFlags go{DoCommandFlag::Execute};
	AutoRestoreBackup cur_company(_current_company, CompanyID(0));
	Company *c = Company::GetIfValid(CompanyID(0));
	if (c == nullptr) return;
	c->money = 1000000000;
	_settings_game.construction.map_height_limit = 15;
	const bool road = kind == "road" || kind == "tram";
	uint8_t type = 0xFF;
	if (road) {
		for (RoadType rt : EnumRange(ROADTYPE_END)) if (type == 0xFF && HasRoadTypeAvail(CompanyID(0), rt) && (GetRoadTramType(rt) == RoadTramType::Tram) == (kind == "tram")) type = to_underlying(rt);
	} else {
		static const std::pair<std::string_view, RailTypeLabel> labels[] = {{"rail", RailTypeLabel{"RAIL"}}, {"elrail", RailTypeLabel{"ELRL"}}, {"mono", RailTypeLabel{"MONO"}}, {"maglev", RailTypeLabel{"MGLV"}}};
		for (const auto &[name, label] : labels) if (name == kind) type = to_underlying(GetRailTypeByLabel(label));
		if (type == to_underlying(INVALID_RAILTYPE) && kind.size() == 4) type = to_underlying(GetRailTypeByLabel(RailTypeLabel{std::span<const uint8_t, 4>(reinterpret_cast<const uint8_t *>(kind.data()), 4)}, false));
	}
	Debug(misc, 0, "BRIDGES {} is type {}", kind, type);
	for (Vehicle *v : Vehicle::Iterate()) if (v->IsPrimaryVehicle()) v->vehstatus.Set(VehState::Stopped);
	for (Industry *i : Industry::Iterate()) delete i;
	const uint size_x = Map::SizeX(), size_y = Map::SizeY();
	for (uint y = 0; y < size_y; y++) for (uint x = 0; x < size_x; x++) {
		const TileIndex t = TileXY(x, y);
		if (IsTileType(t, TileType::Void)) continue;
		if (IsBridgeTile(t) || IsTileType(t, TileType::TunnelBridge)) Command<Commands::LandscapeClear>::Do(go, t);
	}
	for (uint y = 0; y < size_y; y++) for (uint x = 0; x < size_x; x++) {
		const TileIndex t = TileXY(x, y);
		if (IsTileType(t, TileType::Void)) continue;
		MakeClear(t, ClearGround::Grass, 3);
		/* A valley: the middle lies two levels below the ends. */
		const uint lx = x >= 5 && x <= 5 + length ? x - 5 : UINT_MAX, ly = y >= 6 && y <= 6 + length ? y - 6 : UINT_MAX;
		const uint along = x <= 5 + length ? lx : ly;
		const uint depth = !valley || along == UINT_MAX ? 0 : std::min({along == 0 ? 0u : along - 1, length - along <= 1 ? 0u : length - along - 1, 2u});
		SetTileHeight(t, 3 - depth);
	}
	auto build = [&](BridgeType bridge, Axis axis, uint x, uint y, uint length) {
		const TileIndex a = TileXY(x, y), b = axis == Axis::X ? TileXY(x + length - 1, y) : TileXY(x, y + length - 1);
		CommandCost r = Command<Commands::BuildBridge>::Do(go, b, a, road ? TransportType::Road : TransportType::Rail, bridge, type, BuildBridgeFlags::None);
		if (r.Failed()) { Debug(misc, 0, "BRIDGES type {} axis {} at {},{}: {}", bridge, to_underlying(axis), x, y, r.GetErrorMessage() == INVALID_STRING_ID ? std::string("?") : GetString(r.GetErrorMessage())); return; }
		for (int side : {-1, 1}) for (uint i = 1; i <= 2; i++) {
			const TileIndex t = axis == Axis::X ? TileXY(side < 0 ? x - i : x + length - 1 + i, y) : TileXY(x, side < 0 ? y - i : y + length - 1 + i);
			if (road) Command<Commands::BuildRoad>::Do(go, t, axis == Axis::X ? ROAD_X : ROAD_Y, static_cast<RoadType>(type), DisallowedRoadDirections{}, TownID::Invalid(), BuildRoadFlags::None);
			else Command<Commands::BuildRail>::Do(go, t, static_cast<RailType>(type), axis == Axis::X ? TRACK_X : TRACK_Y, BuildRailTrackFlags::None);
		}
	};
	if (road) c->avail_roadtypes.Set(static_cast<RoadType>(type == 0xFF ? type = (kind == "tram" ? 1 : 0) : type)); else c->avail_railtypes.Set(static_cast<RailType>(type));
	/* Where the pictures of the two halves come from. */
	auto from = [](const PalSpriteID &psid) -> std::string {
		const SpriteID sprite = GB(psid.sprite, 0, SPRITE_WIDTH);
		if (sprite == 0) return "-";
		const SpriteFile *file = GetOriginFile(sprite);
		if (file == nullptr) return "?";
		std::string name = file->GetSimplifiedFilename();
		return name.substr(name.find_last_of('/') + 1);
	};
	uint mixed = 0;
	for (BridgeType bridge = 0; bridge <= 12; bridge++) for (uint piece = 0; piece < 6; piece++) for (uint k = 0; k < 4; k++) for (uint axis = 0; axis < 2; axis++) {
		const PalSpriteID *psid = &GetBridgeSpriteTable(bridge, (BridgePieces)piece)[8 * k + 4 * axis];
		static const char *kinds[] = {"rail", "road", "mono", "maglev"};
		Debug(misc, 0, "BRIDGES HALVES\t{}\t{}\t{}\t{}\t{}\t{}\t{}\t{}\t{}", bridge, piece, kinds[k], axis == 0 ? "X" : "Y", from(psid[0]), from(GetMatchingBridgePart(psid[1], psid[0])), from(GetMatchingBridgePart(psid[2], psid[0])), GB(psid[0].sprite, 0, SPRITE_WIDTH), GB(psid[1].sprite, 0, SPRITE_WIDTH));
		for (uint part : {1, 2}) {
			const PalSpriteID drawn = GetMatchingBridgePart(psid[part], psid[0]);
			if (GB(drawn.sprite, 0, SPRITE_WIDTH) != 0 && GB(psid[0].sprite, 0, SPRITE_WIDTH) != 0 && from(drawn) != from(psid[0])) mixed++;
		}
	}
	Debug(misc, 0, "BRIDGES {} near sides and pillars belong to another set than the far side", mixed);
	uint n = 0;
	for (BridgeType bridge = 0; bridge < MAX_BRIDGES; bridge++) {
		const BridgeSpec *spec = GetBridgeSpec(bridge);
		if (!spec->avail_year.base() && bridge > 12) continue;
		Debug(misc, 0, "BRIDGES number {}: {} | {} | lengths {} to {} | speed {} | own pictures {}", bridge, GetString(spec->material), GetString(spec->transport_name[road ? 1 : 0]), spec->min_length, spec->max_length == UINT16_MAX ? 999 : spec->max_length, spec->speed, [&]() { std::string s; for (uint p = 0; p < 7; p++) s += BridgeHasCustomSpriteTable(bridge, (BridgePieces)p) ? "1" : "0"; return s; }());
		if (bridge > 12) continue;
		const uint possible = std::min<uint>(length, spec->max_length + 2);
		build(bridge, Axis::X, 5, 4 + 4 * n, possible);
		build(bridge, Axis::Y, 5 + length + 6 + 4 * n, 6, possible);
		n++;
	}
	_animated_tiles.clear();
	MarkWholeScreenDirty();
	extern bool ScrollMainWindowToTile(TileIndex tile, bool instant);
	ScrollMainWindowToTile(TileXY(14, 28), true);
}

#include "engine_base.h"
#include "vehicle_cmd.h"
#include "engine_func.h"
#include "roadveh.h"
#include "screenshot.h"
#include "video/video_driver.hpp"
/** Road vehicles that drive to and fro over the two suspension bridges. */
void TestBridgeTraffic(std::string_view names)
{
	const DoCommandFlags go{DoCommandFlag::Execute};
	const CompanyID owner(0);
	AutoRestoreBackup cur_company(_current_company, owner);
	std::vector<TileIndex> bridges;
	for (TileIndex t(0); t < Map::Size(); ++t) {
		if (IsTileType(t, TileType::TunnelBridge) && IsBridge(t) && GetTunnelBridgeTransportType(t) == TransportType::Road && (GetBridgeType(t) == 4 || GetBridgeType(t) == 5) && GetOtherTunnelBridgeEnd(t) > t) bridges.push_back(t);
	}
	for (const TileIndex north : bridges) {
		const TileIndex south = GetOtherTunnelBridgeEnd(north);
		const bool x = GetTunnelBridgeDirection(north) == DiagDirection::SW;
		const RoadType type = GetRoadType(north, HasRoadTypeRoad(north) ? RoadTramType::Road : RoadTramType::Tram);
		const TileIndexDiff step = x ? TileDiffXY(1, 0) : TileDiffXY(0, 1);
		uint end = 0;
		for (const auto &[depot, dir] : {std::pair{TileIndex(north - 3 * step), x ? DiagDirection::SW : DiagDirection::SE}, std::pair{TileIndex(south + 3 * step), x ? DiagDirection::NE : DiagDirection::NW}}) {
			const CommandCost built = Command<Commands::BuildRoadDepot>::Do(go, depot, type, dir);
			if (built.Failed()) Debug(misc, 0, "BRIDGES depot at {}: {}", depot, GetString(built.GetErrorMessage()));
			uint n = 0;
			for (std::string_view rest = names; !rest.empty();) {
				const size_t bar = rest.find('|');
				const std::string_view name = rest.substr(0, bar);
				rest = bar == std::string_view::npos ? std::string_view{} : rest.substr(bar + 1);
				if (n++ % 2 != end) continue;
				bool done = false;
				for (Engine *e : Engine::IterateType(VehicleType::Road)) {
					if (done || !e->IsEnabled() || GetString(STR_ENGINE_NAME, PackEngineNameDParam(e->index, EngineNameContext::Generic)).find(name) == std::string::npos) continue;
					e->company_avail.Set(owner);
					const CommandCost r = Command<Commands::BuildVehicle>::Do(go, depot, e->index, false, INVALID_CARGO, ClientID{});
					if (r.Failed()) { Debug(misc, 0, "BRIDGES engine {}: {}", name, r.GetErrorMessage() == INVALID_STRING_ID ? std::string("?") : GetString(r.GetErrorMessage())); continue; }
					RoadVehicle *newest = nullptr;
					for (RoadVehicle *v : RoadVehicle::Iterate()) if (v->IsPrimaryVehicle()) newest = v;
					if (newest != nullptr) Command<Commands::StartStopVehicle>::Do(go, newest->index, false);
					done = true;
				}
				if (!done) Debug(misc, 0, "BRIDGES no engine {}", name);
			}
			end++;
		}
	}
	Debug(misc, 0, "BRIDGES traffic on {} bridges", bridges.size());
}

/** One picture after the other, with some time between them. */
void TestBridgeFilm(uint x, uint y, uint tick, uint step, uint count)
{
	static uint now = 0;
	VideoDriver::GetInstance()->QueueOnMainThread([=]() {
		extern void StateGameLoop();
		const PauseModes paused = _pause_mode;
		_pause_mode = {};
		for (; now < tick; now++) StateGameLoop();
		_pause_mode = paused;
		extern bool ScrollMainWindowToTile(TileIndex tile, bool instant);
		ScrollMainWindowToTile(TileXY(x, y), true);
		UpdateNextViewportPosition(GetMainWindow(), 0);
		ApplyNextViewportPosition(GetMainWindow());
		MakeScreenshot(SC_ZOOMEDIN, fmt::format("film-{:04}", tick));
		if (count > 1) TestBridgeFilm(x, y, tick + step, step, count - 1);
	});
}

/** @copydoc GetSlopePixelZProc */
static int GetSlopePixelZ_TunnelBridge(''')

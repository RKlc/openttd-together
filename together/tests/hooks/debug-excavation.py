#!/usr/bin/env python3
"""For tests only, never in a program that is handed out. After debug-windows.py and debug-scene.py. Usage: <this> <source folder> [undo]

The land opened only in part, for photographs. Console commands:
  scene-hole <x1> <y1> <x2> <y2> <level>              opens this rectangle, and its edges jump over what they would cut; without numbers one sees the surface again; "tell" says what is open now
  scene-hole-at <x> <y> <level> [anew]                shows this square on this level, as the program does when a window leads there
  scene-hole-mid <x> <y> <size> <level>               opens a square of this size around a place
  scene-plan <x1> <y1> <x2> <y2>                      shows what would be opened if the handle were let go there; without numbers nothing
  scene-bridges [<length>]                            bridges at least so long, with what is near and how many vehicles are on them
  scene-below-list                                    every station below the ground: where, how deep, and how many houses are near
  scene-hills                                         stations below the ground and tunnels beside which the land is as low as they are
  scene-cars <x1> <y1> <x2> <y2>                      the road vehicles there
  scene-dig <x1> <y1> <x2> <y2> <level> up|down [<company>]   changes the floor of a level, as the landscaping tool does
  scene-ramps                                         where the floor goes up or down, and every ramp of a track
  scene-dump <name> <first sprite> [<how many>]       writes them as raw colours at the nearest zoom into the folder of the run, and says where they come from
  scene-tunnels                                       every mouth of a tunnel, and the pictures it is drawn with
  scene-places                                        every airport, dock, oil rig and industry, with the ground below it"""
import sys
undo = "undo" in sys.argv; root = sys.argv[1]
def sub(path, a, b):
    p = root + "/" + path; s = open(p, encoding="utf-8").read()
    if undo: a, b = b, a
    assert s.count(a) == 1, (path, s.count(a), a[:70]); open(p, "w", encoding="utf-8").write(s.replace(a, b))
sub("src/console_cmds.cpp", '''static bool ConStorm(std::span<std::string_view> argv)
{
''', '''/*HOLE*/
#include "excavation.h"
#include "excavation_gui.h"
#include "new_ground.h"
#include "underground_road.h"
#include "tunnel_base.h"
#include "zoom_func.h"
#include "terraform_cmd.h"
#include "tunnelbridge_map.h"
#include "newgrf_railtype.h"
#include "spritecache.h"
#include "spriteloader/sprite_file_type.hpp"
#include "water_cmd.h"
#include "waypoint_cmd.h"
#include "road_cmd.h"
#include "landscape_cmd.h"
#include "object_cmd.h"
#include "clear_map.h"
#include "water_map.h"
#include "station_base.h"
#include "station_map.h"
#include "industry.h"
static void SceneHoleShow()
{
	const Excavation &e = _excavation; MarkWholeScreenDirty();
	Debug(misc, 0, "SCENE hole from {}x{} to {}x{}, {} by {}, level {}, {}, wanted {} by {}, at least {}", e.left, e.top, e.right, e.bottom, e.LengthX(), e.LengthY(), _rail_slice_level, HasExcavation() ? "open" : "none", e.wanted.LengthX(), e.wanted.LengthY(), GetLeastExcavation((e.left + e.right) / 2, (e.top + e.bottom) / 2));
	if (!HasExcavation()) return;
	std::set<TileIndex> told;
	{ const Viewport *vp = GetMainWindow()->viewport; std::string text; for (const ExcavationHandlePicture &h : GetExcavationHandles()) text += fmt::format(" {},{}", vp->left + UnScaleByZoom(h.foot.x - vp->virtual_left, vp->zoom), vp->top + UnScaleByZoom(h.foot.y - vp->virtual_top, vp->zoom)); Debug(misc, 0, "SCENE feet of the handles on the screen, top left right bottom digger:{}", text); }
	for (TileIndex t : TileArea(TileXY(std::max(1, e.left - 1), std::max(1, e.top - 1)), TileXY(std::min<int>(Map::MaxX() - 1, e.right + 1), std::min<int>(Map::MaxY() - 1, e.bottom + 1)))) {
		if (e.Contains(TileX(t), TileY(t)) || !IsCutByExcavation(t) || IsTileType(t, TileType::TunnelBridge)) continue;
		const TileIndex n = IsTileType(t, TileType::House) ? t + GetHouseNorthPart(*std::make_unique<HouseID>(GetHouseType(t))) : t;
		if (told.insert(n).second) Debug(misc, 0, "SCENE cut {} at {}x{}, {} edge", IsTileType(t, TileType::House) ? "house" : "other building", TileX(t), TileY(t), TileX(t) < (uint)e.left ? "upper right" : TileY(t) < (uint)e.top ? "upper left" : TileX(t) > (uint)e.right ? "lower left" : "lower right");
	}
}
/** What the player would do with the handles: this rectangle is wanted. */
static void SceneHoleWant(int left, int top, int right, int bottom, int level)
{
	SetUndergroundRailView(true, level, TileXY(left, top), true);
	_excavation.wanted = {std::max(1, left), std::max(1, top), std::min<int>(Map::MaxX() - 1, right), std::min<int>(Map::MaxY() - 1, bottom)};
	SettleExcavation(); SceneHoleShow();
}
static bool ConSceneHole(std::span<std::string_view> argv)
{
	if (argv.size() == 2 && argv[1] == "tell") { SceneHoleShow(); return true; }
	if (argv.size() < 6) { SetUndergroundRailView(false, _rail_slice_level); return true; }
	SceneHoleWant(SceneNumber(argv[1]), SceneNumber(argv[2]), SceneNumber(argv[3]), SceneNumber(argv[4]), SceneNumber(argv[5])); return true;
}
static bool ConSceneHoleAt(std::span<std::string_view> argv)
{
	if (argv.size() < 4) return false;
	SetUndergroundRailView(true, SceneNumber(argv[3]), SceneTile(argv[1], argv[2]), argv.size() > 4); SceneHoleShow(); return true;
}
static bool ConSceneHoleMid(std::span<std::string_view> argv)
{
	if (argv.size() < 5) return false;
	const int x = SceneNumber(argv[1]), y = SceneNumber(argv[2]), n = SceneNumber(argv[3]), level = SceneNumber(argv[4]);
	SceneHoleWant(x - n / 2, y - n / 2, x - n / 2 + n - 1, y - n / 2 + n - 1, level); return true;
}
static bool ConScenePlan(std::span<std::string_view> argv)
{
	_excavation_plan.shown = argv.size() >= 5; MarkWholeScreenDirty(); if (!_excavation_plan.shown) return true;
	_excavation_plan.wanted = {SceneNumber(argv[1]), SceneNumber(argv[2]), SceneNumber(argv[3]), SceneNumber(argv[4])};
	_excavation_plan.area = ClearExcavationEdges(_excavation_plan.wanted); _excavation_plan.tips = GetExcavationTips(_excavation_plan.area);
	Debug(misc, 0, "SCENE plan from {}x{} to {}x{}, {} by {}", _excavation_plan.area.left, _excavation_plan.area.top, _excavation_plan.area.right, _excavation_plan.area.bottom, _excavation_plan.area.LengthX(), _excavation_plan.area.LengthY());
	return true;
}
static void SceneHill(const std::string &what, int x1, int y1, int x2, int y2, int level)
{
	constexpr int M = 10; int above = 0, same = 0, lower = 0, water = 0, high = level, houses = 0; const TileIndex a = TileXY(std::max(1, x1 - M), std::max(1, y1 - M)), b = TileXY(std::min<int>(Map::MaxX() - 1, x2 + M), std::min<int>(Map::MaxY() - 1, y2 + M));
	for (TileIndex t : TileArea(a, b)) { const int h = GetTileMaxZ(t); high = std::max(high, h); houses += IsTileType(t, TileType::House); if (h > level) above++; else if (HasTileWaterGround(t)) water++; else if (h == level) same++; else lower++; }
	const int all = above + same + lower + water; if (same * 100 < all * 12 || above * 100 < all * 25 || high - level < 2) return;
	Debug(misc, 0, "SCENE hill: {} at {}x{} to {}x{}, level {}, land up to {}, of 100 squares {} higher, {} as high, {} lower, {} water, {} houses", what, x1, y1, x2, y2, level, high, above * 100 / all, same * 100 / all, lower * 100 / all, water * 100 / all, houses);
}
static bool ConSceneHills(std::span<std::string_view>)
{
	std::map<std::pair<uint16_t, int>, std::array<int, 4>> parts;
	for (const auto &[at, rail] : _buried_tracks) if (rail.facility != UINT16_MAX) { const int x = TileX(rail.tile), y = TileY(rail.tile); auto [it, is_new] = parts.try_emplace({rail.facility, rail.level}, std::array<int, 4>{x, y, x, y}); auto &p = it->second; p = {std::min(p[0], x), std::min(p[1], y), std::max(p[2], x), std::max(p[3], y)}; }
	for (const auto &[key, p] : parts) if (const Station *st = Station::GetIfValid(StationID{key.first}); st != nullptr) SceneHill(fmt::format("station {} of company {}", StrMakeValid(GetString(STR_STATION_NAME, st->index)), st->owner.base()), p[0], p[1], p[2], p[3], key.second);
	for (const Tunnel *t : Tunnel::Iterate()) { const TileArea a(t->tile_n, t->tile_s); if (a.w + a.h < 7) continue; SceneHill(fmt::format("tunnel {} of kind {}", t->index.base(), to_underlying(GetTunnelBridgeTransportType(t->tile_n))), TileX(a.tile), TileY(a.tile), TileX(a.tile) + a.w - 1, TileY(a.tile) + a.h - 1, GetTileZ(t->tile_n)); }
	return true;
}
/** Lists the hilltops: for every block of 24 squares its highest point, and how many squares around it lie higher than one to four levels below it. */
static bool ConSceneTops(std::span<std::string_view>)
{
	std::vector<std::pair<int, std::string>> all;
	for (uint by = 30; by + 30 < Map::SizeY(); by += 24) for (uint bx = 30; bx + 30 < Map::SizeX(); bx += 24) {
		TileIndex top = TileXY(bx, by); for (TileIndex t : TileArea(TileXY(bx, by), TileXY(bx + 23, by + 23))) if (TileHeight(t) > TileHeight(top)) top = t;
		const int h = TileHeight(top), x = TileX(top), y = TileY(top); std::string text; int trees = 0, other = 0;
		for (int down = 1; down <= 4; down++) { int n = 0; for (TileIndex t : TileArea(TileXY(std::max(1, x - 20), std::max(1, y - 20)), TileXY(std::min<int>(Map::MaxX() - 1, x + 20), std::min<int>(Map::MaxY() - 1, y + 20)))) { if (GetTileMaxZ(t) <= h - down) continue; n++; if (down == 3) { trees += IsTileType(t, TileType::Trees); other += !IsTileType(t, TileType::Trees) && !IsTileType(t, TileType::Clear); } } text += fmt::format(" {}:{}", h - down, n); }
		all.emplace_back(-h, fmt::format("top {}x{} height {}, squares above level{}, trees {}, built {}", x, y, h, text, trees, other));
	}
	std::sort(all.begin(), all.end()); for (const auto &a : all) Debug(misc, 0, "SCENE {}", a.second);
	return true;
}
static bool ConScenePlaces(std::span<std::string_view>)
{
	for (const Station *st : Station::Iterate()) {
		if (st->airport.tile != INVALID_TILE) Debug(misc, 0, "SCENE place airport at {}x{}, type {}", TileX(st->airport.tile), TileY(st->airport.tile), int(st->airport.type));
		for (TileIndex t : st->docking_station) if (IsTileType(t, TileType::Station) && IsDock(t)) { Debug(misc, 0, "SCENE place dock at {}x{}", TileX(t), TileY(t)); break; }
	}
	for (const Industry *i : Industry::Iterate()) Debug(misc, 0, "SCENE place industry {} at {}x{}, {} by {}{}", i->type, TileX(i->location.tile), TileY(i->location.tile), i->location.w, i->location.h, _settings_game.game_creation.landscape == LandscapeType::Tropic ? fmt::format(", zone {}", to_underlying(GetTropicZone(i->location.tile))) : std::string{});
	return true;
}

/** Builds all small things that stand on the ground, side by side on the nearest free land of 22 by 18 squares: scene-works <x> <y> [snow] */
static bool ConSceneWorks(std::span<std::string_view> argv)
{
	if (argv.size() < 3) return false;
	static constexpr int W = 22, H = 18;
	const int cx = SceneNumber(argv[1]), cy = SceneNumber(argv[2]);
	auto is_free = [](int x, int y) {
		if (x < 2 || y < 2 || x + W + 2 >= int(Map::SizeX()) || y + H + 2 >= int(Map::SizeY())) return false;
		int low = INT_MAX, high = 0;
		for (TileIndex t : TileArea(TileXY(x - 1, y - 1), W + 2, H + 2)) {
			if (!IsTileType(t, TileType::Clear) && !IsTileType(t, TileType::Trees)) return false;
			if (IsBridgeAbove(t)) return false;
			low = std::min<int>(low, TileHeight(t)); high = std::max<int>(high, TileHeight(t));
		}
		return low > 0 && high - low <= 3;
	};
	TileIndex at = INVALID_TILE;
	for (int r = 0; r < 300 && at == INVALID_TILE; r++) for (int d = -r; d <= r && at == INVALID_TILE; d++) {
		for (auto [x, y] : std::array<std::pair<int, int>, 4>{{{cx + d, cy - r}, {cx + d, cy + r}, {cx - r, cy + d}, {cx + r, cy + d}}}) if (is_free(x - W / 2, y - H / 2)) { at = TileXY(x - W / 2, y - H / 2); break; }
	}
	if (at == INVALID_TILE) { Debug(misc, 0, "SCENE no: free land"); return true; }
	AutoRestoreBackup<CompanyID> as(_current_company, _local_company);
	Company *c = Company::Get(_local_company); c->money = 100000000000LL; c->terraform_limit = c->clear_limit = c->tree_limit = 0x7FFFFFFF;
	auto place = [&](int x, int y) { return TileAddXY(at, x, y); };
	const uint level = TileHeight(place(W / 2, H / 2));
	auto bring = [&](int x, int y, uint want) { const TileIndex t = place(x, y); while (TileHeight(t) != want) if (Command<Commands::TerraformLand>::Do(DoCommandFlags{DoCommandFlag::Execute, DoCommandFlag::Auto}, t, SLOPE_N, TileHeight(t) < want).Failed()) break; };
	for (int y = 0; y <= H; y++) for (int x = 0; x <= W; x++) bring(x, y, level);
	for (int y = 0; y <= 6; y++) for (int x = 12; x <= W; x++) bring(x, y, level + 1);
	auto say = [&](const CommandCost &res, std::string what) { SceneSay(res, what); };
	auto canal = [&](int x1, int y1, int x2, int y2) { say(Command<Commands::BuildCanal>::Do(_scene_go, place(x2, y2), place(x1, y1), WaterClass::Canal, false), "canal"); };
	canal(3, 2, 10, 2); canal(5, 0, 5, 5); canal(7, 3, 9, 5); canal(12, 2, 20, 2); canal(16, 0, 16, 4);
	say(Command<Commands::BuildLock>::Do(_scene_go, place(11, 2)), "lock");
	say(Command<Commands::BuildShipDepot>::Do(_scene_go, place(8, 4), Axis::X, true), "ship depot");
	say(Command<Commands::BuildBuoy>::Do(_scene_go, place(19, 2)), "buoy");
	for (int k = 0; k < 4; k++) MakeRiver(place(1, k), 0), MakeRiver(place(0, 3 + k), 0);
	const RailType rail = _scene_type == INVALID_RAILTYPE ? RAILTYPE_RAIL : _scene_type;
	auto track = [&](int x, int y, std::initializer_list<Track> tracks) { for (Track t : tracks) say(Command<Commands::BuildRail>::Do(_scene_go, place(x, y), rail, t, BuildRailTrackFlags{}), fmt::format("track {} at {},{}", to_underlying(t), x, y)); };
	bring(3, 9, level + 1); bring(3, 12, level + 1); bring(8, 10, level + 2);
	track(3, 9, {TRACK_UPPER}); track(2, 9, {TRACK_LEFT}); track(3, 8, {TRACK_RIGHT}); track(2, 8, {TRACK_LOWER});
	track(3, 12, {TRACK_UPPER, TRACK_LOWER}); track(2, 12, {TRACK_LEFT, TRACK_RIGHT}); track(3, 11, {TRACK_RIGHT, TRACK_LEFT}); track(2, 11, {TRACK_LOWER, TRACK_UPPER});
	track(8, 10, {TRACK_UPPER}); track(7, 10, {TRACK_LEFT, TRACK_RIGHT}); track(8, 9, {TRACK_RIGHT}); track(7, 9, {TRACK_LOWER, TRACK_UPPER});
	for (int x = 8; x <= 15; x++) track(x, 4 + (x < 10 ? 2 : 2), {TRACK_X});
	for (int y = 3; y <= 5; y++) track(11, y, {TRACK_Y});
	static constexpr std::array<DiagDirection, 4> ways{DiagDirection::NE, DiagDirection::SE, DiagDirection::SW, DiagDirection::NW};
	const RoadType road = ROADTYPE_ROAD;
	for (int k = 0; k < 4; k++) {
		say(Command<Commands::BuildRailDepot>::Do(_scene_go, place(12 + 3 * k, 8), rail, ways[k], static_cast<DepotDesign>(k), BuildRailDepotFlags::None), "rail depot");
		say(Command<Commands::BuildRoadDepot>::Do(_scene_go, place(12 + 3 * k, 10), road, ways[k]), "road depot");
	}
	say(Command<Commands::BuildRoadLong>::Do(_scene_go, place(W - 1, 7), place(0, 7), road, Axis::X, DisallowedRoadDirections{}, false, true, false), "road");
	say(Command<Commands::BuildRailStation>::Do(_scene_go, place(11, 12), rail, Axis::X, 2, 4, static_cast<StationClassID>(0), 0, NEW_STATION, true), "station");
	for (int y = 13; y < H; y++) for (int x = 0; x < 11; x++) {
		const TileIndex t = place(x, y); if (!IsTileType(t, TileType::Clear)) { Command<Commands::LandscapeClear>::Do(_scene_go, t); } if (!IsTileType(t, TileType::Clear)) continue;
		if (y < 14) continue;
		if (x < 4) SetClearGroundDensity(t, ClearGround::Rocks, 3); else if (x < 7) SetClearGroundDensity(t, ClearGround::Rough, 3); else SetClearGroundDensity(t, ClearGround::Grass, x - 7);
	}
	for (int y = 12; y < H; y++) for (int x = 16; x < W; x++) {
		const TileIndex t = place(x, y); Command<Commands::LandscapeClear>::Do(_scene_go, t); if (!IsTileType(t, TileType::Clear)) continue;
		MakeField(t, (x - 16) / 2 * 3 + (y - 12) / 3, IndustryID::Invalid()); for (DiagDirection d : ways) if ((x == 16 && d == DiagDirection::NE) || (x == W - 1 && d == DiagDirection::SW) || (y == 12 && d == DiagDirection::NW) || (y == H - 1 && d == DiagDirection::SE)) SetFence(t, d, 2 + to_underlying(d));
	}
	say(Command<Commands::BuildObject>::Do(DoCommandFlags{DoCommandFlag::Execute}, place(0, 9), OBJECT_OWNED_LAND, 0), "owned land");
	for (int k = 0; k < 2; k++) { AutoRestoreBackup<CompanyID> nobody(_current_company, OWNER_DEITY); say(Command<Commands::BuildObject>::Do(_scene_go, place(0, 11 + k * 2), k == 0 ? OBJECT_LIGHTHOUSE : OBJECT_TRANSMITTER, 0), "object"); }
	Debug(misc, 0, "SCENE works at {}x{} at level {}", TileX(at), TileY(at), level);
	ScrollMainWindowToTile(place(W / 2, H / 2), true); MarkWholeScreenDirty();
	return true;
}
/** Lists where there is water of each kind, and what is built in it: one place for every block of 32 squares. */
static bool ConSceneWater(std::span<std::string_view>)
{
	std::map<std::string, std::vector<std::pair<int, std::string>>> all;
	for (uint by = 0; by < Map::SizeY(); by += 32) for (uint bx = 0; bx < Map::SizeX(); bx += 32) {
		std::map<std::string, std::pair<int, TileIndex>> here;
		for (uint y = by; y < by + 32; y++) for (uint x = bx; x < bx + 32; x++) {
			const TileIndex t = TileXY(x, y); if (!IsValidTile(t)) continue; std::string what;
			if (IsTileType(t, TileType::Water)) { const auto k = GetWaterTileType(t); what = k == WaterTileType::Lock ? "lock" : k == WaterTileType::Depot ? "shipyard" : k == WaterTileType::Coast ? "coast" : k == WaterTileType::CoastRocks ? "coast rocks" : k == WaterTileType::ClearRocks ? "water rocks" : IsRiver(t) ? "river" : IsCanal(t) ? "canal" : ""; }
			else if (IsTileType(t, TileType::Station)) what = IsDock(t) ? "dock" : IsBuoy(t) ? "buoy" : IsOilRig(t) ? "oil rig" : "";
			else if (IsTileType(t, TileType::Industry) && IsTileOnWater(t)) what = "industry on water";
			else if (IsTileType(t, TileType::Railway) && GetRailGroundType(t) == RailGroundType::HalfTileWater) what = "rail on water";
			if (what.empty()) continue; auto &h = here[what]; h.first++; h.second = t;
		}
		for (const auto &[what, n] : here) all[what].emplace_back(-n.first, fmt::format("{}x{} ({})", TileX(n.second), TileY(n.second), n.first));
	}
	for (auto &[what, v] : all) { std::sort(v.begin(), v.end()); std::string text; for (size_t i = 0; i < std::min<size_t>(v.size(), 8); i++) text += " " + v[i].second; Debug(misc, 0, "SCENE water, {}:{}", what, text); }
	return true;
}
/** The new ground: scene-ground off | on [gaps] */
bool _scene_gaps = false;
static bool ConSceneGround(std::span<std::string_view> argv)
{
	_settings_client.gui.painted_ground = false; _scene_gaps = false;
	for (size_t i = 1; i < argv.size(); i++) {
		const std::string_view w = argv[i];
		if (w == "on") _settings_client.gui.painted_ground = true;
		if (w == "gaps") _scene_gaps = true;
	}
	PrepareNewGround(); MarkWholeScreenDirty();
	return true;
}
static bool ConSceneDig(std::span<std::string_view> argv)
{
	if (argv.size() < 7) return false;
	AutoRestoreBackup<CompanyID> as(_current_company, argv.size() > 7 ? static_cast<CompanyID>(SceneNumber(argv[7])) : _local_company);
	SceneSay(Command<Commands::LevelUnderground>::Do(DoCommandFlag::Execute, SceneTile(argv[3], argv[4]), SceneTile(argv[1], argv[2]), false, argv[6] == "up" ? LevelMode::Raise : LevelMode::Lower, static_cast<int16_t>(SceneNumber(argv[5]))), fmt::format("dug {} from {}x{} to {}x{}", argv[6], argv[1], argv[2], argv[3], argv[4]));
	MarkWholeScreenDirty(); return true;
}
static bool ConScenePortals(std::span<std::string_view>)
{
	Debug(misc, 0, "SCENE portals base {} roads {}", SPR_RAILTYPE_TUNNEL_BASE, SPR_TUNNEL_ENTRY_REAR_ROAD);
	for (uint i = 0; i < to_underlying(RAILTYPE_END); i++) {
		const RailType rt = static_cast<RailType>(i);
		const RailTypeInfo *rti = GetRailTypeInfo(rt);
		if (rti->label.Empty()) continue;
		const TileIndex t = TileXY(100, 100);
		const SpriteID portal = rti->UsesOverlay() ? GetCustomRailSprite(rti, t, RailSpriteType::TunnelPortal) : 0, tunnel = rti->UsesOverlay() ? GetCustomRailSprite(rti, t, RailSpriteType::Tunnel) : 0;
		Debug(misc, 0, "SCENE railtype {} {} overlay {} portal {} tunnel {} base {}", to_underlying(rt), rti->label.AsString(), rti->UsesOverlay(), portal, tunnel, rti->base_sprites.tunnel);
	}
	return true;
}
/** Writes sprites as raw colours at the nearest zoom, and says where each comes from. */
static bool ConSceneDump(std::span<std::string_view> argv)
{
	if (argv.size() < 3) return false;
	const uint first = SceneNumber(argv[2]), count = argv.size() > 3 ? SceneNumber(argv[3]) : 1;
	for (SpriteID id = first; id < first + count; id++) {
		const Sprite *sprite = GetSprite(id, SpriteType::Normal, LowZoomMask(ZoomLevel::Min));
		const Dimension dim = sprite == nullptr ? Dimension{} : Dimension{sprite->width, sprite->height};
		auto pixels = std::make_unique<uint32_t[]>(static_cast<size_t>(dim.width) * dim.height);
		if (sprite == nullptr || dim.width < 2) { Debug(misc, 0, "SCENE sprite {} {} none", argv[1], id); continue; }
		DrawPixelInfo dpi;
		dpi.dst_ptr = pixels.get(); dpi.pitch = dim.width; dpi.left = 0; dpi.top = 0; dpi.width = dim.width; dpi.height = dim.height; dpi.zoom = ZoomLevel::Min;
		{
			AutoRestoreBackup dpi_backup(_cur_dpi, &dpi);
			AutoRestoreBackup disable_anim_backup(_screen_disable_anim, true);
			DrawSprite(id, PAL_NONE, -sprite->x_offs, -sprite->y_offs, nullptr, ZoomLevel::Min);
		}
		const std::string name = fmt::format("{}-{}.rgba", argv[1], id);
		if (auto f = FileHandle::Open(name, "wb"); f.has_value()) fwrite(pixels.get(), 4, static_cast<size_t>(dim.width) * dim.height, *f);
		Debug(misc, 0, "SCENE sprite {} {} {} {} {} {} {} {}", argv[1], id, dim.width, dim.height, sprite->x_offs, sprite->y_offs, GetSpriteLocalID(id), GetOriginFile(id)->GetFilename());
	}
	return true;
}
static bool ConSceneTunnels(std::span<std::string_view>)
{
	for (const auto &[t, label] : _unfinished_portals) Debug(misc, 0, "SCENE mouth {}x{} level {} direction {}", TileX(t), TileY(t), GetTileZ(t), to_underlying(GetInclinedSlopeDirection(GetTileSlope(t))));
	for (TileIndex t(0); t < Map::Size(); ++t) {
		if (!IsTileType(t, TileType::TunnelBridge) || !IsTunnel(t)) continue;
		const DiagDirection d = GetTunnelBridgeDirection(t);
		if (GetTunnelBridgeTransportType(t) == TransportType::Rail) {
			const RailTypeInfo *rti = GetRailTypeInfo(GetRailType(t));
			Debug(misc, 0, "SCENE tunnel rail {}x{} level {} direction {} {} desert {} base {} portal {} tunnel {} empty {}", TileX(t), TileY(t), GetTileZ(t), to_underlying(d), rti->label.AsString(), HasTunnelBridgeSnowOrDesert(t), rti->base_sprites.tunnel,
					rti->UsesOverlay() ? GetCustomRailSprite(rti, t, RailSpriteType::TunnelPortal) : 0, rti->UsesOverlay() ? GetCustomRailSprite(rti, t, RailSpriteType::Tunnel) : 0, SPR_RAILTYPE_TUNNEL_BASE);
		} else {
			Debug(misc, 0, "SCENE tunnel road {}x{} level {} direction {} desert {}", TileX(t), TileY(t), GetTileZ(t), to_underlying(d), HasTunnelBridgeSnowOrDesert(t));
		}
	}
	return true;
}
static bool ConSceneRamps(std::span<std::string_view>)
{
	std::map<std::pair<int, TileIndex>, int> blocks;
	for (const auto &[at, height] : _underground_corners) if (height != at.first) blocks[{at.first, TileXY(TileX(at.second) / 8 * 8, TileY(at.second) / 8 * 8)}]++;
	for (const auto &[at, n] : blocks) Debug(misc, 0, "SCENE floor of level {} changed at {}x{}, {} corners", at.first, TileX(at.second), TileY(at.second), n);
	for (const auto &[at, rail] : _buried_tracks) if (rail.uphill != DiagDirection::Invalid) Debug(misc, 0, "SCENE ramp of a track at {}x{}, level {}, up to {}, company {}", TileX(rail.tile), TileY(rail.tile), rail.level, to_underlying(rail.uphill), rail.owner);
	return true;
}
static bool ConSceneCars(std::span<std::string_view> argv)
{
	if (argv.size() < 5) return false;
	const int x1 = SceneNumber(argv[1]), y1 = SceneNumber(argv[2]), x2 = SceneNumber(argv[3]), y2 = SceneNumber(argv[4]);
	for (const Vehicle *v : Vehicle::Iterate()) if (v->type == VehicleType::Road && v->IsFrontEngine() && !v->vehstatus.Test(VehState::Hidden)) { const int x = v->x_pos / int(TILE_SIZE), y = v->y_pos / int(TILE_SIZE); if (x >= x1 && x <= x2 && y >= y1 && y <= y2) Debug(misc, 0, "SCENE car {} at {}x{} ({}, {}), goes {}", v->unitnumber, x, y, v->x_pos % int(TILE_SIZE), v->y_pos % int(TILE_SIZE), to_underlying(v->direction)); }
	return true;
}
static bool ConSceneBridges(std::span<std::string_view> argv)
{
	const uint least = argv.size() > 1 ? SceneNumber(argv[1]) : 6;
	for (TileIndex t{0}; t < Map::Size(); ++t) {
		if (!IsBridgeTile(t)) continue;
		const TileIndex end = GetOtherTunnelBridgeEnd(t); if (end < t || DistanceManhattan(t, end) < least) continue;
		int houses = 0, on = 0, below = 0;
		for (TileIndex n : TileArea(t, end).Expand(6)) { houses += IsTileType(n, TileType::House); below += _buried_tracks.contains({0, n}); }
		for (const Vehicle *v : Vehicle::Iterate()) on += v->IsFrontEngine() && v->tile < Map::Size() && (v->tile == t || v->tile == end);
		if (houses + on * 20 > 25) Debug(misc, 0, "SCENE bridge of kind {} from {}x{} to {}x{}, {} long, near it {} houses, {} squares of track at level 0, {} vehicles on it", to_underlying(GetTunnelBridgeTransportType(t)), TileX(t), TileY(t), TileX(end), TileY(end), DistanceManhattan(t, end), houses, below, on);
	}
	return true;
}
static bool ConSceneBelowList(std::span<std::string_view>)
{
	struct Part { int x1 = INT_MAX, y1 = INT_MAX, x2 = 0, y2 = 0, n = 0; };
	std::map<std::tuple<uint16_t, int, bool>, Part> parts;
	auto add = [&](uint16_t facility, int level, bool road, TileIndex t) { Part &p = parts[{facility, level, road}]; p.x1 = std::min<int>(p.x1, TileX(t)); p.y1 = std::min<int>(p.y1, TileY(t)); p.x2 = std::max<int>(p.x2, TileX(t)); p.y2 = std::max<int>(p.y2, TileY(t)); p.n++; };
	for (const auto &[at, rail] : _buried_tracks) if (rail.facility != UINT16_MAX) add(rail.facility, rail.level, false, rail.tile);
	for (const auto &[at, road] : _buried_roads) if (road.facility != UINT16_MAX) add(road.facility, road.level, true, road.tile);
	for (const auto &[key, p] : parts) {
		const auto &[facility, level, road] = key; const Station *st = Station::GetIfValid(StationID{facility}); if (st == nullptr) continue;
		int low = INT_MAX, high = 0, houses = 0, bridges = 0, water = 0;
		for (TileIndex t : TileArea(TileXY(p.x1, p.y1), TileXY(p.x2, p.y2))) { low = std::min<int>(low, GetTileZ(t)); high = std::max<int>(high, GetTileMaxZ(t)); }
		for (TileIndex t : TileArea(TileXY(std::max(1, p.x1 - 8), std::max(1, p.y1 - 8)), TileXY(std::min<int>(Map::MaxX() - 1, p.x2 + 8), std::min<int>(Map::MaxY() - 1, p.y2 + 8)))) { houses += IsTileType(t, TileType::House); bridges += IsBridgeAbove(t); water += IsTileType(t, TileType::Water); }
		Debug(misc, 0, "SCENE below: station {} {} \\"{}\\" of company {}, level {}, at {}x{} {} by {}, {} squares, land {} to {}, near it {} houses, {} squares under bridges, {} of water", facility, road ? "road" : "rail", StrMakeValid(GetString(STR_STATION_NAME, st->index)), st->owner.base(), level, p.x1, p.y1, p.x2 - p.x1 + 1, p.y2 - p.y1 + 1, p.n, low, high, houses, bridges, water);
	}
	return true;
}
static bool ConStorm(std::span<std::string_view> argv)
{
''')
sub("src/console_cmds.cpp", '''	IConsole::CmdRegister("scene-list", ConSceneList);''', '''	IConsole::CmdRegister("scene-hole", ConSceneHole); IConsole::CmdRegister("scene-hole-at", ConSceneHoleAt); IConsole::CmdRegister("scene-hole-mid", ConSceneHoleMid); IConsole::CmdRegister("scene-places", ConScenePlaces); IConsole::CmdRegister("scene-plan", ConScenePlan); IConsole::CmdRegister("scene-hills", ConSceneHills); IConsole::CmdRegister("scene-cars", ConSceneCars); IConsole::CmdRegister("scene-dig", ConSceneDig); IConsole::CmdRegister("scene-ramps", ConSceneRamps); IConsole::CmdRegister("scene-dump", ConSceneDump); IConsole::CmdRegister("scene-tunnels", ConSceneTunnels); IConsole::CmdRegister("scene-portals", ConScenePortals); IConsole::CmdRegister("scene-tops", ConSceneTops); IConsole::CmdRegister("scene-ground", ConSceneGround); IConsole::CmdRegister("scene-water", ConSceneWater); IConsole::CmdRegister("scene-works", ConSceneWorks); IConsole::CmdRegister("scene-bridges", ConSceneBridges); IConsole::CmdRegister("scene-below-list", ConSceneBelowList);
	IConsole::CmdRegister("scene-list", ConSceneList);''')
# what nothing is drawn on is seen in pink: scene-ground ... gaps
sub("src/viewport.cpp", '''	ViewportAddKdtreeSigns(vdd, &vdd->dpi, false);

	DrawTextEffects(''', '''	extern bool _scene_gaps;
	if (_scene_gaps) for (int j = 0; j < UnScaleByZoom(vdd->dpi.height, vdd->dpi.zoom); j++) for (int i = 0; i < UnScaleByZoom(vdd->dpi.width, vdd->dpi.zoom); i++) BlitterFactory::GetCurrentBlitter()->SetPixel32(vdd->dpi.dst_ptr, i, j, PixelColour{0}, 0xFFFF00FF);
	ViewportAddKdtreeSigns(vdd, &vdd->dpi, false);

	DrawTextEffects(''')

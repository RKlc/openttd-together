#!/usr/bin/env python3
"""For tests only, never in a program that is handed out. After debug-windows.py. Usage: <this> <source folder> [undo]

Builds a scene piece by piece, for the company of the player, and says in the log what did not work. Every line begins with SCENE.
Console commands:
  scene-list <station|object|stop> [text]     every class of the graphics sets with its pieces: the numbers for the commands below
  scene-type <x> <y>                          rails are from now on of the kind that lies there; with one number, of that kind
  scene-station <class> <piece> <x> <y> <x|y> <tracks> <length> [station]      a piece of a railway station. The rails run along x or y. It joins the station with that number, or its neighbour; "new": a station of its own
  scene-stop <class> <piece> <x> <y> <x|y> <bus|truck> [station]               a road stop to drive through
  scene-rail <x> <y> <x|y|upper|lower|left|right> ...                          tracks on one tile
  scene-object <class> <piece> <x> <y> [view]
  scene-clear <x1> <y1> <x2> <y2>             tears down what stands there
  scene-land <x1> <y1> <x2> <y2> <height>     the corners there become so high, and the land around them slopes; without a height it says how high they are
  scene-trees <x1> <y1> <x2> <y2> <n> [<sum>]      trees on every n-th tile there, by chance; with a sum only where x + y is smaller
  scene-mouth <x> <y>                         a mouth on a slope, for rails below the ground
  scene-below <x1> <y1> <x2> <y2> <x|y|upper|lower|left|right> <level> [away]      rails below the ground, or away with them
  scene-below-depot <x> <y> <NE|SE|SW|NW> <level>
  scene-below-station <class> <piece> <x1> <y1> <x2> <y2> <x|y> <level> [station]
  scene-signal <x> <y> <x|y> <clicks> [level]           a path signal, above the ground or below it: one click for one direction, two for the other
  scene-depot <x> <y> <NE|SE|SW|NW>
  scene-train <x> <y> <station> <station> "<engine>" ["<wagon>" <number>]...      bought in the depot there by parts of their names, and sent on its way
  scene-halt <train> <x|y> <n>                the train with this number stops when its front passes this row of tiles
  scene-grass <x1> <y1> <x2> <y2>             bare earth there becomes thick grass
  scene-cut <level>                           the land is cut open at this level, without the frames around the stations; without a number it is whole again
  scene-lake <x1> <y1> <x2> <y2> [<sum>]      open sea there, with a shore around it; with a sum only where x + y is at least that
  scene-colour <0-15>                         the colour of the company
  scene-zone <x1> <y1> <x2> <y2> <0-2>        in the hot land: usual, desert or rainforest. Trees that are planted afterwards are those of the zone
  scene-hq <x> <y> <0-4>                      a headquarters of this size; more than one may stand
  scene-ship <text of its name> <x> <y> <0-7> [<sixteenths to the left> <and down>]     a ship of the original game, which stands there and looks in this direction
  scene-sheet <station|object> <class> <x> <y> [<wide> [<tracks> <length>]]      every piece of a class, along x and along y, each with a sign that says its number
  scene-ids <x1> <y1> <x2> <y2>               which station, class and piece lies on each tile there
  scene-name <town|station> <x> <y> "<name>"
  scene-good [money]                          a company that has done well for years, for pictures of windows with numbers
  scene-houses <x> <y> <from> <to>            houses by their numbers, ten in a row, each with a sign
  scene-classic [colour]                      houses, industries and stations out of the graphics sets become such of the original game in the same places, for a picture of the same world before; the world is spoilt for playing"""
import sys
undo = "undo" in sys.argv; root = sys.argv[1]
def sub(path, a, b):
    p = root + "/" + path; s = open(p, encoding="utf-8").read()
    if undo: a, b = b, a
    assert s.count(a) == 1, (path, s.count(a), a[:70]); open(p, "w", encoding="utf-8").write(s.replace(a, b))
sub("src/console_cmds.cpp", '''static bool ConStorm(std::span<std::string_view> argv)
{
''', '''/*SCENE*/
#include "newgrf_station.h"
#include "newgrf_object.h"
#include "newgrf_roadstop.h"
#include "station_cmd.h"
#include "station_map.h"
#include "station_base.h"
#include "rail_cmd.h"
#include "rail_map.h"
#include "object_cmd.h"
#include "landscape_cmd.h"
#include "signs_cmd.h"
#include "road_map.h"
#include "town_map.h"
#include "town.h"
#include "house.h"
#include "industry.h"
#include "industry_map.h"
#include "company_base.h"
#include "town_cmd.h"
#include "settings_type.h"
#include "train.h"
#include "roadveh.h"
#include "clear_map.h"
#include "core/backup_type.hpp"
static RailType _scene_type = INVALID_RAILTYPE;
static int SceneNumber(std::string_view s, int otherwise = 0) { return ParseInteger<int>(s).value_or(otherwise); }
static TileIndex SceneTile(std::string_view x, std::string_view y) { return TileXY(SceneNumber(x), SceneNumber(y)); }
static bool SceneSay(const CommandCost &res, std::string what)
{
	if (res.Failed()) Debug(misc, 0, "SCENE no: {}: {}", what, res.GetErrorMessage() == INVALID_STRING_ID ? std::string{"no reason given"} : StrMakeValid(GetString(res.GetErrorMessage())));
	else Debug(misc, 0, "SCENE done: {}", what);
	return res.Succeeded();
}
static StationID SceneJoin(std::span<std::string_view> argv, size_t at) { return argv.size() <= at ? StationID::Invalid() : argv[at] == "new" ? NEW_STATION : static_cast<StationID>(SceneNumber(argv[at])); }
/* Which numbers of tracks, or which lengths, a piece can have: 8 means more than seven. */
static std::string SceneSizes(uint8_t disallowed) { std::string s; for (int i = 0; i < 8; i++) if (!HasBit(disallowed, i)) s += fmt::format("{}", i + 1); return s; }
static int SceneSize(uint8_t disallowed, int wanted) { for (int i = wanted; i > 0; i--) if (!HasBit(disallowed, std::min(i, 8) - 1)) return i; for (int i = wanted; i < 9; i++) if (!HasBit(disallowed, std::min(i, 8) - 1)) return i; return wanted; }
static bool ConSceneList(std::span<std::string_view> argv)
{
	if (argv.size() < 2) return false;
	const std::string text{argv.size() > 2 ? argv[2] : std::string_view{}};
	auto all = [&](auto classes, std::string_view kind) {
		uint c = 0;
		for (const auto &cls : classes) {
			const std::string name = StrMakeValid(GetString(cls.name)); uint i = 0;
			if (text.empty() || StrContainsIgnoreCase(name, text)) {
				Debug(misc, 0, "SCENE {} class {} \\"{}\\", {} pieces", kind, c, name, cls.GetSpecCount());
				for (const auto *spec : cls.Specs()) {
					std::string sizes;
					if constexpr (std::is_same_v<std::remove_cvref_t<decltype(*spec)>, StationSpec>) if (spec != nullptr) sizes = fmt::format(", tracks {}, length {}", SceneSizes(spec->disallowed_platforms), SceneSizes(spec->disallowed_lengths));
					Debug(misc, 0, "SCENE   {} {} \\"{}\\"{}", c, i, spec == nullptr ? std::string{"of the game"} : StrMakeValid(GetString(spec->name)), sizes); i++;
				}
			}
			c++;
		}
	};
	if (argv[1] == "station") all(StationClass::Classes(), "station");
	if (argv[1] == "object") all(ObjectClass::Classes(), "object");
	if (argv[1] == "stop") all(RoadStopClass::Classes(), "stop");
	return true;
}
static bool ConSceneType(std::span<std::string_view> argv)
{
	if (argv.size() < 2) return false;
	_scene_type = argv.size() == 2 ? static_cast<RailType>(SceneNumber(argv[1])) : GetTileRailType(SceneTile(argv[1], argv[2])); Debug(misc, 0, "SCENE rails of the kind {}", to_underlying(_scene_type)); return true;
}
static bool SceneStation(uint cls, uint piece, TileIndex tile, bool along_y, uint tracks, uint length, StationID join)
{
	AutoRestoreBackup<CompanyID> as(_current_company, _local_company);
	return SceneSay(Command<Commands::BuildRailStation>::Do(DoCommandFlag::Execute, tile, _scene_type, along_y ? Axis::Y : Axis::X, tracks, length, static_cast<StationClassID>(cls), piece, join, join == NEW_STATION),
			fmt::format("station piece {} {} at {}x{}, {} by {}", cls, piece, TileX(tile), TileY(tile), tracks, length));
}
static bool ConSceneStation(std::span<std::string_view> argv)
{
	if (argv.size() < 8) return false;
	SceneStation(SceneNumber(argv[1]), SceneNumber(argv[2]), SceneTile(argv[3], argv[4]), argv[5] == "y", SceneNumber(argv[6]), SceneNumber(argv[7]), SceneJoin(argv, 8)); return true;
}
static bool ConSceneStop(std::span<std::string_view> argv)
{
	if (argv.size() < 7) return false;
	AutoRestoreBackup<CompanyID> as(_current_company, _local_company);
	const TileIndex tile = SceneTile(argv[3], argv[4]);
	SceneSay(Command<Commands::BuildRoadStop>::Do(DoCommandFlag::Execute, tile, 1, 1, argv[6] == "truck" ? RoadStopType::Truck : RoadStopType::Bus, true, argv[5] == "y" ? DiagDirection::SE : DiagDirection::SW,
			IsNormalRoadTile(tile) ? GetRoadTypeRoad(tile) : INVALID_ROADTYPE, static_cast<RoadStopClassID>(SceneNumber(argv[1])), SceneNumber(argv[2]), SceneJoin(argv, 7), argv.size() > 7 && argv[7] == "new"), fmt::format("road stop at {}x{}", TileX(tile), TileY(tile)));
	return true;
}
static bool ConSceneRail(std::span<std::string_view> argv)
{
	if (argv.size() < 4) return false;
	static const std::array<std::string_view, 6> names{"x", "y", "upper", "lower", "left", "right"};
	AutoRestoreBackup<CompanyID> as(_current_company, _local_company);
	const TileIndex tile = SceneTile(argv[1], argv[2]);
	for (size_t i = 3; i < argv.size(); i++) for (size_t k = 0; k < names.size(); k++) if (names[k] == argv[i]) {
		SceneSay(Command<Commands::BuildRail>::Do(DoCommandFlag::Execute, tile, _scene_type, static_cast<Track>(k), BuildRailTrackFlags{}), fmt::format("track {} at {}x{}", argv[i], TileX(tile), TileY(tile)));
	}
	return true;
}
static bool ConSceneObject(std::span<std::string_view> argv)
{
	if (argv.size() < 5) return false;
	AutoRestoreBackup<CompanyID> as(_current_company, _local_company);
	const ObjectClass *cls = ObjectClass::Get(static_cast<ObjectClassID>(SceneNumber(argv[1])));
	const ObjectSpec *spec = cls == nullptr ? nullptr : cls->GetSpec(SceneNumber(argv[2]));
	if (spec == nullptr) { Debug(misc, 0, "SCENE no such object"); return true; }
	SceneSay(Command<Commands::BuildObject>::Do(DoCommandFlag::Execute, SceneTile(argv[3], argv[4]), static_cast<ObjectType>(spec->Index()), argv.size() > 5 ? SceneNumber(argv[5]) : 0), fmt::format("object {} {} at {}x{}", argv[1], argv[2], argv[3], argv[4]));
	return true;
}
static bool ConSceneClear(std::span<std::string_view> argv)
{
	if (argv.size() < 5) return false;
	AutoRestoreBackup<CompanyID> as(_current_company, _local_company);
	for (TileIndex t : TileArea(SceneTile(argv[1], argv[2]), SceneTile(argv[3], argv[4]))) SceneSay(Command<Commands::LandscapeClear>::Do(DoCommandFlag::Execute, t), fmt::format("cleared {}x{}", TileX(t), TileY(t)));
	return true;
}
static bool ConSceneSheet(std::span<std::string_view> argv)
{
	if (argv.size() < 5) return false;
	const int x0 = SceneNumber(argv[3]), y0 = SceneNumber(argv[4]), wide = argv.size() > 5 ? SceneNumber(argv[5]) : 8, tracks = argv.size() > 6 ? SceneNumber(argv[6]) : 1, length = argv.size() > 7 ? SceneNumber(argv[7]) : 1, step = std::max(tracks, length) + 1;
	const uint cls = SceneNumber(argv[2]);
	auto sign = [&](TileIndex t, uint i) { AutoRestoreBackup<CompanyID> as(_current_company, _local_company); Command<Commands::PlaceSign>::Do(DoCommandFlag::Execute, t, fmt::format("{}", i)); };
	if (argv[1] == "station") {
		const auto &c = StationClass::Classes()[cls];
		for (uint i = 0; i < c.GetSpecCount(); i++) {
			const TileIndex t = TileXY(x0 + (i % wide) * 2 * step, y0 + (i / wide) * step);
			const StationSpec *s = c.GetSpec(i); const int n = s == nullptr ? tracks : SceneSize(s->disallowed_platforms, tracks), l = s == nullptr ? length : SceneSize(s->disallowed_lengths, length);
			SceneStation(cls, i, t, false, n, l, NEW_STATION); SceneStation(cls, i, TileAddXY(t, step, 0), true, n, l, NEW_STATION); sign(t, i);
		}
	} else {
		const auto &c = ObjectClass::Classes()[cls];
		for (uint i = 0; i < c.GetSpecCount(); i++) {
			const TileIndex t = TileXY(x0 + (i % wide) * 4, y0 + (i / wide) * 4); if (c.GetSpec(i) == nullptr) continue;
			AutoRestoreBackup<CompanyID> as(_current_company, _local_company);
			SceneSay(Command<Commands::BuildObject>::Do(DoCommandFlag::Execute, t, static_cast<ObjectType>(c.GetSpec(i)->Index()), 0), fmt::format("object {} {}", cls, i)); sign(t, i);
		}
	}
	return true;
}
static bool ConSceneIds(std::span<std::string_view> argv)
{
	if (argv.size() < 5) return false;
	for (TileIndex t : TileArea(SceneTile(argv[1], argv[2]), SceneTile(argv[3], argv[4]))) if (IsTileType(t, TileType::Station)) {
		const StationSpec *s = HasStationRail(t) ? GetStationSpec(t) : nullptr;
		Debug(misc, 0, "SCENE {}x{}: station {}, class {}, piece \\"{}\\"", TileX(t), TileY(t), GetStationIndex(t), s == nullptr ? -1 : static_cast<int>(s->class_index.base()), s == nullptr ? std::string{"of the game"} : StrMakeValid(GetString(s->name)));
	}
	return true;
}
static bool ConSceneName(std::span<std::string_view> argv)
{
	if (argv.size() < 4) return false;
	const TileIndex t = SceneTile(argv[2], argv[3]); const std::string name{argv.size() > 4 ? argv[4] : std::string_view{}};
	AutoRestoreBackup<CompanyID> as(_current_company, argv[1] == "town" ? CompanyID{OWNER_DEITY} : _local_company);
	if (argv[1] == "town") { if (Town *n = ClosestTownFromTile(t, UINT_MAX); n != nullptr) SceneSay(Command<Commands::RenameTown>::Do(DoCommandFlag::Execute, n->index, name), "name of a town"); }
	if (argv[1] == "station" && IsTileType(t, TileType::Station)) SceneSay(Command<Commands::RenameStation>::Do(DoCommandFlag::Execute, GetStationIndex(t), true, name), "name of a station");
	return true;
}
/* A company that has done well for years: for pictures only. */
static bool ConSceneGood(std::span<std::string_view> argv)
{
	for (Vehicle *v : Vehicle::Iterate()) if (v->IsPrimaryVehicle()) {
		const int64_t r = (v->index.base() * 7919 + 311) % 1000; v->profit_last_year = (38000 + r * 131) * 256; v->profit_this_year = (19000 + r * 77) * 256;
	}
	for (Company *c : Company::Iterate()) {
		c->money = argv.size() > 1 ? SceneNumber(argv[1]) : 24681500; c->current_loan = 0; int64_t at = 612000;
		for (int i = static_cast<int>(c->old_economy.size()) - 1; i >= 0; i--) {
			CompanyEconomyEntry &e = c->old_economy[i]; const int64_t wave = ((i * 37) % 11 - 5) * at / 90; e.income = at + wave; e.expenses = -(at * 42 / 100 + wave / 3); e.company_value = at * 21; e.performance_history = std::min<int32_t>(960, 410 + (static_cast<int>(c->old_economy.size()) - i) * 24);
			for (auto &d : e.delivered_cargo) d = 0; e.delivered_cargo[0] = static_cast<uint32_t>(at / 160); e.delivered_cargo[1] = static_cast<uint32_t>(at / 420); at += at / 13;
		}
		c->num_valid_stat_ent = static_cast<uint8_t>(c->old_economy.size()); c->cur_economy.income = at / 2; c->cur_economy.expenses = -at / 5; c->cur_economy.company_value = at * 22;
	}
	_settings_game.difficulty.infinite_money = false; MarkWholeScreenDirty(); return true;
}
static bool ConSceneHouses(std::span<std::string_view> argv)
{
	if (argv.size() < 5) return false;
	const int x0 = SceneNumber(argv[1]), y0 = SceneNumber(argv[2]); uint n = 0;
	for (int i = SceneNumber(argv[3]); i <= SceneNumber(argv[4]); i++, n++) {
		const TileIndex t = TileXY(x0 + (n % 10) * 2, y0 + (n / 10) * 3); AutoRestoreBackup<CompanyID> as(_current_company, _local_company);
		if (!IsTileType(t, TileType::Clear)) Command<Commands::LandscapeClear>::Do(DoCommandFlag::Execute, t);
		if (!IsTileType(t, TileType::Clear)) continue;
		MakeHouseTile(t, (*Town::Iterate().begin())->index, 0, TOWN_HOUSE_COMPLETED, static_cast<HouseID>(i), 0, false); Command<Commands::PlaceSign>::Do(DoCommandFlag::Execute, t, fmt::format("{}", i));
	}
	return true;
}
static bool ConSceneClassic(std::span<std::string_view> argv)
{
	/* The houses of the temperate climate that stand on one tile, by how many people live in them. */
	static const std::vector<HouseID> high{0, 4, 28, 30, 13, 0, 28}, middle{1, 27, 29, 14, 19, 16, 13, 31, 39}, low{2, 6, 24, 25, 26, 6, 25, 26, 15};
	std::vector<std::pair<TileIndex, HouseID>> norths; uint houses = 0, works = 0;
	for (TileIndex t{0}; t < Map::Size(); ++t) if (IsTileType(t, TileType::House) && GetHouseType(t) >= NEW_HOUSE_OFFSET) { HouseID h = GetHouseType(t); if (GetHouseNorthPart(h) == TileDiffXY(0, 0)) norths.emplace_back(t, h); }
	for (auto [t, h] : norths) {
		const HouseSpec *hs = HouseSpec::Get(h); const uint people = hs->population, pick = (TileX(t) * 7 + TileY(t) * 13 + (TileX(t) * TileY(t)) % 11);
		auto single = [&](TileIndex at, uint n, uint i) { const auto &from = n >= 130 ? high : n >= 45 ? middle : low; SetHouseType(at, from[(pick + i) % from.size()]); };
		const bool two_x = hs->building_flags.Any(BUILDING_2_TILES_X), two_y = hs->building_flags.Any(BUILDING_2_TILES_Y);
		if (two_x && two_y && people < 300) {
			const HouseID big = people < 90 ? 32 : 40;
			SetHouseType(t, big); SetHouseType(TileAddXY(t, 0, 1), big + 1); SetHouseType(TileAddXY(t, 1, 0), big + 2); SetHouseType(TileAddXY(t, 1, 1), big + 3);
		} else if (two_y && !two_x) {
			SetHouseType(t, 7); SetHouseType(TileAddXY(t, 0, 1), 8);
		} else {
			const uint n = people / (two_x && two_y ? 2 : two_x ? 2 : 1);
			single(t, n, 0); if (two_x) single(TileAddXY(t, 1, 0), n, 1); if (two_y) single(TileAddXY(t, 0, 1), n, 2); if (two_x && two_y) single(TileAddXY(t, 1, 1), n, 3);
		}
		houses++;
	}
	for (const Industry *i : Industry::Iterate()) {
		static const std::array<std::array<uint8_t, 4>, 3> looks{{{39, 40, 41, 42}, {43, 44, 45, 46}, {37, 36, 33, 34}}};
		const std::string name = StrMakeValid(GetString(GetIndustrySpec(i->type)->name)); const uint look = StrContainsIgnoreCase(name, "farm") || StrContainsIgnoreCase(name, "ranch") ? 2 : i->index.base() % 2;
		for (TileIndex t : i->location) if (IsTileType(t, TileType::Industry) && GetIndustryIndex(t) == i->index) SetIndustryGfx(t, looks[look][((TileX(t) - TileX(i->location.tile)) % 2) * 2 + (TileY(t) - TileY(i->location.tile)) % 2]);
		Debug(misc, 0, "SCENE industry {} at {}x{}, {} by {}", name, TileX(i->location.tile), TileY(i->location.tile), i->location.w, i->location.h); works++;
	}
	for (TileIndex t{0}; t < Map::Size(); ++t) if (IsTileType(t, TileType::Station) && HasStationRail(t) && IsCustomStationSpecIndex(t)) {
		if (IsStationTileBlocked(t)) { DoClearSquare(t); continue; }
		SetCustomStationSpecIndex(t, 0); const uint part = GetRailStationAxis(t) == Axis::X ? TileX(t) : TileY(t);
		SetStationGfx(t, (GetRailStationAxis(t) == Axis::X ? 0 : 1) + (part % 4 == 0 ? 0 : ((GetRailStationAxis(t) == Axis::X ? TileY(t) : TileX(t)) % 2 == 0 ? 4 : 6)));
	}
	/* Trains and road vehicles are cut anew: the parts of the original game are eight long and have no joints. The ones that are too many are hidden. */
	for (Vehicle *front : Vehicle::Iterate()) {
		if (front->Previous() != nullptr || (front->type != VehicleType::Train && front->type != VehicleType::Road)) continue;
		struct Part { double at; int x, y, z; Direction way; }; std::vector<Part> line; double at = 0;
		auto length = [](const Vehicle *v) -> int { return v->type == VehicleType::Train ? Train::From(v)->gcache.cached_veh_length : RoadVehicle::From(v)->gcache.cached_veh_length; };
		for (const Vehicle *v = front; v != nullptr; v = v->Next()) { line.push_back({at + length(v) / 2.0, v->x_pos, v->y_pos, v->z_pos, v->direction}); at += length(v); }
		const uint wanted = std::max(1, static_cast<int>(at / 8)); uint n = 0; const bool steam = front->type == VehicleType::Train && front->index.base() % 3 == 0; const uint8_t wagon = std::array<uint8_t, 3>{33, 34, 38}[front->index.base() % 3];
		for (Vehicle *v = front; v != nullptr; v = v->Next(), n++) {
			if (front->type == VehicleType::Train) v->spritenum = n == 0 ? (steam ? 1 : 20) : wagon; else if (!RoadTypeIsTram(RoadVehicle::From(v)->roadtype)) v->spritenum = std::array<uint8_t, 4>{39, 37, 35, 40}[front->index.base() % 4];
			if (n >= wanted) { v->vehstatus.Set(VehState::Hidden); continue; }
			const double s = 4 + 8.0 * n; size_t k = 1; while (k + 1 < line.size() && line[k].at < s) k++;
			if (line.size() < 2) continue;
			const Part &p = line[k - 1], &q = line[k]; const double f = q.at > p.at ? std::clamp((s - p.at) / (q.at - p.at), -1.0, 2.0) : 0;
			v->x_pos = p.x + static_cast<int>(std::lround((q.x - p.x) * f)); v->y_pos = p.y + static_cast<int>(std::lround((q.y - p.y) * f)); v->z_pos = f < 0.5 ? p.z : q.z; v->direction = f < 0.5 ? p.way : q.way;
		}
	}
	for (TileIndex t{0}; t < Map::Size(); ++t) if (IsTileType(t, TileType::Clear) && IsClearGround(t, ClearGround::Grass)) SetClearGroundDensity(t, ClearGround::Grass, 3);
	if (argv.size() > 1) for (Company *c : Company::Iterate()) { c->colour = static_cast<Colours>(SceneNumber(argv[1])); for (auto &l : c->livery) { l.colour1 = c->colour; l.colour2 = c->colour; } }
	Debug(misc, 0, "SCENE classic: {} houses, {} industries", houses, works); MarkWholeScreenDirty();
	return true;
}
/* ---- the land, and what lies below it */
#include "terraform_cmd.h"
#include "tree_cmd.h"
#include "tree_map.h"
#include "tunnelbridge_cmd.h"
#include "underground_rail.h"
#include "vehicle_cmd.h"
#include "train_cmd.h"
#include "order_cmd.h"
#include "engine_base.h"
#include "engine_func.h"
static const DoCommandFlags _scene_go{DoCommandFlag::Execute};
static Track SceneTrack(std::string_view s) { static const std::array<std::string_view, 6> names{"x", "y", "upper", "lower", "left", "right"}; for (size_t k = 0; k < names.size(); k++) if (names[k] == s) return static_cast<Track>(k); return TRACK_X; }
static bool ConSceneLand(std::span<std::string_view> argv)
{
	if (argv.size() < 5) return false;
	AutoRestoreBackup<CompanyID> as(_current_company, _local_company);
	Company *c = Company::Get(_local_company); c->money = 100000000000LL; c->terraform_limit = c->clear_limit = c->tree_limit = 0x7FFFFFFF;
	uint low = UINT_MAX, high = 0, left = 0;
	for (TileIndex t : TileArea(SceneTile(argv[1], argv[2]), SceneTile(argv[3], argv[4]))) {
		if (argv.size() > 5) {
			const uint want = SceneNumber(argv[5]);
			while (TileHeight(t) != want) if (Command<Commands::TerraformLand>::Do(DoCommandFlags{DoCommandFlag::Execute, DoCommandFlag::Auto}, t, SLOPE_N, TileHeight(t) < want).Failed()) { left++; break; }
		}
		low = std::min(low, TileHeight(t)); high = std::max(high, TileHeight(t));
	}
	Debug(misc, 0, "SCENE land from {} to {} high, {} corners would not move", low, high, left); return true;
}
static bool ConSceneTrees(std::span<std::string_view> argv)
{
	if (argv.size() < 6) return false;
	AutoRestoreBackup<CompanyID> as(_current_company, _local_company); uint n = 0; uint32_t dice = 12345;
	for (TileIndex t : TileArea(SceneTile(argv[1], argv[2]), SceneTile(argv[3], argv[4]))) {
		if (argv.size() > 6 && static_cast<int>(TileX(t) + TileY(t)) >= SceneNumber(argv[6])) continue;
		dice = dice * 1103515245 + 12345; if ((dice >> 16) % std::max(1, SceneNumber(argv[5])) != 0 || !IsTileType(t, TileType::Clear)) continue;
		for (uint k = 0; k < 1 + (dice >> 24) % 3; k++) if (Command<Commands::PlantTree>::Do(_scene_go, t, t, TREE_INVALID, 1, false).Succeeded()) n++;
	}
	Debug(misc, 0, "SCENE {} trees", n); return true;
}
static bool ConSceneMouth(std::span<std::string_view> argv)
{
	if (argv.size() < 3) return false;
	AutoRestoreBackup<CompanyID> as(_current_company, _local_company);
	SceneSay(Command<Commands::UndergroundPortal>::Do(_scene_go, SceneTile(argv[1], argv[2]), static_cast<uint8_t>(_scene_type), INT16_MIN), fmt::format("mouth at {}x{}", argv[1], argv[2])); return true;
}
static bool ConSceneBelow(std::span<std::string_view> argv)
{
	if (argv.size() < 7) return false;
	AutoRestoreBackup<CompanyID> as(_current_company, _local_company);
	SceneSay(Command<Commands::BuriedTrack>::Do(_scene_go, SceneTile(argv[3], argv[4]), SceneTile(argv[1], argv[2]), static_cast<uint8_t>(_scene_type), static_cast<uint8_t>(SceneTrack(argv[5])), static_cast<int16_t>(SceneNumber(argv[6])), argv.size() > 7),
			fmt::format("below the ground {} from {}x{} to {}x{}", argv[5], argv[1], argv[2], argv[3], argv[4])); return true;
}
static bool ConSceneBelowStation(std::span<std::string_view> argv)
{
	if (argv.size() < 9) return false;
	AutoRestoreBackup<CompanyID> as(_current_company, _local_company); const StationID join = SceneJoin(argv, 9);
	SceneSay(Command<Commands::BuriedFacility>::Do(_scene_go, SceneTile(argv[3], argv[4]), SceneTile(argv[5], argv[6]), static_cast<int16_t>(SceneNumber(argv[8])), argv[7] == "y" ? Axis::Y : Axis::X, static_cast<StationClassID>(SceneNumber(argv[1])), static_cast<uint16_t>(SceneNumber(argv[2])),
			_scene_type, join, join == NEW_STATION, INVALID_TRACK), fmt::format("station below the ground, piece {} {} at {}x{}", argv[1], argv[2], argv[3], argv[4]));
	for (const Station *st : Station::Iterate()) if (st->buried_levels.contains(static_cast<int16_t>(SceneNumber(argv[8])))) Debug(misc, 0, "SCENE station {} has something at this level", st->index);
	return true;
}
static bool ConSceneSignal(std::span<std::string_view> argv)
{
	if (argv.size() < 5) return false;
	AutoRestoreBackup<CompanyID> as(_current_company, _local_company); const TileIndex tile = SceneTile(argv[1], argv[2]); const Track track = SceneTrack(argv[3]);
	for (int i = SceneNumber(argv[4]); i > 0; i--) {
		if (argv.size() > 5) SceneSay(Command<Commands::BuriedSignal>::Do(_scene_go, tile, tile, static_cast<int16_t>(SceneNumber(argv[5])), track, to_underlying(SignalType::PathOneWay), to_underlying(SignalVariant::Electric), 1, false, 0, false, SignalDragFlags{}), fmt::format("signal below the ground at {}x{}", argv[1], argv[2]));
		else SceneSay(Command<Commands::BuildSignal>::Do(_scene_go, tile, track, SignalType::PathOneWay, SignalVariant::Electric, 0, 1, BuildSignalFlags{}, SignalCycleGroups{}, 0, 0), fmt::format("signal at {}x{}", argv[1], argv[2]));
	}
	return true;
}
static bool ConSceneDepot(std::span<std::string_view> argv)
{
	if (argv.size() < 4) return false;
	AutoRestoreBackup<CompanyID> as(_current_company, _local_company);
	const DiagDirection way = argv[3] == "NE" ? DiagDirection::NE : argv[3] == "SE" ? DiagDirection::SE : argv[3] == "SW" ? DiagDirection::SW : DiagDirection::NW;
	if (argv.size() > 4) { SceneSay(Command<Commands::BuildBuriedRailDepot>::Do(_scene_go, SceneTile(argv[1], argv[2]), static_cast<int16_t>(SceneNumber(argv[4])), _scene_type, way, DepotDesign::Track), fmt::format("depot below the ground at {}x{}", argv[1], argv[2])); return true; }
	SceneSay(Command<Commands::BuildRailDepot>::Do(_scene_go, SceneTile(argv[1], argv[2]), _scene_type, way, DepotDesign::Track, BuildRailDepotFlags::None), fmt::format("depot at {}x{}", argv[1], argv[2])); return true;
}
static Train *SceneBuy(TileIndex depot, std::string_view name)
{
	std::set<VehicleID> had; for (const Train *t : Train::Iterate()) had.insert(t->index);
	for (const Engine *e : Engine::IterateType(VehicleType::Train)) {
		if (!IsEngineBuildable(e->index, VehicleType::Train, _local_company) || StrMakeValid(GetString(STR_ENGINE_NAME, e->index)).find(name) == std::string::npos) continue;
		if (Command<Commands::BuildVehicle>::Do(_scene_go, depot, e->index, false, INVALID_CARGO, ClientID{}).Failed()) continue;
		for (Train *t : Train::Iterate()) if (t->First() == t && t->tile == depot && !had.contains(t->index)) return t;
	}
	Debug(misc, 0, "SCENE no: vehicle {}", name); return nullptr;
}
static bool ConSceneTrain(std::span<std::string_view> argv)
{
	if (argv.size() < 6) return false;
	AutoRestoreBackup<CompanyID> as(_current_company, _local_company); const TileIndex depot = SceneTile(argv[1], argv[2]);
	Train *t = SceneBuy(depot, argv[5]); if (t == nullptr) return true;
	for (size_t i = 6; i + 1 < argv.size(); i += 2) for (int k = SceneNumber(argv[i + 1]); k > 0; k--) {
		Train *w = SceneBuy(depot, argv[i]); if (w == nullptr) break;
		if (Command<Commands::MoveRailVehicle>::Do(_scene_go, w->index, t->First()->Last()->index, MoveRailVehicleFlags::MoveChain).Failed()) Debug(misc, 0, "SCENE no: wagon {}", argv[i]);
	}
	VehicleOrderID n{0}; for (int id : {SceneNumber(argv[3]), SceneNumber(argv[4])}) { Order o; o.MakeGoToStation(static_cast<StationID>(id)); if (CmdInsertOrder(_scene_go, InsertOrderCmdData(t->index, n, o)).Failed()) Debug(misc, 0, "SCENE no: order"); ++n; }
	SceneSay(Command<Commands::StartStopVehicle>::Do(_scene_go, t->index, false), fmt::format("train {}, {}/16 tiles long", t->unitnumber, t->gcache.cached_total_length)); t->force_proceed = TFP_SIGNAL; return true;      // out of the depot, although another one stands on the same line
}
struct SceneHalt { bool along_y; int at, side; };
static std::map<UnitID, SceneHalt> _scene_halts;      // number of a train -> where it is to stop, and on which side of it the train has been so far
void SceneTick()
{
	if (_scene_halts.empty()) return;
	for (Train *t : Train::Iterate()) {
		if (t->First() != t || !t->IsFrontEngine() || t->owner != _local_company) continue;
		auto it = _scene_halts.find(t->unitnumber); if (it == _scene_halts.end()) continue;
		const int side = (it->second.along_y ? t->y_pos : t->x_pos) < it->second.at ? -1 : 1; if (it->second.side == 0) it->second.side = side;
		if (side == it->second.side) continue;
		t->vehstatus.Set(VehState::Stopped); t->cur_speed = 0; Debug(misc, 0, "SCENE train {} stands at {}x{}", t->unitnumber, t->x_pos / 16, t->y_pos / 16); _scene_halts.erase(it);
	}
}
static bool ConSceneHalt(std::span<std::string_view> argv) { if (argv.size() < 4) return false; _scene_halts[static_cast<UnitID>(SceneNumber(argv[1]))] = {argv[2] == "y", SceneNumber(argv[3]) * 16 + 8, 0}; return true; }
static bool ConSceneGrass(std::span<std::string_view> argv)
{
	if (argv.size() < 5) return false;
	for (TileIndex t : TileArea(SceneTile(argv[1], argv[2]), SceneTile(argv[3], argv[4]))) if (IsTileType(t, TileType::Clear)) { MakeClear(t, ClearGround::Grass, 3); MarkTileDirtyByTile(t); } else if (IsTileType(t, TileType::Trees)) { SetTreeGroundDensity(t, TreeGround::Grass, 3); MarkTileDirtyByTile(t); } else if (IsTileType(t, TileType::Railway) && IsPlainRailTile(t)) { SetRailGroundType(t, RailGroundType::Grass); MarkTileDirtyByTile(t); }
	return true;
}
#include "water_map.h"
#include "ship.h"
#include "object_map.h"
#include "object_base.h"
static bool ConSceneLake(std::span<std::string_view> argv)
{
	if (argv.size() < 5) return false;
	const int x1 = SceneNumber(argv[1]), y1 = SceneNumber(argv[2]), x2 = SceneNumber(argv[3]), y2 = SceneNumber(argv[4]);
	AutoRestoreBackup<CompanyID> as(_current_company, _local_company);
	const uint sum = argv.size() > 5 ? SceneNumber(argv[5]) : 0;
	for (TileIndex t : TileArea(TileXY(x1, y1), TileXY(x2 + 1, y2 + 1))) while (TileHeight(t) > 0 && TileX(t) + TileY(t) >= sum) if (Command<Commands::TerraformLand>::Do(DoCommandFlags{DoCommandFlag::Execute, DoCommandFlag::Auto}, t, SLOPE_N, false).Failed()) break;
	for (TileIndex t : TileArea(TileXY(x1 - 1, y1 - 1), TileXY(x2 + 1, y2 + 1))) {
		if (!IsTileType(t, TileType::Clear) && !IsTileType(t, TileType::Trees)) continue;
		if (GetTileMaxZ(t) == 0) MakeSea(t); else if (GetTileZ(t) == 0) MakeShore(t);
		MarkTileDirtyByTile(t);
	}
	return true;
}
static bool ConSceneColour(std::span<std::string_view> argv)
{
	if (argv.size() < 2) return false;
	Company *c = Company::Get(_local_company); c->colour = _company_colours[_local_company] = static_cast<Colours>(SceneNumber(argv[1])); for (auto &l : c->livery) l.colour1 = l.colour2 = c->colour;
	MarkWholeScreenDirty(); return true;
}
static bool ConSceneZone(std::span<std::string_view> argv)
{
	if (argv.size() < 6) return false;
	for (TileIndex t : TileArea(SceneTile(argv[1], argv[2]), SceneTile(argv[3], argv[4]))) SetTropicZone(t, static_cast<TropicZone>(SceneNumber(argv[5])));
	return true;
}
static bool ConSceneHq(std::span<std::string_view> argv)
{
	if (argv.size() < 4) return false;
	AutoRestoreBackup<CompanyID> as(_current_company, _local_company); const TileIndex tile = SceneTile(argv[1], argv[2]);
	Company::Get(_local_company)->location_of_HQ = INVALID_TILE;      // the one before stays
	if (!SceneSay(Command<Commands::BuildObject>::Do(_scene_go, tile, OBJECT_HQ, 0), fmt::format("headquarters at {}x{}", argv[1], argv[2]))) return true;
	for (uint i = 0; i < 4; i++) SetAnimationFrame(TileAddXY(tile, i % 2, i / 2), SceneNumber(argv[3]));
	return true;
}
static bool ConSceneShip(std::span<std::string_view> argv)
{
	if (argv.size() < 5) return false;
	for (const Engine *e : Engine::IterateType(VehicleType::Ship)) {
		if (e->GetGRF() != nullptr || StrMakeValid(GetString(STR_ENGINE_NAME, e->index)).find(argv[1]) == std::string::npos) continue;
		Ship *v = Ship::Create(); v->owner = _local_company; v->engine_type = e->index; v->spritenum = e->original_image_index; v->direction = v->rotation = static_cast<Direction>(SceneNumber(argv[4]));
		v->x_pos = SceneNumber(argv[2]) * 16 + (argv.size() > 5 ? SceneNumber(argv[5]) : 8); v->y_pos = SceneNumber(argv[3]) * 16 + (argv.size() > 6 ? SceneNumber(argv[6]) : 8); v->z_pos = 0; v->tile = TileVirtXY(v->x_pos, v->y_pos); v->state = TRACK_BIT_X;
		v->UpdateDeltaXY(); v->vehstatus = {VehState::Stopped, VehState::DefaultPalette}; v->cargo_type = e->GetDefaultCargoType(); v->cargo_cap = e->VehInfo<ShipVehicleInfo>().capacity; v->last_station_visited = v->last_loading_station = StationID::Invalid();
		v->reliability = e->reliability; v->max_age = e->GetLifeLengthInDays(); v->build_year = CalTime::CurYear(); v->sprite_seq.Set(SPR_IMG_QUERY); v->acceleration = 1;
		v->UpdateCache(); v->InvalidateNewGRFCacheOfChain(); v->UpdateIsDrawn(); v->UpdatePositionAndViewport(); v->UpdateViewport(true, true); Debug(misc, 0, "SCENE done: ship {}", argv[1]); return true;
	}
	Debug(misc, 0, "SCENE no: ship {}", argv[1]); return true;
}
bool _scene_plain = false;
static bool ConSceneCut(std::span<std::string_view> argv) { _scene_plain = argv.size() > 1; SetUndergroundRailView(argv.size() > 1, argv.size() > 1 ? SceneNumber(argv[1]) : _rail_slice_level); MarkWholeScreenDirty(); return true; }
static bool ConStorm(std::span<std::string_view> argv)
{
''')
sub("src/console_cmds.cpp", '''	IConsole::CmdRegister("scrollto",                ConScrollToTile);
''', '''	IConsole::CmdRegister("scrollto",                ConScrollToTile);
	IConsole::CmdRegister("scene-list", ConSceneList); IConsole::CmdRegister("scene-type", ConSceneType); IConsole::CmdRegister("scene-station", ConSceneStation); IConsole::CmdRegister("scene-stop", ConSceneStop);
	IConsole::CmdRegister("scene-rail", ConSceneRail); IConsole::CmdRegister("scene-object", ConSceneObject); IConsole::CmdRegister("scene-clear", ConSceneClear); IConsole::CmdRegister("scene-sheet", ConSceneSheet); IConsole::CmdRegister("scene-ids", ConSceneIds); IConsole::CmdRegister("scene-classic", ConSceneClassic); IConsole::CmdRegister("scene-houses", ConSceneHouses); IConsole::CmdRegister("scene-name", ConSceneName); IConsole::CmdRegister("scene-good", ConSceneGood);
	IConsole::CmdRegister("scene-land", ConSceneLand); IConsole::CmdRegister("scene-trees", ConSceneTrees); IConsole::CmdRegister("scene-mouth", ConSceneMouth); IConsole::CmdRegister("scene-below", ConSceneBelow); IConsole::CmdRegister("scene-below-station", ConSceneBelowStation);
	IConsole::CmdRegister("scene-signal", ConSceneSignal); IConsole::CmdRegister("scene-depot", ConSceneDepot); IConsole::CmdRegister("scene-below-depot", ConSceneDepot); IConsole::CmdRegister("scene-train", ConSceneTrain); IConsole::CmdRegister("scene-cut", ConSceneCut); IConsole::CmdRegister("scene-halt", ConSceneHalt); IConsole::CmdRegister("scene-grass", ConSceneGrass);
	IConsole::CmdRegister("scene-lake", ConSceneLake); IConsole::CmdRegister("scene-hq", ConSceneHq); IConsole::CmdRegister("scene-ship", ConSceneShip); IConsole::CmdRegister("scene-colour", ConSceneColour); IConsole::CmdRegister("scene-zone", ConSceneZone);
''')
sub("src/vehicle.cpp", '''	RVTransportSetVehicleTick(false);
	_vehicles_to_pay_repair.clear();
''', '''	RVTransportSetVehicleTick(false);
	_vehicles_to_pay_repair.clear();
	extern void SceneTick();
	SceneTick();
''')
sub("src/viewport.cpp", '''	if (below && (!HasExcavation() || _thd.place_mode != HT_NONE)) {
		/* Only frame stations on the slice and its immediate neighbours: a station
''', '''	extern bool _scene_plain;
	if (below && !_scene_plain && (!HasExcavation() || _thd.place_mode != HT_NONE)) {
		/* Only frame stations on the slice and its immediate neighbours: a station
''')

/*
 * This file is part of OpenTTD.
 * OpenTTD is free software; you can redistribute it and/or modify it under the terms of the GNU General Public License as published by the Free Software Foundation, version 2.
 * OpenTTD is distributed in the hope that it will be useful, but WITHOUT ANY WARRANTY; without even the implied warranty of MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.
 * See the GNU General Public License for more details. You should have received a copy of the GNU General Public License along with OpenTTD. If not, see <https://www.gnu.org/licenses/old-licenses/gpl-2.0>.
 */

/**
 * @file far_view.cpp The main view from so far away that a square is only a few pixels: the same world from higher up.
 *
 * Each pixel is the mean of a few places in it, and each place has the colour of its square. No colour is known here. Open land has the colours of the painted ground (new_ground.cpp). Everything
 * else is drawn once into memory as it looks at the last zoom with real pictures, and the mean of that is kept under all that decides how such a square looks: the kind of house, the kind of track
 * and where it leads, and so on. So whatever pictures a graphics set brings, the far view has their colours.
 *
 * The views of the owners, the routes and the industries are maps, and have the colours of the window with the map (smooth_map.cpp).
 */

#include "stdafx.h"

#include "far_view.h"
#include "air_map.h"
#include "bridge_map.h"
#include "clear_map.h"
#include "crop_field.h"
#include "house.h"
#include "industry.h"
#include "industry_map.h"
#include "landscape.h"
#include "map_func.h"
#include "new_ground.h"
#include "own_mouth.h"
#include "newgrf_roadstop.h"
#include "newgrf_station.h"
#include "object_base.h"
#include "object_map.h"
#include "rail_map.h"
#include "road_map.h"
#include "settings_type.h"
#include "slope_func.h"
#include "smallmap_gui.h"
#include "smooth_map.h"
#include "station_map.h"
#include "town.h"
#include "town_map.h"
#include "transparency.h"
#include "tree_map.h"
#include "tunnelbridge_map.h"
#include "underground_rail.h"
#include "underground_road.h"
#include "viewport_func.h"
#include "window_gui.h"
#include "video/video_driver.hpp"
#include "water_map.h"
#include "worker_thread.h"
#include "zoom_func.h"

#include "table/sprites.h"

#include <atomic>
#include <bit>
#include <chrono>
#include <memory>
#include <mutex>
#include <unordered_map>

#include "safeguards.h"

static constexpr int WIDTH = 40, HEIGHT = 48;   ///< The size of the pictures in which things are looked at. A square is eight pixels wide there and four high.
static constexpr Point FOOT{20, 34};            ///< Where the top corner of the square lies in them.
static constexpr int PIXELS_OF_SQUARE = 16;     ///< So many pixels of them a flat square covers.

static constexpr float WEIGHT_OF_WAYS = 2;      ///< A square with a way counts as much as so many others in the same pixel, or a line would vanish from far away.

static std::unordered_map<uint64_t, LookFromAfar> _looks; ///< What things look like, by all that decides about it.

/** Something that nobody has looked at yet. */
struct Unknown {
	TileIndex tile;   ///< Where there is one.
	TileType type;    ///< The kind of square.
	uint32_t count = 0; ///< How many of them were met.
};
using Unknowns = std::unordered_map<uint64_t, Unknown>; ///< By the key of its look.

static EnumIndexArray<std::optional<LookFromAfar>, TileType, TileType::End> _stand_ins; ///< What each kind of square looks like by and large. It is shown in place of one that is not known yet.
static thread_local Unknowns *_unknown = nullptr; ///< While somebody draws: what was met that is not known yet. Otherwise it is looked at at once, which only the main thread can do.
static thread_local bool _has_met_unknown = false; ///< Whether there was something of that kind on the square that the thread has just looked at.
static bool _wants_another = false;             ///< Whether another picture has been asked for already.
static bool _forgotten = false;                 ///< Whether what is on the screen was drawn with looks that do not count any more.

/** All that decides how a thing looks, as one number. */
class LookKey {
public:
	const TileType type; ///< The kind of square.

	explicit LookKey(TileType type) : type(type) { this->Add(to_underlying(type)); }

	template <typename... T>
	LookKey &Add(T... parts)
	{
		((this->value = std::rotl((this->value ^ static_cast<uint64_t>(parts)) * 0x9E3779B97F4A7C15, 29)), ...);
		return *this;
	}

	uint64_t Get() const { return this->value ^ (this->value >> 32); }

private:
	uint64_t value = 0x9E3779B97F4A7C15;
};

/**
 * What does a thing look like as a whole, and how much does it hide of what lies below it?
 * @param on_black It, drawn on black.
 * @param on_white The same, drawn on white.
 * @param square How many pixels one square covers.
 */
LookFromAfar GetMeanLook(std::span<const Colour> on_black, std::span<const Colour> on_white, int square)
{
	uint64_t r = 0, g = 0, b = 0, cover = 0, squares = 0;
	for (size_t i = 0; i < on_black.size(); i++) {
		const Colour &dark = on_black[i], &light = on_white[i];
		r += dark.r;
		g += dark.g;
		b += dark.b;
		const uint hides = 255 - Clamp((light.r - dark.r + light.g - dark.g + light.b - dark.b) / 3, 0, 255); // All but the white that still shines through.
		cover += hides;
		squares += hides * hides;
	}
	if (cover == 0) return {};
	auto mean = [cover](uint64_t sum) { return static_cast<uint8_t>(std::min<uint64_t>(255, sum * 255 / cover)); };
	const uint64_t opacity = squares / cover; // However large a thing is, one sees as much through it as through its pixels.
	return {Colour(mean(r), mean(g), mean(b)), static_cast<uint8_t>(std::min(opacity, cover / square))};
}

/**
 * A track or a road is a thin line between two strips of grass, and its mean colour would hardly differ from the land around. So what differs from those strips counts more.
 * @param on_black The square, drawn on black.
 * @param whole What it looks like as a whole.
 * @param corners The pixels at the corners of the square, where the strips are. The way may pass at one of them.
 */
LookFromAfar GetLookOfWay(std::span<const Colour> on_black, LookFromAfar whole, std::span<const size_t> corners)
{
	auto differ = [](const Colour &a, const Colour &b) { return std::abs(a.r - b.r) + std::abs(a.g - b.g) + std::abs(a.b - b.b); };
	const size_t strip = *std::ranges::min_element(corners, {}, [&](size_t corner) {
		int sum = 0;
		for (size_t other : corners) sum += differ(on_black[corner], on_black[other]);
		return sum;
	});
	uint64_t r = 0, g = 0, b = 0, all = 0;
	for (const Colour &c : on_black) {
		if (c.r + c.g + c.b == 0) continue; // Outside of the square.
		const uint64_t weight = differ(c, on_black[strip]);
		r += weight * c.r;
		g += weight * c.g;
		b += weight * c.b;
		all += weight;
	}
	if (all == 0) return whole;
	auto mix = [all](uint8_t mean, uint64_t way) { return static_cast<uint8_t>((mean + 2 * (way / all)) / 3); };
	return {Colour(mix(whole.colour.r, r), mix(whole.colour.g, g), mix(whole.colour.b, b)), whole.cover};
}

/** Remember that something is not known yet. */
static void MeetUnknown(uint64_t key, TileIndex tile, TileType type)
{
	_unknown->try_emplace(key, tile, type).first->second.count++;
	_has_met_unknown = true;
}

/** What of a picture counts. */
enum class Measure : uint8_t {
	Everything, ///< All that is drawn.
	Way,        ///< All, but most of all the way between two strips of grass.
	Square,     ///< Only what one sees at the place of the first square, whoever has drawn it.
};

/** Lay a colour over another one, so that it hides so many parts of 255. */
static void Cover(Colour &below, Colour above, int much)
{
	auto of = [much](uint8_t below, uint8_t above) { return static_cast<uint8_t>(below + (above - below) * much / 255); };
	below = Colour(of(below.r, above.r), of(below.g, above.g), of(below.b, above.b));
}

/** Draw something and look at it, if nobody has seen it yet. */
static const LookFromAfar &GetLook(const LookKey &key, std::span<const TileIndex> squares, SquareParts parts, bool flat, Measure measure = Measure::Everything)
{
	if (_unknown != nullptr) {
		const auto known = _looks.find(key.Get());
		if (known != _looks.end()) return known->second;
		MeetUnknown(key.Get(), squares.front(), key.type);
		static constexpr LookFromAfar NOTHING{};
		return _stand_ins[key.type].has_value() ? *_stand_ins[key.type] : NOTHING;
	}
	const auto [it, is_new] = _looks.try_emplace(key.Get());
	if (is_new) {
		static std::array<std::vector<Colour>, 2> pictures;
		pictures[0].assign(WIDTH * HEIGHT, Colour(0, 0, 0));
		pictures[1].assign(WIDTH * HEIGHT, Colour(255, 255, 255));
		DrawSquaresAlone(squares, parts, flat, FOOT, pictures, WIDTH);
		if (measure == Measure::Square) {
			for (int y = 0; y < HEIGHT; y++) for (int x = 0; x < WIDTH; x++) {
				if (std::abs(2 * (x - FOOT.x) + 1) + 2 * std::abs(2 * (y - FOOT.y) - 3) <= 8) continue;
				pictures[0][y * WIDTH + x] = Colour(0, 0, 0);
				pictures[1][y * WIDTH + x] = Colour(255, 255, 255);
			}
		}
		it->second = GetMeanLook(pictures[0], pictures[1], PIXELS_OF_SQUARE);
		if (measure == Measure::Way) {
			static constexpr size_t MIDDLE = (FOOT.y + 2) * WIDTH + FOOT.x, CORNERS[] = {MIDDLE - WIDTH, MIDDLE + WIDTH, MIDDLE - 3, MIDDLE + 2};
			it->second = GetLookOfWay(pictures[0], it->second, CORNERS);
		}
		auto &by_and_large = _stand_ins[key.type];
		if (by_and_large.has_value()) Cover(by_and_large->colour, it->second.colour, 32); else by_and_large = it->second;
	}
	return it->second;
}

/** Everything that one has seen may look different from now on. */
void ForgetFarView()
{
	_looks.clear();
	_stand_ins = {};
	_forgotten = true;
}

/** Has the player changed how things are drawn? */
static void CheckHowThingsAreDrawn()
{
	static uint64_t last = 0;
	const uint64_t now = LookKey(TileType::Void).Add(_transparency_opt.base(), _invisibility_opt.base(), _display_opt.base(), HasNewGround(), to_underlying(_settings_game.game_creation.landscape)).Get();
	if (now != last) ForgetFarView();
	last = now;
	if (!std::exchange(_forgotten, false)) return;
	extern void MarkAllViewportMapLandscapesDirty();
	MarkAllViewportMapLandscapesDirty();
}

/** What one sees of a square. */
struct FarSquare {
	TileIndex tile = INVALID_TILE;
	uint32_t drawing = 0;         ///< In which drawing it was looked at.
	Colour colour;                ///< Its colour.
	uint8_t picture = UINT8_MAX;  ///< Whose pattern lies on it, for GetPatternFromAfar().
	uint8_t much = 0;             ///< How much of that one sees, in parts of 255.
	bool finished = true;         ///< Whether everything on it is known.
	float weight = 1;             ///< How much it counts beside other squares.
};

static Colour Lit(Colour c, int light)
{
	auto of = [light](uint8_t channel) { return static_cast<uint8_t>(std::min(255, channel * light >> 8)); };
	return Colour(of(c.r), of(c.g), of(c.b));
}

/** Put the ground on a square, or everything that there is on it. */
static void Put(FarSquare &square, const LookFromAfar &look, int light = 256)
{
	square.colour = Lit(look.colour, light);
}

/** Put something on top of what is there. */
static void Cover(FarSquare &square, const LookFromAfar &look, int light = 256)
{
	Cover(square.colour, Lit(look.colour, light), look.cover);
	square.much = static_cast<uint8_t>(square.much * (255 - look.cover) / 255);
}

/** In which kind of land does a square lie? Many things have other pictures in the snow and in the desert. */
static uint8_t GetLand(TileIndex tile)
{
	switch (_settings_game.game_creation.landscape) {
		case LandscapeType::Tropic: return to_underlying(GetTropicZone(tile));
		case LandscapeType::Arctic: return GetTileZ(tile) > GetSnowLine() ? 1 : 0;
		default: return 0;
	}
}

/** The mean colour of the picture of water. */
static Colour GetColourOfWater()
{
	extern uint32_t _vp_map_water_colour[5];
	return Colour(_vp_map_water_colour[0]);
}

/** Around which sides of a river or a canal is land? */
static uint8_t GetBanks(TileIndex tile)
{
	uint8_t banks = 0;
	for (Direction dir : EnumRange(Direction::End)) {
		const TileIndex next = AddTileIndexDiffCWrap(tile, TileIndexDiffCByDir(dir));
		if (next != INVALID_TILE && !HasTileWaterGround(next) && !IsTileType(next, TileType::Void)) SetBit(banks, to_underlying(dir));
	}
	return banks;
}

/** The ground of open land, of trees and of water. */
static void PutGround(FarSquare &square, TileIndex tile, bool lit)
{
	const Slope slope = GetTileSlope(tile);
	if (IsCoastTile(tile) || (IsTileType(tile, TileType::Trees) && GetTreeGround(tile) == TreeGround::Shore)) {
		Put(square, GetLook(LookKey(TileType::Water).Add(1, slope, GetLand(tile)), {{tile}}, SquareParts::Ground, false), lit ? (256 + GetLightFromAfar(tile)) / 2 : 256);
		return;
	}
	const bool fields = IsTileType(tile, TileType::Clear) && IsClearGround(tile, ClearGround::Fields);
	if (fields && HasNewGround()) {
		const Crop crop = GetCropOfTile(tile);
		Put(square, GetLook(LookKey(TileType::Clear).Add(3, to_underlying(crop.phase), crop.wide), {{tile}}, SquareParts::Ground, true), lit ? GetLightFromAfar(tile) : 256);
		return;
	}
	if (HasNewGround()) {
		bool unknown = false;
		const auto ground = GetGroundFromAfar(tile, lit, _unknown != nullptr ? &unknown : nullptr);
		if (unknown) {
			MeetUnknown(tile.base(), tile, TileType::Clear);
			return;
		}
		if (ground.has_value()) {
			square.colour = ground->colour;
			square.picture = ground->picture;
			square.much = ground->much;
			return;
		}
	}
	LookKey key(TileType::Clear);
	if (IsTileType(tile, TileType::Trees)) {
		key.Add(1, to_underlying(GetTreeGround(tile)), GetTreeDensity(tile));
	} else {
		const ClearGround ground = GetClearGround(tile);
		key.Add(2, to_underlying(ground), IsSnowTile(tile));
		if (fields) key.Add(GetFieldType(tile)); else key.Add(GetClearDensity(tile));
		if (ground == ClearGround::Rough || ground == ClearGround::Rocks) key.Add(GB(TileHash(TileX(tile), TileY(tile)), 0, 2));
	}
	Put(square, GetLook(key.Add(lit ? slope : SLOPE_FLAT, GetLand(tile)), {{tile}}, SquareParts::Ground, !lit));
}

/** The colour of a house. All squares of a large one have the same, for often one of them has the whole picture. */
static const LookFromAfar &GetLookOfHouse(TileIndex tile)
{
	HouseID house = GetHouseType(tile);
	const TileIndex north = tile + GetHouseNorthPart(house);
	std::array<TileIndex, 4> squares{north};
	size_t count = 1;
	const BuildingFlags size = HouseSpec::Get(house)->building_flags;
	if (size.Any({BuildingFlag::Size2x1, BuildingFlag::Size2x2})) squares[count++] = north + TileDiffXY(1, 0);
	if (size.Any({BuildingFlag::Size1x2, BuildingFlag::Size2x2})) squares[count++] = north + TileDiffXY(0, 1);
	if (size.Test(BuildingFlag::Size2x2)) squares[count++] = north + TileDiffXY(1, 1);
	return GetLook(LookKey(TileType::House).Add(house, GetHouseBuildingStage(north), TileHash2Bit(TileX(north), TileY(north)), GetLand(north)), std::span(squares).first(count), SquareParts::All, true);
}

/**
 * The look of a square that belongs to something large, such as an industry. What one sees there may have been drawn for a square in front of it.
 * @param key All that decides about the look of the square in it.
 * @param tile The square.
 * @param same Whether another square belongs to the same.
 */
template <typename F>
static const LookFromAfar &GetLookOfPart(const LookKey &key, TileIndex tile, F same)
{
	std::array<TileIndex, 16> squares{tile};
	size_t count = 1;
	for (int dx = -1; dx <= 2; dx++) for (int dy = -1; dy <= 2; dy++) {
		const TileIndex other = TileAddWrap(tile, dx, dy);
		if (other != tile && other != INVALID_TILE && same(other)) squares[count++] = other;
	}
	return GetLook(key, std::span(squares).first(count), SquareParts::All, true, Measure::Square);
}

/** Look at a square of the world. */
static void LookAtWorld(FarSquare &square, TileIndex tile)
{
	const TileType type = GetTileType(tile);
	if (type == TileType::Water && IsSea(tile) && GetWaterTileType(tile) == WaterTileType::Clear && !IsBridgeAbove(tile)) {
		Put(square, GetLook(LookKey(type), {{tile}}, SquareParts::Ground, false));
		return;
	}
	const bool lit = _settings_client.gui.show_slopes_on_viewport_map;
	const Slope slope = GetTileSlope(tile);
	/* On painted ground the light comes from the shape of the land. The old pictures have another one for each slope. */
	const bool painted = HasNewGround();
	auto add_ways = [&](LookKey &key) { key.Add(GetRoadTypeRoad(tile), GetRoadTypeTram(tile)); };
	auto put = [&](const LookKey &key, bool flat = true) { Put(square, GetLook(key, {{tile}}, SquareParts::All, flat)); };
	auto put_way = [&](LookKey &key, bool between_grass) {
		const bool flat = painted || !lit;
		if (!flat) key.Add(slope);
		if (between_grass) square.weight = WEIGHT_OF_WAYS;
		Put(square, GetLook(key, {{tile}}, SquareParts::All, flat, between_grass ? Measure::Way : Measure::Everything), painted && lit ? GetLightFromAfar(tile) : 256);
	};
	LookKey key(type);

	if (const DiagDirection mouth = GetMouthOnLand(tile); mouth != DiagDirection::Invalid && type == TileType::Object) {
		put(key.Add(99, to_underlying(mouth), _unfinished_road_portals.contains(tile), GetLand(tile)), false);
		return;
	}

	switch (type) {
		case TileType::Clear:
			PutGround(square, tile, lit);
			break;

		case TileType::Trees:
			PutGround(square, tile, lit);
			if (IsInvisibilitySet(TransparencyOption::Trees)) break;
			key.Add(GetTreeType(tile), to_underlying(GetTreeGrowth(tile)), GetTreeCount(tile), GB(CountBits(tile.base() + TileX(tile) * TILE_SIZE + TileY(tile) * TILE_SIZE), 0, 2));
			key.Add((GetTreeGround(tile) == TreeGround::SnowOrDesert || GetTreeGround(tile) == TreeGround::RoughSnow) && GetTreeDensity(tile) >= 2);
			Cover(square, GetLook(key, {{tile}}, SquareParts::Above, true), lit && slope != SLOPE_FLAT ? (256 + GetLightFromAfar(tile)) / 2 : 256);
			break;

		case TileType::Water:
			if (IsCoast(tile)) {
				PutGround(square, tile, lit);
			} else if (IsLock(tile)) {
				put(key.Add(2, to_underlying(GetLockDirection(tile)), to_underlying(GetLockPart(tile)), GetLand(tile)), false);
			} else if (IsShipDepot(tile)) {
				put(key.Add(3, to_underlying(GetShipDepotAxis(tile)), to_underlying(GetShipDepotPart(tile)), GetTileOwner(tile).base()), false);
			} else {
				key.Add(4, slope, to_underlying(GetWaterClass(tile)));
				const uint8_t banks = IsSea(tile) ? 0 : GetBanks(tile);
				if (!IsSea(tile)) key.Add(banks, GetLand(tile));
				Put(square, GetLook(key, {{tile}}, SquareParts::Ground, false));
				if (banks != 0) Cover(square, {GetColourOfWater(), 110}); // A narrow river would be lost among its banks.
			}
			break;

		case TileType::House:
			Put(square, GetLookOfHouse(tile));
			break;

		case TileType::Industry: {
			const Industry *industry = Industry::GetByTile(tile);
			key.Add(GetIndustryGfx(tile), IsIndustryCompleted(tile) ? 4 : GetIndustryConstructionStage(tile), IsTileOnWater(tile), GetLand(tile));
			key.Add(industry->type, industry->selected_layout, TileX(tile) - TileX(industry->location.tile), TileY(tile) - TileY(industry->location.tile));
			Put(square, GetLookOfPart(key, tile, [&](TileIndex other) { return IsTileType(other, TileType::Industry) && GetIndustryIndex(other) == industry->index; }));
			break;
		}

		case TileType::Object: {
			const Object *object = Object::GetByTile(tile);
			key.Add(object->type, object->view, object->recolour_offset, TileX(tile) - TileX(object->location.tile), TileY(tile) - TileY(object->location.tile));
			key.Add(GetTileOwner(tile).base(), IsTileOnWater(tile), to_underlying(GetObjectGroundType(tile)), GetObjectGroundDensity(tile), GetLand(tile));
			Put(square, GetLookOfPart(key, tile, [&](TileIndex other) { return IsTileType(other, TileType::Object) && GetObjectIndex(other) == object->index; }));
			break;
		}

		case TileType::Station: {
			square.weight = WEIGHT_OF_WAYS;
			key.Add(to_underlying(GetStationType(tile)), GetStationGfx(tile), GetTileOwner(tile).base(), IsTileOnWater(tile), GetLand(tile));
			if (HasStationRail(tile)) {
				key.Add(GetRailType(tile), reinterpret_cast<uintptr_t>(GetStationSpec(tile)));
				if (IsCustomStationSpecIndex(tile)) key.Add((TileX(tile) ^ TileY(tile)) & 3); // Long platforms have roofs in the middle.
			} else if (IsAnyRoadStop(tile)) {
				add_ways(key);
				key.Add(reinterpret_cast<uintptr_t>(GetRoadStopSpec(tile)));
			} else if (IsAirport(tile)) {
				key.Add(GetAirportGfx(tile));
			}
			put(key, !IsDock(tile));
			break;
		}

		case TileType::Railway:
			key.Add(GetRailType(tile), to_underlying(GetRailGroundType(tile)), GetLand(tile));
			if (IsRailDepot(tile)) {
				put(key.Add(1, to_underlying(GetRailDepotDirection(tile)), GetTileOwner(tile).base()));
			} else if (GetRailGroundType(tile) == RailGroundType::HalfTileWater || GetRailGroundType(tile) == RailGroundType::HalfTileSnow) {
				put(key.Add(2, GetTrackBits(tile), slope), false);
			} else {
				put_way(key.Add(3, GetTrackBits(tile), HasSignals(tile)), true);
			}
			break;

		case TileType::Road:
			add_ways(key);
			key.Add(to_underlying(GetRoadTileType(tile)), to_underlying(GetRoadside(tile)), IsOnSnowOrDesert(tile), GetLand(tile));
			if (IsRoadDepot(tile)) {
				put(key.Add(to_underlying(GetRoadDepotDirection(tile)), GetTileOwner(tile).base()));
			} else if (IsLevelCrossing(tile)) {
				put(key.Add(GetRailType(tile), to_underlying(GetCrossingRoadAxis(tile))));
			} else {
				const Roadside side = GetRoadside(tile);
				put_way(key.Add(GetRoadBits(tile, RoadTramType::Road).base(), GetRoadBits(tile, RoadTramType::Tram).base()), side == Roadside::Barren || side == Roadside::Grass || side == Roadside::GrassRoadWorks);
			}
			break;

		case TileType::TunnelBridge: {
			const TransportType transport = GetTunnelBridgeTransportType(tile);
			key.Add(to_underlying(GetTunnelBridgeDirection(tile)), to_underlying(transport), HasTunnelBridgeSnowOrDesert(tile), GetLand(tile), slope);
			key.Add(IsBridge(tile) ? GetBridgeType(tile) : UINT8_MAX);
			if (transport == TransportType::Rail) key.Add(GetRailType(tile));
			if (transport == TransportType::Road) add_ways(key);
			square.weight = WEIGHT_OF_WAYS;
			put(key, false);
			break;
		}

		default: break;
	}

	if (IsBridgeAbove(tile) && _settings_client.gui.show_bridges_on_map) {
		const TileIndex end = GetSouthernBridgeEnd(tile);
		const TransportType transport = GetTunnelBridgeTransportType(end);
		LookKey bridge(TileType::TunnelBridge);
		bridge.Add(99, GetBridgeType(end), to_underlying(transport), to_underlying(GetBridgeAxis(tile)));
		if (transport == TransportType::Rail) bridge.Add(GetRailType(end));
		if (transport == TransportType::Road) bridge.Add(GetRoadTypeRoad(end), GetRoadTypeTram(end));
		square.weight = WEIGHT_OF_WAYS;
		Cover(square, GetLook(bridge, {{tile}}, SquareParts::Bridge, false));
	}
}

/** Which of the maps is it? */
static SmallMapType GetMapType(ViewportMapType type)
{
	switch (type) {
		case VPMT_INDUSTRY: return SmallMapType::Industries;
		case VPMT_ROUTES: return SmallMapType::Routes;
		default: return SmallMapType::Owners;
	}
}

/** One drawing of the far view. Several threads work on it, each on some rows. */
class FarDrawing {
public:
	uint32_t *to; ///< The pixels.
	int pitch, width, height; ///< How they lie.
	Point at; ///< Where the first pixel lies in the viewport.
	ZoomLevel zoom; ///< The zoom.
	bool world; ///< Whether it is the world, and not a map.
	Colour outside; ///< What is seen where the world ends.
	std::atomic<bool> any = false; ///< Whether a pixel was drawn.

	FarDrawing(uint32_t *to, int pitch, int width, int height, Point at, ZoomLevel zoom, bool world, Colour outside) :
			to(to), pitch(pitch), width(width), height(height), at(at), zoom(zoom), world(world), outside(outside) {}

	/** Draw all pixels that are old. @return Whether all of them are finished. */
	bool Draw()
	{
		const int helpers = std::min((this->height - 1) / ROWS, this->width * this->height < 1 << 18 ? 0 : 7);
		for (;;) {
			static uint32_t rounds = 0;
			this->number = ++rounds;
			this->next = 0;
			this->working = helpers;
			for (int i = 0; i < helpers; i++) _general_worker_pool.EnqueueJob<Help>(this);
			this->TakeRows();
			for (int left = this->working; left != 0; left = this->working) this->working.wait(left);

			std::lock_guard guard(this->lock); // The last of them holds it until it is really done.
			if (this->unknown.empty()) return true;
			/* To look at new things takes time, for many of them are read from the disk first. Those of which there are many come first, the rest in the next pictures. */
			std::vector<std::pair<uint64_t, Unknown>> all(this->unknown.begin(), this->unknown.end());
			this->unknown.clear();
			std::ranges::sort(all, std::greater{}, [](const auto &what) { return what.second.count; });
			const auto start = std::chrono::steady_clock::now();
			bool blank = false, late = false; // Whether there was nothing to show in place of some, and whether some have to wait.
			for (const auto &[key, what] : all) {
				const bool is_ground = key < Map::Size(); // There are few kinds of it, and they are everywhere.
				const bool has_stand_in = !is_ground && _stand_ins[what.type].has_value();
				if (has_stand_in && !_screen_disable_anim && std::chrono::steady_clock::now() - start > TIME_TO_LOOK) {
					late = true;
					continue;
				}
				blank |= !has_stand_in;
				FarSquare square;
				LookAtWorld(square, what.tile);
			}
			if (late && !blank) return false;
		}
	}

private:
	static constexpr int ROWS = 16; ///< So many rows are drawn at once.
	static constexpr std::chrono::milliseconds TIME_TO_LOOK{15}; ///< As long as one picture may look at new things.
	static constexpr uint32_t OLD_PIXEL = 0xD7D7D7D7;
	static constexpr uint8_t UNFINISHED = 0xFE; ///< The alpha of a pixel that shows something in place of what is not known yet.

	uint32_t number = 0; ///< Each drawing has another one.
	std::atomic<int> next = 0; ///< The first row that nobody has taken yet.
	Unknowns unknown; ///< What was met that is not known yet.

	/* These two do not belong to one drawing, of which there is never more than one at a time: the last helper may still be on its way out of them when the drawing is finished and gone. */
	static inline std::atomic<int> working = 0; ///< How many threads still help.
	static inline std::mutex lock; ///< Held while what is unknown is changed.

	static void Help(FarDrawing *drawing)
	{
		drawing->TakeRows();
		std::lock_guard guard(drawing->lock);
		drawing->working--;
		drawing->working.notify_one();
	}

	void TakeRows()
	{
		Unknowns mine;
		_unknown = &mine;
		for (int row = this->next.fetch_add(ROWS); row < this->height; row = this->next.fetch_add(ROWS)) this->DrawRows(row, std::min(row + ROWS, this->height));
		_unknown = nullptr;
		std::lock_guard guard(this->lock);
		for (const auto &[key, what] : mine) this->unknown.try_emplace(key, what.tile, what.type).first->second.count += what.count;
	}

	using Seen = std::array<FarSquare, 1 << 14>; ///< The squares that a thread has looked at a moment ago. Those beside each other lie at different places.

	/** Look at a square, if that was not done a moment ago. */
	const FarSquare &LookAt(TileIndex tile, Seen &seen) const
	{
		FarSquare &square = seen[tile.base() % seen.size()];
		if (square.tile == tile && square.drawing == this->number) return square;
		square = {.tile = tile, .drawing = this->number};
		if (IsTileType(tile, TileType::Void)) {
			square.colour = this->outside;
		} else if (this->world) {
			_has_met_unknown = false;
			LookAtWorld(square, tile);
			square.finished = !_has_met_unknown;
		} else {
			square.colour = GetSmoothMapSquare(tile, _settings_client.gui.show_bridges_on_map, square.weight);
		}
		return square;
	}

	void DrawRows(int first, int last)
	{
		/* The steps to the next pixel and the next row, in parts of a square. */
		const int step_a = (1 << (to_underlying(this->zoom) - 2)) / ZOOM_BASE, step_b = (1 << (to_underlying(this->zoom) - 1)) / ZOOM_BASE;
		const int a = (this->at.x >> 2) / ZOOM_BASE, first_b = (this->at.y >> 1) / ZOOM_BASE;
		const int places = this->zoom >= ZoomLevel::Out128x ? 4 : 2; // So many beside each other and so many below each other are looked at in a pixel.
		const int max_x = Map::MaxX() * TILE_SIZE, max_y = Map::MaxY() * TILE_SIZE;
		static thread_local std::unique_ptr<Seen> seen = std::make_unique<Seen>();
		Seen &squares = *seen;
		const FarSquare nothing{.colour = this->outside};
		bool any = false;
		for (int j = first; j < last; j++) {
			uint32_t *row = this->to + size_t(j) * this->pitch;
			for (int i = 0; i < this->width; i++) {
				if (row[i] != OLD_PIXEL && Colour(row[i]).a != UNFINISHED) continue;
				any = true;
				const int b = first_b + j * step_b, middle_x = b - a - i * step_a, middle_y = b + a + i * step_a;
				float red = 0, green = 0, blue = 0, all = 0, much = 0;
				bool finished = true;
				uint8_t picture = UINT8_MAX; // Whose pattern lies on the pixel, and where.
				int pattern_x = 0, pattern_y = 0;
				for (int k = 0; k < places * places; k++) {
					const int da = (2 * (k % places) + 1 - places) * step_a / (2 * places), db = (2 * (k / places) + 1 - places) * step_b / (2 * places);
					int x = middle_x - da + db, y = middle_y + da + db;
					const TileIndex tile = FindSquare(x, y, max_x, max_y);
					const FarSquare &square = tile == INVALID_TILE ? nothing : this->LookAt(tile, squares);
					finished &= square.finished;
					red += square.colour.r * square.weight;
					green += square.colour.g * square.weight;
					blue += square.colour.b * square.weight;
					all += square.weight;
					if (square.much == 0) continue;
					if (picture == UINT8_MAX) {
						picture = square.picture;
						pattern_x = (y - x) * 2 * ZOOM_BASE;
						pattern_y = (x + y) * ZOOM_BASE;
					}
					if (square.picture == picture) much += square.much * square.weight / 255.f;
				}
				const PatternFromAfar pattern = GetPatternFromAfar(picture, pattern_x, pattern_y, this->zoom);
				auto mean = [all, much](float sum, int8_t more) { return static_cast<uint8_t>(Clamp((sum + more * much) / all + .5f, 0.f, 255.f)); };
				row[i] = Colour(mean(red, pattern.r), mean(green, pattern.g), mean(blue, pattern.b), finished ? 0xFF : UNFINISHED).data;
			}
		}
		if (any) this->any.store(true, std::memory_order_relaxed);
	}

	/**
	 * Which square does one see at a place? Where land is high, one that lies farther down.
	 * @param[in,out] x The place as if all land were flat, and then the one that is seen.
	 * @param[in,out] y The same.
	 * @return The square, or an invalid one where the world ends.
	 */
	static TileIndex FindSquare(int &x, int &y, int max_x, int max_y)
	{
		if (x >= max_x || y >= max_y) return INVALID_TILE;
		auto is_outside = [&](int z) { return x + z < 0 || y + z < 0 || x + z >= max_x || y + z >= max_y; };
		const int z = TileHeight(TileVirtXY(std::max(0, x), std::max(0, y))) * 4;
		if (is_outside(z)) return INVALID_TILE;
		const int between = (z + static_cast<int>(TileHeight(TileVirtXY(x + z, y + z))) * 4) / 2;
		if (is_outside(between)) return INVALID_TILE;
		x += between;
		y += between;
		return TileVirtXY(x, y);
	}
};

/**
 * Draw the far view.
 * @param to The pixels. Only those are drawn that say that they are old.
 * @param pitch So many pixels lie between one row and the next.
 * @param width Number of columns.
 * @param height Number of rows.
 * @param at Where the first pixel lies in the viewport.
 * @param zoom The zoom.
 * @param type What is shown.
 * @return Whether any was drawn.
 */
bool DrawFarView(uint32_t *to, int pitch, int width, int height, Point at, ZoomLevel zoom, ViewportMapType type)
{
	const bool world = type == VPMT_VEGETATION;
	CheckHowThingsAreDrawn();
	Colour outside(0);
	if (!world) {
		BeginSmoothMapSquares({.type = GetMapType(type), .tile_zoom = 1, .ui_zoom = 1, .scroll_x = 0, .scroll_y = 0, .heights = _settings_client.gui.show_height_on_viewport_map, .highlight = IT_INVALID, .highlight_state = false});
		float weight;
		outside = GetSmoothMapSquare(TileXY(Map::MaxX(), Map::MaxY()), false, weight);
	}
	if (_settings_game.construction.map_edge_mode == MapEdgeMode::InfiniteWater) outside = world ? GetColourOfWater() : GetSmoothMapColour(SmallMapType::Owners, PC_WATER, 0);
	FarDrawing drawing(to, pitch, width, height, at, zoom, world, outside);
	if (!drawing.Draw() && !std::exchange(_wants_another, true)) {
		/* Some of it shows something in place of what is not known yet. */
		VideoDriver::GetInstance()->QueueOnMainThread([]() {
			_wants_another = false;
			for (Window *w : Window::Iterate()) if (w->viewport != nullptr && w->viewport->zoom >= ZoomLevel::DrawMap) w->SetDirty();
		});
	}
	return drawing.any;
}

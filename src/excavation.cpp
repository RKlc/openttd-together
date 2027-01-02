/*
 * This file is part of OpenTTD.
 * OpenTTD is free software; you can redistribute it and/or modify it under the terms of the GNU General Public License as published by the Free Software Foundation, version 2.
 * OpenTTD is distributed in the hope that it will be useful, but WITHOUT ANY WARRANTY; without even the implied warranty of MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.
 * See the GNU General Public License for more details. You should have received a copy of the GNU General Public License along with OpenTTD. If not, see <https://www.gnu.org/licenses/old-licenses/gpl-2.0>.
 */

/** @file excavation.cpp Which land is opened in the view below the ground, what one sees at its edges, and the walls of the hole. */

#include "stdafx.h"

#include <set>

#include "excavation.h"
#include "rail_map.h"
#include "road_map.h"
#include "tunnel_base.h"
#include "tunnel_map.h"
#include "tree_map.h"
#include "clear_func.h"
#include "clear_map.h"
#include "blitter/factory.hpp"
#include "bridge_map.h"
#include "ground_grid.h"
#include "ground_shape.h"
#include "large_picture.h"
#include "house.h"
#include "industry.h"
#include "landscape.h"
#include "map_func.h"
#include "object_base.h"
#include "own_mouth.h"
#include "settings_type.h"
#include "slope_func.h"
#include "station_base.h"
#include "station_map.h"
#include "tile_cmd.h"
#include "town.h"
#include "town_map.h"
#include "track_func.h"
#include "tunnelbridge_map.h"
#include "underground_rail.h"
#include "underground_road.h"
#include "vehicle_base.h"
#include "window_func.h"
#include "window_gui.h"
#include "water.h"
#include "water_map.h"
#include "viewport_func.h"
#include "zoning.h"
#include "zoom_func.h"

#include "table/sprites.h"

#include "safeguards.h"

Excavation _excavation;
ExcavationPlan _excavation_plan;

static constexpr int LEVEL = TILE_HEIGHT * ZOOM_BASE; ///< How high a level is in the viewport.

static LargePicture _floor{"excavation_floor.dat"};     ///< The floor.
static LargePicture _fence{"excavation_fence.dat"};   ///< The fence along the back edges, two storeys high.
static LargePicture _bank{"excavation_bank.dat"};       ///< The low bank of earth at its foot.
static LargePicture _wall_earth{"excavation_earth.dat"}; ///< The earth of the walls. Below its last row it goes on like there.

/** Begin to read the pictures of the excavation, or give back their memory. Nobody may be drawing. */
void PrepareExcavation()
{
	const bool used = _settings_client.gui.excavation && BlitterFactory::GetCurrentBlitter()->GetScreenDepth() == 32;
	for (LargePicture *picture : {&_floor, &_fence, &_bank, &_wall_earth}) {
		if (used) picture->Prepare(); else picture->Forget();
	}
}

/** Does the view below the ground open only a part of the land, if the player looks there? It needs its pictures, and more than 256 colours. */
bool CanExcavate()
{
	return _settings_client.gui.excavation && BlitterFactory::GetCurrentBlitter()->GetScreenDepth() == 32 && _floor.IsThere();
}

/** Is only a part of the land opened at the moment? */
bool HasExcavation()
{
	return _underground_rail_view && _excavation.open;
}

/** Does a square belong to the opened part, whether there is something to open on it or not? */
bool IsInExcavation(TileIndex tile)
{
	return HasExcavation() && _excavation.Contains(TileX(tile), TileY(tile));
}

/**
 * Where does a square lie, seen from the opened land?
 * @param x Its place along x.
 * @param y Its place along y.
 * @return Everything that the opened land or something on it can cover is behind, everything that can cover it is in front.
 */
ExcavationPart GetExcavationPart(int x, int y)
{
	if (x < _excavation.left || y < _excavation.top) return ExcavationPart::Behind;
	return _excavation.Contains(x, y) ? ExcavationPart::Inside : ExcavationPart::InFront;
}

/** Does this square lie higher than the level one looks at? */
bool IsSquareAboveLevel(TileIndex tile)
{
	return GetTileMaxZ(tile) > _rail_slice_level;
}

/** Does one see the ground below this square in place of the square? */
bool IsSquareOpened(TileIndex tile)
{
	if (!_underground_rail_view || (_excavation.open && !_excavation.Contains(TileX(tile), TileY(tile)))) return false;
	return IsSquareAboveLevel(tile);
}

/** Does the mouth of a tunnel on this square stand in the excavation, so that the hill around it is taken away? */
bool IsMouthDugOut(const TileInfo *ti)
{
	return HasExcavation() && ti->z == _rail_slice_level * int(TILE_HEIGHT) && _excavation.Contains(ti->x / TILE_SIZE, ti->y / TILE_SIZE);
}

/** Does the land of this square lie partly above the level one looks at, and partly not? Then a hill ends here, and only what is higher is opened. */
bool IsSquareAtRim(TileIndex tile)
{
	if (IsTileType(tile, TileType::TunnelBridge) && IsTunnel(tile)) return false;
	if (IsTileType(tile, TileType::Object) && (_unfinished_portals.contains(tile) || _unfinished_road_portals.contains(tile))) return false;
	if (!HasExcavation() || !IsSquareAboveLevel(tile) || GetTileZ(tile) > _rail_slice_level || GetUndergroundGround(_rail_slice_level, tile) != std::pair{SLOPE_FLAT, _rail_slice_level}) return false;
	/* Its lower part is land only where it goes on into land. In front of the mouth of a tunnel a track may rise at once, and only a strip would be left. */
	const int x = TileX(tile), y = TileY(tile);
	for (const auto &[dx, dy] : {std::pair{0, 0}, std::pair{1, 0}, std::pair{0, 1}, std::pair{1, 1}}) {
		if (int(TileHeight(TileXY(x + dx, y + dy))) > _rail_slice_level) continue;
		for (const auto &[ox, oy] : {std::pair{-1, -1}, std::pair{0, -1}, std::pair{-1, 0}, std::pair{0, 0}}) {
			const int nx = x + dx + ox, ny = y + dy + oy;
			if (nx < 0 || ny < 0 || nx >= int(Map::SizeX()) || ny >= int(Map::SizeY())) continue;
			if (!_excavation.Contains(nx, ny) || !IsSquareAboveLevel(TileXY(nx, ny))) return true;
		}
	}
	return false;
}

/** An ordinary tunnel on the level one looks at, that goes through below the opened land. */
struct TunnelInExcavation {
	TileIndex mouth; ///< Its northern end.
	DiagDirection dir; ///< In which direction it goes on from there.
	TileArea inside; ///< The squares between its ends.
};

static std::vector<TunnelInExcavation> _tunnels_in_excavation;

/** Find the ordinary tunnels that go through below the opened land. Called before it is drawn. */
void FindTunnelsInExcavation()
{
	_tunnels_in_excavation.clear();
	for (const Tunnel *t : Tunnel::Iterate()) {
		if (!t->laid_route.empty() || int(GetTileZ(t->tile_n)) != _rail_slice_level) continue;
		const TileIndex north = std::min(t->tile_n, t->tile_s), south = std::max(t->tile_n, t->tile_s);
		const bool along_x = TileY(north) == TileY(south);
		if ((!along_x && TileX(north) != TileX(south)) || DistanceManhattan(north, south) < 2) continue;
		const TileIndexDiff step = along_x ? TileDiffXY(1, 0) : TileDiffXY(0, 1);
		const TileArea inside(north + step, south - step);
		const int x = TileX(inside.tile), y = TileY(inside.tile);
		if (x > _excavation.right || x + inside.w <= _excavation.left || y > _excavation.bottom || y + inside.h <= _excavation.top) continue;
		_tunnels_in_excavation.push_back({t->tile_n, along_x ? DiagDirection::SW : DiagDirection::SE, inside});
	}
}

/** Draw the track or the road of an ordinary tunnel that goes through below a square. What was built piece by piece below the ground is drawn elsewhere. */
bool DrawInsideOfTunnel(const TileInfo *ti)
{
	if (!HasExcavation() || ti->z != _rail_slice_level * int(TILE_HEIGHT)) return false;
	for (const TunnelInExcavation &t : _tunnels_in_excavation) {
		if (!t.inside.Contains(ti->tile)) continue;
		if (GetTunnelBridgeTransportType(t.mouth) == TransportType::Rail) {
			DrawTrackOfMouth(ti, GetRailTypeInfo(GetRailType(t.mouth)), t.dir);
		} else {
			const RoadType road = GetRoadTypeRoad(t.mouth);
			DrawRoadOfMouth(ti, t.dir, to_underlying(road == INVALID_ROADTYPE ? GetRoadTypeTram(t.mouth) : road));
		}
		return true;
	}
	return false;
}

/** Is such a square a shore, or was it one before somebody built on it? Then there is water below its land. */
bool IsShoreAtRim(TileIndex tile)
{
	const Slope slope = GetTileSlope(tile);
	if (slope == SLOPE_FLAT || slope == SLOPE_EW || slope == SLOPE_NS) return false; // The sea never comes that far, and there is no picture of it.
	switch (GetTileType(tile)) {
		case TileType::Water: return IsCoastTile(tile);
		case TileType::Trees: return GetTreeGround(tile) == TreeGround::Shore;
		case TileType::Clear: return false;
		default: break;
	}
	/* A house, a road or a track does not say that it stands on a shore. The sea at one of its lowest corners does. */
	const int x = TileX(tile), y = TileY(tile), lowest = GetTileZ(tile);
	for (const auto &[dx, dy] : {std::pair{0, 0}, std::pair{1, 0}, std::pair{0, 1}, std::pair{1, 1}}) {
		if (int(TileHeight(TileXY(x + dx, y + dy))) != lowest) continue;
		for (const auto &[ox, oy] : {std::pair{-1, -1}, std::pair{0, -1}, std::pair{-1, 0}, std::pair{0, 0}}) {
			const int nx = x + dx + ox, ny = y + dy + oy;
			if (nx < 0 || ny < 0 || nx >= int(Map::SizeX()) || ny >= int(Map::SizeY())) continue;
			const TileIndex next = TileXY(nx, ny);
			if (HasTileWaterGround(next) && GetWaterClass(next) == WaterClass::Sea) return true;
		}
	}
	return false;
}

/** Get the picture of the land of such a square, without what stands on it. */
SpriteID GetGroundOfRim(TileIndex tile, Slope slope)
{
	if (IsShoreAtRim(tile)) return GetShoreSprite(slope);
	if (IsTileType(tile, TileType::Clear)) {
		switch (IsSnowTile(tile) ? ClearGround::Snow : GetClearGround(tile)) {
			case ClearGround::Grass: return GetSpriteIDForClearLand(slope, GetClearDensity(tile));
			case ClearGround::Rough: return GetSpriteIDForRoughLand(slope, GB(TileHash(TileX(tile) * TILE_SIZE, TileY(tile) * TILE_SIZE), 4, 3));
			case ClearGround::Rocks: return GetSpriteIDForRocks(slope, TileHash(TileX(tile) * TILE_SIZE, TileY(tile) * TILE_SIZE));
			case ClearGround::Fields: return GetSpriteIDForFields(slope, GetFieldType(tile));
			default: return GetSpriteIDForSnowDesert(slope, GetClearDensity(tile));
		}
	}
	if (IsTileType(tile, TileType::Trees)) {
		switch (GetTreeGround(tile)) {
			case TreeGround::Grass: return GetSpriteIDForClearLand(slope, GetTreeDensity(tile));
			case TreeGround::Rough: return GetSpriteIDForRoughLand(slope, GB(TileHash(TileX(tile) * TILE_SIZE, TileY(tile) * TILE_SIZE), 4, 3));
			case TreeGround::SnowOrDesert: return GetSpriteIDForSnowDesert(slope, GetTreeDensity(tile));
			default: break;
		}
	}
	return GetTropicZone(tile) == TropicZone::Desert ? GetSpriteIDForSnowDesert(slope, 3) : GetSpriteIDForClearLand(slope, 3);
}

/** Is there anything to open in an area on the level one looks at? */
bool IsAnythingToOpen(const ExcavationArea &area)
{
	for (int y = area.top; y <= area.bottom; y++) for (int x = area.left; x <= area.right; x++) if (IsSquareAboveLevel(TileXY(x, y))) return true;
	return false;
}

/** Get what of an area has something to open. On the top of a hill the land ends before the edges do. Without any it is the whole area. */
ExcavationArea TrimExcavation(const ExcavationArea &area)
{
	ExcavationArea result{INT_MAX, INT_MAX, -1, -1};
	for (int y = area.top; y <= area.bottom; y++) for (int x = area.left; x <= area.right; x++) {
		if (IsSquareAboveLevel(TileXY(x, y))) result = {std::min(result.left, x), std::min(result.top, y), std::max(result.right, x), std::max(result.bottom, y)};
	}
	return result.IsEmpty() ? area : result;
}

/** Get the outermost points of an opened area on the screen. There stand the handles. In flat land they are its corners, on the top of a hill those of the land that is opened. */
ExcavationTips GetExcavationTips(const ExcavationArea &e)
{
	ExcavationTips tips{{{e.left, e.top}, {e.right + 1, e.top}, {e.left, e.bottom + 1}, {e.right + 1, e.bottom + 1}}};
	std::array<int, 4> best{INT_MAX, INT_MAX, INT_MAX, INT_MAX};
	for (int y = e.top; y <= e.bottom; y++) for (int x = e.left; x <= e.right; x++) {
		if (!IsSquareAboveLevel(TileXY(x, y))) continue;
		for (const auto &[cx, cy] : {std::pair{x, y}, std::pair{x + 1, y}, std::pair{x, y + 1}, std::pair{x + 1, y + 1}}) {
			auto high = [](int vx, int vy) { return vx >= 0 && vy >= 0 && vx <= int(Map::MaxX()) && vy <= int(Map::MaxY()) && int(TileHeight(TileXY(vx, vy))) > _rail_slice_level; };
			if (int(TileHeight(TileXY(cx, cy))) < _rail_slice_level || !(high(cx, cy) || high(cx - 1, cy) || high(cx + 1, cy) || high(cx, cy - 1) || high(cx, cy + 1))) continue;
			/* First how far out it lies, then how far from the middle of that side. */
			const int down = cx + cy, across = cy - cx, aside = abs(across - (e.top + e.bottom - e.left - e.right) / 2), off = abs(down - (e.top + e.bottom + e.left + e.right) / 2);
			const std::array<int, 4> far_out{down * 256 + aside, across * 256 + off, -across * 256 + off, -down * 256 + aside};
			for (size_t i = 0; i < tips.size(); i++) if (far_out[i] < best[i]) { best[i] = far_out[i]; tips[i] = {cx, cy}; }
		}
	}
	return tips;
}

/** Get the platforms of a station below the ground of which one lies on this square, on the level one looks at. */
static std::optional<ExcavationArea> GetPlatformsBelow(TileIndex tile)
{
	auto station = [](TileIndex t) {
		const auto rail = _buried_tracks.find({_rail_slice_level, t});
		return rail == _buried_tracks.end() ? UINT16_MAX : rail->second.facility;
	};
	const uint16_t at = station(tile);
	if (at == UINT16_MAX) return std::nullopt;

	ExcavationArea platforms{int(TileX(tile)), int(TileY(tile)), int(TileX(tile)), int(TileY(tile))};
	std::vector<TileIndex> todo{tile};
	std::set<TileIndex> seen{tile};
	while (!todo.empty()) {
		const TileIndex next = todo.back();
		todo.pop_back();
		platforms = {std::min<int>(platforms.left, TileX(next)), std::min<int>(platforms.top, TileY(next)), std::max<int>(platforms.right, TileX(next)), std::max<int>(platforms.bottom, TileY(next))};
		for (DiagDirection d = DiagDirection::Begin; d < DiagDirection::End; d++) {
			const TileIndex beside = TileAddByDiagDir(next, d);
			if (beside < Map::Size() && station(beside) == at && seen.insert(beside).second) todo.push_back(beside);
		}
	}
	return platforms;
}

/** Get the building of which a part stands on this square. Bridges are none: they are taken away as a whole. */
static std::optional<ExcavationArea> GetBuildingAbove(TileIndex tile)
{
	TileArea building;
	switch (GetTileType(tile)) {
		case TileType::House: {
			HouseID house = GetHouseType(tile);
			building.tile = tile + GetHouseNorthPart(house); // From here on house is the one of its northern square, which knows the size.
			const BuildingFlags flags = HouseSpec::Get(house)->building_flags;
			building.w = flags.Any(BUILDING_2_TILES_X) ? 2 : 1;
			building.h = flags.Any(BUILDING_2_TILES_Y) ? 2 : 1;
			break;
		}
		case TileType::Industry: building = Industry::GetByTile(tile)->location; break;
		case TileType::Object: building = Object::GetByTile(tile)->location; break;
		case TileType::Station: if (!IsAirport(tile)) return std::nullopt; building = Station::GetByTile(tile)->airport; break;
		default: return std::nullopt;
	}
	const int x = TileX(building.tile), y = TileY(building.tile);
	return ExcavationArea{x, y, x + building.w - 1, y + building.h - 1};
}

/** How many squares long may an edge become? */
int GetLargestExcavation()
{
	return std::max(_settings_client.gui.excavation_largest, _settings_client.gui.excavation_size);
}

/**
 * Move the edges outwards until none of them cuts a building or a platform. Where that would make them longer than they may be, they stay and cut it.
 * @param wanted What is to be opened.
 * @return What is opened.
 */
ExcavationArea ClearExcavationEdges(const ExcavationArea &wanted)
{
	ExcavationArea e = wanted;
	const int most_x = std::max(GetLargestExcavation(), wanted.LengthX()), most_y = std::max(GetLargestExcavation(), wanted.LengthY());
	auto move_behind = [&](const std::optional<ExcavationArea> &thing) {
		if (!thing.has_value()) return false;
		const ExcavationArea larger{std::max(1, std::min(e.left, thing->left)), std::max(1, std::min(e.top, thing->top)),
				std::min<int>(Map::MaxX() - 1, std::max(e.right, thing->right)), std::min<int>(Map::MaxY() - 1, std::max(e.bottom, thing->bottom))};
		if (larger == e || larger.LengthX() > most_x || larger.LengthY() > most_y) return false;
		e = larger;
		return true;
	};
	auto check = [&](int x, int y) {
		const TileIndex tile = TileXY(x, y);
		return IsSquareAboveLevel(tile) && (move_behind(GetBuildingAbove(tile)) || move_behind(GetPlatformsBelow(tile)));
	};
	for (bool moved = true; moved;) {
		moved = false;
		for (int x = e.left; x <= e.right && !moved; x++) moved = check(x, e.top) || check(x, e.bottom);
		for (int y = e.top; y <= e.bottom && !moved; y++) moved = check(e.left, y) || check(e.right, y);
	}
	return e;
}

/** How many squares more are opened on each side, because the level lies so deep below the land at this place? */
static int GetMoreForDepth(int x, int y, int level)
{
	const int levels = _settings_client.gui.excavation_growth;
	const TileIndex tile = TileXY(Clamp(x, 0, Map::MaxX() - 1), Clamp(y, 0, Map::MaxY() - 1));
	return levels == 0 ? 0 : std::max(0, int(GetTileMaxZ(tile)) - level) / levels;
}

/** How many squares long does an edge stay at least, when the player makes it shorter? */
int GetSmallestExcavation()
{
	return std::min(_settings_client.gui.excavation_smallest, _settings_client.gui.excavation_size);
}

/** How long are the edges at the beginning, at this place and on the level one looks at? */
int GetNewExcavation(int x, int y)
{
	return std::min<int>(_settings_client.gui.excavation_size + 2 * GetMoreForDepth(x, y, _rail_slice_level), GetLargestExcavation());
}

/** Find out again which land is opened: the edges jump over what has been built meanwhile. @return Whether something has changed. */
bool SettleExcavation()
{
	const ExcavationArea area = ClearExcavationEdges(_excavation.wanted);
	const ExcavationTips tips = GetExcavationTips(area);
	auto same = [](const Point &a, const Point &b) { return a.x == b.x && a.y == b.y; };
	const bool opened = IsAnythingToOpen(area);
	if (area == _excavation && opened == _excavation.opened && std::ranges::equal(tips, _excavation.tips, same)) return false;
	static_cast<ExcavationArea &>(_excavation) = area;
	_excavation.tips = tips;
	_excavation.opened = opened;
	return true;
}

/** Put an edge around a place, as far as the map reaches. @param length How long it is to be. @param end The last row of squares of the map. */
static void PlaceEdge(int first, int last, int length, int end, int &from, int &to)
{
	from = Clamp((first + last + 1 - length) / 2, 1, std::max(1, end - length));
	to = std::min(from + length - 1, end - 1);
}

/** Open the land anew, around what lies at a place on the level one looks at: around a station with all its platforms, otherwise around the square. */
static void OpenExcavation(TileIndex tile)
{
	static constexpr int MARGIN = 10; ///< So many squares there are on each side of a station at least.
	const int x = TileX(tile), y = TileY(tile), least = GetNewExcavation(x, y), more = GetMoreForDepth(x, y, _rail_slice_level);
	const std::optional<ExcavationArea> platforms = GetPlatformsBelow(tile);
	const ExcavationArea thing = platforms.value_or(ExcavationArea{x, y, x, y});
	auto length = [&](int of_thing) { return platforms.has_value() ? std::max(least, std::min(of_thing + 2 * (MARGIN + more), std::max(GetLargestExcavation(), of_thing + 2))) : least; };

	_excavation.open = true;
	_excavation.level = _rail_slice_level;
	PlaceEdge(thing.left, thing.right, length(thing.LengthX()), Map::MaxX(), _excavation.wanted.left, _excavation.wanted.right);
	PlaceEdge(thing.top, thing.bottom, length(thing.LengthY()), Map::MaxY(), _excavation.wanted.top, _excavation.wanted.bottom);
	SettleExcavation();
}

/** One looks at another level: the opened land stays where it is, and is a little larger the deeper it lies. */
static void FitExcavationToLevel()
{
	ExcavationArea &e = _excavation.wanted;
	const int x = (e.left + e.right) / 2, y = (e.top + e.bottom) / 2, more = GetMoreForDepth(x, y, _rail_slice_level) - GetMoreForDepth(x, y, _excavation.level);
	auto length = [&](int now) { return Clamp<int>(now + 2 * more, std::min(now, GetSmallestExcavation()), std::max(now, GetLargestExcavation())); };
	_excavation.open = true;
	_excavation.level = _rail_slice_level;
	PlaceEdge(e.left, e.right, length(e.LengthX()), Map::MaxX(), e.left, e.right);
	PlaceEdge(e.top, e.bottom, length(e.LengthY()), Map::MaxY(), e.top, e.bottom);
	SettleExcavation();
}

/** Is the middle of the opened land to be seen in the main view? */
static bool IsExcavationInSight(const Viewport &vp)
{
	const Point middle = RemapCoords2((_excavation.left + _excavation.right + 1) * int(TILE_SIZE) / 2, (_excavation.top + _excavation.bottom + 1) * int(TILE_SIZE) / 2);
	return IsInsideBS(middle.x, vp.virtual_left, vp.virtual_width) && IsInsideBS(middle.y, vp.virtual_top, vp.virtual_height);
}

/**
 * One looks at a level below the ground. Find out which land is opened for that.
 * @param was_below Whether one has looked below the ground before, too. Then the opened land stays where it is.
 * @param at The square that the player wants to see. Without one, the land opens where it was opened last, or in the middle of the view.
 * @param anew Whether it opens around this square even if one sees the square already.
 */
void ChooseExcavation(bool was_below, TileIndex at, bool anew)
{
	if (!CanExcavate()) {
		_excavation.open = false;
		return;
	}
	const Viewport &vp = *GetMainWindow()->viewport;
	bool stays = _excavation.open && !anew;
	if (stays && at != INVALID_TILE) {
		const int x = TileX(at), y = TileY(at);
		const ExcavationArea thing = GetPlatformsBelow(at).value_or(ExcavationArea{x, y, x, y});
		stays = _excavation.Contains(thing.left, thing.top) && _excavation.Contains(thing.right, thing.bottom);
	} else if (stays) {
		stays = was_below || IsExcavationInSight(vp);
	}
	if (stays) {
		FitExcavationToLevel();
		return;
	}
	if (at == INVALID_TILE) {
		const Point middle = InverseRemapCoords2(vp.virtual_left + vp.virtual_width / 2, vp.virtual_top + vp.virtual_height / 2, true);
		at = TileVirtXY(middle.x, middle.y);
	}
	OpenExcavation(at);
}

/** Is at least one square of this part of the map opened, on which \a counts is true? */
template <typename F>
static bool MeetsExcavation(int x, int y, int w, int h, F counts)
{
	for (int ty = std::max(y, _excavation.top); ty <= std::min(y + h - 1, _excavation.bottom); ty++) {
		for (int tx = std::max(x, _excavation.left); tx <= std::min(x + w - 1, _excavation.right); tx++) {
			const TileIndex tile = TileXY(tx, ty);
			if (IsSquareAboveLevel(tile) && counts(tile)) return true;
		}
	}
	return false;
}

/** Does this bridge cross the opened land, or end there? Then it is not drawn at all. */
bool IsBridgeTakenAway(TileIndex one_end, TileIndex other_end)
{
	const TileArea bridge(one_end, other_end);
	return MeetsExcavation(TileX(bridge.tile), TileY(bridge.tile), bridge.w, bridge.h, [](TileIndex) { return true; });
}

/**
 * Does a building or a bridge stand on this square that reaches into the opened land? Nothing of such a bridge is drawn. What is left of a building is see-through: one cannot build there.
 * @param tile A square outside of the opened land.
 */
bool IsCutByExcavation(TileIndex tile)
{
	switch (GetTileType(tile)) {
		case TileType::House: {
			HouseID house = GetHouseType(tile);
			const TileIndex north = tile + GetHouseNorthPart(house);
			const BuildingFlags flags = HouseSpec::Get(house)->building_flags;
			return MeetsExcavation(TileX(north), TileY(north), flags.Any(BUILDING_2_TILES_X) ? 2 : 1, flags.Any(BUILDING_2_TILES_Y) ? 2 : 1, [](TileIndex) { return true; });
		}

		case TileType::Industry: {
			const Industry *industry = Industry::GetByTile(tile);
			const TileArea &area = industry->location;
			return MeetsExcavation(TileX(area.tile), TileY(area.tile), area.w, area.h, [industry](TileIndex t) { return industry->TileBelongsToIndustry(t); });
		}

		case TileType::Object: {
			if (_unfinished_portals.contains(tile) || _unfinished_road_portals.contains(tile) || HasExtraplanarPortal(tile)) return false;
			const TileArea &area = Object::GetByTile(tile)->location;
			return MeetsExcavation(TileX(area.tile), TileY(area.tile), area.w, area.h, [](TileIndex) { return true; });
		}

		case TileType::TunnelBridge:
			return IsBridgeTile(tile) && IsBridgeTakenAway(tile, GetOtherTunnelBridgeEnd(tile));

		default:
			return false;
	}
}

/** Draw the ground where the end of a bridge has been taken away, as if nobody had built there. */
void DrawSiteOfTakenAway(const TileInfo *ti)
{
	if (HasTileWaterGround(ti->tile) && ti->tileh == SLOPE_FLAT) {
		DrawGroundSprite(SPR_FLAT_WATER_TILE, PAL_NONE);
	} else {
		const bool desert = _settings_game.game_creation.landscape == LandscapeType::Tropic && GetTropicZone(ti->tile) == TropicZone::Desert;
		DrawGroundSprite((desert ? SPR_FLAT_SNOW_DESERT_TILE : SPR_FLAT_GRASS_TILE) + SlopeToSpriteOffset(ti->tileh), PAL_NONE);
	}
}

/** Mark the squares that will be opened when the player lets go of the handle, as the zoning marks squares. */
void DrawExcavationPlan(const TileInfo *ti)
{
	const int x = TileX(ti->tile), y = TileY(ti->tile);
	if (!_excavation_plan.shown || !_excavation_plan.area.Contains(x, y) || _excavation.Contains(x, y)) return;
	if (!IsSquareAboveLevel(ti->tile)) return;
	DrawZoningSquare(ti, _excavation_plan.wanted.Contains(x, y) ? SPR_ZONING_INNER_HIGHLIGHT_YELLOW : SPR_ZONING_INNER_HIGHLIGHT_ORANGE, true);
}

/** The edge of a cut through the picture of a vehicle: what stays is on this side of it. */
enum class CutSide : uint8_t {
	Left,
	Right,
	Below,
	Above,
	End,
};

/**
 * Cut the picture of a vehicle at an edge of the opened land.
 * @param line Where the edge crosses it, in pixels to the right of its middle, or below it.
 * @param side What stays.
 * @return Lives as long as the program: the viewport keeps it until it paints.
 */
static const SubSprite *CutAt(int line, CutSide side)
{
	static constexpr int REACH = 48;
	static constexpr auto cuts = [] {
		std::array<std::array<SubSprite, to_underlying(CutSide::End)>, 2 * REACH + 1> result{};
		for (int at = -REACH; at <= REACH; ++at) {
			result[REACH + at][to_underlying(CutSide::Left)] = {INT16_MIN, INT16_MIN, at, INT16_MAX};
			result[REACH + at][to_underlying(CutSide::Right)] = {at, INT16_MIN, INT16_MAX, INT16_MAX};
			result[REACH + at][to_underlying(CutSide::Below)] = {INT16_MIN, at, INT16_MAX, INT16_MAX};
			result[REACH + at][to_underlying(CutSide::Above)] = {INT16_MIN, INT16_MIN, INT16_MAX, at};
		}
		return result;
	}();
	return &cuts[REACH + Clamp(line, -REACH, REACH)][to_underlying(side)];
}

/**
 * When is a vehicle painted while a part of the land is opened?
 * @param v The vehicle.
 * @param below Whether it is on the level one looks at.
 * @param[out] clip Changed if an edge of the opened land cuts it.
 * @return Nothing if one does not see it.
 */
std::optional<ExcavationPart> GetExcavationPart(const Vehicle *v, bool below, const SubSprite *&clip)
{
	const Excavation &e = _excavation;
	const int x = v->x_pos, y = v->y_pos, size = TILE_SIZE;
	const int tx = Clamp(x / size, 0, int(Map::MaxX()) - 1), ty = Clamp(y / size, 0, int(Map::MaxY()) - 1);
	const int left = e.left * size, top = e.top * size, right = (e.right + 1) * size, bottom = (e.bottom + 1) * size;

	/* How far it reaches from its middle: along its way half its length, and hardly anything to the side. */
	static constexpr int HIGH = 11;
	const bool upright = v->direction == Direction::N || v->direction == Direction::S; // It moves straight up or down on the screen.
	int reach_x = 6, reach_y = 6;
	if (IsValidDirection(v->direction) && IsDiagonalDirection(v->direction)) {
		const bool along_x = DiagDirToAxis(DirToDiagDir(v->direction)) == Axis::X;
		const int half = v->type == VehicleType::Ship ? 16 : 9;
		reach_x = along_x ? half : 0;
		reach_y = along_x ? 0 : half;
	}

	if (below) {
		/* It goes on behind the walls, which cut it, and below the land in front, which covers it. */
		if (x < left - reach_x || y < top - reach_y || x >= right + size || y >= bottom + size) return std::nullopt;
		if (x - left < reach_x) {
			clip = upright ? CutAt(2 * (left - x) - HIGH, CutSide::Below) : CutAt(2 * (x - left), CutSide::Left);
		} else if (y - top < reach_y) {
			clip = upright ? CutAt(2 * (top - y) - HIGH, CutSide::Below) : CutAt(2 * (top - y), CutSide::Right);
		}
		return ExcavationPart::Inside;
	}

	const bool flies = (v->type == VehicleType::Aircraft || v->type == VehicleType::Disaster) && !v->vehstatus.Test(VehState::Shadow) && v->z_pos > GetTileMaxPixelZ(TileXY(tx, ty)) + int(TILE_HEIGHT);
	const ExcavationPart part = GetExcavationPart(tx, ty);
	if (flies) return part == ExcavationPart::Behind ? ExcavationPart::Behind : ExcavationPart::InFront;

	if (v->type != VehicleType::Aircraft && v->type != VehicleType::Effect && v->tile < Map::Size() && IsTileType(v->tile, TileType::TunnelBridge) && IsBridgeTile(v->tile) &&
			IsBridgeTakenAway(v->tile, GetOtherTunnelBridgeEnd(v->tile))) return std::nullopt;
	if (IsSquareOpened(TileXY(tx, ty))) return std::nullopt;

	if (v->type != VehicleType::Effect) {
		const bool beside_x = y >= top && y < bottom, beside_y = x >= left && x < right;
		if (beside_x && x < left && left - x < reach_x) clip = upright ? CutAt(2 * (left - x), CutSide::Above) : CutAt(2 * (x - left), CutSide::Right);
		if (beside_x && x >= right && x - right < reach_x) clip = upright ? CutAt(2 * (right - x) - HIGH, CutSide::Below) : CutAt(2 * (x - right), CutSide::Left);
		if (beside_y && y < top && top - y < reach_y) clip = upright ? CutAt(2 * (top - y), CutSide::Above) : CutAt(2 * (top - y), CutSide::Left);
		if (beside_y && y >= bottom && y - bottom < reach_y) clip = upright ? CutAt(2 * (bottom - y) - HIGH, CutSide::Below) : CutAt(2 * (bottom - y), CutSide::Right);
	}
	return part;
}

/** Is this square water, whatever floats or stands in it? */
static bool IsWaterBehind(TileIndex tile)
{
	return HasTileWaterGround(tile) && !IsCoastTile(tile);
}

/** How many levels deep is the water on this square? On land it is 0. */
int GetDepthOfWater(TileIndex tile)
{
	return IsWaterBehind(tile) ? _settings_client.gui.excavation_water_depth : 0;
}

static constexpr int FENCE_SHADOW = 72; ///< How much further down on the screen a shadow reaches when a fence stands on the wall.

/** How far down on the screen the shadow reaches that a wall of this height throws, with the fence on it if it has one. */
static int GetThrownShadow(int high, bool fence)
{
	return Clamp(high, 0, 4 * LEVEL) + (fence ? FENCE_SHADOW : 0);
}

/**
 * Get the walls at the two back edges of the opened land. Where the land is no higher than the floor there is none.
 * @param dpi The part of the screen that is painted.
 */
std::vector<ExcavationWall> GetExcavationWalls(const DrawPixelInfo &dpi)
{
	std::vector<ExcavationWall> walls;
	const Excavation &e = _excavation;
	const int width = 2 * TILE_SIZE * ZOOM_BASE;
	const TileIndex corner = TileXY(e.left, e.top);
	auto is_high = [](TileIndex corner) { return int(TileHeight(corner)) > GetUndergroundCorner(_rail_slice_level, corner); };
	const int corner_high = is_high(corner) ? (int(TileHeight(corner)) - GetUndergroundCorner(_rail_slice_level, corner)) * LEVEL : 0;
	const int corner_shadow = GetThrownShadow(corner_high, corner_high > 0 && !IsWaterBehind(TileAddByDiagDir(corner, DiagDirection::NE)));
	auto is_wall = [&](TileIndex inside, TileIndex left_corner, TileIndex right_corner) { return IsSquareAboveLevel(inside) && (is_high(left_corner) || is_high(right_corner)); };
	/* Has the edge at the upper right a fence beside this row of squares? */
	auto has_fence = [&](int y) {
		if (y < e.top || y > e.bottom) return corner_high > 0 && y < e.top; // At the top corner the shadow falls on the other wall.
		const TileIndex inside = TileXY(e.left, y);
		return is_wall(inside, inside, TileXY(e.left, y + 1)) && !IsWaterBehind(TileAddByDiagDir(inside, DiagDirection::NE));
	};

	auto add = [&](TileIndex inside, TileIndex left_corner, TileIndex right_corner, DiagDirection outward, int along) {
		if (!is_wall(inside, left_corner, right_corner)) return;
		auto at = [](TileIndex corner, int level) { return RemapCoords(TileX(corner) * TILE_SIZE, TileY(corner) * TILE_SIZE, level * int(TILE_HEIGHT)); };
		const int surface_left = TileHeight(left_corner), surface_right = TileHeight(right_corner);
		const int floor_left = GetUndergroundCorner(_rail_slice_level, left_corner), floor_right = GetUndergroundCorner(_rail_slice_level, right_corner);

		ExcavationWall wall{at(left_corner, 0).x, at(right_corner, 0).x, at(left_corner, std::max(surface_left, floor_left)).y, at(right_corner, std::max(surface_right, floor_right)).y,
				at(left_corner, floor_left).y, at(right_corner, floor_right).y, along, (outward == DiagDirection::NE ? e.bottom - e.top + 1 : e.right - e.left + 1) * width, corner_shadow, GetDepthOfWater(TileAddByDiagDir(inside, outward)) * LEVEL, outward == DiagDirection::NE};
		if (wall.faces_left && wall.water == 0) {
			wall.fence_begins = !has_fence(TileY(inside) - 1);
			wall.fence_ends = !has_fence(TileY(inside) + 1);
		}
		const int beside = wall.fence_begins ? 2 * GetThrownShadow(4 * LEVEL, true) : 0;
		if (wall.right < dpi.left || wall.left - beside > dpi.left + dpi.width) return;
		if (std::min(wall.top_left, wall.top_right) - 5 * LEVEL > dpi.top + dpi.height || std::max(wall.bottom_left, wall.bottom_right) + 7 * LEVEL < dpi.top) return;
		walls.push_back(wall);
	};

	for (int x = e.right; x >= e.left; x--) add(TileXY(x, e.top), TileXY(x + 1, e.top), TileXY(x, e.top), DiagDirection::NW, (x + 1 - e.left) * width);
	for (int y = e.top; y <= e.bottom; y++) add(TileXY(e.left, y), TileXY(e.left, y), TileXY(e.left, y + 1), DiagDirection::NE, (y - e.top) * width);
	return walls;
}

/** Get the colour of a wall. Without the picture it is plain brown, darker below, with a line for every level. */
static Colour GetEarth(const LargePicture::Size &picture, int along, int depth, uint zoom)
{
	if (picture.pixels != nullptr) return picture.GetInRow(along, std::min(depth >> picture.shift, picture.height - 1));
	const int light = depth % LEVEL < 4 << (zoom / 2) ? 84 : 100;
	return Colour(std::max(0, 132 * light / 100 - depth / 16), std::max(0, 97 * light / 100 - depth / 20), std::max(0, 60 * light / 100 - depth / 24));
}

static Colour Shade(Colour colour, int percent)
{
	return Colour(std::min(255, colour.r * percent / 100), std::min(255, colour.g * percent / 100), std::min(255, colour.b * percent / 100));
}

/** Call a function for every column of a wall that is on the painted part of the screen: with its place on the screen, along the piece of wall in thousandths, and along the wall. */
template <typename F>
static void ForEachWallColumn(const ExcavationWall &wall, const DrawPixelInfo &dpi, F column)
{
	const int step = 1 << to_underlying(dpi.zoom);
	const int first = GetFirstStep(wall.left - dpi.left, step), last = std::min(dpi.width, wall.right - dpi.left);
	for (int i = first; i * step < last; i++) {
		const int vx = dpi.left + i * step - wall.left;
		column(i, vx, wall.faces_left ? wall.along + vx : wall.along - vx);
	}
}

static int Between(int left, int right, int at, int width)
{
	return left + (right - left) * at / width;
}

/** Paint the fence, the bank of earth and the walls, before everything that stands or lies in the hole. */
void PaintExcavationWalls(const std::vector<ExcavationWall> &walls, const DrawPixelInfo &dpi)
{
	Blitter *blitter = BlitterFactory::GetCurrentBlitter();
	if (walls.empty() || blitter->GetScreenDepth() != 32) return;
	static constexpr int ABOVE = ZOOM_BASE + 1;
	const uint zoom = to_underlying(dpi.zoom);
	const int step = 1 << zoom;
	const LargePicture::Size earth = _wall_earth.IsThere() ? _wall_earth.GetSize(zoom) : LargePicture::Size{};
	const LargePicture::Size fence = _fence.IsThere() ? _fence.GetSize(zoom) : LargePicture::Size{}, bank = _bank.IsThere() ? _bank.GetSize(zoom) : LargePicture::Size{};

	for (const ExcavationWall &wall : walls) {
		const int width = wall.right - wall.left, light = wall.faces_left ? 84 : 112;
		ForEachWallColumn(wall, dpi, [&](int i, int at, int along) {
			const int ground = Between(wall.top_left, wall.top_right, at, width), foot = Between(wall.bottom_left, wall.bottom_right, at, width);

			/* What is written on the fence is read from the left on both sides. */
			auto stand = [&](const LargePicture::Size &picture, int below) {
				if (picture.pixels == nullptr || wall.water != 0) return;
				const int top = ground - (picture.height << picture.shift) + below;
				for (int j = GetFirstStep(top - dpi.top, step); j * step < dpi.height && dpi.top + j * step < ground + below; j++) {
					const int row = (dpi.top + j * step - top) >> picture.shift;
					if (row < 0 || row >= picture.height) continue;
					const Colour colour = picture.GetInRow(wall.faces_left ? along : -along, row);
					if (colour.a == 0) continue;
					const Colour below_it = blitter->GetPixel32(dpi.dst_ptr, i, j);
					auto mix = [&](uint8_t over, uint8_t under) { return uint8_t((std::min(255, over * (light + 100) / 200) * colour.a + under * (255 - colour.a)) / 255); };
					blitter->SetPixel32(dpi.dst_ptr, i, j, PixelColour{0}, Colour(mix(colour.r, below_it.r), mix(colour.g, below_it.g), mix(colour.b, below_it.b)).data);
				}
			};
			stand(fence, 0);

			/* The pictures of the water end a little too early, so its edge begins above the line. */
			for (int j = GetFirstStep(ground - (wall.water != 0 ? ABOVE : 0) - dpi.top, step); j * step < dpi.height && dpi.top + j * step < foot; j++) {
				const int deep = std::max(0, dpi.top + j * step - ground);
				Colour colour = GetEarth(earth, along, deep, zoom);
				if (deep < wall.water) {
					const int part = 100 * deep / wall.water;
					colour = Colour(74 - 46 * part / 100, 114 - 62 * part / 100, 128 - 62 * part / 100);
					if (deep < 3) colour = Shade(colour, 145);
					if (((along + 3 * deep) >> 5) % 7 == 0) colour = Shade(colour, 106);
				} else if (wall.water != 0 && deep < wall.water + 12) {
					colour = Colour(158, 138, 98);
				}
				blitter->SetPixel32(dpi.dst_ptr, i, j, PixelColour{0}, Shade(colour, light).data);
			}
			stand(bank, std::min(16, foot - ground));
		});
	}
}

/** How bright is the floor at a place, in percent? The light comes from the right, as on the land. On a slope it is brighter above than at the foot, which makes it look round. */
static int GetFloorLight(const GroundShape::Place &place)
{
	const int along_x = place.plane->along_x, along_y = place.plane->along_y, light = 100 + 20 * along_x / LEVEL - 24 * along_y / LEVEL;
	return along_x == 0 && along_y == 0 ? light : light - 9 + int(18 * place.high / LEVEL);
}

/** A rough line: smooth random numbers from 0 to 1 for the places of the world, in the numbers of the viewport. */
static float Roughness(int x, int y)
{
	auto layer = [x, y](int size, uint32_t salt) {
		auto at = [salt](int cx, int cy) { uint32_t h = cx * 374761393u + cy * 668265263u + salt; h = (h ^ (h >> 13)) * 1274126177u; return ((h ^ (h >> 16)) & 0xFFFF) / 65535.f; };
		const int cx = DivTowardsNegativeInf(x, size), cy = DivTowardsNegativeInf(y * 2, size);
		float u = float(x - cx * size) / size, v = float(y * 2 - cy * size) / size;
		u = u * u * (3 - 2 * u); v = v * v * (3 - 2 * v);
		return (at(cx, cy) * (1 - u) + at(cx + 1, cy) * u) * (1 - v) + (at(cx, cy + 1) * (1 - u) + at(cx + 1, cy + 1) * u) * v;
	};
	return layer(46, 7) * .6f + layer(15, 91) * .4f;
}

/**
 * Paint a piece of the floor with the picture of the earth, in place of the sprite of bare land. The picture lies over it like a carpet: what one sees depends only on the place in
 * the world, so it goes on over every edge, also where the floor goes up or down.
 * @param image The sprite.
 * @param x The top corner of the square, in the numbers of the viewport.
 * @param y The same, at the height of the lowest corner.
 * @param dpi The part of the screen that is painted.
 * @return Whether it is bare land, and painted.
 */
bool PaintExcavationFloor(SpriteID image, int x, int y, const DrawPixelInfo &dpi)
{
	static constexpr int HALF_WIDTH = GroundShape::HALF_WIDTH, HEIGHT = GroundShape::HEIGHT, SLOPES = 19;
	if (image < SPR_FLAT_BARE_LAND || image >= SPR_FLAT_BARE_LAND + SLOPES || !HasExcavation() || !_floor.IsThere()) return false;
	Blitter *blitter = BlitterFactory::GetCurrentBlitter();
	if (blitter->GetScreenDepth() != 32) return false;
	if (x + HALF_WIDTH < dpi.left || x - HALF_WIDTH > dpi.left + dpi.width || y + HEIGHT < dpi.top || y - 2 * LEVEL > dpi.top + dpi.height) return true;

	const GroundShape &piece = GroundShape::Get(image - SPR_FLAT_BARE_LAND);

	/* The same place on the screen can belong to squares of several heights. Without one that fits it is the level one looks at. */
	int level = _rail_slice_level;
	for (int other : {level, level - 1, level + 1, level - 2, level + 2}) {
		const int across = x / HALF_WIDTH, down = (y + other * LEVEL) / (HEIGHT / 2); // y - x and y + x, in squares.
		if ((y + other * LEVEL) % (HEIGHT / 2) != 0 || ((across + down) & 1) != 0) continue;
		const int tx = (down - across) / 2, ty = (down + across) / 2;
		if (tx < 0 || ty < 0 || tx >= int(Map::MaxX()) || ty >= int(Map::MaxY()) || GetUndergroundGround(_rail_slice_level, TileXY(tx, ty)).second != other) continue;
		level = other;
		break;
	}

	const uint zoom = to_underlying(dpi.zoom);
	const LargePicture::Size picture = _floor.GetSize(zoom), blurred = _floor.GetSize(LargePicture::SIZES - 1);
	const GridLines grid(zoom);
	const int step = 1 << zoom, flat = y + level * LEVEL;

	/* At the end of a hill only the land above the level is opened, with a rough edge as of turf that was cut off. */
	if (const int row = (y + level * LEVEL) / (HEIGHT / 2), across = x / HALF_WIDTH; image == SPR_FLAT_BARE_LAND && ((across + row) & 1) == 0) {
		const int tx = (row - across) / 2, ty = (row + across) / 2;
		if (tx > 0 && ty > 0 && tx < int(Map::MaxX()) && ty < int(Map::MaxY()) && IsSquareAtRim(TileXY(tx, ty))) {
			const auto [slope, low] = GetTileSlopeZ(TileXY(tx, ty));
			const GroundShape land(slope);
			for (int i = GetFirstStep(x - HALF_WIDTH - dpi.left, step); i * step < dpi.width && dpi.left + i * step < x + HALF_WIDTH; i++) {
				const int aside = dpi.left + i * step - x, first = abs(aside) / 2;
				const GroundShape::Column column = land.GetColumn(aside);
				for (int j = GetFirstStep(y + first - dpi.top, step); j * step < dpi.height && dpi.top + j * step < y + HEIGHT - first + step; j++) {
					const int down = std::min(dpi.top + j * step - y, HEIGHT - first);
					const float high = column.GetHeight(down) + (low - level) * LEVEL - 1.2f - 6.5f * Roughness(x + aside, flat + down);
					if (high <= 0) continue;
					const int light = high < 3.2f ? 42 + int(high * 9) : std::min(100, 74 + int(high * 2));
					blitter->SetPixel32(dpi.dst_ptr, i, j, PixelColour{0}, Shade(picture.Get(x + aside, flat + down), light).data);
				}
			}
			return true;
		}
	}

	for (int i = GetFirstStep(x - HALF_WIDTH - dpi.left, step); i * step < dpi.width && dpi.left + i * step < x + HALF_WIDTH; i++) {
		const int aside = dpi.left + i * step - x;
		const GroundShape::Column column = piece.GetColumn(aside);
		const int last = int(std::floor(column.last)) + step; // One step more at the end, or there is a gap to the next square.
		for (int j = GetFirstStep(y + int(std::floor(column.first)) - dpi.top, step); j * step < dpi.height && dpi.top + j * step < y + last; j++) {
			const GroundShape::Place place = column.Get(dpi.top + j * step - y);
			const int px = x + aside, py = flat + int(std::floor(place.down)), light = GetFloorLight(place);
			Colour c = Shade(picture.Get(px, py), light);
			if (grid.AreSeen()) {
				if (const float cover = grid.GetCover((place.down - aside / 2.f) / HEIGHT, (place.down + aside / 2.f) / HEIGHT); cover > 0) c = grid.Draw(c, cover, GetBrightness(blurred.Get(px, py)) * light / 100);
			}
			blitter->SetPixel32(dpi.dst_ptr, i, j, PixelColour{0}, c.data);
		}
	}
	return true;
}

/**
 * Paint the shadow on the floor at the foot of the walls, over the bare floor and before what stands on it. The light comes from the right, as for everything in the world, so
 * the wall at the upper right throws a long shadow to the left; at the top corner it falls below the other wall, and at the far end it begins at the corner of the hole.
 * Where a fence begins or ends on the way, as at the shore of a lake, so does its shadow.
 */
void PaintExcavationShadows(const std::vector<ExcavationWall> &walls, const DrawPixelInfo &dpi)
{
	Blitter *blitter = BlitterFactory::GetCurrentBlitter();
	if (walls.empty() || blitter->GetScreenDepth() != 32) return;
	const int step = 1 << to_underlying(dpi.zoom);

	for (const ExcavationWall &wall : walls) {
		const int width = wall.right - wall.left;
		ForEachWallColumn(wall, dpi, [&](int i, int at, int along) {
			const int foot = Between(wall.bottom_left, wall.bottom_right, at, width), high = foot - Between(wall.top_left, wall.top_right, at, width);
			const int close = Clamp(high, 0, 3 * LEVEL) * 2 / 3 + 8;
			int thrown = wall.faces_left ? std::min(GetThrownShadow(high, wall.water == 0), (wall.length - along) / 2) : std::max(0, wall.corner_shadow - along);
			if (wall.fence_ends) thrown = std::min(thrown, std::max(wall.bottom_right - wall.top_right, (width - at) / 2));
			const int reach = std::max(close, thrown), soft = std::min(thrown, 20);
			for (int j = GetFirstStep(foot - dpi.top, step); j * step < dpi.height && dpi.top + j * step < foot + reach; j++) {
				const int below = dpi.top + j * step - foot;
				int light = below < close ? 58 + 42 * below / close : 100;
				if (below < thrown) light = std::min(light, below < thrown - soft ? 70 : 100 - 30 * (thrown - below) / std::max(1, soft));
				if (light == 100) continue;
				blitter->SetPixel32(dpi.dst_ptr, i, j, PixelColour{0}, Shade(blitter->GetPixel32(dpi.dst_ptr, i, j), light).data);
			}
		});

		if (!wall.fence_begins) continue;
		/* The shadow of the first post lies on a line to the left, that of the upper end of the fence goes up to it. */
		const int high = Clamp(wall.bottom_left - wall.top_left, 0, 4 * LEVEL), reach = 2 * (high + FENCE_SHADOW);
		for (int i = GetFirstStep(wall.left - reach - dpi.left, step); i * step < dpi.width && dpi.left + i * step < wall.left; i++) {
			const int beside = wall.left - dpi.left - i * step, last = (reach - beside) / 2;
			const int first = std::max(wall.along == 0 ? beside / 2 : 0, high - beside / 2); // At the top corner the other edge of the hole goes down to the left.
			for (int j = GetFirstStep(wall.bottom_left + first - dpi.top, step); j * step < dpi.height && dpi.top + j * step < wall.bottom_left + last; j++) {
				const int below = dpi.top + j * step - wall.bottom_left;
				const int light = 100 - std::min(30 * (last - below) / 20, std::min(30, 5 * (below - first + 1)));
				blitter->SetPixel32(dpi.dst_ptr, i, j, PixelColour{0}, Shade(blitter->GetPixel32(dpi.dst_ptr, i, j), std::max(70, light)).data);
			}
		}
	}
}

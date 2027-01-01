/*
 * This file is part of OpenTTD.
 * OpenTTD is free software; you can redistribute it and/or modify it under the terms of the GNU General Public License as published by the Free Software Foundation, version 2.
 * OpenTTD is distributed in the hope that it will be useful, but WITHOUT ANY WARRANTY; without even the implied warranty of MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.
 * See the GNU General Public License for more details. You should have received a copy of the GNU General Public License along with OpenTTD. If not, see <https://www.gnu.org/licenses/old-licenses/gpl-2.0>.
 */


/** @file below_ground.cpp Finding what lies below the ground: the way there from windows and labels, the pins in the titles of windows, and the frame around the tiles of a station. */

#include "stdafx.h"
#include "below_ground.h"

#include "blitter/factory.hpp"
#include "bridge_map.h"
#include "company_func.h"
#include "depot_base.h"
#include "excavation.h"
#include "gfx_func.h"
#include "gui.h"
#include "landscape.h"
#include "progress.h"
#include "roadveh.h"
#include "route_line.h"
#include "settings_type.h"
#include "slope_func.h"
#include "station_base.h"
#include "station_map.h"
#include "strings_func.h"
#include "timer/timer.h"
#include "timer/timer_window.h"
#include "toolbar_icons.h"
#include "train.h"
#include "underground_rail.h"
#include "underground_road.h"
#include "viewport_func.h"
#include "waypoint_base.h"
#include "window_func.h"
#include "window_gui.h"
#include "zoom_func.h"

#include "table/strings.h"

#include "safeguards.h"

/**
 * Show a place below the ground. Every pin, label and button that leads below the ground comes here.
 * @param tile The tile in the middle of the view.
 * @param level The level, in the height levels of the map.
 * @param own_view Whether to open a small view of its own, instead of moving the main one.
 */
void ShowBelowGround(TileIndex tile, int level, bool own_view)
{
	const int z = level * static_cast<int>(TILE_HEIGHT);
	if (own_view) {
		ShowExtraViewportWindow(tile, z);
	} else {
		Window *main = GetMainWindow();
		/* The map from far away cannot show what is below the ground. A view that is near already stays as near. */
		if (main->viewport->zoom >= ZoomLevel::DrawMap) {
			while (main->viewport->zoom > ZoomLevel::Normal && DoZoomInOutWindow(ZOOM_IN, main)) {}
		}
		ScrollMainWindowTo(TileX(tile) * TILE_SIZE + TILE_SIZE / 2, TileY(tile) * TILE_SIZE + TILE_SIZE / 2, z);
	}
	/* Moving the view comes first: when it followed a vehicle, that brings back the level from before. */
	SetUndergroundRailView(true, level, tile);
}

/**
 * Show a place on the surface, and the surface itself when the view is below the ground. The pins of everything that could lie below the ground come here.
 * @param tile The tile in the middle of the view.
 * @param own_view Whether to open a small view of its own, instead of moving the main one.
 * @param z The height in pixels, or -1 for that of the land.
 */
void ShowOnSurface(TileIndex tile, bool own_view, int z)
{
	if (own_view) {
		ShowExtraViewportWindow(tile, z);
	} else {
		ScrollMainWindowTo(TileX(tile) * TILE_SIZE + TILE_SIZE / 2, TileY(tile) * TILE_SIZE + TILE_SIZE / 2, z);
	}
	SetUndergroundRailView(false, _rail_slice_level);
}

/**
 * Show a place, wherever it lies.
 * @param place The place.
 * @param own_view Whether to open a small view of its own, instead of moving the main one.
 */
void ShowMapPlace(const MapPlace &place, bool own_view)
{
	if (place.IsBelow()) {
		ShowBelowGround(place.tile, place.level, own_view);
	} else {
		ShowOnSurface(place.tile, own_view);
	}
}

/**
 * Get the tile of a part that is nearest to its middle.
 * @return The tile.
 */
TileIndex StationPart::GetCentre() const
{
	assert(!this->tiles.empty());
	uint left = UINT_MAX, right = 0, top = UINT_MAX, bottom = 0;
	for (TileIndex tile : this->tiles) {
		left = std::min(left, TileX(tile));
		right = std::max(right, TileX(tile));
		top = std::min(top, TileY(tile));
		bottom = std::max(bottom, TileY(tile));
	}
	const TileIndex middle = TileXY((left + right) / 2, (top + bottom) / 2);
	return *std::ranges::min_element(this->tiles, {}, [middle](TileIndex tile) { return DistanceSquare(tile, middle); });
}

/**
 * Divide tiles into those that lie side by side. Tiles that only touch at a corner do not.
 * @param tiles The tiles.
 * @return The parts, in the order of their first tiles. The tiles of each are sorted.
 */
std::vector<std::vector<TileIndex>> SplitIntoParts(std::vector<TileIndex> tiles)
{
	std::ranges::sort(tiles);
	tiles.erase(std::unique(tiles.begin(), tiles.end()), tiles.end());

	std::vector<std::vector<TileIndex>> parts;
	std::vector<bool> taken(tiles.size());
	for (size_t first = 0; first < tiles.size(); first++) {
		if (taken[first]) continue;
		taken[first] = true;
		std::vector<TileIndex> part{tiles[first]};
		for (size_t i = 0; i < part.size(); i++) {
			for (DiagDirection dir = DiagDirection::Begin; dir != DiagDirection::End; dir++) {
				const TileIndex beside = AddTileIndexDiffCWrap(part[i], TileIndexDiffCByDiagDir(dir));
				if (beside == INVALID_TILE) continue;
				const auto it = std::ranges::lower_bound(tiles, beside);
				if (it == tiles.end() || *it != beside || taken[it - tiles.begin()]) continue;
				taken[it - tiles.begin()] = true;
				part.push_back(beside);
			}
		}
		std::ranges::sort(part);
		parts.push_back(std::move(part));
	}
	return parts;
}

/** What lies on the other side of each side of a tile, in the order of #OutlineSide::side. */
static constexpr TileIndexDiffC _side_neighbours[] = {{0, -1}, {1, 0}, {0, 1}, {-1, 0}};

/** The corner where each side of a tile begins. It ends where the next one begins. */
static constexpr TileIndexDiffC _side_corners[] = {{0, 0}, {1, 0}, {1, 1}, {0, 1}};

/**
 * Get the lines around tiles that lie side by side: one around all of them, and one around each hole.
 * @param tiles The tiles, sorted.
 * @return The lines. The sides of each follow each other, and the last one ends where the first one begins.
 */
std::vector<std::vector<OutlineSide>> GetOutline(const std::vector<TileIndex> &tiles)
{
	auto is_open = [&tiles](TileIndex tile, uint8_t side) {
		const TileIndex beside = AddTileIndexDiffCWrap(tile, _side_neighbours[side]);
		return beside == INVALID_TILE || !std::ranges::binary_search(tiles, beside);
	};

	std::vector<std::vector<OutlineSide>> lines;
	std::vector<uint8_t> done(tiles.size()); // One bit for each side.
	auto index = [&tiles](TileIndex tile) { return std::ranges::lower_bound(tiles, tile) - tiles.begin(); };
	for (size_t i = 0; i < tiles.size(); i++) {
		for (uint8_t first = 0; first < 4; first++) {
			if (HasBit(done[i], first) || !is_open(tiles[i], first)) continue;
			std::vector<OutlineSide> line;
			TileIndex tile = tiles[i];
			uint8_t side = first;
			while (!HasBit(done[index(tile)], side)) {
				SetBit(done[index(tile)], side);
				line.push_back({tile, side});
				const uint8_t next = (side + 1) % 4;
				if (is_open(tile, next)) {
					side = next; // Around the corner of this tile, also where another one touches it there.
					continue;
				}
				/* Straight on along the next tile, or into the corner between it and one more. */
				const TileIndex ahead = AddTileIndexDiffCWrap(tile, _side_neighbours[next]);
				if (is_open(ahead, side)) {
					tile = ahead;
				} else {
					tile = AddTileIndexDiffCWrap(ahead, _side_neighbours[side]);
					side = (side + 3) % 4;
				}
			}
			lines.push_back(std::move(line));
		}
	}
	return lines;
}

/**
 * Get the parts of a station or a waypoint.
 * @param st The station or waypoint.
 * @return The parts: first those on the surface and on bridges, then those below the ground, the highest level first.
 */
std::vector<StationPart> GetStationParts(const BaseStation &st)
{
	std::vector<StationPart> parts;
	std::vector<TileIndex> rail, road;
	auto add = [&](int16_t level, bool deck, std::vector<TileIndex> tiles) {
		for (std::vector<TileIndex> &part : SplitIntoParts(std::move(tiles))) {
			auto has = [&part](const std::vector<TileIndex> &kind) { return std::ranges::any_of(kind, [&part](TileIndex tile) { return std::ranges::binary_search(part, tile); }); };
			const bool has_rail = has(rail);
			const bool has_road = has(road);
			parts.push_back({level, deck, has_rail, has_road, std::move(part)});
		}
		rail.clear();
		road.clear();
	};

	std::vector<TileIndex> tiles;
	if (!st.rect.IsEmpty()) {
		for (TileIndex tile : TileArea(TileXY(st.rect.left, st.rect.top), TileXY(st.rect.right, st.rect.bottom))) {
			if (!IsTileType(tile, TileType::Station) || GetStationIndex(tile) != st.index) continue;
			tiles.push_back(tile);
			if (HasStationRail(tile)) rail.push_back(tile);
			if (IsAnyRoadStopTile(tile)) road.push_back(tile);
		}
	}
	add(MapPlace::SURFACE, false, std::move(tiles));

	if (Station::IsExpected(&st)) {
		const Station *station = Station::From(&st);
		rail = station->bridge_platform_tiles;
		road = station->bridge_road_stop_tiles;
		tiles = rail;
		tiles.insert(tiles.end(), road.begin(), road.end());
	} else {
		tiles = Waypoint::From(&st)->bridge_waypoint_tiles;
	}
	add(MapPlace::SURFACE, true, std::move(tiles));

	for (int16_t level : st.buried_levels | std::views::reverse) {
		tiles.clear();
		auto collect = [&](const auto &pieces, std::vector<TileIndex> &kind) {
			for (auto it = pieces.lower_bound({level, TileIndex{}}); it != pieces.end() && it->first.first == level; ++it) {
				if (it->second.facility != st.index.base()) continue;
				kind.push_back(it->first.second);
				tiles.push_back(it->first.second);
			}
		};
		collect(_buried_tracks, rail);
		collect(_buried_roads, road);
		add(level, false, std::move(tiles));
	}
	return parts;
}

/**
 * Get the parts of a station or a waypoint that lie below the ground.
 * @param st The station or waypoint.
 * @return The parts, the highest level first.
 */
std::vector<StationPart> GetStationPartsBelow(const BaseStation &st)
{
	if (st.buried_levels.empty()) return {};
	std::vector<StationPart> parts = GetStationParts(st);
	std::erase_if(parts, [](const StationPart &part) { return !part.IsBelow(); });
	return parts;
}

/**
 * Count the levels from the surface of a place down to what lies below it.
 * @param tile The tile.
 * @param level The level, in the height levels of the map.
 * @return 1 for the first level below the ground, 2 for the next one.
 */
int GetDepthBelowGround(TileIndex tile, int level)
{
	return std::max(1, static_cast<int>(GetTileMaxZ(tile)) - level);
}

/**
 * Get the tile on the surface to show for a station or a waypoint that has a part below the ground.
 * @param st The station or waypoint.
 * @param usual The tile that is shown for one without such a part.
 * @return The same tile, or if the station has nothing there on the surface, the middle of its nearest part that does lie there.
 */
static TileIndex GetSurfaceTile(const BaseStation &st, TileIndex usual)
{
	if (st.buried_levels.empty()) return usual;
	TileIndex nearest = INVALID_TILE;
	for (const StationPart &part : GetStationParts(st)) {
		if (part.IsBelow()) continue;
		if (std::ranges::binary_search(part.tiles, usual)) return usual;
		const TileIndex centre = part.GetCentre();
		if (nearest == INVALID_TILE || DistanceSquare(centre, usual) < DistanceSquare(nearest, usual)) nearest = centre;
	}
	return nearest == INVALID_TILE ? usual : nearest;
}

/**
 * Get the place where vehicles of a type stop at a station or a waypoint.
 * @param st The station or waypoint.
 * @param type The type of the vehicles.
 * @return The place on the surface, or the first one below the ground if they do not stop on the surface.
 */
MapPlace GetStopPlace(const BaseStation &st, VehicleType type)
{
	if (st.buried_levels.empty()) return {st.xy};
	auto stops_here = [type](const StationPart &part) {
		if (type == VehicleType::Train) return part.rail;
		if (type == VehicleType::Road) return part.road;
		return !part.IsBelow();
	};
	for (const StationPart &part : GetStationParts(st)) {
		if (!stops_here(part)) continue;
		if (!part.IsBelow()) break;
		return {part.GetCentre(), part.level};
	}
	return {GetSurfaceTile(st, st.xy)};
}

/**
 * Get the place where a vehicle goes now.
 * @param v The vehicle.
 * @return The place. The tile is invalid if the vehicle has no destination.
 */
MapPlace GetOrderPlace(const Vehicle &v)
{
	const MapPlace place{v.current_order.GetLocation(&v)};
	if (place.tile == INVALID_TILE) return place;

	switch (v.current_order.GetType()) {
		case OT_GOTO_WAYPOINT:
		case OT_GOTO_STATION:
		case OT_IMPLICIT: {
			if (v.current_order.IsExternalFlightOrder()) return place;
			const BaseStation *st = BaseStation::GetIfValid(v.current_order.GetDestination().ToStationID());
			return st == nullptr ? place : GetStopPlace(*st, v.type);
		}

		case OT_GOTO_DEPOT: {
			if (v.type == VehicleType::Aircraft) return place;
			const Depot *depot = Depot::GetIfValid(v.current_order.GetDestination().ToDepotID());
			return depot == nullptr || !depot->IsBuried() ? place : MapPlace{depot->xy, depot->buried_level};
		}

		default:
			return place;
	}
}

/**
 * Get the level of a vehicle that is below the ground.
 * @param v The front of the vehicle.
 * @return The level, or #MapPlace::SURFACE.
 */
int16_t GetVehicleLevel(const Vehicle &v)
{
	if (v.type == VehicleType::Road) return RoadVehicle::From(&v)->buried_level;
	if (v.type != VehicleType::Train) return MapPlace::SURFACE;
	const Train *train = Train::From(&v);
	if (!train->flags.Test(VehicleRailFlag::ShelteredInBuriedDepot) && !IsTrainInsideRailTunnel(train)) return MapPlace::SURFACE;
	return static_cast<int16_t>(GetUndergroundDisplayLevel(train->z_pos));
}

/**
 * Show a part of a station below the ground, and say for a moment at the mouse pointer which one it is.
 * @param parts All parts below the ground.
 * @param number The number of the part, counted from 0.
 * @param own_view Whether to open a small view of its own, instead of moving the main one.
 */
static void ShowStationPart(const std::vector<StationPart> &parts, size_t number, bool own_view)
{
	const StationPart &part = parts[number];
	const TileIndex tile = part.GetCentre();
	ShowBelowGround(tile, part.level, own_view);

	const int depth = GetDepthBelowGround(tile, part.level);
	GuiShowTooltips(GetMainWindow(), parts.size() == 1 ? GetEncodedString(STR_BELOW_GROUND_LEVEL, depth) : GetEncodedString(STR_BELOW_GROUND_PART, number + 1, parts.size(), depth), TooltipCloseCondition::Timed);
}

/**
 * Open the ground at the first level of the station whose label is below the mouse pointer.
 * @return \c false if there is none, or if it has nothing below the ground.
 */
bool ShowStationOfLabelBelowGround()
{
	Window *w = FindWindowFromPt(_cursor.pos.x, _cursor.pos.y);
	const Viewport *vp = w == nullptr ? nullptr : IsPtInWindowViewport(w, _cursor.pos.x, _cursor.pos.y);
	if (vp == nullptr) return false;
	const BaseStation *st = GetLabelledStation(vp, _cursor.pos.x, _cursor.pos.y);
	if (st == nullptr || !Station::IsExpected(st)) return false;
	const std::vector<StationPart> parts = GetStationPartsBelow(*st);
	if (parts.empty()) return false;
	ShowStationPart(parts, 0, false);
	return true;
}

/**
 * Get what the label of a station shows behind the name.
 * @param st The station.
 * @return Its facilities, and #LABEL_BELOW_GROUND if it has a part below the ground.
 */
uint64_t GetLabelFacilities(const BaseStation &st)
{
	return st.facilities.base() | (st.buried_levels.empty() ? 0 : LABEL_BELOW_GROUND);
}

/**
 * Give a pin in a window its picture.
 * @param w The window.
 * @param widget The pin.
 * @param below Whether it leads below the ground.
 */
void SetLocationPin(Window &w, WidgetID widget, bool below)
{
	NWidgetCore *pin = w.GetWidget<NWidgetCore>(widget);
	const SpriteID picture = below ? GetBelowGroundPin() : SPR_GOTO_LOCATION;
	if (pin->GetSprite() == picture) return;
	pin->SetSprite(picture);
	pin->SetDirty(&w);
}

static std::vector<LocationPins *> _location_pins; ///< Those of all open windows.

/**
 * Prepare the pins of a window.
 * @param window The window.
 * @param surface_selection What holds the pin for the surface.
 * @param below_selection What holds the one for below the ground.
 * @param below_pin The pin for below the ground itself.
 */
LocationPins::LocationPins(Window &window, WidgetID surface_selection, WidgetID below_selection, WidgetID below_pin) :
	window(window), surface_selection(surface_selection), below_selection(below_selection), below_pin(below_pin)
{
	_location_pins.push_back(this);
}

LocationPins::~LocationPins()
{
	std::erase(_location_pins, this);
}

/** Find out which pins the window needs. */
LocationPins::Needed LocationPins::GetNeeded() const
{
	Needed needed;
	const BaseStation *st = BaseStation::GetIfValid(this->station);
	if (st == nullptr || st->buried_levels.empty()) return needed;
	const std::vector<StationPart> parts = GetStationParts(*st);
	needed.below = std::ranges::any_of(parts, &StationPart::IsBelow);
	needed.surface = !needed.below || !std::ranges::all_of(parts, &StationPart::IsBelow);
	return needed;
}

/**
 * Show the pins that are needed. To be called while the window is laid out.
 * @param station The station or waypoint, or an invalid one if the window is about something else.
 */
void LocationPins::Init(StationID station)
{
	this->station = station;
	this->shown = this->GetNeeded();
	this->window.GetWidget<NWidgetStacked>(this->surface_selection)->SetDisplayedPlane(this->shown.surface ? 0 : SZSP_NONE);
	this->window.GetWidget<NWidgetStacked>(this->below_selection)->SetDisplayedPlane(this->shown.below ? 0 : SZSP_NONE);
	SetLocationPin(this->window, this->below_pin, true);
}

/** Lay the window out anew if it needs other pins than it has. */
void LocationPins::Refresh()
{
	if (this->window.window_class == WindowClass::Invalid || this->shown == this->GetNeeded()) return;
	this->window.ReInit();
}

/**
 * The pin for below the ground was clicked. Each click goes to the next part.
 * @param own_view Whether to open a small view of its own, instead of moving the main one.
 */
void LocationPins::ShowBelow(bool own_view)
{
	const BaseStation *st = BaseStation::GetIfValid(this->station);
	if (st == nullptr) return;
	const std::vector<StationPart> parts = GetStationPartsBelow(*st);
	if (parts.empty()) return;
	if (this->next >= parts.size()) this->next = 0;
	ShowStationPart(parts, this->next, own_view);
	this->next = (this->next + 1) % parts.size();
}

/**
 * The pin for the surface was clicked.
 * @param own_view Whether to open a small view of its own, instead of moving the main one.
 * @param usual The tile to show, if the station lies there on the surface.
 */
void LocationPins::ShowSurface(bool own_view, TileIndex usual)
{
	const BaseStation *st = BaseStation::GetIfValid(this->station);
	ShowOnSurface(st == nullptr ? usual : GetSurfaceTile(*st, usual), own_view);
}

/**
 * Say what the next click on the pin for below the ground does.
 * @param widget The widget below the mouse pointer.
 * @param close_cond When the tooltip goes.
 * @return \c false if it is another widget.
 */
bool LocationPins::ShowTooltip(WidgetID widget, TooltipCloseCondition close_cond)
{
	if (widget != this->below_pin) return false;
	const BaseStation *st = BaseStation::GetIfValid(this->station);
	if (st == nullptr) return false;
	const std::vector<StationPart> parts = GetStationPartsBelow(*st);
	if (parts.empty()) return false;
	const size_t number = this->next < parts.size() ? this->next : 0;
	const int depth = GetDepthBelowGround(parts[number].GetCentre(), parts[number].level);
	const bool is_station = Station::IsExpected(st);
	if (parts.size() == 1) {
		GuiShowTooltips(&this->window, GetEncodedString(is_station ? STR_STATION_VIEW_BELOW_TOOLTIP : STR_WAYPOINT_VIEW_BELOW_TOOLTIP, depth), close_cond);
	} else {
		GuiShowTooltips(&this->window, GetEncodedString(is_station ? STR_STATION_VIEW_BELOW_PARTS_TOOLTIP : STR_WAYPOINT_VIEW_BELOW_PARTS_TOOLTIP, number + 1, parts.size(), depth), close_cond);
	}
	return true;
}

/** A piece of a frame around the tiles of a station. */
struct FrameLine {
	int16_t level = MapPlace::SURFACE; ///< The level below the ground.
	bool deck = false;                 ///< It is a part on a bridge.
	std::vector<Point> points;         ///< From corner to corner, in the coordinates of the view at its nearest.
	std::vector<TileIndex> tiles;      ///< The tile on which each piece between two of them lies.
	Rect area{};                       ///< What they cover.

	bool operator==(const FrameLine &other) const
	{
		return this->level == other.level && this->deck == other.deck && this->tiles == other.tiles && std::ranges::equal(this->points, other.points, [](const Point &a, const Point &b) { return a.x == b.x && a.y == b.y; });
	}

	/** Does one see the piece on this tile? A view below the ground opens the land above its level, either everywhere or in an excavation, and what stood there is gone. */
	bool IsSeenAt(TileIndex tile) const
	{
		if (this->level != MapPlace::SURFACE) return _underground_rail_view && this->level == _rail_slice_level && (!HasExcavation() || IsInExcavation(tile));
		if (!this->deck) return !IsSquareOpened(tile);
		if (!_underground_rail_view) return true;
		return HasExcavation() && IsBridgeAbove(tile) && !IsBridgeTakenAway(GetNorthernBridgeEnd(tile), GetSouthernBridgeEnd(tile)); // The bridge may have been torn down since the frame was made.
	}
};

/** The frame around the tiles of a station. */
struct StationFrame {
	StationID station;            ///< The station.
	std::vector<FrameLine> lines; ///< Its lines.
};

/** The frames of all stations whose windows are open. They are changed only while nothing is drawn. */
static std::vector<StationFrame> _station_frames;

/**
 * Get the lines around a part of a station.
 * @param part The part.
 * @param lines Where they are added.
 */
static void AddFrameLines(const StationPart &part, std::vector<FrameLine> &lines)
{
	static constexpr int INSET = 1; // The frame lies so far inside, in parts of a tile, that those of two stations side by side do not cover each other.
	static constexpr Corner CORNERS[] = {Corner::N, Corner::W, Corner::S, Corner::E}; // In the order of _side_corners.

	for (const std::vector<OutlineSide> &outline : GetOutline(part.tiles)) {
		FrameLine line;
		line.level = part.level;
		line.deck = part.deck;
		line.area = {INT_MAX, INT_MAX, INT_MIN, INT_MIN};
		for (size_t i = 0; i < outline.size(); i++) {
			const auto [tile, side] = outline[i];
			auto get_point = [&](uint8_t corner, uint8_t beside) {
				/* Away from this side, and at a corner from the other one as well. */
				int x = (TileX(tile) + _side_corners[corner].x) * TILE_SIZE - _side_neighbours[side].x * INSET;
				int y = (TileY(tile) + _side_corners[corner].y) * TILE_SIZE - _side_neighbours[side].y * INSET;
				if (beside != side) {
					x -= _side_neighbours[beside].x * INSET;
					y -= _side_neighbours[beside].y * INSET;
				}
				int z = part.level * static_cast<int>(TILE_HEIGHT);
				if (part.deck) {
					z = GetBridgePixelHeight(GetSouthernBridgeEnd(tile));
				} else if (!part.IsBelow()) {
					const auto [slope, base] = GetFoundationPixelSlope(tile);
					z = base + GetSlopePixelZInCorner(slope, CORNERS[corner]);
				}
				return RemapCoords(x, y, z);
			};
			for (const Point &p : {get_point(side, outline[(i + outline.size() - 1) % outline.size()].side), get_point((side + 1) % 4, outline[(i + 1) % outline.size()].side)}) {
				if (!line.points.empty()) {
					if (line.points.back().x == p.x && line.points.back().y == p.y) continue;
					line.tiles.push_back(tile);
				}
				line.points.push_back(p);
				line.area = {std::min(line.area.left, p.x), std::min(line.area.top, p.y), std::max(line.area.right, p.x), std::max(line.area.bottom, p.y)};
			}
		}
		lines.push_back(std::move(line));
	}
}

/** Have the places of a frame drawn anew. */
static void MarkFrameDirty(const StationFrame &frame)
{
	static constexpr int MARGIN = 8 * ZOOM_BASE * 16; // The line is a few pixels wide, also from far away.
	for (const FrameLine &line : frame.lines) MarkAllViewportsDirty(line.area.left - MARGIN, line.area.top - MARGIN, line.area.right + MARGIN, line.area.bottom + MARGIN);
}

/** Work out the frames of the stations whose windows are open. What changes is drawn anew. */
void UpdateStationFrames()
{
	std::vector<StationFrame> frames;
	if (_settings_client.gui.station_frame && HaveWindowByClass(WindowClass::StationView)) {
		for (const Window *w : Window::Iterate()) {
			if (w->window_class != WindowClass::StationView) continue;
			const Station *st = Station::GetIfValid(w->window_number);
			if (st == nullptr) continue;
			StationFrame &frame = frames.emplace_back(st->index);
			for (const StationPart &part : GetStationParts(*st)) AddFrameLines(part, frame.lines);
		}
	}

	auto is_in = [](const StationFrame &frame, const std::vector<StationFrame> &others) {
		return std::ranges::any_of(others, [&frame](const StationFrame &other) { return other.station == frame.station && other.lines == frame.lines; });
	};
	for (const StationFrame &frame : _station_frames) {
		if (!is_in(frame, frames)) MarkFrameDirty(frame);
	}
	for (const StationFrame &frame : frames) {
		if (!is_in(frame, _station_frames)) MarkFrameDirty(frame);
	}
	_station_frames = std::move(frames);
}

/** Another world begins. */
void ForgetStationFrames()
{
	_station_frames.clear();
}

/** While windows are open, their stations may get other tiles, and the land may change. */
static const IntervalTimer<TimerWindow> _below_ground_timer{TimerWindow::TPeriod(500), [](auto) {
	if (_game_mode == GameMode::Menu || HasModalProgress()) return;
	for (size_t i = 0; i < _location_pins.size(); i++) _location_pins[i]->Refresh();
	if (!_station_frames.empty() || HaveWindowByClass(WindowClass::StationView)) UpdateStationFrames();
}};

/**
 * Draw the frames around the stations whose windows are open. This can be done by several threads at once, for different parts of a view.
 * @param dpi The part of a view that is drawn now, in pixels.
 * @param zoom How near the view is.
 */
void DrawStationFrames(const DrawPixelInfo &dpi, ZoomLevel zoom)
{
	if (_station_frames.empty()) return;

	static constexpr int MARGIN = 8;
	const float width = std::max(1.5f, _gui_scale * 0.0115f);
	const bool smooth = BlitterFactory::GetCurrentBlitter()->GetScreenDepth() == 32;
	const float scale = 1.0f / ScaleByZoom(1, zoom);
	std::vector<RoutePoint> points;
	for (const StationFrame &frame : _station_frames) {
		for (const FrameLine &line : frame.lines) {
			if (UnScaleByZoomLower(line.area.right, zoom) + MARGIN < dpi.left || UnScaleByZoomLower(line.area.left, zoom) - MARGIN > dpi.left + dpi.width) continue;
			if (UnScaleByZoomLower(line.area.bottom, zoom) + MARGIN < dpi.top || UnScaleByZoomLower(line.area.top, zoom) - MARGIN > dpi.top + dpi.height) continue;

			auto draw = [&](const std::vector<RoutePoint> &points) {
				if (points.size() < 2) return;
				if (smooth) {
					/* A soft dark line goes with it on both sides, so that it can be seen on snow as well. */
					DrawRouteLine(dpi, points, width + 1.9f, Colour{0, 0, 0, 90}, 0);
					DrawRouteLine(dpi, points, width, Colour{255, 255, 255}, 0);
					return;
				}
				for (size_t i = 1; i < points.size(); i++) {
					auto pixel = [](float at) { return static_cast<int>(std::floor(at)); };
					GfxDrawLine(BlitterFactory::GetCurrentBlitter(), &dpi, pixel(points[i - 1].x), pixel(points[i - 1].y), pixel(points[i].x), pixel(points[i].y), PC_WHITE, 1, 0);
				}
			};
			points.clear();
			for (size_t i = 0; i < line.tiles.size(); i++) {
				if (!line.IsSeenAt(line.tiles[i])) {
					draw(points);
					points.clear();
					continue;
				}
				if (points.empty()) points.push_back({line.points[i].x * scale, line.points[i].y * scale});
				points.push_back({line.points[i + 1].x * scale, line.points[i + 1].y * scale});
			}
			draw(points);
		}
	}
}

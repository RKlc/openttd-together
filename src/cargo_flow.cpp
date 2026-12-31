/*
 * This file is part of OpenTTD.
 * OpenTTD is free software; you can redistribute it and/or modify it under the terms of the GNU General Public License as published by the Free Software Foundation, version 2.
 * OpenTTD is distributed in the hope that it will be useful, but WITHOUT ANY WARRANTY; without even the implied warranty of MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.
 * See the GNU General Public License for more details. You should have received a copy of the GNU General Public License along with OpenTTD. If not, see <https://www.gnu.org/licenses/old-licenses/gpl-2.0>.
 */

/** @file cargo_flow.cpp The cargo flow on the map as arcs from station to station, with the cargoes on small plates. */

#include "stdafx.h"
#include "cargo_flow.h"
#include "cargo_flow_map.h"
#include "blitter/factory.hpp"
#include "cargo_icons.h"
#include "cargotype.h"
#include "company_base.h"
#include "core/backup_type.hpp"
#include "gfx_func.h"
#include "industry.h"
#include "landscape.h"
#include "light_look.h"
#include "linkgraph/linkgraph_gui.h"
#include "palette_func.h"
#include "route_line.h"
#include "settings_type.h"
#include "smooth_map.h"
#include "station_base.h"
#include "strings_func.h"
#include "tile_map.h"
#include "timetable.h"
#include "town.h"
#include "tile_map.h"
#include "date_func.h"
#include "viewport_type.h"
#include "window_func.h"
#include "window_gui.h"
#include "zoom_func.h"
#include "widgets/misc_widget.h"

#include "table/strings.h"

#include <array>
#include <cmath>
#include <map>

#include "safeguards.h"

CargoFlowRange _cargo_flow_range; ///< The part of the scale that is shown on the map.

static constexpr Colour CARGO_FLOW_LINE{64, 74, 92}; ///< The line around the plates, as around the markers.
static constexpr Colour CARGO_FLOW_GREY{150, 156, 166}; ///< For a cargo that could be carried but is not.

static std::array<CargoFlowMap, to_underlying(CargoFlowPlace::End)> _cargo_flows; ///< What is drawn now in each place.

/** Get what is drawn in one place. */
CargoFlowMap &GetCargoFlowMap(CargoFlowPlace place) { return _cargo_flows[to_underlying(place)]; }

/** Get the look that the player has chosen. */
static CargoFlowLook GetCargoFlowLook()
{
	return static_cast<CargoFlowLook>(_settings_client.gui.cargo_flow_look);
}

/**
 * Is the cargo flow shown as arcs, with pictures of the cargoes?
 * @return \c false if there are straight lines, as in the original.
 */
bool HasCargoFlowArcs()
{
	return GetCargoFlowLook() == CargoFlowLook::Arcs && HasCargoIcons();
}

/**
 * Does a view of the map show the cargo flow as arcs? Far away, where it is a map itself, an old map has the lines of the original.
 * @param vp The view.
 */
bool HasCargoFlowArcs(const Viewport &vp)
{
	return HasCargoFlowArcs() && (vp.zoom < ZoomLevel::DrawMap || HasSmoothMap());
}

/** Get the place of this load on the scale from unused to overloaded. */
uint CargoLoad::GetStep() const
{
	const uint64_t room = static_cast<uint64_t>(this->capacity) * 2 + 1;
	return static_cast<uint>(std::min<uint64_t>(room, this->usage) * CARGO_FLOW_STEPS / (room + 1));
}

/** Get how much of the room is used, in percent. */
uint CargoLoad::GetPercent() const
{
	return static_cast<uint>(static_cast<uint64_t>(this->usage) * 100 / (static_cast<uint64_t>(this->capacity) + 1));
}

/**
 * Is the handle behind the last step that is shown nearer than the one before the first step?
 * @param at A place on the scale, in steps from its beginning.
 * @return \c false if the first handle is as near or nearer.
 */
bool CargoFlowRange::IsLastNearer(float at) const
{
	return std::abs(at - (this->last + 1)) < std::abs(at - this->first);
}

/**
 * Move one of the two handles. At least one step stays between them.
 * @param move_last Whether it is the one behind the last step.
 * @param at Where it goes, in steps from the beginning of the scale.
 * @return The new part of the scale.
 */
CargoFlowRange CargoFlowRange::Move(bool move_last, float at) const
{
	const int edge = static_cast<int>(std::floor(Clamp(at, 0.0f, static_cast<float>(CARGO_FLOW_STEPS)) + 0.5f));
	CargoFlowRange range = *this;
	if (move_last) {
		range.last = Clamp<int>(edge, this->first + 1, CARGO_FLOW_STEPS) - 1;
	} else {
		range.first = Clamp<int>(edge, 0, this->last);
	}
	return range;
}

/**
 * Put the fullest cargo first, and of two that are equally full the larger amount.
 * @param loads The cargoes.
 */
void SortCargoLoads(std::vector<CargoLoad> &loads)
{
	std::ranges::stable_sort(loads, [](const CargoLoad &x, const CargoLoad &y) { return std::pair(x.GetPercent(), x.usage) > std::pair(y.GetPercent(), y.usage); });
}

/**
 * Put the cargoes of both directions together. What goes both ways counts as it does where it is fuller.
 * @param there The one direction.
 * @param back The other one.
 * @return All cargoes, the fullest first.
 */
std::vector<CargoLoad> MergeCargoLoads(const std::vector<CargoLoad> &there, const std::vector<CargoLoad> &back)
{
	std::vector<CargoLoad> loads = there;
	for (const CargoLoad &load : back) {
		auto it = std::ranges::find(loads, load.cargo, &CargoLoad::cargo);
		if (it == loads.end()) {
			loads.push_back(load);
		} else if (load.GetPercent() > it->GetPercent()) {
			*it = load;
		}
	}
	SortCargoLoads(loads);
	return loads;
}

/**
 * Choose what a plate shows. Up to three cargoes are all there. Of four or more there are the two fullest, and how many there are beside them.
 * What could be carried but is not counts only where nothing is carried at all.
 * @param loads All cargoes, the fullest first.
 * @return What is on the plate.
 */
CargoFlowPlateContent ChoosePlateContent(std::vector<CargoLoad> loads)
{
	static constexpr size_t MOST = 3;

	if (std::ranges::any_of(loads, [](const CargoLoad &load) { return load.usage > 0; })) std::erase_if(loads, [](const CargoLoad &load) { return load.usage == 0; });
	CargoFlowPlateContent content;
	if (loads.size() > MOST) {
		content.more = loads.size() - (MOST - 1);
		loads.resize(MOST - 1);
	}
	content.loads = std::move(loads);
	return content;
}

/**
 * Do something with every cell that a place touches, until it says yes.
 * @param r The place.
 * @param function What to do. It gets the number of the cell.
 * @return Whether it has said yes.
 */
template <typename TFunction>
bool PlaceGrid::AnyCell(const Rect &r, TFunction function)
{
	for (int y = DivTowardsNegativeInf(r.top, CELL); y <= DivTowardsNegativeInf(r.bottom, CELL); y++) {
		for (int x = DivTowardsNegativeInf(r.left, CELL); x <= DivTowardsNegativeInf(r.right, CELL); x++) {
			if (function(static_cast<uint64_t>(static_cast<uint32_t>(y)) << 32 | static_cast<uint32_t>(x))) return true;
		}
	}
	return false;
}

/** From now on something is at this place. */
void PlaceGrid::Add(const Rect &r)
{
	AnyCell(r, [&](uint64_t cell) {
		this->cells[cell].push_back(r);
		return false;
	});
}

/** Is there something at this place, or at a part of it? */
bool PlaceGrid::IsTaken(const Rect &r) const
{
	return AnyCell(r, [&](uint64_t cell) {
		const auto it = this->cells.find(cell);
		if (it == this->cells.end()) return false;
		return std::ranges::any_of(it->second, [&](const Rect &o) { return o.left <= r.right && o.right >= r.left && o.top <= r.bottom && o.bottom >= r.top; });
	});
}

/** Get the name of a cargo. Some graphics sets begin theirs with a space, which would push them out of their column. */
std::string GetCargoNameWithoutSpace(CargoType cargo)
{
	std::string name = GetString(CargoSpec::Get(cargo)->name);
	name.erase(0, name.find_first_not_of(' '));
	return name;
}

/**
 * Get a colour of the scale.
 * @param step The step, from unused to overloaded.
 * @return The colour, from the scale that the player has chosen.
 */
Colour GetCargoFlowColour(uint step)
{
	return _cur_palette.palette[LinkGraphOverlay::LINK_COLOURS[_settings_client.gui.linkgraph_colours][step].p];
}

/** Is a colour so dark that what lies on it has to be light? */
bool IsDarkColour(Colour c)
{
	return c.r * 299 + c.g * 587 + c.b * 114 < 105 * 1000;
}

/**
 * Draw a small piece of the scale in one colour, with a dark line around it.
 * @param r The place.
 * @param step The step on the scale.
 */
void DrawCargoFlowBar(const Rect &r, uint step)
{
	DrawRoundedBox(r, GetCargoFlowColour(step), CARGO_FLOW_RIM, std::max(1, ScaleGUITrad(1) / 2), r.Height() / 2);
}

/** Get where a station is, in the pixels of the nearest zoom. */
static Point GetCargoFlowStationPlace(const Station &st)
{
	const int x = TileX(st.xy) * TILE_SIZE;
	const int y = TileY(st.xy) * TILE_SIZE;
	return RemapCoords(x, y, GetSlopePixelZ(Clamp(x, 0, Map::SizeX() * TILE_SIZE - 1), Clamp(y, 0, Map::SizeY() * TILE_SIZE - 1)));
}

/**
 * Get a line beside another one.
 * @param points The line.
 * @param offset How far to the right of its direction.
 * @return The points of the new line. At both ends it runs into the old one, so that the lanes meet in the station.
 */
static std::vector<RoutePoint> MoveLineAside(const std::vector<RoutePoint> &points, float offset)
{
	std::vector<RoutePoint> result;
	result.reserve(points.size());
	for (size_t i = 0; i < points.size(); i++) {
		const RoutePoint &before = points[i == 0 ? 0 : i - 1];
		const RoutePoint &after = points[std::min(i + 1, points.size() - 1)];
		const float dx = after.x - before.x;
		const float dy = after.y - before.y;
		const float length = std::max(0.001f, std::hypot(dx, dy));
		result.push_back({points[i].x - dy / length * offset, points[i].y + dx / length * offset});
	}
	return result;
}

static constexpr float CARGO_FLOW_HOP = 1.5f; ///< An arc with two lanes is higher than the way of a vehicle.

/** Get a point in the middle of an arc, between its lanes. */
RoutePoint GetCargoFlowPoint(const CargoFlowMap &map, const CargoFlowRoute &route, float t)
{
	/* It always goes up: seen from the station that lies farther to the left the arc bends upwards. */
	const int first = route.GetFirstEnd();
	return GetRouteArcPoint(route.ends[first], route.ends[1 - first], map.zoom, CARGO_FLOW_HOP, t);
}

/** Work out what a flow covers. */
void FindCargoFlowArea(const CargoFlowMap &map, CargoFlowRoute &route)
{
	const RoutePoint a = GetCargoFlowPoint(map, route, 0.0f);
	const RoutePoint b = GetCargoFlowPoint(map, route, 1.0f);
	const RoutePoint top = GetCargoFlowPoint(map, route, 0.5f);
	const float height = std::hypot(top.x - (a.x + b.x) / 2.0f, top.y - (a.y + b.y) / 2.0f);
	const int margin = static_cast<int>(height + map.width * 2.0f + map.rim) + 2;
	route.area = Rect{static_cast<int>(std::min(a.x, b.x)), static_cast<int>(std::min(a.y, b.y)), static_cast<int>(std::max(a.x, b.x)), static_cast<int>(std::max(a.y, b.y))}.Expand(margin);
}

/**
 * Let a line end beside what stands at its end. Everything in the world looks twice as wide as high.
 * @param points The line.
 * @param end Where its last point goes to.
 * @param room Half the width of what stands there.
 */
static void EndLineBeside(std::vector<RoutePoint> &points, const RoutePoint &end, int room)
{
	auto get_way = [&](const RoutePoint &p) { return std::abs(p.x - end.x) + 2.0f * std::abs(p.y - end.y) - room; };
	while (points.size() > 2 && get_way(points[points.size() - 2]) < 0.0f) points.pop_back();
	const RoutePoint &before = points[points.size() - 2];
	const float outside = get_way(before);
	const float inside = get_way(points.back());
	if (outside <= 0.0f || inside >= 0.0f) return;
	const float t = outside / (outside - inside);
	points.back() = {before.x + (points.back().x - before.x) * t, before.y + (points.back().y - before.y) * t};
}

/** Work out the lines of a flow. */
static void MakeCargoFlowLines(const CargoFlowMap &map, CargoFlowRoute &route)
{
	const int first = route.GetFirstEnd();
	route.middle = GetRouteArc(route.ends[first], route.ends[1 - first], map.zoom, CARGO_FLOW_HOP);
	if (first == 1) std::ranges::reverse(route.middle);
	const float side = _settings_game.vehicle.road_side == RoadVehicleDrivingSide::Right ? 1.0f : -1.0f;
	const float offset = route.AreBothShown() ? side * (map.width + map.rim) / 2.0f : 0.0f;
	if (route.sides[0].shown) route.sides[0].points = MoveLineAside(route.middle, offset);
	if (route.sides[1].shown) {
		route.sides[1].points = MoveLineAside(route.middle, -offset);
		std::ranges::reverse(route.sides[1].points);
	}
	if (route.middle.size() < 2) return;
	for (int s = 0; s < 2; s++) {
		std::vector<RoutePoint> &points = route.sides[s].points;
		if (points.empty()) continue;
		const RoutePoint ends[]{route.middle.front(), route.middle.back()};
		if (route.room[1 - s] > 0) EndLineBeside(points, ends[1 - s], route.room[1 - s]);
		if (route.room[s] > 0) {
			std::ranges::reverse(points);
			EndLineBeside(points, ends[s], route.room[s]);
			std::ranges::reverse(points);
		}
	}
}

/**
 * Put the plates on the arcs. An arc that is too short gets none, and none covers another one. If it can be, none covers a name.
 * @param map What is drawn.
 * @param names The places of the names on the map.
 */
void PlaceCargoFlowPlates(CargoFlowMap &map, const PlaceGrid &names)
{
	const int icon = map.GetIconSize();
	const int height = icon + map.GetBarHeight() + 2 * map.GetPadding();
	const int apart = ScaleGUITrad(map.small ? 2 : 4);
	const float every = _gui_scale * 11.0f; // On a very long arc there is one for each such piece.
	const float up = map.width + map.rim * 1.5f;
	PlaceGrid taken;

	/* The fullest flows choose first. */
	for (size_t i = map.routes.size(); i-- > 0;) {
		const CargoFlowRoute &route = map.routes[i];
		static const std::vector<CargoLoad> NOTHING;
		CargoFlowPlate plate;
		if (route.pale) continue;
		plate.route = i;
		plate.content = ChoosePlateContent(MergeCargoLoads(route.sides[0].shown ? route.sides[0].loads : NOTHING, route.sides[1].shown ? route.sides[1].loads : NOTHING));
		if (plate.content.loads.empty()) continue;

		const RoutePoint a = GetCargoFlowPoint(map, route, 0.0f);
		const RoutePoint b = GetCargoFlowPoint(map, route, 1.0f);
		const float length = std::hypot(b.x - a.x, b.y - a.y);
		const int icons = static_cast<int>(plate.content.loads.size());
		int width = 2 * map.GetPadding() + icons * icon + (icons - 1) * map.GetGap();
		if (length < width * 2.0f) continue;
		if (plate.content.more > 0) {
			plate.more = GetString(STR_CARGO_FLOW_PLATE_MORE, plate.content.more);
			plate.text_width = GetStringBoundingBox(plate.more, map.GetFont()).width;
			width += map.GetGap() + plate.text_width;
			if (length < width * 2.0f) continue;
		}

		const int pieces = length < 1.6f * every ? 1 : static_cast<int>(length / every / 2.0f) * 2 + 1;
		for (int piece = 0; piece < pieces; piece++) {
			/* Its place is the middle. If something is there already, a little beside it. */
			std::optional<Rect> place;
			for (float aside : {0.0f, -0.08f, 0.08f, -0.16f, 0.16f, -0.24f, 0.24f}) {
				const RoutePoint p = GetCargoFlowPoint(map, route, (piece + 0.5f + aside) / pieces);
				const int bottom = static_cast<int>(std::floor(p.y - up)) - map.GetPointer();
				const int left = static_cast<int>(std::floor(p.x)) - width / 2;
				const Rect box{left, bottom - height + 1, left + width - 1, bottom};
				if (taken.IsTaken(box.Expand(apart))) continue;
				const bool free = !names.IsTaken(box);
				if (free || !place.has_value()) place = box;
				if (free) break;
			}
			if (!place.has_value()) continue;
			plate.box = *place;
			taken.Add(plate.box);
			map.plates.push_back(plate);
		}
	}
}

/**
 * Work out all that is drawn in one place.
 * @param map Where it is kept. Its state, its zoom and whether it is small are set already.
 * @param overlay The links between the stations.
 * @param names The places of the names on the map.
 * @param place Where a station is, in the pixels of the nearest zoom.
 */
template <typename TFunction>
static void MakeCargoFlowMap(CargoFlowMap &map, const LinkGraphOverlay &overlay, const PlaceGrid &names, TFunction place)
{
	const float far = map.small ? 0.5f : map.zoom < ZoomLevel::DrawMap ? 1.0f : map.zoom == ZoomLevel::DrawMap ? 0.8f : 0.6f;
	map.width = std::max(2.0f, _gui_scale * 0.032f * map.state.thickness / 3.0f * far);
	map.rim = std::max(1.0f, _gui_scale * 0.0085f * (map.small ? 0.7f : 1.0f));

	std::map<std::pair<StationID, StationID>, CargoFlowRoute> routes;
	for (const LinkGraphOverlay::LinkInfo &link : overlay.GetLinks()) {
		const bool back = link.to_id < link.from_id;
		const std::pair key{back ? link.to_id : link.from_id, back ? link.from_id : link.to_id};
		const Station *a = Station::GetIfValid(key.first);
		const Station *b = Station::GetIfValid(key.second);
		if (a == nullptr || b == nullptr || link.loads.empty()) continue;

		auto [it, is_new] = routes.try_emplace(key);
		CargoFlowRoute &route = it->second;
		if (is_new) {
			route.stations[0] = key.first;
			route.stations[1] = key.second;
			route.ends[0] = place(*a);
			route.ends[1] = place(*b);
		}
		CargoFlowSide &side = route.sides[back ? 1 : 0];
		side.loads = link.loads;
		SortCargoLoads(side.loads);
		side.step = side.loads.front().GetStep();
		side.shown = map.state.range.Contains(side.step);
	}

	std::vector<StationID> ends;
	for (auto &[key, route] : routes) {
		if (!route.sides[0].shown && !route.sides[1].shown) continue;
		FindCargoFlowArea(map, route);
		ends.push_back(key.first);
		ends.push_back(key.second);
		map.routes.push_back(std::move(route));
	}
	std::ranges::stable_sort(map.routes, std::less{}, &CargoFlowRoute::GetFullness);
	std::ranges::sort(ends);

	/* With a part of the scale only, the stations without a line that is shown would be in the way. Oil rigs without a line always are. */
	const bool all = map.state.range == CargoFlowRange{};
	const float unit = static_cast<float>(ScaleByZoom(1, map.zoom));
	for (const LinkGraphOverlay::StationSupplyInfo &info : overlay.GetStations()) {
		const Station *st = Station::GetIfValid(info.id);
		if (st == nullptr || ((!all || st->owner == OWNER_NONE) && !std::ranges::binary_search(ends, info.id))) continue;
		const Point pt = place(*st);
		const PixelColour colour = GetColourGradient(st->owner != OWNER_NONE ? Company::Get(st->owner)->colour : Colours::Grey, st->owner != OWNER_NONE ? Shade::Normal : Shade::Light);
		map.dots.push_back({{pt.x / unit, pt.y / unit}, map.width * (1.9f + 1.5f * std::min<uint>(200, info.quantity) / 200.0f), _cur_palette.palette[colour.p]});
	}

	PlaceCargoFlowPlates(map, names);
}

/**
 * Find out what can be seen now, so that nobody has to look at everything in the world for each small piece that is drawn.
 * @param map What is drawn.
 * @param part The part of the map that can be seen.
 */
void FindNearCargoFlows(CargoFlowMap &map, const Rect &part)
{
	if (map.part.left == part.left && map.part.top == part.top && map.part.right == part.right && map.part.bottom == part.bottom) return;
	map.part = part;
	map.near_routes.clear();
	map.near_plates.clear();
	map.near_dots.clear();
	auto is_near = [&](const Rect &r) { return r.left <= part.right && r.right >= part.left && r.top <= part.bottom && r.bottom >= part.top; };
	for (uint32_t i = 0; i < map.routes.size(); i++) {
		CargoFlowRoute &route = map.routes[i];
		if (!is_near(route.area)) continue;
		if (route.middle.empty()) MakeCargoFlowLines(map, route);
		map.near_routes.push_back(i);
	}
	const int margin = GetMarkerMargin() + map.GetPointer();
	for (uint32_t i = 0; i < map.plates.size(); i++) {
		if (is_near(map.plates[i].box.Expand(margin))) map.near_plates.push_back(i);
	}
	for (uint32_t i = 0; i < map.dots.size(); i++) {
		const Point p{static_cast<int>(map.dots[i].middle.x), static_cast<int>(map.dots[i].middle.y)};
		if (is_near(Rect{p.x, p.y, p.x, p.y}.Expand(static_cast<int>(map.dots[i].size) + 8))) map.near_dots.push_back(i);
	}
}

/** Get the colours of all companies as one number. */
static uint64_t GetCompanyColours()
{
	uint64_t colours = 0;
	for (const Company *c : Company::Iterate()) colours = colours << 4 | to_underlying(c->colour);
	return colours;
}

/**
 * Begin a new picture, unless nothing has changed.
 * @param place Where it is shown.
 * @param overlay The links between the stations.
 * @param zoom How near the map is.
 * @return Whether everything has to be worked out anew.
 */
static bool BeginCargoFlowMap(CargoFlowPlace place, const LinkGraphOverlay &overlay, uint64_t zoom)
{
	const CargoFlowState state{overlay.GetRebuildCounter(), zoom, _gui_scale, _settings_client.gui.graph_line_thickness, _settings_client.gui.linkgraph_colours, _cargo_flow_range, GetCompanyColours(), BaseStation::GetNumItems()};
	CargoFlowMap &map = GetCargoFlowMap(place);
	if (map.state == state) return false;
	map = {};
	map.state = state;
	return true;
}

/**
 * Get the place of a name on the map.
 * @param sign The name.
 * @param zoom How near the map is.
 * @return The place, in the pixels of this zoom.
 */
static Rect GetNamePlace(const ViewportSign &sign, ZoomLevel zoom)
{
	const bool small = zoom >= ZoomLevel::Out4x;
	const int x = UnScaleByZoomLower(sign.center, zoom);
	const int y = UnScaleByZoomLower(sign.top, zoom);
	const int half = (small ? sign.width_small : sign.width_normal) / 2;
	return {x - half, y, x + half, y + GetCharacterHeight(small ? FontSize::Small : FontSize::Normal) + WidgetDimensions::scaled.fullbevel.Vertical()};
}

/**
 * Get everything ready to be drawn in the main view. What is there already is only made anew if something has changed.
 * @param overlay The links between the stations.
 * @param vp The view of the map.
 */
void PrepareCargoFlow(const LinkGraphOverlay &overlay, const Viewport &vp)
{
	CargoFlowMap &map = GetCargoFlowMap(CargoFlowPlace::World);
	if (BeginCargoFlowMap(CargoFlowPlace::World, overlay, to_underlying(vp.zoom))) {
		map.zoom = vp.zoom;
		PlaceGrid names;
		if (vp.zoom < ZoomLevel::Out64x) {
			for (const Town *t : Town::Iterate()) names.Add(GetNamePlace(t->cache.sign, vp.zoom));
		}
		if (vp.zoom < ZoomLevel::DrawMap) {
			for (const Station *st : Station::Iterate()) names.Add(GetNamePlace(st->sign, vp.zoom));
		}
		MakeCargoFlowMap(map, overlay, names, GetCargoFlowStationPlace);
	}
	const int left = UnScaleByZoomLower(vp.virtual_left, vp.zoom);
	const int top = UnScaleByZoomLower(vp.virtual_top, vp.zoom);
	FindNearCargoFlows(map, {left, top, left + vp.width, top + vp.height});
}

/**
 * Write down where the names of the towns are in the window with the map.
 * @param names The places of the names.
 * @param place Where a point of the world is, in pixels, counted from where the map begins.
 */
void AddTownNames(PlaceGrid &names, const std::function<Point(int, int)> &place)
{
	const int height = GetCharacterHeight(FontSize::Small);
	for (const Town *t : Town::Iterate()) {
		const Point pt = place(TileX(t->xy) * TILE_SIZE, TileY(t->xy) * TILE_SIZE);
		const int half = t->cache.sign.width_small / 2;
		names.Add({pt.x - half, pt.y + ScaleGUITrad(2), pt.x + half, pt.y + ScaleGUITrad(2) + height});
	}
}

/**
 * Get everything ready to be drawn in the window with the map.
 * @param overlay The links between the stations.
 * @param zoom A number that is another one for every zoom of the map.
 * @param part The part of the map that can be seen, in pixels, counted from where the map begins.
 * @param place Where a point of the world is, counted in the same way.
 */
void PrepareCargoFlow(const LinkGraphOverlay &overlay, uint64_t zoom, const Rect &part, const std::function<Point(int, int)> &place)
{
	CargoFlowMap &map = GetCargoFlowMap(CargoFlowPlace::MapWindow);
	if (BeginCargoFlowMap(CargoFlowPlace::MapWindow, overlay, zoom)) {
		map.small = true;
		PlaceGrid names;
		AddTownNames(names, place);
		MakeCargoFlowMap(map, overlay, names, [&](const Station &st) {
			return place((st.rect.right + st.rect.left + 1) * static_cast<int>(TILE_SIZE) / 2, (st.rect.bottom + st.rect.top + 1) * static_cast<int>(TILE_SIZE) / 2);
		});
	}
	FindNearCargoFlows(map, part);
}

/** Does a place have something in common with the part of the map that is drawn now? */
bool IsInDrawnPart(const Rect &r, const DrawPixelInfo &dpi)
{
	return r.left < dpi.left + dpi.width && r.right >= dpi.left && r.top < dpi.top + dpi.height && r.bottom >= dpi.top;
}

/**
 * Get only the piece of what is drawn now that something covers. A line needs less time if there is nothing around it.
 * @param r The place of the thing. It has something in common with the part that is drawn now.
 * @param dpi The part of the map that is drawn now.
 * @return The piece.
 */
DrawPixelInfo GetPieceToDraw(const Rect &r, const DrawPixelInfo &dpi)
{
	DrawPixelInfo piece = dpi;
	piece.left = std::max(r.left, dpi.left);
	piece.top = std::max(r.top, dpi.top);
	piece.width = std::min(r.right + 1, dpi.left + dpi.width) - piece.left;
	piece.height = std::min(r.bottom + 1, dpi.top + dpi.height) - piece.top;
	piece.dst_ptr = BlitterFactory::GetCurrentBlitter()->MoveTo(dpi.dst_ptr, piece.left - dpi.left, piece.top - dpi.top);
	return piece;
}

/** Draw a round dot. */
static void DrawCargoFlowDisc(const DrawPixelInfo &dpi, const RoutePoint &p, float width, Colour colour)
{
	const RoutePoint points[]{{p.x - 0.01f, p.y}, {p.x + 0.01f, p.y}};
	DrawRouteLine(dpi, points, width, colour, 0);
}

/**
 * Draw one direction of a flow: its colour, and small arrows that say where it goes.
 * @param dpi The part of the map that is drawn now.
 * @param map All that is drawn.
 * @param side The direction.
 */
static void DrawCargoFlowSide(const DrawPixelInfo &dpi, const CargoFlowMap &map, const CargoFlowSide &side)
{
	const Colour colour = GetCargoFlowColour(side.step);
	const int dash = std::ranges::any_of(side.loads, &CargoLoad::shared) ? std::max(6, static_cast<int>(map.width * 2.6f)) : 0;
	if (dash != 0) DrawRouteLine(dpi, side.points, map.width, MixColours(colour, CARGO_FLOW_RIM, 65), 0);
	DrawRouteLine(dpi, side.points, map.width, colour, dash);

	/* The arrows. The first one stands half a piece away from the station. */
	const float every = _gui_scale * 0.62f;
	const float size = map.width * 0.42f;
	if (size < 1.2f) return;
	const Colour arrow = IsDarkColour(colour) ? Colour{255, 255, 255, 235} : Colour{16, 20, 28, 215};
	float next = every * 0.5f;
	float done = 0.0f;
	for (size_t i = 1; i < side.points.size(); i++) {
		const RoutePoint &a = side.points[i - 1];
		const RoutePoint &b = side.points[i];
		const float length = std::hypot(b.x - a.x, b.y - a.y);
		if (length < 0.001f) continue;
		const float dx = (b.x - a.x) / length;
		const float dy = (b.y - a.y) / length;
		for (; next <= done + length; next += every) {
			const float x = a.x + dx * (next - done);
			const float y = a.y + dy * (next - done);
			const Rect area{static_cast<int>(x - map.width), static_cast<int>(y - map.width), static_cast<int>(x + map.width) + 1, static_cast<int>(y + map.width) + 1};
			if (!IsInDrawnPart(area, dpi)) continue;
			auto at = [&](float along, float aside) { return RoutePoint{x + dx * along - dy * aside, y + dy * along + dx * aside}; };
			const RoutePoint points[]{at(-size * 0.6f, -size), at(size * 0.6f, 0.0f), at(-size * 0.6f, size)};
			DrawRouteLine(GetPieceToDraw(area, dpi), points, std::max(1.3f, map.width * 0.27f), arrow, 0);
		}
		done += length;
	}
}

/**
 * Draw the arcs and the dots at the stations. This can be done by several threads at once, for different parts of a view.
 * @param place Where they are shown.
 * @param dpi The part of the map that is drawn now.
 */
void DrawCargoFlowArcs(CargoFlowPlace place, const DrawPixelInfo &dpi)
{
	const CargoFlowMap &map = GetCargoFlowMap(place);
	Colour rim = CARGO_FLOW_RIM;
	rim.a = 225;
	for (uint32_t i : map.near_routes) {
		const CargoFlowRoute &route = map.routes[i];
		if (!IsInDrawnPart(route.area, dpi)) continue;
		const DrawPixelInfo piece = GetPieceToDraw(route.area, dpi);
		DrawRouteLine(piece, route.middle, route.AreBothShown() ? 2.0f * map.width + 3.0f * map.rim : map.width + 2.0f * map.rim, rim, 0);
		for (const CargoFlowSide &side : route.sides) {
			if (side.shown) DrawCargoFlowSide(piece, map, side);
		}
	}
	for (uint32_t i : map.near_dots) {
		const CargoFlowDot &dot = map.dots[i];
		const Point p{static_cast<int>(dot.middle.x), static_cast<int>(dot.middle.y)};
		const Rect area = Rect{p.x, p.y, p.x, p.y}.Expand(static_cast<int>(dot.size) + 4);
		if (!IsInDrawnPart(area, dpi)) continue;
		const DrawPixelInfo piece = GetPieceToDraw(area, dpi);
		DrawCargoFlowDisc(piece, dot.middle, dot.size + 4.0f * map.rim, CARGO_FLOW_RIM);
		DrawCargoFlowDisc(piece, dot.middle, dot.size + 2.0f * map.rim, {255, 255, 255});
		DrawCargoFlowDisc(piece, dot.middle, dot.size - map.rim, dot.colour);
	}
}

/**
 * Draw the plates with the cargoes.
 * @param place Where they are shown.
 * @param dpi The part of the map that is drawn now.
 */
void DrawCargoFlowPlates(CargoFlowPlace place, DrawPixelInfo dpi)
{
	static constexpr Colour GLASS{252, 252, 252, 228};

	const CargoFlowMap &map = GetCargoFlowMap(place);
	AutoRestoreBackup dpi_backup(_cur_dpi, &dpi);
	AutoRestoreBackup light_ground(_light_ground, true);
	const int icon = map.GetIconSize();
	for (uint32_t i : map.near_plates) {
		const CargoFlowPlate &plate = map.plates[i];
		if (!IsInDrawnPart(plate.box.Expand(GetMarkerMargin() + map.GetPointer()), dpi)) continue;
		DrawMarkerBox(plate.box, map.GetPointer(), GLASS, CARGO_FLOW_LINE, std::max(1.0f, _gui_scale * 0.009f));
		int x = plate.box.left + map.GetPadding();
		const int y = plate.box.top + map.GetPadding();
		for (const CargoLoad &load : plate.content.loads) {
			if (!CargoSpec::Get(load.cargo)->IsValid()) continue;
			DrawCargoIcon(load.cargo, x, y, icon, load.usage == 0 ? CargoIconLook::Faint : CargoIconLook::Normal);
			if (map.bars) DrawCargoFlowBar({x + 1, y + icon + ScaleGUITrad(1), x + icon - 2, y + icon + map.GetBarHeight() - 1}, load.GetStep());
			x += icon + map.GetGap();
		}
		if (!plate.more.empty()) {
			DrawString(x, x + plate.text_width - 1, CentreBounds(plate.box.top, plate.box.bottom, GetCharacterHeight(map.GetFont())), plate.more, ExtendedTextColour{TextColour::Black, ExtendedTextColourFlag::Forced}, AlignmentH::Start, false, map.GetFont());
		}
	}
}

/** Get the word for a load, or no text if it is neither empty nor full. */
StringID GetCargoFlowWord(const CargoLoad &load)
{
	if (load.usage == 0) return STR_CARGO_FLOW_UNUSED;
	if (load.GetStep() < CARGO_FLOW_SATURATED_STEP) return STR_NULL;
	return load.GetStep() == CARGO_FLOW_SATURATED_STEP ? STR_CARGO_FLOW_SATURATED : STR_CARGO_FLOW_OVERLOADED;
}

static constexpr std::initializer_list<NWidgetPart> _nested_cargo_flow_tooltip_widgets = {
	NWidget(WWT_EMPTY, Colours::Invalid, WID_TT_BACKGROUND),
};

static WindowDesc _cargo_flow_tooltip_desc(__FILE__, __LINE__,
	WindowPosition::Manual, nullptr, 0, 0,
	WindowClass::ToolTips, WindowClass::None,
	{WindowDefaultFlag::NoFocus, WindowDefaultFlag::NoClose},
	_nested_cargo_flow_tooltip_widgets
);

/** The list of the cargoes between two stations, beside the mouse. */
struct CargoFlowTooltipWindow : Window {
	/** What a line of the list is. */
	enum class LineKind : uint8_t {
		Title, ///< From where to where.
		Cargo, ///< A cargo.
		Note,  ///< Something else, in small letters.
	};

	/** A line of the list. */
	struct Line {
		LineKind kind{};        ///< What it is.
		CargoLoad load{};       ///< The cargo, if it is one.
		std::string name{};     ///< The name of the cargo, or the text of the line.
		std::string amount{};   ///< How much.
		std::string capacity{}; ///< How much there is room for. Only with Ctrl.
		std::string percent{};  ///< How full.
		std::string word{};     ///< The same in a word, or for what time the numbers are.
	};

	static constexpr size_t MOST = 10; ///< So many cargoes are listed for each direction.

	TooltipCloseCondition close_cond{}; ///< When the list goes.
	CargoFlowPlace place{};             ///< Where the arc is.
	CargoFlowState state{};             ///< What the arcs were made of when the list was written.
	StationID stations[2]{};            ///< Between which stations.
	IndustryID industries[2]{};         ///< Between which industries, if it is a chain.
	std::vector<CargoLoad> loads[2]{};  ///< The cargoes of both directions, the fullest first.
	std::string titles[2]{};            ///< From where to where.
	std::string distance{};             ///< How far it is.
	Point view{};                       ///< Where the map was when the list appeared.
	bool detailed = false;              ///< Whether Ctrl is held, which shows more.
	std::vector<Line> lines{};          ///< The lines.
	uint columns[5]{};                  ///< The widths of the texts.

	CargoFlowTooltipWindow(Window *parent, CargoFlowPlace place, const CargoFlowRoute &route, TooltipCloseCondition close_cond) :
			Window(_cargo_flow_tooltip_desc), close_cond(close_cond), place(place), state(GetCargoFlowMap(place).state), stations{route.stations[0], route.stations[1]}, industries{route.industries[0], route.industries[1]}, loads{route.sides[0].loads, route.sides[1].loads}, view(GetViewPlace(parent)), detailed(_ctrl_pressed)
	{
		this->parent = parent;
		TileIndex a;
		TileIndex b;
		if (place == CargoFlowPlace::IndustryChain) {
			for (int s = 0; s < 2; s++) {
				this->titles[s] = GetString(STR_INDUSTRY_CHAIN_FROM_TO, route.industries[s], route.industries[1 - s]);
				/* Some graphics sets begin the names of their industries with a space. */
				for (size_t pos; (pos = this->titles[s].find("  ")) != std::string::npos;) this->titles[s].erase(pos, 1);
			}
			a = Industry::Get(route.industries[0])->location.GetCenterTile();
			b = Industry::Get(route.industries[1])->location.GetCenterTile();
		} else {
			for (int s = 0; s < 2; s++) this->titles[s] = GetString(STR_CARGO_FLOW_FROM_TO, route.stations[s], route.stations[1 - s]);
			a = Station::Get(route.stations[0])->xy;
			b = Station::Get(route.stations[1])->xy;
		}
		this->distance = GetString(STR_CARGO_FLOW_DISTANCE, DistanceManhattan(a, b), IntSqrt64(DistanceSquare64(a, b)));
		this->WriteLines();
		this->InitNested();
		this->flags.Reset(WindowFlag::WhiteBorder);
	}

	/** Get where the main view is. If it moves, what the list is about is no longer below the mouse. */
	static Point GetViewPlace(const Window *w)
	{
		return w->viewport == nullptr ? Point{} : Point{w->viewport->virtual_left, w->viewport->virtual_top};
	}

	/**
	 * The cargo flow is worked out anew now and then: write down what is there now.
	 * @return Whether the arc is still there.
	 */
	bool FollowCargoFlow()
	{
		if (this->place == CargoFlowPlace::IndustryChain) return GetCargoFlowMap(this->place).state == this->state;
		if (this->place == CargoFlowPlace::World) {
			const LinkGraphOverlay &overlay = *this->parent->viewport->overlay;
			if (!HasCargoFlowArcs(*this->parent->viewport) || overlay.GetCargoMask().None() || overlay.GetCompanyMask().None()) return false;
		}
		const CargoFlowMap &map = GetCargoFlowMap(this->place);
		if (map.state == this->state) return true;
		this->state = map.state;

		const auto route = std::ranges::find_if(map.routes, [this](const CargoFlowRoute &r) { return r.stations[0] == this->stations[0] && r.stations[1] == this->stations[1]; });
		if (route == map.routes.end()) return false;
		if (route->sides[0].loads == this->loads[0] && route->sides[1].loads == this->loads[1]) return true;
		for (int s = 0; s < 2; s++) this->loads[s] = route->sides[s].loads;
		this->WriteLines();
		this->ReInit();
		return true;
	}

	/** Get the text that says how long the way takes. */
	static std::string GetTravelTime(uint32_t time)
	{
		if (_settings_time.time_in_minutes) return GetString(STR_CARGO_FLOW_TRAVEL_TIME_GENERAL, STR_TIMETABLE_MINUTES, time / _settings_time.ticks_per_minute);
		if (EconTime::UsingWallclockUnits() && DayLengthFactor() > 1) return GetString(STR_CARGO_FLOW_TRAVEL_TIME_GENERAL, STR_UNITS_SECONDS, time / (DAY_TICKS / 2));
		return GetString(STR_CARGO_FLOW_TRAVEL_TIME, time / (DAY_TICKS * DayLengthFactor()));
	}

	/** Write down for an industry chain how much was made, and how much of it was taken away. */
	void WriteChainLines()
	{
		this->lines.clear();
		const StringID time = !EconTime::UsingWallclockUnits() ? STR_INDUSTRY_CHAIN_LAST_MONTH : ReplaceWallclockMinutesUnit() ? STR_INDUSTRY_CHAIN_LAST_INTERVAL : STR_INDUSTRY_CHAIN_LAST_MINUTE;
		for (int s = 0; s < 2; s++) {
			const Industry *from = Industry::GetIfValid(this->industries[s]);
			if (from == nullptr || this->loads[s].empty()) continue;
			this->lines.push_back({.kind = LineKind::Title, .name = this->titles[s], .word = GetString(time)});
			for (const CargoLoad &load : this->loads[s]) {
				const int slot = from->GetCargoProducedIndex(load.cargo);
				if (slot < 0) continue;
				const Industry::ProducedHistory &last = from->Produced()[slot].history[LAST_MONTH];
				this->lines.push_back({LineKind::Cargo, load, GetCargoNameWithoutSpace(load.cargo), GetString(STR_INDUSTRY_CHAIN_MADE, load.cargo, last.production), GetString(STR_INDUSTRY_CHAIN_TAKEN_AWAY, load.cargo, last.transported),
						GetString(STR_CARGO_FLOW_PERCENT, ToPercent8(last.PctTransported())), {}});
			}
		}
		this->lines.push_back({.kind = LineKind::Note, .name = this->distance});
	}

	/** Write everything down. */
	void WriteLines()
	{
		if (this->place == CargoFlowPlace::IndustryChain) return this->WriteChainLines();
		this->lines.clear();
		const StringID unit = !EconTime::UsingWallclockUnits() ? STR_CARGO_FLOW_EACH_MONTH : ReplaceWallclockMinutesUnit() ? STR_CARGO_FLOW_EACH_INTERVAL : STR_CARGO_FLOW_EACH_MINUTE;
		for (int s = 0; s < 2; s++) {
			const std::vector<CargoLoad> &side = this->loads[s];
			if (side.empty()) continue;
			this->lines.push_back({.kind = LineKind::Title, .name = this->titles[s], .word = GetString(unit)});
			for (size_t i = 0; i < side.size(); i++) {
				if (i == MOST - 1 && side.size() > MOST) {
					this->lines.push_back({.kind = LineKind::Note, .name = GetString(STR_CARGO_FLOW_MORE, side.size() - i)});
					break;
				}
				const CargoLoad &load = side[i];
				const StringID word = GetCargoFlowWord(load);
				this->lines.push_back({LineKind::Cargo, load, GetCargoNameWithoutSpace(load.cargo), GetString(STR_CARGO_FLOW_AMOUNT, load.cargo, load.usage),
						this->detailed ? GetString(STR_CARGO_FLOW_CAPACITY, load.cargo, load.capacity) : std::string{}, GetString(STR_CARGO_FLOW_PERCENT, load.GetPercent()), word == STR_NULL ? std::string{} : GetString(word)});
			}
			const auto known = std::ranges::find_if(side, [](const CargoLoad &load) { return load.time > 0; });
			if (known != side.end()) this->lines.push_back({.kind = LineKind::Note, .name = GetTravelTime(known->time)});
		}
		if (this->detailed) this->lines.push_back({.kind = LineKind::Note, .name = this->distance});
	}

	uint GetIconSize() const { return GetCargoIconSize(ScaleGUITrad(16)); }
	int GetBarWidth() const { return ScaleGUITrad(22); }
	bool HasBars() const { return this->place != CargoFlowPlace::IndustryChain; }
	int GetColumnGap() const { return ScaleGUITrad(7); }

	int GetLineHeight(LineKind kind) const
	{
		if (kind == LineKind::Note) return GetCharacterHeight(FontSize::Small) + ScaleGUITrad(1);
		return std::max<int>(GetCharacterHeight(FontSize::Normal), this->GetIconSize()) + ScaleGUITrad(3);
	}

	/** Get the room above a line, which divides the directions from each other. */
	int GetRoomAbove(size_t line) const
	{
		return line > 0 && this->lines[line].kind == LineKind::Title ? ScaleGUITrad(7) : 0;
	}

	Point OnInitialPosition(int16_t sm_width, int16_t sm_height, [[maybe_unused]] int window_number) override
	{
		const int top = GetMainViewTop() + 2;
		const int bottom = GetMainViewBottom() - 2;
		Point pt{_cursor.pos.x - sm_width / 2, _cursor.pos.y + _cursor.total_size.y + _cursor.total_offs.y + 5};
		if (pt.y + sm_height > bottom) pt.y = _cursor.pos.y + _cursor.total_offs.y - 5 - sm_height;
		return {SoftClamp(pt.x, 0, _screen.width - sm_width), SoftClamp(pt.y, top, bottom - sm_height)};
	}

	void UpdateWidgetSize([[maybe_unused]] WidgetID widget, Dimension &size, [[maybe_unused]] const Dimension &padding, [[maybe_unused]] Dimension &fill, [[maybe_unused]] Dimension &resize) override
	{
		uint widest = 0;
		uint height = 2 * ScaleGUITrad(5);
		std::ranges::fill(this->columns, 0);
		for (size_t i = 0; i < this->lines.size(); i++) {
			const Line &line = this->lines[i];
			height += this->GetRoomAbove(i) + this->GetLineHeight(line.kind);
			switch (line.kind) {
				case LineKind::Title: widest = std::max(widest, GetStringBoundingBox(line.name).width + this->GetColumnGap() * 2 + GetStringBoundingBox(line.word, FontSize::Small).width); break;
				case LineKind::Note: widest = std::max(widest, this->GetIconSize() + this->GetColumnGap() + GetStringBoundingBox(line.name, FontSize::Small).width); break;
				case LineKind::Cargo: {
					const std::string *texts[] = {&line.name, &line.amount, &line.capacity, &line.percent, &line.word};
					for (size_t c = 0; c < std::size(texts); c++) this->columns[c] = std::max(this->columns[c], GetStringBoundingBox(*texts[c]).width);
					break;
				}
			}
		}
		uint list = this->GetIconSize() + this->GetColumnGap() + (this->HasBars() ? this->GetBarWidth() : 0);
		for (uint column : this->columns) list += column > 0 ? column + this->GetColumnGap() : 0;
		size.width = std::max(widest, list) + 2 * ScaleGUITrad(7);
		size.height = height;
	}

	void DrawWidget(const Rect &r, [[maybe_unused]] WidgetID widget) const override
	{
		AutoRestoreBackup light_ground(_light_ground, true);
		GfxBlendRect(r, {250, 250, 251});
		const ExtendedTextColour black{TextColour::Black, ExtendedTextColourFlag::Forced};
		const int hair = std::max(1, ScaleGUITrad(1) / 2);
		const int gap = this->GetColumnGap();
		const int icon = this->GetIconSize();
		const int left = r.left + ScaleGUITrad(7);
		const int right = r.right - ScaleGUITrad(7);
		const bool rtl = _current_text_dir == TD_RTL;
		/* In a language that is read from right to left the list is turned around. */
		auto turned = [&](int from, int to) { return rtl ? std::pair(left + right - to, left + right - from) : std::pair(from, to); };
		auto write = [&](int from, int to, int y, std::string_view text, AlignmentH align = AlignmentH::Start, FontSize font = FontSize::Normal) {
			const auto [l, t] = turned(from, to);
			DrawString(l, t, y, text, black, align, false, font);
		};

		int y = r.top + ScaleGUITrad(5);
		for (size_t i = 0; i < this->lines.size(); i++) {
			const Line &line = this->lines[i];
			const int height = this->GetLineHeight(line.kind);
			if (const int room = this->GetRoomAbove(i); room > 0) {
				GfxBlendRect({left, y + room / 2, right, y + room / 2 + hair - 1}, {190, 196, 206});
				y += room;
			}
			const int text = y + (height - GetCharacterHeight(FontSize::Normal)) / 2;
			switch (line.kind) {
				case LineKind::Title:
					write(left, right, text, line.name);
					write(left, right, text + GetCharacterHeight(FontSize::Normal) - GetCharacterHeight(FontSize::Small), line.word, AlignmentH::End, FontSize::Small);
					break;

				case LineKind::Note:
					write(left + icon + gap, right, y, line.name, AlignmentH::Start, FontSize::Small);
					break;

				case LineKind::Cargo: {
					int x = left;
					DrawCargoIcon(line.load.cargo, turned(x, x + icon - 1).first, y + (height - icon) / 2, icon);
					x += icon + gap;
					write(x, x + this->columns[0], text, line.name);
					x += this->columns[0] + gap;
					write(x, x + this->columns[1], text, line.amount, AlignmentH::End);
					x += this->columns[1] + gap;
					if (this->columns[2] > 0) {
						write(x, x + this->columns[2], text, line.capacity);
						x += this->columns[2] + gap;
					}

					if (!this->HasBars()) {
						write(x, x + this->columns[3], text, line.percent, AlignmentH::End);
						break;
					}

					/* The bar is as full as the vehicles. What is overloaded fills it. */
					const int bar_height = ScaleGUITrad(6);
					const int bar_top = y + (height - bar_height) / 2;
					const auto [bar_left, bar_right] = turned(x, x + this->GetBarWidth() - 1);
					DrawRoundedBox({bar_left, bar_top, bar_right, bar_top + bar_height - 1}, {222, 226, 232}, CARGO_FLOW_RIM, hair, bar_height / 2);
					const int filled = static_cast<int>(std::min(100U, line.load.GetPercent())) * this->GetBarWidth() / 100;
					if (filled > 0) {
						const auto [from, to] = turned(x, x + std::max(filled, bar_height) - 1);
						DrawRoundedBox({from, bar_top, to, bar_top + bar_height - 1}, GetCargoFlowColour(line.load.GetStep()), CARGO_FLOW_RIM, hair, bar_height / 2);
					}
					x += this->GetBarWidth() + gap;
					write(x, x + this->columns[3], text, line.percent, AlignmentH::End);
					x += this->columns[3] + gap;
					write(x, x + this->columns[4], text, line.word);
					break;
				}
			}
			y += height;
		}
	}

	void OnMouseLoop() override
	{
		if (!_cursor.in_window) return this->Close();
		const bool by_button = this->close_cond == TooltipCloseCondition::RightClick || (this->close_cond == TooltipCloseCondition::HoverViewport && _settings_client.gui.hover_delay_ms == 0);
		if (by_button ? !_right_button_down : !_mouse_hovering) return this->Close();
		const Point now = GetViewPlace(this->parent);
		if (this->view.x != now.x || this->view.y != now.y) return this->Close();
		if (!this->FollowCargoFlow()) return this->Close();
		if (this->detailed != _ctrl_pressed) {
			this->detailed = _ctrl_pressed;
			this->WriteLines();
			this->ReInit();
		}
	}
};

/** Get how far a point is from a line. */
static float GetDistanceToLine(const std::vector<RoutePoint> &points, float x, float y)
{
	float best = 1e9f;
	for (size_t i = 1; i < points.size(); i++) {
		const float dx = points[i].x - points[i - 1].x;
		const float dy = points[i].y - points[i - 1].y;
		const float length2 = dx * dx + dy * dy;
		const float t = length2 > 0.0f ? std::clamp(((x - points[i - 1].x) * dx + (y - points[i - 1].y) * dy) / length2, 0.0f, 1.0f) : 0.0f;
		best = std::min(best, std::hypot(x - points[i - 1].x - t * dx, y - points[i - 1].y - t * dy));
	}
	return best;
}

/**
 * Show the list of the cargoes, if the mouse is on a plate or on an arc.
 * @param place Where the cargo flow is shown.
 * @param w The window with the map.
 * @param pt Where the mouse is: in the main view in this window, in the window with the map in pixels from where the map begins.
 * @param close_cond When the list goes.
 * @return \c true if there is something to show.
 */
bool ShowCargoFlowTooltip(CargoFlowPlace place, Window *w, Point pt, TooltipCloseCondition close_cond)
{
	const CargoFlowMap &map = GetCargoFlowMap(place);
	if (place == CargoFlowPlace::World) {
		const Viewport &vp = *w->viewport;
		pt.x += UnScaleByZoomLower(vp.virtual_left, vp.zoom) - vp.left;
		pt.y += UnScaleByZoomLower(vp.virtual_top, vp.zoom) - vp.top;
	}

	const CargoFlowRoute *found = nullptr;
	for (uint32_t i : map.near_plates) {
		if (map.plates[i].box.Contains(pt)) found = &map.routes[map.plates[i].route];
	}
	if (found == nullptr) {
		float best = map.width / 2.0f + ScaleGUITrad(3);
		for (uint32_t i : map.near_routes) {
			const CargoFlowRoute &route = map.routes[i];
			if (route.pale || !route.area.Contains(pt)) continue;
			for (const CargoFlowSide &side : route.sides) {
				const float distance = GetDistanceToLine(side.points, static_cast<float>(pt.x), static_cast<float>(pt.y));
				if (distance > best) continue;
				best = distance;
				found = &route;
			}
		}
	}
	/* A station or an industry may have gone since this was worked out. */
	auto is_there = [&](int end) { return place == CargoFlowPlace::IndustryChain ? Industry::IsValidID(found->industries[end]) : Station::IsValidID(found->stations[end]); };
	if (found != nullptr && (!is_there(0) || !is_there(1))) found = nullptr;

	if (const auto *shown = dynamic_cast<const CargoFlowTooltipWindow *>(FindWindowById(WindowClass::ToolTips, 0)); shown != nullptr && found != nullptr &&
			shown->stations[0] == found->stations[0] && shown->stations[1] == found->stations[1] && shown->industries[0] == found->industries[0] && shown->industries[1] == found->industries[1]) return true;
	GuiShowTooltips(w, {}, close_cond);
	if (found == nullptr || !_cursor.in_window) return false;
	if (IsTimedTooltipShown()) return true; // What a key has just shown can be read first.
	new CargoFlowTooltipWindow(w, place, *found, close_cond);
	return true;
}

/*
 * This file is part of OpenTTD.
 * OpenTTD is free software; you can redistribute it and/or modify it under the terms of the GNU General Public License as published by the Free Software Foundation, version 2.
 * OpenTTD is distributed in the hope that it will be useful, but WITHOUT ANY WARRANTY; without even the implied warranty of MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.
 * See the GNU General Public License for more details. You should have received a copy of the GNU General Public License along with OpenTTD. If not, see <https://www.gnu.org/licenses/old-licenses/gpl-2.0>.
 */

/** @file industry_chain.cpp The industry chains on the map: arcs from each industry to the nearest one that takes its cargo, with the cargoes on small plates. */

#include "stdafx.h"
#include "industry_chain.h"
#include "blitter/factory.hpp"
#include "cargo_flow_map.h"
#include "cargotype.h"
#include "gfx_func.h"
#include "industry.h"
#include "light_look.h"
#include "smallmap_gui.h"
#include "smooth_map.h"
#include "strings_func.h"
#include "tilearea_type.h"
#include "window_func.h"
#include "window_gui.h"
#include "worker_thread.h"
#include "zoom_func.h"

#include "table/strings.h"

#include <array>
#include <atomic>
#include <cmath>
#include <map>

#include "safeguards.h"

static CargoTypes _industry_chain_left_out;                            ///< The cargoes that the player has left out.
static CargoTypes _industry_chain_carried;                             ///< The cargoes of all arcs, those that are left out too.
static std::vector<IndustryChainArc> _industry_chain_arcs;             ///< All arcs. They are kept until an industry comes or goes.
static std::map<IndustryID, IndustryChainPlace> _industry_chain_places; ///< The industries when the arcs were found.
static uint64_t _industry_chain_counter = 0;                           ///< Another number for every change of the arcs.
static IndustryID _industry_chain_focus = IndustryID::Invalid();       ///< The industry below the mouse.
static PlaceGrid _industry_chain_names;                                ///< What the plates leave free, if they can.
static bool _industry_chain_with_plates = false;                       ///< Whether there is room for the pictures of the cargoes.
static float _industry_chain_detail = 1.0f;                            ///< How much can be drawn without filling the map, from 0 to 1.
static uint8_t _industry_chain_strength = 0xFF;                        ///< How strong the colours are. Where the arcs would cover all of the land, it shines through.

/* ---- Which industries belong together. ---- */

/** Get how far two industries are from each other, as the income counts it. */
static int GetWay(const IndustryChainPlace &a, const IndustryChainPlace &b)
{
	return std::abs(a.x - b.x) + std::abs(a.y - b.y);
}

/**
 * Find the arcs.
 * @param places The industries.
 * @param link What the window with the chain shows. Without it every industry has an arc for each of its cargoes.
 * @return The arcs. For each pair of industries there is one for each direction, with all cargoes that go this way.
 */
std::vector<IndustryChainArc> FindIndustryChainArcs(const std::vector<IndustryChainPlace> &places, const std::optional<IndustryChainLink> &link)
{
	std::map<std::pair<IndustryID, IndustryID>, CargoTypes> arcs;

	if (link.has_value() && link->type != IT_INVALID) {
		/* As the lines in the window: from each industry of the type in the middle to and from the nearest one of each type beside it. */
		for (const IndustryChainPlace &middle : places) {
			if (middle.type != link->type) continue;
			for (const bool out : {false, true}) {
				if (out ? !link->customers : !link->producers) continue;
				std::array<const IndustryChainPlace *, NUM_INDUSTRYTYPES> nearest{};
				for (const IndustryChainPlace &other : places) {
					if (&other == &middle) continue;
					if (!(out ? middle.produced & other.accepted : other.produced & middle.accepted).Any()) continue;
					const IndustryChainPlace *&best = nearest[other.type];
					if (best == nullptr || GetWay(middle, other) < GetWay(middle, *best)) best = &other;
				}
				for (const IndustryChainPlace *other : nearest) {
					if (other == nullptr) continue;
					if (out) {
						arcs[{middle.index, other->index}] |= middle.produced & other->accepted;
					} else {
						arcs[{other->index, middle.index}] |= other->produced & middle.accepted;
					}
				}
			}
		}
		/* And each of the others to and from the nearest one of the type in the middle. */
		for (const IndustryChainPlace &other : places) {
			if (!link->from_others) break;
			for (const bool out : {false, true}) {
				if (out ? !link->customers : !link->producers) continue;
				const IndustryChainPlace *best = nullptr;
				for (const IndustryChainPlace &middle : places) {
					if (middle.type != link->type || &other == &middle) continue;
					if (!(out ? middle.produced & other.accepted : other.produced & middle.accepted).Any()) continue;
					if (best == nullptr || GetWay(middle, other) < GetWay(*best, other)) best = &middle;
				}
				if (best == nullptr) continue;
				if (out) {
					arcs[{best->index, other.index}] |= best->produced & other.accepted;
				} else {
					arcs[{other.index, best->index}] |= other.produced & best->accepted;
				}
			}
		}
	} else {
		CargoTypes wanted{};
		wanted.Set();
		if (link.has_value()) wanted = CargoTypes{}.Set(link->cargo);

		std::array<std::vector<const IndustryChainPlace *>, NUM_CARGO> makers;
		std::array<std::vector<const IndustryChainPlace *>, NUM_CARGO> takers;
		for (const IndustryChainPlace &place : places) {
			for (CargoType cargo : place.produced & wanted) makers[cargo].push_back(&place);
			for (CargoType cargo : place.accepted & wanted) takers[cargo].push_back(&place);
		}
		auto find_nearest = [](const IndustryChainPlace *place, const std::vector<const IndustryChainPlace *> &others) {
			const IndustryChainPlace *best = nullptr;
			for (const IndustryChainPlace *other : others) {
				if (other != place && (best == nullptr || GetWay(*place, *other) < GetWay(*place, *best))) best = other;
			}
			return best;
		};
		for (CargoType cargo{}; cargo < NUM_CARGO; cargo++) {
			for (const IndustryChainPlace *maker : makers[cargo]) {
				if (const IndustryChainPlace *taker = find_nearest(maker, takers[cargo]); taker != nullptr) arcs[{maker->index, taker->index}].Set(cargo);
			}
			for (const IndustryChainPlace *taker : takers[cargo]) {
				if (const IndustryChainPlace *maker = find_nearest(taker, makers[cargo]); maker != nullptr) arcs[{maker->index, taker->index}].Set(cargo);
			}
		}
	}

	std::vector<IndustryChainArc> result;
	result.reserve(arcs.size());
	for (const auto &[ends, cargoes] : arcs) result.push_back({ends.first, ends.second, cargoes});
	return result;
}

/** What the arcs were found from. As long as it is the same, they stay. */
struct IndustryChainSource {
	uint64_t industries = 0;                 ///< Another number if an industry has come or gone, or takes or makes something else.
	std::bitset<NUM_INDUSTRYTYPES> types{};  ///< The types of industries that are switched on.
	std::optional<IndustryChainLink> link{}; ///< What the window with the chain shows.

	bool operator==(const IndustryChainSource &) const = default;
};
static std::optional<IndustryChainSource> _industry_chain_source; ///< What the arcs were found from.

/** Get a number that changes with everything that the arcs depend on. */
static uint64_t GetIndustriesNumber()
{
	uint64_t number = 14695981039346656037ULL;
	auto add = [&](uint64_t value) { number = (number ^ value) * 1099511628211ULL; };
	for (const Industry *i : Industry::Iterate()) {
		add(static_cast<uint64_t>(i->index.base()) << 32 | i->location.tile.base());
		add(i->type);
		for (const auto &p : i->Produced()) add(to_underlying(p.cargo) + 1);
		for (const auto &a : i->Accepted()) add(to_underlying(a.cargo) + 256);
	}
	return number;
}

/** Find the arcs anew, if something has changed. */
static void FollowIndustries(const std::bitset<NUM_INDUSTRYTYPES> &types)
{
	IndustryChainSource source{GetIndustriesNumber(), types, GetIndustryChainLink()};
	if (_industry_chain_source == source) return;

	_industry_chain_places.clear();
	std::vector<IndustryChainPlace> places;
	for (const Industry *i : Industry::Iterate()) {
		if (!types.test(i->type)) continue;
		IndustryChainPlace place{i->index, i->type, static_cast<int>(TileX(i->location.tile)) + i->location.w / 2, static_cast<int>(TileY(i->location.tile)) + i->location.h / 2};
		for (const auto &p : i->Produced()) if (IsValidCargoType(p.cargo)) place.produced.Set(p.cargo);
		for (const auto &a : i->Accepted()) if (IsValidCargoType(a.cargo)) place.accepted.Set(a.cargo);
		places.push_back(place);
		_industry_chain_places[i->index] = place;
	}
	_industry_chain_arcs = FindIndustryChainArcs(places, source.link);
	_industry_chain_carried = {};
	for (const IndustryChainArc &arc : _industry_chain_arcs) _industry_chain_carried |= arc.cargoes;
	_industry_chain_source = std::move(source);
	_industry_chain_counter++;
}

/* ---- What is drawn. ---- */

/** Get the colour that the legend gives a type of industry. */
static Colour GetIndustryColour(IndustryType type)
{
	return GetSmoothMapColour(SmallMapType::Industries, GetIndustrySpec(type)->map_colour, 0);
}

/** Get the width of an arc in pixels. */
static float GetArcWidth(const CargoFlowMap &map, const CargoFlowRoute &route)
{
	if (route.pale) return std::min(map.width, _gui_scale * 0.0085f);
	return _industry_chain_focus != IndustryID::Invalid() ? std::max(map.width, _gui_scale * 0.016f) : map.width;
}

/** Say which arcs step back, and put the pictures on the others. */
static void ArrangeIndustryChain(CargoFlowMap &map)
{
	const bool any = std::ranges::any_of(map.routes, [](const CargoFlowRoute &r) { return r.industries[0] == _industry_chain_focus || r.industries[1] == _industry_chain_focus; });
	if (!any) _industry_chain_focus = IndustryID::Invalid();
	for (CargoFlowRoute &route : map.routes) route.pale = any && route.industries[0] != _industry_chain_focus && route.industries[1] != _industry_chain_focus;
	map.plates.clear();
	map.part = {0, 0, -1, -1};
	if (any || _industry_chain_with_plates) PlaceCargoFlowPlates(map, _industry_chain_names);
}

/**
 * Get everything ready to be drawn. What is there already is only made anew if something has changed.
 * @param view What the window shows.
 */
void PrepareIndustryChain(const IndustryChainView &view)
{
	FollowIndustries(view.types);

	CargoFlowMap &map = GetCargoFlowMap(CargoFlowPlace::IndustryChain);
	const CargoFlowState state{_industry_chain_counter << 2 | (view.town_names ? 1 : 0) | (view.industry_names ? 2 : 0), view.zoom, _gui_scale, _settings_client.gui.graph_line_thickness, 0, {}, 0, 0};
	if (map.state != state) {
		map = {};
		map.state = state;
		map.small = true;
		map.bars = false;

		_industry_chain_names = {};
		if (view.town_names) AddTownNames(_industry_chain_names, view.place);
		std::map<IndustryID, std::pair<Point, int>> ends; // Where each industry is, and half of its width.
		std::array<uint, NUM_INDUSTRYTYPES> name_widths{};
		for (const auto &[index, place] : _industry_chain_places) {
			const Industry *i = Industry::GetIfValid(index);
			if (i == nullptr) continue;
			const Point pt = view.place((TileX(i->location.tile) * 2 + i->location.w) * TILE_SIZE / 2, (TileY(i->location.tile) * 2 + i->location.h) * TILE_SIZE / 2);
			const int half = static_cast<int>((i->location.w + i->location.h) * view.square / 2.0f);
			ends[index] = {pt, half + ScaleGUITrad(2)};
			_industry_chain_names.Add({pt.x - half, pt.y - half / 2, pt.x + half, pt.y + half / 2});
			if (!view.industry_names) continue;
			uint &width = name_widths[i->type];
			if (width == 0) width = GetStringBoundingBox(GetIndustrySpec(i->type)->name, FontSize::Small).width;
			const int side = static_cast<int>(width / 2);
			_industry_chain_names.Add({pt.x - side, pt.y + ScaleGUITrad(2), pt.x + side, pt.y + ScaleGUITrad(2) + GetCharacterHeight(FontSize::Small)});
		}

		std::map<std::pair<IndustryID, IndustryID>, CargoFlowRoute> routes;
		for (const IndustryChainArc &arc : _industry_chain_arcs) {
			const bool back = arc.to < arc.from;
			const std::pair key{back ? arc.to : arc.from, back ? arc.from : arc.to};
			CargoTypes cargoes = arc.cargoes;
			cargoes.Reset(_industry_chain_left_out);
			if (cargoes.None() || !ends.contains(key.first) || !ends.contains(key.second)) continue;
			CargoFlowRoute &route = routes[key];
			for (int s = 0; s < 2; s++) {
				route.industries[s] = s == 0 ? key.first : key.second;
				std::tie(route.ends[s], route.room[s]) = ends[route.industries[s]];
			}
			CargoFlowSide &side = route.sides[back ? 1 : 0];
			for (const CargoSpec *cs : _sorted_cargo_specs) {
				if (cargoes.Test(cs->Index())) side.loads.push_back({.cargo = cs->Index(), .capacity = 1, .usage = 1});
			}
			side.shown = true;
			side.colour = GetIndustryColour(_industry_chain_places[arc.from].type);
		}

		/* The more there is on the same piece of land, the thinner it is. This is the same for all of the world, so that nothing changes while the map moves. */
		double all = 0.0;
		for (const auto &[key, route] : routes) all += std::hypot(route.ends[1].x - route.ends[0].x, route.ends[1].y - route.ends[0].y);
		const double land = static_cast<double>(Map::Size()) * view.square * view.square;
		const float apart = all > 0.0 ? static_cast<float>(land / all) * 100.0f / _gui_scale : 1000.0f;
		const float detail = _industry_chain_detail = std::clamp((apart - 8.0f) / 30.0f, 0.0f, 1.0f);
		const float most = std::max(2.0f, _gui_scale * 0.016f * map.state.thickness / 3.0f);
		map.width = std::max(1.2f, most * (0.45f + 0.55f * detail));
		map.rim = std::max(0.7f, _gui_scale * 0.0060f * (0.6f + 0.4f * detail));
		_industry_chain_strength = static_cast<uint8_t>(std::clamp(0.45f + apart / 11.0f, 0.0f, 1.0f) * 0xFF);
		_industry_chain_with_plates = apart > 30.0f;

		for (auto &[key, route] : routes) {
			FindCargoFlowArea(map, route);
			map.routes.push_back(std::move(route));
		}
		/* The short ones lie on top. They would be lost below the long ones. */
		std::ranges::stable_sort(map.routes, std::greater{}, [](const CargoFlowRoute &r) { return std::hypot(r.ends[1].x - r.ends[0].x, r.ends[1].y - r.ends[0].y); });
		ArrangeIndustryChain(map);
	}
	FindNearCargoFlows(map, view.part);
}

/** Forget the picture. The map does not show the chains any more. */
void ClearIndustryChain()
{
	GetCargoFlowMap(CargoFlowPlace::IndustryChain) = {};
	_industry_chain_names = {};
	_industry_chain_arcs.clear();
	_industry_chain_places.clear();
	_industry_chain_source.reset();
	_industry_chain_focus = IndustryID::Invalid();
}

/**
 * The mouse is on an industry: its own arcs stay, the others step back.
 * @param industry The industry, or an invalid one if the mouse is on none.
 * @return Whether the map has to be drawn anew.
 */
bool SetIndustryChainFocus(IndustryID industry)
{
	const IndustryID before = _industry_chain_focus;
	if (before == industry) return false;
	_industry_chain_focus = industry;
	ArrangeIndustryChain(GetCargoFlowMap(CargoFlowPlace::IndustryChain));
	return before != _industry_chain_focus;
}

/** The head of an arrow. */
struct ArrowHead {
	RoutePoint tip; ///< Its tip.
	float dx;       ///< Where it points to.
	float dy;       ///< Where it points to.
};

/**
 * Draw the head of an arrow.
 * @param dpi The part of the map that is drawn now.
 * @param head Where it is.
 * @param size How long it is. It is a little less wide.
 * @param edge So much larger it is on each side, for the line around it.
 * @param colour The colour.
 */
static void DrawArrowHead(const DrawPixelInfo &dpi, const ArrowHead &head, float size, float edge, Colour colour)
{
	static constexpr float SIDE = 0.48f; // Half the width, as a part of the length.

	const int reach = static_cast<int>(std::ceil(size + 2.0f * edge)) + 1;
	const Point middle{static_cast<int>(head.tip.x), static_cast<int>(head.tip.y)};
	const Rect area = Rect{middle.x, middle.y, middle.x, middle.y}.Expand(reach);
	if (!IsInDrawnPart(area, dpi)) return;
	const DrawPixelInfo piece = GetPieceToDraw(area, dpi);
	std::vector<uint8_t> coverage(static_cast<size_t>(piece.width) * piece.height);
	const float slope = 1.0f / std::hypot(1.0f, SIDE);
	for (int y = 0; y < piece.height; y++) {
		for (int x = 0; x < piece.width; x++) {
			const float px = piece.left + x - head.tip.x;
			const float py = piece.top + y - head.tip.y;
			const float back = -(px * head.dx + py * head.dy); // So far behind the tip.
			const float aside = std::abs(-px * head.dy + py * head.dx);
			const float inside = std::min(size - back, (back * SIDE - aside) * slope) + edge;
			coverage[static_cast<size_t>(y) * piece.width + x] = static_cast<uint8_t>(std::clamp(inside + 0.5f, 0.0f, 1.0f) * 0xFF);
		}
	}
	BlitterFactory::GetCurrentBlitter()->BlendRect(piece.dst_ptr, piece.width, piece.height, colour, coverage.data(), piece.width);
}

/**
 * Draw one direction of an arc: a line in the colour of the industry where it starts, with the heads of arrows that say where it goes.
 * @param dpi The part of the map that is drawn now.
 * @param side The direction.
 * @param width The width of the line.
 * @param rim The width of the line around it.
 * @param detail How much can be drawn without filling the map, from 0 to 1.
 * @param pale Whether it steps back.
 */
static void DrawIndustryChainSide(const DrawPixelInfo &dpi, const CargoFlowSide &side, float width, float rim, float detail, bool pale)
{
	if (side.points.size() < 2) return;
	Colour colour = side.colour;
	Colour edge = IsDarkColour(colour) ? Colour{250, 251, 253} : CARGO_FLOW_RIM;
	if (pale) {
		colour.a = 70;
		edge.a = 40;
	} else if (detail < 1.0f) {
		colour.a = _industry_chain_strength;
		edge.a = static_cast<uint8_t>((150 + 105 * detail) * _industry_chain_strength / 0xFF); // Where many lie beside each other, their edges would be stronger than their colours.
	}
	if (pale) {
		DrawRouteLine(dpi, side.points, width + 2.0f * rim, edge, 0);
		DrawRouteLine(dpi, side.points, width, colour, 0);
		return;
	}

	/* One arrow is at the end, and on a long arc there are more on the way. */
	float length = 0.0f;
	for (size_t i = 1; i < side.points.size(); i++) length += std::hypot(side.points[i].x - side.points[i - 1].x, side.points[i].y - side.points[i - 1].y);
	const float size = std::min(width * 2.4f + _gui_scale * 0.016f, length * 0.6f);
	const float every = length / (detail <= 0.0f ? 1.0f : std::max(1.0f, std::round(length / (_gui_scale * 0.8f))));
	std::vector<ArrowHead> heads;
	float next = every;
	float done = 0.0f;
	for (size_t i = 1; i < side.points.size(); i++) {
		const RoutePoint &a = side.points[i - 1];
		const RoutePoint &b = side.points[i];
		const float piece = std::hypot(b.x - a.x, b.y - a.y);
		if (piece < 0.001f) continue;
		const float dx = (b.x - a.x) / piece;
		const float dy = (b.y - a.y) / piece;
		for (; next <= done + piece + 0.01f; next += every) heads.push_back({{a.x + dx * (next - done), a.y + dy * (next - done)}, dx, dy});
		done += piece;
	}
	/* The line ends inside the last head, so that the tip stays sharp. */
	std::vector<RoutePoint> line = side.points;
	for (float rest = size * 0.6f; line.size() > 1; line.pop_back()) {
		RoutePoint &last = line.back();
		const RoutePoint &before = line[line.size() - 2];
		const float piece = std::hypot(last.x - before.x, last.y - before.y);
		if (piece > rest) {
			last = {last.x + (before.x - last.x) * rest / piece, last.y + (before.y - last.y) * rest / piece};
			break;
		}
		rest -= piece;
	}
	DrawRouteLine(dpi, line, width + 2.0f * rim, edge, 0);
	for (const ArrowHead &head : heads) DrawArrowHead(dpi, head, size, rim, edge);
	DrawRouteLine(dpi, line, width, colour, 0);
	for (const ArrowHead &head : heads) DrawArrowHead(dpi, head, size, 0.0f, colour);
}

/** Draw the arcs in one piece of the map. */
static void DrawIndustryChainPiece(const CargoFlowMap &map, const DrawPixelInfo &dpi)
{
	const float detail = _industry_chain_focus != IndustryID::Invalid() ? 1.0f : _industry_chain_detail;
	for (const bool pale : {true, false}) {
		for (uint32_t i : map.near_routes) {
			const CargoFlowRoute &route = map.routes[i];
			if (route.pale != pale || !IsInDrawnPart(route.area, dpi)) continue;
			const DrawPixelInfo piece = GetPieceToDraw(route.area, dpi);
			for (const CargoFlowSide &side : route.sides) DrawIndustryChainSide(piece, side, GetArcWidth(map, route), map.rim, detail, pale);
		}
	}
}

/** The pieces of the map that several threads draw together. */
struct IndustryChainWork {
	const CargoFlowMap *map = nullptr; ///< What is drawn. It stays until all pieces are done.
	std::vector<DrawPixelInfo> pieces{}; ///< The pieces.
	std::atomic<size_t> next = 0;      ///< The next one that nobody has begun.
	std::atomic<size_t> done = 0;      ///< So many are done.
	std::atomic<int> holders = 0;      ///< So many still look at this. The last one removes it.
};

static void LeaveIndustryChainWork(IndustryChainWork *work)
{
	if (work->holders.fetch_sub(1) == 1) delete work;
}

/** Draw pieces until there are none left. A thread that comes too late finds nothing to do. */
static void WorkOnIndustryChain(IndustryChainWork *work)
{
	for (size_t i = work->next++; i < work->pieces.size(); i = work->next++) {
		DrawIndustryChainPiece(*work->map, work->pieces[i]);
		work->done++;
		work->done.notify_all();
	}
	LeaveIndustryChainWork(work);
}

/**
 * Draw the arcs.
 * @param dpi The part of the map that is drawn now, counted from where the map begins.
 */
void DrawIndustryChainArcs(const DrawPixelInfo &dpi)
{
	static constexpr int ROWS = 64;   // The height of a piece.
	static constexpr size_t FEW = 100; // So few arcs need no help.

	const CargoFlowMap &map = GetCargoFlowMap(CargoFlowPlace::IndustryChain);
	if (map.near_routes.size() < FEW || dpi.height <= ROWS) {
		DrawIndustryChainPiece(map, dpi);
		return;
	}

	IndustryChainWork *work = new IndustryChainWork();
	work->map = &map;
	for (int top = 0; top < dpi.height; top += ROWS) work->pieces.push_back(GetPieceToDraw({dpi.left, dpi.top + top, dpi.left + dpi.width - 1, dpi.top + top + ROWS - 1}, dpi));
	const size_t count = work->pieces.size();
	const int helpers = static_cast<int>(std::min<size_t>(count - 1, 7));
	work->holders = helpers + 2;
	for (int i = 0; i < helpers; i++) _general_worker_pool.EnqueueJob<WorkOnIndustryChain>(work);
	WorkOnIndustryChain(work);
	for (size_t done = work->done; done < count; done = work->done) work->done.wait(done);
	LeaveIndustryChainWork(work);
}

/** Draw the pictures of the cargoes. */
void DrawIndustryChainPlates(const DrawPixelInfo &dpi)
{
	DrawCargoFlowPlates(CargoFlowPlace::IndustryChain, dpi);
}

/** Show what goes over the arc below the mouse. */
bool ShowIndustryChainTooltip(Window *w, Point pt, TooltipCloseCondition close_cond)
{
	return ShowCargoFlowTooltip(CargoFlowPlace::IndustryChain, w, pt, close_cond);
}

/* ---- The buttons for the cargoes, on the map. ---- */

/** Where the buttons are. */
struct IndustryChainButtons {
	std::vector<CargoType> cargoes{}; ///< The cargoes, in the order of their names.
	Rect ground{0, 0, -1, -1};        ///< The place of all.
	int size = 0;                     ///< The size of a button.
	int step = 0;                     ///< From one to the next one.
	int columns = 1;                  ///< So many are beside each other.
	int padding = 0;                  ///< Around all of them.

	Rect Get(size_t i) const
	{
		const int column = static_cast<int>(i % this->columns) * this->step;
		const int left = _current_text_dir == TD_RTL ? this->ground.right - this->padding - this->size + 1 - column : this->ground.left + this->padding + column;
		const int top = this->ground.top + this->padding + static_cast<int>(i / this->columns) * this->step;
		return {left, top, left + this->size - 1, top + this->size - 1};
	}
};

/** Find the place of the buttons in the lower corner of the map. They stay small enough for two rows. */
static IndustryChainButtons GetIndustryChainButtons(const Rect &map)
{
	IndustryChainButtons buttons;
	for (const CargoSpec *cs : _sorted_cargo_specs) {
		if (_industry_chain_carried.Test(cs->Index())) buttons.cargoes.push_back(cs->Index());
	}
	if (buttons.cargoes.empty()) return buttons;

	const int count = static_cast<int>(buttons.cargoes.size());
	const int gap = std::max(1, ScaleGUITrad(3) / 2);
	const int margin = ScaleGUITrad(3);
	buttons.padding = ScaleGUITrad(2);
	const int room = map.Width() - 2 * margin - 2 * buttons.padding + gap;
	int rows = 1;
	for (int size = 18; size >= 11; size--) {
		buttons.size = ScaleGUITrad(size);
		buttons.step = buttons.size + gap;
		buttons.columns = std::clamp(room / buttons.step, 1, count);
		rows = CeilDiv(count, buttons.columns);
		if (rows <= 2) break;
	}
	/* Two rows are equally long. */
	buttons.columns = CeilDiv(count, rows);
	const int width = buttons.columns * buttons.step - gap + 2 * buttons.padding;
	const int height = rows * buttons.step - gap + 2 * buttons.padding;
	const int left = _current_text_dir == TD_RTL ? map.right - margin - width + 1 : map.left + margin;
	buttons.ground = {left, map.bottom - margin - height + 1, left + width - 1, map.bottom - margin};
	return buttons;
}

/**
 * Draw the buttons.
 * @param map The place of the map.
 */
void DrawIndustryChainButtons(const Rect &map)
{
	const IndustryChainButtons buttons = GetIndustryChainButtons(map);
	if (buttons.cargoes.empty()) return;
	DrawRoundedBox(buttons.ground, {250, 250, 251, 205}, {64, 74, 92, 150}, std::max(1, ScaleGUITrad(1) / 2), ScaleGUITrad(4));
	for (size_t i = 0; i < buttons.cargoes.size(); i++) DrawFlowCargoButton(buttons.Get(i), buttons.cargoes[i], !_industry_chain_left_out.Test(buttons.cargoes[i]));
}

/** Find the button below the mouse. */
static CargoType GetIndustryChainButton(const Rect &map, Point pt)
{
	const IndustryChainButtons buttons = GetIndustryChainButtons(map);
	for (size_t i = 0; i < buttons.cargoes.size(); i++) {
		if (buttons.Get(i).Contains(pt)) return buttons.cargoes[i];
	}
	return INVALID_CARGO;
}

/** Is the mouse on the buttons, or between them? */
bool IsOnIndustryChainButtons(const Rect &map, Point pt)
{
	return GetIndustryChainButtons(map).ground.Contains(pt);
}

/** Leave a cargo out, or show it again. With Ctrl it is the only one, and then all are there again. */
void ClickIndustryChainButton(const Rect &map, Point pt)
{
	const CargoType cargo = GetIndustryChainButton(map, pt);
	if (cargo == INVALID_CARGO) return;
	if (_ctrl_pressed) {
		CargoTypes others = _industry_chain_carried;
		others.Reset(cargo);
		const bool alone = (_industry_chain_left_out & _industry_chain_carried) == others;
		_industry_chain_left_out = alone ? CargoTypes{} : others;
	} else {
		_industry_chain_left_out.Flip(cargo);
	}
	_industry_chain_counter++;
}

/** Show the text for the button below the mouse. */
void ShowIndustryChainButtonTooltip(Window *w, const Rect &map, Point pt, TooltipCloseCondition close_cond)
{
	const CargoType cargo = GetIndustryChainButton(map, pt);
	GuiShowTooltips(w, cargo == INVALID_CARGO ? EncodedString{} : GetFlowCargoTooltip(cargo), close_cond);
}

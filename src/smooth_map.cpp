/*
 * This file is part of OpenTTD.
 * OpenTTD is free software; you can redistribute it and/or modify it under the terms of the GNU General Public License as published by the Free Software Foundation, version 2.
 * OpenTTD is distributed in the hope that it will be useful, but WITHOUT ANY WARRANTY; without even the implied warranty of MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.
 * See the GNU General Public License for more details. You should have received a copy of the GNU General Public License along with OpenTTD. If not, see <https://www.gnu.org/licenses/old-licenses/gpl-2.0>.
 */

/**
 * @file smooth_map.cpp The picture inside the window with the map, drawn with smooth edges.
 *
 * The picture is made of blocks that are kept. Scrolling only copies them, and a block is drawn again only when something in it has changed.
 * What a block shows depends on nothing but the map, so several threads draw them side by side.
 *
 * Near, a square of the map covers several pixels. The ground is a smooth surface over the squares around a pixel, with an edge where its kind changes,
 * so that a coast has no steps. Roads, rails and buildings are stamps with soft edges on top of it. Far away many squares fall on one pixel, and it gets
 * the mean of their colours, in which rails and stations count more than the land.
 */

#include "stdafx.h"
#include "smooth_map.h"

#include "blitter/factory.hpp"
#include "bridge_map.h"
#include "clear_map.h"
#include "company_base.h"
#include "company_func.h"
#include "gfx_func.h"
#include "house.h"
#include "industry.h"
#include "industry_map.h"
#include "landscape.h"
#include "light_look.h"
#include "newgrf_object.h"
#include "object_map.h"
#include "palette_func.h"
#include "rail.h"
#include "road.h"
#include "road_map.h"
#include "settings_type.h"
#include "smallmap_colours.h"
#include "smallmap_gui.h"
#include "station_base.h"
#include "station_map.h"
#include "town.h"
#include "town_map.h"
#include "tree_map.h"
#include "tunnelbridge_map.h"
#include "underground_rail.h"
#include "underground_road.h"
#include "vehicle_base.h"
#include "water_map.h"
#include "worker_thread.h"
#include "zoom_func.h"

#include <atomic>
#include <chrono>
#include <map>
#include <mutex>

#include "safeguards.h"

extern LegendAndColour _legend_from_industries[NUM_INDUSTRYTYPES + 1];
extern uint _industry_to_list_pos[NUM_INDUSTRYTYPES];
extern LegendAndColour _legend_land_owners[NUM_NO_COMPANY_ENTRIES + MAX_COMPANIES + 1];
extern TypedIndexContainer<std::array<uint32_t, MAX_COMPANIES>, CompanyID> _company_to_list_pos;

/* Places. */

/**
 * Get the place of a point of the world on the map, in pixels, counted from the northern corner.
 * @param x The place in the world.
 * @param y The place in the world.
 * @param zoom So many units of the world are one step of the picture.
 */
Point GetMapPixel(int x, int y, int zoom)
{
	return {(y - x) * 2 / zoom, (y + x) / zoom};
}

/**
 * Get the point of the world that is seen at a place on the map.
 * @param px The place on the map, in pixels, counted from the northern corner.
 * @param py The place on the map, in pixels, counted from the northern corner.
 * @param zoom So many units of the world are one step of the picture.
 */
Point GetMapPlace(int px, int py, int zoom)
{
	return {(py * 2 - px) * zoom / 4, (py * 2 + px) * zoom / 4};
}

/** The number under which a step is saved. The nearest one came later than the others, which keep theirs. */
int8_t GetSavedMapStep(int step)
{
	return static_cast<int8_t>(step == 0 ? MAP_STEPS.size() - 1 : step - 1);
}

/** The step that was saved under a number. */
int GetMapStep(int8_t saved)
{
	if (saved == static_cast<int>(MAP_STEPS.size()) - 1) return 0;
	return Clamp<int>(saved, 0, MAP_STEPS.size() - 2) + 1;
}

/**
 * Choose the names that have room, so that none lies on another one.
 * @param places Where they would be. The first ones choose first.
 * @return For each one whether it is shown.
 */
std::vector<bool> ChooseNames(std::span<const Rect> places)
{
	std::vector<bool> shown(places.size(), false);
	/* In lines as high as the highest name, so that only those in three lines have to be compared. */
	int height = 1;
	for (const Rect &r : places) height = std::max(height, r.Height());
	std::map<int, std::vector<Rect>> lines;
	for (size_t i = 0; i < places.size(); i++) {
		const Rect &r = places[i];
		const int line = DivTowardsNegativeInf(r.top, height);
		bool is_free = true;
		for (int l = line - 1; l <= line + 1 && is_free; l++) {
			const auto it = lines.find(l);
			if (it == lines.end()) continue;
			is_free = std::ranges::none_of(it->second, [&](const Rect &o) { return o.left <= r.right && r.left <= o.right && o.top <= r.bottom && r.top <= o.bottom; });
		}
		if (!is_free) continue;
		lines[line].push_back(r);
		shown[i] = true;
	}
	return shown;
}

/** All towns, the largest one first. */
std::vector<const Town *> GetTownsBySize()
{
	std::vector<const Town *> towns;
	for (const Town *t : Town::Iterate()) towns.push_back(t);
	std::ranges::sort(towns, [](const Town *a, const Town *b) { return std::tuple(b->cache.population, a->index) < std::tuple(a->cache.population, b->index); });
	return towns;
}

/**
 * Leave out the towns whose names the main view does not show when it is so far away that it is a map. Of two names that would lie on each other, that of the larger town is shown.
 * @param[in,out] towns Some towns.
 * @param zoom How far away the view is.
 * @param height The height of a name in pixels.
 */
void LeaveOutHiddenTowns(std::vector<const Town *> &towns, ZoomLevel zoom, int height)
{
	if (zoom < ZoomLevel::DrawMap || !HasSmoothMap() || towns.empty()) return;

	/* It is worked out again when a name changes, comes or goes, and when one zooms. A town that grows waits until then, so that no half of a name is left. */
	static std::mutex lock;
	static uint64_t known = 0;
	static std::vector<bool> shown;
	std::lock_guard<std::mutex> guard(lock);
	uint64_t now = (static_cast<uint64_t>(zoom) << 32) + height;
	for (const Town *t : Town::Iterate()) {
		for (const uint64_t v : {static_cast<uint64_t>(t->index.base()), static_cast<uint64_t>(t->cache.sign.center), static_cast<uint64_t>(t->cache.sign.top), static_cast<uint64_t>(t->cache.sign.width_small)}) {
			now = (now ^ v) * 0x9E3779B97F4A7C15ull;
			now ^= now >> 29;
		}
	}
	if (now != known) {
		known = now;
		const std::vector<const Town *> all = GetTownsBySize();
		std::vector<Rect> places;
		for (const Town *t : all) {
			const int x = UnScaleByZoomLower(t->cache.sign.center, zoom);
			const int y = UnScaleByZoomLower(t->cache.sign.top, zoom);
			const int half = t->cache.sign.width_small / 2 + WidgetDimensions::scaled.fullbevel.left;
			places.push_back({x - half, y, x + half, y + height - 1});
		}
		const std::vector<bool> chosen = ChooseNames(places);
		shown.assign(Town::GetPoolSize(), true);
		for (size_t i = 0; i < all.size(); i++) shown[all[i]->index.base()] = chosen[i];
	}
	std::erase_if(towns, [](const Town *t) { return !shown[t->index.base()]; });
}

/* The colours. */

/** A colour of the land and the part of the greatest height at which it is found. */
struct HeightStep {
	float at;      ///< From 0 at the sea to 1.
	Colour colour; ///< The colour.
};

/** The colours of the map. */
struct MapColours {
	Colour outside;                    ///< Beyond the edge of the world.
	Colour water;                      ///< The open sea.
	Colour shallow;                    ///< Water beside the land.
	Colour land;                       ///< Land in the maps that are about something else.
	Colour urban;                      ///< The ground between the houses.
	Colour building;                   ///< Houses and industries.
	Colour building_line;              ///< The edge of a building.
	Colour quiet_building;             ///< Houses in the map of the industries.
	Colour quiet_line;                 ///< The edge of those.
	Colour road, road_edge, road_far;  ///< Roads, near and far.
	Colour rail, rail_edge;            ///< Rails.
	Colour bridge_side, tunnel;        ///< The sides of a bridge, and the mouth of a tunnel.
	Colour route;                      ///< Every way in the maps that do not tell them apart.
	Colour station, station_edge;      ///< Stations.
	Colour rail_station, truck_stop, bus_stop, airport, dock; ///< Stations, by their kind.
	Colour train, road_vehicle, ship, aircraft, vehicle; ///< Vehicles, by their kind, and all of them.
	Colour vehicle_edge;               ///< The edge of a vehicle.
	Colour rough, grass, bare, rainforest, fields, trees, forest, rocks, desert, snow; ///< What grows on the land.
	Colour industry_ground;            ///< What belongs to an industry in the map of the owners.
	Colour name, name_edge;            ///< The name of a town and the edge of its letters.
	int relief;                        ///< How strong the light on the hills is.
	int lines;                         ///< How strong the lines of height are.
	int scheme;                        ///< The colours of the original by which the land is coloured, or -1 if it has its own.
	std::array<HeightStep, 7> heights; ///< The land by its height.
};

static constexpr Colour Rgb(uint32_t rgb)
{
	return Colour(static_cast<uint8_t>(rgb >> 16), static_cast<uint8_t>(rgb >> 8), static_cast<uint8_t>(rgb));
}

/** Light. */
static constexpr MapColours LIGHT_COLOURS = {
	.outside = Rgb(0xD5DADF), .water = Rgb(0x8FC4E8), .shallow = Rgb(0xBFE1F5), .land = Rgb(0xEAEDDC), .urban = Rgb(0xE9DACD),
	.building = Rgb(0xD07F66), .building_line = Rgb(0xA95843), .quiet_building = Rgb(0xD8CCC0), .quiet_line = Rgb(0xC3B6A8),
	.road = Rgb(0xFFFFFF), .road_edge = Rgb(0x8D8A84), .road_far = Rgb(0xA7A39B), .rail = Rgb(0x3F4650), .rail_edge = Rgb(0xF4F4EF), .bridge_side = Rgb(0x6A6F76), .tunnel = Rgb(0x2B3036), .route = Rgb(0x7E8790),
	.station = Rgb(0x2C7BD4), .station_edge = Rgb(0xFFFFFF),
	.rail_station = Rgb(0x7B4A2B), .truck_stop = Rgb(0xF28A1E), .bus_stop = Rgb(0xFFD21F), .airport = Rgb(0xE3342F), .dock = Rgb(0x1F9AD6),
	.train = Rgb(0xE2231A), .road_vehicle = Rgb(0xFFC400), .ship = Rgb(0x0A6FC2), .aircraft = Rgb(0xFFFFFF), .vehicle = Rgb(0xFFD400), .vehicle_edge = Rgb(0x2B3036),
	.rough = Rgb(0xCBD29B), .grass = Rgb(0xBFE096), .bare = Rgb(0xD8C4A0), .rainforest = Rgb(0x74BE7C), .fields = Rgb(0xF2DA62), .trees = Rgb(0x3E9142), .forest = Rgb(0x17703A),
	.rocks = Rgb(0xA6A9AD), .desert = Rgb(0xF6DFAE), .snow = Rgb(0xF3F9FF), .industry_ground = Rgb(0x6D737A),
	.name = Rgb(0x23282E), .name_edge = Rgb(0xFFFFFF), .relief = 20, .lines = 0, .scheme = -1,
	.heights = {{{0.0f, Rgb(0xCDE6AF)}, {0.12f, Rgb(0xDDEBB2)}, {0.25f, Rgb(0xF0EBB6)}, {0.40f, Rgb(0xEFD79C)}, {0.60f, Rgb(0xDCB082)}, {0.80f, Rgb(0xC39A86)}, {1.0f, Rgb(0xFAF7F4)}}},
};

/** Dark, in the colours of the original. */
static constexpr MapColours DARK_COLOURS = {
	.outside = Rgb(0x0B0F12), .water = Rgb(0x1C4A8C), .shallow = Rgb(0x2F66AC), .land = Rgb(0x2C4420), .urban = Rgb(0x4A2A22),
	.building = Rgb(0x9C1C14), .building_line = Rgb(0x4E0A08), .quiet_building = Rgb(0x6E6A5C), .quiet_line = Rgb(0x35382C),
	.road = Rgb(0x0E1110), .road_edge = Rgb(0x55604A), .road_far = Rgb(0x0E1110), .rail = Rgb(0xC2C6C4), .rail_edge = Rgb(0x1B241B), .bridge_side = Rgb(0x8C928C), .tunnel = Rgb(0x0A0D0A), .route = Rgb(0x0E1110),
	.station = Rgb(0x7CC4FC), .station_edge = Rgb(0x14344C),
	.rail_station = Rgb(0x7A4A24), .truck_stop = Rgb(0xF08A24), .bus_stop = Rgb(0xFCE038), .airport = Rgb(0xF03A30), .dock = Rgb(0x7CC4FC),
	.train = Rgb(0xFC3A2C), .road_vehicle = Rgb(0xFCE038), .ship = Rgb(0x7CC4FC), .aircraft = Rgb(0xFFFFFF), .vehicle = Rgb(0xFFFFFF), .vehicle_edge = Rgb(0x101410),
	.rough = Rgb(0x55632F), .grass = Rgb(0x4B7A2E), .bare = Rgb(0x8C7446), .rainforest = Rgb(0x1F5A30), .fields = Rgb(0xC6B04A), .trees = Rgb(0x1E4A1C), .forest = Rgb(0x2FA03C),
	.rocks = Rgb(0x8E9294), .desert = Rgb(0xE0A85C), .snow = Rgb(0xBFE0F8), .industry_ground = Rgb(0x5A5E60),
	.name = Rgb(0xFFFFFF), .name_edge = Rgb(0x10160E), .relief = 26, .lines = 0, .scheme = 0, .heights = {},
};

/** An atlas, with stronger hills and lines of height. */
static constexpr MapColours ATLAS_COLOURS = {
	.outside = Rgb(0x26323B), .water = Rgb(0x2D6DA3), .shallow = Rgb(0x7DB8D8), .land = Rgb(0xC9CDA6), .urban = Rgb(0xD9C3AE),
	.building = Rgb(0xA32E22), .building_line = Rgb(0x5F140D), .quiet_building = Rgb(0xA89C8C), .quiet_line = Rgb(0x80766A),
	.road = Rgb(0xFFF4D2), .road_edge = Rgb(0x5E4A38), .road_far = Rgb(0xF6E3B8), .rail = Rgb(0x23262A), .rail_edge = Rgb(0xE9E4D2), .bridge_side = Rgb(0x4A4038), .tunnel = Rgb(0x1A1E22), .route = Rgb(0x4C4F4E),
	.station = Rgb(0x35A3F5), .station_edge = Rgb(0x0F2F4C),
	.rail_station = Rgb(0x6E3B1C), .truck_stop = Rgb(0xF28A1E), .bus_stop = Rgb(0xFFD21F), .airport = Rgb(0xE3342F), .dock = Rgb(0x35A3F5),
	.train = Rgb(0xE8231A), .road_vehicle = Rgb(0xFFC400), .ship = Rgb(0x5CC4FF), .aircraft = Rgb(0xFFFFFF), .vehicle = Rgb(0xFFFFFF), .vehicle_edge = Rgb(0x1A1E22),
	.rough = Rgb(0xA9AF6E), .grass = Rgb(0x8FBB62), .bare = Rgb(0xBFA477), .rainforest = Rgb(0x3E8C52), .fields = Rgb(0xE3C64C), .trees = Rgb(0x2B6B30), .forest = Rgb(0x0F5A2C),
	.rocks = Rgb(0x8E9296), .desert = Rgb(0xE9C384), .snow = Rgb(0xEEF6FD), .industry_ground = Rgb(0x555A60),
	.name = Rgb(0xFFFFFF), .name_edge = Rgb(0x1C2428), .relief = 40, .lines = 34, .scheme = -1,
	.heights = {{{0.0f, Rgb(0x79AE63)}, {0.10f, Rgb(0xA0C171)}, {0.22f, Rgb(0xD9D08A)}, {0.38f, Rgb(0xD3A566)}, {0.58f, Rgb(0xAE744C)}, {0.80f, Rgb(0x8F6E62)}, {1.0f, Rgb(0xF4F1EC)}}},
};

/** Get the look that the player has chosen. */
static MapLook GetMapLook()
{
	return static_cast<MapLook>(_settings_client.gui.smallmap_look);
}

/** Get the colours of that look. */
static const MapColours &GetMapColours()
{
	switch (GetMapLook()) {
		case MapLook::Dark: return DARK_COLOURS;
		case MapLook::Atlas: return ATLAS_COLOURS;
		default: return LIGHT_COLOURS;
	}
}

/** The mean of the four colours with which the original fills a square. */
static Colour GetMeanColour(uint32_t pixels)
{
	uint r = 0, g = 0, b = 0;
	for (int i = 0; i < 4; i++) {
		const Colour c = _cur_palette.palette[(pixels >> (8 * i)) & 0xFF];
		r += c.r;
		g += c.g;
		b += c.b;
	}
	return Colour(r / 4, g / 4, b / 4);
}

/** Whether the map is drawn with smooth edges. The player can choose the old maps. It needs a screen with all colours; with 256 of them the coarse picture of the original stays. */
bool HasSmoothMap()
{
	return GetMapLook() < MapLook::OldGreen && BlitterFactory::GetCurrentBlitter()->GetScreenDepth() == 32;
}

/**
 * The colour of the land at a height.
 * @param height The height, in squares.
 */
Colour GetSmoothMapHeightColour(uint height)
{
	const MapColours &c = GetMapColours();
	if (c.scheme >= 0) return GetMeanColour(_heightmap_schemes[c.scheme].height_colours[std::min<uint>(height, MAX_TILE_HEIGHT)]);

	const float at = std::min(1.0f, static_cast<float>(height) / std::max<int>(1, _settings_game.construction.map_height_limit));
	for (size_t i = 1; i < c.heights.size(); i++) {
		const HeightStep &a = c.heights[i - 1];
		const HeightStep &b = c.heights[i];
		if (at <= b.at) return MixColours(a.colour, b.colour, static_cast<uint8_t>(100.0f * (at - a.at) / (b.at - a.at)));
	}
	return c.heights.back().colour;
}

/**
 * The colour that stands for something in the legend, and in the picture too.
 * @param type What the map is about.
 * @param colour The colour that the original uses for it.
 * @param height The height it stands for, in squares, where the legend is about heights.
 */
Colour GetSmoothMapColour(SmallMapType type, PixelColour colour, uint height)
{
	const MapColours &c = GetMapColours();
	const uint8_t p = colour.p;
	const Colour same = _cur_palette.palette[p];
	switch (type) {
		case SmallMapType::Contour:
			if (p == PC_BLACK.p) return c.road;
			if (p == PC_GREY.p) return c.rail;
			if (p == PC_LIGHT_BLUE.p) return c.station;
			if (p == PC_DARK_RED.p) return c.building;
			if (p == PC_WHITE.p) return c.vehicle;
			return GetSmoothMapHeightColour(height);

		case SmallMapType::Vehicles:
			if (p == PC_RED.p) return c.train;
			if (p == PC_YELLOW.p) return c.road_vehicle;
			if (p == PC_LIGHT_BLUE.p) return c.ship;
			if (p == PC_WHITE.p) return c.aircraft;
			if (p == PC_BLACK.p) return c.route;
			if (p == PC_DARK_RED.p) return c.quiet_building;
			return same;

		case SmallMapType::Routes:
			if (p == PC_BLACK.p) return c.road;
			if (p == PC_GREY.p) return c.rail;
			if (p == PC_DARK_RED.p) return c.quiet_building;
			if (p == PC_VERY_DARK_BROWN.p) return c.rail_station;
			if (p == PC_ORANGE.p) return c.truck_stop;
			if (p == PC_YELLOW.p) return c.bus_stop;
			if (p == PC_RED.p) return c.airport;
			if (p == PC_LIGHT_BLUE.p) return c.dock;
			return same;

		case SmallMapType::Vegetation:
			if (p == PC_ROUGH_LAND.p) return c.rough;
			if (p == PC_GRASS_LAND.p) return c.grass;
			if (p == PC_BARE_LAND.p) return c.bare;
			if (p == PC_RAINFOREST.p) return c.rainforest;
			if (p == PC_FIELDS.p) return c.fields;
			if (p == PC_TREES.p) return c.trees;
			if (p == PC_GREEN.p) return c.forest;
			if (p == PC_GREY.p) return c.rocks;
			if (p == PC_ORANGE.p) return c.desert;
			if (p == PC_LIGHT_BLUE.p) return c.snow;
			if (p == PC_BLACK.p) return c.route;
			if (p == PC_DARK_RED.p) return c.building;
			return same;

		case SmallMapType::Owners:
			if (p == PC_WATER.p) return c.water;
			if (p == PC_DARK_RED.p) return c.building;
			if (p == PC_DARK_GREY.p) return c.industry_ground;
			return c.land;

		default:
			return same;
	}
}

/* What one needs to know of each square. */

/** What the ground of a square is. An edge is drawn between two that differ. */
enum GroundKind : uint8_t {
	GK_OUTSIDE,
	GK_WATER,
	GK_LAND,
	GK_URBAN,
	GK_FIRST_PLANT, ///< From here on what grows there.
};

/** What a square looks like on the map. */
struct MapSquare {
	uint32_t ground = 0; ///< The colour of the ground.
	uint32_t block = 0;  ///< The colour of what stands on it, or 0.
	uint32_t block_edge = 0; ///< The colour of its edge.
	uint32_t road = 0;   ///< The colour of the road.
	uint32_t rail = 0;   ///< The colour of the rails.
	uint16_t height = 0; ///< The height of the middle, in quarters.
	int8_t slope_x = 0;  ///< How much it rises along x, in halves.
	int8_t slope_y = 0;  ///< How much it rises along y, in halves.
	uint8_t kind = GK_OUTSIDE; ///< The kind of the ground.
	uint8_t road_bits = 0;   ///< Which ways the road goes.
	uint8_t track_bits = 0;  ///< Which ways the rails go.
	uint8_t shape = 0;       ///< To which sides what stands on it goes on.
	uint8_t trees = 0;       ///< How many trees.
	uint8_t weight = 0;      ///< How much what stands on it counts far away.
	uint8_t inset = 0;       ///< Whether what stands on it is a small one.
	uint8_t over = 0;        ///< Whether it covers the ways.
	uint32_t bridge = 0;     ///< The colour of the way on a bridge over it, or on its ramp.
	uint8_t bridge_axis = 0; ///< Where that goes: 1 along x, 2 along y.
	uint8_t tunnel = 0;      ///< From which side a way goes below the ground here, as the bits of a road.
	uint8_t bridge_road = 0; ///< Whether it is a road or water that is on the bridge.
	uint8_t tunnel_rail = 0; ///< Whether rails go below the ground.

	bool operator==(const MapSquare &) const = default;
};
static_assert(std::has_unique_object_representations_v<MapSquare>); // Its bytes tell whether something has changed.

/** All that is the same for the whole picture. */
struct MapPicture {
	SmoothMapView view{};
	std::array<uint32_t, MAX_TILE_HEIGHT + 1> heights{};
	std::array<uint32_t, MAX_COMPANIES> company{}; ///< The colours of the companies, 0 for one that is not shown.
	std::array<uint32_t, NUM_INDUSTRYTYPES> industry{}; ///< The colours of the industries, 0 for one that is not shown.
	std::array<uint32_t, 256> palette{};
};

static inline uint32_t Mix32(uint32_t a, uint32_t b, uint part)
{
	/* Two channels at a time. */
	const uint32_t rb = (((a & 0xFF00FF) * (256 - part) + (b & 0xFF00FF) * part) >> 8) & 0xFF00FF;
	const uint32_t g = (((a & 0x00FF00) * (256 - part) + (b & 0x00FF00) * part) >> 8) & 0x00FF00;
	return 0xFF000000 | rb | g;
}

static MapPicture MakePicture(const SmoothMapView &view)
{
	MapPicture p;
	p.view = view;
	for (uint i = 0; i <= MAX_TILE_HEIGHT; i++) p.heights[i] = GetSmoothMapHeightColour(i).data;
	for (uint i = 0; i < 256; i++) p.palette[i] = _cur_palette.palette[i].data | 0xFF000000;
	for (const Company *c : Company::Iterate()) {
		if (_legend_land_owners[_company_to_list_pos[c->index]].show_on_map) p.company[c->index.base()] = p.palette[GetColourGradient(c->colour, Shade::Light).p];
	}
	for (uint i = 0; i < NUM_INDUSTRYTYPES; i++) {
		if (!_legend_from_industries[_industry_to_list_pos[i]].show_on_map) continue;
		const bool blinks = i == view.highlight;
		p.industry[i] = blinks && view.highlight_state ? 0xFFFFFFFF : p.palette[GetIndustrySpec(static_cast<IndustryType>(i))->map_colour.p];
	}
	return p;
}

/** Whether a colour is so close to that of the land that one would hardly see it there. */
static inline bool IsNearLand(uint32_t colour)
{
	const Colour c(colour);
	const Colour land = GetMapColours().land;
	return std::abs(c.r - land.r) + std::abs(c.g - land.g) + std::abs(c.b - land.b) < 110;
}

/** A thing that owns a square in the map of the owners. */
static inline uint32_t GetOwnerColour(const MapPicture &p, Owner owner)
{
	if (owner == OWNER_TOWN) return GetMapColours().building.data;
	return owner < MAX_COMPANIES ? p.company[owner.base()] : 0;
}

/**
 * Find out how a square looks.
 * @param p The picture.
 * @param t The square.
 * @return What it looks like.
 */
static MapSquare LookAtSquare(const MapPicture &p, TileIndex t)
{
	MapSquare s;
	TileType type = GetTileType(t);
	if (type == TileType::Void) {
		s.ground = GetMapColours().outside.data;
		return s;
	}

	const MapColours &c = GetMapColours();
	const SmallMapType map = p.view.type;
	const uint x = TileX(t);
	const uint y = TileY(t);

	/* The land. */
	const int h00 = TileHeight(t);
	const int h10 = TileHeight(t + TileDiffXY(1, 0));
	const int h01 = TileHeight(t + TileDiffXY(0, 1));
	const int h11 = TileHeight(t + TileDiffXY(1, 1));
	s.height = h00 + h10 + h01 + h11;
	s.slope_x = Clamp(h10 + h11 - h00 - h01, -100, 100);
	s.slope_y = Clamp(h01 + h11 - h00 - h10, -100, 100);

	const bool by_height = map == SmallMapType::Contour || p.view.heights;
	s.kind = GK_LAND;
	s.ground = c.land.data;
	if (by_height) {
		const uint32_t low = p.heights[s.height / 4];
		s.ground = s.height % 4 == 0 ? low : Mix32(low, p.heights[std::min<uint>(s.height / 4 + 1, MAX_TILE_HEIGHT)], 64 * (s.height % 4));
	}
	const uint32_t bare_land = s.ground;

	auto make_water = [&]() {
		s.kind = GK_WATER;
		s.ground = c.water.data;
	};
	auto make_urban = [&]() {
		if (map == SmallMapType::Vegetation || map == SmallMapType::Owners || map == SmallMapType::LinkStats) return;
		s.kind = GK_URBAN;
		s.ground = Mix32(bare_land, c.urban.data, 170);
	};
	auto goes_on = [&](auto same) {
		if (x > 0 && same(t + TileDiffXY(-1, 0))) s.shape |= 1;
		if (same(t + TileDiffXY(0, 1))) s.shape |= 2;
		if (same(t + TileDiffXY(1, 0))) s.shape |= 4;
		if (y > 0 && same(t + TileDiffXY(0, -1))) s.shape |= 8;
	};
	auto put_block = [&](uint32_t colour, uint32_t edge, uint8_t weight) {
		s.block = colour;
		s.block_edge = edge;
		s.weight = weight;
	};
	auto put_house = [&]() {
		if (map == SmallMapType::Contour || map == SmallMapType::Vegetation) {
			put_block(c.building.data, c.building_line.data, 2);
		} else if (map == SmallMapType::Owners) {
			put_block(c.building.data, c.building_line.data, 3);
		} else {
			put_block(c.quiet_building.data, c.quiet_line.data, 2);
		}
	};
	auto put_plant = [&](const Colour &colour, uint8_t number) {
		if (map != SmallMapType::Vegetation) return;
		s.kind = GK_FIRST_PLANT + number;
		s.ground = colour.data;
	};
	auto put_grass = [&]() {
		if (GetTropicZone(t) == TropicZone::Rainforest) {
			put_plant(c.rainforest, 1);
		} else {
			put_plant(c.grass, 0);
		}
	};
	auto put_road = [&](RoadBits bits, Owner owner) {
		s.road_bits = bits.base();
		s.road = c.road.data;
		if (map == SmallMapType::Vehicles || map == SmallMapType::Vegetation) s.road = c.route.data;
		if (map == SmallMapType::Owners) {
			s.road = GetOwnerColour(p, owner);
			if (s.road == 0) s.road = c.route.data;
		}
		if (map == SmallMapType::Routes || map == SmallMapType::LinkStats) {
			const RoadType rt = GetRoadTypeRoad(t) != INVALID_ROADTYPE ? GetRoadTypeRoad(t) : GetRoadTypeTram(t);
			if (rt != INVALID_ROADTYPE) {
				const uint8_t own = GetRoadTypeInfo(rt)->map_colour.p;
				if (own != PC_BLACK.p) s.road = p.palette[own];
			}
		}
	};
	auto put_rail = [&](TrackBits bits, Owner owner) {
		s.track_bits = static_cast<uint8_t>(bits) & 0x3F;
		s.rail = c.rail.data;
		if (map == SmallMapType::Vehicles || map == SmallMapType::Industries || map == SmallMapType::Vegetation) s.rail = c.route.data;
		if (map == SmallMapType::Owners) {
			s.rail = GetOwnerColour(p, owner);
			if (s.rail == 0) s.rail = c.route.data;
		}
		if (map == SmallMapType::Routes || map == SmallMapType::LinkStats) {
			if (const RailType rt = GetRailType(t); rt != INVALID_RAILTYPE) {
				const uint8_t own = GetRailTypeInfo(rt)->map_colour.p;
				if (own != PC_GREY.p) s.rail = p.palette[own];
			}
		}
	};

	switch (type) {
		case TileType::Clear:
			if (map != SmallMapType::Vegetation) break;
			if (IsSnowTile(t)) {
				put_plant(c.snow, 4);
				break;
			}
			switch (GetClearGround(t)) {
				case ClearGround::Grass:
					if (GetClearDensity(t) < 3) {
						put_plant(c.bare, 2);
					} else {
						put_grass();
					}
					break;
				case ClearGround::Rough: put_plant(c.rough, 3); break;
				case ClearGround::Rocks: put_plant(c.rocks, 5); break;
				case ClearGround::Fields: put_plant(c.fields, 6); break;
				case ClearGround::Desert: put_plant(c.desert, 7); break;
				default: put_grass(); break;
			}
			break;

		case TileType::Trees:
			if (map != SmallMapType::Vegetation) break;
			if (GetTreeGround(t) == TreeGround::SnowOrDesert || GetTreeGround(t) == TreeGround::RoughSnow) {
				if (_settings_game.game_creation.landscape == LandscapeType::Arctic) {
					put_plant(c.snow, 4);
				} else {
					put_plant(c.desert, 7);
				}
			} else {
				put_grass();
			}
			s.trees = GetTreeCount(t);
			break;

		case TileType::Water:
			if (IsCoast(t) && !IsSlopeWithOneCornerRaised(GetTileSlope(t))) {
				put_grass();
			} else {
				make_water();
			}
			break;

		case TileType::House: {
			put_grass();
			make_urban();
			put_house();
			HouseID house = GetHouseType(t);
			if (HouseSpec::Get(house)->building_flags.Any({BuildingFlag::Size2x1, BuildingFlag::Size1x2, BuildingFlag::Size2x2})) {
				const TileIndex north = t + GetHouseNorthPart(house);
				goes_on([&](TileIndex other) {
					if (!IsTileType(other, TileType::House)) return false;
					HouseID o = GetHouseType(other);
					return other + GetHouseNorthPart(o) == north;
				});
			}
			break;
		}

		case TileType::Road: {
			put_grass();
			const Owner owner = GetRoadOwner(t, HasRoadTypeRoad(t) ? RoadTramType::Road : RoadTramType::Tram);
			if (owner == OWNER_TOWN) make_urban();
			if (IsNormalRoad(t)) {
				put_road(GetAllRoadBits(t), owner);
			} else if (IsLevelCrossing(t)) {
				put_road(GetCrossingRoadBits(t), owner);
				put_rail(GetCrossingRailBits(t), GetTileOwner(t));
			} else {
				put_road(DiagDirToRoadBits(GetRoadDepotDirection(t)), owner);
			}
			break;
		}

		case TileType::Railway:
			put_grass();
			put_rail(IsRailDepot(t) ? DiagDirToDiagTrackBits(GetRailDepotDirection(t)) : GetTrackBits(t), GetTileOwner(t));
			break;

		case TileType::Station: {
			put_grass();
			const StationType st = GetStationType(t);
			if (IsTileOnWater(t) || st == StationType::Buoy) make_water();
			if (st == StationType::RailWaypoint) {
				put_rail(GetRailStationTrackBits(t), GetTileOwner(t));
				break;
			}
			if (IsAnyRoadStop(t)) {
				if (IsDriveThroughStopTile(t)) {
					put_road(AxisToRoadBits(GetDriveThroughStopAxis(t)), GetTileOwner(t));
				} else {
					put_road(DiagDirToRoadBits(GetBayRoadStopDir(t)), GetTileOwner(t));
				}
				if (st == StationType::RoadWaypoint) break;
			}
			uint32_t colour = c.station.data;
			if (map == SmallMapType::Owners) {
				colour = GetOwnerColour(p, GetTileOwner(t));
				if (colour == 0) break;
			} else if (map == SmallMapType::Routes || map == SmallMapType::LinkStats) {
				switch (st) {
					case StationType::Rail: colour = c.rail_station.data; break;
					case StationType::Airport: colour = c.airport.data; break;
					case StationType::Truck: colour = c.truck_stop.data; break;
					case StationType::Bus: colour = c.bus_stop.data; break;
					default: colour = c.dock.data; break;
				}
			} else if (map != SmallMapType::Contour) {
				colour = c.route.data;
			}
			put_block(colour, c.station_edge.data, 8);
			s.inset = st == StationType::Buoy ? 1 : 0;
			s.over = 1;
			const StationID id = GetStationIndex(t);
			goes_on([&](TileIndex other) { return IsTileType(other, TileType::Station) && GetStationIndex(other) == id && GetStationType(other) == st; });
			break;
		}

		case TileType::Industry: {
			put_grass();
			if (IsTileOnWater(t)) make_water();
			const IndustryID id = GetIndustryIndex(t);
			if (map == SmallMapType::Industries) {
				const uint32_t colour = p.industry[Industry::Get(id)->type];
				if (colour == 0) break;
				/* A pale one would not be seen on the pale land without a darker edge, nor a dark one on the dark land without a lighter one. */
				put_block(colour, GetMapLook() == MapLook::Dark && IsNearLand(colour) ? Mix32(colour, 0xFFF0F0F0, 170) : Mix32(colour, 0xFF202020, IsNearLand(colour) ? 215 : 170), 16);
			} else if (map == SmallMapType::Owners) {
				put_block(c.industry_ground.data, Mix32(c.industry_ground.data, 0xFF101010, 100), 4);
			} else if (map == SmallMapType::Vegetation && IsTileForestIndustry(t)) {
				put_block(c.forest.data, Mix32(c.forest.data, 0xFF101010, 100), 4);
			} else {
				put_house();
				s.weight = 4;
			}
			s.over = 1;
			goes_on([&](TileIndex other) { return IsTileType(other, TileType::Industry) && GetIndustryIndex(other) == id; });
			break;
		}

		case TileType::Object: {
			put_grass();
			/* The mouth of a way below the ground is an object too. */
			const bool rail_mouth = _unfinished_portals.contains(t);
			if (rail_mouth || _unfinished_road_portals.contains(t)) {
				const DiagDirection inward = GetInclinedSlopeDirection(GetTileSlope(t));
				if (inward == DiagDirection::Invalid) break;
				uint32_t colour = rail_mouth ? c.rail.data : c.road.data;
				if (map == SmallMapType::Owners) colour = GetOwnerColour(p, GetTileOwner(t));
				if (map == SmallMapType::Vehicles || map == SmallMapType::Vegetation || colour == 0 || (rail_mouth && map == SmallMapType::Industries)) colour = c.route.data;
				s.tunnel = DiagDirToRoadBits(ReverseDiagDir(inward)).base();
				s.tunnel_rail = rail_mouth ? 1 : 0;
				if (rail_mouth) {
					s.rail = colour;
				} else {
					s.road = colour;
					s.road_bits = s.tunnel;
				}
				break;
			}
			if (IsTileOnWater(t)) make_water();
			if (map == SmallMapType::Owners) {
				const uint32_t colour = GetOwnerColour(p, GetTileOwner(t));
				if (colour == 0) break;
				put_block(colour, Mix32(colour, 0xFF101010, 100), 3);
			} else {
				if (IsObjectType(t, OBJECT_OWNED_LAND)) break;
				const ObjectSpec *spec = ObjectSpec::GetByTile(t);
				if (spec->ctrl_flags.Test(ObjectCtrlFlag::ViewportMapTypeSet) && spec->vport_map_type != OVMT_DEFAULT && spec->vport_map_type != OVMT_HOUSE) {
					if (spec->vport_map_type == OVMT_WATER) make_water();
					break;
				}
				put_house();
			}
			const ObjectID id = GetObjectIndex(t);
			goes_on([&](TileIndex other) { return IsTileType(other, TileType::Object) && GetObjectIndex(other) == id; });
			break;
		}

		case TileType::TunnelBridge:
			put_grass();
			switch (GetTunnelBridgeTransportType(t)) {
				case TransportType::Rail: put_rail(GetTunnelBridgeTrackBits(t), GetTileOwner(t)); break;
				case TransportType::Road:
					put_road(GetAnyRoadBits(t, RoadTramType::Road, true) | GetAnyRoadBits(t, RoadTramType::Tram, true), GetTileOwner(t));
					break;
				default: make_water(); break;
			}
			if (IsTunnel(t)) {
				/* Only the half outside is seen. */
				s.tunnel = DiagDirToRoadBits(ReverseDiagDir(GetTunnelBridgeDirection(t))).base();
				s.tunnel_rail = s.track_bits != 0 ? 1 : 0;
				s.track_bits = 0;
				s.road_bits &= s.tunnel;
			} else if (s.kind != GK_WATER) {
				s.bridge = s.track_bits != 0 ? s.rail : s.road;
				s.bridge_road = s.track_bits != 0 ? 0 : 1;
				s.bridge_axis = DiagDirToAxis(GetTunnelBridgeDirection(t)) == Axis::X ? 1 : 2;
			}
			break;

		default:
			break;
	}

	/* A bridge over it. */
	if (IsBridgeAbove(t)) {
		const TileIndex end = GetSouthernBridgeEnd(t);
		if (GetTunnelBridgeTransportType(end) == TransportType::Water) {
			s.bridge = c.water.data;
			s.bridge_road = 1;
		} else {
			const MapSquare ramp = LookAtSquare(p, end);
			s.bridge = ramp.bridge;
			s.bridge_road = ramp.bridge_road;
		}
		s.bridge_axis = GetBridgeAxis(t) == Axis::X ? 1 : 2;
	}
	return s;
}

/* The stamps: what stands on a square, with soft edges. */

/** How much of each pixel something covers. */
struct Stamp {
	int width = 0;
	int height = 0;
	std::vector<uint8_t> cover{};
	bool empty = true;
};

/** The stamps for one distance from which one looks at the map. */
struct Stamps {
	int ui_zoom = 0;
	int margin = 0; ///< So many pixels go beyond the square at each side.
	std::array<Stamp, 16> road, road_edge;
	std::array<Stamp, 64> rail, rail_edge;
	std::array<Stamp, 16> rail_half, rail_half_edge; ///< Rails from one side to the middle, by the bit of the side.
	std::array<Stamp, 16> mouth;                     ///< Where a tunnel begins, by the side from which one comes.
	std::array<Stamp, 3> bridge_rail, bridge_road, bridge_rail_edge, bridge_road_edge; ///< By the axis.
	std::array<Stamp, 32> block, block_edge, top_edge; ///< By the sides to which it goes on; the second half are the small ones.
	std::array<Stamp, 16> trees; ///< By their number, less one, times four, and one of four orders.
};

struct PointF {
	float x;
	float y;
};

static Stamps MakeStamps(int ui)
{
	Stamps st;
	st.ui_zoom = ui;
	st.margin = 4;
	const int width = 4 * ui + 2 * st.margin;
	const int height = 2 * ui + 2 * st.margin;

	/* From the square, whose sides go from 0 to 1, to pixels of the stamp. Its northern corner is at the top, in the middle. */
	auto place = [&](float tx, float ty) { return PointF{(ty - tx) * 2 * ui + 2 * ui + st.margin, (tx + ty) * ui + st.margin}; };

	auto make = [&](auto distance, float reach) {
		Stamp s;
		s.width = width;
		s.height = height;
		s.cover.resize(static_cast<size_t>(width) * height);
		for (int y = 0; y < height; y++) {
			for (int x = 0; x < width; x++) {
				const float covered = Clamp(reach + 0.5f - distance(x + 0.5f, y + 0.5f), 0.0f, 1.0f);
				s.cover[y * width + x] = static_cast<uint8_t>(covered * std::min(1.0f, 2.0f * reach) * 255.0f);
				if (covered > 0.0f) s.empty = false;
			}
		}
		return s;
	};
	auto to_line = [](float x, float y, PointF a, PointF b) {
		const float dx = b.x - a.x;
		const float dy = b.y - a.y;
		const float t = Clamp(((x - a.x) * dx + (y - a.y) * dy) / (dx * dx + dy * dy), 0.0f, 1.0f);
		return std::hypot(x - a.x - t * dx, y - a.y - t * dy);
	};

	const PointF middle = place(0.5f, 0.5f);
	const PointF sides[4] = {place(0.5f, 0.0f), place(1.0f, 0.5f), place(0.5f, 1.0f), place(0.0f, 0.5f)}; // North-west, south-west, south-east, north-east, as the bits of a road.
	const float road = ui >= 8 ? 2.0f : ui >= 4 ? 1.15f : ui >= 2 ? 0.65f : 0.4f;
	const float road_edge = ui >= 8 ? 3.0f : ui >= 4 ? 1.85f : ui >= 2 ? 1.05f : 0.0f;
	const float rail = ui >= 8 ? 1.4f : ui >= 4 ? 0.95f : ui >= 2 ? 0.75f : 0.55f;
	const float rail_edge = ui >= 8 ? 2.6f : ui >= 4 ? 1.8f : ui >= 2 ? 1.35f : 0.0f;

	for (uint bits = 1; bits < 16; bits++) {
		auto distance = [&](float x, float y) {
			float d = 1000.0f;
			for (int i = 0; i < 4; i++) {
				if (HasBit(bits, i)) d = std::min(d, to_line(x, y, middle, sides[i]));
			}
			return d;
		};
		st.road[bits] = make(distance, road);
		if (road_edge > 0.0f) st.road_edge[bits] = make(distance, road_edge);
		st.rail_half[bits] = make(distance, rail);
		if (rail_edge > 0.0f) st.rail_half_edge[bits] = make(distance, rail_edge);
	}
	for (int i = 0; i < 4; i++) {
		/* The mouth of a tunnel is a dark bar across the end of the way. */
		const bool along_x = i == 1 || i == 3;
		const PointF a = along_x ? place(0.5f, 0.12f) : place(0.12f, 0.5f);
		const PointF b = along_x ? place(0.5f, 0.88f) : place(0.88f, 0.5f);
		st.mouth[1 << i] = make([&](float x, float y) { return to_line(x, y, a, b); }, ui >= 8 ? 1.8f : ui >= 4 ? 1.2f : ui >= 2 ? 0.8f : 0.5f);
	}
	for (int axis = 1; axis <= 2; axis++) {
		/* A bridge has a dark rail at each side. */
		const PointF a = axis == 1 ? sides[3] : sides[0];
		const PointF b = axis == 1 ? sides[1] : sides[2];
		auto distance = [&](float x, float y) { return to_line(x, y, a, b); };
		const float beside = ui >= 4 ? 1.2f : ui >= 2 ? 0.8f : 0.5f;
		st.bridge_rail[axis] = make(distance, ui >= 2 ? std::max(rail, rail_edge - 0.4f) : rail);
		st.bridge_road[axis] = make(distance, road);
		st.bridge_rail_edge[axis] = make(distance, std::max(rail, rail_edge) + beside);
		st.bridge_road_edge[axis] = make(distance, road + beside);
	}
	/* Track::X, Y, Upper, Lower, Left, Right. */
	static constexpr int TRACK_SIDES[6][2] = {{3, 1}, {0, 2}, {3, 0}, {1, 2}, {0, 1}, {3, 2}};
	for (uint bits = 1; bits < 64; bits++) {
		auto distance = [&](float x, float y) {
			float d = 1000.0f;
			for (int i = 0; i < 6; i++) {
				if (HasBit(bits, i)) d = std::min(d, to_line(x, y, sides[TRACK_SIDES[i][0]], sides[TRACK_SIDES[i][1]]));
			}
			return d;
		};
		st.rail[bits] = make(distance, rail);
		if (rail_edge > 0.0f) st.rail_edge[bits] = make(distance, rail_edge);
	}

	/* A block: the distance from its four sides, in pixels. */
	const float side = 2.0f * ui / std::sqrt(5.0f) * 2.0f; // How far two opposite sides are from each other: 4u/sqrt(5).
	for (uint i = 0; i < 32; i++) {
		const float gap = i >= 16 ? 0.26f : ui >= 4 ? 0.07f : ui >= 2 ? 0.06f : 0.0f;
		auto distance = [&](float x, float y) {
			const float sx = (x - st.margin - 2 * ui) / (2.0f * ui);
			const float sy = (y - st.margin) / ui;
			const float tx = (sy - sx) / 2.0f;
			const float ty = (sy + sx) / 2.0f;
			/* Where it goes on, it reaches a little beyond the edge, so that no line is seen between. */
			const float d[4] = {
				(HasBit(i, 0) ? -0.12f : gap) - tx, ty - (HasBit(i, 1) ? 1.12f : 1.0f - gap),
				tx - (HasBit(i, 2) ? 1.12f : 1.0f - gap), (HasBit(i, 3) ? -0.12f : gap) - ty,
			};
			const float dx = std::max(d[0], d[2]) * side;
			const float dy = std::max(d[1], d[3]) * side;
			/* The corners are slightly round. */
			const float round = ui >= 8 ? 1.2f : ui >= 4 ? 0.6f : 0.3f;
			const float ox = std::max(dx + round, 0.0f);
			const float oy = std::max(dy + round, 0.0f);
			return std::hypot(ox, oy) - round + std::min(std::max(dx, dy) + round, 0.0f) + 0.5f;
		};
		st.block[i] = make(distance, 0.5f);
		if (ui >= 2) st.block_edge[i] = make([&](float x, float y) { return distance(x, y) - (ui >= 4 ? 0.7f : 0.5f); }, 0.5f);
		st.top_edge[i] = make([&](float x, float y) { return distance(x, y) - (ui >= 4 ? 1.0f : ui >= 2 ? 0.8f : 0.6f); }, 0.5f);
	}

	static constexpr PointF TREES[4][4] = {
		{{0.28f, 0.30f}, {0.74f, 0.66f}, {0.30f, 0.78f}, {0.76f, 0.22f}},
		{{0.68f, 0.26f}, {0.26f, 0.70f}, {0.76f, 0.76f}, {0.24f, 0.24f}},
		{{0.24f, 0.56f}, {0.70f, 0.34f}, {0.62f, 0.82f}, {0.36f, 0.14f}},
		{{0.54f, 0.72f}, {0.42f, 0.24f}, {0.84f, 0.42f}, {0.16f, 0.62f}},
	};
	for (uint i = 0; i < 16; i++) {
		st.trees[i] = make([&](float x, float y) {
			float d = 1000.0f;
			for (uint j = 0; j <= i / 4; j++) {
				const PointF at = place(TREES[i % 4][j].x, TREES[i % 4][j].y);
				d = std::min(d, std::hypot(x - at.x, y - at.y));
			}
			return d;
		}, ui >= 8 ? 2.4f : ui >= 4 ? 1.35f : ui >= 2 ? 0.8f : 0.5f);
	}
	return st;
}

static const Stamps &GetStamps(int ui_zoom)
{
	static std::map<int, Stamps> stamps;
	auto it = stamps.find(ui_zoom);
	if (it == stamps.end()) it = stamps.emplace(ui_zoom, MakeStamps(ui_zoom)).first;
	return it->second;
}

/* A block of the picture. */

static constexpr int BLOCK = 256; ///< Near, a block is so many pixels wide and high.

/** A block is so many pixels wide and high. Far out a pixel is more work, and blocks are smaller, so that there is some for each thread. */
static constexpr int GetBlockSize(int tile_zoom)
{
	return tile_zoom == 1 ? BLOCK : tile_zoom == 2 ? BLOCK / 2 : BLOCK / 4;
}

/** The parts of the nine squares around a pixel, for each place of the pixel in its square. */
struct Weights {
	int side = 0; ///< A square has so many places along each side.
	std::vector<std::array<uint16_t, 9>> parts{};
	std::vector<std::array<float, 6>> slopes{}; ///< How the parts along x and along y change.
	std::array<uint16_t, 257> sharp{}; ///< How much a kind of ground counts that has such a part, so that edges are clear.
};

static const Weights &GetWeights(int ui_zoom)
{
	static std::map<int, Weights> weights;
	auto it = weights.find(ui_zoom);
	if (it != weights.end()) return it->second;

	Weights w;
	w.side = 4 * ui_zoom;
	w.parts.resize(static_cast<size_t>(w.side) * w.side);
	w.slopes.resize(w.side);
	auto spline = [](float f, int i) {
		switch (i) {
			case 0: return 0.5f * (1.0f - f) * (1.0f - f);
			case 1: return 0.75f - (f - 0.5f) * (f - 0.5f);
			default: return 0.5f * f * f;
		}
	};
	for (int u = 0; u < w.side; u++) {
		const float fx = (u + 0.5f) / w.side;
		w.slopes[u] = {spline(fx, 0), spline(fx, 1), spline(fx, 2), fx - 1.0f, 1.0f - 2.0f * fx, fx};
		for (int v = 0; v < w.side; v++) {
			const float fy = (v + 0.5f) / w.side;
			auto &parts = w.parts[u * w.side + v];
			int sum = 0;
			for (int i = 0; i < 9; i++) {
				parts[i] = static_cast<uint16_t>(256.0f * spline(fx, i / 3) * spline(fy, i % 3) + 0.5f);
				sum += parts[i];
			}
			parts[4] += 256 - sum;
		}
	}
	const float power = ui_zoom >= 8 ? 12.0f : ui_zoom >= 4 ? 5.5f : ui_zoom >= 2 ? 3.2f : 2.0f;
	for (int i = 0; i <= 256; i++) w.sharp[i] = static_cast<uint16_t>(65535.0f * std::pow(i / 256.0f, power));
	return weights.emplace(ui_zoom, std::move(w)).first->second;
}

/** The squares that one block shows, and those around them. */
struct Squares {
	int left = 0;   ///< The first x.
	int top = 0;    ///< The first y.
	int width = 0;  ///< So many of them along x.
	int height = 0; ///< So many of them along y.
	std::vector<MapSquare> squares{};

	MapSquare &At(int x, int y) { return this->squares[static_cast<size_t>(x - this->left) * this->height + (y - this->top)]; }
	const MapSquare &At(int x, int y) const { return this->squares[static_cast<size_t>(x - this->left) * this->height + (y - this->top)]; }
};

/** A block that is kept. */
struct MapBlock {
	std::vector<uint32_t> pixels{};
	uint64_t hash = 0;       ///< What the squares looked like when it was drawn.
	uint64_t look = 0;       ///< What else it depends on.
	uint32_t checked = 0;    ///< When it was compared with the map, in milliseconds.
	uint32_t used = 0;       ///< When it was on the screen, by the number of the drawing.
};

using BlockKey = std::tuple<uint64_t, int, int>;
static std::map<BlockKey, MapBlock> _map_blocks;
static uint32_t _map_drawing = 0;
static constexpr int MAX_PIXELS = 240 * BLOCK * BLOCK; ///< So many pixels are kept, sixty megabytes.

static uint64_t HashBytes(uint64_t hash, const void *data, size_t length)
{
	const uint8_t *p = static_cast<const uint8_t *>(data);
	for (; length >= 8; length -= 8, p += 8) {
		uint64_t v;
		std::memcpy(&v, p, 8);
		hash = (hash ^ v) * 0x9E3779B97F4A7C15ull;
		hash ^= hash >> 29;
	}
	for (; length > 0; length--, p++) hash = (hash ^ *p) * 0x100000001B3ull;
	return hash;
}

/**
 * Make water lighter beside the land.
 * @param sq The squares.
 * @param c The colours.
 */
static void DrawShallows(Squares &sq, const MapColours &c)
{
	static constexpr uint8_t FAR = 18; // In thirds of a square.
	static thread_local std::vector<uint8_t> away;
	const int w = sq.width;
	const int h = sq.height;
	away.resize(sq.squares.size());
	bool water = false;
	bool land = false;
	for (size_t i = 0; i < away.size(); i++) {
		const uint8_t kind = sq.squares[i].kind;
		const bool dry = kind >= GK_LAND;
		away[i] = dry ? 0 : FAR;
		land |= dry;
		water |= kind == GK_WATER;
	}
	if (!water || !land) return;

	auto nearer = [&](size_t i, size_t from, int step) { away[i] = std::min<int>(away[i], away[from] + step); };
	for (int x = 1; x < w; x++) {
		for (int y = 1; y < h - 1; y++) {
			const size_t i = static_cast<size_t>(x) * h + y;
			if (away[i] == 0) continue;
			nearer(i, i - h - 1, 4);
			nearer(i, i - h, 3);
			nearer(i, i - h + 1, 4);
			nearer(i, i - 1, 3);
		}
	}
	for (int x = w - 2; x >= 0; x--) {
		for (int y = h - 2; y >= 1; y--) {
			const size_t i = static_cast<size_t>(x) * h + y;
			if (away[i] == 0) continue;
			nearer(i, i + h + 1, 4);
			nearer(i, i + h, 3);
			nearer(i, i + h - 1, 4);
			nearer(i, i + 1, 3);
		}
	}
	std::array<uint32_t, FAR + 1> shades;
	for (int i = 0; i <= FAR; i++) {
		const float far = std::max(0.0f, i - 3.0f) / (FAR - 3.0f);
		shades[i] = Mix32(c.shallow.data, c.water.data, static_cast<uint>(256.0f * far * (2.0f - far)));
	}
	for (size_t i = 0; i < away.size(); i++) {
		if (sq.squares[i].kind == GK_WATER) sq.squares[i].ground = shades[away[i]];
	}
}

/**
 * Look at all squares that a block shows.
 * @param p The picture.
 * @param bx The number of the block, to the right.
 * @param by The number of the block, downwards.
 * @param margin So many pixels around it count too.
 * @param sq The squares.
 */
static void LookAtSquares(const MapPicture &p, int bx, int by, int margin, Squares &sq)
{
	/* A pixel at X, Y is at the square (2Y - X) * z / 4u, (2Y + X) * z / 4u. */
	const int z = p.view.tile_zoom;
	const int side = 4 * p.view.ui_zoom;
	const int size = GetBlockSize(z);
	const int x0 = bx * size - margin;
	const int x1 = (bx + 1) * size + margin;
	const int y0 = by * size - margin;
	const int y1 = (by + 1) * size + margin;
	auto down = [&](int v) { return DivTowardsNegativeInf(v * z, side); };
	const int first_x = down(2 * y0 - x1) - 1;
	const int last_x = down(2 * y1 - x0) + 1;
	const int first_y = down(2 * y0 + x0) - 1;
	const int last_y = down(2 * y1 + x1) + 1;
	sq.left = std::max(-3, first_x);
	sq.top = std::max(-3, first_y);
	sq.width = std::max(0, std::min<int>(Map::SizeX() + 2, last_x) - sq.left + 1);
	sq.height = std::max(0, std::min<int>(Map::SizeY() + 2, last_y) - sq.top + 1);

	MapSquare outside;
	outside.ground = GetMapColours().outside.data;
	sq.squares.assign(static_cast<size_t>(sq.width) * sq.height, outside);
	if (sq.squares.empty()) return;

	/* Half of them are beside the block. */
	const int first = _settings_game.construction.freeform_edges ? 1 : 0;
	for (int x = std::max(first, sq.left); x < std::min<int>(Map::MaxX(), sq.left + sq.width); x++) {
		const int from = std::max({first, sq.top, down(2 * x0) + x - 2, down(4 * y0) - x - 3});
		const int to = std::min({static_cast<int>(Map::MaxY()) - 1, sq.top + sq.height - 1, down(2 * x1) + x + 2, down(4 * y1) - x + 3});
		MapSquare *s = &sq.squares[static_cast<size_t>(x - sq.left) * sq.height] - sq.top;
		for (int y = from; y <= to; y++) s[y] = LookAtSquare(p, TileXY(x, y));
	}
}

/** A layer of stamps: how much of each pixel is covered, and with which colour. */
struct Layer {
	int width = 0;
	std::vector<uint8_t> cover{};
	std::vector<uint32_t> colour{};
	bool used = false;

	void Begin(int width, int height)
	{
		this->width = width;
		if (this->used || this->cover.size() != static_cast<size_t>(width) * height) this->cover.assign(static_cast<size_t>(width) * height, 0);
		this->colour.resize(this->cover.size());
		this->used = false;
	}

	void Put(const Stamp &stamp, int x, int y, uint32_t colour)
	{
		if (stamp.empty) return;
		const int height = static_cast<int>(this->cover.size() / this->width);
		const int first_x = std::max(0, -x);
		const int last_x = std::min(stamp.width, this->width - x);
		const int last_y = std::min(stamp.height, height - y);
		if (first_x >= last_x) return;
		for (int sy = std::max(0, -y); sy < last_y; sy++) {
			const uint8_t *from = &stamp.cover[static_cast<size_t>(sy) * stamp.width];
			uint8_t *to = &this->cover[static_cast<size_t>(y + sy) * this->width + x + first_x];
			uint32_t *with = &this->colour[static_cast<size_t>(y + sy) * this->width + x + first_x];
			for (int sx = first_x; sx < last_x; sx++, to++, with++) {
				if (from[sx] <= *to) continue;
				*to = from[sx];
				*with = colour;
			}
		}
		this->used = true;
	}

	void Finish(std::vector<uint32_t> &pixels) const
	{
		if (!this->used) return;
		for (size_t i = 0; i < pixels.size(); i++) {
			const uint8_t c = this->cover[i];
			if (c == 0) continue;
			pixels[i] = c >= 254 ? this->colour[i] : Mix32(pixels[i], this->colour[i], c);
		}
	}
};

static inline uint64_t Spread(uint32_t c)
{
	return (static_cast<uint64_t>(c & 0xFF0000) << 16) | (static_cast<uint64_t>(c & 0x00FF00) << 8) | (c & 0xFF);
}

static inline uint32_t Gather(uint64_t c)
{
	/* Each channel was multiplied by 256. */
	return 0xFF000000 | static_cast<uint32_t>((c >> 24) & 0xFF0000) | static_cast<uint32_t>((c >> 16) & 0x00FF00) | static_cast<uint32_t>((c >> 8) & 0xFF);
}

static inline uint32_t Lighten(uint32_t c, float factor)
{
	const int f = static_cast<int>(factor * 256.0f);
	auto channel = [&](int shift) { return static_cast<uint32_t>(std::min<int>(255, ((c >> shift) & 0xFF) * f >> 8)) << shift; };
	return 0xFF000000 | channel(16) | channel(8) | channel(0);
}

static float GetLight(const MapPicture &p, float rise_x, float rise_y)
{
	/* The light comes from the left and a little from above. The land that has only one colour is nearly white, and a bright side would lose all of it. */
	const float light = GetMapColours().relief * 0.01f * (0.35f * rise_x + rise_y);
	const bool pale = GetMapLook() == MapLook::Light && p.view.type != SmallMapType::Contour && p.view.type != SmallMapType::Vegetation && !p.view.heights;
	return pale && light > 0.0f ? 1.0f + 0.06f * light / (light + 0.12f) : Clamp(1.0f + light, 0.5f, 1.4f);
}

/** Draw a block in which a square covers several pixels. */
static void DrawNearBlock(const MapPicture &p, const Stamps &stamps, const Weights &weights, int bx, int by, const Squares &sq, std::vector<uint32_t> &pixels)
{
	const MapColours &c = GetMapColours();
	const int ui = p.view.ui_zoom;
	const int side = 4 * ui;
	pixels.resize(BLOCK * BLOCK);

	/* What the nine squares around have in common, for each square once it is needed: 0 is not known, 1 all is the same, 2 the ground has one kind, 3 there is an edge. Four more: the height changes. */
	static thread_local std::vector<uint8_t> known;
	known.assign(sq.squares.size(), 0);

	for (int py = 0; py < BLOCK; py++) {
		const int y = by * BLOCK + py;
		int last_u = INT_MIN;
		int last_v = INT_MIN;
		const MapSquare *around[9] = {};
		uint8_t what = 1;
		uint32_t flat = c.outside.data;
		uint32_t *to = &pixels[static_cast<size_t>(py) * BLOCK];

		for (int px = 0; px < BLOCK; px++) {
			const int x = bx * BLOCK + px;
			const int across = 2 * y - x;
			const int along = 2 * y + x + 1;
			const int u = DivTowardsNegativeInf(across, side);
			const int v = DivTowardsNegativeInf(along, side);
			if (u != last_u || v != last_v) {
				last_u = u;
				last_v = v;
				if (u <= sq.left || v <= sq.top || u >= sq.left + sq.width - 1 || v >= sq.top + sq.height - 1) {
					what = 1;
					flat = c.outside.data;
				} else {
					const MapSquare *middle = &sq.At(u, v);
					uint8_t &k = known[middle - sq.squares.data()];
					for (int i = 0; i < 9; i++) around[i] = middle + (i / 3 - 1) * sq.height + (i % 3 - 1);
					if (k == 0) {
						bool same = true, kind = true, height = true;
						for (int i = 0; i < 9; i++) {
							same &= around[i]->ground == middle->ground;
							kind &= around[i]->kind == middle->kind;
							height &= around[i]->height == middle->height || around[i]->kind == GK_OUTSIDE;
						}
						k = (!kind ? 3 : !same ? 2 : 1) + (height || middle->kind == GK_OUTSIDE ? 0 : 4);
					}
					what = k;
					flat = middle->ground;
				}
			}
			if (what == 1) {
				to[px] = flat;
				continue;
			}

			const int fu = across - u * side;
			const int fv = along - v * side;
			const auto &part = weights.parts[fu * side + fv];
			float light = 1.0f;
			float line = 0.0f;
			if (what & 4) {
				const auto &sx = weights.slopes[fu];
				const auto &sy = weights.slopes[fv];
				float rise_x = 0.0f, rise_y = 0.0f, height = 0.0f;
				for (int i = 0; i < 3; i++) {
					const float h0 = around[3 * i]->height, h1 = around[3 * i + 1]->height, h2 = around[3 * i + 2]->height;
					const float row = h0 * sy[0] + h1 * sy[1] + h2 * sy[2];
					rise_x += sx[3 + i] * row;
					rise_y += sx[i] * (h0 * sy[3] + h1 * sy[4] + h2 * sy[5]);
					height += sx[i] * row;
				}
				rise_x *= 0.25f;
				rise_y *= 0.25f;
				light = GetLight(p, rise_x, rise_y);
				if (c.lines != 0 && p.view.type == SmallMapType::Contour && ui >= 2) {
					height = height * 0.25f + 0.5f;
					const float steep = std::hypot(rise_y - rise_x, 2.0f * (rise_x + rise_y)) / side;
					if (steep > 0.004f) line = Clamp(1.0f - std::abs(height - std::round(height)) / steep, 0.0f, 1.0f) * std::min(1.0f, steep / 0.03f);
				}
			}
			uint32_t colour;
			if ((what & 3) != 3) {
				colour = flat;
				if ((what & 3) == 2) {
					uint64_t sum = 0;
					for (int i = 0; i < 9; i++) sum += Spread(around[i]->ground) * part[i];
					colour = Gather(sum);
				}
				if (around[4]->kind != GK_WATER) {
					if (light != 1.0f) colour = Lighten(colour, light);
					if (line > 0.0f) colour = Mix32(colour, 0xFF3A2A1A, static_cast<uint>(line * c.lines * 2.56f));
				}
			} else {
				/* Each kind of ground gets its own mean, and those that have the largest part here push the others away. */
				uint8_t kinds[9];
				uint32_t parts[9];
				uint64_t sums[9];
				int n = 0;
				for (int i = 0; i < 9; i++) {
					int j = 0;
					while (j < n && kinds[j] != around[i]->kind) j++;
					if (j == n) {
						kinds[n] = around[i]->kind;
						parts[n] = 0;
						sums[n++] = 0;
					}
					parts[j] += part[i];
					sums[j] += Spread(around[i]->ground) * part[i];
				}
				float all = 0.0f, r = 0.0f, g = 0.0f, b = 0.0f;
				for (int j = 0; j < n; j++) {
					if (parts[j] == 0) continue;
					const float force = weights.sharp[parts[j]] + 0.01f;
					const float each = force / parts[j] * (kinds[j] >= GK_LAND ? light : 1.0f);
					all += force;
					r += each * ((sums[j] >> 32) & 0xFFFF);
					g += each * ((sums[j] >> 16) & 0xFFFF);
					b += each * (sums[j] & 0xFFFF);
				}
				auto channel = [&](float v) { return static_cast<uint32_t>(std::min(255.0f, v / all)); };
				colour = 0xFF000000 | channel(r) << 16 | channel(g) << 8 | channel(b);
			}
			to[px] = colour;
		}
	}

	/* What stands on the ground. */
	static thread_local Layer trees, block_edge, block, road_edge, road, rail_edge, rail, mouth, bridge_edge, bridge, top_edge, top;
	Layer *layers[] = {&trees, &block_edge, &block, &road_edge, &road, &rail_edge, &rail, &mouth, &bridge_edge, &bridge, &top_edge, &top};
	for (Layer *l : layers) l->Begin(BLOCK, BLOCK);
	for (int x = sq.left; x < sq.left + sq.width; x++) {
		for (int y = sq.top; y < sq.top + sq.height; y++) {
			const MapSquare &s = sq.At(x, y);
			if (s.block == 0 && s.road_bits == 0 && s.track_bits == 0 && s.trees == 0 && s.tunnel == 0 && s.bridge_axis == 0) continue;
			const int left = (y - x) * 2 * ui - 2 * ui - stamps.margin - bx * BLOCK;
			const int up = (x + y) * ui - stamps.margin - by * BLOCK;
			if (left >= BLOCK || up >= BLOCK || left + side + 2 * stamps.margin <= 0 || up + 2 * ui + 2 * stamps.margin <= 0) continue;
			if (s.trees != 0) trees.Put(stamps.trees[std::min(s.trees - 1, 3) * 4 + ((x * 7 + y * 13 + (x ^ y)) & 3)], left, up, c.trees.data);
			if (s.block != 0) {
				const uint shape = s.shape + (s.inset != 0 ? 16 : 0);
				(s.over != 0 ? top_edge : block_edge).Put((s.over != 0 ? stamps.top_edge : stamps.block_edge)[shape], left, up, s.block_edge);
				(s.over != 0 ? top : block).Put(stamps.block[shape], left, up, s.block);
			}
			if (s.road_bits != 0) {
				road_edge.Put(stamps.road_edge[s.road_bits & 15], left, up, c.road_edge.data);
				road.Put(stamps.road[s.road_bits & 15], left, up, s.road);
			}
			if (s.track_bits != 0) {
				rail_edge.Put(stamps.rail_edge[s.track_bits], left, up, c.rail_edge.data);
				rail.Put(stamps.rail[s.track_bits], left, up, s.rail);
			}
			if (s.tunnel != 0) {
				if (s.tunnel_rail != 0) {
					rail_edge.Put(stamps.rail_half_edge[s.tunnel], left, up, c.rail_edge.data);
					rail.Put(stamps.rail_half[s.tunnel], left, up, s.rail);
				}
				mouth.Put(stamps.mouth[s.tunnel], left, up, c.tunnel.data);
			}
			if (s.bridge_axis != 0) {
				bridge_edge.Put((s.bridge_road != 0 ? stamps.bridge_road_edge : stamps.bridge_rail_edge)[s.bridge_axis], left, up, c.bridge_side.data);
				bridge.Put((s.bridge_road != 0 ? stamps.bridge_road : stamps.bridge_rail)[s.bridge_axis], left, up, s.bridge);
			}
		}
	}
	for (const Layer *l : layers) l->Finish(pixels);
}

/**
 * The colour of a whole square, seen from far away.
 * @param p The picture.
 * @param s What the square looks like.
 * @param[out] weight How much it counts beside other squares.
 */
static uint32_t GetFarColour(const MapPicture &p, const MapSquare &s, float &weight)
{
	const MapColours &c = GetMapColours();
	uint32_t colour = s.ground;
	weight = 1.0f;
	if ((s.slope_x | s.slope_y) != 0 && s.kind != GK_WATER) colour = Lighten(colour, GetLight(p, s.slope_x * 0.5f, s.slope_y * 0.5f));
	if (s.trees != 0) colour = Mix32(colour, c.trees.data, 32 + 32 * s.trees);
	if (s.road_bits != 0) {
		colour = Mix32(colour, s.road == c.road.data ? c.road_far.data : s.road, 140);
		weight = s.kind == GK_URBAN ? 1.0f : 2.0f;
	}
	if (s.block != 0) {
		colour = Mix32(colour, s.block, s.over != 0 ? 256 : 180);
		if (s.weight >= 16 && IsNearLand(s.block)) colour = Mix32(colour, s.block_edge, 90);
		weight = s.weight * 0.5f;
	}
	if (s.track_bits != 0 || s.tunnel_rail != 0) {
		colour = Mix32(colour, s.rail, 230);
		weight = 3.0f;
	}
	if (s.bridge_axis != 0) {
		colour = Mix32(colour, s.bridge == GetMapColours().road.data ? GetMapColours().road_far.data : s.bridge, 230);
		weight = 3.0f;
	}
	return colour;
}

static MapPicture _map_of_squares; ///< What GetSmoothMapSquare() goes by.

/** Get ready to ask for the colours of single squares: the main view shows maps too when it is far away. */
void BeginSmoothMapSquares(const SmoothMapView &view)
{
	_map_of_squares = MakePicture(view);
}

/**
 * The colour of a whole square on the map.
 * @param tile The square.
 * @param bridges Whether the bridges over it are shown.
 * @param[out] weight How much it counts beside other squares.
 */
Colour GetSmoothMapSquare(TileIndex tile, bool bridges, float &weight)
{
	MapSquare square = LookAtSquare(_map_of_squares, tile);
	if (!bridges && IsBridgeAbove(tile)) square.bridge_axis = 0;
	return Colour(GetFarColour(_map_of_squares, square, weight));
}

/** Draw a block in which many squares fall on one pixel. */
class FarBlock {
	struct Sum {
		float r, g, b, all;
	};
	const MapPicture &p;
	const int bx, by;
	const int size;
	const int wide;
	const float step;
	std::vector<Sum> &sums;

	static std::vector<Sum> &GetSums()
	{
		static thread_local std::vector<Sum> sums;
		return sums;
	}

public:
	FarBlock(const MapPicture &p, int bx, int by) : p(p), bx(bx), by(by), size(GetBlockSize(p.view.tile_zoom)), wide(size + 2), step(1.0f / p.view.tile_zoom), sums(GetSums())
	{
		this->sums.assign(static_cast<size_t>(this->wide) * this->wide, Sum{});
	}

	/**
	 * Add a square to the pixels on which it falls.
	 * @param x Its place.
	 * @param y Its place.
	 * @param s What it looks like.
	 * @param many It stands for so many squares.
	 */
	void Add(int x, int y, const MapSquare &s, float many)
	{
		/* The middle of the square, counted from the middle of the first pixel of the sums, which has one more around the block. */
		const float fx = (y - x) * 2 * this->step - this->bx * this->size + 0.5f;
		const float fy = (x + y + 1) * this->step - this->by * this->size + 0.5f;
		if (fx < 0.0f || fy < 0.0f || fx >= this->wide - 1 || fy >= this->wide - 1) return;
		float weight;
		const uint32_t colour = GetFarColour(this->p, s, weight);
		weight *= many;
		const float r = weight * ((colour >> 16) & 0xFF);
		const float g = weight * ((colour >> 8) & 0xFF);
		const float b = weight * (colour & 0xFF);
		const int ix = static_cast<int>(fx);
		const int iy = static_cast<int>(fy);
		const float ax = fx - ix;
		const float ay = fy - iy;
		Sum *at = &this->sums[static_cast<size_t>(iy) * this->wide + ix];
		auto add = [&](Sum &sum, float part) {
			sum.r += r * part;
			sum.g += g * part;
			sum.b += b * part;
			sum.all += weight * part;
		};
		add(at[0], (1.0f - ax) * (1.0f - ay));
		add(at[1], ax * (1.0f - ay));
		add(at[this->wide], (1.0f - ax) * ay);
		add(at[this->wide + 1], ax * ay);
	}

	/** Look at the squares and add them all. Of open land and water, one in four stands for the others. */
	void AddAll()
	{
		const int z = this->p.view.tile_zoom;
		const int x0 = this->bx * this->size - 2;
		const int x1 = (this->bx + 1) * this->size + 2;
		const int y0 = this->by * this->size - 2;
		const int y1 = (this->by + 1) * this->size + 2;
		/* A pixel at X, Y is at the square (2Y - X) * z / 4, (2Y + X) * z / 4. */
		const int first = _settings_game.construction.freeform_edges ? 1 : 0;
		const int last_x = std::min<int>(Map::MaxX() - 1, (2 * y1 - x0) * z / 4 + 1);
		for (int x = std::max(first, (2 * y0 - x1) * z / 4 - 1); x <= last_x; x++) {
			const int from = std::max({first, x0 * z / 2 + x - 2, y0 * z - x - 2});
			const int to = std::min({static_cast<int>(Map::MaxY()) - 1, x1 * z / 2 + x + 2, y1 * z - x + 2});
			for (int y = from; y <= to; y++) {
				const TileIndex t = TileXY(x, y);
				const TileType type = GetTileType(t);
				const bool open = (type == TileType::Clear || type == TileType::Trees || type == TileType::Water) && !IsBridgeAbove(t);
				if (open && ((x | y) & 1) != 0) continue;
				this->Add(x, y, LookAtSquare(this->p, t), open ? 4.0f : 1.0f);
			}
		}
	}

	void Finish(std::vector<uint32_t> &pixels) const
	{
		pixels.resize(static_cast<size_t>(this->size) * this->size);
		for (int y = 0; y < this->size; y++) {
			const Sum *from = &this->sums[static_cast<size_t>(y + 1) * this->wide + 1];
			uint32_t *to = &pixels[static_cast<size_t>(y) * this->size];
			for (int x = 0; x < this->size; x++) {
				const Sum &s = from[x];
				if (s.all <= 0.001f) {
					to[x] = GetMapColours().outside.data;
					continue;
				}
				const float each = 1.0f / s.all;
				to[x] = 0xFF000000 | static_cast<uint32_t>(s.r * each) << 16 | static_cast<uint32_t>(s.g * each) << 8 | static_cast<uint32_t>(s.b * each);
			}
		}
	}
};

/** Several threads work on a list of blocks. The last one that is done with it takes it away. */
struct BlockWork {
	const MapPicture *picture = nullptr;
	const Stamps *stamps = nullptr;
	const Weights *weights = nullptr;
	std::vector<std::pair<BlockKey, MapBlock *>> blocks{};
	std::atomic<size_t> next = 0;
	std::atomic<size_t> done = 0;
	std::atomic<int> holders = 0;
};

static void WorkOnBlocks(BlockWork *work)
{
	static thread_local Squares squares;
	for (;;) {
		const size_t i = work->next.fetch_add(1);
		if (i >= work->blocks.size()) break;
		const auto [key, block] = work->blocks[i];
		const auto [look, bx, by] = key;
		const MapPicture &p = *work->picture;
		if (p.view.tile_zoom > 2) {
			FarBlock far(p, bx, by);
			far.AddAll();
			far.Finish(block->pixels);
		} else {
			const bool near = p.view.tile_zoom == 1;
			LookAtSquares(p, bx, by, near ? 7 * 2 * p.view.ui_zoom : 14, squares);
			const uint64_t hash = HashBytes(1, squares.squares.data(), squares.squares.size() * sizeof(MapSquare));
			if (block->pixels.empty() || hash != block->hash) {
				block->hash = hash;
				DrawShallows(squares, GetMapColours());
				if (near) {
					DrawNearBlock(p, *work->stamps, *work->weights, bx, by, squares, block->pixels);
				} else {
					FarBlock far(p, bx, by);
					for (int x = squares.left; x < squares.left + squares.width; x++) {
						for (int y = squares.top; y < squares.top + squares.height; y++) {
							const MapSquare &s = squares.At(x, y);
							if (s.kind != GK_OUTSIDE) far.Add(x, y, s, 1.0f);
						}
					}
					far.Finish(block->pixels);
				}
			}
		}
		work->done.fetch_add(1);
		work->done.notify_all();
	}
	if (work->holders.fetch_sub(1) == 1) delete work;
}

static uint32_t GetMilliseconds()
{
	return static_cast<uint32_t>(std::chrono::duration_cast<std::chrono::milliseconds>(std::chrono::steady_clock::now().time_since_epoch()).count());
}

/**
 * Draw the ground, the ways and the buildings.
 * @param dpi The part of the window that is drawn now.
 * @param view What the window shows.
 */
void DrawSmoothMap(const DrawPixelInfo &dpi, const SmoothMapView &view)
{
	const MapPicture picture = MakePicture(view);
	_map_drawing++;
	const uint32_t now = GetMilliseconds();

	/* All that a block depends on, beside the squares. */
	uint64_t look = HashBytes(2, picture.heights.data(), sizeof(picture.heights));
	const uint32_t rest[] = {
		static_cast<uint32_t>(view.type), static_cast<uint32_t>(view.tile_zoom), static_cast<uint32_t>(view.ui_zoom), static_cast<uint32_t>(view.heights), static_cast<uint32_t>(GetMapLook()),
	};
	look = HashBytes(look, rest, sizeof(rest));
	if (view.type == SmallMapType::Industries) look = HashBytes(look, picture.industry.data(), sizeof(picture.industry));
	if (view.type == SmallMapType::Owners) look = HashBytes(look, picture.company.data(), sizeof(picture.company));

	const int size = GetBlockSize(view.tile_zoom);

	/* The picture begins at the northern corner of the world, so that a block stays the same when the window scrolls. */
	const int left = dpi.left - view.scroll_x;
	const int top = dpi.top - view.scroll_y;
	const int first_x = DivTowardsNegativeInf(left, size);
	const int last_x = DivTowardsNegativeInf(left + dpi.width - 1, size);
	const int first_y = DivTowardsNegativeInf(top, size);
	const int last_y = DivTowardsNegativeInf(top + dpi.height - 1, size);

	BlockWork *work = new BlockWork();
	std::vector<std::pair<BlockKey, MapBlock *>> old;
	for (int by = first_y; by <= last_y; by++) {
		for (int bx = first_x; bx <= last_x; bx++) {
			const BlockKey key{look, bx, by};
			MapBlock &block = _map_blocks[key];
			block.used = _map_drawing;
			if (block.pixels.empty()) {
				block.checked = now;
				work->blocks.emplace_back(key, &block);
			} else if (now - block.checked >= 700) {
				old.emplace_back(key, &block);
			}
		}
	}

	/* When there is nothing new to draw, those that are there are compared with the map. */
	if (work->blocks.empty() && !old.empty()) {
		if (view.tile_zoom > 2) {
			/* A block far out is many squares, and a large world has many blocks: some at a time, the oldest first. */
			std::ranges::sort(old, {}, [](const auto &b) { return b.second->checked; });
			old.resize(std::min<size_t>(old.size(), 512 / view.tile_zoom));
		}
		for (const auto &b : old) b.second->checked = now;
		work->blocks = std::move(old);
	}

	work->picture = &picture;
	if (view.tile_zoom == 1) {
		work->stamps = &GetStamps(view.ui_zoom);
		work->weights = &GetWeights(view.ui_zoom);
	}
	const size_t count = work->blocks.size();
	const int helpers = static_cast<int>(std::min<size_t>(count > 0 ? count - 1 : 0, 7));
	work->holders = helpers + 2;
	for (int i = 0; i < helpers; i++) _general_worker_pool.EnqueueJob<WorkOnBlocks>(work);
	WorkOnBlocks(work);
	for (size_t done = work->done; done < count; done = work->done) work->done.wait(done);
	if (work->holders.fetch_sub(1) == 1) delete work;

	Blitter *blitter = BlitterFactory::GetCurrentBlitter();
	for (int by = first_y; by <= last_y; by++) {
		for (int bx = first_x; bx <= last_x; bx++) {
			const MapBlock &block = _map_blocks[{look, bx, by}];
			const int x0 = std::max(left, bx * size);
			const int x1 = std::min(left + dpi.width, (bx + 1) * size);
			const int y0 = std::max(top, by * size);
			const int y1 = std::min(top + dpi.height, (by + 1) * size);
			if (x0 >= x1 || y0 >= y1) continue;
			blitter->SetRect32(dpi.dst_ptr, x0 - left, y0 - top, &block.pixels[static_cast<size_t>(y0 - by * size) * size + (x0 - bx * size)], y1 - y0, x1 - x0, size);
		}
	}

	const size_t max_blocks = static_cast<size_t>(MAX_PIXELS / (size * size));
	if (_map_blocks.size() > max_blocks) {
		std::vector<uint32_t> ages;
		for (const auto &it : _map_blocks) ages.push_back(it.second.used);
		std::ranges::nth_element(ages, ages.begin() + (ages.size() - max_blocks / 2));
		const uint32_t limit = std::min(ages[ages.size() - max_blocks / 2], _map_drawing);
		std::erase_if(_map_blocks, [&](const auto &it) { return it.second.used < limit; });
	}
}

/** Forget the blocks. The window has closed, and what it shows next may be another world. */
void ClearSmoothMap()
{
	_map_blocks.clear();
}

/** The memory that the blocks take, in bytes. */
size_t GetSmoothMapMemory()
{
	size_t sum = 0;
	for (const auto &it : _map_blocks) sum += it.second.pixels.capacity() * sizeof(uint32_t);
	return sum;
}

/* What lies on the picture. */

/** Lay a colour over a part of the picture. */
static void BlendPart(const DrawPixelInfo &dpi, int x, int y, int width, int height, Colour colour, const uint8_t *cover, int pitch)
{
	const int x0 = std::max(x, dpi.left);
	const int y0 = std::max(y, dpi.top);
	const int x1 = std::min(x + width, dpi.left + dpi.width);
	const int y1 = std::min(y + height, dpi.top + dpi.height);
	if (x0 >= x1 || y0 >= y1) return;
	Blitter *blitter = BlitterFactory::GetCurrentBlitter();
	blitter->BlendRect(blitter->MoveTo(dpi.dst_ptr, x0 - dpi.left, y0 - dpi.top), x1 - x0, y1 - y0, colour, cover + static_cast<size_t>(y0 - y) * pitch + (x0 - x), pitch);
}

/**
 * Draw the vehicles: small round dots, so that a train is a short line.
 * @param dpi The part of the window that is drawn now.
 * @param view What the window shows.
 */
void DrawSmoothMapVehicles(const DrawPixelInfo &dpi, const SmoothMapView &view)
{
	const MapColours &c = GetMapColours();
	const bool about = view.type == SmallMapType::Vehicles;
	static constexpr int SIZE = 16; // The pixels of a dot, with room at its edge.
	static constexpr int STEPS = 4; // It may begin at so many places within a pixel.
	const float near = view.tile_zoom > 1 ? 1.1f : view.ui_zoom >= 8 ? 3.2f : view.ui_zoom >= 4 ? 2.3f : view.ui_zoom >= 2 ? 1.7f : 1.3f;
	const float radius = (about ? near * 1.25f : near) * (_gui_scale >= 150 ? 1.1f : 1.0f);

	auto make = [](float radius) {
		std::array<std::array<uint8_t, SIZE * SIZE>, STEPS * STEPS> dots;
		for (int i = 0; i < STEPS * STEPS; i++) {
			const float mx = SIZE / 2 + static_cast<float>(i % STEPS) / STEPS;
			const float my = SIZE / 2 + static_cast<float>(i / STEPS) / STEPS;
			for (int y = 0; y < SIZE; y++) {
				for (int x = 0; x < SIZE; x++) dots[i][y * SIZE + x] = static_cast<uint8_t>(255.0f * Clamp(radius + 0.5f - std::hypot(x + 0.5f - mx, y + 0.5f - my), 0.0f, 1.0f));
			}
		}
		return dots;
	};
	const auto dots = make(radius);
	const auto edges = make(radius + (view.tile_zoom > 1 ? 0.8f : 1.1f));

	struct Dot {
		int x, y, step;
		VehicleType type;
	};
	static std::vector<Dot> list;
	list.clear();
	const float scale = 4.0f * view.ui_zoom / (view.tile_zoom * 2.0f * TILE_SIZE);
	for (const Vehicle *v : Vehicle::Iterate()) {
		if (v->type == VehicleType::Effect) continue;
		if (v->vehstatus.Any({VehState::Hidden, VehState::Unclickable})) continue;
		const float x = (v->y_pos - v->x_pos) * scale + view.scroll_x;
		const float y = (v->y_pos + v->x_pos) * scale * 0.5f + view.scroll_y;
		if (x < dpi.left - SIZE || y < dpi.top - SIZE || x > dpi.left + dpi.width + SIZE || y > dpi.top + dpi.height + SIZE) continue;
		const int ix = static_cast<int>(std::floor(x));
		const int iy = static_cast<int>(std::floor(y));
		list.push_back({ix - SIZE / 2, iy - SIZE / 2, static_cast<int>((y - iy) * STEPS) * STEPS + static_cast<int>((x - ix) * STEPS), v->type});
	}
	Colour edge = c.vehicle_edge;
	for (const Dot &d : list) BlendPart(dpi, d.x, d.y, SIZE, SIZE, edge, edges[d.step].data(), SIZE);
	for (const Dot &d : list) {
		Colour colour = c.vehicle;
		if (about) {
			switch (d.type) {
				case VehicleType::Train: colour = c.train; break;
				case VehicleType::Road: colour = c.road_vehicle; break;
				case VehicleType::Ship: colour = c.ship; break;
				default: colour = c.aircraft; break;
			}
		}
		BlendPart(dpi, d.x, d.y, SIZE, SIZE, colour, dots[d.step].data(), SIZE);
	}
}

/**
 * Draw the name of a town or an industry, with a fine edge around its letters.
 * @param left The left end.
 * @param right The right end.
 * @param top The top.
 * @param name The name.
 */
void DrawSmoothMapName(int left, int right, int top, std::string_view name)
{
	static constexpr ExtendedTextColour edge{TextColour::White, {ExtendedTextColourFlag::Forced, ExtendedTextColourFlag::NoShade}};
	static constexpr ExtendedTextColour letters{TextColour::Black, {ExtendedTextColourFlag::Forced, ExtendedTextColourFlag::NoShade}};
	for (int y = -1; y <= 1; y++) {
		for (int x = -1; x <= 1; x++) {
			if (x != 0 || y != 0) DrawString(left + x, right + x, top + y, name, edge, AlignmentH::Start, false, FontSize::Small);
		}
	}
	DrawString(left, right, top, name, letters, AlignmentH::Start, false, FontSize::Small);
}

/**
 * Draw the frame around what the main view shows.
 * @param dpi The part of the window that is drawn now.
 * @param r The place of the frame.
 */
void DrawSmoothMapFrame(const DrawPixelInfo &dpi, const Rect &r)
{
	const int thick = std::max(2, (_gui_scale + 60) / 100);
	const int length = ScaleGUITrad(9);
	static std::vector<uint8_t> cover;
	auto part = [&](int left, int top, int right, int bottom, int more, Colour colour, uint8_t strength) {
		left -= more;
		top -= more;
		right += more;
		bottom += more;
		cover.assign(static_cast<size_t>(right - left) * (bottom - top), strength);
		BlendPart(dpi, left, top, right - left, bottom - top, colour, cover.data(), right - left);
	};
	/* Only the corners, as in the original, so that no line is taken for a road. Around them a dark edge, two steps wide. */
	const int across = std::min(length, r.Width() / 2);
	const int along = std::min(length, r.Height() / 2);
	for (int step = 0; step < 3; step++) {
		const int more = 2 - step;
		const Colour colour = step == 2 ? Rgb(0xFFFFFF) : Rgb(0x20262C);
		const uint8_t strength = step == 0 ? 60 : step == 1 ? 150 : 255;
		for (int corner = 0; corner < 4; corner++) {
			const bool east = (corner & 1) != 0;
			const bool south = (corner & 2) != 0;
			const int x = east ? r.right + 1 : r.left;
			const int y = south ? r.bottom + 1 : r.top;
			part(east ? x - across : x, south ? y - thick : y, east ? x : x + across, south ? y : y + thick, more, colour, strength);
			/* The upright part begins where the other one ends, so that nothing is darkened twice. */
			if (along > thick + 2 * more) part(east ? x - thick : x, south ? y - along : y + thick + 2 * more, east ? x : x + thick, south ? y - thick - 2 * more : y + along, more, colour, strength);
		}
	}
}

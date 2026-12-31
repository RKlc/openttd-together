/*
 * This file is part of OpenTTD.
 * OpenTTD is free software; you can redistribute it and/or modify it under the terms of the GNU General Public License as published by the Free Software Foundation, version 2.
 * OpenTTD is distributed in the hope that it will be useful, but WITHOUT ANY WARRANTY; without even the implied warranty of MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.
 * See the GNU General Public License for more details. You should have received a copy of the GNU General Public License along with OpenTTD. If not, see <https://www.gnu.org/licenses/old-licenses/gpl-2.0>.
 */

/** @file cargo_flow_map.h What is drawn of arcs with pictures of cargoes on them. The cargo flow and the industry chains have it in common. */

#ifndef CARGO_FLOW_MAP_H
#define CARGO_FLOW_MAP_H

#include "cargo_flow.h"
#include "cargo_icons.h"
#include "gfx_func.h"
#include "industry_type.h"
#include "route_line.h"
#include "station_type.h"
#include "zoom_func.h"

static constexpr Colour CARGO_FLOW_RIM{22, 28, 38}; ///< The dark line around the arcs, so that white can be seen on snow and yellow on sand.

/** One direction of a flow. */
struct CargoFlowSide {
	std::vector<CargoLoad> loads{};   ///< The cargoes, the fullest first. None if nothing goes this way.
	uint step = 0;                    ///< How full it is: that of the fullest cargo.
	bool shown = false;               ///< Whether it is on the map.
	Colour colour{};                  ///< Its colour, if that does not say how full it is.
	std::vector<RoutePoint> points{}; ///< Its line, in the direction of the cargo. Only worked out for what can be seen.
};

/** The flow between two stations. */
struct CargoFlowRoute {
	StationID stations[2]{};  ///< Its two ends.
	IndustryID industries[2]{IndustryID::Invalid(), IndustryID::Invalid()}; ///< Its two ends, if it goes from industry to industry.
	int room[2]{};            ///< Half the width of what stands at the ends, in pixels. The lines end beside it.
	bool pale = false;        ///< Whether it steps back, because the mouse is on something else.
	Point ends[2]{};          ///< Where they are, in the pixels of the nearest zoom.
	CargoFlowSide sides[2]{}; ///< First from the first to the second one, then back.
	std::vector<RoutePoint> middle{}; ///< The line between the lanes. Only worked out for what can be seen.
	Rect area{};              ///< All that the lines cover, in the pixels of this zoom.

	/** Get which of the two ends comes first, so that the arc between them goes up. */
	int GetFirstEnd() const { return this->ends[0].x > this->ends[1].x ? 1 : 0; }
	bool AreBothShown() const { return this->sides[0].shown && this->sides[1].shown; }
	uint GetFullness() const { return std::max(this->sides[0].shown ? this->sides[0].step : 0, this->sides[1].shown ? this->sides[1].step : 0); }
};

/** A small plate at the top of an arc, with the cargoes. */
struct CargoFlowPlate {
	size_t route = 0;                ///< The flow that it belongs to.
	CargoFlowPlateContent content{}; ///< The cargoes that are shown.
	std::string more{};              ///< How many there are beside them, as a text.
	int text_width = 0;              ///< The width of this text.
	Rect box{};                      ///< The place of the plate, in the pixels of this zoom.
};

/** A dot at a station. */
struct CargoFlowDot {
	RoutePoint middle{}; ///< Where it is.
	float size = 0.0f;   ///< Its width in pixels.
	Colour colour{};     ///< The colour of the company.
};

/** What the picture was made of. As long as it is the same, nothing has to be worked out anew. */
struct CargoFlowState {
	uint64_t counter = UINT64_MAX;   ///< The state of the links.
	uint64_t zoom = 0;               ///< How near the map is.
	int scale = 0;                   ///< The size of the interface.
	uint8_t thickness = 0;           ///< The thickness of lines.
	uint8_t colours = 0;             ///< The scale of colours.
	CargoFlowRange range{};          ///< The part of the scale that is shown.
	uint64_t companies = 0;          ///< The colours of the companies, which their dots have.
	size_t stations = 0;             ///< The number of stations. The arcs of one that is gone go with it.

	bool operator==(const CargoFlowState &) const = default;
};

/** All that is drawn of the cargo flow in one place. */
struct CargoFlowMap {
	CargoFlowState state{};            ///< What it was made of.
	ZoomLevel zoom = ZoomLevel::Min;   ///< So much farther away than the places of the stations the map is.
	bool small = false;                ///< Whether lines and plates are smaller than in the main view.
	bool bars = true;                  ///< Whether the plates say how full it is.

	float width = 0.0f;                ///< The width of a lane in pixels.
	float rim = 0.0f;                  ///< The width of the dark line on each side of it.
	std::vector<CargoFlowRoute> routes{}; ///< The flows, the least full first, so that the full ones lie on top.
	std::vector<CargoFlowPlate> plates{}; ///< The plates.
	std::vector<CargoFlowDot> dots{};     ///< The dots.

	Rect part{0, 0, -1, -1};           ///< The part of the map that can be seen.
	std::vector<uint32_t> near_routes{}; ///< The flows that can be seen there.
	std::vector<uint32_t> near_plates{}; ///< The plates that can be seen there.
	std::vector<uint32_t> near_dots{};   ///< The dots that can be seen there.

	int GetIconSize() const { return GetCargoIconSize(ScaleGUITrad(this->small ? 11 : 16)); }
	int GetPadding() const { return ScaleGUITrad(this->small ? 2 : 3); }
	int GetGap() const { return ScaleGUITrad(this->small ? 2 : 3); }
	int GetBarHeight() const { return this->bars ? std::max(3, ScaleGUITrad(this->small ? 1 : 2) + 1) + ScaleGUITrad(1) : 0; }
	int GetPointer() const { return ScaleGUITrad(this->small ? 4 : 5); }
	FontSize GetFont() const { return this->small ? FontSize::Small : FontSize::Normal; }
};

CargoFlowMap &GetCargoFlowMap(CargoFlowPlace place);
void AddTownNames(PlaceGrid &names, const std::function<Point(int, int)> &place);
RoutePoint GetCargoFlowPoint(const CargoFlowMap &map, const CargoFlowRoute &route, float t);
void FindCargoFlowArea(const CargoFlowMap &map, CargoFlowRoute &route);
void PlaceCargoFlowPlates(CargoFlowMap &map, const PlaceGrid &names);
void FindNearCargoFlows(CargoFlowMap &map, const Rect &part);
bool IsInDrawnPart(const Rect &r, const DrawPixelInfo &dpi);
DrawPixelInfo GetPieceToDraw(const Rect &r, const DrawPixelInfo &dpi);
bool IsDarkColour(Colour c);

void DrawFlowCargoButton(const Rect &tile, CargoType cargo, bool chosen); // cargo_flow_gui.cpp
EncodedString GetFlowCargoTooltip(CargoType cargo); // cargo_flow_gui.cpp

#endif /* CARGO_FLOW_MAP_H */

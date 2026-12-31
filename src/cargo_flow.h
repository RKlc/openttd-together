/*
 * This file is part of OpenTTD.
 * OpenTTD is free software; you can redistribute it and/or modify it under the terms of the GNU General Public License as published by the Free Software Foundation, version 2.
 * OpenTTD is distributed in the hope that it will be useful, but WITHOUT ANY WARRANTY; without even the implied warranty of MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.
 * See the GNU General Public License for more details. You should have received a copy of the GNU General Public License along with OpenTTD. If not, see <https://www.gnu.org/licenses/old-licenses/gpl-2.0>.
 */

/** @file cargo_flow.h The cargo flow on the map as arcs from station to station, with the cargoes on small plates. */

#ifndef CARGO_FLOW_H
#define CARGO_FLOW_H

#include "cargo_type.h"
#include "core/geometry_type.hpp"
#include "gfx_type.h"
#include "strings_type.h"
#include "window_type.h"

#include <functional>
#include <optional>
#include <string>
#include <unordered_map>
#include <vector>

class LinkGraphOverlay;
enum class TooltipCloseCondition : uint8_t;
struct Viewport;

/** How the cargo flow is shown on the map. */
enum class CargoFlowLook : uint8_t {
	Straight, ///< Straight lines, as in the original.
	Arcs,     ///< One arc with a lane for each direction.
};

/** Where the cargo flow is shown. */
enum class CargoFlowPlace : uint8_t {
	World,     ///< In the main view.
	MapWindow, ///< In the window with the map.
	IndustryChain, ///< In the window with the map, but it is not the cargo flow, it is the industry chain.
	End,       ///< End marker.
};

/** What one cargo needs of the way from one station to the next one. */
struct CargoLoad {
	CargoType cargo = INVALID_CARGO; ///< The cargo.
	uint capacity = 0;               ///< How much could be carried in a month.
	uint usage = 0;                  ///< How much is carried, or planned if that is more.
	bool shared = false;             ///< Whether one of the stations belongs to nobody.
	uint32_t time = 0;               ///< How long the way takes, in ticks. 0 if nobody knows yet.

	uint GetStep() const;
	uint GetPercent() const;
	bool operator==(const CargoLoad &) const = default;
};

static constexpr uint CARGO_FLOW_STEPS = 12;         ///< The scale from unused to overloaded has so many colours.
static constexpr uint CARGO_FLOW_SATURATED_STEP = 5; ///< The last one of them that is not overloaded.

/** The part of the scale that is shown on the map. */
struct CargoFlowRange {
	uint first = 0;                    ///< The first step that is shown.
	uint last = CARGO_FLOW_STEPS - 1;  ///< The last one.

	bool Contains(uint step) const { return step >= this->first && step <= this->last; }
	bool operator==(const CargoFlowRange &) const = default;

	bool IsLastNearer(float at) const;
	CargoFlowRange Move(bool move_last, float at) const;
};

extern CargoFlowRange _cargo_flow_range;

/** What a plate on an arc shows. */
struct CargoFlowPlateContent {
	std::vector<CargoLoad> loads{}; ///< The cargoes that have their picture on it.
	size_t more = 0;                ///< How many there are beside them.
};

/** Finds out quickly whether something is at a place already. */
class PlaceGrid {
	static constexpr int CELL = 128; ///< Width and height of a cell in pixels.
	std::unordered_map<uint64_t, std::vector<Rect>> cells{}; ///< What lies in each cell.

	template <typename TFunction>
	static bool AnyCell(const Rect &r, TFunction function);

public:
	void Add(const Rect &r);
	bool IsTaken(const Rect &r) const;
};

void SortCargoLoads(std::vector<CargoLoad> &loads);
std::vector<CargoLoad> MergeCargoLoads(const std::vector<CargoLoad> &there, const std::vector<CargoLoad> &back);
CargoFlowPlateContent ChoosePlateContent(std::vector<CargoLoad> loads);
StringID GetCargoFlowWord(const CargoLoad &load);
std::string GetCargoNameWithoutSpace(CargoType cargo);

bool HasCargoFlowArcs();
bool HasCargoFlowArcs(const Viewport &vp);
Colour GetCargoFlowColour(uint step);

void PrepareCargoFlow(const LinkGraphOverlay &overlay, const Viewport &vp);
void PrepareCargoFlow(const LinkGraphOverlay &overlay, uint64_t zoom, const Rect &part, const std::function<Point(int, int)> &place);
void DrawCargoFlowArcs(CargoFlowPlace place, const DrawPixelInfo &dpi);
void DrawCargoFlowPlates(CargoFlowPlace place, DrawPixelInfo dpi);
bool ShowCargoFlowTooltip(CargoFlowPlace place, Window *w, Point pt, TooltipCloseCondition close_cond);

/** The mouse on the scale with its two handles. */
struct CargoFlowScaleMouse {
	std::optional<bool> dragged{}; ///< The handle that the mouse holds: \c false for the first one.

	void OnClick(const Rect &r, int x, int click_count);
};

int GetCargoFlowScaleHeight();
void DrawCargoFlowScale(const Rect &r);

uint GetCargoFlowLegendHeight(uint width);
void DrawCargoFlowLegend(const Rect &r, CargoTypes chosen);
Rect GetCargoFlowLegendScale(const Rect &r);
std::optional<uint> GetCargoFlowLegendButton(const Rect &r, Point pt);
bool ShowCargoFlowLegendTooltip(Window *w, const Rect &r, Point pt, TooltipCloseCondition close_cond);

void ShowCargoFlowLegend();

#endif /* CARGO_FLOW_H */

/*
 * This file is part of OpenTTD.
 * OpenTTD is free software; you can redistribute it and/or modify it under the terms of the GNU General Public License as published by the Free Software Foundation, version 2.
 * OpenTTD is distributed in the hope that it will be useful, but WITHOUT ANY WARRANTY; without even the implied warranty of MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.
 * See the GNU General Public License for more details. You should have received a copy of the GNU General Public License along with OpenTTD. If not, see <https://www.gnu.org/licenses/old-licenses/gpl-2.0>.
 */

/** @file industry_chain.h The industry chains on the map: arcs from each industry to the nearest one that takes its cargo, with the cargoes on small plates. */

#ifndef INDUSTRY_CHAIN_H
#define INDUSTRY_CHAIN_H

#include "cargo_type.h"
#include "core/geometry_type.hpp"
#include "gfx_type.h"
#include "industry_type.h"
#include "window_type.h"

#include <bitset>
#include <functional>
#include <optional>
#include <vector>

enum class TooltipCloseCondition : uint8_t;

/** What the window with the chain of an industry or of a cargo shows, while the map is linked to it. */
struct IndustryChainLink {
	IndustryType type = IT_INVALID;  ///< The type of industry in the middle.
	CargoType cargo = INVALID_CARGO; ///< The cargo, if the window shows one and no industry.
	bool producers = true;           ///< Whether the map shows who brings something.
	bool customers = true;           ///< Whether it shows who gets something.
	bool from_others = false;        ///< Whether each industry beside the middle has an arc of its own too, and not only the nearest ones.

	bool operator==(const IndustryChainLink &) const = default;
};

std::optional<IndustryChainLink> GetIndustryChainLink(); // industry_gui.cpp

/** An industry as the search for the nearest one sees it. */
struct IndustryChainPlace {
	IndustryID index = IndustryID::Invalid(); ///< The industry.
	IndustryType type = IT_INVALID;           ///< Its type.
	int x = 0;                                ///< Where its middle is, in squares.
	int y = 0;                                ///< Where its middle is, in squares.
	CargoTypes produced{};                    ///< What it makes.
	CargoTypes accepted{};                    ///< What it takes.
};

/** The way from one industry to the nearest one that takes something of it, or from the nearest one that makes what it needs. */
struct IndustryChainArc {
	IndustryID from = IndustryID::Invalid(); ///< Who makes it.
	IndustryID to = IndustryID::Invalid();   ///< Who takes it.
	CargoTypes cargoes{};                    ///< What goes this way.

	bool operator==(const IndustryChainArc &) const = default;
};

std::vector<IndustryChainArc> FindIndustryChainArcs(const std::vector<IndustryChainPlace> &places, const std::optional<IndustryChainLink> &link);

/** What the window with the map shows. */
struct IndustryChainView {
	std::bitset<NUM_INDUSTRYTYPES> types{}; ///< The types of industries that are switched on.
	uint64_t zoom = 0;                      ///< A number that is another one for every zoom of the map.
	float square = 0.0f;                    ///< Half the width of a square, in pixels.
	Rect part{};                            ///< The part of the map that can be seen, in pixels, counted from where the map begins.
	bool town_names = false;                ///< Whether the map shows the names of the towns.
	bool industry_names = false;            ///< Whether it shows those of the industries.
	std::function<Point(int, int)> place{}; ///< Where a point of the world is, counted in the same way.
};

void PrepareIndustryChain(const IndustryChainView &view);
void ClearIndustryChain();
void DrawIndustryChainArcs(const DrawPixelInfo &dpi);
void DrawIndustryChainPlates(const DrawPixelInfo &dpi);
bool SetIndustryChainFocus(IndustryID industry);
bool ShowIndustryChainTooltip(Window *w, Point pt, TooltipCloseCondition close_cond);

void DrawIndustryChainButtons(const Rect &map);
bool IsOnIndustryChainButtons(const Rect &map, Point pt);
void ClickIndustryChainButton(const Rect &map, Point pt);
void ShowIndustryChainButtonTooltip(Window *w, const Rect &map, Point pt, TooltipCloseCondition close_cond);

#endif /* INDUSTRY_CHAIN_H */

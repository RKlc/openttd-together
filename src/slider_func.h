/*
 * This file is part of OpenTTD.
 * OpenTTD is free software; you can redistribute it and/or modify it under the terms of the GNU General Public License as published by the Free Software Foundation, version 2.
 * OpenTTD is distributed in the hope that it will be useful, but WITHOUT ANY WARRANTY; without even the implied warranty of MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.
 * See the GNU General Public License for more details. You should have received a copy of the GNU General Public License along with OpenTTD. If not, see <https://www.gnu.org/licenses/old-licenses/gpl-2.0>.
 */

/** @file slider_func.h Functions related to the horizontal slider widget. */

#ifndef SLIDER_TYPE_H
#define SLIDER_TYPE_H

#include "core/geometry_type.hpp"
#include "gfx_type.h"

using SliderMarkFunc = std::optional<std::string>(int nmarks, int mark, int value);
void DrawSliderWidget(Rect r, Colours wedge_colour, Colours handle_colour, TextColour text_colour, int min_value, int max_value, int nmarks, int value, SliderMarkFunc *mark_func);
bool ClickSliderWidget(Rect r, Point pt, int min_value, int max_value, int nmarks, int &value);

/** A slider with two handles, for everything between them. Each of them stands between 0, the lower end, and 1, the upper end. */
struct RangeSlider {
	double from = 0; ///< Where the handle for the least value stands.
	double to = 1;   ///< Where the handle for the greatest value stands.
};

/** The two handles of a slider for a range. */
enum class RangeSliderHandle : uint8_t {
	From, ///< The least value.
	To,   ///< The greatest value.
};

void DrawRangeSlider(const Rect &r, Colours colour, const RangeSlider &slider, bool chosen);
RangeSliderHandle GetRangeSliderHandle(const Rect &r, int x, const RangeSlider &slider);
double GetRangeSliderPosition(const Rect &r, int x);

inline bool ClickSliderWidget(Rect r, Point pt, int min_value, int max_value, int nmarks, uint8_t &value)
{
	int tmp_value = value;
	if (!ClickSliderWidget(r, pt, min_value, max_value, nmarks, tmp_value)) return false;
	value = tmp_value;
	return true;
}

#endif /* SLIDER_TYPE_H */

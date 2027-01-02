/*
 * This file is part of OpenTTD.
 * OpenTTD is free software; you can redistribute it and/or modify it under the terms of the GNU General Public License as published by the Free Software Foundation, version 2.
 * OpenTTD is distributed in the hope that it will be useful, but WITHOUT ANY WARRANTY; without even the implied warranty of MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.
 * See the GNU General Public License for more details. You should have received a copy of the GNU General Public License along with OpenTTD. If not, see <https://www.gnu.org/licenses/old-licenses/gpl-2.0>.
 */

/** @file ground_grid.h The grid: thin lines on the land along the edges of its squares, to build by. */

#ifndef GROUND_GRID_H
#define GROUND_GRID_H

#include <algorithm>

#include "gfx_type.h"
#include "tilehighlight_type.h"
#include "window_type.h"

bool IsToolForLand(HighLightStyle mode, WindowClass owner);
void UpdateGrid();
void FlipGrid();
bool IsGridShown();
bool IsGridKey(uint16_t keycode);

/** How bright a colour looks, from 0 to 255. */
inline float GetBrightness(Colour c)
{
	return c.r * .30f + c.g * .59f + c.b * .11f;
}

/** The lines on a square. They are as wide from near as from farther away, and fade away when the squares become small. */
class GridLines {
public:
	explicit GridLines(uint zoom);

	/** Is there something to draw? */
	bool AreSeen() const { return this->strength > 0; }

	/**
	 * How much of a pixel does a line cover, from 0 to 1?
	 * @param u How far along x it lies on its square, from 0 to 1. What lies a little beyond an edge belongs to the line.
	 * @param v The same along y.
	 */
	float GetCover(float u, float v) const
	{
		const float away = std::min({u, 1 - u, v, 1 - v});
		if (away < -.02f) return 0;
		return std::clamp(WIDE / 2 + .5f - std::max(0.f, away) * this->across, 0.f, 1.f);
	}

	Colour Draw(Colour c, float cover, float around) const;

private:
	static constexpr float WIDE = 1.2f; ///< How wide a line is, in pixels.

	float strength; ///< How much of the ground it hides.
	float across; ///< How many pixels lie between two edges of a square.
};

#endif /* GROUND_GRID_H */

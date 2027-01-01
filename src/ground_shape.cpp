/*
 * This file is part of OpenTTD.
 * OpenTTD is free software; you can redistribute it and/or modify it under the terms of the GNU General Public License as published by the Free Software Foundation, version 2.
 * OpenTTD is distributed in the hope that it will be useful, but WITHOUT ANY WARRANTY; without even the implied warranty of MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.
 * See the GNU General Public License for more details. You should have received a copy of the GNU General Public License along with OpenTTD. If not, see <https://www.gnu.org/licenses/old-licenses/gpl-2.0>.
 */

/** @file ground_shape.cpp The 19 shapes of a square of land. */

#include "stdafx.h"

#include "ground_shape.h"

#include "safeguards.h"

static constexpr size_t NUM_SHAPES = 19; ///< In how many shapes the base graphics have each kind of ground.

/** Which slope has this place in the order of the base graphics? */
static Slope GetSlopeOfOffset(size_t offset)
{
	for (uint i = 0; i < 32; i++) {
		const Slope slope = static_cast<Slope>(i);
		if (IsSteepSlope(slope) && slope != SLOPE_STEEP_W && slope != SLOPE_STEEP_S && slope != SLOPE_STEEP_E && slope != SLOPE_STEEP_N) continue;
		if (slope != SLOPE_ELEVATED && SlopeToSpriteOffset(slope) == offset) return slope;
	}
	return SLOPE_FLAT;
}

const GroundShape &GroundShape::Get(uint offset)
{
	static const std::array<GroundShape, NUM_SHAPES> shapes = []<size_t... I>(std::index_sequence<I...>) {
		return std::array<GroundShape, NUM_SHAPES>{GroundShape(GetSlopeOfOffset(I))...};
	}(std::make_index_sequence<NUM_SHAPES>{});
	return shapes[offset % NUM_SHAPES];
}

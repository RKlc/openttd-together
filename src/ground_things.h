/*
 * This file is part of OpenTTD.
 * OpenTTD is free software; you can redistribute it and/or modify it under the terms of the GNU General Public License as published by the Free Software Foundation, version 2.
 * OpenTTD is distributed in the hope that it will be useful, but WITHOUT ANY WARRANTY; without even the implied warranty of MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.
 * See the GNU General Public License for more details. You should have received a copy of the GNU General Public License along with OpenTTD. If not, see <https://www.gnu.org/licenses/old-licenses/gpl-2.0>.
 */

/** @file ground_things.h Small things that stand on the painted land: hay on the meadows, and bales of straw on the fields. */

#ifndef GROUND_THINGS_H
#define GROUND_THINGS_H

#include "gfx_type.h"

/** One of them, in the order of the file. */
enum class GroundThing : uint8_t {
	Haycock = 0, ///< The first of four haycocks.
	Bale = 4, ///< The first of four bales.
	Haystack = 8, ///< A large stack around a pole.
	End = 9,
};

static constexpr uint KINDS_OF_HAYCOCKS = 4; ///< As many pictures there are of a haycock, and of a bale.

/** A thing, and where it stands on its square. */
struct PlacedThing {
	GroundThing thing;
	float u; ///< How far along x, from 0 to 1.
	float v; ///< The same along y.
};

/** The things on a square. */
struct ThingsOnSquare {
	std::array<PlacedThing, 2> things;
	uint count = 0;

	void Add(GroundThing thing, float u, float v) { this->things[this->count++] = {thing, u, v}; }
	auto begin() const { return this->things.begin(); }
	auto end() const { return this->things.begin() + this->count; }
};

ThingsOnSquare GetHayOnSquare(uint x, uint y);
ThingsOnSquare GetBalesOnSquare(uint x, uint y);
void PaintGroundThing(GroundThing thing, int x, int y, const DrawPixelInfo &dpi, float light);

#endif /* GROUND_THINGS_H */

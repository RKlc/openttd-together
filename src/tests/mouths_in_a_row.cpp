/*
 * This file is part of OpenTTD.
 * OpenTTD is free software; you can redistribute it and/or modify it under the terms of the GNU General Public License as published by the Free Software Foundation, version 2.
 * OpenTTD is distributed in the hope that it will be useful, but WITHOUT ANY WARRANTY; without even the implied warranty of MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.
 * See the GNU General Public License for more details. You should have received a copy of the GNU General Public License along with OpenTTD. If not, see <https://www.gnu.org/licenses/old-licenses/gpl-2.0>.
 */

/** @file mouths_in_a_row.cpp Tests for mouths of tunnels that stand side by side. */

#include "../stdafx.h"

#include "../3rdparty/catch2/catch.hpp"

#include "../map_func.h"
#include "../own_mouth.h"
#include "../tunnel_map.h"

#include "../safeguards.h"

/** Empty land, on which mouths can be put. */
class RowFixture {
protected:
	RowFixture() { AllocateMap(64, 64); }
	~RowFixture() { DeallocateMap(); }

	void Mouth(int x, int y, DiagDirection dir) { MakeRailTunnel(TileXY(x, y), OWNER_NONE, TunnelID{1}, dir, RAILTYPE_RAIL); }
};

TEST_CASE_METHOD(RowFixture, "Mouths in a row - One sees the mouth that stands farther away, also over a gap of one square")
{
	for (DiagDirection dir : {DiagDirection::NE, DiagDirection::SW}) {
		Mouth(20, 20, dir);
		CHECK(IsMouthBehind(TileXY(20, 21), dir));
		CHECK(IsMouthBehind(TileXY(20, 22), dir));
		CHECK_FALSE(IsMouthBehind(TileXY(20, 23), dir));
		CHECK_FALSE(IsMouthBehind(TileXY(20, 19), dir)); // That one is nearer to the eye.
	}
	for (DiagDirection dir : {DiagDirection::SE, DiagDirection::NW}) {
		Mouth(40, 40, dir);
		CHECK(IsMouthBehind(TileXY(41, 40), dir));
		CHECK(IsMouthBehind(TileXY(42, 40), dir));
		CHECK_FALSE(IsMouthBehind(TileXY(43, 40), dir));
		CHECK_FALSE(IsMouthBehind(TileXY(39, 40), dir));
	}
}

TEST_CASE_METHOD(RowFixture, "Mouths in a row - One that stands alone, or at the edge of the map, has none behind it")
{
	Mouth(20, 20, DiagDirection::NE);
	CHECK_FALSE(IsMouthBehind(TileXY(20, 20), DiagDirection::NE)); // Itself does not count.
	CHECK_FALSE(IsMouthBehind(TileXY(21, 20), DiagDirection::NE)); // One in front of the other is no row.
	CHECK_FALSE(IsMouthBehind(TileXY(20, 0), DiagDirection::NE));
	CHECK_FALSE(IsMouthBehind(TileXY(1, 20), DiagDirection::SE));
}

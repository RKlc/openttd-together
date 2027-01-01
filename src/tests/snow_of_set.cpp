/*
 * This file is part of OpenTTD.
 * OpenTTD is free software; you can redistribute it and/or modify it under the terms of the GNU General Public License as published by the Free Software Foundation, version 2.
 * OpenTTD is distributed in the hope that it will be useful, but WITHOUT ANY WARRANTY; without even the implied warranty of MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.
 * See the GNU General Public License for more details. You should have received a copy of the GNU General Public License along with OpenTTD. If not, see <https://www.gnu.org/licenses/old-licenses/gpl-2.0>.
 */

/** @file snow_of_set.cpp Tests for graphics sets that draw nothing where snow lies. */

#include "../stdafx.h"

#include "../3rdparty/catch2/catch.hpp"

#include "../newgrf_config.h"
#include "../snow_of_set.h"

#include "../safeguards.h"

static constexpr GrfID REAL_INDUSTRIES{"TEM9"};

/** Ask with one set in the world, as that set would. */
static uint32_t Ask(GrfID grfid, uint32_t version, uint32_t terrain)
{
	_grfconfig.clear();
	_grfconfig.push_back(std::make_unique<GRFConfig>("some.grf"));
	_grfconfig.back()->ident.grfid = grfid;
	_grfconfig.back()->version = version;
	const uint32_t told = GetTerrainForIndustryTile(grfid, terrain);
	_grfconfig.clear();
	return told;
}

TEST_CASE("Industries in the snow - The set without pictures for it is not told of the snow")
{
	CHECK(Ask(REAL_INDUSTRIES, 2, 4) == 0);
}

TEST_CASE("Industries in the snow - Every other set, every later release and every other land is told the truth")
{
	CHECK(Ask(REAL_INDUSTRIES, 3, 4) == 4);
	CHECK(Ask(GrfID{"TEM8"}, 2, 4) == 4);
	CHECK(GetTerrainForIndustryTile(REAL_INDUSTRIES, 4) == 4); // It is not in this world.
	for (uint32_t terrain : {0, 1, 2}) CHECK(Ask(REAL_INDUSTRIES, 2, terrain) == terrain);
}

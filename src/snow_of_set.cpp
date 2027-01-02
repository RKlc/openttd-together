/*
 * This file is part of OpenTTD.
 * OpenTTD is free software; you can redistribute it and/or modify it under the terms of the GNU General Public License as published by the Free Software Foundation, version 2.
 * OpenTTD is distributed in the hope that it will be useful, but WITHOUT ANY WARRANTY; without even the implied warranty of MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.
 * See the GNU General Public License for more details. You should have received a copy of the GNU General Public License along with OpenTTD. If not, see <https://www.gnu.org/licenses/old-licenses/gpl-2.0>.
 */

/** @file snow_of_set.cpp Graphics sets that draw nothing where snow lies. */

#include "stdafx.h"

#include "snow_of_set.h"
#include "newgrf_config.h"

#include "safeguards.h"

static constexpr uint32_t TERRAIN_SNOW = 4; ///< What GetTerrainType() says about a square with snow on it.

/**
 * Real Industries 4.0.4, which calls itself version 2, shows a finished building only "if there is no snow", and for two thirds of its industries, the oil wells among them, it has no second picture for the snow.
 * Only the paving is left of them there. The others have the same picture twice. A later release of the set is believed.
 */
bool ForgetsIndustriesInSnow(GrfID grfid, uint32_t version)
{
	return grfid == GrfID{"TEM9"} && version <= 2;
}

/** What is a set told about the ground below its industry? It asks for that only to choose the picture. */
uint32_t GetTerrainForIndustryTile(GrfID grfid, uint32_t terrain)
{
	if (terrain != TERRAIN_SNOW) return terrain;
	const GRFConfig *config = GetGRFConfig(grfid);
	return config != nullptr && ForgetsIndustriesInSnow(grfid, config->version) ? 0 : terrain;
}

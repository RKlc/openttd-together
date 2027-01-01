/*
 * This file is part of OpenTTD.
 * OpenTTD is free software; you can redistribute it and/or modify it under the terms of the GNU General Public License as published by the Free Software Foundation, version 2.
 * OpenTTD is distributed in the hope that it will be useful, but WITHOUT ANY WARRANTY; without even the implied warranty of MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.
 * See the GNU General Public License for more details. You should have received a copy of the GNU General Public License along with OpenTTD. If not, see <https://www.gnu.org/licenses/old-licenses/gpl-2.0>.
 */

/** @file snow_of_set.h Graphics sets that draw nothing where snow lies. */

#ifndef SNOW_OF_SET_H
#define SNOW_OF_SET_H

#include "newgrf_type.h"

bool ForgetsIndustriesInSnow(GrfID grfid, uint32_t version);
uint32_t GetTerrainForIndustryTile(GrfID grfid, uint32_t terrain);

#endif /* SNOW_OF_SET_H */

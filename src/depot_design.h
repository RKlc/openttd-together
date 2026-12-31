/*
 * This file is part of OpenTTD.
 * OpenTTD is free software; you can redistribute it and/or modify it under the terms of the GNU General Public License as published by the Free Software Foundation, version 2.
 * OpenTTD is distributed in the hope that it will be useful, but WITHOUT ANY WARRANTY; without even the implied warranty of MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.
 * See the GNU General Public License for more details. You should have received a copy of the GNU General Public License along with OpenTTD. If not, see <https://www.gnu.org/licenses/old-licenses/gpl-2.0>.
 */

/** @file depot_design.h The buildings of train depots. */

#ifndef DEPOT_DESIGN_H
#define DEPOT_DESIGN_H

#include "depot_type.h"
#include "direction_type.h"
#include "extraplanar_rail_type.h"
#include "gfx_type.h"
#include "rail_type.h"
#include "tile_type.h"

struct ObjectSpec;

extern DepotDesign _last_depot_design;

bool IsDepotDesignAvailable(DepotDesign design);
DepotDesign GetDepotDesignOfTrack(RailType railtype, TileIndex tile = INVALID_TILE);
TileIndex GetTileBehindDepot(TileIndex tile, DiagDirection dir);

int GetRailDepotPictures(TileIndex tile);
int GetBuriedRailDepotPictures(const BuriedTrack &track, RailType railtype);
int GetPlannedRailDepotPictures(RailType railtype, DepotDesign design, TileIndex tile = INVALID_TILE, DiagDirection dir = DiagDirection::Invalid, bool through = false);

bool IsSecondDepotHalf(const ObjectSpec *spec);
SpriteID GetClosedDepotHalf(TileIndex tile, const ObjectSpec *spec, uint8_t view);

void MarkDepotsBehindDirty(TileIndex tile);
void SetDepotDesignsOfOldGame();

#endif /* DEPOT_DESIGN_H */

/*
 * This file is part of OpenTTD.
 * OpenTTD is free software; you can redistribute it and/or modify it under the terms of the GNU General Public License as published by the Free Software Foundation, version 2.
 * OpenTTD is distributed in the hope that it will be useful, but WITHOUT ANY WARRANTY; without even the implied warranty of MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.
 * See the GNU General Public License for more details. You should have received a copy of the GNU General Public License along with OpenTTD. If not, see <https://www.gnu.org/licenses/old-licenses/gpl-2.0>.
 */

/** @file whole_depot.h Train depots whose building goes on over the tile behind them. */

#ifndef WHOLE_DEPOT_H
#define WHOLE_DEPOT_H

#include "direction_type.h"
#include "gfx_type.h"
#include "rail_type.h"
#include "tile_type.h"

struct ObjectSpec;

/** The object that goes on with the building of a train depot, on the tile behind it. */
struct SecondDepotHalf {
	const ObjectSpec *spec; ///< The object.
	uint8_t view;           ///< Its view that fits.
};

extern bool _whole_rail_depots;

bool IsSecondDepotHalf(const ObjectSpec *spec);
std::optional<SecondDepotHalf> GetSecondDepotHalf(RailType railtype, DiagDirection dir);
TileIndex GetTileBehindDepot(TileIndex tile, DiagDirection dir);
bool IsSecondDepotHalfTile(TileIndex tile, const SecondDepotHalf &half);
void DrawSecondDepotHalfInGUI(int x, int y, const SecondDepotHalf &half, DiagDirection dir, bool draw_ground);

SpriteID GetClosedDepotHalf(TileIndex tile, const ObjectSpec *spec, uint8_t view);
void MarkDepotHalvesBehindDirty(TileIndex tile);

#endif /* WHOLE_DEPOT_H */

/*
 * This file is part of OpenTTD.
 * OpenTTD is free software; you can redistribute it and/or modify it under the terms of the GNU General Public License as published by the Free Software Foundation, version 2.
 * OpenTTD is distributed in the hope that it will be useful, but WITHOUT ANY WARRANTY; without even the implied warranty of MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.
 * See the GNU General Public License for more details. You should have received a copy of the GNU General Public License along with OpenTTD. If not, see <https://www.gnu.org/licenses/old-licenses/gpl-2.0>.
 */

/** @file own_mouth.h The mouths of tunnels with our own masonry: in an excavation it stands alone, on the painted land the hill around it has the ground of its neighbours. */

#ifndef OWN_MOUTH_H
#define OWN_MOUTH_H

#include "direction_type.h"
#include "sprite.h"
#include "tile_type.h"
#include "viewport_type.h"

struct RailTypeInfo;
struct TileInfo;

/** The masonry begins at the top corner of the square, and covers as much of it as the roofs of the graphics sets. */
static constexpr DiagDirectionIndexArray<SpriteBounds> _own_mouth_bounds{{{
	{{0, 1, BB_Z_SEPARATOR}, {TILE_SIZE, TILE_SIZE - 1, 1}, {0, -1, -BB_Z_SEPARATOR}},
	{{1, 0, BB_Z_SEPARATOR}, {TILE_SIZE - 1, TILE_SIZE, 1}, {-1, 0, -BB_Z_SEPARATOR}},
	{{0, 1, BB_Z_SEPARATOR}, {TILE_SIZE, TILE_SIZE - 1, 1}, {0, -1, -BB_Z_SEPARATOR}},
	{{1, 0, BB_Z_SEPARATOR}, {TILE_SIZE - 1, TILE_SIZE, 1}, {-1, 0, -BB_Z_SEPARATOR}},
}}};

bool HasOwnMouth(const TileInfo *ti);
void DrawGroundOfOwnMouth(const TileInfo *ti);
bool IsMouthBehind(TileIndex tile, DiagDirection dir);
void DrawMasonryBelowVehicles(const TileInfo *ti, SpriteID image, DiagDirection dir);
SpriteID GetOwnMouth(const TileInfo *ti, DiagDirection dir, bool road);
DiagDirection GetMouthOnLand(TileIndex tile);
SpriteID GetMouthImage(TileIndex tile, DiagDirection dir, bool road);
SpriteID GetMouthImage(TileIndex tile);
bool IsMasonryBelowVehicles(SpriteID image);
void MarkMouthsBesideDirty(TileIndex tile, ViewportMarkDirtyFlags flags);

void DrawTrackOfMouth(const TileInfo *ti, const RailTypeInfo *rti, DiagDirection dir);
void DrawRoadOfMouth(const TileInfo *ti, DiagDirection dir, uint8_t roadtype);

#endif /* OWN_MOUTH_H */

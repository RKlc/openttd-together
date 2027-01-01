/*
 * This file is part of OpenTTD.
 * OpenTTD is free software; you can redistribute it and/or modify it under the terms of the GNU General Public License as published by the Free Software Foundation, version 2.
 * OpenTTD is distributed in the hope that it will be useful, but WITHOUT ANY WARRANTY; without even the implied warranty of MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.
 * See the GNU General Public License for more details. You should have received a copy of the GNU General Public License along with OpenTTD. If not, see <https://www.gnu.org/licenses/old-licenses/gpl-2.0>.
 */

/** @file new_ground.h The land as one surface: large pictures that lie over it in place of one picture for each square. */

#ifndef NEW_GROUND_H
#define NEW_GROUND_H

#include "direction_type.h"
#include "gfx_type.h"
#include "slope_type.h"
#include "tile_type.h"

/** How far the ground of a square reaches over its edges. */
enum class GroundEdges : uint8_t {
	Level,  ///< A little beyond the lower ones, or there would be a gap to the next square.
	Raised, ///< It lies on a foundation, whose walls end a point too early: also a little over what is behind it.
	Exact,  ///< On a foundation beside a marked square: not at all.
};

void PrepareNewGround();
bool HasNewGround();
void DrawVerges(Slope slope, const SubSprite *sub = nullptr);
DiagDirection GetMouthOnLand(TileIndex tile);
SpriteID GetMouthImage(TileIndex tile);
bool PaintHillOfMouth(SpriteID image, TileIndex tile, int x, int y, const DrawPixelInfo &dpi, bool whole = false);
void PaintEdgeOfNewGround(SpriteID image, PaletteID pal, TileIndex tile, int x, int y, const DrawPixelInfo &dpi);
bool PaintNewGround(SpriteID image, PaletteID pal, const SubSprite *sub, TileIndex tile, int x, int y, const DrawPixelInfo &dpi, GroundEdges edges = GroundEdges::Level);

#endif /* NEW_GROUND_H */

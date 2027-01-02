/*
 * This file is part of OpenTTD.
 * OpenTTD is free software; you can redistribute it and/or modify it under the terms of the GNU General Public License as published by the Free Software Foundation, version 2.
 * OpenTTD is distributed in the hope that it will be useful, but WITHOUT ANY WARRANTY; without even the implied warranty of MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.
 * See the GNU General Public License for more details. You should have received a copy of the GNU General Public License along with OpenTTD. If not, see <https://www.gnu.org/licenses/old-licenses/gpl-2.0>.
 */

/** @file new_ground.h The land as one surface: large pictures that lie over it in place of one picture for each square. */

#ifndef NEW_GROUND_H
#define NEW_GROUND_H

#include "gfx_type.h"
#include "slope_type.h"
#include "tile_type.h"
#include "zoom_type.h"

#include <optional>

/** How far the ground of a square reaches over its edges. */
enum class GroundEdges : uint8_t {
	Level,  ///< A little beyond the lower ones, or there would be a gap to the next square.
	Raised, ///< It lies on a foundation, whose walls end a point too early: also a little over what is behind it.
	Exact,  ///< On a foundation beside a marked square: not at all.
};

void PrepareNewGround();
bool HasNewGround();
void DrawVerges(Slope slope, const SubSprite *sub = nullptr);
bool PaintHillOfMouth(SpriteID image, TileIndex tile, int x, int y, const DrawPixelInfo &dpi, bool whole = false);
void PaintEdgeOfNewGround(SpriteID image, PaletteID pal, TileIndex tile, int x, int y, const DrawPixelInfo &dpi);
bool PaintNewGround(SpriteID image, PaletteID pal, const SubSprite *sub, TileIndex tile, int x, int y, const DrawPixelInfo &dpi, GroundEdges edges = GroundEdges::Level);
void PaintGridOnOldGround(SpriteID image, int x, int y, const DrawPixelInfo &dpi);

/** The ground of a square as one sees it from so far away that a square is only a few pixels. */
struct GroundFromAfar {
	Colour colour; ///< Its colour in the light of the place.
	uint8_t picture = UINT8_MAX; ///< Whose picture lies there for the most part, for GetPatternFromAfar().
	uint8_t much = 0; ///< How much of it there is, in parts of 255.
};

/** How much brighter or darker a place is than the picture as a whole. */
struct PatternFromAfar {
	int8_t r = 0, g = 0, b = 0;
};

std::optional<GroundFromAfar> GetGroundFromAfar(TileIndex tile, bool lit, bool *unknown = nullptr);
int GetLightFromAfar(TileIndex tile, bool white = false);
PatternFromAfar GetPatternFromAfar(uint8_t picture, int x, int y, ZoomLevel zoom);
bool ShowSquareAlone(bool alone);
bool IsSquareShownAlone();

#endif /* NEW_GROUND_H */

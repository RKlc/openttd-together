/*
 * This file is part of OpenTTD.
 * OpenTTD is free software; you can redistribute it and/or modify it under the terms of the GNU General Public License as published by the Free Software Foundation, version 2.
 * OpenTTD is distributed in the hope that it will be useful, but WITHOUT ANY WARRANTY; without even the implied warranty of MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.
 * See the GNU General Public License for more details. You should have received a copy of the GNU General Public License along with OpenTTD. If not, see <https://www.gnu.org/licenses/old-licenses/gpl-2.0>.
 */

/** @file own_mouth.cpp Which mouths of tunnels have our own masonry. */

#include "stdafx.h"

#include "own_mouth.h"
#include "excavation.h"
#include "new_ground.h"
#include "slope_func.h"
#include "tile_cmd.h"
#include "viewport_func.h"

#include "table/sprites.h"

#include "safeguards.h"

/** Is the mouth of the tunnel on this square drawn with our own masonry? Otherwise it looks as the graphics sets have it. */
bool HasOwnMouth(const TileInfo *ti)
{
	return IsMouthDugOut(ti) || HasNewGround();
}

/** Draw what lies below the track or the road in the mouth, and around it. In an excavation the floor is there already. */
void DrawGroundOfOwnMouth(const TileInfo *ti)
{
	if (!IsMouthDugOut(ti)) DrawGroundSprite(SPR_FLAT_GRASS_TILE + SlopeToSpriteOffset(ti->tileh), PAL_NONE); // PaintNewGround() sees that it is the hill of a mouth.
}

/** Does another mouth stand beside this one, on the side that is farther from the eye? The next square but one counts as well, because the hills are higher than a square is wide on the screen. */
bool IsMouthBehind(TileIndex tile, DiagDirection dir)
{
	const TileIndexDiffC step = DiagDirToAxis(dir) == Axis::X ? TileIndexDiffC{0, -1} : TileIndexDiffC{-1, 0};
	for (int n = 1; n <= 2; n++) {
		const TileIndex beside = AddTileIndexDiffCWrap(tile, {static_cast<int16_t>(step.x * n), static_cast<int16_t>(step.y * n)});
		if (beside == INVALID_TILE) return false;
		if (GetMouthOnLand(beside) != DiagDirection::Invalid) return true;
	}
	return false;
}

/**
 * Draw the masonry that lies below a vehicle. In a row of mouths it is drawn after everything of the mouth behind it: what that one has above its vehicles would cover it otherwise.
 * @param ti The square.
 * @param image The picture, from GetOwnMouth().
 * @param dir Where the mouth leads to.
 */
void DrawMasonryBelowVehicles(const TileInfo *ti, SpriteID image, DiagDirection dir)
{
	static constexpr SpriteBounds ALONG_X{{}, {TILE_SIZE, 1, TILE_HEIGHT}, {}}, ALONG_Y{{}, {1, TILE_SIZE, TILE_HEIGHT}, {}}; // Only the far edge of the square, so that the vehicles in the mouth come later.
	if (IsMouthBehind(ti->tile, dir)) {
		AddSortableSpriteToDraw(image, PAL_NONE, *ti, DiagDirToAxis(dir) == Axis::X ? ALONG_X : ALONG_Y);
	} else {
		DrawGroundSprite(image, PAL_NONE);
	}
}

/** Get the picture of the masonry that lies below a vehicle. The next one covers it. */
SpriteID GetOwnMouth(const TileInfo *ti, DiagDirection dir, bool road)
{
	return SPR_TUNNEL_MOUTHS_BASE + (IsMouthDugOut(ti) ? 0 : 16) + (road ? 8 : 0) + to_underlying(dir) * 2;
}

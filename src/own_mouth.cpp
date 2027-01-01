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

/** Get the picture of the masonry that lies below a vehicle. The next one covers it. */
SpriteID GetOwnMouth(const TileInfo *ti, DiagDirection dir, bool road)
{
	return SPR_TUNNEL_MOUTHS_BASE + (IsMouthDugOut(ti) ? 0 : 16) + (road ? 8 : 0) + to_underlying(dir) * 2;
}

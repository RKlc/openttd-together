/*
 * This file is part of OpenTTD.
 * OpenTTD is free software; you can redistribute it and/or modify it under the terms of the GNU General Public License as published by the Free Software Foundation, version 2.
 * OpenTTD is distributed in the hope that it will be useful, but WITHOUT ANY WARRANTY; without even the implied warranty of MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.
 * See the GNU General Public License for more details. You should have received a copy of the GNU General Public License along with OpenTTD. If not, see <https://www.gnu.org/licenses/old-licenses/gpl-2.0>.
 */

/** @file far_view.h The main view from so far away that a square is only a few pixels: the same world from higher up. */

#ifndef FAR_VIEW_H
#define FAR_VIEW_H

#include "gfx_type.h"
#include "tile_type.h"
#include "viewport_type.h"

#include <span>
#include <vector>

/** What of a square is drawn. */
enum class SquareParts : uint8_t {
	All,    ///< Everything.
	Ground, ///< Only what lies flat on the ground.
	Above,  ///< Only what stands on it.
	Bridge, ///< Only the bridge over it.
};

/** What a thing looks like as a whole, seen from afar. */
struct LookFromAfar {
	Colour colour;        ///< Its mean colour.
	uint8_t cover = 0;    ///< How much of a square it hides, in parts of 255.
};

LookFromAfar GetMeanLook(std::span<const Colour> on_black, std::span<const Colour> on_white, int square);
LookFromAfar GetLookOfWay(std::span<const Colour> on_black, LookFromAfar whole, std::span<const size_t> corners);
void ForgetFarView();
bool DrawFarView(uint32_t *to, int pitch, int width, int height, Point at, ZoomLevel zoom, ViewportMapType type);

/* In viewport.cpp, where everything is drawn. */
void DrawSquaresAlone(std::span<const TileIndex> squares, SquareParts parts, bool flat, Point foot, std::span<std::vector<Colour>> pictures, int width);

#endif /* FAR_VIEW_H */

/*
 * This file is part of OpenTTD.
 * OpenTTD is free software; you can redistribute it and/or modify it under the terms of the GNU General Public License as published by the Free Software Foundation, version 2.
 * OpenTTD is distributed in the hope that it will be useful, but WITHOUT ANY WARRANTY; without even the implied warranty of MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.
 * See the GNU General Public License for more details. You should have received a copy of the GNU General Public License along with OpenTTD. If not, see <https://www.gnu.org/licenses/old-licenses/gpl-2.0>.
 */

/** @file redrawn_pictures.h Pictures of the original game that are drawn anew in high resolution. */

#ifndef REDRAWN_PICTURES_H
#define REDRAWN_PICTURES_H

#include "gfx_type.h"

#include <optional>

/** What is drawn anew. */
enum class RedrawnPicture : uint8_t {
	Headquarters, ///< The headquarters of the companies.
	Ships,        ///< The ships of the original game.
	Trees,        ///< The trees of the sub-arctic and the sub-tropical land.
	End,          ///< Number of them.
};

void RememberOriginalPictures();
bool IsRedrawn(RedrawnPicture what, SpriteID original);
std::optional<uint> GetTreePictureNumber(SpriteID original, uint place);
SpriteID GetTreePicture(SpriteID original, uint place = 0);

#endif /* REDRAWN_PICTURES_H */

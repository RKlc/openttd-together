/*
 * This file is part of OpenTTD.
 * OpenTTD is free software; you can redistribute it and/or modify it under the terms of the GNU General Public License as published by the Free Software Foundation, version 2.
 * OpenTTD is distributed in the hope that it will be useful, but WITHOUT ANY WARRANTY; without even the implied warranty of MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.
 * See the GNU General Public License for more details. You should have received a copy of the GNU General Public License along with OpenTTD. If not, see <https://www.gnu.org/licenses/old-licenses/gpl-2.0>.
 */

/** @file picture_places.h Where the pictures lie in each graphics set, so that no set has to be walked through again when the game starts. */

#ifndef PICTURE_PLACES_H
#define PICTURE_PLACES_H

#include "3rdparty/robin_hood/robin_hood.h"

class SpriteFile;

/** Where a picture lies in the sprite section of a graphics set. */
struct GrfSpriteOffset {
	size_t file_pos;
	uint count;
	uint16_t control_flags;
};

/** Map from sprite numbers to position in the GRF file. */
using GrfSpriteOffsets = robin_hood::unordered_flat_map<uint32_t, GrfSpriteOffset>;

bool RecallPicturePlaces(SpriteFile &file, GrfSpriteOffsets &places);
void ReadPicturePlaces(SpriteFile &file, GrfSpriteOffsets &places);
void StorePicturePlaces();
void ForgetPicturePlaces();

#endif /* PICTURE_PLACES_H */

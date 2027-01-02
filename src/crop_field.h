/*
 * This file is part of OpenTTD.
 * OpenTTD is free software; you can redistribute it and/or modify it under the terms of the GNU General Public License as published by the Free Software Foundation, version 2.
 * OpenTTD is distributed in the hope that it will be useful, but WITHOUT ANY WARRANTY; without even the implied warranty of MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.
 * See the GNU General Public License for more details. You should have received a copy of the GNU General Public License along with OpenTTD. If not, see <https://www.gnu.org/licenses/old-licenses/gpl-2.0>.
 */

/** @file crop_field.h What grows on the fields of a farm, for the painted land. */

#ifndef CROP_FIELD_H
#define CROP_FIELD_H

#include <optional>

#include "large_picture.h"
#include "tile_type.h"

/** How far the crops of a field are. */
enum class CropPhase : uint8_t {
	Ploughed,
	Young,
	Green,
	Ripe,
	Harvested,
	End,
};

/** What grows on a square of a field, and how. */
struct Crop {
	CropPhase phase; ///< How far it is.
	bool wide;       ///< Whether it stands in wide rows, as maize and potatoes do. Otherwise it is grain.
	bool turned;     ///< Whether the rows run along y of the map, and not along x.

	bool operator==(const Crop &) const = default;
};

Crop GetCropOfTile(TileIndex tile);

/** Mix what lies above with what lies below it. @param much How much of the upper one is seen, from 0 to 1. */
inline Colour Mix(Colour below, Colour above, float much)
{
	auto of = [much](uint8_t below, uint8_t above) { return static_cast<uint8_t>(below + (above - below) * much); };
	return Colour(of(below.r, above.r), of(below.g, above.g), of(below.b, above.b));
}

/** The crops on a square of a field. A strip of grass runs around the whole field, and where a crop is farther than the next one, the border between them is ragged. */
class CropsOnSquare {
public:
	CropsOnSquare(TileIndex tile, uint zoom, bool alone);

	/** Are the pictures there? */
	bool IsValid() const { return this->own.has_value(); }

	/** Does straw lie in bales here? */
	bool HasBales() const { return this->crop.phase == CropPhase::Harvested && !this->crop.wide; }

	float GetCover(float u, float v, uint8_t luck) const;
	Colour Get(int x, float y, float u, float v, uint8_t luck, bool level, bool blurred) const;

	static void Forget();

private:
	/** A picture of a crop, as it lies here. */
	struct Look {
		LargePicture::Size picture; ///< As large as one sees it.
		LargePicture::Size blurred; ///< The smallest one.
		bool turned; ///< Whether it is mirrored.

		Look(LargePicture &from, uint zoom, bool turned) : picture(from.GetSize(zoom)), blurred(from.GetSize(LargePicture::SIZES - 1)), turned(turned) {}
	};

	Crop crop; ///< What grows here.
	std::optional<Look> own; ///< How it looks.
	std::array<bool, 4> ends{}; ///< At which sides the field ends: towards less x, more x, less y and more y.
	std::array<std::optional<Look>, 4> others{}; ///< What grows at each side in the same field, if it looks different.
};

#endif /* CROP_FIELD_H */

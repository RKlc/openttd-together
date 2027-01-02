/*
 * This file is part of OpenTTD.
 * OpenTTD is free software; you can redistribute it and/or modify it under the terms of the GNU General Public License as published by the Free Software Foundation, version 2.
 * OpenTTD is distributed in the hope that it will be useful, but WITHOUT ANY WARRANTY; without even the implied warranty of MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.
 * See the GNU General Public License for more details. You should have received a copy of the GNU General Public License along with OpenTTD. If not, see <https://www.gnu.org/licenses/old-licenses/gpl-2.0>.
 */

/** @file mouth_bank.h The mouths of tunnels on the painted land: their masonry, and the bank of earth around it. Mouths side by side share one wall. */

#ifndef MOUTH_BANK_H
#define MOUTH_BANK_H

#include <optional>

#include "direction_type.h"
#include "gfx_type.h"
#include "tile_type.h"

/** A picture of the masonry of a mouth on the land. */
struct MouthPicture {
	static constexpr uint8_t BEFORE = 1; ///< A mouth of the same kind stands beside it at the side of less x or less y of the map.
	static constexpr uint8_t BEHIND = 2; ///< One stands at the other side.

	bool road;         ///< Whether it is that of a road.
	DiagDirection dir; ///< Where the tunnel leads to.
	uint8_t row;       ///< What stands beside it: BEFORE and BEHIND. Wall and bank go on to them.
	bool over;         ///< Whether it is what covers a vehicle, and not what lies below it.

	/** The number of its bank in the file. */
	uint GetBank() const { return (this->road ? 16 : 0) + to_underlying(this->dir) * 4 + this->row; }

	SpriteID GetSprite() const;
	static std::optional<MouthPicture> Of(SpriteID image);
};

/** A point of a bank: which place of the square one sees there, and how. */
struct BankPoint {
	static constexpr uint8_t FLOOR = 75; ///< Less than this: the floor in front of the mouth and in it, below the track.
	static constexpr uint8_t OVER = 150; ///< At least this: what covers a vehicle.

	uint8_t u;     ///< How far along x of the map it lies, from 0 to 255.
	uint8_t v;     ///< The same along y.
	uint8_t light; ///< 128 is the light of flat land.
	uint8_t part;  ///< 0 if nothing is seen there, otherwise to which part of the bank it belongs.
};

/** The bank around a mouth, as a picture of such points. */
class MouthBank {
public:
	static constexpr int WIDTH = 384, HEIGHT = 224; ///< How large it is.
	static constexpr int LEFT = 224, TOP = 88; ///< Where the top corner of the square lies in it, on the level of the track.

	/** The points of a row that are not empty. */
	struct Row {
		int first = 0;
		int end = 0;
		const BankPoint *points = nullptr;

		BankPoint Get(int column) const { return column < this->first || column >= this->end ? BankPoint{} : this->points[column - this->first]; }
	};

	const Row &GetRow(int row) const { return this->rows[row]; }

	static const MouthBank *Get(const MouthPicture &mouth);

private:
	std::array<Row, HEIGHT> rows;

	friend struct AllMouthBanks;
};

#endif /* MOUTH_BANK_H */

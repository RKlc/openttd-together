/*
 * This file is part of OpenTTD.
 * OpenTTD is free software; you can redistribute it and/or modify it under the terms of the GNU General Public License as published by the Free Software Foundation, version 2.
 * OpenTTD is distributed in the hope that it will be useful, but WITHOUT ANY WARRANTY; without even the implied warranty of MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.
 * See the GNU General Public License for more details. You should have received a copy of the GNU General Public License along with OpenTTD. If not, see <https://www.gnu.org/licenses/old-licenses/gpl-2.0>.
 */

/** @file mouth_bank.cpp Which pictures belong to the mouth of a tunnel, and the shape of the bank around it. */

#include "stdafx.h"

#include "mouth_bank.h"
#include "fileio_func.h"

#include "table/sprites.h"

#include "safeguards.h"

static constexpr uint BANKS = 32; ///< Of rails and of roads, for each direction and everything that may stand beside them.

/** Get the number of the picture. */
SpriteID MouthPicture::GetSprite() const
{
	if (this->row == 0) return SPR_MOUTHS_ON_LAND + (this->road ? 8 : 0) + to_underlying(this->dir) * 2 + (this->over ? 1 : 0);
	return SPR_MOUTHS_IN_ROW + (this->road ? 24 : 0) + to_underlying(this->dir) * 6 + (this->row - 1) * 2 + (this->over ? 1 : 0);
}

/** See whether a picture is that of a mouth on the land. */
std::optional<MouthPicture> MouthPicture::Of(SpriteID image)
{
	if (image >= SPR_MOUTHS_ON_LAND && image < SPR_MOUTHS_ON_LAND + 16) {
		const uint number = image - SPR_MOUTHS_ON_LAND;
		return MouthPicture{number >= 8, static_cast<DiagDirection>(number / 2 % 4), 0, number % 2 != 0};
	}
	if (image >= SPR_MOUTHS_IN_ROW && image < SPR_MOUTHS_IN_ROW + 48) {
		const uint number = image - SPR_MOUTHS_IN_ROW;
		return MouthPicture{number >= 24, static_cast<DiagDirection>(number / 6 % 4), static_cast<uint8_t>(number / 2 % 3 + 1), number % 2 != 0};
	}
	return std::nullopt;
}

/** All of them, from the file that together/ground/pictures.py has made. */
struct AllMouthBanks {
	std::vector<MouthBank> banks; ///< Empty if the file is not there or is damaged.
	std::vector<BankPoint> points;

	AllMouthBanks()
	{
		static constexpr std::string_view SIGN = "BANKS1";
		static constexpr size_t ROWS = size_t(BANKS) * MouthBank::HEIGHT, HEAD = SIGN.size() + ROWS * 4; // Of each row its first column and the number of its points, two bytes each.
		size_t length = 0;
		auto f = FioFOpenFile("tunnel_mouths.dat", "rb", Subdirectory::Baseset, &length);
		if (!f.has_value() || length < HEAD) return;
		std::vector<uint8_t> all(length);
		if (fread(all.data(), 1, length, *f) != length || !std::equal(SIGN.begin(), SIGN.end(), all.begin())) return;
		this->points.reserve((length - HEAD) / 4);
		for (size_t i = HEAD; i + 4 <= length; i += 4) this->points.push_back({all[i], all[i + 1], all[i + 2], all[i + 3]});
		std::vector<MouthBank> read(BANKS);
		size_t at = 0;
		for (size_t i = 0; i < ROWS; i++) {
			const uint8_t *row = all.data() + SIGN.size() + i * 4;
			const int first = row[0] | row[1] << 8, count = row[2] | row[3] << 8;
			if (first + count > MouthBank::WIDTH || at + count > this->points.size()) return;
			read[i / MouthBank::HEIGHT].rows[i % MouthBank::HEIGHT] = {first, first + count, this->points.data() + at};
			at += count;
		}
		if (at == this->points.size()) this->banks = std::move(read);
	}
};

/** Get the bank around a mouth, or nothing if there is no file with it. */
const MouthBank *MouthBank::Get(const MouthPicture &mouth)
{
	static const AllMouthBanks all;
	return all.banks.empty() ? nullptr : &all.banks[mouth.GetBank()];
}

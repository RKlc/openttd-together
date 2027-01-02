/*
 * This file is part of OpenTTD.
 * OpenTTD is free software; you can redistribute it and/or modify it under the terms of the GNU General Public License as published by the Free Software Foundation, version 2.
 * OpenTTD is distributed in the hope that it will be useful, but WITHOUT ANY WARRANTY; without even the implied warranty of MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.
 * See the GNU General Public License for more details. You should have received a copy of the GNU General Public License along with OpenTTD. If not, see <https://www.gnu.org/licenses/old-licenses/gpl-2.0>.
 */

/** @file crop_field.cpp Which crops grow on the fields of a farm, and how they lie on the painted land. */

#include "stdafx.h"

#include "crop_field.h"
#include "clear_map.h"
#include "map_func.h"

#include "safeguards.h"

/** The pictures: grain, and crops in wide rows. */
static std::array<std::array<LargePicture, to_underlying(CropPhase::End)>, 2> _crops{{
	{LargePicture{"field_grain_ploughed.dat"}, LargePicture{"field_grain_young.dat"}, LargePicture{"field_grain_green.dat"}, LargePicture{"field_grain_ripe.dat"}, LargePicture{"field_grain_harvested.dat"}},
	{LargePicture{"field_rows_ploughed.dat"}, LargePicture{"field_rows_young.dat"}, LargePicture{"field_rows_green.dat"}, LargePicture{"field_rows_ripe.dat"}, LargePicture{"field_rows_harvested.dat"}},
}};

/** The sides of a square, in the order of CropsOnSquare::ends. */
static constexpr std::array<DiagDirection, 4> SIDES{DiagDirection::NE, DiagDirection::SW, DiagDirection::NW, DiagDirection::SE};

/** Give the memory of the pictures back. They are read again when a field is seen. Nobody may be drawing. */
void CropsOnSquare::Forget()
{
	for (auto &pictures : _crops) for (LargePicture &picture : pictures) picture.Forget();
}

/** Does the field to which this square belongs end at this side? A farm has many, which may lie side by side. */
static bool DoesFieldEnd(TileIndex tile, DiagDirection side)
{
	const TileIndex other = AddTileIndexDiffCWrap(tile, TileIndexDiffCByDiagDir(side));
	if (other == INVALID_TILE || !IsTileType(other, TileType::Clear) || !IsClearGround(other, ClearGround::Fields)) return true;
	return GetIndustryIndexOfField(other) != GetIndustryIndexOfField(tile) || GetFence(tile, side) != 0 || GetFence(other, ReverseDiagDir(side)) != 0;
}

/** See what grows on a square of a field. Its first corner decides about the whole field: what it is, and where the rows run to. */
Crop GetCropOfTile(TileIndex tile)
{
	static constexpr int LARGEST = 24; // No field is longer.
	static constexpr std::array<CropPhase, 9> PHASES{CropPhase::Ploughed, CropPhase::Ploughed, CropPhase::Young, CropPhase::Young, CropPhase::Green, CropPhase::Green, CropPhase::Ripe, CropPhase::Ripe, CropPhase::Harvested};
	TileIndex first = tile;
	for (DiagDirection side : {DiagDirection::NE, DiagDirection::NW}) {
		for (int i = 0; i < LARGEST && !DoesFieldEnd(first, side); i++) first += TileOffsByDiagDir(side);
	}
	const uint x = TileX(first), y = TileY(first);
	return {PHASES[std::min<size_t>(GetFieldType(tile), PHASES.size() - 1)], ((x * 3 + y * 11) / 5 & 1) != 0, ((x * 7 + y * 5) / 3 & 1) != 0};
}

/**
 * Look at a square of a field.
 * @param tile The square.
 * @param zoom How far away one is.
 * @param alone Whether it is drawn as if the field had no end.
 */
CropsOnSquare::CropsOnSquare(TileIndex tile, uint zoom, bool alone) : crop(GetCropOfTile(tile))
{
	auto get = [](const Crop &crop) -> LargePicture & { return _crops[crop.wide ? 1 : 0][to_underlying(crop.phase)]; };
	LargePicture &picture = get(this->crop);
	for (auto &pictures : _crops) for (LargePicture &other : pictures) other.Prepare(); // Sooner or later all of them are seen. They are read at the same time.
	if (!picture.IsThere()) return;
	this->own.emplace(picture, zoom, this->crop.turned);
	if (alone) return;
	for (size_t i = 0; i < SIDES.size(); i++) {
		this->ends[i] = DoesFieldEnd(tile, SIDES[i]);
		if (this->ends[i] || zoom > 3) continue;
		const Crop other = GetCropOfTile(tile + TileOffsByDiagDir(SIDES[i]));
		if (other != this->crop && get(other).IsThere()) this->others[i].emplace(get(other), zoom, other.turned);
	}
}

/**
 * Get how much of the ground the crops cover at a place. A strip of grass runs around the field.
 * @param u How far along x of the map it lies on the square, from 0 to 1.
 * @param v The same along y.
 * @param luck A number from 0 to 255, each equally often, by which borders are ragged.
 * @return 0 where only grass is seen, 1 where nothing of it is.
 */
float CropsOnSquare::GetCover(float u, float v, uint8_t luck) const
{
	static constexpr float STRIP = .042f, RAGGED = .055f, SOFT = .012f; // How wide the strip is, how much wider or narrower it may be, and how softly it ends, in parts of a square.
	const std::array<float, 4> away{u, 1 - u, v, 1 - v};
	float nearest = 1;
	for (size_t i = 0; i < away.size(); i++) if (this->ends[i]) nearest = std::min(nearest, away[i]);
	return Clamp((nearest - STRIP - RAGGED * (luck / 255.f - .5f)) / SOFT, 0.f, 1.f);
}

/**
 * Get the crops at a place.
 * @param x The place, as if all land were flat.
 * @param y The same.
 * @param u How far along x of the map it lies on the square, from 0 to 1.
 * @param v The same along y.
 * @param luck A number from 0 to 255, each equally often, by which borders are ragged.
 * @param level Whether the land is flat, and the rows of the picture are those of the screen.
 * @param blurred Whether one wants to know only how it looks by and large.
 */
Colour CropsOnSquare::Get(int x, float y, float u, float v, uint8_t luck, bool level, bool blurred) const
{
	static constexpr float REACH = .22f; // How far one crop reaches into the next one at most.
	const std::array<float, 4> away{u, 1 - u, v, 1 - v};
	const float part = luck / 255.f;
	const Look *look = &*this->own;
	for (size_t i = 0; i < away.size(); i++) {
		if (!this->others[i].has_value() || away[i] > REACH) continue;
		/* On both sides of the edge the same luck lets one see the same crop. */
		if (i % 2 == 0 ? part < .5f - away[i] / (2 * REACH) : part > .5f + away[i] / (2 * REACH)) look = &*this->others[i];
	}
	const LargePicture::Size &picture = blurred ? look->blurred : look->picture;
	const int column = look->turned ? -x - 1 : x;
	return level || blurred ? picture.Get(column, static_cast<int>(std::floor(y))) : picture.GetBetween(column, y);
}

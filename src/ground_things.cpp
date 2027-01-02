/*
 * This file is part of OpenTTD.
 * OpenTTD is free software; you can redistribute it and/or modify it under the terms of the GNU General Public License as published by the Free Software Foundation, version 2.
 * OpenTTD is distributed in the hope that it will be useful, but WITHOUT ANY WARRANTY; without even the implied warranty of MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.
 * See the GNU General Public License for more details. You should have received a copy of the GNU General Public License along with OpenTTD. If not, see <https://www.gnu.org/licenses/old-licenses/gpl-2.0>.
 */

/** @file ground_things.cpp Where hay and straw stand on the painted land, and how they are drawn. */

#include "stdafx.h"

#include "ground_things.h"
#include "blitter/factory.hpp"
#include "core/bitmath_func.hpp"
#include "core/math_func.hpp"
#include "fileio_func.h"
#include "zoom_type.h"

#include "safeguards.h"

static constexpr uint SIZES = 6; ///< In how many sizes each picture is there, each half as large as the one before.

/** The pictures of all things. together/ground/things.py has made the file. */
class ThingPictures {
public:
	/** One of them, with its shadow. */
	struct Picture {
		int width; ///< Number of columns in the largest size, a multiple of 32.
		int height; ///< Number of rows.
		int foot_x; ///< Where it stands.
		int foot_y;
		std::array<size_t, SIZES> start; ///< Where its pixels begin, for each size.
	};

	std::array<Picture, to_underlying(GroundThing::End)> pictures{};
	std::vector<uint8_t> data; ///< Red, green and blue, multiplied with alpha already, and alpha. Empty if the file is not there or is damaged.

	static const ThingPictures &Get()
	{
		static const ThingPictures all;
		return all;
	}

private:
	ThingPictures()
	{
		static constexpr std::string_view SIGN = "THING1";
		static constexpr size_t HEAD = 8; // As many bytes say how large a picture is.
		size_t length = 0;
		auto f = FioFOpenFile("ground_things.dat", "rb", Subdirectory::Baseset, &length);
		if (!f.has_value() || length < SIGN.size() + this->pictures.size() * HEAD) return;
		std::vector<uint8_t> all(length);
		if (fread(all.data(), 1, length, *f) != length || !std::equal(SIGN.begin(), SIGN.end(), all.begin())) return;
		size_t at = SIGN.size() + this->pictures.size() * HEAD;
		for (size_t i = 0; i < this->pictures.size(); i++) {
			const uint8_t *head = all.data() + SIGN.size() + i * HEAD;
			auto number = [head](uint n) { return head[2 * n] | head[2 * n + 1] << 8; };
			Picture &picture = this->pictures[i];
			picture = {number(0), number(1), number(2), number(3), {}};
			if (picture.width == 0 || picture.height == 0 || picture.width % 32 != 0 || picture.height % 32 != 0) return;
			for (uint size = 0; size < SIZES; size++) {
				picture.start[size] = at;
				at += size_t(picture.width >> size) * (picture.height >> size) * 4;
			}
		}
		if (at == length) this->data = std::move(all);
	}
};

/** A number that is another one for each square, and shows no pattern on the map. */
static uint32_t GetLuckOfSquare(uint x, uint y)
{
	uint32_t luck = (x * 73856093u) ^ (y * 19349663u);
	luck = (luck ^ (luck >> 15)) * 0x85EBCA6Bu;
	luck = (luck ^ (luck >> 13)) * 0xC2B2AE35u;
	return luck ^ (luck >> 16);
}

/** One of the pictures of a thing. */
static GroundThing GetOneOf(GroundThing first, uint32_t luck)
{
	return static_cast<GroundThing>(to_underlying(first) + luck % KINDS_OF_HAYCOCKS);
}

/** How far a thing stands away from where it would stand if people were as exact as machines. */
static float GetOff(uint32_t luck, uint number)
{
	return (GB(luck, number * 4, 4) / 15.f - .5f) * .20f;
}

/** The hay on a meadow: two haycocks on nearly every square, and here and there a large stack. */
ThingsOnSquare GetHayOnSquare(uint x, uint y)
{
	ThingsOnSquare hay;
	if ((x * 5 + y * 3) % 7 == 0) {
		hay.Add(GroundThing::Haystack, .5f, .5f);
		return hay;
	}
	const uint32_t luck = GetLuckOfSquare(x, y);
	if (GB(luck, 16, 4) != 0) hay.Add(GetOneOf(GroundThing::Haycock, luck >> 29), .28f + GetOff(luck, 0), .30f + GetOff(luck, 1));
	if (GB(luck, 20, 4) != 0) hay.Add(GetOneOf(GroundThing::Haycock, luck >> 27), .72f + GetOff(luck, 2), .70f + GetOff(luck, 3));
	return hay;
}

/** The bales of straw on a field of grain after the harvest: one on three of four squares. */
ThingsOnSquare GetBalesOnSquare(uint x, uint y)
{
	ThingsOnSquare bales;
	const uint32_t luck = GetLuckOfSquare(x, y);
	if (GB(luck, 8, 2) != 0) bales.Add(GetOneOf(GroundThing::Bale, luck >> 29), .5f + GetOff(luck, 0) * 1.5f, .5f + GetOff(luck, 1) * 1.5f);
	return bales;
}

/**
 * Draw a thing onto the ground.
 * @param thing Which one.
 * @param x Where it stands in the viewport.
 * @param y The same.
 * @param dpi The part of the screen that is painted.
 * @param light How bright the ground is there, where 1 is flat land.
 */
void PaintGroundThing(GroundThing thing, int x, int y, const DrawPixelInfo &dpi, float light)
{
	const ThingPictures &all = ThingPictures::Get();
	const uint zoom = to_underlying(dpi.zoom);
	if (all.data.empty() || zoom >= SIZES) return;
	const ThingPictures::Picture &picture = all.pictures[to_underlying(thing)];
	const int width = picture.width >> zoom, height = picture.height >> zoom;
	const int left = (x - picture.foot_x - dpi.left) >> zoom, top = (y - picture.foot_y - dpi.top) >> zoom;
	const int columns = std::min(width, (dpi.width >> zoom) - left), rows = std::min(height, (dpi.height >> zoom) - top);
	const int bright = static_cast<int>(256 * light);
	Blitter *blitter = BlitterFactory::GetCurrentBlitter();
	for (int j = std::max(0, -top); j < rows; j++) {
		const uint8_t *row = all.data.data() + picture.start[zoom] + size_t(j) * width * 4;
		for (int i = std::max(0, -left); i < columns; i++) {
			const uint8_t *pixel = row + i * 4;
			const int hidden = pixel[3];
			if (hidden == 0) continue;
			const Colour below = blitter->GetPixel32(dpi.dst_ptr, left + i, top + j);
			auto of = [&](uint8_t own, uint8_t ground) { return static_cast<uint8_t>(std::min(255, (own * bright >> 8) + ground * (255 - hidden) / 255)); };
			blitter->SetPixel32(dpi.dst_ptr, left + i, top + j, PixelColour{0}, Colour(of(pixel[0], below.r), of(pixel[1], below.g), of(pixel[2], below.b)).data);
		}
	}
}

/*
 * This file is part of OpenTTD.
 * OpenTTD is free software; you can redistribute it and/or modify it under the terms of the GNU General Public License as published by the Free Software Foundation, version 2.
 * OpenTTD is distributed in the hope that it will be useful, but WITHOUT ANY WARRANTY; without even the implied warranty of MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.
 * See the GNU General Public License for more details. You should have received a copy of the GNU General Public License along with OpenTTD. If not, see <https://www.gnu.org/licenses/gpl-2.0>.
 */

/** @file light_look.cpp Tests for the light look of the windows. */

#include "../stdafx.h"

#include "../3rdparty/catch2/catch.hpp"

#include "../core/backup_type.hpp"
#include "../core/enum_type.hpp"
#include "../light_look.h"
#include "../palette_func.h"
#include "../zoom_func.h"
#include "../table/letter_colours.h"

#include <cmath>
#include <set>

#include "../safeguards.h"

/**
 * How well one colour can be told from another one, after the rules for web pages (WCAG 2).
 * @param a One colour.
 * @param b The other one.
 * @return The contrast, from 1 for the same colour to 21 for black on white.
 */
static double GetContrast(const Colour &a, const Colour &b)
{
	auto brightness = [](const Colour &c) {
		auto linear = [](uint8_t v) {
			const double x = v / 255.0;
			return x <= 0.04045 ? x / 12.92 : std::pow((x + 0.055) / 1.055, 2.4);
		};
		return 0.2126 * linear(c.r) + 0.7152 * linear(c.g) + 0.0722 * linear(c.b);
	};
	const double x = brightness(a);
	const double y = brightness(b);
	return (std::max(x, y) + 0.05) / (std::min(x, y) + 0.05);
}

TEST_CASE("Light look - dark letters can be read on every ground")
{
	for (Colours colour : EnumRange(Colours::End)) {
		INFO(to_underlying(colour));
		const LightShades &shades = GetLightShades(colour);
		for (const Colour &ground : {shades.ground, shades.list, shades.button, shades.pressed}) CHECK(GetContrast(LIGHT_INK, ground) > 7.0);
		CHECK(GetContrast(LIGHT_INK, LIGHT_GOLD) > 7.0);
	}
}

TEST_CASE("Light look - letters can be read on every title bar")
{
	for (Colours colour : EnumRange(Colours::End)) {
		INFO(to_underlying(colour));
		const LightShades &shades = GetLightShades(colour);
		REQUIRE((shades.title_text == TextColour::White || shades.title_text == TextColour::Black));
		CHECK(GetContrast(shades.title_text == TextColour::White ? Colour{255, 255, 255} : LIGHT_INK, shades.title) > 2.5);
	}
}

TEST_CASE("Light look - a button can be told from its ground, and a pressed one from the others")
{
	for (Colours colour : EnumRange(Colours::End)) {
		INFO(to_underlying(colour));
		const LightShades &shades = GetLightShades(colour);
		CHECK(GetContrast(shades.button_line, shades.button) > 1.2);
		CHECK(GetContrast(shades.pressed, shades.button) > 1.2);
		CHECK(GetContrast(shades.handle, shades.track) > 1.2);
	}
}

TEST_CASE("Light look - there is always a line, and it grows with the interface")
{
	int last_line = 0;
	int last_radius = 0;
	for (int scale = 75; scale <= 500; scale += 25) {
		INFO(scale);
		CHECK(GetLightLineWidth(scale) >= std::max(1, last_line));
		CHECK(GetLightRadius(scale) >= last_radius);
		CHECK(GetLightRadius(scale) >= GetLightLineWidth(scale));
		last_line = GetLightLineWidth(scale);
		last_radius = GetLightRadius(scale);
	}
	CHECK(GetLightLineWidth(100) == 1);
	CHECK(GetLightLineWidth(200) == 2);
	CHECK(GetLightRadius(200) == 7);
}

TEST_CASE("Light look - the ghost looks the same from both sides and has two eyes in every size")
{
	for (int width = 9; width <= 60; width++) {
		const int height = width * 10 / 9;
		INFO(width);
		const std::vector<uint8_t> coverage = GetGhostCoverage(width, height);
		REQUIRE(coverage.size() == static_cast<size_t>(width) * height);
		auto at = [&](int x, int y) { return coverage[static_cast<size_t>(y) * width + x]; };
		for (int y = 0; y < height; y++) {
			for (int x = 0; x < width / 2; x++) CHECK(std::abs(at(x, y) - at(width - 1 - x, y)) <= 8);
		}
		CHECK(at(0, 0) < 64);

		/* On its way through the eyes a line meets the ghost, a hole, the ghost, a hole, and the ghost. */
		int holes = 0;
		const int y = height * 43 / 100;
		for (int x = 1; x < width; x++) holes += at(x - 1, y) >= 128 && at(x, y) < 128;
		CHECK(holes == 2);
	}
}

TEST_CASE("Light look - mixing colours")
{
	const Colour a{0, 100, 255};
	const Colour b{255, 200, 5};
	for (uint8_t percent : {0, 100}) {
		const Colour mixed = MixColours(a, b, percent);
		const Colour &same = percent == 0 ? a : b;
		CHECK(mixed.r == same.r);
		CHECK(mixed.g == same.g);
		CHECK(mixed.b == same.b);
	}
	CHECK(MixColours(a, b, 50).g == 150);
}

TEST_CASE("Light look - the shadow of a marker on the map ends within the area that is drawn anew")
{
	AutoRestoreBackup scale_backup(_gui_scale, _gui_scale);
	for (int scale : {75, 100, 125, 150, 175, 200, 250, 300, 500}) {
		_gui_scale = scale;
		const int pointer = ScaleGUITrad(6);
		for (int width : {ScaleGUITrad(22), ScaleGUITrad(22) + 1, ScaleGUITrad(120)}) {
			for (int height : {ScaleGUITrad(12), ScaleGUITrad(130)}) {
				INFO(scale << " " << width << " " << height);
				const MarkerShape shape = MakeMarkerShape(width, height, pointer, std::max(1.0f, scale * 0.009f));
				REQUIRE(shape.margin == GetMarkerMargin());
				REQUIRE(shape.width == width + 2 * shape.margin);
				REQUIRE(shape.height == height + pointer + 2 * shape.margin);
				const size_t size = static_cast<size_t>(shape.width) * shape.height;
				REQUIRE(shape.glass.size() == size);
				REQUIRE(shape.line.size() == size);
				REQUIRE(shape.shadow.size() == size);

				bool cut_off = false;
				bool too_much = false;
				for (size_t i = 0; i < size; i++) {
					const int x = static_cast<int>(i % shape.width);
					const int y = static_cast<int>(i / shape.width);
					const bool outermost = x == 0 || y == 0 || x == shape.width - 1 || y == shape.height - 1;
					cut_off |= outermost && (shape.glass[i] != 0 || shape.line[i] != 0 || shape.shadow[i] != 0);
					too_much |= shape.glass[i] + shape.line[i] + shape.shadow[i] > 0xFF;
				}
				CHECK(!cut_off);
				CHECK(!too_much);

				/* Glass in the middle, a line at the edge, and the pointer reaches its place. */
				auto at = [&shape](const std::vector<uint8_t> &layer, int x, int y) { return layer[static_cast<size_t>(y + shape.margin) * shape.width + x + shape.margin]; };
				CHECK(at(shape.glass, width / 2, height / 2) == 0xFF);
				CHECK(at(shape.glass, width / 2, height) == 0xFF); // No line between the box and its pointer.
				CHECK(at(shape.line, 0, height / 2) == 0xFF);
				CHECK(at(shape.line, width / 2, height + pointer - 1) > 0);
				CHECK(at(shape.shadow, width / 2, height + pointer) > 0);
			}
		}
	}
}

TEST_CASE("Light look - every kind of stop has a picture of its own in every size")
{
	for (int height = 6; height <= 60; height++) {
		INFO(height);
		std::set<std::vector<uint8_t>> seen;
		for (MarkerPicture picture : {MarkerPicture::Waypoint, MarkerPicture::Depot, MarkerPicture::Passed, MarkerPicture::NotOrdered}) {
			const std::vector<uint8_t> coverage = MakeMarkerPicture(picture, height);
			REQUIRE(coverage.size() == static_cast<size_t>(GetMarkerPictureWidth(height)) * height);
			CHECK(*std::ranges::max_element(coverage) > 0xA0);
			CHECK(*std::ranges::min_element(coverage) == 0);
			seen.insert(coverage);
		}
		CHECK(seen.size() == 4);
	}
}

/**
 * How different two colours look, the hue as well as the brightness.
 * @param a One colour.
 * @param b The other one.
 * @return The distance in sRGB, weighted as the eye does: 0 for the same colour, about 765 for black and white.
 */
static double GetDistance(const Colour &a, const Colour &b)
{
	const double mean = (a.r + b.r) / 2.0;
	const double r = a.r - b.r;
	const double g = a.g - b.g;
	const double b_ = a.b - b.b;
	return std::sqrt((2 + mean / 256) * r * r + 4 * g * g + (2 + (255 - mean) / 256) * b_ * b_);
}

TEST_CASE("Letters that say something - their colours stand in the palette")
{
	GfxInitPalettes();
	const std::pair<PixelColour, Colour> entries[] = {
		{PC_LETTER_ORANGE, LETTER_ORANGE},
		{PC_LETTER_TOWN_RED, LETTER_TOWN_RED},
		{PC_LETTER_TOWN_ORANGE, LETTER_TOWN_ORANGE},
		{PC_LETTER_TOWN_GREEN, LETTER_TOWN_GREEN},
	};
	for (const auto &[entry, colour] : entries) {
		INFO(static_cast<int>(entry.p));
		CHECK(_cur_palette.palette[entry.p].data == colour.data);
		CHECK(entry.p < PALETTE_ANIM_START);
		CHECK(GetNearestColourIndex(colour) < PC_LETTER_ORANGE.p); // No picture gets one of them.
	}
}

TEST_CASE("Letters that say something - one orange in the windows")
{
	GfxInitPalettes();
	auto letters = [](TextColour colour) { return _cur_palette.palette[to_underlying(GetColourOnLightGround(colour).colour)]; };

	const Colour usual = letters(TextColour::Orange);
	CHECK(GetContrast(usual, LIGHT_INK) < 1.1); // Most names in orange say nothing by it.
	{
		AutoRestoreBackup telling_colours(_telling_colours, true);
		for (TextColour colour : {TextColour::Orange, TextColour::Gold, TextColour::Yellow}) {
			CHECK(letters(colour).data == LETTER_ORANGE.data);
			CHECK(GetColourOnLightGround(colour).flags.Test(ExtendedTextColourFlag::NoShade));
		}
		for (TextColour colour : {TextColour::Red, TextColour::Green, TextColour::Black, TextColour::White, TextColour::Blue}) {
			INFO(to_underlying(colour));
			CHECK(GetDistance(letters(colour), LETTER_ORANGE) > 100);
		}
	}
	CHECK(letters(TextColour::Orange).data == usual.data);

	for (Colours colour : EnumRange(Colours::End)) {
		INFO(to_underlying(colour));
		const LightShades &shades = GetLightShades(colour);
		for (const Colour &ground : {shades.ground, shades.list, shades.button}) {
			CHECK(GetContrast(LETTER_ORANGE, ground) > 2.5);
			CHECK(GetDistance(LETTER_ORANGE, ground) > 200);
		}
	}
}

TEST_CASE("Names of towns - the colours of the number on light glass")
{
	GfxInitPalettes();
	AutoRestoreBackup on_glass(_town_name_on_glass, true);
	auto letters = [](TextColour colour) { return _cur_palette.palette[to_underlying(GetColourOnLightGround(colour).colour)]; };

	const Colour ratings[] = {letters(TextColour::Red), letters(TextColour::Orange), letters(TextColour::White), letters(TextColour::Green)};
	CHECK(ratings[0].data == LETTER_TOWN_RED.data);
	CHECK(ratings[1].data == LETTER_TOWN_ORANGE.data);
	CHECK(ratings[2].data == LIGHT_INK.data);
	CHECK(ratings[3].data == LETTER_TOWN_GREEN.data);
	CHECK(letters(TextColour::Yellow).data == LETTER_TOWN_ORANGE.data); // No yellow can be read on light glass.
	for (size_t i = 0; i < std::size(ratings); i++) {
		for (size_t j = 0; j < i; j++) {
			INFO(i << " and " << j);
			CHECK(GetDistance(ratings[i], ratings[j]) > 150);
		}
	}

	/* The glass over dark and over bright land. */
	for (const Colour &glass : {Colour{193, 193, 193}, Colour{252, 252, 252}}) {
		for (const Colour &colour : {LETTER_TOWN_RED, LETTER_TOWN_ORANGE, LETTER_TOWN_GREEN, LIGHT_INK}) {
			INFO(static_cast<int>(colour.r) << ' ' << static_cast<int>(colour.g) << ' ' << static_cast<int>(colour.b));
			CHECK(GetContrast(colour, glass) > 1.6);
			CHECK(GetDistance(colour, glass) > 150);
		}
	}
}

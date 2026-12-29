/*
 * This file is part of OpenTTD.
 * OpenTTD is free software; you can redistribute it and/or modify it under the terms of the GNU General Public License as published by the Free Software Foundation, version 2.
 * OpenTTD is distributed in the hope that it will be useful, but WITHOUT ANY WARRANTY; without even the implied warranty of MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.
 * See the GNU General Public License for more details. You should have received a copy of the GNU General Public License along with OpenTTD. If not, see <https://www.gnu.org/licenses/old-licenses/gpl-2.0>.
 */

/** @file default_fonts.cpp Tests for the choice between the clear letters and the traditional ones. */

#include "../stdafx.h"

#include "../3rdparty/catch2/catch.hpp"

#include "../fontcache.h"

#include "../safeguards.h"

/** Get the font file for a text size at a size of the interface in percent. */
static std::string_view FontFileAt(FontSize fs, int interface_size, bool has_clear_letters = true)
{
	static constexpr EnumIndexArray<int, FontSize, FontSize::End> heights{10, 6, 18, 10, 12, 10, 7};
	return GetDefaultFontFile(fs, heights[fs] * interface_size / 100, has_clear_letters);
}

TEST_CASE("Default fonts - clear letters wherever they are sharp")
{
	for (int size : {100, 125, 150, 200, 300, 500}) {
		INFO(size << " %");
		CHECK(FontFileAt(FontSize::Normal, size) == "OpenTTD-Clear.ttf");
		CHECK(FontFileAt(FontSize::Large, size) == "OpenTTD-ClearLarge.ttf");
		CHECK(FontFileAt(FontSize::Monospace, size) == "OpenTTD-ClearMono.ttf");
	}
	for (int size : {150, 200, 300, 500}) CHECK(FontFileAt(FontSize::Small, size) == "OpenTTD-ClearSmall.ttf");
}

TEST_CASE("Default fonts - the traditional letters where the clear ones would be too small")
{
	for (int size : {75, 100, 125}) CHECK(FontFileAt(FontSize::Small, size) == "OpenTTD-Small.ttf");
	CHECK(FontFileAt(FontSize::Normal, 75) == "OpenTTD-Sans.ttf");
	CHECK(FontFileAt(FontSize::Monospace, 75) == "OpenTTD-Mono.ttf");
}

TEST_CASE("Default fonts - the traditional letters for languages that need them")
{
	for (int size : {100, 200, 500}) {
		CHECK(FontFileAt(FontSize::Normal, size, false) == "OpenTTD-Sans.ttf");
		CHECK(FontFileAt(FontSize::Small, size, false) == "OpenTTD-Small.ttf");
		CHECK(FontFileAt(FontSize::Large, size, false) == "OpenTTD-Serif.ttf");
		CHECK(FontFileAt(FontSize::Monospace, size, false) == "OpenTTD-Mono.ttf");
	}
}

TEST_CASE("Default fonts - the main menu keeps its own")
{
	for (int size : {75, 100, 500}) {
		for (bool has_clear_letters : {false, true}) {
			CHECK(FontFileAt(FontSize::Menu, size, has_clear_letters) == "OpenTTD-Menu.ttf");
		}
	}
}

TEST_CASE("Default fonts - the title of the main menu has the normal letters")
{
	for (bool has_clear_letters : {false, true}) {
		CHECK(FontFileAt(FontSize::MenuTitle, 200, has_clear_letters) == FontFileAt(FontSize::Normal, 200, has_clear_letters));
	}
}

TEST_CASE("Default fonts - the second line of a button in the main menu can be read at every size")
{
	for (int size : {150, 200, 300, 500}) CHECK(FontFileAt(FontSize::MenuDetail, size) == "OpenTTD-Clear.ttf");
	for (int size : {75, 100, 125}) CHECK(FontFileAt(FontSize::MenuDetail, size) == "OpenTTD-Small.ttf");
	for (int size : {100, 200}) CHECK(FontFileAt(FontSize::MenuDetail, size, false) == "OpenTTD-Small.ttf");
}

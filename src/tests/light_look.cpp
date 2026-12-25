/*
 * This file is part of OpenTTD.
 * OpenTTD is free software; you can redistribute it and/or modify it under the terms of the GNU General Public License as published by the Free Software Foundation, version 2.
 * OpenTTD is distributed in the hope that it will be useful, but WITHOUT ANY WARRANTY; without even the implied warranty of MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.
 * See the GNU General Public License for more details. You should have received a copy of the GNU General Public License along with OpenTTD. If not, see <https://www.gnu.org/licenses/gpl-2.0>.
 */

/** @file light_look.cpp Tests for the light look of the windows. */

#include "../stdafx.h"

#include "../3rdparty/catch2/catch.hpp"

#include "../core/enum_type.hpp"
#include "../light_look.h"

#include <cmath>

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

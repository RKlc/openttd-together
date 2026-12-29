/*
 * This file is part of OpenTTD.
 * OpenTTD is free software; you can redistribute it and/or modify it under the terms of the GNU General Public License as published by the Free Software Foundation, version 2.
 * OpenTTD is distributed in the hope that it will be useful, but WITHOUT ANY WARRANTY; without even the implied warranty of MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.
 * See the GNU General Public License for more details. You should have received a copy of the GNU General Public License along with OpenTTD. If not, see <https://www.gnu.org/licenses/old-licenses/gpl-2.0>.
 */

/** @file hotkeys.cpp Tests for the keys of the windows. */

#include "../stdafx.h"

#include "../3rdparty/catch2/catch.hpp"

#include "../gfx_type.h"
#include "../hotkeys.h"

#include "../safeguards.h"

TEST_CASE("Keys - several things with the same key are tried in their order")
{
	const HotkeyList list{"test", {
		Hotkey(WKC_SPACE, "news", 5),
		Hotkey('F', "search", 2),
		Hotkey({static_cast<uint16_t>('G'), static_cast<uint16_t>(WKC_SPACE)}, "error", 3),
		Hotkey(WKC_SPACE | WKC_GLOBAL_HOTKEY, "everywhere", 4),
	}};

	CHECK(list.GetMatches(WKC_SPACE) == std::vector{5, 3, 4});
	CHECK(list.GetMatches('F') == std::vector{2});
	CHECK(list.GetMatches('G') == std::vector{3});
	CHECK(list.GetMatches('X').empty());
	CHECK(list.GetMatches(WKC_SPACE | WKC_SHIFT).empty());

	/* Whoever asks for one gets the first. */
	CHECK(list.CheckMatch(WKC_SPACE) == 5);
	CHECK(list.CheckMatch('X') == -1);
}

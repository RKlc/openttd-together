/*
 * This file is part of OpenTTD.
 * OpenTTD is free software; you can redistribute it and/or modify it under the terms of the GNU General Public License as published by the Free Software Foundation, version 2.
 * OpenTTD is distributed in the hope that it will be useful, but WITHOUT ANY WARRANTY; without even the implied warranty of MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.
 * See the GNU General Public License for more details. You should have received a copy of the GNU General Public License along with OpenTTD. If not, see <https://www.gnu.org/licenses/old-licenses/gpl-2.0>.
 */

/** @file hotkeys.cpp Tests for the keys of the windows. */

#include "../stdafx.h"

#include "../3rdparty/catch2/catch.hpp"

#include "../core/backup_type.hpp"
#include "../gfx_type.h"
#include "../hotkeys.h"
#include "../menu_keys.h"
#include "../openttd.h"

#include "../table/strings.h"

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

TEST_CASE("Keys - what the tooltip of a button says")
{
	const HotkeyList list{"test_tooltip", {
		Hotkey('R', "remove", 5),
		Hotkey({static_cast<uint16_t>(WKC_F4), static_cast<uint16_t>('M')}, "map", 2),
		Hotkey(0, "nothing", 3),
		Hotkey('D' | WKC_GLOBAL_HOTKEY, "everywhere", 4),
	}};

	CHECK(list.GetKeys({5}) == std::vector<uint16_t>{'R'});
	CHECK(list.GetKeys({2}) == std::vector<uint16_t>{WKC_F4});
	CHECK(list.GetKeys({3}).empty());
	CHECK(list.GetKeys({6}).empty());
	CHECK(list.GetKeys({2, 3, 5}) == std::vector<uint16_t>{WKC_F4, 'R'});
	CHECK(list.GetKeys("remove") == std::vector<uint16_t>{'R'});
	CHECK(list.GetKeys("nothing").empty());
	CHECK(list.GetKeys("unknown").empty());

	CHECK(GetKeyLabels('R') == std::vector<std::string>{"R"});
	CHECK(GetKeyLabels('5') == std::vector<std::string>{"5"});
	CHECK(GetKeyLabels('D' | WKC_GLOBAL_HOTKEY) == std::vector<std::string>{"D"});
	CHECK(GetKeyLabels(WKC_F1) == std::vector<std::string>{"F1"});
	CHECK(GetKeyLabels(WKC_F12 | WKC_SHIFT) == std::vector<std::string>{"Shift", "F12"});
	CHECK(GetKeyLabels('C' | WKC_ALT | WKC_CTRL) == std::vector<std::string>{"Ctrl", "Alt", "C"});
	CHECK(GetKeyLabels(WKC_SLASH) == std::vector<std::string>{"/"});
	CHECK(GetKeyLabels(WKC_NUM_PLUS) == std::vector<std::string>{"Num +"});
	CHECK(GetKeyLabels(WKC_PAGEUP) == std::vector<std::string>{"Page Up"});
}

TEST_CASE("Keys - an entry of a menu names the key that does the same")
{
	auto keys = [](StringID entry) {
		std::vector<std::string> labels;
		for (uint16_t key : GetMenuKeys(entry)) for (std::string &label : GetKeyLabels(key)) labels.push_back(std::move(label));
		return labels;
	};
	using Labels = std::vector<std::string>;

	CHECK(keys(STR_SETTINGS_MENU_GAME_OPTIONS) == Labels{"F2"});
	CHECK(keys(STR_SETTINGS_MENU_ZONING) == Labels{"Ctrl", "N"});
	CHECK(keys(STR_SETTINGS_MENU_SHORT_TRANSPARENCY) == Labels{"Ctrl", "X"});
	CHECK(keys(STR_TOOLBAR_SOUND_MUSIC) == Labels{"Shift", "F12"});
	CHECK(keys(STR_MAP_MENU_MAP_OF_WORLD) == Labels{"F4"});
	CHECK(keys(STR_TOWN_MENU_TOWN_DIRECTORY) == Labels{"F5"});
	CHECK(keys(STR_FILE_MENU_QUIT_GAME) == Labels{"Ctrl", "W"});
	CHECK(keys(STR_INTRO_QUIT) == Labels{"Ctrl", "Q"});
	CHECK(keys(STR_SCREENSHOT_SCREENSHOT) == Labels{"Ctrl", "S"});
	CHECK(keys(STR_SCREENSHOT_ZOOMIN_SCREENSHOT) == Labels{"Ctrl", "P"});
	CHECK(keys(STR_SCREENSHOT_DEFAULTZOOM_SCREENSHOT) == Labels{"Ctrl", "D"});

	/* One that has none until the player sets it, and one that no hotkey stands for. */
	CHECK(keys(STR_FILE_MENU_LOAD_GAME).empty());
	CHECK(keys(STR_SETTINGS_MENU_FULL_DETAIL).empty());
	CHECK(keys(STR_SCREENSHOT_WORLD_SCREENSHOT_DEFAULT_ZOOM).empty());
	CHECK(keys(STR_TMPL_TEMPLATE_REPLACEMENT).empty());

	/* The scenario editor has keys of its own. */
	AutoRestoreBackup editor(_game_mode, GameMode::Editor);
	CHECK(keys(STR_TOOLBAR_SOUND_MUSIC) == Labels{"F11"});
	CHECK(keys(STR_SCENEDIT_TOWN_MENU_BUILD_TOWN) == Labels{"F5"});
	CHECK(keys(STR_TOWN_MENU_TOWN_DIRECTORY).empty());
}

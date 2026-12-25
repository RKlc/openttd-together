/*
 * This file is part of OpenTTD.
 * OpenTTD is free software; you can redistribute it and/or modify it under the terms of the GNU General Public License as published by the Free Software Foundation, version 2.
 * OpenTTD is distributed in the hope that it will be useful, but WITHOUT ANY WARRANTY; without even the implied warranty of MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.
 * See the GNU General Public License for more details. You should have received a copy of the GNU General Public License along with OpenTTD. If not, see <https://www.gnu.org/licenses/gpl-2.0>.
 */

/** @file toolbar_icons.cpp Tests for the size of the main toolbar and of its icons. */

#include "../stdafx.h"

#include "../3rdparty/catch2/catch.hpp"

#include "../core/backup_type.hpp"
#include "../toolbar_icons.h"
#include "../zoom_func.h"

#include "../table/sprites.h"

#include "../safeguards.h"

TEST_CASE("Main toolbar - icon size on common screens")
{
	struct Screen {
		uint width, height; ///< Size of the screen or the window.
		uint normal;        ///< Expected icons, normally.
		uint bigger;        ///< Expected icons with the option for a bigger toolbar.
	};
	static constexpr Screen screens[] = {
		{ 640,  480,  20,  20},
		{ 800,  600,  20,  20},
		{1024,  768,  20,  25},
		{1280,  720,  25,  35},
		{1366,  768,  30,  35},
		{1600,  900,  35,  40},
		{1680, 1050,  35,  46},
		{1920, 1009,  40,  53}, // A maximised window.
		{1920, 1080,  40,  53},
		{1920, 1200,  40,  53},
		{1920, 1280,  40,  53},
		{2560, 1080,  53,  70},
		{2560, 1369,  53,  70}, // A maximised window.
		{2560, 1440,  53,  70},
		{3440, 1440,  70,  80},
		{3840, 2160,  80, 100},
		{5120, 1440,  70, 100},
		{7680, 4320, 100, 100},
	};
	for (const Screen &s : screens) {
		INFO(s.width << " x " << s.height);
		CHECK(GetMainToolbarIconSize(s.width, s.height, false) == s.normal);
		CHECK(GetMainToolbarIconSize(s.width, s.height, true) == s.bigger);
	}
}

TEST_CASE("Main toolbar - fits a screen of any size")
{
	for (uint height : {0U, 480U, 720U, 1080U, 1440U, 2160U, 4320U}) {
		for (bool bigger : {false, true}) {
			uint last = 0;
			for (uint width = 0; width <= 8000; width++) {
				uint size = GetMainToolbarIconSize(width, height, bigger);
				/* No icon is smaller than the traditional one, so the toolbar is split in two on a very small screen. */
				bool fits = size == TRADITIONAL_ICON_SIZE || GetMainToolbarWidth(size) <= (bigger ? width : width * 4 / 5);
				if (!fits || size < last) {
					INFO(width << " x " << height);
					CHECK(fits);
					CHECK(size >= last);
				}
				last = size;
			}
		}
	}
}

TEST_CASE("Main toolbar, main menu and building windows - room around the icons")
{
	for (uint size : TOOLBAR_ICON_SIZES) {
		INFO(size);
		uint menu = GetMainMenuIconSize(size);
		uint tool = GetIconSizeWithMargin(size);
		CHECK((menu < size || size == TOOLBAR_ICON_SIZES[0]));
		CHECK((tool < size || size == TOOLBAR_ICON_SIZES[0]));
		CHECK(menu >= TOOLBAR_ICON_SIZES[0]);
		CHECK(tool >= TOOLBAR_ICON_SIZES[0]);
	}
	/* The common screens get a size the icons are drawn for. */
	CHECK(GetMainMenuIconSize(40) == 30);
	CHECK(GetMainMenuIconSize(53) == 40);
	CHECK(GetMainMenuIconSize(80) == 60);

	/* The smallest buttons, such as those of a vehicle, have no room to spare. */
	for (uint size = SMALL_ICON_SIZE; size <= TOOLBAR_ICON_SIZES[0]; size++) CHECK(GetIconSizeWithMargin(size) == size);

	/* In every toolbar an icon of the next smaller size fits, so that no icon touches the edge of its button. */
	for (uint i = 1; i < std::size(TOOLBAR_ICON_SIZES); i++) {
		INFO(TOOLBAR_ICON_SIZES[i]);
		CHECK(GetIconSizeWithMargin(TOOLBAR_ICON_SIZES[i]) >= TOOLBAR_ICON_SIZES[i - 1]);
		CHECK(GetIconSizeWithMargin(TOOLBAR_ICON_SIZES[i]) < TOOLBAR_ICON_SIZES[i]);
	}
}

TEST_CASE("Icons and marks - sizes")
{
	CHECK(std::ranges::is_sorted(TOOLBAR_ICON_SIZES));
	CHECK(SMALL_ICON_SIZE < TOOLBAR_ICON_SIZES[0]);

	/* The marks have to fit into the room of the traditional ones, which are 7 to 14 pixels large, at every size of the interface. */
	CHECK(std::ranges::is_sorted(SMALL_MARK_SIZES));
	for (uint traditional : {7, 8, 10}) {
		for (uint scale : {100, 125, 150, 175, 200, 250, 300, 400, 500}) {
			const uint room = traditional * scale / 100;
			INFO(traditional << " at " << scale << " %");
			auto larger = std::ranges::upper_bound(SMALL_MARK_SIZES, room);
			REQUIRE(larger != std::begin(SMALL_MARK_SIZES));
			CHECK(*std::prev(larger) * 100 >= room * 80);
		}
	}
}

TEST_CASE("Main toolbar - icons")
{
	/* Without the file with the icons the traditional pictures stay. */
	CHECK(GetSharpIcon(SPR_IMG_PAUSE, 40) == SPR_IMG_PAUSE);
	CHECK(GetSharpIcon(SPR_IMG_SAVE + 1, 40) == SPR_IMG_SAVE + 1);
	CHECK(GetButtonIcon(SPR_IMG_PAUSE, 40) == SPR_IMG_PAUSE);
	CHECK(GetButtonIcon(SPR_IMG_BUILDRAIL, 40) == SPR_IMG_BUILDRAIL);
	CHECK(GetSharpIcon(SPR_IMG_BUILD_CANAL, 40) == SPR_IMG_BUILD_CANAL);

	CHECK(GetSharpIcon(SPR_CLONE_TRAIN, 16) == SPR_CLONE_TRAIN);

	/* So do the small marks. */
	CHECK(!GetSharpMark(SPR_CLOSEBOX, PAL_NONE).has_value());
	CHECK(!GetSharpMark(SPR_FLAG_VEH_RUNNING, PAL_NONE).has_value());

	/* Only the icons that are drawn for one size ignore the zoom level of the interface. */
	AutoRestoreBackup zoom_backup(_gui_zoom, ZoomLevel::In2x);
	CHECK(GetIconZoom(SPR_TOOLBAR_ICONS_BASE - 1) == ZoomLevel::In2x);
	CHECK(GetIconZoom(SPR_TOOLBAR_ICONS_BASE) == ZoomLevel::Normal);
	CHECK(GetIconZoom(SPR_NEWGRFS_BASE - 1) == ZoomLevel::Normal);
	CHECK(GetIconZoom(SPR_NEWGRFS_BASE) == ZoomLevel::In2x);
}

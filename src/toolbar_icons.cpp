/*
 * This file is part of OpenTTD.
 * OpenTTD is free software; you can redistribute it and/or modify it under the terms of the GNU General Public License as published by the Free Software Foundation, version 2.
 * OpenTTD is distributed in the hope that it will be useful, but WITHOUT ANY WARRANTY; without even the implied warranty of MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.
 * See the GNU General Public License for more details. You should have received a copy of the GNU General Public License along with OpenTTD. If not, see <https://www.gnu.org/licenses/old-licenses/gpl-2.0>.
 */

/** @file toolbar_icons.cpp Icons of the main toolbar that are drawn separately for every size, so that none is ever stretched. */

#include "stdafx.h"
#include "toolbar_icons.h"
#include "blitter/factory.hpp"
#include "core/math_func.hpp"
#include "spritecache.h"

#include "table/sprites.h"

#include "safeguards.h"

/** Width and height in pixels for which toolbar_icons.grf has the icons, in the order of that file. */
static constexpr std::array<uint, TOOLBAR_ICON_SIZE_COUNT> _icon_sizes = {20, 25, 30, 35, 40, 46, 53, 60, 70, 80, 100};

/** The traditional pictures which toolbar_icons.grf has an icon for, in the order of that file. */
static constexpr std::array<SpriteID, TOOLBAR_ICON_COUNT> _icon_pictures = {
	SPR_IMG_PAUSE,
	SPR_IMG_FASTFORWARD,
	SPR_IMG_SETTINGS,
	SPR_IMG_SAVE,
	SPR_IMG_SMALLMAP,
	SPR_IMG_TOWN,
	SPR_IMG_SUBSIDIES,
	SPR_IMG_COMPANY_LIST,
	SPR_IMG_COMPANY_FINANCE,
	SPR_IMG_COMPANY_GENERAL,
	SPR_IMG_STORY_BOOK,
	SPR_IMG_GOAL,
	SPR_IMG_GRAPHS,
	SPR_IMG_COMPANY_LEAGUE,
	SPR_IMG_INDUSTRY,
	SPR_IMG_TRAINLIST,
	SPR_IMG_TRUCKLIST,
	SPR_IMG_SHIPLIST,
	SPR_IMG_AIRPLANESLIST,
	SPR_IMG_ZOOMIN,
	SPR_IMG_ZOOMOUT,
	SPR_IMG_BUILDRAIL,
	SPR_IMG_BUILDROAD,
	SPR_IMG_BUILDTRAMS,
	SPR_IMG_BUILDWATER,
	SPR_IMG_BUILDAIR,
	SPR_IMG_LANDSCAPING,
	SPR_BLUEPRINT_TOOLBAR,
	SPR_BLUEPRINT_UNDO,
	SPR_IMG_MUSIC,
	SPR_IMG_MESSAGES,
	SPR_IMG_QUERY,
	SPR_EMPTY, // The ticket, which has no traditional picture.
	SPR_IMG_PLANTTREES,
	SPR_IMG_SIGN,
	SPR_IMG_TRANSMITTER,
	SPR_IMG_TUNNEL_RAIL,
	SPR_IMG_SWITCH_TOOLBAR,
};
static_assert(_icon_sizes.back() != 0 && _icon_pictures.back() != 0, "The numbers of sizes and icons in table/sprites.h do not match");

/**
 * Get the width of the main toolbar.
 * @param icon_size Width and height of its icons in pixels.
 * @return Width in pixels: 32 buttons and six gaps, each a quarter of a button wide.
 * @note The ticket button, the 33rd, takes its room from the gaps.
 */
uint GetMainToolbarWidth(uint icon_size)
{
	uint button = icon_size + 2 * (icon_size / TRADITIONAL_ICON_SIZE);
	return 32 * button + 6 * button / 4;
}

/**
 * Get the size of the icons in the main toolbar, so that the toolbar fits the screen.
 * @param screen_width Width of the screen or the window of the game in pixels.
 * @param screen_height Height of the screen or the window of the game in pixels.
 * @param bigger Whether the toolbar may take the whole width, instead of about three quarters of it.
 * @return Width and height of the icons in pixels, one of the sizes which the icons are drawn for.
 */
uint GetMainToolbarIconSize(uint screen_width, uint screen_height, bool bigger)
{
	const uint max_width = bigger ? screen_width : screen_width * 4 / 5;
	/* On a wide but low screen the toolbar must not take too much of the height. */
	const uint max_size = screen_height / (bigger ? 12 : 20);

	uint result = _icon_sizes.front();
	for (uint size : _icon_sizes) {
		if (size > max_size || GetMainToolbarWidth(size) > max_width) break;
		result = size;
	}
	return result;
}

/**
 * Get the icon that is drawn for a certain size, instead of a traditional picture.
 * @param sprite The traditional picture.
 * @param size Width and height in pixels of the room for the icon.
 * @return The largest icon that fits, or \a sprite itself if there is none.
 */
SpriteID GetSharpIcon(SpriteID sprite, uint size)
{
	SpriteID picture = sprite;
	switch (sprite) {
		case SPR_IMG_SAVE + 1: picture = SPR_IMG_SAVE; break; // The pressed button.
		case SPR_IMG_BUILD_CANAL: picture = SPR_IMG_BUILDWATER; break;
		case SPR_IMG_AIRPORT: picture = SPR_IMG_BUILDAIR; break;
		default: break;
	}

	auto icon = std::ranges::find(_icon_pictures, picture);
	if (icon == std::end(_icon_pictures)) return sprite;

	auto larger = std::ranges::upper_bound(_icon_sizes, size);
	if (larger == std::begin(_icon_sizes)) return sprite;

	/* The icons are in a file of their own, which may be missing, and there they are in 32bpp only. */
	if (!SpriteExists(SPR_TOOLBAR_ICONS_BASE + TOOLBAR_ICONS_SPRITE_COUNT - 1)) return sprite;
	if (BlitterFactory::GetCurrentBlitter()->GetScreenDepth() != 32) return sprite;

	uint size_index = static_cast<uint>(std::distance(std::begin(_icon_sizes), larger)) - 1;
	return SPR_TOOLBAR_ICONS_BASE + size_index * TOOLBAR_ICON_COUNT + static_cast<uint>(std::distance(std::begin(_icon_pictures), icon));
}

/**
 * Get the zoom level to draw a picture of the interface with.
 * @param sprite The picture.
 * @return The zoom level at which an icon that is drawn for one size has exactly that size, for all other pictures the one of the interface.
 */
ZoomLevel GetIconZoom(SpriteID sprite)
{
	return IsInsideBS(sprite, SPR_TOOLBAR_ICONS_BASE, TOOLBAR_ICONS_SPRITE_COUNT) ? ZoomLevel::Normal : _gui_zoom;
}

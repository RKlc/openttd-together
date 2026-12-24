/*
 * This file is part of OpenTTD.
 * OpenTTD is free software; you can redistribute it and/or modify it under the terms of the GNU General Public License as published by the Free Software Foundation, version 2.
 * OpenTTD is distributed in the hope that it will be useful, but WITHOUT ANY WARRANTY; without even the implied warranty of MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.
 * See the GNU General Public License for more details. You should have received a copy of the GNU General Public License along with OpenTTD. If not, see <https://www.gnu.org/licenses/old-licenses/gpl-2.0>.
 */

/** @file toolbar_icons.cpp Icons of the toolbars and menus that are drawn separately for every size, so that none is ever stretched. */

#include "stdafx.h"
#include "toolbar_icons.h"
#include "blitter/factory.hpp"
#include "core/math_func.hpp"
#include "gfx_func.h"
#include "spritecache.h"

#include "table/sprites.h"

#include "safeguards.h"

static_assert(std::size(TOOLBAR_ICON_SIZES) == TOOLBAR_ICON_SIZE_COUNT && to_underlying(ToolbarIcon::End) == TOOLBAR_ICON_COUNT, "table/sprites.h does not have the right number of icons");

/** The traditional pictures that have an icon. */
static constexpr std::pair<SpriteID, ToolbarIcon> _icon_pictures[] = {
	/* The main toolbar. */
	{SPR_IMG_PAUSE,               ToolbarIcon::Pause},
	{SPR_IMG_FASTFORWARD,         ToolbarIcon::Forward},
	{SPR_IMG_SETTINGS,            ToolbarIcon::Options},
	{SPR_IMG_SAVE,                ToolbarIcon::Save},
	{SPR_IMG_SAVE + 1,            ToolbarIcon::Save}, // The pressed button.
	{SPR_IMG_SMALLMAP,            ToolbarIcon::Map},
	{SPR_IMG_TOWN,                ToolbarIcon::Towns},
	{SPR_IMG_SUBSIDIES,           ToolbarIcon::Subsidies},
	{SPR_IMG_COMPANY_LIST,        ToolbarIcon::Stations},
	{SPR_IMG_COMPANY_FINANCE,     ToolbarIcon::Finances},
	{SPR_IMG_COMPANY_GENERAL,     ToolbarIcon::Company},
	{SPR_IMG_STORY_BOOK,          ToolbarIcon::Story},
	{SPR_IMG_GOAL,                ToolbarIcon::Goal},
	{SPR_IMG_GRAPHS,              ToolbarIcon::Graphs},
	{SPR_IMG_COMPANY_LEAGUE,      ToolbarIcon::League},
	{SPR_IMG_INDUSTRY,            ToolbarIcon::Industries},
	{SPR_IMG_TRAINLIST,           ToolbarIcon::Trains},
	{SPR_IMG_TRUCKLIST,           ToolbarIcon::Vehicles},
	{SPR_IMG_SHIPLIST,            ToolbarIcon::Ship},
	{SPR_IMG_AIRPLANESLIST,       ToolbarIcon::Plane},
	{SPR_IMG_ZOOMIN,              ToolbarIcon::ZoomIn},
	{SPR_IMG_ZOOMOUT,             ToolbarIcon::ZoomOut},
	{SPR_IMG_BUILDRAIL,           ToolbarIcon::Rail},
	{SPR_IMG_BUILDROAD,           ToolbarIcon::Road},
	{SPR_IMG_BUILDTRAMS,          ToolbarIcon::Tram},
	{SPR_IMG_BUILDWATER,          ToolbarIcon::Waterways},
	{SPR_IMG_BUILDAIR,            ToolbarIcon::Airport},
	{SPR_IMG_LANDSCAPING,         ToolbarIcon::Landscape},
	{SPR_BLUEPRINT_TOOLBAR,       ToolbarIcon::Copy},
	{SPR_BLUEPRINT_UNDO,          ToolbarIcon::Undo},
	{SPR_IMG_MUSIC,               ToolbarIcon::Sound},
	{SPR_IMG_MESSAGES,            ToolbarIcon::News},
	{SPR_IMG_QUERY,               ToolbarIcon::Help},
	{SPR_IMG_SWITCH_TOOLBAR,      ToolbarIcon::Switch},
	/* Building tools. */
	{SPR_IMG_RAIL_NS,             ToolbarIcon::RailNs},
	{SPR_IMG_RAIL_NE,             ToolbarIcon::RailX},
	{SPR_IMG_RAIL_EW,             ToolbarIcon::RailEw},
	{SPR_IMG_RAIL_NW,             ToolbarIcon::RailY},
	{SPR_IMG_AUTORAIL,            ToolbarIcon::AutoRail},
	{SPR_IMG_DYNAMITE,            ToolbarIcon::Demolish},
	{SPR_IMG_DEPOT_RAIL,          ToolbarIcon::DepotRail},
	{SPR_IMG_WAYPOINT,            ToolbarIcon::Waypoint},
	{SPR_IMG_RAIL_STATION,        ToolbarIcon::RailStation},
	{SPR_IMG_RAIL_SIGNALS,        ToolbarIcon::Signals},
	{SPR_IMG_BRIDGE,              ToolbarIcon::Bridge},
	{SPR_IMG_TUNNEL_RAIL,         ToolbarIcon::Underground},
	{SPR_IMG_REMOVE,              ToolbarIcon::Remove},
	{SPR_IMG_CONVERT_RAIL,        ToolbarIcon::ConvertRail},
	{SPR_IMG_ROAD_X_DIR,          ToolbarIcon::RoadX},
	{SPR_IMG_ROAD_Y_DIR,          ToolbarIcon::RoadY},
	{SPR_IMG_AUTOROAD,            ToolbarIcon::AutoRoad},
	{SPR_IMG_ROAD_DEPOT,          ToolbarIcon::DepotRoad},
	{SPR_IMG_BUS_STATION,         ToolbarIcon::BusStop},
	{SPR_IMG_TRUCK_BAY,           ToolbarIcon::TruckStop},
	{SPR_IMG_ROAD_ONE_WAY,        ToolbarIcon::OneWay},
	{SPR_IMG_ROAD_TUNNEL,         ToolbarIcon::TunnelRoad},
	{SPR_IMG_CONVERT_ROAD,        ToolbarIcon::ConvertRoad},
	{SPR_IMG_TRAMWAY_X_DIR,       ToolbarIcon::TramX},
	{SPR_IMG_TRAMWAY_Y_DIR,       ToolbarIcon::TramY},
	{SPR_IMG_AUTOTRAM,            ToolbarIcon::AutoTram},
	{SPR_IMG_BUILD_CANAL,         ToolbarIcon::Canal},
	{SPR_IMG_BUILD_LOCK,          ToolbarIcon::Lock},
	{SPR_IMG_SHIP_DEPOT,          ToolbarIcon::DepotShip},
	{SPR_IMG_SHIP_DOCK,           ToolbarIcon::Dock},
	{SPR_IMG_BUOY,                ToolbarIcon::Buoy},
	{SPR_IMG_BUILD_RIVER,         ToolbarIcon::River},
	{SPR_IMG_AQUEDUCT,            ToolbarIcon::Aqueduct},
	{SPR_IMG_TERRAFORM_DOWN,      ToolbarIcon::Lower},
	{SPR_IMG_TERRAFORM_UP,        ToolbarIcon::Raise},
	{SPR_IMG_LEVEL_LAND,          ToolbarIcon::Level},
	{SPR_IMG_BUY_LAND,            ToolbarIcon::BuyLand},
	{SPR_IMG_PLANTTREES,          ToolbarIcon::Trees},
	{SPR_IMG_SIGN,                ToolbarIcon::Sign},
	{SPR_IMG_TRANSMITTER,         ToolbarIcon::Object},
	{SPR_IMG_AIRPORT,             ToolbarIcon::Airport},
	/* Copying and undoing. */
	{SPR_BLUEPRINT_COPY,          ToolbarIcon::Frame},
	{SPR_BLUEPRINT_PASTE,         ToolbarIcon::BpPaste},
	{SPR_BLUEPRINT_ROTATE_CCW,    ToolbarIcon::RotateCcw},
	{SPR_BLUEPRINT_ROTATE_CW,     ToolbarIcon::RotateCw},
	{SPR_BLUEPRINT_REFLECT_NW_SE, ToolbarIcon::ReflectNwse},
	{SPR_BLUEPRINT_REFLECT_NE_SW, ToolbarIcon::ReflectNesw},
	{SPR_BLUEPRINT_TRANSFORM_FIRST + 0, ToolbarIcon::BpF0},
	{SPR_BLUEPRINT_TRANSFORM_FIRST + 1, ToolbarIcon::BpF1},
	{SPR_BLUEPRINT_TRANSFORM_FIRST + 2, ToolbarIcon::BpF2},
	{SPR_BLUEPRINT_TRANSFORM_FIRST + 3, ToolbarIcon::BpF3},
	{SPR_BLUEPRINT_TRANSFORM_FIRST + 4, ToolbarIcon::BpF4},
	{SPR_BLUEPRINT_TRANSFORM_FIRST + 5, ToolbarIcon::BpF5},
	{SPR_BLUEPRINT_TRANSFORM_FIRST + 6, ToolbarIcon::BpF6},
	{SPR_BLUEPRINT_TRANSFORM_FIRST + 7, ToolbarIcon::BpF7},
	{SPR_BLUEPRINT_EXPORT_IMPORT, ToolbarIcon::Transfer},
	{SPR_BLUEPRINT_OPTIONS,       ToolbarIcon::Sliders},
	{SPR_BLUEPRINT_UNDO_LIST,     ToolbarIcon::Undolist},
	/* The map and the music. */
	{SPR_IMG_SHOW_COUNTOURS,      ToolbarIcon::Heightmap},
	{SPR_IMG_SHOW_VEHICLES,       ToolbarIcon::Trains},
	{SPR_IMG_SHOW_ROUTES,         ToolbarIcon::Routes},
	{SPR_IMG_CARGOFLOW,           ToolbarIcon::Cargoflow},
	{SPR_IMG_SKIP_TO_PREV,        ToolbarIcon::MPrev},
	{SPR_IMG_SKIP_TO_NEXT,        ToolbarIcon::MNext},
	{SPR_IMG_STOP_MUSIC,          ToolbarIcon::MStop},
	{SPR_IMG_PLAY_MUSIC,          ToolbarIcon::MPlay},
};

/** Can the icons be used? They are in a file of their own, which may be missing, and there they are in 32bpp only. */
static bool HasSharpIcons()
{
	return SpriteExists(SPR_TOOLBAR_ICONS_BASE + TOOLBAR_ICONS_SPRITE_COUNT - 1) && BlitterFactory::GetCurrentBlitter()->GetScreenDepth() == 32;
}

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
 * @return Width and height in pixels of an icon that would fill its button, one of the sizes which the icons are drawn for. What is drawn is smaller, see #GetButtonIcon.
 */
uint GetMainToolbarIconSize(uint screen_width, uint screen_height, bool bigger)
{
	const uint max_width = bigger ? screen_width : screen_width * 4 / 5;
	/* On a wide but low screen the toolbar must not take too much of the height. */
	const uint max_size = screen_height / (bigger ? 12 : 20);

	uint result = TOOLBAR_ICON_SIZES[0];
	for (uint size : TOOLBAR_ICON_SIZES) {
		if (size > max_size || GetMainToolbarWidth(size) > max_width) break;
		result = size;
	}
	return result;
}

/**
 * Get an icon in a certain size.
 * @param icon The icon.
 * @param size Width and height in pixels of the room for the icon; some icons are twice as wide.
 * @return The picture of the largest size that fits, or 0 if there is none.
 */
SpriteID GetSharpIcon(ToolbarIcon icon, uint size)
{
	if (icon >= ToolbarIcon::End || !HasSharpIcons()) return 0;
	if (to_underlying(icon) >= TOOLBAR_ICONS_IN_ALL_SIZES) size = std::min(size, TOOLBAR_OTHER_ICONS_MAX_SIZE);

	auto larger = std::ranges::upper_bound(TOOLBAR_ICON_SIZES, size);
	if (larger == std::begin(TOOLBAR_ICON_SIZES)) return 0;

	uint size_index = static_cast<uint>(std::distance(std::begin(TOOLBAR_ICON_SIZES), larger)) - 1;
	return SPR_TOOLBAR_ICONS_BASE + size_index * TOOLBAR_ICON_COUNT + to_underlying(icon);
}

/**
 * Get the icon that belongs to the picture of a button.
 * @param sprite The traditional picture, or the one that #GetButtonPicture gave.
 * @return The icon, or \c ToolbarIcon::End if there is none.
 */
static ToolbarIcon FindIcon(SpriteID sprite)
{
	if (IsInsideBS(sprite, SPR_TOOLBAR_ICONS_BASE, TOOLBAR_ICON_COUNT)) return static_cast<ToolbarIcon>(sprite - SPR_TOOLBAR_ICONS_BASE);

	auto it = std::ranges::find(_icon_pictures, sprite, &std::pair<SpriteID, ToolbarIcon>::first);
	return it == std::end(_icon_pictures) ? ToolbarIcon::End : it->second;
}

/**
 * Get the icon that is drawn for a certain size, instead of the picture of a button.
 * @param sprite The traditional picture, or the one that #GetButtonPicture gave.
 * @param size Width and height in pixels of the room for the icon.
 * @return The largest icon that fits, or \a sprite itself if there is none.
 */
SpriteID GetSharpIcon(SpriteID sprite, uint size)
{
	SpriteID result = GetSharpIcon(FindIcon(sprite), size);
	return result == 0 ? sprite : result;
}

/**
 * Get the icon for a button that shows nothing else, with some room around it.
 * @param sprite The traditional picture, or the one that #GetButtonPicture gave.
 * @param size Width and height in pixels of an icon that would fill the button.
 * @return The icon, or \a sprite itself if there is none.
 */
SpriteID GetButtonIcon(SpriteID sprite, uint size)
{
	/* The flat pieces of land in the main toolbar have room enough above and below them. */
	static constexpr ToolbarIcon flat_icons[] = {ToolbarIcon::Rail, ToolbarIcon::Road, ToolbarIcon::Tram, ToolbarIcon::Waterways};

	ToolbarIcon icon = FindIcon(sprite);
	bool flat = std::ranges::find(flat_icons, icon) != std::end(flat_icons);
	SpriteID result = GetSharpIcon(icon, flat ? size : GetIconSizeWithMargin(size));
	return result == 0 ? sprite : result;
}

/**
 * Get the size of an icon that leaves some room around it on its button, or between it and the ones above and below it.
 * @param size Width and height in pixels of an icon that fills its place.
 * @return Width and height in pixels, never less than the smallest icons have.
 */
uint GetIconSizeWithMargin(uint size)
{
	return std::max(size * 9 / 10, TOOLBAR_ICON_SIZES[0]);
}

/**
 * Get the size of the icons of the main menu. Its buttons are as high as those of the main toolbar, and the icons take three quarters of them.
 * @param toolbar_icon_size Width and height in pixels of the icons of the main toolbar.
 * @return Width and height in pixels, never less than the smallest icons have.
 */
uint GetMainMenuIconSize(uint toolbar_icon_size)
{
	return std::max((toolbar_icon_size * 3 + 2) / 4, TOOLBAR_ICON_SIZES[0]);
}

/**
 * Get the picture to give to a button. The button gets the size of the traditional picture, and the icon is chosen when it is drawn.
 * @param icon The icon for the button.
 * @param traditional The traditional picture, for when there are no icons.
 * @return The picture.
 */
SpriteID GetButtonPicture(ToolbarIcon icon, SpriteID traditional)
{
	return HasSharpIcons() ? SPR_TOOLBAR_ICONS_BASE + to_underlying(icon) : traditional;
}

/** Is there a sign for over the main menu? It is in the file with the icons, and in 32bpp only. */
bool HasTitleSign()
{
	return SpriteExists(SPR_TITLE_SIGN_BASE + TITLE_SIGN_SPRITE_COUNT - 1) && BlitterFactory::GetCurrentBlitter()->GetScreenDepth() == 32;
}

/**
 * Get the sign for over the main menu. It has several sizes, and like the icons it is never stretched.
 * @param width Width in pixels of the room for the sign.
 * @param height Height in pixels of the room for the sign.
 * @return The picture of the largest size that fits, or 0 if there is none.
 */
SpriteID GetTitleSign(uint width, uint height)
{
	if (!HasTitleSign()) return 0;

	for (uint i = TITLE_SIGN_SPRITE_COUNT; i-- > 0;) {
		Dimension d = GetSpriteSize(SPR_TITLE_SIGN_BASE + i, nullptr, ZoomLevel::Normal);
		if (d.width <= width && d.height <= height) return SPR_TITLE_SIGN_BASE + i;
	}
	return 0;
}

/**
 * Get the zoom level to draw a picture of the interface with.
 * @param sprite The picture.
 * @return The zoom level at which an icon that is drawn for one size has exactly that size, for all other pictures the one of the interface.
 */
ZoomLevel GetIconZoom(SpriteID sprite)
{
	return IsInsideBS(sprite, SPR_TOOLBAR_ICONS_BASE, TOOLBAR_ICONS_SPRITE_COUNT + TITLE_SIGN_SPRITE_COUNT) ? ZoomLevel::Normal : _gui_zoom;
}

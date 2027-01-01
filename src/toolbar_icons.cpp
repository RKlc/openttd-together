/*
 * This file is part of OpenTTD.
 * OpenTTD is free software; you can redistribute it and/or modify it under the terms of the GNU General Public License as published by the Free Software Foundation, version 2.
 * OpenTTD is distributed in the hope that it will be useful, but WITHOUT ANY WARRANTY; without even the implied warranty of MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.
 * See the GNU General Public License for more details. You should have received a copy of the GNU General Public License along with OpenTTD. If not, see <https://www.gnu.org/licenses/old-licenses/gpl-2.0>.
 */

/** @file toolbar_icons.cpp Icons and small marks of toolbars, menus and windows that are drawn separately for every size, so that none is ever stretched. */

#include "stdafx.h"
#include "toolbar_icons.h"
#include "blitter/factory.hpp"
#include "core/math_func.hpp"
#include "gfx_func.h"
#include "spritecache.h"
#include "zoom_func.h"

#include "table/sprites.h"

#include "safeguards.h"

static_assert(std::size(TOOLBAR_ICON_SIZES) == TOOLBAR_ICON_SIZE_COUNT && to_underlying(ToolbarIcon::End) == TOOLBAR_ICON_COUNT, "table/sprites.h does not have the right number of icons");
static_assert(std::size(SHARP_POINTER_SCALES) == SHARP_POINTER_SCALE_COUNT && to_underlying(SharpPointer::End) == SHARP_POINTER_COUNT, "table/sprites.h does not have the right number of pointers");
static_assert(std::size(SMALL_MARK_SIZES) == SMALL_MARK_SIZE_COUNT && to_underlying(SmallMark::End) == SMALL_MARK_COUNT, "table/sprites.h does not have the right number of marks");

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
	/* Vehicles. */
	{SPR_SEND_TRAIN_TODEPOT,      ToolbarIcon::SendTrain},
	{SPR_SEND_ROADVEH_TODEPOT,    ToolbarIcon::SendBus},
	{SPR_SEND_SHIP_TODEPOT,       ToolbarIcon::SendShip},
	{SPR_SEND_AIRCRAFT_TODEPOT,   ToolbarIcon::SendPlane},
	{SPR_CLONE_TRAIN,             ToolbarIcon::CloneTrain},
	{SPR_CLONE_ROADVEH,           ToolbarIcon::CloneBus},
	{SPR_CLONE_SHIP,              ToolbarIcon::CloneShip},
	{SPR_CLONE_AIRCRAFT,          ToolbarIcon::ClonePlane},
	{SPR_IGNORE_SIGNALS,          ToolbarIcon::PassRed},
	{SPR_REFIT_VEHICLE,           ToolbarIcon::Refit},
	{SPR_FORCE_VEHICLE_TURN,      ToolbarIcon::Turn},
	{SPR_SHOW_ORDERS,             ToolbarIcon::Orders},
	{SPR_SHOW_VEHICLE_DETAILS,    ToolbarIcon::Details},
	/* Depots. */
	{SPR_SELL_TRAIN,              ToolbarIcon::SellTrain},
	{SPR_SELL_ROADVEH,            ToolbarIcon::SellBus},
	{SPR_SELL_SHIP,               ToolbarIcon::SellShip},
	{SPR_SELL_AIRCRAFT,           ToolbarIcon::SellPlane},
	{SPR_SELL_CHAIN_TRAIN,        ToolbarIcon::SellWagons},
	{SPR_SELL_ALL_TRAIN,          ToolbarIcon::SellAllTrain},
	{SPR_SELL_ALL_ROADVEH,        ToolbarIcon::SellAllBus},
	{SPR_SELL_ALL_SHIP,           ToolbarIcon::SellAllShip},
	{SPR_SELL_ALL_AIRCRAFT,       ToolbarIcon::SellAllPlane},
	{SPR_REPLACE_TRAIN,           ToolbarIcon::RenewTrain},
	{SPR_REPLACE_ROADVEH,         ToolbarIcon::RenewBus},
	{SPR_REPLACE_SHIP,            ToolbarIcon::RenewShip},
	{SPR_REPLACE_AIRCRAFT,        ToolbarIcon::RenewPlane},
	/* Groups of vehicles, the same for all kinds of them. */
	{SPR_GROUP_CREATE_TRAIN,         ToolbarIcon::GroupNew},
	{SPR_GROUP_CREATE_ROADVEH,       ToolbarIcon::GroupNew},
	{SPR_GROUP_CREATE_SHIP,          ToolbarIcon::GroupNew},
	{SPR_GROUP_CREATE_AIRCRAFT,      ToolbarIcon::GroupNew},
	{SPR_GROUP_DELETE_TRAIN,         ToolbarIcon::GroupDelete},
	{SPR_GROUP_DELETE_ROADVEH,       ToolbarIcon::GroupDelete},
	{SPR_GROUP_DELETE_SHIP,          ToolbarIcon::GroupDelete},
	{SPR_GROUP_DELETE_AIRCRAFT,      ToolbarIcon::GroupDelete},
	{SPR_GROUP_RENAME_TRAIN,         ToolbarIcon::GroupRename},
	{SPR_GROUP_RENAME_ROADVEH,       ToolbarIcon::GroupRename},
	{SPR_GROUP_RENAME_SHIP,          ToolbarIcon::GroupRename},
	{SPR_GROUP_RENAME_AIRCRAFT,      ToolbarIcon::GroupRename},
	{SPR_GROUP_LIVERY_TRAIN,         ToolbarIcon::PaintTrain},
	{SPR_GROUP_LIVERY_ROADVEH,       ToolbarIcon::PaintBus},
	{SPR_GROUP_LIVERY_SHIP,          ToolbarIcon::PaintShip},
	{SPR_GROUP_LIVERY_AIRCRAFT,      ToolbarIcon::PaintPlane},
	{SPR_GROUP_REPLACE_ON_TRAIN,     ToolbarIcon::GuardOn},
	{SPR_GROUP_REPLACE_ON_ROADVEH,   ToolbarIcon::GuardOn},
	{SPR_GROUP_REPLACE_ON_SHIP,      ToolbarIcon::GuardOn},
	{SPR_GROUP_REPLACE_ON_AIRCRAFT,  ToolbarIcon::GuardOn},
	{SPR_GROUP_REPLACE_OFF_TRAIN,    ToolbarIcon::GuardOff},
	{SPR_GROUP_REPLACE_OFF_ROADVEH,  ToolbarIcon::GuardOff},
	{SPR_GROUP_REPLACE_OFF_SHIP,     ToolbarIcon::GuardOff},
	{SPR_GROUP_REPLACE_OFF_AIRCRAFT, ToolbarIcon::GuardOff},
	/* The last tools. */
	{SPR_IMG_SIGNAL_CONVERT,      ToolbarIcon::SignalConvert},
	{SPR_IMG_DESERT,              ToolbarIcon::Desert},
	{SPR_IMG_ROCKS,               ToolbarIcon::Rocks},
};

/** The traditional pictures that a small mark is drawn instead of. */
static constexpr std::pair<SpriteID, SmallMark> _mark_pictures[] = {
	/* The frames of windows. */
	{SPR_CLOSEBOX,             SmallMark::Close},
	{SPR_WINDOW_SHADE,         SmallMark::Shade},
	{SPR_WINDOW_UNSHADE,       SmallMark::Unshade},
	{SPR_WINDOW_DEFSIZE,       SmallMark::Defsize},
	{SPR_WINDOW_DEBUG,         SmallMark::Lens},
	{SPR_PIN_DOWN,             SmallMark::PinOff},
	{SPR_PIN_UP,               SmallMark::PinOn}, // Drawn while the window is pinned.
	{SPR_WINDOW_RESIZE_LEFT,   SmallMark::ResizeLeft},
	{SPR_WINDOW_RESIZE_RIGHT,  SmallMark::ResizeRight},
	{SPR_GOTO_LOCATION,        SmallMark::Location},
	{SPR_SMALL_MARKS_BASE + to_underlying(SmallMark::LocationBelow), SmallMark::LocationBelow}, // It has no traditional picture, see GetBelowGroundPin().
	{SPR_RENAME,               SmallMark::Rename},
	{SPR_LARGE_SMALL_WINDOW,   SmallMark::Bigger},
	{SPR_EXTRA_MENU,           SmallMark::Menu},
	{SPR_HOUSE_ICON,           SmallMark::Home},
	{SPR_IMG_DELETE_LEFT,      SmallMark::EraseLeft},
	{SPR_IMG_DELETE_RIGHT,     SmallMark::EraseRight},
	/* Arrows of scrollbars and buttons. */
	{SPR_ARROW_UP,             SmallMark::ArrowUp},
	{SPR_ARROW_DOWN,           SmallMark::ArrowDown},
	{SPR_ARROW_LEFT,           SmallMark::ArrowLeft},
	{SPR_ARROW_RIGHT,          SmallMark::ArrowRight},
	/* Lists. */
	{SPR_FLAG_VEH_RUNNING,     SmallMark::Running},
	{SPR_FLAG_VEH_STOPPED,     SmallMark::Stopped},
	{SPR_PROFIT_NA,            SmallMark::ProfitNone},
	{SPR_PROFIT_NEGATIVE,      SmallMark::ProfitNegative},
	{SPR_PROFIT_SOME,          SmallMark::ProfitSome},
	{SPR_PROFIT_LOT,           SmallMark::ProfitLot},
	{SPR_CIRCLE_FOLDED,        SmallMark::FoldOut},
	{SPR_CIRCLE_UNFOLDED,      SmallMark::FoldIn},
	{SPR_BOX_EMPTY,            SmallMark::TickOff},
	{SPR_BOX_CHECKED,          SmallMark::TickOn},
	{SPR_WARNING_SIGN,         SmallMark::Warning},
	{SPR_LOCK,                 SmallMark::LockMark},
	{SPR_SHARED_ORDERS_ICON,   SmallMark::Link},
	{SPR_GROUP_REPLACE_PROTECT, SmallMark::Guard},
	{SPR_GROUP_REPLACE_ACTIVE, SmallMark::Swap},
	{SPR_TOWN_RATING_NA,       SmallMark::FaceNone},
	{SPR_TOWN_RATING_APPALLING, SmallMark::FaceBad},
	{SPR_TOWN_RATING_MEDIOCRE, SmallMark::FaceFair},
	{SPR_TOWN_RATING_GOOD,     SmallMark::FaceGood},
	{SPR_UNREAD_NEWS,          SmallMark::Unread},
	/* Players. */
	{SPR_CHAT,                 SmallMark::Chat},
	{SPR_ADMIN,                SmallMark::Admin},
	{SPR_JOIN,                 SmallMark::Join},
	{SPR_PLAYER_HOST,          SmallMark::Host},
	{SPR_PLAYER_SELF,          SmallMark::Self},
};

bool _light_marks = false;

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
	if (larger == std::begin(TOOLBAR_ICON_SIZES)) return size >= SMALL_ICON_SIZE ? SPR_SMALL_ICONS_BASE + to_underlying(icon) : 0;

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
 * @return Width and height in pixels. Where there is no room to spare for the smallest icons, all of it.
 */
uint GetIconSizeWithMargin(uint size)
{
	return std::max(size * 9 / 10, std::min(size, TOOLBAR_ICON_SIZES[0]));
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

/**
 * Get the picture of a pin that leads below the ground.
 * @return The picture, or an arrow down if there are no marks.
 */
SpriteID GetBelowGroundPin()
{
	return SpriteExists(SPR_SMALL_MARKS_BASE + SMALL_MARKS_SPRITE_COUNT - 1) && HasSharpIcons() ? SPR_SMALL_MARKS_BASE + to_underlying(SmallMark::LocationBelow) : SPR_ARROW_DOWN;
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
 * Get the mark that is drawn instead of a small traditional picture. #DrawSprite and #GetSpriteSize ask for it, so nobody else has to know about marks.
 * @param traditional The traditional picture.
 * @param pal The palette that it would be drawn with.
 * @return The mark and its place, or \c std::nullopt if the picture stays.
 */
std::optional<SharpMark> GetSharpMark(SpriteID traditional, PaletteID pal)
{
	auto it = std::ranges::find(_mark_pictures, traditional, &std::pair<SpriteID, SmallMark>::first);
	if (it == std::end(_mark_pictures)) return std::nullopt;
	if (!SpriteExists(SPR_SMALL_MARKS_BASE + SMALL_MARKS_SPRITE_COUNT - 1) || !HasSharpIcons()) return std::nullopt;

	/* On a dark ground, and in the corner of a red window, the marks are written in light ink. The light ones have the same order as the others. */
	SmallMark mark = it->second;
	const bool light = _light_marks || (HasBit(pal, PALETTE_TEXT_RECOLOUR) && GB(pal, 0, PALETTE_WIDTH) == to_underlying(TextColour::Silver));
	if (light && mark <= SmallMark::Menu) mark = static_cast<SmallMark>(to_underlying(SmallMark::CloseLight) + to_underlying(mark));

	if (it->second == SmallMark::LocationBelow) traditional = SPR_GOTO_LOCATION; // As large as the other pin.
	const Sprite *picture = GetSprite(traditional, SpriteType::Normal, LowZoomMask(ZoomLevel::Normal));
	const int left = ScaleGUITrad(UnScaleByZoom(picture->x_offs, ZoomLevel::Normal));
	const int top = ScaleGUITrad(UnScaleByZoom(picture->y_offs, ZoomLevel::Normal));
	const int width = ScaleGUITrad(UnScaleByZoom(picture->width, ZoomLevel::Normal));
	const int height = ScaleGUITrad(UnScaleByZoom(picture->height, ZoomLevel::Normal));

	/* The largest one that fits, or else the smallest. */
	uint size_index = SMALL_MARK_SIZE_COUNT;
	SpriteID sprite;
	int mark_width = 0;
	int mark_height = 0;
	do {
		size_index--;
		sprite = SPR_SMALL_MARKS_BASE + size_index * SMALL_MARK_COUNT + to_underlying(mark);
		if (size_index > 0 && SMALL_MARK_SIZES[size_index] > static_cast<uint>(std::max(width, height))) continue;
		const Sprite *drawn = GetSprite(sprite, SpriteType::Normal, LowZoomMask(ZoomLevel::Normal));
		mark_width = UnScaleByZoom(drawn->width, ZoomLevel::Normal);
		mark_height = UnScaleByZoom(drawn->height, ZoomLevel::Normal);
		if (mark_width <= width && mark_height <= height) break;
	} while (size_index > 0);

	return SharpMark{
		sprite,
		{left + (width - mark_width) / 2, top + (height - mark_height) / 2},
		{left, top, left + width - 1, top + height - 1},
	};
}

/**
 * Get a mark that is larger than the traditional picture.
 * @param mark The mark.
 * @param size The longer side in pixels that there is room for.
 * @return The mark in the largest size that fits, or 0 if there are no marks or if the smallest one is too large.
 */
SpriteID GetSharpMark(SmallMark mark, uint size)
{
	if (!SpriteExists(SPR_SMALL_MARKS_BASE + SMALL_MARKS_SPRITE_COUNT - 1) || !HasSharpIcons()) return 0;

	auto larger = std::ranges::upper_bound(SMALL_MARK_SIZES, size);
	if (larger == std::begin(SMALL_MARK_SIZES)) return 0;
	return SPR_SMALL_MARKS_BASE + (static_cast<uint>(std::distance(std::begin(SMALL_MARK_SIZES), larger)) - 1) * SMALL_MARK_COUNT + to_underlying(mark);
}

/** The traditional mouse pointers of the tools, and the icon that says which tool it is. Those with several pictures were animated. */
static constexpr std::pair<CursorID, ToolbarIcon> _pointer_icons[] = {
	{SPR_CURSOR_BUOY,               ToolbarIcon::Buoy},
	{SPR_CURSOR_QUERY,              ToolbarIcon::InfoSign}, // Land area information. Game scripts ask for something with it.
	{SPR_CURSOR_HQ,                 ToolbarIcon::Company},
	{SPR_CURSOR_SHIP_DEPOT,         ToolbarIcon::DepotShip},
	{SPR_CURSOR_SIGN,               ToolbarIcon::Sign},
	{SPR_CURSOR_TREE,               ToolbarIcon::Trees},
	{SPR_CURSOR_BUY_LAND,           ToolbarIcon::BuyLand},
	{SPR_CURSOR_LEVEL_LAND,         ToolbarIcon::Level},
	{SPR_CURSOR_TOWN,               ToolbarIcon::Foundtown},
	{SPR_CURSOR_INDUSTRY,           ToolbarIcon::Fundindustry},
	{SPR_CURSOR_ROCKY_AREA,         ToolbarIcon::Rocks},
	{SPR_CURSOR_DESERT,             ToolbarIcon::Desert},
	{SPR_CURSOR_TRANSMITTER,        ToolbarIcon::Object},
	{SPR_CURSOR_AIRPORT,            ToolbarIcon::Airport},
	{SPR_CURSOR_DOCK,               ToolbarIcon::Dock},
	{SPR_CURSOR_CANAL,              ToolbarIcon::Canal},
	{SPR_CURSOR_LOCK,               ToolbarIcon::Lock},
	{SPR_CURSOR_RIVER,              ToolbarIcon::River},
	{SPR_CURSOR_AQUEDUCT,           ToolbarIcon::Aqueduct},
	{SPR_CURSOR_BRIDGE,             ToolbarIcon::BridgeSign},
	{SPR_CURSOR_RAIL_STATION,       ToolbarIcon::StationSign},
	{SPR_CURSOR_WAYPOINT,           ToolbarIcon::WaypointSign}, // Game scripts ask for any waypoint with it, on whatever track.
	{SPR_CURSOR_NS_TRACK,           ToolbarIcon::RailNs},
	{SPR_CURSOR_SWNE_TRACK,         ToolbarIcon::RailX},
	{SPR_CURSOR_EW_TRACK,           ToolbarIcon::RailEw},
	{SPR_CURSOR_NWSE_TRACK,         ToolbarIcon::RailY},
	{SPR_CURSOR_NS_MONO,            ToolbarIcon::RailNs},
	{SPR_CURSOR_SWNE_MONO,          ToolbarIcon::RailX},
	{SPR_CURSOR_EW_MONO,            ToolbarIcon::RailEw},
	{SPR_CURSOR_NWSE_MONO,          ToolbarIcon::RailY},
	{SPR_CURSOR_NS_MAGLEV,          ToolbarIcon::RailNs},
	{SPR_CURSOR_SWNE_MAGLEV,        ToolbarIcon::RailX},
	{SPR_CURSOR_EW_MAGLEV,          ToolbarIcon::RailEw},
	{SPR_CURSOR_NWSE_MAGLEV,        ToolbarIcon::RailY},
	{SPR_CURSOR_NS_ELRAIL,          ToolbarIcon::RailNs},
	{SPR_CURSOR_SWNE_ELRAIL,        ToolbarIcon::RailX},
	{SPR_CURSOR_EW_ELRAIL,          ToolbarIcon::RailEw},
	{SPR_CURSOR_NWSE_ELRAIL,        ToolbarIcon::RailY},
	{SPR_CURSOR_AUTORAIL,           ToolbarIcon::AutoRail},
	{SPR_CURSOR_AUTOELRAIL,         ToolbarIcon::AutoRail},
	{SPR_CURSOR_AUTOMONO,           ToolbarIcon::AutoRail},
	{SPR_CURSOR_AUTOMAGLEV,         ToolbarIcon::AutoRail},
	{SPR_CURSOR_RAIL_DEPOT,         ToolbarIcon::DepotRail},
	{SPR_CURSOR_ELRAIL_DEPOT,       ToolbarIcon::DepotRail},
	{SPR_CURSOR_MONO_DEPOT,         ToolbarIcon::DepotRail},
	{SPR_CURSOR_MAGLEV_DEPOT,       ToolbarIcon::DepotRail},
	{SPR_CURSOR_TUNNEL_RAIL,        ToolbarIcon::Underground},
	{SPR_CURSOR_TUNNEL_ELRAIL,      ToolbarIcon::Underground},
	{SPR_CURSOR_TUNNEL_MONO,        ToolbarIcon::Underground},
	{SPR_CURSOR_TUNNEL_MAGLEV,      ToolbarIcon::Underground},
	{SPR_CURSOR_CONVERT_RAIL,       ToolbarIcon::ConvertRail},
	{SPR_CURSOR_CONVERT_ELRAIL,     ToolbarIcon::ConvertRail},
	{SPR_CURSOR_CONVERT_MONO,       ToolbarIcon::ConvertRail},
	{SPR_CURSOR_CONVERT_MAGLEV,     ToolbarIcon::ConvertRail},
	{SPR_CURSOR_ROAD_NESW,          ToolbarIcon::RoadX},
	{SPR_CURSOR_ROAD_NWSE,          ToolbarIcon::RoadY},
	{SPR_CURSOR_AUTOROAD,           ToolbarIcon::AutoRoad},
	{SPR_CURSOR_TRAMWAY_NESW,       ToolbarIcon::TramX},
	{SPR_CURSOR_TRAMWAY_NWSE,       ToolbarIcon::TramY},
	{SPR_CURSOR_AUTOTRAM,           ToolbarIcon::AutoTram},
	{SPR_CURSOR_ROAD_DEPOT,         ToolbarIcon::DepotRoad},
	{SPR_CURSOR_BUS_STATION,        ToolbarIcon::BusStop},
	{SPR_CURSOR_TRUCK_STATION,      ToolbarIcon::TruckStop},
	{SPR_CURSOR_ROAD_TUNNEL,        ToolbarIcon::TunnelRoad},
	{SPR_CURSOR_CONVERT_ROAD,       ToolbarIcon::ConvertRoad},
	{SPR_CURSOR_CONVERT_TRAM,       ToolbarIcon::ConvertTram},
	{SPR_CURSOR_CLONE_TRAIN,        ToolbarIcon::CloneTrain},
	{SPR_CURSOR_CLONE_ROADVEH,      ToolbarIcon::CloneBus},
	{SPR_CURSOR_CLONE_SHIP,         ToolbarIcon::CloneShip},
	{SPR_CURSOR_CLONE_AIRPLANE,     ToolbarIcon::ClonePlane},
	{SPR_CURSOR_DEMOLISH_FIRST,     ToolbarIcon::Demolish},
	{SPR_CURSOR_DEMOLISH_1,         ToolbarIcon::Demolish},
	{SPR_CURSOR_DEMOLISH_2,         ToolbarIcon::Demolish},
	{SPR_CURSOR_DEMOLISH_LAST,      ToolbarIcon::Demolish},
	{SPR_CURSOR_LOWERLAND_FIRST,    ToolbarIcon::Lower},
	{SPR_CURSOR_LOWERLAND_1,        ToolbarIcon::Lower},
	{SPR_CURSOR_LOWERLAND_LAST,     ToolbarIcon::Lower},
	{SPR_CURSOR_RAISELAND_FIRST,    ToolbarIcon::Raise},
	{SPR_CURSOR_RAISELAND_1,        ToolbarIcon::Raise},
	{SPR_CURSOR_RAISELAND_LAST,     ToolbarIcon::Raise},
	{SPR_CURSOR_PICKSTATION_FIRST,  ToolbarIcon::Orders},
	{SPR_CURSOR_PICKSTATION_1,      ToolbarIcon::Orders},
	{SPR_CURSOR_PICKSTATION_LAST,   ToolbarIcon::Orders},
	{SPR_CURSOR_BUILDSIGNALS_FIRST, ToolbarIcon::Signals},
	{SPR_CURSOR_BUILDSIGNALS_LAST,  ToolbarIcon::Signals},
};

/**
 * Get the pictures that a mouse pointer consists of when it is drawn sharp: the arrow, or a sign with an arrow at its corner and the icon of a tool on it.
 * A tool may also give its icon from #GetButtonPicture instead of a pointer.
 * @param cursor The traditional pictures of the pointer.
 * @return The pictures in the order in which they are drawn. Without the file with the icons, and while a vehicle is dragged, these are the traditional ones.
 */
std::vector<CursorSprite> GetSharpPointer(std::span<const CursorSprite> cursor)
{
	std::vector<CursorSprite> traditional(cursor.begin(), cursor.end());
	if (cursor.size() != 1 || !SpriteExists(SPR_SHARP_POINTERS_BASE + SHARP_POINTER_COUNT * SHARP_POINTER_SCALE_COUNT - 1) || !HasSharpIcons()) return traditional;

	/* The largest one that is not larger than the interface. */
	const auto larger = std::ranges::upper_bound(SHARP_POINTER_SCALES, static_cast<uint>(_gui_scale));
	const uint scale_index = larger == std::begin(SHARP_POINTER_SCALES) ? 0 : static_cast<uint>(std::distance(std::begin(SHARP_POINTER_SCALES), larger)) - 1;
	const uint scale = SHARP_POINTER_SCALES[scale_index];
	const Point pos = cursor.front().pos;
	auto pointer = [&](SharpPointer pointer) { return CursorSprite(SPR_SHARP_POINTERS_BASE + scale_index * SHARP_POINTER_COUNT + to_underlying(pointer), PAL_NONE, pos.x, pos.y); };

	const SpriteID sprite = cursor.front().image.sprite;
	if (sprite == SPR_CURSOR_MOUSE) return {pointer(SharpPointer::Arrow)};
	if (sprite == SPR_CURSOR_ZZZ) return {pointer(SharpPointer::Wait)};

	ToolbarIcon icon = FindIcon(sprite);
	if (auto it = std::ranges::find(_pointer_icons, sprite, &std::pair<CursorID, ToolbarIcon>::first); it != std::end(_pointer_icons)) icon = it->second;
	const uint size = scale * 43 / 200;
	const SpriteID picture = GetSharpIcon(icon, size);
	if (picture == 0) return traditional;

	/* The middle of the sign, as it is drawn by pointers.py. */
	const Dimension d = GetSpriteSize(picture, nullptr, ZoomLevel::Normal);
	return {pointer(SharpPointer::Sign), CursorSprite(picture, PAL_NONE, pos.x + static_cast<int>(scale * 349 / 2000 - d.width / 2), pos.y + static_cast<int>(scale * 359 / 2000 - d.height / 2))};
}

/**
 * Get the zoom level to draw a picture of the interface with.
 * @param sprite The picture.
 * @return The zoom level at which an icon that is drawn for one size has exactly that size, for all other pictures the one of the interface.
 */
ZoomLevel GetIconZoom(SpriteID sprite)
{
	if (sprite == SPR_SMALL_MARKS_BASE + to_underlying(SmallMark::LocationBelow)) return _gui_zoom; // It stands for a traditional picture, see GetSharpMark().
	return IsInsideMM(sprite, SPR_TOOLBAR_ICONS_BASE, SPR_NEWGRFS_BASE) ? ZoomLevel::Normal : _gui_zoom;
}

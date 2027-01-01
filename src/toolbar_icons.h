/*
 * This file is part of OpenTTD.
 * OpenTTD is free software; you can redistribute it and/or modify it under the terms of the GNU General Public License as published by the Free Software Foundation, version 2.
 * OpenTTD is distributed in the hope that it will be useful, but WITHOUT ANY WARRANTY; without even the implied warranty of MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.
 * See the GNU General Public License for more details. You should have received a copy of the GNU General Public License along with OpenTTD. If not, see <https://www.gnu.org/licenses/old-licenses/gpl-2.0>.
 */

/** @file toolbar_icons.h Icons and small marks of toolbars, menus and windows that are drawn separately for every size, so that none is ever stretched. */

#ifndef TOOLBAR_ICONS_H
#define TOOLBAR_ICONS_H

#include "gfx_type.h"
#include "zoom_type.h"

#include "table/toolbar_icons.h"

/** Width and height in pixels of the traditional toolbar icons at an interface size of 100%. */
static constexpr uint TRADITIONAL_ICON_SIZE = 20;

/** How much higher a button with a second line of text is, in pixels at an interface size of 100%. */
static constexpr int SECOND_LINE_ROOM = 4;

uint GetMainToolbarWidth(uint icon_size);
uint GetMainToolbarIconSize(uint screen_width, uint screen_height, bool bigger);
SpriteID GetSharpIcon(ToolbarIcon icon, uint size);
SpriteID GetSharpIcon(SpriteID sprite, uint size);
SpriteID GetButtonIcon(SpriteID sprite, uint size);
uint GetIconSizeWithMargin(uint size);
uint GetMainMenuIconSize(uint toolbar_icon_size);
SpriteID GetButtonPicture(ToolbarIcon icon, SpriteID traditional);
SpriteID GetBelowGroundPin();
bool HasTitleSign();
SpriteID GetTitleSign(uint width, uint height);
ZoomLevel GetIconZoom(SpriteID sprite);

/** A small mark that is drawn instead of a traditional picture, in the very room that the picture takes. */
struct SharpMark {
	SpriteID sprite; ///< The mark, to be drawn at #ZoomLevel::Normal.
	Point position;  ///< Where the mark goes, seen from where the traditional picture is drawn.
	Rect room;       ///< The room of the traditional picture at the present size of the interface, seen from the same place.
};

extern bool _light_marks; ///< Marks are drawn on a dark ground now, such as a title bar, so they have to be light.

std::optional<SharpMark> GetSharpMark(SpriteID traditional, PaletteID pal);
SpriteID GetSharpMark(SmallMark mark, uint size);

std::vector<CursorSprite> GetSharpPointer(std::span<const CursorSprite> cursor);

#endif /* TOOLBAR_ICONS_H */

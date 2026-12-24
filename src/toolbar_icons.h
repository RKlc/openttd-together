/*
 * This file is part of OpenTTD.
 * OpenTTD is free software; you can redistribute it and/or modify it under the terms of the GNU General Public License as published by the Free Software Foundation, version 2.
 * OpenTTD is distributed in the hope that it will be useful, but WITHOUT ANY WARRANTY; without even the implied warranty of MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.
 * See the GNU General Public License for more details. You should have received a copy of the GNU General Public License along with OpenTTD. If not, see <https://www.gnu.org/licenses/old-licenses/gpl-2.0>.
 */

/** @file toolbar_icons.h Icons of the main toolbar that are drawn separately for every size, so that none is ever stretched. */

#ifndef TOOLBAR_ICONS_H
#define TOOLBAR_ICONS_H

#include "gfx_type.h"
#include "zoom_type.h"

/** Width and height in pixels of the traditional toolbar icons at an interface size of 100%. */
static constexpr uint TRADITIONAL_ICON_SIZE = 20;

uint GetMainToolbarWidth(uint icon_size);
uint GetMainToolbarIconSize(uint screen_width, uint screen_height, bool bigger);
SpriteID GetSharpIcon(SpriteID sprite, uint size);
ZoomLevel GetIconZoom(SpriteID sprite);

#endif /* TOOLBAR_ICONS_H */

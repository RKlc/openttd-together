/*
 * This file is part of OpenTTD.
 * OpenTTD is free software; you can redistribute it and/or modify it under the terms of the GNU General Public License as published by the Free Software Foundation, version 2.
 * OpenTTD is distributed in the hope that it will be useful, but WITHOUT ANY WARRANTY; without even the implied warranty of MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.
 * See the GNU General Public License for more details. You should have received a copy of the GNU General Public License along with OpenTTD. If not, see <https://www.gnu.org/licenses/old-licenses/gpl-2.0>.
 */

/** @file window_place.h Where a window opens: again where the player left it, or beside the window that it belongs to. */

#ifndef WINDOW_PLACE_H
#define WINDOW_PLACE_H

#include "core/geometry_type.hpp"
#include "window_type.h"

#include <optional>
#include <span>

bool IsSingleWindow(WindowClass cls);
bool IsToolWindow(WindowClass cls);

Point MoveOntoScreen(Point place, const Dimension &size, const Rect &screen, const std::optional<Rect> &toolbar, const std::optional<Rect> &statusbar);
Point MoveClearOf(const Rect &bar, Point place, const Dimension &size, std::span<const Rect> others, const Rect &area, bool rtl);
std::optional<Point> FindPlaceAtParent(const Rect &parent, std::span<const Rect> siblings, const Dimension &size, const Rect &area, bool rtl);

#endif /* WINDOW_PLACE_H */

/*
 * This file is part of OpenTTD.
 * OpenTTD is free software; you can redistribute it and/or modify it under the terms of the GNU General Public License as published by the Free Software Foundation, version 2.
 * OpenTTD is distributed in the hope that it will be useful, but WITHOUT ANY WARRANTY; without even the implied warranty of MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.
 * See the GNU General Public License for more details. You should have received a copy of the GNU General Public License along with OpenTTD. If not, see <https://www.gnu.org/licenses/old-licenses/gpl-2.0>.
 */

/** @file route_line.h The lines between the stops of a vehicle on the map. */

#ifndef ROUTE_LINE_H
#define ROUTE_LINE_H

#include "core/geometry_type.hpp"
#include "gfx_type.h"
#include "zoom_type.h"

#include <span>
#include <vector>

/** How the way of a vehicle is shown on the map. */
enum class RouteLook : uint8_t {
	Straight,   ///< Straight lines, as in the original.
	WhiteArcs,  ///< Smooth white arcs.
	YellowArcs, ///< Smooth yellow arcs, with markers of slightly yellow glass.
};

static constexpr int ROUTE_LINE_MARGIN = 4; ///< So many pixels beside the middle of a line belong to it: half of its width, and a view may begin between two pixels.

/** A place in a view of the map, in pixels and parts of them, counted from where the map begins. */
struct RoutePoint {
	float x = 0.0f; ///< To the right.
	float y = 0.0f; ///< Downwards.
};

bool IsRouteArcNear(Point from, Point to, ZoomLevel zoom, const Rect &part);
RoutePoint GetRouteArcPoint(Point from, Point to, ZoomLevel zoom, float hop, float t);
std::vector<RoutePoint> GetRouteArc(Point from, Point to, ZoomLevel zoom, float hop = 1.0f);
void DrawRouteLine(const DrawPixelInfo &dpi, std::span<const RoutePoint> points, float width, Colour colour, int dash);

#endif /* ROUTE_LINE_H */

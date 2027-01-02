/*
 * This file is part of OpenTTD.
 * OpenTTD is free software; you can redistribute it and/or modify it under the terms of the GNU General Public License as published by the Free Software Foundation, version 2.
 * OpenTTD is distributed in the hope that it will be useful, but WITHOUT ANY WARRANTY; without even the implied warranty of MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.
 * See the GNU General Public License for more details. You should have received a copy of the GNU General Public License along with OpenTTD. If not, see <https://www.gnu.org/licenses/old-licenses/gpl-2.0>.
 */

/** @file smooth_map.h The picture inside the window with the map, drawn with smooth edges. */

#ifndef SMOOTH_MAP_H
#define SMOOTH_MAP_H

#include "gfx_type.h"
#include "industry_type.h"
#include "tile_type.h"
#include "zoom_type.h"

#include <array>
#include <span>
#include <vector>

enum class SmallMapType : uint8_t;

struct Town;

/** How the map looks. */
enum class MapLook : uint8_t {
	Light,        ///< With soft edges, in light colours.
	Dark,         ///< With soft edges, in the colours of the original.
	Atlas,        ///< With soft edges, as an atlas with hills.
	OldGreen,     ///< As in the original. From here on nothing is drawn with soft edges.
	OldDarkGreen, ///< As in the original.
	OldViolet,    ///< As in the original.
};

/** One distance from which one looks at the map. */
struct MapStep {
	int tile_zoom; ///< So many squares beside each other fall on one step of the picture. More than one far out.
	int ui_zoom;   ///< A square is four times as many pixels wide, and twice as many high. More than one near.
};

/** All of them, from near to far. */
static constexpr std::array<MapStep, 8> MAP_STEPS = {{{1, 8}, {1, 4}, {1, 2}, {1, 1}, {2, 1}, {4, 1}, {6, 1}, {8, 1}}};

/** What the window shows. */
struct SmoothMapView {
	SmallMapType type;       ///< What the map is about.
	int tile_zoom;           ///< So many squares beside each other fall on one step of the picture. More than one far out.
	int ui_zoom;             ///< A square is four times as many pixels wide, and twice as many high. More than one near.
	int scroll_x;            ///< Where the northern corner of the world is, in pixels.
	int scroll_y;            ///< Where the northern corner of the world is, in pixels.
	bool heights;            ///< Whether the land is coloured by its height in the maps that are about something else.
	IndustryType highlight;  ///< The type of industry that blinks.
	bool highlight_state;    ///< Whether it is lit now.
};

Point GetMapPixel(int x, int y, int zoom);
Point GetMapPlace(int px, int py, int zoom);
int8_t GetSavedMapStep(int step);
int GetMapStep(int8_t saved);
std::vector<bool> ChooseNames(std::span<const Rect> places);
std::vector<const Town *> GetTownsBySize();
void LeaveOutHiddenTowns(std::vector<const Town *> &towns, ZoomLevel zoom, int height);

bool HasSmoothMap();
void ClearSmoothMap();
size_t GetSmoothMapMemory();
Colour GetSmoothMapColour(SmallMapType type, PixelColour colour, uint height);
Colour GetSmoothMapHeightColour(uint height);
void BeginSmoothMapSquares(const SmoothMapView &view);
Colour GetSmoothMapSquare(TileIndex tile, bool bridges, float &weight);
void DrawSmoothMap(const DrawPixelInfo &dpi, const SmoothMapView &view);
void DrawSmoothMapVehicles(const DrawPixelInfo &dpi, const SmoothMapView &view);
void DrawSmoothMapName(int left, int right, int top, std::string_view name);
void DrawSmoothMapFrame(const DrawPixelInfo &dpi, const Rect &r);

#endif /* SMOOTH_MAP_H */

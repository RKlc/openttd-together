/*
 * This file is part of OpenTTD.
 * OpenTTD is free software; you can redistribute it and/or modify it under the terms of the GNU General Public License as published by the Free Software Foundation, version 2.
 * OpenTTD is distributed in the hope that it will be useful, but WITHOUT ANY WARRANTY; without even the implied warranty of MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.
 * See the GNU General Public License for more details. You should have received a copy of the GNU General Public License along with OpenTTD. If not, see <https://www.gnu.org/licenses/old-licenses/gpl-2.0>.
 */

/** @file excavation.h The view below the ground as an excavation: a rectangle of the land is opened, and everything around it stays as it is seen from above. */

#ifndef EXCAVATION_H
#define EXCAVATION_H

#include "gfx_type.h"
#include "slope_type.h"
#include "tile_type.h"

#include <array>
#include <optional>
#include <vector>

struct TileInfo;
struct Vehicle;

/** Where something lies, seen from the opened land. They are painted one after the other in this order, so that the land in front covers what lies deeper. */
enum class ExcavationPart : uint8_t {
	Behind, ///< On the land behind or beside it.
	Inside, ///< On a square of it.
	InFront, ///< On the land in front.
};

/** The squares from one corner to the other, all four edges counted. */
struct ExcavationArea {
	int left = 0;    ///< First square along x.
	int top = 0;     ///< First square along y.
	int right = -1;  ///< Last square along x.
	int bottom = -1; ///< Last square along y.

	bool Contains(int x, int y) const { return x >= this->left && x <= this->right && y >= this->top && y <= this->bottom; }
	bool IsEmpty() const { return this->right < this->left || this->bottom < this->top; }
	int LengthX() const { return this->right - this->left + 1; }
	int LengthY() const { return this->bottom - this->top + 1; }

	friend bool operator==(const ExcavationArea &, const ExcavationArea &) = default;
};

/** The outermost points of the opened land on the screen, as corners of squares: at the top, at the left, at the right and at the bottom. */
using ExcavationTips = std::array<Point, 4>;

/** The opened part of the land. Every player has the own one; no other computer knows of it. */
struct Excavation : ExcavationArea {
	bool open = false;     ///< Otherwise the view below the ground opens the whole map.
	bool opened = false;   ///< Whether there is anything to open in it. Above the land there is not, and then it has no handles.
	ExcavationArea wanted; ///< What was dug. Where its edges would cut buildings, more is opened.
	int level = 0;         ///< The level for which it was dug.
	ExcavationTips tips{}; ///< Where its handles stand.
};

extern Excavation _excavation;

/** The land that would be opened if the player let go of the handle now. */
struct ExcavationPlan {
	bool shown = false;
	ExcavationArea wanted; ///< Up to where it is dragged.
	ExcavationArea area;   ///< What is opened then, with its edges behind all that they would cut.
	ExcavationTips tips{}; ///< Where its handles will stand.
};

extern ExcavationPlan _excavation_plan;

/** A piece of a wall, as wide as one square. All numbers are those of the viewport. */
struct ExcavationWall {
	int left;
	int right;
	int top_left;
	int top_right;
	int bottom_left;
	int bottom_right;
	int along; ///< How far its left end is from the top corner.
	int length; ///< How long its edge of the opened land is.
	int corner_shadow; ///< How far down the shadow of the other edge reaches at the top corner.
	int water; ///< How deep the water behind it is, 0 on land.
	bool faces_left; ///< Whether one looks at it from the left. The light comes from the right.
	bool fence_begins = false; ///< Whether there is no fence to the left of it. Then the shadow of its first post lies on the floor there.
	bool fence_ends = false; ///< Whether there is none to the right of it.
};

bool HasExcavation();
bool IsInExcavation(TileIndex tile);
bool CanExcavate();
void PrepareExcavation();

/* Which land is opened. */
void ChooseExcavation(bool was_below, TileIndex at, bool anew);
bool SettleExcavation();
int GetNewExcavation(int x, int y);
int GetSmallestExcavation();
int GetLargestExcavation();
ExcavationArea ClearExcavationEdges(const ExcavationArea &wanted);
ExcavationArea TrimExcavation(const ExcavationArea &area);
bool IsAnythingToOpen(const ExcavationArea &area);
ExcavationTips GetExcavationTips(const ExcavationArea &area);

/* What one sees on a square. */
ExcavationPart GetExcavationPart(int x, int y);
bool IsSquareAboveLevel(TileIndex tile);
bool IsSquareOpened(TileIndex tile);
bool IsSquareAtRim(TileIndex tile);
int GetDepthOfWater(TileIndex tile);
bool IsMouthDugOut(const TileInfo *ti);
bool IsBridgeTakenAway(TileIndex one_end, TileIndex other_end);
bool IsCutByExcavation(TileIndex tile);
std::optional<ExcavationPart> GetExcavationPart(const Vehicle *v, bool below, const SubSprite *&clip);

/* Drawing. */
bool IsShoreAtRim(TileIndex tile);
SpriteID GetGroundOfRim(TileIndex tile, Slope slope);
bool DrawInsideOfTunnel(const TileInfo *ti);
void DrawSiteOfTakenAway(const TileInfo *ti);
void DrawExcavationPlan(const TileInfo *ti);
void FindTunnelsInExcavation();
std::vector<ExcavationWall> GetExcavationWalls(const DrawPixelInfo &dpi);
void PaintExcavationWalls(const std::vector<ExcavationWall> &walls, const DrawPixelInfo &dpi);
bool PaintExcavationFloor(SpriteID image, int x, int y, const DrawPixelInfo &dpi);
void PaintExcavationShadows(const std::vector<ExcavationWall> &walls, const DrawPixelInfo &dpi);

#endif /* EXCAVATION_H */

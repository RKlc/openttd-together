/*
 * This file is part of OpenTTD.
 * OpenTTD is free software; you can redistribute it and/or modify it under the terms of the GNU General Public License as published by the Free Software Foundation, version 2.
 * OpenTTD is distributed in the hope that it will be useful, but WITHOUT ANY WARRANTY; without even the implied warranty of MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.
 * See the GNU General Public License for more details. You should have received a copy of the GNU General Public License along with OpenTTD. If not, see <https://www.gnu.org/licenses/old-licenses/gpl-2.0>.
 */

/** @file excavation_gui.h What the player does with the excavation: the handles at its corners, and tools at its edge. */

#ifndef EXCAVATION_GUI_H
#define EXCAVATION_GUI_H

#include "excavation.h"
#include "gfx_type.h"
#include "strings_type.h"
#include "viewport_type.h"

#include <array>

/** What stands at the excavation for the player to drag. The first four are in the order of #ExcavationTips. */
enum class ExcavationHandle : uint8_t {
	Begin = 0, ///< Used for iterations.
	Top = Begin, ///< The pole at the top.
	Left, ///< The pole at the left.
	Right, ///< The pole at the right.
	Bottom, ///< The pole at the bottom.
	Digger, ///< It moves the whole excavation.
	End, ///< Used for iterations, and for none of them.
};

/** One of them on the map. */
struct ExcavationHandlePicture {
	SpriteID image; ///< Its picture.
	PaletteID palette; ///< With the colour of the company on the flag.
	Point foot; ///< Where it stands, in the numbers of the viewport.
};

using ExcavationHandlePictures = std::array<ExcavationHandlePicture, static_cast<size_t>(ExcavationHandle::End)>;

ExcavationHandlePictures GetExcavationHandles();
ZoomLevel GetZoomOfHandles(ZoomLevel zoom);
ExcavationArea GetDraggedExcavation(ExcavationHandle handle, const ExcavationArea &before, int by_x, int by_y);
bool ClickExcavationHandle(const Viewport *vp, int x, int y);
bool DragExcavationHandle(bool put_back);
void CancelExcavationDrag();
StringID GetExcavationTooltipAt(const Viewport *vp, Point pt);

/**
 * A tool that is used on the land beside the excavation works there as if nobody looked below the ground. As long as this lasts, everything that asks for the view gets the surface.
 */
class SurfaceAction {
public:
	explicit SurfaceAction(bool beside);
	~SurfaceAction();
	SurfaceAction(const SurfaceAction &) = delete;
	SurfaceAction &operator=(const SurfaceAction &) = delete;

	static bool IsGoingOn();
	static void ViewChanges();

private:
	bool begun = false; ///< Whether this is the one that has begun it, and not one inside of another.
};

void ForgetExcavation();
int16_t GetLevelOfTool();

#endif /* EXCAVATION_GUI_H */

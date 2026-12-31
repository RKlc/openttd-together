/*
 * This file is part of OpenTTD.
 * OpenTTD is free software; you can redistribute it and/or modify it under the terms of the GNU General Public License as published by the Free Software Foundation, version 2.
 * OpenTTD is distributed in the hope that it will be useful, but WITHOUT ANY WARRANTY; without even the implied warranty of MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.
 * See the GNU General Public License for more details. You should have received a copy of the GNU General Public License along with OpenTTD. If not, see <https://www.gnu.org/licenses/old-licenses/gpl-2.0>.
 */

/** @file loading_pictures.h The sign of the loading screen, and the bar with the small train that shows how far something is. */

#ifndef LOADING_PICTURES_H
#define LOADING_PICTURES_H

#include "gfx_type.h"

#include <chrono>

/** A picture that does not come out of a graphics set. */
struct LoadingPicture {
	int width = 0;  ///< Its width in pixels.
	int height = 0; ///< Its height in pixels.
	std::vector<Colour> pixels{}; ///< Its pixels, row by row.
};

/** A part of a picture. It may begin and end within a pixel. */
struct PicturePart {
	double left;   ///< Its left edge.
	double top;    ///< Its upper edge.
	double width;  ///< Its width in pixels of the picture.
	double height; ///< Its height.
};

/** How a bar with a train looks and where it is. */
struct TrainBar {
	Rect bar;           ///< The bar. The train runs on its upper edge.
	int train;          ///< Height of the train in pixels.
	int line;           ///< Width of the line around the bar.
	uint progress;      ///< How much of the bar is filled, in thousandths.
	Colour ground;      ///< What is behind the picture.
	Colour frame;       ///< The line around the bar.
	Colour empty;       ///< The part of the bar that is not filled.
	bool steam = true;  ///< Whether there is smoke. A train that stands has none.
	const LoadingPicture *above = nullptr; ///< Something that lies above all of this, such as the mouse pointer.
	Point above_at{};   ///< Where that is.
};

static constexpr std::chrono::milliseconds TRAIN_INTERVAL{40}; ///< Time between two pictures of a train and its smoke.

/** Moves a train to where it has to be without a jump. */
class TrainMotion {
	double position = 0; ///< Where it is, in thousandths of its way.
	std::chrono::steady_clock::time_point last{}; ///< When it moved last.

public:
	uint MoveTo(uint progress);
};

bool HasLoadingTrain();
const LoadingPicture *GetLoadingSign(int width, int height);
void DrawLoadingPicture(const LoadingPicture &picture, int x, int y, Colour ground);

int GetTrainHeight(int width, int height);
int GetTrainBarHeadroom(int train);
Rect GetTrainBarArea(const TrainBar &b);
void DrawTrainBar(const DrawPixelInfo &dpi, const TrainBar &b);
LoadingPicture ScalePicture(const LoadingPicture &picture, int width, int height);
LoadingPicture ScalePicture(const LoadingPicture &picture, int width, int height, const PicturePart &part);

#endif /* LOADING_PICTURES_H */

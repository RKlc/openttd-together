/*
 * This file is part of OpenTTD.
 * OpenTTD is free software; you can redistribute it and/or modify it under the terms of the GNU General Public License as published by the Free Software Foundation, version 2.
 * OpenTTD is distributed in the hope that it will be useful, but WITHOUT ANY WARRANTY; without even the implied warranty of MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.
 * See the GNU General Public License for more details. You should have received a copy of the GNU General Public License along with OpenTTD. If not, see <https://www.gnu.org/licenses/old-licenses/gpl-2.0>.
 */

/** @file painted_face_drawing.h Draws the painted faces of the managers. */

#ifndef PAINTED_FACE_DRAWING_H
#define PAINTED_FACE_DRAWING_H

#include "gfx_type.h"
#include "painted_face.h"

/** The part of the canvas that a picture of a face shows. How high it is follows from the picture. */
struct FaceView {
	int left;  ///< Its left edge on the canvas.
	int top;   ///< Its upper edge.
	int width; ///< How much of the canvas it is wide.

	auto operator<=>(const FaceView &) const = default;
};

static constexpr FaceView WHOLE_FACE{0, 20, 560}; ///< Head and shoulders.
static constexpr int FACE_VIEW_WIDTH = 560; ///< Every picture of a face has these proportions ...
static constexpr int FACE_VIEW_HEIGHT = 720; ///< ... to look like a portrait.

/** A picture of a face, as it is shown somewhere. */
struct FacePicture {
	PaintedFace face;            ///< The face.
	Colours colour;              ///< The colour of the company, for the ground.
	int width;                   ///< Width of the picture in pixels.
	int height;                  ///< Height of the picture in pixels.
	FaceView view = WHOLE_FACE;  ///< What it shows.

	auto operator<=>(const FacePicture &) const = default;
};

bool ArePaintedFacesUsed();
bool IsFacePictureReady(const FacePicture &picture);
void MakeFacePicture(const FacePicture &picture, bool quickly = false);
void DrawFacePicture(const FacePicture &picture, int x, int y);
void DrawFaceGround(const Rect &r, Colours colour);
Rect GetFacePictureRect(const Rect &r);
void ForgetFacePictures();

#endif /* PAINTED_FACE_DRAWING_H */

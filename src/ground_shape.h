/*
 * This file is part of OpenTTD.
 * OpenTTD is free software; you can redistribute it and/or modify it under the terms of the GNU General Public License as published by the Free Software Foundation, version 2.
 * OpenTTD is distributed in the hope that it will be useful, but WITHOUT ANY WARRANTY; without even the implied warranty of MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.
 * See the GNU General Public License for more details. You should have received a copy of the GNU General Public License along with OpenTTD. If not, see <https://www.gnu.org/licenses/old-licenses/gpl-2.0>.
 */


/** @file ground_shape.h How a square of land with high and low corners lies on the screen, for painting large pictures on it. */

#ifndef GROUND_SHAPE_H
#define GROUND_SHAPE_H

#include "landscape.h"
#include "slope_func.h"
#include "zoom_type.h"

/** The first step at or behind a distance, and the first of all for one that is not positive. */
inline int GetFirstStep(int distance, int step)
{
	return distance <= 0 ? 0 : (distance + step - 1) / step;
}

/** The two planes of a square. All numbers are those of the viewport at the nearest zoom, and heights count from the lowest corner. */
class GroundShape {
public:
	static constexpr int LEVEL = TILE_HEIGHT * ZOOM_BASE; ///< How high a level is.
	static constexpr int HALF_WIDTH = 2 * TILE_SIZE * ZOOM_BASE; ///< Half the width of a square.
	static constexpr int HEIGHT = 2 * TILE_SIZE * ZOOM_BASE; ///< How high a flat square is.

	/** One half of the square. */
	struct Plane {
		int along_x = 0; ///< How much it rises from one side of the square to the other along x.
		int along_y = 0; ///< The same along y.
		int base = 0; ///< How high it would be at the top corner.
	};

	/** A place on the square. */
	struct Place {
		float down; ///< How far it is below the top corner, if the square were flat.
		float high; ///< How high it is.
		const Plane *plane; ///< The plane on which it lies.
	};

	/** The places of a square that one sees in one column of pixels. */
	class Column {
	public:
		Column(const GroundShape &shape, int aside) : shape(shape), aside(aside)
		{
			const int edge = std::abs(aside) / 2;
			this->upper = this->Cut(shape.fold_west_east || aside < 0 ? shape.planes[0] : shape.planes[1]);
			this->lower = shape.fold_west_east ? this->Cut(shape.planes[1]) : this->upper;
			this->fold = shape.fold_west_east ? HEIGHT / 2 - shape.west : INT_MIN;
			this->first = this->upper.GetRow(edge);
			this->last = this->lower.GetRow(HEIGHT - edge);
		}

		/** Get what one sees in a row, counted from where the top corner would be if it were the lowest. */
		Place Get(int row) const
		{
			const Half &half = row < this->fold ? this->upper : this->lower;
			const float down = (row + half.base) * half.stretch + .004f; // Never just below a whole number.
			return {down, down - row, half.plane};
		}

		/** How high is the square at a place? @param down How far it is below the top corner, if the square were flat. */
		float GetHeight(int down) const
		{
			const float row = this->lower.GetRow(down);
			return down - (row < this->fold ? this->upper.GetRow(down) : row);
		}

		float first; ///< The row in which the square begins.
		float last; ///< The row in which it ends.

	private:
		/** Where a plane meets this column. */
		struct Half {
			const Plane *plane;
			float base;
			float stretch;

			float GetRow(int down) const { return down / this->stretch - this->base; }
		};

		const GroundShape &shape;
		int aside;
		Half upper;
		Half lower;
		int fold;

		Half Cut(const Plane &plane) const
		{
			return {&plane, plane.base + float(plane.along_y - plane.along_x) * this->aside / (2 * HEIGHT), 1.f / (1.f - float(plane.along_x + plane.along_y) / HEIGHT)};
		}
	};

	explicit GroundShape(Slope slope)
	{
		auto height = [slope](Corner corner) { return GetSlopeZInCorner(slope, corner) * LEVEL; };
		const int north = height(Corner::N), east = height(Corner::E), south = height(Corner::S);
		this->west = height(Corner::W);
		this->fold_west_east = this->west == east && (this->west <= north || this->west <= south);
		this->flat = north == 0 && this->west == 0 && east == 0 && south == 0;
		if (this->fold_west_east) {
			this->planes = {{{this->west - north, east - north, north}, {south - east, south - this->west, this->west + east - south}}};
		} else {
			this->planes = {{{this->west - north, south - this->west, north}, {south - east, east - north, north}}};
		}
	}

	bool IsFlat() const { return this->flat; }
	Column GetColumn(int aside) const { return Column(*this, aside); }

	/** Is it bent along the line from the left to the right corner, and not along the one from the top to the bottom? */
	bool IsBentWestEast() const { return this->fold_west_east; }

	/** Get one of the two halves. */
	const Plane &GetPlane(int half) const { return this->planes[half]; }

	/** On which half of a square that is bent like this does a place lie? Both distances go from 0 at the top corner to 1. */
	static int GetHalfAt(float along_x, float along_y, bool bent_west_east) { return bent_west_east ? (along_x + along_y < 1 ? 0 : 1) : (along_y < along_x ? 0 : 1); }

	/** Get the shape for a picture of the base graphics, which has its 19 pictures of the land in the order of SlopeToSpriteOffset(). */
	static const GroundShape &Get(uint offset);

private:
	std::array<Plane, 2> planes; ///< The upper and the lower one if it is bent along the line from the left to the right corner, otherwise the left and the right one.
	int west; ///< How high the left corner is, and the right one too if it is bent along that line.
	bool fold_west_east; ///< How it is bent.
	bool flat; ///< Whether it is not bent at all, and level.
};

#endif /* GROUND_SHAPE_H */

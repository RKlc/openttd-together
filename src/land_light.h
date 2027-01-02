/*
 * This file is part of OpenTTD.
 * OpenTTD is free software; you can redistribute it and/or modify it under the terms of the GNU General Public License as published by the Free Software Foundation, version 2.
 * OpenTTD is distributed in the hope that it will be useful, but WITHOUT ANY WARRANTY; without even the implied warranty of MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.
 * See the GNU General Public License for more details. You should have received a copy of the GNU General Public License along with OpenTTD. If not, see <https://www.gnu.org/licenses/old-licenses/gpl-2.0>.
 */

/** @file land_light.h The light on the hills of the painted land. */

#ifndef LAND_LIGHT_H
#define LAND_LIGHT_H

#include <array>
#include <memory>
#include <vector>

/** How high the corners of a square and of its eight neighbours are, in levels: row by row along x. The corners of the square itself are the four in the middle. */
using HeightsAround = std::array<std::array<int, 4>, 4>;

HeightsAround GetHeightsAround(int x, int y);

/**
 * The light on a square, where 1 is that of flat land. At every place it is that of the slopes around, so that hills are round. A part of it is mixed over a very short way only, and the upper edge
 * of a slope is a little brighter and its foot a little darker: by that one sees where a level ends.
 */
class LandLight {
public:
	static constexpr int STEPS = 16; ///< In how many steps a square is divided along each axis, when one is near. Between them the light goes over evenly.

	/** The light at a point. On snow one sees every shadow at once, so the slopes are not as clear there. */
	struct Point {
		float green; ///< On every other ground.
		float white; ///< On snow.
	};

	/** The light of flat land. */
	LandLight() = default;
	LandLight(const HeightsAround &heights, uint zoom);
	LandLight(const LandLight &) = delete;
	LandLight &operator=(const LandLight &) = delete;

	/** Is all land around flat? Then the light is the same everywhere. */
	bool IsEven() const { return this->points == nullptr; }

	/**
	 * Get the light at a place. Only if it is not the same everywhere.
	 * @param u How far along x it lies, from 0 to 1.
	 * @param v The same along y.
	 * @param white Whether snow lies there.
	 */
	float Get(float u, float v, bool white) const
	{
		const float s = Inside(u) * this->steps, t = Inside(v) * this->steps;
		const int a = static_cast<int>(s), b = static_cast<int>(t);
		const float fs = s - a, ft = t - b;
		const Point *row = this->points + a * (this->steps + 1) + b, *next = row + this->steps + 1;
		auto mix = [&](float Point::*part) { return (row[0].*part * (1 - ft) + row[1].*part * ft) * (1 - fs) + (next[0].*part * (1 - ft) + next[1].*part * ft) * fs; };
		return white ? mix(&Point::white) : mix(&Point::green);
	}

private:
	static constexpr int SIZES = 4; ///< From far away the steps are fewer: each size has half as many as the one before.

	int steps = 0; ///< In how many steps this square is divided.
	const Point *points = nullptr; ///< Row by row along x, or nothing for flat land.
	std::shared_ptr<const std::vector<Point>> kept; ///< Where they lie.

	static float Inside(float part) { return part < 0 ? 0 : part > .9999f ? .9999f : part; }
};

float GetMeanLight(const HeightsAround &heights, bool white);

#endif /* LAND_LIGHT_H */

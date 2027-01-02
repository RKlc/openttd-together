/*
 * This file is part of OpenTTD.
 * OpenTTD is free software; you can redistribute it and/or modify it under the terms of the GNU General Public License as published by the Free Software Foundation, version 2.
 * OpenTTD is distributed in the hope that it will be useful, but WITHOUT ANY WARRANTY; without even the implied warranty of MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.
 * See the GNU General Public License for more details. You should have received a copy of the GNU General Public License along with OpenTTD. If not, see <https://www.gnu.org/licenses/old-licenses/gpl-2.0>.
 */

/** @file land_light.cpp Works out the light on the hills of the painted land. */

#include "stdafx.h"

#include <cmath>
#include <mutex>

#include "land_light.h"
#include "ground_shape.h"
#include "map_func.h"
#include "tile_map.h"

#include "safeguards.h"

static constexpr int LEVEL = GroundShape::LEVEL;    ///< How high a level is in the viewport.
static constexpr int POINTS = LandLight::STEPS + 1; ///< At how many points along each axis of a square the light is known at most.
static constexpr int SQUARES = 9;                   ///< A square and its neighbours.
static constexpr int MIDDLE = 4;                    ///< The square itself among them.

static constexpr float CLOSE = .14f;                ///< How far around a place the slopes are mixed for the clear part, in parts of a square.
static constexpr float WIDE = .72f;                 ///< The same for the round hill.
static constexpr float EDGE = .22f;                 ///< The same for the height, by which the edges are found.
static constexpr float CONTRAST_CLOSE = .405f;      ///< How strong the clear part is.
static constexpr float ON_SNOW = .16f;              ///< How much of it is left on snow.
static constexpr float CONTRAST_WIDE = .497f;       ///< How strong the light on the round hill is.
static constexpr float CONTRAST_EDGE = .04f;        ///< How much brighter the upper edge of a slope is.
static constexpr float LIGHT_X = .20f, LIGHT_Y = -.24f; ///< How much brighter a slope is that rises by a level along x, and along y. The light comes from the right.

/** How much one half of a square has to say at a place. */
struct Share {
	float close = 0;    ///< For the clear part.
	float wide = 0;     ///< For the round hill.
	float height = 0;   ///< For the mean height around the place.
	float height_x = 0; ///< The same, multiplied with the distance from the top corner of the square along x.
	float height_y = 0; ///< The same along y.
};

/** The shares at one place: of each square, for both ways in which it can be bent, and of its two halves. */
using SharesAtPlace = std::array<std::array<std::array<Share, 2>, 2>, SQUARES>;
using Shares = std::array<std::array<SharesAtPlace, POINTS>, POINTS>;

/** Get how much the halves of all squares around have to say at each point of a square. */
static const Shares &GetShares()
{
	static const std::unique_ptr<const Shares> all_shares = [] {
		static constexpr int N = 8; // So many samples to each side.
		auto shares = std::make_unique<Shares>();
		for (int a = 0; a < POINTS; a++) for (int b = 0; b < POINTS; b++) {
			SharesAtPlace &here = (*shares)[a][b];
			float all = 0;
			for (int i = -N; i <= N; i++) for (int j = -N; j <= N; j++) {
				const float weight = std::exp(-(i * i + j * j) / (.5f * N * N));
				all += weight;
				auto each_half = [&](float reach, auto add) {
					const float u = float(a) / LandLight::STEPS + i * reach / N + .0007f, v = float(b) / LandLight::STEPS + j * reach / N + .0003f; // Never right on an edge.
					const int x = Clamp(int(std::floor(u)) + 1, 0, 2), y = Clamp(int(std::floor(v)) + 1, 0, 2);
					const float in_x = u - (x - 1), in_y = v - (y - 1);
					for (bool west_east : {false, true}) add(here[x * 3 + y][west_east][GroundShape::GetHalfAt(in_x, in_y, west_east)], in_x, in_y);
				};
				each_half(CLOSE, [&](Share &share, float, float) { share.close += weight; });
				each_half(WIDE, [&](Share &share, float, float) { share.wide += weight; });
				each_half(EDGE, [&](Share &share, float in_x, float in_y) { share.height += weight; share.height_x += weight * in_x; share.height_y += weight * in_y; });
			}
			for (auto &square : here) for (auto &way : square) for (Share &share : way) {
				for (float *part : {&share.close, &share.wide, &share.height, &share.height_x, &share.height_y}) *part /= all;
			}
		}
		return shares;
	}();
	return *all_shares;
}

/**
 * Work out the light for some heights.
 * @param heights How high the land is.
 * @param steps In how many steps the square is divided.
 * @param[out] points The light at each of them.
 */
static void WorkOutLight(const HeightsAround &heights, int steps, LandLight::Point *points)
{
	const Shares &shares = GetShares();

	struct Square {
		std::array<GroundShape::Plane, 2> planes; ///< Their heights count from the same level for all squares.
		std::array<float, 2> light; ///< How much brighter each half is than flat land.
		bool west_east; ///< How it is bent.
	};
	std::array<Square, SQUARES> squares;
	for (int x = 0; x < 3; x++) for (int y = 0; y < 3; y++) {
		const int north = heights[x][y], west = heights[x + 1][y], east = heights[x][y + 1], south = heights[x + 1][y + 1];
		const int lowest = std::min({north, west, east, south});
		Slope slope = SLOPE_FLAT;
		if (north > lowest) slope |= SLOPE_N;
		if (west > lowest) slope |= SLOPE_W;
		if (east > lowest) slope |= SLOPE_E;
		if (south > lowest) slope |= SLOPE_S;
		if (std::max({north, west, east, south}) > lowest + 1) slope |= SLOPE_STEEP;
		const GroundShape &shape = GroundShape::Get(SlopeToSpriteOffset(slope));
		Square &square = squares[x * 3 + y];
		square.west_east = shape.IsBentWestEast();
		for (int half : {0, 1}) {
			square.planes[half] = shape.GetPlane(half);
			square.planes[half].base += (lowest - heights[1][1]) * LEVEL;
			square.light[half] = (LIGHT_X * square.planes[half].along_x + LIGHT_Y * square.planes[half].along_y) / LEVEL;
		}
	}

	const int every = LandLight::STEPS / steps;
	for (int a = 0; a < POINTS; a += every) for (int b = 0; b < POINTS; b += every) {
		float close = 0, wide = 0, mean = 0;
		for (int i = 0; i < SQUARES; i++) {
			const Square &square = squares[i];
			for (int half : {0, 1}) {
				const Share &share = shares[a][b][i][square.west_east][half];
				const GroundShape::Plane &plane = square.planes[half];
				close += share.close * square.light[half];
				wide += share.wide * square.light[half];
				mean += share.height * plane.base + share.height_x * plane.along_x + share.height_y * plane.along_y;
			}
		}
		const float u = float(a) / LandLight::STEPS, v = float(b) / LandLight::STEPS;
		const GroundShape::Plane &plane = squares[MIDDLE].planes[GroundShape::GetHalfAt(u, v, squares[MIDDLE].west_east)];
		const float above = (plane.base + plane.along_x * u + plane.along_y * v - mean) / LEVEL / (.16f * EDGE); // How far it rises above what lies around it.
		const float round = 1 + CONTRAST_WIDE * wide + CONTRAST_EDGE * Clamp(above, -1.6f, 1.6f), clear = CONTRAST_CLOSE * close;
		*points++ = {round + clear, round + ON_SNOW * clear};
	}
}

/** See how high the land around a square is. At the edge of the map it goes on as it ends. */
HeightsAround GetHeightsAround(int x, int y)
{
	HeightsAround heights;
	for (int a = 0; a < 4; a++) for (int b = 0; b < 4; b++) {
		heights[a][b] = TileHeight(TileXY(Clamp(x + a - 1, 0, int(Map::MaxX())), Clamp(y + b - 1, 0, int(Map::MaxY()))));
	}
	return heights;
}

/**
 * Get the light for some heights. The same shapes of land come again and again, so what was worked out for them is kept for a while. Several threads may ask at the same time.
 * @param heights How high the land is.
 * @param zoom How far away one is. From far away a square has few pixels.
 */
LandLight::LandLight(const HeightsAround &heights, uint zoom)
{
	/* From a corner to the next one the land rises or falls by one level at most, so none of these corners is farther than four levels from the first one of the square. */
	uint64_t key = 0;
	bool even = true;
	for (const auto &row : heights) for (int height : row) {
		const int above = height - heights[1][1];
		even &= above == 0;
		key = key << 4 | static_cast<uint64_t>(Clamp(above, -7, 7) + 8);
	}
	if (even) return;

	const uint halved = Clamp<int>(static_cast<int>(zoom) - 2, 0, SIZES - 1);
	this->steps = STEPS >> halved;

	struct Slot {
		uint64_t key = 0;
		std::shared_ptr<const std::vector<Point>> points;
	};
	static std::array<std::array<Slot, 4096>, SIZES> all_slots;
	static std::array<std::mutex, 64> locks;
	const uint64_t number = (key ^ (key >> 29)) * 0x9E3779B97F4A7C15u >> 52;
	Slot &slot = all_slots[halved][number];
	std::mutex &lock = locks[number % locks.size()];
	{
		std::lock_guard guard(lock);
		if (slot.key == key) this->kept = slot.points;
	}
	if (this->kept == nullptr) {
		auto points = std::make_shared<std::vector<Point>>(size_t(this->steps + 1) * (this->steps + 1));
		WorkOutLight(heights, this->steps, points->data());
		this->kept = std::move(points);
		std::lock_guard guard(lock);
		slot = {key, this->kept};
	}
	this->points = this->kept->data();
}

/**
 * Get the light on a square as a whole, for the view from so far away that it is a single pixel or less. That is quick, for only how much each square rises on the whole counts then.
 * @param heights How high the land is.
 * @param white Whether snow lies there.
 */
float GetMeanLight(const HeightsAround &heights, bool white)
{
	/** How much the squares around have to say on the whole. */
	struct MeanShares { std::array<float, SQUARES> close{}, wide{}; };
	static const MeanShares means = [] {
		MeanShares means;
		const Shares &shares = GetShares();
		for (int a = 0; a < POINTS; a++) for (int b = 0; b < POINTS; b++) for (int i = 0; i < SQUARES; i++) for (int half : {0, 1}) {
			const float weight = (a % LandLight::STEPS == 0 ? .5f : 1.f) * (b % LandLight::STEPS == 0 ? .5f : 1.f) / (LandLight::STEPS * LandLight::STEPS);
			means.close[i] += weight * shares[a][b][i][0][half].close;
			means.wide[i] += weight * shares[a][b][i][0][half].wide;
		}
		return means;
	}();

	float light = 1;
	for (int x = 0; x < 3; x++) for (int y = 0; y < 3; y++) {
		const int north = heights[x][y], west = heights[x + 1][y], east = heights[x][y + 1], south = heights[x + 1][y + 1];
		const int along_x = west + south - north - east, along_y = east + south - north - west; // Twice as much as it rises.
		if (along_x == 0 && along_y == 0) continue;
		light += (LIGHT_X * along_x + LIGHT_Y * along_y) / 2 * (CONTRAST_WIDE * means.wide[x * 3 + y] + (white ? ON_SNOW : 1.f) * CONTRAST_CLOSE * means.close[x * 3 + y]);
	}
	return light;
}

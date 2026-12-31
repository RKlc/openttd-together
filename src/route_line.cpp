/*
 * This file is part of OpenTTD.
 * OpenTTD is free software; you can redistribute it and/or modify it under the terms of the GNU General Public License as published by the Free Software Foundation, version 2.
 * OpenTTD is distributed in the hope that it will be useful, but WITHOUT ANY WARRANTY; without even the implied warranty of MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.
 * See the GNU General Public License for more details. You should have received a copy of the GNU General Public License along with OpenTTD. If not, see <https://www.gnu.org/licenses/old-licenses/gpl-2.0>.
 */

/** @file route_line.cpp The lines between the stops of a vehicle on the map. */

#include "stdafx.h"
#include "route_line.h"
#include "blitter/factory.hpp"
#include "zoom_func.h"

#include <cmath>

#include "safeguards.h"

/**
 * Get how far the middle of an arc lies beside the straight line from stop to stop.
 * @param length The length of the straight line, in the pixels of the nearest zoom.
 * @return The height of the arc.
 */
static float GetRouteArcHeight(float length)
{
	static constexpr float HEIGHT = 0.12f; // Of a short arc, as a part of its length.
	static constexpr float LONG_WAY = 6000.0f * ZOOM_BASE; // Here an arc is only half as high as a short one would be, so that long ones do not go too far out of their way.

	return length * HEIGHT / (1.0f + length / LONG_WAY);
}

/**
 * Does an arc come near a part of the map? This is found out without its points, for a vehicle can have hundreds of stops, and most of its way is out of sight.
 * @param from The one stop, in the pixels of the nearest zoom.
 * @param to The next one.
 * @param zoom How near the map is.
 * @param part The part of the map, in the pixels of this zoom.
 * @return \c false if nothing of the arc can be seen there. Of one that only comes near it may say \c true.
 */
bool IsRouteArcNear(Point from, Point to, ZoomLevel zoom, const Rect &part)
{
	const float scale = static_cast<float>(ScaleByZoom(1, zoom));
	const float reach = GetRouteArcHeight(std::hypot(static_cast<float>(to.x - from.x), static_cast<float>(to.y - from.y))) / scale + ROUTE_LINE_MARGIN;
	return std::max(from.x, to.x) / scale + reach >= part.left && std::min(from.x, to.x) / scale - reach <= part.right &&
			std::max(from.y, to.y) / scale + reach >= part.top && std::min(from.y, to.y) / scale - reach <= part.bottom;
}

/**
 * Get one point of the arc from one stop of a vehicle to the next one. It bends to the left of its direction.
 * @param from The one stop, in the pixels of the nearest zoom.
 * @param to The next one.
 * @param zoom How near the map is.
 * @param hop How much higher the arc is than the way of a vehicle.
 * @param t How far along the arc, from 0 to 1.
 * @return The point, in the pixels of this zoom.
 */
RoutePoint GetRouteArcPoint(Point from, Point to, ZoomLevel zoom, float hop, float t)
{
	const float scale = static_cast<float>(ScaleByZoom(1, zoom));
	const float dx = static_cast<float>(to.x - from.x);
	const float dy = static_cast<float>(to.y - from.y);
	const float length = std::hypot(dx, dy);
	const float h = length < 1.0f ? 0.0f : 4.0f * t * (1.0f - t) * GetRouteArcHeight(length) * hop / length;
	return {(from.x + dx * t + dy * h) / scale, (from.y + dy * t - dx * h) / scale};
}

/**
 * Get the arc from one stop of a vehicle to the next one. It bends to the left of its direction, so the way there and the way back are two lines.
 * Its shape is the same in every zoom.
 * @param from The one stop, in the pixels of the nearest zoom.
 * @param to The next one.
 * @param zoom How near the map is.
 * @param hop How much higher it is than the way of a vehicle.
 * @return Points on the arc, in the pixels of this zoom. They are close enough to each other for straight pieces between them. If both stops are the same place, there is only one.
 */
std::vector<RoutePoint> GetRouteArc(Point from, Point to, ZoomLevel zoom, float hop)
{
	static constexpr float PIECE = 7.0f; // Length of the pieces in pixels, as long as there are not too many of them.

	const float scale = static_cast<float>(ScaleByZoom(1, zoom));
	const float length = std::hypot(static_cast<float>(to.x - from.x), static_cast<float>(to.y - from.y));
	if (length < 1.0f) return {{from.x / scale, from.y / scale}};

	const int pieces = std::clamp(static_cast<int>(length / scale / PIECE), 8, 160);

	std::vector<RoutePoint> points;
	points.reserve(pieces + 1);
	for (int i = 0; i <= pieces; i++) points.push_back(GetRouteArcPoint(from, to, zoom, hop, static_cast<float>(i) / pieces));
	return points;
}

/**
 * Draw a line from point to point, with smooth edges. This can be done by several threads at once, for different parts of a view.
 * @param dpi The part of a view that is drawn now.
 * @param points The points.
 * @param width The width of the line in pixels.
 * @param colour The colour.
 * @param dash The length of a dash and of the gap after it in pixels, or 0 for a line without gaps.
 */
void DrawRouteLine(const DrawPixelInfo &dpi, std::span<const RoutePoint> points, float width, Colour colour, int dash)
{
	static constexpr int ROWS = 8; // So many rows are drawn at a time, so that a large view needs no large mask.
	static constexpr int BLOCK = 16; // The mask is looked at in blocks of so many columns. Most of them have nothing of a long line.

	const float half = width / 2.0f;
	const float reach = half + 1.0f;

	/* What of the line can be seen here, counted from the corner of this part. */
	struct Piece {
		float x0, y0, x1, y1;
	};
	std::vector<Piece> pieces;
	auto is_near = [&](float x0, float y0, float x1, float y1) {
		return std::max(x0, x1) + reach >= 0.0f && std::min(x0, x1) - reach <= dpi.width && std::max(y0, y1) + reach >= 0.0f && std::min(y0, y1) - reach <= dpi.height;
	};
	float done = 0.0f; // How far the line has come, for the dashes.
	for (size_t i = 1; i < points.size(); i++) {
		const float x0 = points[i - 1].x - dpi.left;
		const float y0 = points[i - 1].y - dpi.top;
		const float dx = points[i].x - points[i - 1].x;
		const float dy = points[i].y - points[i - 1].y;
		const bool seen = is_near(x0, y0, x0 + dx, y0 + dy);
		if (dash <= 0) {
			if (seen) pieces.push_back({x0, y0, x0 + dx, y0 + dy});
			continue;
		}
		const float length = std::hypot(dx, dy);
		for (float at = 0.0f; seen && at < length;) {
			const float in_pattern = std::fmod(done + at, 2.0f * dash);
			const float end = std::min(length, at + (in_pattern < dash ? dash : 2 * dash) - in_pattern);
			const Piece piece{x0 + dx * at / length, y0 + dy * at / length, x0 + dx * end / length, y0 + dy * end / length};
			if (in_pattern < dash && is_near(piece.x0, piece.y0, piece.x1, piece.y1)) pieces.push_back(piece);
			at = std::max(end, at + 0.01f);
		}
		done += length;
	}
	if (pieces.empty()) return;

	Blitter *blitter = BlitterFactory::GetCurrentBlitter();
	static thread_local std::vector<uint8_t> coverage; // It is always left empty.
	if (coverage.size() < static_cast<size_t>(dpi.width) * ROWS) coverage.resize(static_cast<size_t>(dpi.width) * ROWS);
	std::vector<uint8_t> touched(dpi.width / BLOCK + 1);
	for (int top = 0; top < dpi.height; top += ROWS) {
		const int rows = std::min(ROWS, dpi.height - top);
		/* All pieces go into one mask first, so that nothing is drawn twice where they meet. */
		for (const Piece &piece : pieces) {
			const float dx = piece.x1 - piece.x0;
			const float dy = piece.y1 - piece.y0;
			const float y0 = piece.y0 - top;
			const float length2 = dx * dx + dy * dy;
			const int first = std::max(0, static_cast<int>(std::floor(std::min(y0, y0 + dy) - reach)));
			const int last = std::min(rows - 1, static_cast<int>(std::ceil(std::max(y0, y0 + dy) + reach)));
			if (first > last) continue;
			for (int y = first; y <= last; y++) {
				/* The part of the piece that can be near this row. */
				float from = 0.0f;
				float to = 1.0f;
				if (std::abs(dy) > 0.001f) {
					from = std::clamp((y - reach - y0) / dy, 0.0f, 1.0f);
					to = std::clamp((y + reach - y0) / dy, 0.0f, 1.0f);
				}
				const float x_from = piece.x0 + dx * from;
				const float x_to = piece.x0 + dx * to;
				const int x_first = std::max(0, static_cast<int>(std::floor(std::min(x_from, x_to) - reach)));
				const int x_last = std::min(dpi.width - 1, static_cast<int>(std::ceil(std::max(x_from, x_to) + reach)));
				for (int block = x_first / BLOCK; block <= x_last / BLOCK; block++) touched[block] = 1;
				for (int x = x_first; x <= x_last; x++) {
					const float t = length2 > 0.0f ? std::clamp(((x - piece.x0) * dx + (y - y0) * dy) / length2, 0.0f, 1.0f) : 0.0f;
					const float away_x = x - piece.x0 - t * dx;
					const float away_y = y - y0 - t * dy;
					const float distance2 = away_x * away_x + away_y * away_y;
					if (distance2 >= (half + 0.5f) * (half + 0.5f)) continue;
					const uint8_t covered = static_cast<uint8_t>(std::min(half + 0.5f - std::sqrt(distance2), 1.0f) * 0xFF);
					uint8_t &c = coverage[static_cast<size_t>(y) * dpi.width + x];
					c = std::max(c, covered);
				}
			}
		}
		for (size_t block = 0; block < touched.size(); block++) {
			if (touched[block] == 0) continue;
			const size_t first = block;
			for (; block < touched.size() && touched[block] != 0; block++) touched[block] = 0;
			const int left = static_cast<int>(first) * BLOCK;
			const int width = std::min(static_cast<int>(block) * BLOCK, dpi.width) - left;
			blitter->BlendRect(blitter->MoveTo(dpi.dst_ptr, left, top), width, rows, colour, coverage.data() + left, dpi.width);
			for (int y = 0; y < rows; y++) std::fill_n(coverage.data() + static_cast<size_t>(y) * dpi.width + left, width, 0);
		}
	}
}

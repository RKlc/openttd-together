/*
 * This file is part of OpenTTD.
 * OpenTTD is free software; you can redistribute it and/or modify it under the terms of the GNU General Public License as published by the Free Software Foundation, version 2.
 * OpenTTD is distributed in the hope that it will be useful, but WITHOUT ANY WARRANTY; without even the implied warranty of MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.
 * See the GNU General Public License for more details. You should have received a copy of the GNU General Public License along with OpenTTD. If not, see <https://www.gnu.org/licenses/gpl-2.0>.
 */

/** @file route_line.cpp Tests for the lines between the stops of a vehicle. */

#include "../stdafx.h"

#include "../3rdparty/catch2/catch.hpp"

#include "../blitter/factory.hpp"
#include "../core/backup_type.hpp"
#include "../gfx_func.h"
#include "../route_line.h"
#include "../zoom_func.h"
#include "mock_environment.h"

#include <cmath>

#include "../safeguards.h"

static constexpr Point HERE{4000, 9000};

/**
 * Get how far the middle of an arc lies beside the straight line.
 * @param arc The arc.
 * @return The distance.
 */
static float GetArcHeight(const std::vector<RoutePoint> &arc)
{
	const RoutePoint &middle = arc[arc.size() / 2];
	const float dx = arc.back().x - arc.front().x;
	const float dy = arc.back().y - arc.front().y;
	return std::abs(dx * (middle.y - arc.front().y) - dy * (middle.x - arc.front().x)) / std::hypot(dx, dy);
}

TEST_CASE("Lines between stops - an arc goes from stop to stop and looks the same in every zoom")
{
	const Point there = GENERATE(Point{4900, 9000}, Point{4000, 5000}, Point{90000, 60000}, Point{3000, 9100});
	const auto nearest = GetRouteArc(HERE, there, ZoomLevel::Min);
	for (int zoom = to_underlying(ZoomLevel::Min); zoom <= to_underlying(ZoomLevel::Max); zoom++) {
		INFO(zoom);
		const ZoomLevel level = static_cast<ZoomLevel>(zoom);
		const float scale = static_cast<float>(ScaleByZoom(1, level));
		const auto arc = GetRouteArc(HERE, there, level);
		REQUIRE(arc.size() >= 9);
		CHECK(std::abs(arc.front().x * scale - HERE.x) < 0.1f);
		CHECK(std::abs(arc.front().y * scale - HERE.y) < 0.1f);
		CHECK(std::abs(arc.back().x * scale - there.x) < 0.1f);
		CHECK(std::abs(arc.back().y * scale - there.y) < 0.1f);
		CHECK(GetArcHeight(arc) * scale > 0.97f * GetArcHeight(nearest));
		CHECK(GetArcHeight(arc) * scale < 1.03f * GetArcHeight(nearest));
	}
}

TEST_CASE("Lines between stops - the way back lies on the other side of the way there")
{
	const Point there{4900, 8700};
	const auto a = GetRouteArc(HERE, there, ZoomLevel::Min);
	const auto b = GetRouteArc(there, HERE, ZoomLevel::Min);
	REQUIRE(a.size() == b.size());
	for (size_t i = 0; i < a.size(); i++) {
		const RoutePoint &back = b[b.size() - 1 - i];
		const float t = static_cast<float>(i) / (a.size() - 1);
		CHECK(std::abs((a[i].x + back.x) / 2 - (HERE.x + (there.x - HERE.x) * t)) < 0.01f);
		CHECK(std::abs((a[i].y + back.y) / 2 - (HERE.y + (there.y - HERE.y) * t)) < 0.01f);
	}

	/* To the right it goes above the straight line, for up is on the left there. */
	const auto right = GetRouteArc(HERE, {5000, 9000}, ZoomLevel::Min);
	CHECK(right[right.size() / 2].y < 8900.0f);
}

TEST_CASE("Lines between stops - the longer the way, the higher the arc, but a long one is flatter")
{
	float height = 0.0f;
	float share = 1.0f;
	for (int length = 500; length < 2000000; length *= 2) {
		INFO(length);
		const float next = GetArcHeight(GetRouteArc({0, 0}, {length, 0}, ZoomLevel::Min));
		CHECK(next > height);
		CHECK(next / length < share);
		height = next;
		share = next / length;
	}
	CHECK(GetRouteArc(HERE, HERE, ZoomLevel::Min).size() == 1);
}

TEST_CASE("Lines between stops - an arc is only out of sight where nothing of it is")
{
	const Point there = GENERATE(as<Point>{}, Point{4900, 9000}, Point{4000, 5000}, Point{90000, 60000}, Point{3000, 9100}, HERE);
	const ZoomLevel zoom = GENERATE(as<ZoomLevel>{}, ZoomLevel::Min, ZoomLevel::Normal, ZoomLevel::Max);
	const float scale = static_cast<float>(ScaleByZoom(1, zoom));
	const auto arc = GetRouteArc(HERE, there, zoom);

	/* Small parts of the map all around it, each with a corner or an edge near the line. */
	size_t out_of_sight = 0;
	size_t wrong = 0;
	for (float share = -1.0f; share <= 2.0f; share += 0.05f) {
		for (float beside = -1.0f; beside <= 1.0f; beside += 0.05f) {
			const float dx = there.x - HERE.x + 1.0f;
			const float dy = there.y - HERE.y + 1.0f;
			const int left = static_cast<int>((HERE.x + dx * share + dy * beside) / scale);
			const int top = static_cast<int>((HERE.y + dy * share - dx * beside) / scale);
			const Rect part{left, top, left + 16, top + 16};
			if (IsRouteArcNear(HERE, there, zoom, part)) continue;
			out_of_sight++;
			wrong += std::ranges::count_if(arc, [&](const RoutePoint &point) { return point.x + 3 >= part.left && point.x - 3 <= part.right && point.y + 3 >= part.top && point.y - 3 <= part.bottom; });
		}
	}
	CHECK(wrong == 0);
	/* A way of a few pixels is seen nearly everywhere here. */
	if (std::hypot(there.x - HERE.x, there.y - HERE.y) / scale > 100.0f) CHECK(out_of_sight > 100);
}

/** A picture that lines can be drawn into. */
class RouteLinePicture {
	static constexpr int WIDTH = 230;
	static constexpr int HEIGHT = 150;

	[[maybe_unused]] MockEnvironment &mock = MockEnvironment::Instance();
	std::string blitter{BlitterFactory::GetCurrentBlitter()->GetName()};
	AutoRestoreBackup<int> pitch{_screen.pitch, WIDTH};

public:
	std::vector<uint32_t> pixels = std::vector<uint32_t>(static_cast<size_t>(WIDTH) * HEIGHT, 0xFF336699);

	RouteLinePicture() { REQUIRE(BlitterFactory::SelectBlitter("32bpp-simple") != nullptr); }
	~RouteLinePicture() { BlitterFactory::SelectBlitter(blitter); }

	/** Draw a line, one part of the picture after the other. */
	void Draw(std::span<const RoutePoint> points, int dash, int part_width = WIDTH, int part_height = HEIGHT)
	{
		for (int top = 0; top < HEIGHT; top += part_height) {
			for (int left = 0; left < WIDTH; left += part_width) {
				DrawPixelInfo dpi{};
				dpi.dst_ptr = &pixels[static_cast<size_t>(top) * WIDTH + left];
				dpi.left = 1000 + left;
				dpi.top = 2000 + top;
				dpi.width = std::min(part_width, WIDTH - left);
				dpi.height = std::min(part_height, HEIGHT - top);
				dpi.pitch = WIDTH;
				DrawRouteLine(dpi, points, 3.4f, Colour{0, 0, 0}, dash);
				DrawRouteLine(dpi, points, 1.5f, Colour{255, 230, 0}, dash);
			}
		}
	}

	size_t CountPlain() const { return std::ranges::count(this->pixels, 0xFF336699); }
	bool HasYellow() const { return std::ranges::find(this->pixels, 0xFFFFE600) != this->pixels.end(); }
};

TEST_CASE("Lines between stops - a view that is drawn in parts has no seams")
{
	const auto arc = GetRouteArc({1010 * 4, 2120 * 4}, {1215 * 4, 2060 * 4}, ZoomLevel::Normal);
	const int dash = GENERATE(0, 10);
	RouteLinePicture whole;
	whole.Draw(arc, dash);
	CHECK(whole.HasYellow());
	CHECK(whole.CountPlain() > whole.pixels.size() * 9 / 10);
	CHECK(whole.CountPlain() < whole.pixels.size() - (dash == 0 ? 600 : 300));

	RouteLinePicture parts;
	parts.Draw(arc, dash, 37, 41);
	CHECK(parts.pixels == whole.pixels);
}

TEST_CASE("Lines between stops - nothing is drawn beside the view")
{
	RouteLinePicture picture;
	const std::vector<RoutePoint> above{{900, 1900}, {1300, 1990}};
	const std::vector<RoutePoint> single{{1100, 2100}};
	picture.Draw(above, 0);
	picture.Draw(single, 0);
	picture.Draw({}, 0);
	CHECK(picture.CountPlain() == picture.pixels.size());
}

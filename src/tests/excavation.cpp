/*
 * This file is part of OpenTTD.
 * OpenTTD is free software; you can redistribute it and/or modify it under the terms of the GNU General Public License as published by the Free Software Foundation, version 2.
 * OpenTTD is distributed in the hope that it will be useful, but WITHOUT ANY WARRANTY; without even the implied warranty of MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.
 * See the GNU General Public License for more details. You should have received a copy of the GNU General Public License along with OpenTTD. If not, see <https://www.gnu.org/licenses/old-licenses/gpl-2.0>.
 */

/** @file excavation.cpp Tests for the view below the ground as an excavation: which land is opened, its handles, and the shapes and pictures with which it is painted. */

#include "../stdafx.h"

#include "../3rdparty/catch2/catch.hpp"

#include "../core/backup_type.hpp"
#include "../core/random_func.hpp"
#include "../excavation.h"
#include "../excavation_gui.h"
#include "../ground_shape.h"
#include "../landscape.h"
#include "../large_picture.h"
#include "../map_func.h"
#include "../object_base.h"
#include "../object_map.h"
#include "../settings_type.h"
#include "../slope_func.h"
#include "../tilehighlight_func.h"
#include "../underground_rail.h"
#include "../viewport_func.h"
#include "../viewport_type.h"
#include "../zoom_func.h"

#ifdef WITH_ZLIB
#include <zlib.h>
#endif

#include "../safeguards.h"

/** Flat land, eight levels high, and somebody who looks at the level four below it. */
class ExcavationFixture {
protected:
	static constexpr int LAND = 8;
	static constexpr int LEVEL = 4;
	AutoRestoreBackup<bool> view{_underground_rail_view, true};
	AutoRestoreBackup<int> level{_rail_slice_level, LEVEL};
	AutoRestoreBackup<Excavation> excavation{_excavation, Excavation{}};
	AutoRestoreBackup<uint8_t> size{_settings_client.gui.excavation_size, uint8_t{24}};
	AutoRestoreBackup<uint8_t> smallest{_settings_client.gui.excavation_smallest, uint8_t{12}};
	AutoRestoreBackup<uint8_t> largest{_settings_client.gui.excavation_largest, uint8_t{48}};
	AutoRestoreBackup<uint8_t> growth{_settings_client.gui.excavation_growth, uint8_t{0}};
	AutoRestoreBackup<uint8_t> height_limit{_settings_game.construction.map_height_limit, uint8_t{30}};

	ExcavationFixture()
	{
		AllocateMap(128, 128);
		for (TileIndex tile(0); tile < Map::Size(); ++tile) SetTileHeight(tile, LAND);
		_excavation.open = true;
		_excavation.level = LEVEL;
	}

	~ExcavationFixture()
	{
		_buried_tracks.clear();
		_object_pool.CleanPool();
		DeallocateMap();
	}

	/** Build something that no edge may cut. */
	void Build(int x, int y, int w, int h)
	{
		const TileArea area(TileXY(x, y), w, h);
		Object *o = Object::Create(ObjectType{1}, nullptr, area, CalTime::Date{}, uint8_t{0});
		for (TileIndex tile : area) MakeObject(tile, OWNER_NONE, o->index, WaterClass::Invalid, 0);
	}

	/** Build platforms of a station below the ground. */
	void BuildPlatforms(int x, int y, int w, int h, uint16_t station, int at_level = LEVEL)
	{
		for (TileIndex tile : TileArea(TileXY(x, y), w, h)) _buried_tracks[{at_level, tile}].facility = station;
	}

	/** A round hill. */
	void RaiseHill(int x, int y, int radius, int height)
	{
		for (int dy = -radius; dy <= radius; dy++) for (int dx = -radius; dx <= radius; dx++) {
			SetTileHeight(TileXY(x + dx, y + dy), LEVEL + std::max(0, std::min(height, radius - std::max(abs(dx), abs(dy)))));
		}
	}

	static bool Same(const Point &a, int x, int y) { return a.x == x && a.y == y; }
};

TEST_CASE_METHOD(ExcavationFixture, "Excavation - its edges stay where nothing is in the way")
{
	const ExcavationArea wanted{40, 40, 63, 63};
	CHECK(ClearExcavationEdges(wanted) == wanted);
	Build(45, 45, 4, 4); // In the middle of it, and beside it.
	Build(64, 50, 3, 3);
	CHECK(ClearExcavationEdges(wanted) == wanted);
}

TEST_CASE_METHOD(ExcavationFixture, "Excavation - an edge jumps over what it would cut, and over what it meets then")
{
	const ExcavationArea wanted{40, 40, 63, 63};
	Build(62, 45, 4, 2);
	CHECK(ClearExcavationEdges(wanted) == ExcavationArea{40, 40, 65, 63});
	Build(65, 50, 3, 3);
	CHECK(ClearExcavationEdges(wanted) == ExcavationArea{40, 40, 67, 63});
	BuildPlatforms(50, 36, 2, 8, 7);
	CHECK(ClearExcavationEdges(wanted) == ExcavationArea{40, 36, 67, 63});
	BuildPlatforms(30, 41, 12, 1, 8, LEVEL - 1); // Another level is of no interest.
	CHECK(ClearExcavationEdges(wanted) == ExcavationArea{40, 36, 67, 63});
}

TEST_CASE_METHOD(ExcavationFixture, "Excavation - what is too large to jump over is cut")
{
	const ExcavationArea wanted{40, 40, 63, 63};
	BuildPlatforms(50, 60, 1, 30, 7); // To its end the excavation would be longer than it may be.
	CHECK(ClearExcavationEdges(wanted) == wanted);
	_settings_client.gui.excavation_largest = 51;
	CHECK(ClearExcavationEdges(wanted) == ExcavationArea{40, 40, 63, 89});
	/* A chain of buildings, each of which leads to the next: the edge goes as far as it may. */
	for (int x = 20; x < 110; x += 2) Build(x, 45 + x / 2 % 2, 3 - x % 2, 1);
	const ExcavationArea area = ClearExcavationEdges(wanted);
	CHECK(area.LengthX() <= 51);
	CHECK(area.Contains(wanted.left, wanted.top));
	CHECK(area.Contains(wanted.right, wanted.bottom));
}

TEST_CASE_METHOD(ExcavationFixture, "Excavation - what stands on land that is not opened is in nobody's way")
{
	const ExcavationArea wanted{40, 40, 63, 63};
	for (int y = 50; y <= 56; y++) for (int x = 60; x <= 70; x++) SetTileHeight(TileXY(x, y), LEVEL);
	Build(62, 52, 4, 2);
	CHECK(ClearExcavationEdges(wanted) == wanted);
}

TEST_CASE_METHOD(ExcavationFixture, "Excavation - its handles stand at its corners, or where the hill ends")
{
	const ExcavationArea area{40, 42, 63, 60};
	ExcavationTips tips = GetExcavationTips(area);
	CHECK(Same(tips[0], 40, 42));
	CHECK(Same(tips[1], 64, 42));
	CHECK(Same(tips[2], 40, 61));
	CHECK(Same(tips[3], 64, 61));
	CHECK(TrimExcavation(area) == area);

	for (TileIndex tile(0); tile < Map::Size(); ++tile) SetTileHeight(tile, LEVEL);
	CHECK(TrimExcavation(area) == area); // Nothing to open at all.
	tips = GetExcavationTips(area);
	CHECK(Same(tips[0], 40, 42));
	CHECK(Same(tips[3], 64, 61));

	RaiseHill(52, 50, 5, 3);
	const ExcavationArea hill = TrimExcavation(area);
	CHECK(hill == ExcavationArea{47, 45, 56, 54});
	tips = GetExcavationTips(area);
	for (const Point &tip : tips) {
		CHECK(tip.x >= hill.left);
		CHECK(tip.x <= hill.right + 1);
		CHECK(tip.y >= hill.top);
		CHECK(tip.y <= hill.bottom + 1);
	}
	CHECK(tips[0].x + tips[0].y < tips[3].x + tips[3].y);
	CHECK(tips[1].y - tips[1].x < tips[2].y - tips[2].x);
}

TEST_CASE_METHOD(ExcavationFixture, "Excavation - a pole moves two edges, and keeps to what the player has set")
{
	const ExcavationArea before{40, 40, 63, 63};
	CHECK(GetDraggedExcavation(ExcavationHandle::Bottom, before, 5, 3) == ExcavationArea{40, 40, 68, 66});
	CHECK(GetDraggedExcavation(ExcavationHandle::Top, before, -5, -3) == ExcavationArea{35, 37, 63, 63});
	CHECK(GetDraggedExcavation(ExcavationHandle::Left, before, 5, -3) == ExcavationArea{40, 37, 68, 63});
	CHECK(GetDraggedExcavation(ExcavationHandle::Right, before, -5, 3) == ExcavationArea{35, 40, 63, 66});
	/* No shorter and no longer than allowed. */
	for (ExcavationHandle handle : {ExcavationHandle::Top, ExcavationHandle::Left, ExcavationHandle::Right, ExcavationHandle::Bottom}) {
		CAPTURE(static_cast<int>(handle));
		const int out_x = handle == ExcavationHandle::Top || handle == ExcavationHandle::Right ? -1 : 1, out_y = handle == ExcavationHandle::Top || handle == ExcavationHandle::Left ? -1 : 1;
		const ExcavationArea smaller = GetDraggedExcavation(handle, before, -9 * out_x, -7 * out_y);
		CHECK(smaller.LengthX() == 15);
		CHECK(smaller.LengthY() == 17);
		CHECK(GetDraggedExcavation(handle, smaller, 9 * out_x, 7 * out_y) == before); // The other two edges have not moved.
		const ExcavationArea larger = GetDraggedExcavation(handle, before, 300 * out_x, 300 * out_y);
		CHECK(larger.LengthX() == (out_x < 0 ? 48 : 48));
		CHECK(larger.LengthY() == 48);
		const ExcavationArea back = GetDraggedExcavation(handle, larger, -300 * out_x, -300 * out_y);
		CHECK(back.LengthX() == 12);
		CHECK(back.LengthY() == 12);
		CHECK(before.Contains(back.left, back.top));
		CHECK(before.Contains(back.right, back.bottom));
	}
	/* The map ends. */
	CHECK(GetDraggedExcavation(ExcavationHandle::Top, {10, 10, 33, 33}, -40, -40) == ExcavationArea{1, 1, 33, 33});
	CHECK(GetDraggedExcavation(ExcavationHandle::Bottom, {90, 90, 113, 113}, 40, 40) == ExcavationArea{90, 90, 126, 126});
	/* On the top of a hill it can be smaller than that from the beginning. It may grow, and does not have to. */
	CHECK(GetDraggedExcavation(ExcavationHandle::Bottom, {50, 50, 55, 56}, -2, 1) == ExcavationArea{50, 50, 55, 57});
	/* Somebody has set the smallest one larger than a new one. */
	_settings_client.gui.excavation_smallest = 40;
	CHECK(GetDraggedExcavation(ExcavationHandle::Bottom, before, -9, -9) == before);
}

TEST_CASE_METHOD(ExcavationFixture, "Excavation - the digger takes all of it along, as far as the map reaches")
{
	const ExcavationArea before{40, 40, 63, 69};
	CHECK(GetDraggedExcavation(ExcavationHandle::Digger, before, 7, -9) == ExcavationArea{47, 31, 70, 60});
	CHECK(GetDraggedExcavation(ExcavationHandle::Digger, before, -400, 400) == ExcavationArea{1, 97, 24, 126});
}

TEST_CASE_METHOD(ExcavationFixture, "Excavation - it is larger the deeper it lies, up to the largest size")
{
	CHECK(GetNewExcavation(50, 50) == 24);
	_settings_client.gui.excavation_growth = 2;
	CHECK(GetNewExcavation(50, 50) == 28);
	_rail_slice_level = LAND - 1;
	CHECK(GetNewExcavation(50, 50) == 24);
	_rail_slice_level = -16;
	CHECK(GetNewExcavation(50, 50) == 48);
	_settings_client.gui.excavation_largest = 10; // Somebody has set the largest one smaller than the first one.
	CHECK(GetLargestExcavation() == 24);
	CHECK(GetNewExcavation(50, 50) == 24);
}

TEST_CASE_METHOD(ExcavationFixture, "Excavation - above the land there is nothing to open, and it has no handles")
{
	_excavation.wanted = {40, 40, 63, 63};
	SettleExcavation();
	CHECK(_excavation.opened);

	_rail_slice_level = LAND;
	CHECK(SettleExcavation());
	CHECK_FALSE(_excavation.opened);

	SetTileHeight(TileXY(50, 50), LAND + 1); // Somebody raises the land.
	CHECK(SettleExcavation());
	CHECK(_excavation.opened);
	CHECK_FALSE(SettleExcavation());
}

TEST_CASE_METHOD(ExcavationFixture, "Excavation - what was built at an edge meanwhile is found")
{
	_excavation.wanted = {40, 40, 63, 63};
	CHECK(SettleExcavation());
	CHECK_FALSE(SettleExcavation());
	Build(62, 62, 4, 4);
	CHECK(SettleExcavation());
	CHECK(_excavation.right == 65);
	CHECK(_excavation.bottom == 65);
	CHECK(_excavation.wanted == ExcavationArea{40, 40, 63, 63});
	CHECK(GetExcavationPart(39, 50) == ExcavationPart::Behind);
	CHECK(GetExcavationPart(70, 39) == ExcavationPart::Behind);
	CHECK(GetExcavationPart(65, 65) == ExcavationPart::Inside);
	CHECK(GetExcavationPart(66, 50) == ExcavationPart::InFront);
	CHECK(IsSquareOpened(TileXY(65, 65)));
	CHECK_FALSE(IsSquareOpened(TileXY(66, 65)));
}

TEST_CASE_METHOD(ExcavationFixture, "Excavation - the mouse finds the floor, the land around it, and the floor in front of a wall")
{
	_excavation.wanted = {40, 40, 63, 63};
	SettleExcavation();
	Viewport vp{};
	vp.width = 4000;
	vp.height = 2400;
	vp.zoom = ZoomLevel::Normal;
	const Point middle = RemapCoords(52 * TILE_SIZE, 52 * TILE_SIZE, LEVEL * TILE_HEIGHT);
	vp.virtual_width = ScaleByZoom(vp.width, vp.zoom);
	vp.virtual_height = ScaleByZoom(vp.height, vp.zoom);
	vp.virtual_left = middle.x - vp.virtual_width / 2;
	vp.virtual_top = middle.y - vp.virtual_height / 2;
	auto find = [&](int x, int y, int z) {
		const Point at = RemapCoords(x, y, z);
		return TranslateXYToTileCoord(&vp, UnScaleByZoom(at.x - vp.virtual_left, vp.zoom), UnScaleByZoom(at.y - vp.virtual_top, vp.zoom));
	};
	auto near_to = [](Point at, int x, int y) { return abs(at.x - x) <= 2 && abs(at.y - y) <= 2; };
	constexpr int SQUARE = TILE_SIZE;

	/* The land behind and beside it. */
	CHECK(near_to(find(30 * SQUARE + 8, 50 * SQUARE + 8, LAND * TILE_HEIGHT), 30 * SQUARE + 8, 50 * SQUARE + 8));
	CHECK(near_to(find(50 * SQUARE + 8, 30 * SQUARE + 8, LAND * TILE_HEIGHT), 50 * SQUARE + 8, 30 * SQUARE + 8));
	/* The floor, as far as the land in front does not hide it. */
	for (int y = 41; y < 60; y += 3) for (int x = 41; x < 60; x += 3) {
		CAPTURE(x, y);
		CHECK(near_to(find(x * SQUARE + 8, y * SQUARE + 8, LEVEL * TILE_HEIGHT), x * SQUARE + 8, y * SQUARE + 8));
	}
	/* The land in front. */
	CHECK(near_to(find(66 * SQUARE + 8, 50 * SQUARE + 8, LAND * TILE_HEIGHT), 66 * SQUARE + 8, 50 * SQUARE + 8));
	/* Half the way up a wall. */
	for (int y = 42; y < 60; y += 4) {
		CAPTURE(y);
		const Point at = find(40 * SQUARE, y * SQUARE + 8, (LEVEL + LAND) * TILE_HEIGHT / 2);
		CHECK(at.x / SQUARE == 40);
		CHECK(abs(at.y / SQUARE - y) <= 2);
	}
}

TEST_CASE("Ground - every shape of a square has its corners at their heights")
{
	static constexpr std::array<Slope, 19> SHAPES{SLOPE_FLAT, SLOPE_W, SLOPE_S, SLOPE_SW, SLOPE_E, SLOPE_EW, SLOPE_SE, SLOPE_WSE, SLOPE_N, SLOPE_NW, SLOPE_NS, SLOPE_NWS, SLOPE_NE, SLOPE_ENW, SLOPE_SEN,
			SLOPE_STEEP_N, SLOPE_STEEP_S, SLOPE_STEEP_W, SLOPE_STEEP_E};
	for (uint i = 0; i < SHAPES.size(); i++) {
		const GroundShape &shape = GroundShape::Get(i);
		const Slope slope = SHAPES[i];
		CAPTURE(i, static_cast<int>(slope));
		CHECK(SlopeToSpriteOffset(slope) == i);
		auto height = [&](Corner corner) { return float(GetSlopeZInCorner(slope, corner) * GroundShape::LEVEL); };
		for (int aside : {-1, 0, 1}) {
			const GroundShape::Column column = shape.GetColumn(aside);
			CHECK(column.GetHeight(0) == Approx(height(Corner::N)).margin(1.5));
			CHECK(column.GetHeight(GroundShape::HEIGHT) == Approx(height(Corner::S)).margin(1.5));
		}
		CHECK(shape.GetColumn(-GroundShape::HALF_WIDTH + 1).GetHeight(GroundShape::HEIGHT / 2) == Approx(height(Corner::W)).margin(1.5));
		CHECK(shape.GetColumn(GroundShape::HALF_WIDTH - 1).GetHeight(GroundShape::HEIGHT / 2) == Approx(height(Corner::E)).margin(1.5));

		/* Between the corners it is bent as the land is on which vehicles drive. */
		for (int y = 0; y < int(TILE_SIZE); y++) for (int x = 0; x < int(TILE_SIZE); x++) {
			CAPTURE(x, y);
			CHECK(shape.GetColumn((y - x) * 2 * int(ZOOM_BASE)).GetHeight((x + y) * int(ZOOM_BASE)) == Approx(GetPartialPixelZ(x, y, slope) * ZOOM_BASE).margin(4.5));
		}
	}
}

#ifdef WITH_ZLIB
/** Pack a picture as together/ground/large.py does it. */
static std::vector<uint8_t> PackPicture(const std::vector<Colour> &pixels, int width, int height, int drop = 0)
{
	std::vector<uint8_t> raw;
	auto add = [&](auto get) {
		auto value = [&](int x, int y) { return x < 0 || y < 0 ? 0 : int(uint8_t(get(pixels[size_t(y) * width + x]))); };
		for (int y = 0; y < height; y++) for (int x = 0; x < width; x++) {
			const int left = value(x - 1, y), up = value(x, y - 1), between = value(x - 1, y - 1), low = std::min(left, up), high = std::max(left, up);
			raw.push_back(uint8_t(value(x, y) - (between >= high ? low : between <= low ? high : left + up - between)));
		}
	};
	add([](const Colour &c) { return c.g; });
	add([](const Colour &c) { return uint8_t(c.r - c.g); });
	add([](const Colour &c) { return uint8_t(c.b - c.g); });
	std::vector<uint8_t> packed(compressBound(static_cast<uLong>(raw.size())));
	uLongf length = static_cast<uLongf>(packed.size());
	REQUIRE(compress(packed.data(), &length, raw.data(), static_cast<uLong>(raw.size())) == Z_OK);
	packed.resize(length);
	std::vector<uint8_t> file{'L', 'A', 'R', 'G', 'E', '1', uint8_t(width), uint8_t(width >> 8), uint8_t(height), uint8_t(height >> 8), uint8_t(drop), uint8_t(drop >> 8), 3, 8, 1, 100, 100, 100};
	file.insert(file.end(), packed.begin(), packed.end());
	return file;
}

TEST_CASE("Ground - a large picture is unpacked as it was, in all its sizes")
{
	constexpr int WIDTH = 64, HEIGHT = 96;
	std::vector<Colour> pixels;
	for (int y = 0; y < HEIGHT; y++) for (int x = 0; x < WIDTH; x++) pixels.emplace_back(uint8_t(x * 4), uint8_t(y * 2 + x % 3), uint8_t((x * 7) ^ (y * 5)));
	const std::vector<uint8_t> file = PackPicture(pixels, WIDTH, HEIGHT);
	const auto picture = UnpackLargePicture(file);
	REQUIRE(picture.has_value());
	CHECK(picture->width == WIDTH);
	CHECK(picture->height == HEIGHT);
	CHECK(picture->drop == 0);
	REQUIRE(picture->sizes[0].size() == pixels.size());
	CHECK(std::ranges::equal(picture->sizes[0], pixels, [](const Colour &a, const Colour &b) { return a.r == b.r && a.g == b.g && a.b == b.b && a.a == 255; }));
	for (uint i = 1; i < LargePicture::SIZES; i++) CHECK(picture->sizes[i].size() == pixels.size() >> (2 * i));
	const Colour &first = picture->sizes[1][0];
	CHECK(int(first.r) == (0 + 4 + 0 + 4 + 2) / 4);

	/* A damaged file is none. */
	for (size_t length : {size_t{0}, size_t{5}, size_t{18}, file.size() / 2, file.size() - 1}) {
		CAPTURE(length);
		CHECK_FALSE(UnpackLargePicture(std::span(file).first(length)).has_value());
	}
	for (size_t at = 0; at < 15; at++) {
		CAPTURE(at);
		std::vector<uint8_t> damaged = file;
		damaged[at] ^= 0x55;
		CHECK((!UnpackLargePicture(damaged).has_value() || at == 13)); // How many bits the last channel has is of no interest where there is none.
	}
}

TEST_CASE("Ground - a picture that shows everything twice is kept by half, and looks the same")
{
	/* The whole one: what it shows at a place it shows again half its width to the right and half its height lower. */
	constexpr int WIDTH = 128, HEIGHT = 64;
	auto whole = [](int x, int y) {
		const int column = x & (WIDTH - 1), row = (y + (column >= WIDTH / 2 ? HEIGHT / 2 : 0)) & (HEIGHT - 1), place = column % (WIDTH / 2);
		return Colour(uint8_t((place * 3) ^ row), uint8_t((place * 2) ^ (row * 4)), uint8_t((place * 5) ^ (row * 3)));
	};
	std::vector<Colour> half;
	for (int y = 0; y < HEIGHT; y++) for (int x = 0; x < WIDTH / 2; x++) half.push_back(whole(x, y));
	const auto picture = UnpackLargePicture(PackPicture(half, WIDTH / 2, HEIGHT, HEIGHT / 2));
	REQUIRE(picture.has_value());
	CHECK(picture->drop == HEIGHT / 2);

	int wrong = 0;
	for (int y = -3 * HEIGHT; y < 3 * HEIGHT; y += 5) {
		for (int x = -2 * WIDTH; x < 2 * WIDTH; x += 3) {
			const Colour largest = picture->GetSize(0).Get(x, y), expected = whole(x, y);
			if (largest.data != expected.data) wrong++;
			/* In the middle of a row the mixture of two rows is that row. */
			if (picture->GetSize(0).GetBetween(x, y + .5f).data != expected.data) wrong++;
			/* The smaller sizes are made of the half, and have to repeat in the same way. */
			const int left = x & ~1, top = y & ~1;
			const std::array<Colour, 4> four{whole(left, top), whole(left + 1, top), whole(left, top + 1), whole(left + 1, top + 1)};
			auto average = [&four](auto get) { return (get(four[0]) + get(four[1]) + get(four[2]) + get(four[3]) + 2) / 4; };
			const Colour smaller = picture->GetSize(1).Get(x, y);
			if (smaller.r != average([](const Colour &c) { return c.r; })) wrong++;
			if (smaller.g != average([](const Colour &c) { return c.g; })) wrong++;
			if (smaller.b != average([](const Colour &c) { return c.b; })) wrong++;
			if (picture->GetSize(5).Get(x, y).data != picture->GetSize(5).Get(x + WIDTH / 2, y + HEIGHT / 2).data) wrong++;
		}
	}
	CHECK(wrong == 0);

	/* Moved by anything but the half of its height it does not meet itself again. */
	CHECK_FALSE(UnpackLargePicture(PackPicture(half, WIDTH / 2, HEIGHT, HEIGHT / 4)).has_value());
}
#endif

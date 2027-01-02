/*
 * This file is part of OpenTTD.
 * OpenTTD is free software; you can redistribute it and/or modify it under the terms of the GNU General Public License as published by the Free Software Foundation, version 2.
 * OpenTTD is distributed in the hope that it will be useful, but WITHOUT ANY WARRANTY; without even the implied warranty of MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.
 * See the GNU General Public License for more details. You should have received a copy of the GNU General Public License along with OpenTTD. If not, see <https://www.gnu.org/licenses/old-licenses/gpl-2.0>.
 */


/** @file far_view.cpp Tests of the main view from far away. */

#include "../stdafx.h"

#include "../3rdparty/catch2/catch.hpp"

#include "../blitter/factory.hpp"
#include "../clear_map.h"
#include "../core/backup_type.hpp"
#include "../far_view.h"
#include "../gfx_func.h"
#include "../landscape.h"
#include "../map_func.h"
#include "../new_ground.h"
#include "../palette_func.h"
#include "../settings_type.h"
#include "../smallmap_gui.h"
#include "../smooth_map.h"
#include "../water_map.h"
#include "../zoom_func.h"
#include "mock_environment.h"

#include "../safeguards.h"

static bool IsNear(Colour a, Colour b, int off = 2)
{
	return std::abs(a.r - b.r) <= off && std::abs(a.g - b.g) <= off && std::abs(a.b - b.b) <= off;
}

/** What is drawn on a ground: a colour that hides a part of it. */
static Colour DrawOn(Colour ground, Colour thing, int hides)
{
	auto of = [hides](uint8_t below, uint8_t above) { return static_cast<uint8_t>((below * (255 - hides) + above * hides) / 255); };
	return Colour(of(ground.r, thing.r), of(ground.g, thing.g), of(ground.b, thing.b));
}

TEST_CASE("Far view - a thing has its mean colour, wherever it stands in the picture")
{
	static constexpr Colour BLACK(0, 0, 0), WHITE(255, 255, 255), RED(200, 40, 20), BLUE(20, 60, 180);
	std::vector<Colour> on_black(100, BLACK), on_white(100, WHITE);

	SECTION("Nothing at all") {
		CHECK(GetMeanLook(on_black, on_white, 16).cover == 0);
	}

	SECTION("A solid thing of two colours that hides half of a square") {
		for (int i = 0; i < 8; i++) on_black[40 + i] = on_white[40 + i] = i % 2 == 0 ? RED : BLUE;
		const LookFromAfar look = GetMeanLook(on_black, on_white, 16);
		CHECK(IsNear(look.colour, Colour(110, 50, 100)));
		CHECK(look.cover == 127);
	}

	SECTION("A black thing is not mistaken for nothing") {
		for (int i = 0; i < 16; i++) on_white[i] = BLACK;
		const LookFromAfar look = GetMeanLook(on_black, on_white, 16);
		CHECK(look.colour.data == BLACK.data);
		CHECK(look.cover == 255);
	}

	SECTION("A thing that one sees through has its own colour and hides only a part") {
		for (int i = 0; i < 16; i++) {
			on_black[i] = DrawOn(BLACK, RED, 102);
			on_white[i] = DrawOn(WHITE, RED, 102);
		}
		const LookFromAfar look = GetMeanLook(on_black, on_white, 16);
		CHECK(IsNear(look.colour, RED));
		CHECK(std::abs(look.cover - 102) <= 2);
	}

	SECTION("One sees through a large thing of glass as well as through a small one") {
		for (int i = 0; i < 90; i++) {
			on_black[i] = DrawOn(BLACK, RED, 102);
			on_white[i] = DrawOn(WHITE, RED, 102);
		}
		CHECK(std::abs(GetMeanLook(on_black, on_white, 16).cover - 102) <= 2);
	}

	SECTION("A high house hides no more than all of its square") {
		for (int i = 0; i < 60; i++) on_black[i] = on_white[i] = BLUE;
		const LookFromAfar look = GetMeanLook(on_black, on_white, 16);
		CHECK(IsNear(look.colour, BLUE));
		CHECK(look.cover == 255);
	}
}

TEST_CASE("Far view - a track is not lost between its strips of grass")
{
	static constexpr Colour GRASS(80, 110, 40), TRACK(70, 60, 55);
	/* Ten by ten pixels, grass everywhere, with the track in two rows. */
	std::vector<Colour> square(100, GRASS);
	for (int i = 0; i < 20; i++) square[40 + i] = TRACK;
	const std::vector<Colour> on_white = square;
	const LookFromAfar whole = GetMeanLook(square, on_white, 100);
	REQUIRE(IsNear(whole.colour, Colour(78, 100, 43)));

	static constexpr size_t CORNERS[] = {0, 9, 90, 99};
	const LookFromAfar way = GetLookOfWay(square, whole, CORNERS);
	CHECK(IsNear(way.colour, Colour(72, 73, 51)));
	CHECK(way.cover == whole.cover);

	/* It passes at one of the corners. The others still tell where the grass is. */
	static constexpr size_t ONE_ON_TRACK[] = {45, 9, 90, 99};
	CHECK(GetLookOfWay(square, whole, ONE_ON_TRACK).colour.data == way.colour.data);

	/* Where all is alike there is nothing to bring out. */
	const std::vector<Colour> plain(100, GRASS);
	CHECK(GetLookOfWay(plain, GetMeanLook(plain, plain, 100), CORNERS).colour.data == GRASS.data);
}

namespace {

/** A world with a lake in its middle, seen from far away as a map of the owners. */
class FarViewFixture {
	[[maybe_unused]] MockEnvironment &mock = MockEnvironment::Instance();
	std::string blitter{BlitterFactory::GetCurrentBlitter()->GetName()};
	AutoRestoreBackup<uint8_t> max_height{_settings_game.construction.map_height_limit, 15};
	AutoRestoreBackup<bool> edges{_settings_game.construction.freeform_edges, false};

public:
	static constexpr uint32_t OLD_PIXEL = 0xD7D7D7D7;
	static constexpr int WIDTH = 600, HEIGHT = 330;
	std::vector<uint32_t> pixels = std::vector<uint32_t>(size_t(WIDTH) * HEIGHT, OLD_PIXEL);

	FarViewFixture()
	{
		REQUIRE(BlitterFactory::SelectBlitter("32bpp-simple") != nullptr);
		AllocateMap(128, 128);
		for (uint x = 0; x < Map::MaxX(); x++) for (uint y = 0; y < Map::MaxY(); y++) {
			if (IsInsideMM(x, 40, 90) && IsInsideMM(y, 40, 90)) MakeSea(TileXY(x, y)); else MakeClear(TileXY(x, y), ClearGround::Grass, 3);
		}
	}

	~FarViewFixture() { BlitterFactory::SelectBlitter(this->blitter); }

	/** Where the picture begins, so that the middle of the world is in its middle. */
	static Point GetCorner(ZoomLevel zoom)
	{
		const Point middle = RemapCoords(64 * TILE_SIZE, 64 * TILE_SIZE, 0);
		return {ScaleByZoom(UnScaleByZoomLower(middle.x, zoom) - WIDTH / 2, zoom), ScaleByZoom(UnScaleByZoomLower(middle.y, zoom) - HEIGHT / 2, zoom)};
	}

	bool Draw(ZoomLevel zoom, int left = 0, int top = 0, int width = WIDTH, int height = HEIGHT)
	{
		const Point corner = GetCorner(zoom);
		return DrawFarView(this->pixels.data() + size_t(top) * WIDTH + left, WIDTH, width, height, {corner.x + ScaleByZoom(left, zoom), corner.y + ScaleByZoom(top, zoom)}, zoom, VPMT_OWNER);
	}

	Colour Get(int x, int y) const { return Colour(this->pixels[size_t(y) * WIDTH + x]); }
};

} // namespace

TEST_CASE("Far view - the map of the owners has the colours of the window with the map")
{
	FarViewFixture f;
	const Colour water = GetSmoothMapColour(SmallMapType::Owners, PC_WATER, 0), land = GetSmoothMapColour(SmallMapType::Owners, PC_GRASS_LAND, 0);
	REQUIRE(!IsNear(water, land, 20));
	for (ZoomLevel zoom : {ZoomLevel::Out16x, ZoomLevel::Out32x, ZoomLevel::Out64x, ZoomLevel::Out128x}) {
		INFO("zoom " << int(to_underlying(zoom)));
		std::ranges::fill(f.pixels, FarViewFixture::OLD_PIXEL);
		CHECK(f.Draw(zoom));
		CHECK(std::ranges::count(f.pixels, FarViewFixture::OLD_PIXEL) == 0);
		CHECK(IsNear(f.Get(FarViewFixture::WIDTH / 2, FarViewFixture::HEIGHT / 2), water));
		/* A place on the land between the lake and the northern corner of the world. */
		const Point there = RemapCoords(20 * TILE_SIZE, 20 * TILE_SIZE, 0), corner = FarViewFixture::GetCorner(zoom);
		const int x = UnScaleByZoomLower(there.x - corner.x, zoom), y = UnScaleByZoomLower(there.y - corner.y, zoom);
		if (IsInsideMM(y, 0, FarViewFixture::HEIGHT)) CHECK(IsNear(f.Get(x, y), land));
	}
}

TEST_CASE("Far view - the same picture comes out in one piece and in many, and what is there already stays")
{
	FarViewFixture f;
	for (ZoomLevel zoom : {ZoomLevel::Out16x, ZoomLevel::Out32x, ZoomLevel::Out64x, ZoomLevel::Out128x}) {
		INFO("zoom " << int(to_underlying(zoom)));
		std::ranges::fill(f.pixels, FarViewFixture::OLD_PIXEL);
		f.Draw(zoom);
		const std::vector<uint32_t> whole = f.pixels;

		std::ranges::fill(f.pixels, FarViewFixture::OLD_PIXEL);
		for (int top = 0; top < FarViewFixture::HEIGHT; top += 110) for (int left = 0; left < FarViewFixture::WIDTH; left += 75) f.Draw(zoom, left, top, 75, 110);
		CHECK(f.pixels == whole);

		CHECK_FALSE(f.Draw(zoom)); // Nothing is old.
		f.pixels[1000] = 0xFF123456;
		f.pixels[2000] = FarViewFixture::OLD_PIXEL;
		CHECK(f.Draw(zoom));
		CHECK(f.pixels[1000] == 0xFF123456);
		CHECK(f.pixels[2000] == whole[2000]);
	}
}

TEST_CASE("Far view - a ground whose pictures are missing is looked at once, and then it is known that there is nothing")
{
	/* These tests have no file of a picture. To ask again and again would never end: each picture of the far view waits until all that it shows is known. */
	FarViewFixture f;
	PrepareNewGround(); // Nothing is known yet.
	const TileIndex tile = TileXY(20, 20);
	bool unknown = false;
	CHECK_FALSE(GetGroundFromAfar(tile, false, &unknown).has_value());
	REQUIRE(unknown);
	CHECK_FALSE(GetGroundFromAfar(tile, false).has_value()); // Now the main thread looks.
	unknown = false;
	CHECK_FALSE(GetGroundFromAfar(tile, false, &unknown).has_value());
	CHECK_FALSE(unknown);
}

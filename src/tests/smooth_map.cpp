/*
 * This file is part of OpenTTD.
 * OpenTTD is free software; you can redistribute it and/or modify it under the terms of the GNU General Public License as published by the Free Software Foundation, version 2.
 * OpenTTD is distributed in the hope that it will be useful, but WITHOUT ANY WARRANTY; without even the implied warranty of MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.
 * See the GNU General Public License for more details. You should have received a copy of the GNU General Public License along with OpenTTD. If not, see <https://www.gnu.org/licenses/old-licenses/gpl-2.0>.
 */

/** @file smooth_map.cpp Tests of the picture inside the window with the map. */

#include "../stdafx.h"

#include "../3rdparty/catch2/catch.hpp"

#include "../blitter/factory.hpp"
#include "../clear_map.h"
#include "../core/backup_type.hpp"
#include "../gfx_func.h"
#include "../map_func.h"
#include "../settings_type.h"
#include "../smallmap_gui.h"
#include "../smooth_map.h"
#include "../water_map.h"
#include "../window_gui.h"
#include "mock_environment.h"

#include "../safeguards.h"

TEST_CASE("Map window - a place in the window is the square that is drawn there, at every step")
{
	for (const MapStep &step : MAP_STEPS) {
		const int zoom = step.tile_zoom * static_cast<int>(TILE_SIZE) / step.ui_zoom;
		INFO(step.tile_zoom << " " << step.ui_zoom);
		size_t wrong = 0;
		for (int x = 0; x < 200; x++) {
			for (int y = 0; y < 200; y++) {
				/* The middle of a square, or of as many as fall on one step of the picture. */
				const int size = step.tile_zoom * TILE_SIZE;
				const Point pixel = GetMapPixel(x * size + size / 2, y * size + size / 2, zoom);
				const Point back = GetMapPlace(pixel.x, pixel.y, zoom);
				if (std::abs(back.x - x * size - size / 2) > size / 2 || std::abs(back.y - y * size - size / 2) > size / 2) wrong++;
			}
		}
		CHECK(wrong == 0);
	}
}

TEST_CASE("Map window - each step is farther than the one before")
{
	for (size_t i = 1; i < MAP_STEPS.size(); i++) CHECK(MAP_STEPS[i].tile_zoom * MAP_STEPS[i - 1].ui_zoom > MAP_STEPS[i - 1].tile_zoom * MAP_STEPS[i].ui_zoom);
}

TEST_CASE("Map window - a step that was saved before there was a nearer one means the same")
{
	/* What the numbers meant then: so many squares on one step of the picture, and how often its pixels were doubled. */
	static constexpr MapStep BEFORE[] = {{1, 4}, {1, 2}, {1, 1}, {2, 1}, {4, 1}, {6, 1}, {8, 1}};
	for (size_t i = 0; i < std::size(BEFORE); i++) {
		INFO(i);
		const MapStep &now = MAP_STEPS[GetMapStep(static_cast<int8_t>(i))];
		CHECK(now.tile_zoom == BEFORE[i].tile_zoom);
		CHECK(now.ui_zoom == BEFORE[i].ui_zoom);
	}
	for (int step = 0; step < static_cast<int>(MAP_STEPS.size()); step++) {
		CHECK(GetMapStep(GetSavedMapStep(step)) == step);
		CHECK(GetSavedMapStep(step) != WindowDescPreferences::NO_ZOOM);
	}
	/* A number that nobody can have saved. */
	CHECK(GetMapStep(100) < static_cast<int>(MAP_STEPS.size()));
	CHECK(GetMapStep(-7) >= 0);
}

TEST_CASE("Map window - of two names that would lie on each other the first one stays")
{
	const std::vector<Rect> places = {
		{100, 100, 160, 111}, // The largest town.
		{150, 105, 220, 116}, // Lies on it.
		{161, 100, 200, 111}, // Beside it.
		{190, 108, 230, 119}, // Lies on the one beside it, and on the one that is not shown.
		{100, 112, 160, 123}, // Right below.
		{-50, -20, -10, -9},  // Beyond the corner.
		{-30, -15, 10, -4},   // Lies on that one.
	};
	CHECK(ChooseNames(places) == std::vector<bool>{true, false, true, false, true, true, false});
	CHECK(ChooseNames({}).empty());

	/* Many names: none of those that stay lies on another one, and each of the others lies on one that stays. */
	std::vector<Rect> many;
	for (int i = 0; i < 1500; i++) {
		const int x = (i * 7919) % 1500 - 700;
		const int y = (i * 104729) % 900 - 400;
		many.push_back({x, y, x + 40 + i % 60, y + 11});
	}
	const std::vector<bool> shown = ChooseNames(many);
	auto touch = [&](size_t a, size_t b) { return many[a].left <= many[b].right && many[b].left <= many[a].right && many[a].top <= many[b].bottom && many[b].top <= many[a].bottom; };
	size_t wrong = 0;
	for (size_t i = 0; i < many.size(); i++) {
		bool on_larger = false;
		for (size_t j = 0; j < i; j++) on_larger |= shown[j] && touch(i, j);
		if (shown[i] == on_larger) wrong++;
	}
	CHECK(wrong == 0);
	CHECK(std::ranges::count(shown, true) > 50);
}

namespace {

/** A small world of land and water, and a picture of it. */
class SmoothMapFixture {
	[[maybe_unused]] MockEnvironment &mock = MockEnvironment::Instance();
	std::string blitter{BlitterFactory::GetCurrentBlitter()->GetName()};
	AutoRestoreBackup<int> pitch{_screen.pitch, WIDTH};
	AutoRestoreBackup<uint8_t> max_height{_settings_game.construction.map_height_limit, 15};
	AutoRestoreBackup<bool> edges{_settings_game.construction.freeform_edges, false};

public:
	static constexpr int WIDTH = 700;
	static constexpr int HEIGHT = 400;
	std::vector<uint32_t> pixels = std::vector<uint32_t>(static_cast<size_t>(WIDTH) * HEIGHT, 0);
	SmoothMapView view{SmallMapType::Contour, 1, 1, WIDTH / 2, 20, false, IT_INVALID, false};

	SmoothMapFixture()
	{
		REQUIRE(BlitterFactory::SelectBlitter("32bpp-simple") != nullptr);
		AllocateMap(64, 64);
		for (uint x = 0; x < Map::MaxX(); x++) {
			for (uint y = 0; y < Map::MaxY(); y++) MakeClear(TileXY(x, y), ClearGround::Grass, 3);
		}
		ClearSmoothMap();
	}

	~SmoothMapFixture()
	{
		ClearSmoothMap();
		BlitterFactory::SelectBlitter(this->blitter);
	}

	void Draw(int part_width = WIDTH, int part_height = HEIGHT)
	{
		for (int top = 0; top < HEIGHT; top += part_height) {
			for (int left = 0; left < WIDTH; left += part_width) {
				DrawPixelInfo dpi{};
				dpi.dst_ptr = &this->pixels[static_cast<size_t>(top) * WIDTH + left];
				dpi.left = left;
				dpi.top = top;
				dpi.width = std::min(part_width, WIDTH - left);
				dpi.height = std::min(part_height, HEIGHT - top);
				dpi.pitch = WIDTH;
				DrawSmoothMap(dpi, this->view);
			}
		}
	}

	/** The colour in the middle of a square, or nothing when it is not in the picture. */
	uint32_t At(int x, int y) const
	{
		const Point p = GetMapPixel(x * TILE_SIZE + TILE_SIZE / 2, y * TILE_SIZE + TILE_SIZE / 2, this->view.tile_zoom * TILE_SIZE / this->view.ui_zoom);
		const int px = p.x + this->view.scroll_x;
		const int py = p.y + this->view.scroll_y;
		return px < 0 || py < 0 || px >= WIDTH || py >= HEIGHT ? 0 : this->pixels[static_cast<size_t>(py) * WIDTH + px];
	}
};

bool IsBluer(uint32_t a, uint32_t b)
{
	return static_cast<int>(a & 0xFF) - static_cast<int>(a >> 16 & 0xFF) > static_cast<int>(b & 0xFF) - static_cast<int>(b >> 16 & 0xFF) + 40;
}

} // namespace

TEST_CASE_METHOD(SmoothMapFixture, "Map window - water is drawn where it is, at every step")
{
	for (int x = 20; x < 30; x++) {
		for (int y = 24; y < 36; y++) MakeSea(TileXY(x, y));
	}
	for (const MapStep &step : MAP_STEPS) {
		INFO(step.tile_zoom << " " << step.ui_zoom);
		this->view.tile_zoom = step.tile_zoom;
		this->view.ui_zoom = step.ui_zoom;
		/* The middle of the water is in the middle of the picture. */
		const Point p = GetMapPixel(25 * TILE_SIZE, 30 * TILE_SIZE, step.tile_zoom * TILE_SIZE / step.ui_zoom);
		this->view.scroll_x = WIDTH / 2 - p.x;
		this->view.scroll_y = HEIGHT / 2 - p.y;
		this->Draw();
		const uint32_t water = this->At(25, 30);
		const uint32_t land = this->At(25, 45);
		REQUIRE(water != 0);
		if (land != 0) CHECK(IsBluer(water, land));
		if (step.tile_zoom > 1) continue;
		/* At each side the edge lies between two squares. */
		for (const auto &[in, out] : {std::pair{std::pair{20, 30}, std::pair{18, 30}}, {{29, 30}, {31, 30}}, {{25, 24}, {25, 22}}, {{25, 35}, {25, 37}}}) {
			const uint32_t a = this->At(in.first, in.second);
			const uint32_t b = this->At(out.first, out.second);
			if (a != 0 && b != 0) CHECK(IsBluer(a, b));
		}
	}
}

TEST_CASE_METHOD(SmoothMapFixture, "Map window - a picture that is drawn in parts has no seams")
{
	for (int i = 5; i < 50; i++) {
		MakeSea(TileXY(i, 55 - i));
		MakeSea(TileXY(i, 54 - i));
	}
	const MapStep step = GENERATE(as<MapStep>{}, MapStep{1, 8}, MapStep{1, 2}, MapStep{2, 1}, MapStep{4, 1});
	this->view.tile_zoom = step.tile_zoom;
	this->view.ui_zoom = step.ui_zoom;
	this->Draw();
	const std::vector<uint32_t> whole = this->pixels;
	std::ranges::fill(this->pixels, 0);
	ClearSmoothMap();
	this->Draw(97, 61);
	CHECK(this->pixels == whole);
}

TEST_CASE_METHOD(SmoothMapFixture, "Map window - the same lakes look the same wherever they lie, so that no edge is seen between the blocks of the picture")
{
	const MapStep step = GENERATE(as<MapStep>{}, MapStep{1, 4}, MapStep{1, 2}, MapStep{2, 1});
	this->view.tile_zoom = step.tile_zoom;
	this->view.ui_zoom = step.ui_zoom;
	const int zoom = step.tile_zoom * static_cast<int>(TILE_SIZE) / step.ui_zoom;

	auto draw_at = [&](int mx, int my) {
		for (uint x = 0; x < Map::MaxX(); x++) {
			for (uint y = 0; y < Map::MaxY(); y++) MakeClear(TileXY(x, y), ClearGround::Grass, 3);
		}
		for (int x = -18; x <= 18; x++) {
			for (int y = -18; y <= 18; y++) {
				if ((x * x + 3 * y * y + 5 * x * y) % 23 < 6) MakeSea(TileXY(mx + x, my + y));
			}
		}
		const Point p = GetMapPixel(mx * TILE_SIZE, my * TILE_SIZE, zoom);
		this->view.scroll_x = WIDTH / 2 - p.x;
		this->view.scroll_y = HEIGHT / 2 - p.y;
		ClearSmoothMap();
		this->Draw();
		return this->pixels;
	};
	const std::vector<uint32_t> here = draw_at(28, 28);
	const std::vector<uint32_t> there = draw_at(30, 34);
	/* So far around the middle nothing comes from beyond the lakes. */
	const int reach_x = 16 * step.ui_zoom / step.tile_zoom;
	const int reach_y = 8 * step.ui_zoom / step.tile_zoom;
	size_t wrong = 0;
	for (int y = HEIGHT / 2 - reach_y; y < HEIGHT / 2 + reach_y; y++) {
		for (int x = WIDTH / 2 - reach_x; x < WIDTH / 2 + reach_x; x++) wrong += here[static_cast<size_t>(y) * WIDTH + x] != there[static_cast<size_t>(y) * WIDTH + x];
	}
	CHECK(wrong == 0);
}

TEST_CASE_METHOD(SmoothMapFixture, "Map window - what changes in the world is seen, and nothing is left of the world before")
{
	this->view.ui_zoom = 2;
	this->Draw();
	const std::vector<uint32_t> before = this->pixels;
	const uint32_t land = this->At(20, 20);
	for (int x = 15; x < 26; x++) {
		for (int y = 15; y < 26; y++) MakeSea(TileXY(x, y));
	}

	/* Nobody says that something has changed, so it takes a moment. */
	this->Draw();
	CHECK(this->pixels == before);
	CSleep(750);
	this->Draw();
	CHECK(IsBluer(this->At(20, 20), land));

	/* When the window is closed everything is forgotten at once. */
	for (int x = 15; x < 26; x++) {
		for (int y = 15; y < 26; y++) MakeClear(TileXY(x, y), ClearGround::Grass, 3);
	}
	CHECK(GetSmoothMapMemory() > 0);
	ClearSmoothMap();
	CHECK(GetSmoothMapMemory() == 0);
	this->Draw();
	CHECK(this->pixels == before);
}

TEST_CASE_METHOD(SmoothMapFixture, "Map window - a long walk over the map does not fill the memory")
{
	this->view.ui_zoom = 8;
	size_t most = 0;
	for (int i = 0; i < 80; i++) {
		this->view.scroll_x = 5000 - i * 700;
		this->view.scroll_y = -i * 100;
		this->Draw();
		most = std::max(most, GetSmoothMapMemory());
	}
	CHECK(most > 20 * 1024 * 1024);
	CHECK(most <= 64 * 1024 * 1024);
}

/*
 * This file is part of OpenTTD.
 * OpenTTD is free software; you can redistribute it and/or modify it under the terms of the GNU General Public License as published by the Free Software Foundation, version 2.
 * OpenTTD is distributed in the hope that it will be useful, but WITHOUT ANY WARRANTY; without even the implied warranty of MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.
 * See the GNU General Public License for more details. You should have received a copy of the GNU General Public License along with OpenTTD. If not, see <https://www.gnu.org/licenses/old-licenses/gpl-2.0>.
 */

/** @file ground_look.cpp Tests of what is painted on the ground: the light on the hills, the grid, the crops, the hay, and the banks of tunnels side by side. */

#include "../stdafx.h"

#include <set>

#include "../3rdparty/catch2/catch.hpp"

#include "../clear_map.h"
#include "../core/backup_type.hpp"
#include "../crop_field.h"
#include "../ground_grid.h"
#include "../ground_things.h"
#include "../land_light.h"
#include "../map_func.h"
#include "../mouth_bank.h"
#include "../openttd.h"
#include "../own_mouth.h"
#include "../road.h"
#include "../road_func.h"
#include "../settings_type.h"
#include "../tilehighlight_func.h"
#include "../tunnel_map.h"

#include "../table/sprites.h"

#include "../safeguards.h"

/** A small world. */
class GroundLookFixture {
protected:
	GroundLookFixture() { AllocateMap(64, 64); }
	~GroundLookFixture() { DeallocateMap(); }

	/** Make hills of all kinds: from a corner to the next one the land rises or falls by one level at most. */
	static void MakeHills()
	{
		uint32_t luck = 1;
		for (uint y = 0; y < 64; y++) for (uint x = 0; x < 64; x++) {
			int lowest = 0, highest = 6;
			auto keep_to = [&](uint other_x, uint other_y) {
				const int height = TileHeight(TileXY(other_x, other_y));
				lowest = std::max(lowest, height - 1);
				highest = std::min(highest, height + 1);
			};
			if (x > 0) keep_to(x - 1, y);
			if (y > 0) keep_to(x, y - 1);
			luck = luck * 1664525 + 1013904223;
			SetTileHeight(TileXY(x, y), lowest + (highest > lowest ? (luck >> 16) % (highest - lowest + 1) : 0));
		}
	}
};

TEST_CASE("Light - flat land has it everywhere the same")
{
	HeightsAround heights;
	for (auto &row : heights) row.fill(5);
	for (uint zoom = 0; zoom < 6; zoom++) CHECK(LandLight(heights, zoom).IsEven());
	CHECK(GetMeanLight(heights, false) == 1);

	/* A hill beside it already changes it. */
	heights[3][3] = 6;
	CHECK_FALSE(LandLight(heights, 0).IsEven());
}

TEST_CASE("Light - it comes from the right, from every distance")
{
	HeightsAround to_right, to_left;
	for (int x = 0; x < 4; x++) for (int y = 0; y < 4; y++) {
		to_right[x][y] = 4 - y; // It falls towards the right, and so looks there.
		to_left[x][y] = y;
	}
	for (uint zoom = 0; zoom < 6; zoom++) {
		const LandLight bright(to_right, zoom), dark(to_left, zoom);
		CAPTURE(zoom);
		for (float u : {.1f, .5f, .9f}) for (float v : {.1f, .5f, .9f}) {
			CHECK(bright.Get(u, v, false) > 1.1f);
			CHECK(dark.Get(u, v, false) < .9f);
			/* On snow the difference is smaller. */
			CHECK(bright.Get(u, v, true) < bright.Get(u, v, false));
			CHECK(dark.Get(u, v, true) > dark.Get(u, v, false));
		}
	}
	CHECK(GetMeanLight(to_right, false) > 1.1f);
	CHECK(GetMeanLight(to_left, false) < .9f);
}

TEST_CASE("Light - one sees the upper edge of a slope, and its foot")
{
	/* Flat land below, a slope, and flat land above. */
	HeightsAround heights;
	for (int x = 0; x < 4; x++) heights[x] = {0, 1, 1, 1}; // The slope lies in the square before.
	const LandLight upper(heights, 0);
	CHECK(upper.Get(.5f, 0, false) < upper.Get(.5f, .95f, false)); // The slope looks to the left, away from the light.
	for (int x = 0; x < 4; x++) heights[x] = {1, 1, 1, 0};
	const LandLight edge(heights, 0);
	CHECK(edge.Get(.5f, 1, false) > edge.Get(.5f, .05f, false));
}

TEST_CASE_METHOD(GroundLookFixture, "Light - two squares side by side have the same at the edge between them")
{
	MakeHills();
	for (uint zoom : {0, 2, 3, 4, 5}) for (int y = 1; y < 40; y += 3) for (int x = 1; x < 40; x += 2) {
		const LandLight here(GetHeightsAround(x, y), zoom), along_x(GetHeightsAround(x + 1, y), zoom), along_y(GetHeightsAround(x, y + 1), zoom);
		auto get = [](const LandLight &light, float u, float v) { return light.IsEven() ? 1.f : light.Get(u, v, false); };
		for (float at : {0.f, .25f, .5f, .75f}) {
			CAPTURE(zoom, x, y, at);
			CHECK(get(here, 1, at) == Approx(get(along_x, 0, at)).margin(.004));
			CHECK(get(here, at, 1) == Approx(get(along_y, at, 0)).margin(.004));
		}
	}
}

TEST_CASE_METHOD(GroundLookFixture, "Light - that of a whole square is the mean of it")
{
	MakeHills();
	for (int y = 1; y < 50; y += 4) for (int x = 1; x < 50; x += 3) {
		const HeightsAround heights = GetHeightsAround(x, y);
		const LandLight light(heights, 0);
		if (light.IsEven()) continue;
		float sum = 0;
		for (int a = 0; a < 16; a++) for (int b = 0; b < 16; b++) sum += light.Get((a + .5f) / 16, (b + .5f) / 16, false);
		CAPTURE(x, y);
		CHECK(GetMeanLight(heights, false) == Approx(sum / 256).margin(.06));
	}
}

TEST_CASE_METHOD(GroundLookFixture, "Light - at the edge of the map the land goes on as it ends")
{
	MakeHills();
	const HeightsAround first = GetHeightsAround(0, 0), last = GetHeightsAround(Map::MaxX(), Map::MaxY());
	CHECK(first[1][1] == int(TileHeight(TileXY(0, 0))));
	CHECK(first[0][0] == first[1][1]);
	CHECK(first[2][1] == int(TileHeight(TileXY(1, 0))));
	CHECK(last[1][1] == int(TileHeight(TileXY(Map::MaxX(), Map::MaxY()))));
	CHECK(last[3][3] == last[1][1]);
}

TEST_CASE("Grid - it comes with a tool that builds or tells about the land, and with no other one")
{
	/* Nothing in the hand. */
	CHECK_FALSE(IsToolForLand(HT_NONE, WindowClass::Invalid));
	CHECK_FALSE(IsToolForLand(HT_NONE, WindowClass::BuildToolbar));
	CHECK_FALSE(IsToolForLand(HT_VEHICLE, WindowClass::MainWindow));

	/* Building, landscaping, the bulldozer, a sign, the picker, the query about the land. */
	CHECK(IsToolForLand(HT_RECT, WindowClass::BuildToolbar));
	CHECK(IsToolForLand(HT_LINE | HT_DIR_X, WindowClass::BuildToolbar));
	CHECK(IsToolForLand(HT_RAIL, WindowClass::BuildToolbar));
	CHECK(IsToolForLand(HT_SPECIAL | HT_TUNNEL, WindowClass::BuildToolbar));
	CHECK(IsToolForLand(HT_POINT, WindowClass::ScenarioGenerateLandscape));
	CHECK(IsToolForLand(HT_RECT, WindowClass::MainToolbar));

	/* The next stop of a train, a vehicle to copy, a signal for a program. */
	CHECK_FALSE(IsToolForLand(HT_RECT, WindowClass::VehicleOrders));
	CHECK_FALSE(IsToolForLand(HT_RECT | HT_VEHICLE, WindowClass::VehicleOrders));
	CHECK_FALSE(IsToolForLand(HT_RECT | HT_VEHICLE, WindowClass::VehicleDepot));
	CHECK_FALSE(IsToolForLand(HT_RECT, WindowClass::TraceRestrict));
}

/** Without a tool in the hand and with the settings as they are at the beginning. */
class GridFixture {
protected:
	AutoRestoreBackup<GameMode> mode{_game_mode, GameMode::Normal};
	AutoRestoreBackup<bool> show{_settings_client.gui.show_grid, false};
	AutoRestoreBackup<bool> with_tool{_settings_client.gui.grid_with_tool, true};
	AutoRestoreBackup<HighLightStyle> place_mode{_thd.place_mode, HT_NONE};
	AutoRestoreBackup<WindowClass> window_class{_thd.window_class, WindowClass::BuildToolbar};

	GridFixture() { UpdateGrid(); }

	static bool IsShownWith(HighLightStyle tool)
	{
		_thd.place_mode = tool;
		UpdateGrid();
		return IsGridShown();
	}
};

TEST_CASE_METHOD(GridFixture, "Grid - its switch and its coming with a tool have nothing to do with each other")
{
	CHECK_FALSE(IsShownWith(HT_NONE));
	CHECK(IsShownWith(HT_RECT));
	CHECK_FALSE(IsShownWith(HT_NONE));

	/* Switched on it is always there, switched off it still comes with a tool. */
	FlipGrid();
	CHECK(_settings_client.gui.show_grid);
	CHECK(IsShownWith(HT_NONE));
	CHECK(IsShownWith(HT_RECT));
	FlipGrid();
	CHECK_FALSE(_settings_client.gui.show_grid);
	CHECK(IsGridShown()); // The tool is still in the hand.
	CHECK_FALSE(IsShownWith(HT_NONE));

	/* Somebody does not want it with a tool. The switch works as before. */
	_settings_client.gui.grid_with_tool = false;
	CHECK_FALSE(IsShownWith(HT_RECT));
	FlipGrid();
	CHECK(IsShownWith(HT_RECT));
	CHECK(IsShownWith(HT_NONE));

	/* There is none behind the main menu. */
	_game_mode = GameMode::Menu;
	CHECK_FALSE(IsGridShown());
}

TEST_CASE_METHOD(GridFixture, "Grid - its lines lie at the edges, and fade away with the distance")
{
	FlipGrid();
	REQUIRE(IsGridShown());
	for (uint zoom = 0; zoom < 5; zoom++) {
		const GridLines lines(zoom);
		CAPTURE(zoom);
		CHECK(lines.AreSeen());
		CHECK(lines.GetCover(0, .5f) == 1);
		CHECK(lines.GetCover(.5f, 1) == 1);
		CHECK(lines.GetCover(.5f, .5f) == 0);
		CHECK(lines.GetCover(-.5f, .5f) == 0);
	}
	CHECK_FALSE(GridLines(5).AreSeen());

	/* A light line on grass, a dark one on sand and on snow, and there it is weaker than it would be. */
	auto change = [](const GridLines &lines, Colour ground) { return GetBrightness(lines.Draw(ground, 1, GetBrightness(ground))) - GetBrightness(ground); };
	static constexpr Colour GRASS(89, 110, 53), SAND(181, 151, 109), SNOW(219, 225, 234);
	const GridLines near(0), farther(3), far_away(4);
	CHECK(change(near, GRASS) > 5);
	CHECK(change(near, SAND) < -5);
	CHECK(change(near, SNOW) < -5);
	CHECK(change(near, SNOW) > change(near, SAND) * GetBrightness(SNOW) / GetBrightness(SAND) * .85f);
	CHECK(change(farther, GRASS) < change(near, GRASS));
	CHECK(change(far_away, GRASS) < change(farther, GRASS));

	/* Without the grid there are none. */
	FlipGrid();
	CHECK_FALSE(GridLines(0).AreSeen());
}

TEST_CASE_METHOD(GroundLookFixture, "Crops - a field has one crop, whatever square one looks at")
{
	auto make = [](uint from_x, uint from_y, uint to_x, uint to_y, uint type, IndustryID farm) {
		for (uint y = from_y; y < to_y; y++) for (uint x = from_x; x < to_x; x++) MakeField(TileXY(x, y), type, farm);
	};
	make(10, 10, 18, 15, 6, IndustryID{1});
	const Crop crop = GetCropOfTile(TileXY(10, 10));
	CHECK(crop.phase == CropPhase::Ripe);
	for (uint y = 10; y < 15; y++) for (uint x = 10; x < 18; x++) CHECK(GetCropOfTile(TileXY(x, y)) == crop);

	/* A square of it may be farther than the others, but it is the same crop. */
	SetFieldType(TileXY(14, 12), 8);
	const Crop harvested = GetCropOfTile(TileXY(14, 12));
	CHECK(harvested.phase == CropPhase::Harvested);
	CHECK(harvested.wide == crop.wide);
	CHECK(harvested.turned == crop.turned);

	/* A fence divides two fields, and so does another farm. */
	make(30, 10, 46, 15, 2, IndustryID{1});
	for (uint y = 10; y < 15; y++) SetFence(TileXY(35, y), DiagDirection::SW, 1);
	make(30, 15, 46, 20, 2, IndustryID{2});
	auto of_first_corner = [](uint x, uint y) { return Crop{CropPhase::Young, ((x * 3 + y * 11) / 5 & 1) != 0, ((x * 7 + y * 5) / 3 & 1) != 0}; };
	CHECK(GetCropOfTile(TileXY(35, 14)) == of_first_corner(30, 10));
	CHECK(GetCropOfTile(TileXY(36, 14)) == of_first_corner(36, 10));
	CHECK(GetCropOfTile(TileXY(45, 19)) == of_first_corner(30, 15));
}

TEST_CASE_METHOD(GroundLookFixture, "Crops - from the plough to the harvest, and every kind of them")
{
	std::array<CropPhase, 10> phases{};
	for (uint type = 0; type < phases.size(); type++) {
		MakeField(TileXY(20, 20), type, IndustryID{1});
		phases[type] = GetCropOfTile(TileXY(20, 20)).phase;
	}
	CHECK(std::ranges::is_sorted(phases));
	CHECK(phases.front() == CropPhase::Ploughed);
	CHECK(phases.back() == CropPhase::Harvested);

	/* Fields at different places have different crops, with rows both ways. */
	std::set<std::pair<bool, bool>> kinds;
	for (uint y = 2; y < 60; y += 5) for (uint x = 2; x < 60; x += 7) {
		MakeField(TileXY(x, y), 4, IndustryID{1});
		const Crop crop = GetCropOfTile(TileXY(x, y));
		kinds.emplace(crop.wide, crop.turned);
	}
	CHECK(kinds.size() == 4);
}

TEST_CASE("Hay - it stands on its square, and here and there is a large stack")
{
	uint stacks = 0, haycocks = 0, bales = 0;
	std::set<GroundThing> kinds;
	for (uint y = 0; y < 70; y++) for (uint x = 0; x < 70; x++) {
		for (const PlacedThing &thing : GetHayOnSquare(x, y)) {
			(thing.thing == GroundThing::Haystack ? stacks : haycocks)++;
			kinds.insert(thing.thing);
			const bool inside = thing.u > .1f && thing.u < .9f && thing.v > .1f && thing.v < .9f;
			CHECK(inside);
		}
		for (const PlacedThing &thing : GetBalesOnSquare(x, y)) {
			bales++;
			kinds.insert(thing.thing);
			const bool inside = thing.u > .1f && thing.u < .9f && thing.v > .1f && thing.v < .9f;
			CHECK(inside);
		}
	}
	CHECK(stacks == 700); // One of seven squares, and nothing beside it.
	CHECK(haycocks > 4200 * 2 * 8 / 10);
	CHECK(haycocks < 4200 * 2);
	CHECK(bales > 4900 * 6 / 10);
	CHECK(bales < 4900 * 9 / 10);
	CHECK(kinds.size() == to_underlying(GroundThing::End)); // Each picture is used.
}

TEST_CASE("Mouths in a row - every picture belongs to one mouth")
{
	std::set<SpriteID> images;
	std::set<uint> banks;
	for (bool road : {false, true}) for (DiagDirection dir : EnumRange(DiagDirection::End)) for (uint8_t row = 0; row < 4; row++) for (bool over : {false, true}) {
		const MouthPicture mouth{road, dir, row, over};
		const SpriteID image = mouth.GetSprite();
		const auto same = MouthPicture::Of(image);
		REQUIRE(same.has_value());
		CHECK(same->road == road);
		CHECK(same->dir == dir);
		CHECK(same->row == row);
		CHECK(same->over == over);
		CHECK(image >= SPR_TUNNEL_MOUTHS_BASE);
		CHECK(image < SPR_TUNNEL_MOUTHS_BASE + TUNNEL_MOUTHS_COUNT);
		CHECK(IsMasonryBelowVehicles(image) == !over);
		if (over) CHECK(MouthPicture{road, dir, row, false}.GetSprite() + 1 == image);
		images.insert(image);
		banks.insert(mouth.GetBank());
	}
	CHECK(images.size() == 64);
	CHECK(banks.size() == 32);
	CHECK(*banks.rbegin() == 31);
	CHECK_FALSE(MouthPicture::Of(SPR_TUNNEL_MOUTHS_BASE).has_value()); // That one stands in an excavation.
	CHECK_FALSE(MouthPicture::Of(SPR_FLAT_GRASS_TILE).has_value());
}

TEST_CASE_METHOD(GroundLookFixture, "Mouths in a row - wall and bank go on to the neighbours, along both axes")
{
	if (GetRoadTypeInfo(ROADTYPE_ROAD)->label.Empty()) ResetRoadTypes();
	auto rail = [](uint x, uint y, DiagDirection dir) { MakeRailTunnel(TileXY(x, y), OWNER_NONE, TunnelID{1}, dir, RAILTYPE_RAIL); };
	auto row = [](uint x, uint y) { return MouthPicture::Of(GetMouthImage(TileXY(x, y)))->row; };
	for (DiagDirection dir : EnumRange(DiagDirection::End)) {
		const bool along_y = DiagDirToAxis(dir) == Axis::X; // A row stands across its tunnels.
		auto at = [&](uint i) { return along_y ? std::pair{20u, 20 + i} : std::pair{20 + i, 20u}; };
		for (uint i : {0, 1, 2, 4}) rail(at(i).first, at(i).second, dir);
		CAPTURE(to_underlying(dir));
		CHECK(row(at(0).first, at(0).second) == MouthPicture::BEHIND);
		CHECK(row(at(1).first, at(1).second) == (MouthPicture::BEFORE | MouthPicture::BEHIND));
		CHECK(row(at(2).first, at(2).second) == MouthPicture::BEFORE);
		CHECK(row(at(4).first, at(4).second) == 0); // Between them lies a square.
		for (uint i : {0, 1, 2, 4}) MakeClear(TileXY(at(i).first, at(i).second), ClearGround::Grass, 3);
	}

	/* One that leads the other way, one behind the other, one that is higher, and one of a road are no neighbours. */
	rail(30, 30, DiagDirection::NE);
	rail(30, 31, DiagDirection::SW);
	rail(31, 30, DiagDirection::NE);
	MakeRoadTunnel(TileXY(30, 29), OWNER_NONE, TunnelID{2}, DiagDirection::NE, ROADTYPE_ROAD, INVALID_ROADTYPE);
	CHECK(row(30, 30) == 0);
	CHECK(row(30, 29) == 0);
	MakeRoadTunnel(TileXY(30, 28), OWNER_NONE, TunnelID{3}, DiagDirection::NE, ROADTYPE_ROAD, INVALID_ROADTYPE);
	CHECK(row(30, 29) == MouthPicture::BEFORE);
	CHECK(row(30, 28) == MouthPicture::BEHIND);
	for (uint x = 40; x < 50; x++) for (uint y = 41; y < 50; y++) SetTileHeight(TileXY(x, y), 1);
	rail(44, 39, DiagDirection::NE);
	rail(44, 41, DiagDirection::NE);
	rail(44, 42, DiagDirection::NE);
	CHECK(row(44, 41) == MouthPicture::BEHIND);
	rail(44, 40, DiagDirection::NE);
	CHECK(row(44, 39) == MouthPicture::BEHIND);
	CHECK(row(44, 41) == MouthPicture::BEHIND); // The land falls there.

	/* At the edge of the map there is nothing beside it. */
	rail(10, 0, DiagDirection::NE);
	CHECK(row(10, 0) == 0);
}

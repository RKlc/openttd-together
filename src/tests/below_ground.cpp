/*
 * This file is part of OpenTTD.
 * OpenTTD is free software; you can redistribute it and/or modify it under the terms of the GNU General Public License as published by the Free Software Foundation, version 2.
 * OpenTTD is distributed in the hope that it will be useful, but WITHOUT ANY WARRANTY; without even the implied warranty of MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.
 * See the GNU General Public License for more details. You should have received a copy of the GNU General Public License along with OpenTTD. If not, see <https://www.gnu.org/licenses/old-licenses/gpl-2.0>.
 */

/** @file below_ground.cpp Tests for finding what lies below the ground: the parts of a station, and the line around each of them. */

#include "../stdafx.h"

#include "../3rdparty/catch2/catch.hpp"

#include "../below_ground.h"
#include "../clear_map.h"
#include "../command_type.h"
#include "../company_base.h"
#include "../company_func.h"
#include "../map_func.h"
#include "../station_base.h"
#include "../station_map.h"
#include "../tile_map.h"
#include "../town.h"
#include "../underground_rail.h"
#include "../underground_road.h"

#include "../safeguards.h"

/** Get tiles by their coordinates. */
static std::vector<TileIndex> Tiles(std::initializer_list<std::pair<uint, uint>> places)
{
	std::vector<TileIndex> tiles;
	for (const auto &[x, y] : places) tiles.push_back(TileXY(x, y));
	return tiles;
}

/** Get the length of each of the lines around tiles, in sides of a tile. */
static std::vector<size_t> Lengths(const std::vector<TileIndex> &tiles)
{
	std::vector<size_t> lengths;
	for (const auto &line : GetOutline(tiles)) lengths.push_back(line.size());
	return lengths;
}

TEST_CASE("Tiles are divided into those that lie side by side", "[below-ground]")
{
	AllocateMap(64, 64);
	/* Two rows of two, one tile that touches them at a corner only, and one at the edge of the map. */
	const auto parts = SplitIntoParts(Tiles({{11, 11}, {10, 10}, {11, 10}, {10, 11}, {12, 12}, {0, 20}, {63, 19}}));
	REQUIRE(parts.size() == 4);
	CHECK(parts[0] == Tiles({{10, 10}, {11, 10}, {10, 11}, {11, 11}}));
	CHECK(parts[1] == Tiles({{12, 12}}));
	CHECK(parts[2] == Tiles({{63, 19}})); // The end of one row of the map is not beside the beginning of the next one.
	CHECK(parts[3] == Tiles({{0, 20}}));
	CHECK(SplitIntoParts({}).empty());
}

TEST_CASE("One line goes around tiles that lie side by side, and one around each hole", "[below-ground]")
{
	AllocateMap(64, 64);
	CHECK(Lengths(Tiles({{10, 10}})) == std::vector<size_t>{4});
	CHECK(Lengths(Tiles({{0, 0}, {1, 0}, {2, 0}})) == std::vector<size_t>{8}); // Also at the edge of the map.
	CHECK(Lengths(Tiles({{10, 10}, {11, 10}, {10, 11}})) == std::vector<size_t>{8}); // Into the corner and out of it.
	CHECK(Lengths(Tiles({{10, 10}, {11, 10}, {12, 10}, {10, 11}, {12, 11}, {10, 12}, {11, 12}, {12, 12}})) == std::vector<size_t>{12, 4});

	/* A ring that is open at one corner: the two tiles there touch only at it, and the line does not cross itself. */
	const auto ring = Tiles({{10, 10}, {11, 10}, {12, 10}, {10, 11}, {12, 11}, {10, 12}, {11, 12}});
	const auto lines = GetOutline(ring);
	size_t sides = 0;
	for (const auto &line : lines) {
		sides += line.size();
		for (size_t i = 0; i < line.size(); i++) {
			/* Each side begins where the one before it has ended. */
			static constexpr int X[] = {0, 1, 1, 0};
			static constexpr int Y[] = {0, 0, 1, 1};
			const OutlineSide &a = line[i];
			const OutlineSide &b = line[(i + 1) % line.size()];
			CHECK(TileX(a.tile) + X[(a.side + 1) % 4] == TileX(b.tile) + X[b.side]);
			CHECK(TileY(a.tile) + Y[(a.side + 1) % 4] == TileY(b.tile) + Y[b.side]);
			CHECK((b.side + 2) % 4 != a.side);
		}
	}
	CHECK(sides == 16);
}

/** A station with a stop on the surface, and room for parts below the ground. */
class StationBelowFixture {
public:
	Station *st;

	StationBelowFixture()
	{
		AllocateMap(64, 64);
		for (uint i = 0; i < Map::Size(); i++) SetTileHeight(TileIndex{i}, 4);
		Company *company = Company::Create();
		_current_company = _local_company = company->index;
		Town *town = Town::Create(TileXY(32, 32));
		this->st = Station::Create(TileXY(20, 20));
		this->st->owner = company->index;
		this->st->town = town;
	}

	~StationBelowFixture()
	{
		_buried_tracks.clear();
		_buried_roads.clear();
		_station_pool.CleanPool();
		_town_pool.CleanPool();
		_company_pool.CleanPool();
	}

	void AddPlatform(int16_t level, TileIndex tile)
	{
		BuriedTrack track{};
		track.tile = tile;
		track.level = level;
		track.facility = this->st->index.base();
		_buried_tracks[{level, tile}] = track;
		this->st->buried_levels.insert(level);
	}

	void AddStop(int16_t level, TileIndex tile)
	{
		BuriedRoad road{};
		road.tile = tile;
		road.level = level;
		road.facility = this->st->index.base();
		_buried_roads[{level, tile}] = road;
		this->st->buried_levels.insert(level);
	}
};

TEST_CASE_METHOD(StationBelowFixture, "The parts of a station below the ground come from the highest level to the lowest", "[below-ground][underground]")
{
	CHECK(GetStationPartsBelow(*st).empty());
	CHECK((GetLabelFacilities(*st) & LABEL_BELOW_GROUND) == 0);

	AddPlatform(1, TileXY(20, 20));
	AddPlatform(1, TileXY(21, 20));
	AddPlatform(1, TileXY(22, 20));
	AddStop(3, TileXY(30, 30));
	AddStop(3, TileXY(20, 24));
	AddPlatform(2, TileXY(40, 40));
	_buried_tracks[{2, TileXY(40, 40)}].facility = UINT16_MAX; // Track of the same level that belongs to nobody's station.

	const auto parts = GetStationPartsBelow(*st);
	REQUIRE(parts.size() == 3);
	CHECK(parts[0].level == 3);
	CHECK(parts[0].tiles == Tiles({{20, 24}}));
	CHECK(parts[0].road);
	CHECK_FALSE(parts[0].rail);
	CHECK(parts[1].level == 3);
	CHECK(parts[1].tiles == Tiles({{30, 30}}));
	CHECK(parts[2].level == 1);
	CHECK(parts[2].rail);
	CHECK_FALSE(parts[2].road);
	CHECK(parts[2].GetCentre() == TileXY(21, 20));
	CHECK((GetLabelFacilities(*st) & LABEL_BELOW_GROUND) != 0);
	CHECK(StationFacilities(static_cast<StationFacilities::BaseType>(GetLabelFacilities(*st))) == st->facilities);

	/* The levels are counted from the surface down. */
	CHECK(GetDepthBelowGround(parts[0].GetCentre(), parts[0].level) == 1);
	CHECK(GetDepthBelowGround(parts[2].GetCentre(), parts[2].level) == 3);
}

TEST_CASE_METHOD(StationBelowFixture, "A vehicle is looked for where vehicles of its kind stop", "[below-ground][underground]")
{
	CHECK(GetStopPlace(*st, VehicleType::Train).tile == st->xy);
	CHECK_FALSE(GetStopPlace(*st, VehicleType::Train).IsBelow());

	AddStop(3, TileXY(30, 30));
	AddPlatform(1, TileXY(24, 20));
	const MapPlace train = GetStopPlace(*st, VehicleType::Train);
	CHECK(train.tile == TileXY(24, 20));
	CHECK(train.level == 1);
	const MapPlace bus = GetStopPlace(*st, VehicleType::Road);
	CHECK(bus.tile == TileXY(30, 30));
	CHECK(bus.level == 3);

	/* Once trains stop on the surface too, that is the first place. */
	const TileIndex platform = TileXY(25, 22);
	MakeRailStation(platform, st->owner, st->index, Axis::X, 0, RAILTYPE_RAIL);
	REQUIRE(st->rect.BeforeAddTile(platform, StationRect::ADD_FORCE).Succeeded());
	CHECK_FALSE(GetStopPlace(*st, VehicleType::Train).IsBelow());
	CHECK(GetStopPlace(*st, VehicleType::Train).tile == platform); // The place of the label has nothing on the surface.
	CHECK(GetStopPlace(*st, VehicleType::Road).IsBelow());
	MakeClear(platform, ClearGround::Grass, 0);
}

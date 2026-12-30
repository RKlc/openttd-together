/*
 * This file is part of OpenTTD.
 * OpenTTD is free software; you can redistribute it and/or modify it under the terms of the GNU General Public License as published by the Free Software Foundation, version 2.
 * OpenTTD is distributed in the hope that it will be useful, but WITHOUT ANY WARRANTY; without even the implied warranty of MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.
 * See the GNU General Public License for more details. You should have received a copy of the GNU General Public License along with OpenTTD. If not, see <https://www.gnu.org/licenses/old-licenses/gpl-2.0>.
 */

/** @file stops_above_each_other.cpp Tests of a station that has road stops above each other: below the ground, on the surface and on a bridge. */

#include "../stdafx.h"

#include "../3rdparty/catch2/catch.hpp"

#include "../blueprint.h"
#include "../bridge.h"
#include "../bridge_map.h"
#include "../command_func.h"
#include "../company_base.h"
#include "../company_func.h"
#include "../core/backup_type.hpp"
#include "../landscape_cmd.h"
#include "../map_func.h"
#include "../network/network.h"
#include "../newgrf_roadstop.h"
#include "../newgrf_station.h"
#include "../road.h"
#include "../roadstop_base.h"
#include "../roadveh.h"
#include "../settings_type.h"
#include "../station_base.h"
#include "../station_cmd.h"
#include "../station_kdtree.h"
#include "../station_map.h"
#include "../tile_map.h"
#include "../town.h"
#include "../town_kdtree.h"
#include "../tunnelbridge_cmd.h"
#include "../underground_rail.h"
#include "../underground_road.h"
#include "../underground_road_cmd.h"
#include "../vehicle_func.h"

#include "../safeguards.h"

void AfterLoadRoadStops();

namespace {

class StopsFixture {
	AutoRestoreBackup<bool> headless{_network_dedicated, true};
	AutoRestoreBackup<bool> distant{_settings_game.station.distant_join_stations, true};
	AutoRestoreBackup<uint8_t> spread{_settings_game.station.station_spread, 16};
	AutoRestoreBackup<uint8_t> max_height{_settings_game.construction.map_height_limit, 15};
	AutoRestoreBackup<bool> slopes{_settings_game.construction.build_on_slopes, true};
	AutoRestoreBackup<uint8_t> max_bridge_height{_settings_game.construction.max_bridge_height, 16};
	AutoRestoreBackup<uint16_t> max_bridge_length{_settings_game.construction.max_bridge_length, 16};
	AutoRestoreBackup<BridgeSpec> bridge_spec{_bridge[0], AutoRestoreBackupNoNewValueTag{}};
	AutoRestoreBackup<CompanyID> current{_current_company, AutoRestoreBackupNoNewValueTag{}};
	AutoRestoreBackup<CompanyID> local{_local_company, AutoRestoreBackupNoNewValueTag{}};

protected:
	static constexpr int16_t LEVEL = -2;
	TileIndex place; ///< Where everything stands.

	StopsFixture()
	{
		AllocateMap(64, 64);
		place = TileXY(22, 20);
		if (GetRoadTypeInfo(ROADTYPE_ROAD)->label.Empty()) ResetRoadTypes();
		if (StationClass::GetClassCount() == 0) StationClass::Reset();
		if (RoadStopClass::GetClassCount() == 0) RoadStopClass::Reset();
		ResetBridges();
		ResetVehicleHash();
		ClearBlueprintUndoStack();
		_buried_roads.clear();
		Company *company = Company::Create();
		_current_company = _local_company = company->index;
		company->money = 10000000;
		company->clear_limit = company->terraform_limit = UINT32_MAX;
		company->avail_roadtypes.Set(ROADTYPE_ROAD);
		_bridge[0].avail_year = CalTime::MIN_YEAR;
		_bridge[0].min_length = 1;
		_bridge[0].max_length = 16;
		ClrBit(_bridge[0].ctrl_flags, BSCF_INVALID_PILLAR_FLAGS);
		std::ranges::fill(_bridge[0].pillar_flags, BridgePiecePillarFlags{});
		Town::Create(TileXY(50, 50));
		RebuildStationKdtree();
		RebuildTownKdtree();

		/* A road bridge over the place, high enough for a stop of any kind below it. */
		const TileIndex north = TileXY(20, 20), south = TileXY(25, 20);
		for (TileIndex ramp : {north, south}) {
			for (TileIndex corner : TileArea(ramp, 2, 2)) SetTileHeight(corner, 2);
			for (TileIndex around : TileArea(ramp - TileDiffXY(1, 1), 4, 4)) if (TileHeight(around) == 0) SetTileHeight(around, 1);
		}
		for (TileIndex corner : TileArea(place, 2, 2)) SetTileHeight(corner, 0);
		REQUIRE(CmdBuildBridge(DoCommandFlag::Execute, south, north, TransportType::Road, 0, ROADTYPE_ROAD, {}).Succeeded());
	}

	~StopsFixture()
	{
		ClearBlueprintUndoStack();
		_vehicle_pool.CleanPool();
		ResetVehicleHash();
		_station_pool.CleanPool();
		_roadstop_pool.CleanPool();
		_town_pool.CleanPool();
		_company_pool.CleanPool();
		RebuildStationKdtree();
		RebuildTownKdtree();
		_buried_roads.clear();
		DeallocateMap();
	}

	/** The one station there is, to which every further stop belongs. */
	static StationID Join()
	{
		for (const Station *st : Station::Iterate()) return st->index;
		return NEW_STATION;
	}

	void Surface(RoadStopType type, bool drive_through)
	{
		REQUIRE(Command<Commands::BuildRoadStop>::Do(DoCommandFlag::Execute, place, 1, 1, type, drive_through, DiagDirection::NE, ROADTYPE_ROAD, ROADSTOP_CLASS_DFLT, 0, Join(), true).Succeeded());
	}

	void Below(RoadStopType type, bool drive_through)
	{
		REQUIRE(Command<Commands::BuriedRoadStation>::Do(DoCommandFlag::Execute, place, place, LEVEL, drive_through ? 1 : 2, to_underlying(ROADTYPE_ROAD), to_underlying(type), to_underlying(DiagDirection::NE),
				false, ROADSTOP_CLASS_DFLT, 0, Join()).Succeeded());
	}

	void Deck(RoadStopType type)
	{
		REQUIRE(Command<Commands::BridgeRoadStop>::Do(DoCommandFlag::Execute, place, 1, false, type, Join(), true, ROADSTOP_CLASS_DFLT, 0).Succeeded());
	}

	bool TakeSurface() { return Command<Commands::LandscapeClear>::Do(DoCommandFlag::Execute, place).Succeeded(); }

	bool TakeBelow(RoadStopType type)
	{
		return Command<Commands::BuriedRoadStation>::Do(DoCommandFlag::Execute, place, place, LEVEL, 1, to_underlying(ROADTYPE_ROAD), to_underlying(type), to_underlying(DiagDirection::NE),
				true, ROADSTOP_CLASS_DFLT, 0, StationID::Invalid()).Succeeded();
	}

	bool TakeDeck(RoadStopType type)
	{
		return Command<Commands::BridgeRoadStop>::Do(DoCommandFlag::Execute, place, 1, true, type, StationID::Invalid(), false, ROADSTOP_CLASS_DFLT, 0).Succeeded();
	}

	/** The stops of the station in their order: s on the surface, b below the ground, d on the deck; capital letters for lorries. Every lookup has to find the one it means. */
	std::string Stops()
	{
		std::string s;
		for (const Station *st : Station::Iterate()) {
			for (auto [type, first] : {std::pair{RoadStopType::Bus, st->bus_stops}, std::pair{RoadStopType::Truck, st->truck_stops}}) {
				for (const RoadStop *rs = first; rs != nullptr; rs = rs->next) {
					CHECK(rs->xy == place);
					char c = rs->IsBuried() ? 'b' : rs->IsDeckStop() ? 'd' : 's';
					if (c == 'b') CHECK(GetBuriedRoadStop(place, LEVEL) == rs);
					if (c == 'd') {
						CHECK(GetBridgeRoadStop(place).rs == rs);
						CHECK(GetBridgeRoadStop(place).type == type);
					}
					if (c == 's') {
						CHECK(IsStationRoadStopTile(place));
						CHECK(GetRoadStopType(place) == type);
						CHECK(RoadStop::GetByTile(place, type) == rs);
					}
					CHECK(rs->HasEntries() == rs->IsDriveThroughStop());
					s += type == RoadStopType::Truck ? c - 'a' + 'A' : c;
				}
			}
		}
		return s;
	}
};

} /* namespace */

TEST_CASE_METHOD(StopsFixture, "A stop on the surface is not mistaken for the one below the ground of the same station", "[stops-above]")
{
	const bool above = GENERATE(false, true), below = GENERATE(false, true); // Drive through or not.

	SECTION("the one below was built first") {
		Below(RoadStopType::Truck, below);
		Surface(RoadStopType::Truck, above);
		CHECK(Stops() == "BS");
		SECTION("the surface goes first") {
			REQUIRE(TakeSurface());
			CHECK(Stops() == "B");
			REQUIRE(TakeBelow(RoadStopType::Truck));
		}
		SECTION("the one below goes first") {
			REQUIRE(TakeBelow(RoadStopType::Truck));
			CHECK(Stops() == "S");
			REQUIRE(TakeSurface());
		}
		CHECK(Stops().empty());
	}

	SECTION("the one on the surface was built first") {
		Surface(RoadStopType::Truck, above);
		Below(RoadStopType::Truck, below);
		CHECK(Stops() == "SB");
		REQUIRE(TakeSurface());
		CHECK(Stops() == "B");
		Surface(RoadStopType::Truck, above);
		CHECK(Stops() == "BS");
	}
}

TEST_CASE_METHOD(StopsFixture, "A stop on a bridge is not mistaken for another one of the same station at the same place", "[stops-above]")
{
	const RoadStopType deck = GENERATE(RoadStopType::Bus, RoadStopType::Truck);
	const char d = deck == RoadStopType::Bus ? 'd' : 'D';
	auto all = [](std::string s) { std::ranges::sort(s); return s; };

	SECTION("with one on the surface") {
		const bool first = GENERATE(false, true);
		if (first) Deck(deck);
		Surface(RoadStopType::Bus, true);
		if (!first) Deck(deck);
		CHECK(all(Stops()) == all(std::string{d, 's'}));
		SECTION("the deck goes first") {
			REQUIRE(TakeDeck(deck));
			CHECK(Stops() == "s");
			CHECK(IsStationRoadStopTile(place));
			REQUIRE(TakeSurface());
		}
		SECTION("the surface goes first") {
			REQUIRE(TakeSurface());
			CHECK(Stops() == std::string{d});
			REQUIRE(TakeDeck(deck));
		}
		CHECK(Stops().empty());
	}

	SECTION("with one below the ground, and one on the surface too") {
		Below(RoadStopType::Bus, GENERATE(false, true));
		Deck(deck);
		CHECK(all(Stops()) == all(std::string{'b', d}));
		Surface(RoadStopType::Truck, false);
		CHECK(all(Stops()) == all(std::string{'b', d, 'S'}));
		REQUIRE(TakeDeck(deck));
		CHECK(Stops() == "bS");
		REQUIRE(TakeBelow(RoadStopType::Bus));
		CHECK(Stops() == "S");
	}
}

TEST_CASE_METHOD(StopsFixture, "After loading a stop on a bridge is the same one of its station as before", "[stops-above]")
{
	const RoadStopType deck = GENERATE(RoadStopType::Bus, RoadStopType::Truck);
	const bool first = GENERATE(false, true), old = GENERATE(false, true);
	Below(RoadStopType::Bus, false);
	if (first) Deck(deck);
	Surface(RoadStopType::Bus, false);
	if (!first) Deck(deck);
	REQUIRE(Command<Commands::BuildRoadStop>::Do(DoCommandFlag::Execute, TileXY(30, 30), 1, 1, RoadStopType::Truck, false, DiagDirection::NE, ROADTYPE_ROAD, ROADSTOP_CLASS_DFLT, 0, Join(), true).Succeeded());
	/* Whoever joins a network game is compared with it in all of this, and has to leave when anything differs. */
	auto look = []() {
		std::string s;
		for (const RoadStop *rs : RoadStop::Iterate()) s += fmt::format("{} at {}: ramp {}, type {}, {}{}{}; ", rs->index, rs->xy, rs->deck_ramp, rs->deck_stop_type, rs->IsBuried(), rs->IsDriveThroughStop(), rs->HasEntries());
		return s;
	};
	const std::string before = look();

	/* What the loader finds: the stops with what is saved of them, and nothing that is worked out anew. */
	for (RoadStop *rs : RoadStop::Iterate()) {
		if (!rs->IsDeckStop()) continue;
		const TileIndex ramp = rs->deck_ramp;
		rs->ClearDriveThrough();
		rs->status.Set(RoadStop::RoadStopStatusFlag::BaseEntry);
		rs->deck_ramp = old ? INVALID_TILE : ramp; // Older games do not say which one it is.
	}
	AfterLoadRoadStops();
	CHECK(look() == before);
}

TEST_CASE_METHOD(StopsFixture, "A row of stops on a bridge is built around those that are already there", "[stops-above]")
{
	const RoadStopType type = GENERATE(RoadStopType::Bus, RoadStopType::Truck), other = GENERATE(RoadStopType::Bus, RoadStopType::Truck);
	const TileIndex start = place - TileDiffXY(1, 0);
	auto row = [&](bool remove, RoadStopType type) {
		return Command<Commands::BridgeRoadStop>::Do(DoCommandFlag::Execute, start, 4, remove, type, remove ? StationID::Invalid() : Join(), !remove, ROADSTOP_CLASS_DFLT, 0).Succeeded();
	};
	const uint32_t &counted = Company::Get(_current_company)->infrastructure.station;

	Deck(other);
	CHECK(counted == 1);
	REQUIRE(row(false, type));
	const Station *st = Station::Get(Join());
	CHECK(counted == 4);
	CHECK(RoadStop::GetNumItems() == 4);
	CHECK(st->bridge_road_stop_tiles.size() == 4);
	CHECK(GetBridgeRoadStop(place).type == other);
	for (uint i = 0; i < 4; i++) {
		const auto entry = GetBridgeRoadStop(start + TileDiffXY(i, 0));
		REQUIRE(entry.rs != nullptr);
		CHECK(entry.type == (start + TileDiffXY(i, 0) == place ? other : type));
	}

	SECTION("and goes again as a whole") {
		REQUIRE(row(true, type));
		CHECK(RoadStop::GetNumItems() == (type == other ? 0 : 1));
		CHECK(counted == (type == other ? 0 : 1));
	}

	SECTION("and what older versions built twice is there once after loading") {
		Station *st = Station::Get(Join());
		st->IndexBridgeRoadStop(false);
		RoadStop *ghost = RoadStop::Create(place);
		ghost->deck_ramp = GetNorthernBridgeEnd(place);
		ghost->deck_stop_type = to_underlying(type);
		ghost->MakeBuriedDriveThrough();
		RoadStop **slot = type == RoadStopType::Truck ? &st->truck_stops : &st->bus_stops;
		while (*slot != nullptr) slot = &(*slot)->next;
		*slot = ghost;
		st->bridge_road_stop_tiles.insert(std::ranges::find(st->bridge_road_stop_tiles, place), place);
		st->bridge_road_stop_styles.insert(st->bridge_road_stop_styles.begin(), 0);
		const bool surface = GENERATE(false, true);
		if (surface) Surface(type, false);
		REQUIRE(RoadStop::GetNumItems() == (surface ? 6 : 5));

		for (RoadStop *rs : RoadStop::Iterate()) {
			if (rs->IsDeckStop()) rs->ClearDriveThrough();
			rs->deck_ramp = INVALID_TILE;
			rs->deck_stop_type = 0;
		}
		AfterLoadRoadStops();
		REQUIRE(RoadStop::GetNumItems() == (surface ? 5 : 4));
		CHECK(st->bridge_road_stop_tiles.size() == 4);
		CHECK(st->bridge_road_stop_styles.size() == 4);
		uint decks = 0;
		for (const RoadStop *rs : RoadStop::Iterate()) decks += rs->IsDeckStop();
		CHECK(decks == 4);
		if (surface) CHECK(RoadStop::GetByTile(place, type) != nullptr);
	}
}

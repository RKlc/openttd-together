/*
 * This file is part of OpenTTD.
 * OpenTTD is free software; you can redistribute it and/or modify it under the terms of the GNU General Public License as published by the Free Software Foundation, version 2.
 * OpenTTD is distributed in the hope that it will be useful, but WITHOUT ANY WARRANTY; without even the implied warranty of MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.
 * See the GNU General Public License for more details. You should have received a copy of the GNU General Public License along with OpenTTD. If not, see <https://www.gnu.org/licenses/old-licenses/gpl-2.0>.
 */

/** @file undo_price.cpp Tests that an undo costs what is announced, for everything that can be undone, also when the land below it goes back. */

#include "../stdafx.h"

#include "../3rdparty/catch2/catch.hpp"

#include "undo_price.h"

#include "../air.h"
#include "../air_map.h"
#include "../airport_cmd.h"
#include "../autoreplace_func.h"
#include "../autoreplace_cmd.h"
#include "../bridge.h"
#include "../buried_rail_depot.h"
#include "../cargopacket.h"
#include "../cargotype.h"
#include "../clear_map.h"
#include "../depot_base.h"
#include "../engine_base.h"
#include "../landscape_cmd.h"
#include "../map_trial.h"
#include "../network/network.h"
#include "../newgrf_airport.h"
#include "../newgrf_newsignals.h"
#include "../newgrf_object.h"
#include "../newgrf_roadstop.h"
#include "../newgrf_station.h"
#include "../object_base.h"
#include "../object_cmd.h"
#include "../rail.h"
#include "../rail_cmd.h"
#include "../road.h"
#include "../road_cmd.h"
#include "../roadstop_base.h"
#include "../roadveh.h"
#include "../scope.h"
#include "../signal_func.h"
#include "../station_base.h"
#include "../station_cmd.h"
#include "../station_func.h"
#include "../terraform_cmd.h"
#include "../town.h"
#include "../tunnel_map.h"
#include "../tunnelbridge_cmd.h"
#include "../underground_road_cmd.h"
#include "../vehicle_cmd.h"
#include "../water_cmd.h"
#include "../water_map.h"
#include "../waypoint_cmd.h"

#include "../table/strings.h"

#include <source_location>

#include "../safeguards.h"

extern AirTypeInfo _airtypes[AIRTYPE_END];

/** An empty plain two levels above the sea, so that the land below what is built can go up and down. */
class UndoPriceFixture {
protected:
	static constexpr int GROUND = 2;
	static constexpr DoCommandFlags EXECUTE{DoCommandFlag::Execute};

	AutoRestoreBackup<bool> view{_underground_rail_view, false};
	AutoRestoreBackup<int> slice{_rail_slice_level, 0};
	AutoRestoreBackup<bool> headless{_network_dedicated, true};
	AutoRestoreBackup<bool> slopes{_settings_game.construction.build_on_slopes, true};
	AutoRestoreBackup<bool> autoslope{_settings_game.construction.autoslope, true};
	AutoRestoreBackup<bool> water{_settings_game.construction.enable_remove_water, true};
	AutoRestoreBackup<uint8_t> height_limit{_settings_game.construction.map_height_limit, uint8_t{15}};
	AutoRestoreBackup<uint8_t> bridge_height{_settings_game.construction.max_bridge_height, uint8_t{16}};
	AutoRestoreBackup<uint16_t> bridge_length{_settings_game.construction.max_bridge_length, uint16_t{16}};
	AutoRestoreBackup<uint16_t> tunnel_length{_settings_game.construction.max_tunnel_length, uint16_t{64}};
	AutoRestoreBackup<uint8_t> spread{_settings_game.station.station_spread, uint8_t{32}};
	AutoRestoreBackup<bool> joining{_settings_game.station.distant_join_stations, true};
	AutoRestoreBackup<bool> custom_airports{_settings_game.station.allow_modify_airports, true};
	AutoRestoreBackup<bool> old_airports{_settings_game.station.never_expire_airports, true};
	AutoRestoreBackup<uint16_t> styles{_enabled_new_signal_styles_mask, uint16_t{1}};
	AutoRestoreBackup<CompanyID> current{_current_company, AutoRestoreBackupNoNewValueTag{}};
	AutoRestoreBackup<CompanyID> local{_local_company, AutoRestoreBackupNoNewValueTag{}};
	AutoRestoreBackup<AirTypeInfo> asphalt{_airtypes[AIRTYPE_ASPHALT], AutoRestoreBackupNoNewValueTag{}};
	AutoRestoreBackup<BridgeSpec> bridge_spec{_bridge[0], AutoRestoreBackupNoNewValueTag{}};
	SavedRandomSeeds saved_seeds;
	Company *company;
	std::optional<DifferentPrices> prices;

	UndoPriceFixture()
	{
		SaveRandomSeeds(&this->saved_seeds);
		AllocateMap(64, 64);
		for (TileIndex tile : TileArea(TileXY(5, 5), 50, 50)) SetTileHeight(tile, GROUND);
		for (TileIndex tile : TileArea(TileXY(4, 4), 52, 52)) if (TileHeight(tile) == 0) SetTileHeight(tile, 1);
		ClearBlueprintUndoStack();
		if (GetRailTypeInfo(RAILTYPE_RAIL)->label.Empty()) ResetRailTypes();
		if (GetRoadTypeInfo(ROADTYPE_ROAD)->label.Empty()) ResetRoadTypes();
		if (StationClass::GetClassCount() == 0) StationClass::Reset();
		if (RoadStopClass::GetClassCount() == 0) RoadStopClass::Reset();
		if (ObjectSpec::Count() == 0) ResetObjects();
		AirportSpec::ResetAirports();
		_airtypes[AIRTYPE_ASPHALT].build_on_water = false;
		_airtypes[AIRTYPE_ASPHALT].heliport_availability = true;
		_airtypes[AIRTYPE_ASPHALT].max_num_runways = 4;
		_airtypes[AIRTYPE_ASPHALT].min_runway_length = 1;
		this->company = Company::Create();
		_current_company = _local_company = this->company->index;
		this->prices.emplace();
		this->company->clear_limit = this->company->terraform_limit = UINT32_MAX;
		this->company->avail_railtypes.Set(RAILTYPE_RAIL);
		this->company->avail_roadtypes = {ROADTYPE_ROAD, ROADTYPE_TRAM};
		Town::Create(TileXY(60, 60));
		RebuildTownKdtree();
		RebuildStationKdtree();
		_bridge[0].avail_year = CalTime::MIN_YEAR;
		_bridge[0].min_length = 1;
		_bridge[0].max_length = 16;
		ClrBit(_bridge[0].ctrl_flags, BSCF_INVALID_PILLAR_FLAGS);
		std::ranges::fill(_bridge[0].pillar_flags, BPPF_ALL_CORNERS);
	}

	~UndoPriceFixture()
	{
		UpdateSignalsInBuffer();
		this->prices.reset();
		ClearBlueprintUndoStack();
		_buried_tracks.clear();
		_buried_roads.clear();
		_unfinished_portals.clear();
		_unfinished_road_portals.clear();
		_underground_corners.clear();
		_vehicle_pool.CleanPool();
		_station_pool.CleanPool();
		_roadstop_pool.CleanPool();
		_depot_pool.CleanPool();
		_object_pool.CleanPool();
		_town_pool.CleanPool();
		_company_pool.CleanPool();
		RebuildStationKdtree();
		RebuildTownKdtree();
		DeallocateMap();
		RestoreRandomSeeds(this->saved_seeds);
	}

	static void Build(const CommandCost &ret, std::source_location where = std::source_location::current())
	{
		CAPTURE(where.line(), ret.GetErrorMessage().base());
		REQUIRE(ret.Succeeded());
	}

	static void Rail(TileIndex from, TileIndex to, Track track)
	{
		Build(Command<Commands::BuildRailLong>::Do(EXECUTE, to, from, RAILTYPE_RAIL, track, BuildRailTrackFlags{}, false));
	}

	static void Road(TileIndex from, TileIndex to, Axis axis, RoadType type = ROADTYPE_ROAD)
	{
		Build(Command<Commands::BuildRoadLong>::Do(EXECUTE, to, from, type, axis, DisallowedRoadDirections{}, false, true, false));
	}

	static void Signal(TileIndex tile, Track track)
	{
		Build(Command<Commands::BuildSignal>::Do(EXECUTE, tile, track, SignalType::Path, SignalVariant::Electric, 0, 1, BuildSignalFlags::None, SignalCycleGroups{}, 0, 0));
	}

	/** Shape two slopes that face each other, a hill between them. */
	static void Hill(TileIndex first, uint length)
	{
		for (uint x = 1; x < length; ++x) for (uint y = 0; y < 3; ++y) SetTileHeight(TileAddXY(first, x, y), GROUND + 1);
	}

	/** Get what an undo of a step takes back, with the land below it at another height. */
	static BlueprintUndoData TakeBack(const BlueprintUndoRecord &record, int height)
	{
		BlueprintUndoData data;
		data.built = record.built;
		data.underground_level = record.underground_level;
		data.portals = record.portals;
		data.restore_terrain = true;
		data.built.corner_heights.assign(static_cast<size_t>(record.built.width + 1) * (record.built.height + 1), height);
		return data;
	}

	/**
	 * Undo all steps, the newest first. All of them are looked at before, each in the land as the ones before it leave it.
	 * @param height The height that the land gets below each of them.
	 */
	void UndoAll(int height)
	{
		const std::vector<BlueprintUndoRecord> steps(GetBlueprintUndoStack().rbegin(), GetBlueprintUndoStack().rend());
		REQUIRE_FALSE(steps.empty());
		const WorldBeforeUndo before;
		std::vector<std::optional<Money>> announced;
		{
			MapTrial trial;
			for (const BlueprintUndoRecord &step : steps) {
				const CommandCost ret = Command<Commands::UndoBlueprintPaste>::Do({}, step.origin, TakeBack(step, height));
				announced.push_back(ret.Succeeded() ? std::optional<Money>{ret.GetCost()} : std::nullopt);
			}
		}
		CHECK(before == WorldBeforeUndo());
		uint land_moved = 0;
		for (size_t i = 0; i < steps.size(); ++i) {
			const BlueprintUndoData data = TakeBack(steps[i], height);
			const CommandCost ret = Command<Commands::UndoBlueprintPaste>::Do(DoCommandFlag::Execute, steps[i].origin, data);
			CAPTURE(i, ret.GetErrorMessage().base());
			CHECK((ret.Succeeded() ? std::optional<Money>{ret.GetCost()} : std::nullopt) == announced[i]);
			CHECK(ret.Succeeded());
			land_moved += TileHeight(steps[i].origin) == static_cast<uint>(height);
		}
		CHECK(land_moved > 0);
		CHECK(_buried_tracks.empty());
		CHECK(_buried_roads.empty());
	}
};

TEST_CASE_METHOD(UndoPriceFixture, "Undo - everything above the ground costs what is announced, also when the land goes back", "[blueprint][undo][undo-price]")
{
	const int height = GENERATE(GROUND - 1, GROUND, GROUND + 1);
	CAPTURE(height);
	const TileIndex at = TileXY(20, 20);
	const auto to = [at](int x, int y) { return TileAddXY(at, x, y); };

	SECTION("track with a crossing, signals and a depot") {
		Rail(at, to(6, 0), TRACK_X);
		Rail(to(3, -2), to(3, 2), TRACK_Y);
		Build(Command<Commands::BuildRail>::Do(EXECUTE, to(1, 1), RAILTYPE_RAIL, TRACK_UPPER, BuildRailTrackFlags{}));
		Build(Command<Commands::BuildRail>::Do(EXECUTE, to(1, 1), RAILTYPE_RAIL, TRACK_LOWER, BuildRailTrackFlags{}));
		for (Track track : {TRACK_UPPER, TRACK_LOWER}) Signal(to(1, 1), track);
		Signal(to(1, 0), TRACK_X);
		Signal(to(5, 0), TRACK_X);
		Build(Command<Commands::BuildRailDepot>::Do(EXECUTE, to(5, 1), RAILTYPE_RAIL, DiagDirection::NW, DepotDesign::Track, BuildRailDepotFlags::None));
	}
	SECTION("platforms, and a waypoint on a track") {
		Build(Command<Commands::BuildRailStation>::Do(EXECUTE, at, RAILTYPE_RAIL, Axis::X, 2, 3, STAT_CLASS_DFLT, 0, NEW_STATION, true));
		Rail(to(0, 4), to(4, 4), TRACK_X);
		Build(Command<Commands::BuildRailWaypoint>::Do(EXECUTE, to(2, 4), Axis::X, 1, 1, STAT_CLASS_WAYP, 0, NEW_STATION, true));
	}
	SECTION("platforms on track that runs from corner to corner") {
		const RailPlatformPosition first{at, TRACKDIR_UPPER_E};
		const RailPlatformPosition last = first.Next().Next();
		Rail(first.tile, last.tile, first.GetTrack());
		Build(Command<Commands::BuildRail>::Do(EXECUTE, at, RAILTYPE_RAIL, TRACK_LOWER, BuildRailTrackFlags{}));
		Signal(at, TRACK_LOWER);
		Build(Command<Commands::BuildDiagonalRailStation>::Do(EXECUTE, first.tile, last.tile, first.GetTrack(), NEW_STATION, true));
	}
	SECTION("road with a tram track, a level crossing, stops, a waypoint and a depot") {
		Road(at, to(6, 0), Axis::X);
		Road(to(2, -2), to(2, 2), Axis::Y);
		Road(to(3, 0), to(6, 0), Axis::X, ROADTYPE_TRAM);
		Rail(to(5, -1), to(5, 1), TRACK_Y);
		Build(Command<Commands::BuildRoadStop>::Do(EXECUTE, to(3, 0), 1, 1, RoadStopType::Bus, true, DiagDirection::SW, ROADTYPE_ROAD, ROADSTOP_CLASS_DFLT, 0, NEW_STATION, true));
		Build(Command<Commands::BuildRoadStop>::Do(EXECUTE, to(1, 1), 1, 1, RoadStopType::Truck, false, DiagDirection::NW, ROADTYPE_ROAD, ROADSTOP_CLASS_DFLT, 0, NEW_STATION, true));
		Build(Command<Commands::BuildRoadWaypoint>::Do(EXECUTE, to(1, 0), Axis::X, 1, 1, ROADSTOP_CLASS_WAYP, 0, NEW_STATION, true));
		Build(Command<Commands::BuildRoadDepot>::Do(EXECUTE, to(4, 1), ROADTYPE_ROAD, DiagDirection::NW));
	}
	SECTION("a stop that brings its own road") {
		Build(Command<Commands::BuildRoadStop>::Do(EXECUTE, at, 3, 1, RoadStopType::Bus, true, DiagDirection::SW, ROADTYPE_ROAD, ROADSTOP_CLASS_DFLT, 0, NEW_STATION, true));
	}
	SECTION("an airport") {
		_settings_game.station.allow_modify_airports = false;
		Build(Command<Commands::BuildAirport>::Do(EXECUTE, at, AT_SMALL, 0, AIRTYPE_ASPHALT, DiagDirection::Begin, StationID::Invalid(), true));
	}
	SECTION("single tiles of an airport") {
		BlueprintPasteData data;
		data.blueprint.width = data.blueprint.height = 3;
		BlueprintAirport airport{{0, 0}, AT_CUSTOM, 0, 0, AIRTYPE_ASPHALT, 3, 3, StationID{0}, {}};
		for (int16_t y = 0; y < 3; ++y) {
			for (int16_t x = 0; x < 3; ++x) airport.tiles.push_back({{x, y}, ATTG_DEFAULT_GFX, uint8_t(ATT_SIMPLE_TRACK << 4), 0x80, 0});
		}
		data.blueprint.airports.push_back(airport);
		data.blueprint.corner_heights.assign(4 * 4, GROUND);
		Build(Command<Commands::PasteBlueprint>::Do(EXECUTE, at, data));
	}
	SECTION("a canal with a depot for ships and a buoy") {
		Build(Command<Commands::BuildCanal>::Do(EXECUTE, to(5, 0), at, WaterClass::Canal, false));
		Build(Command<Commands::BuildShipDepot>::Do(EXECUTE, at, Axis::X, false));
		Build(Command<Commands::BuildBuoy>::Do(EXECUTE, to(4, 0)));
	}
	SECTION("a tunnel for trains") {
		Hill(at, 5);
		Build(Command<Commands::BuildTunnel>::Do(EXECUTE, at, TransportType::Rail, RAILTYPE_RAIL));
	}
	SECTION("a tunnel for a road") {
		Hill(at, 5);
		Build(Command<Commands::BuildTunnel>::Do(EXECUTE, at, TransportType::Road, ROADTYPE_ROAD));
	}
	SECTION("a bridge over a track") {
		Rail(to(3, -1), to(3, 1), TRACK_Y);
		for (TileIndex ramp : {at, to(6, 0)}) for (TileIndex corner : TileArea(ramp, 2, 2)) SetTileHeight(corner, GROUND + 1);
		Build(Command<Commands::BuildBridge>::Do(EXECUTE, to(6, 0), at, TransportType::Road, 0, ROADTYPE_ROAD, BuildBridgeFlags::None));
	}
	this->UndoAll(height);
}

TEST_CASE_METHOD(UndoPriceFixture, "Undo - everything below the ground costs what is announced, also when the land goes back", "[blueprint][undo][undo-price]")
{
	const int height = GENERATE(0, GROUND, GROUND + 1);
	CAPTURE(height);
	const TileIndex at = TileXY(20, 20);
	const auto to = [at](int x, int y) { return TileAddXY(at, x, y); };
	const int16_t level = GENERATE(0, -3);
	_underground_rail_view = true;
	_rail_slice_level = level;

	SECTION("track with signals, platforms and a depot") {
		Build(Command<Commands::BuriedTrack>::Do(EXECUTE, to(8, 0), at, RAILTYPE_RAIL, TRACK_X, level, false));
		Build(Command<Commands::BuriedTrack>::Do(EXECUTE, to(4, 2), to(4, -2), RAILTYPE_RAIL, TRACK_Y, level, false));
		Build(Command<Commands::BuriedSignal>::Do(EXECUTE, to(2, 0), to(2, 0), level, TRACK_X, to_underlying(SignalType::Path), to_underlying(SignalVariant::Electric), 1, false, 0, false, SignalDragFlags{}));
		Build(Command<Commands::BuriedFacility>::Do(EXECUTE, to(6, 0), to(9, 0), level, Axis::X, STAT_CLASS_DFLT, 0, RAILTYPE_RAIL, NEW_STATION, true, INVALID_TRACK));
		Build(Command<Commands::BuildBuriedRailDepot>::Do(EXECUTE, to(2, 2), level, RAILTYPE_RAIL, DiagDirection::NW, DepotDesign::Track));
	}
	SECTION("platforms on track that runs from corner to corner") {
		const RailPlatformPosition first{at, TRACKDIR_UPPER_E};
		const RailPlatformPosition last = first.Next().Next();
		Build(Command<Commands::BuriedTrack>::Do(EXECUTE, last.tile, first.tile, RAILTYPE_RAIL, first.GetTrack(), level, false));
		Build(Command<Commands::BuriedTrack>::Do(EXECUTE, at, at, RAILTYPE_RAIL, TRACK_LOWER, level, false));
		Build(Command<Commands::BuriedFacility>::Do(EXECUTE, first.tile, last.tile, level, Axis::X, STAT_CLASS_DFLT, 0, RAILTYPE_RAIL, NEW_STATION, true, first.GetTrack()));
	}
	SECTION("road with stops and a depot") {
		Build(Command<Commands::BuriedRoad>::Do(EXECUTE, to(6, 0), at, to_underlying(ROADTYPE_ROAD), ROAD_X.base(), level, false, DRD_NONE));
		Build(Command<Commands::BuriedRoadStation>::Do(EXECUTE, to(2, 0), to(2, 0), level, 1, to_underlying(ROADTYPE_ROAD), to_underlying(RoadStopType::Bus), to_underlying(DiagDirection::SW), false,
				ROADSTOP_CLASS_DFLT, 0, NEW_STATION));
		Build(Command<Commands::BuriedRoadStation>::Do(EXECUTE, to(8, 0), to(8, 0), level, 2, to_underlying(ROADTYPE_ROAD), to_underlying(RoadStopType::Truck), to_underlying(DiagDirection::NE), false,
				ROADSTOP_CLASS_DFLT, 0, NEW_STATION));
		Build(Command<Commands::BuildBuriedRoadDepot>::Do(EXECUTE, to(4, 2), level, ROADTYPE_ROAD, DiagDirection::NW));
	}
	this->UndoAll(height);
}

TEST_CASE_METHOD(UndoPriceFixture, "Undo - the mouths of a tunnel cost what is announced, also when the land goes back", "[blueprint][undo][undo-price]")
{
	const int height = GENERATE(GROUND - 1, GROUND, GROUND + 1);
	const bool road = GENERATE(false, true);
	CAPTURE(height, road);
	const TileIndex at = TileXY(20, 20);
	const auto to = [at](int x) { return TileAddXY(at, x, 0); };
	Hill(at, 5);
	for (TileIndex mouth : {at, to(4)}) {
		Build(road ? Command<Commands::RoadUndergroundPortal>::Do(EXECUTE, mouth, to_underlying(ROADTYPE_ROAD), INT16_MIN) : Command<Commands::UndergroundPortal>::Do(EXECUTE, mouth, RAILTYPE_RAIL, INT16_MIN));
	}
	Build(road ? Command<Commands::BuriedRoad>::Do(EXECUTE, to(3), to(1), to_underlying(ROADTYPE_ROAD), ROAD_X.base(), GROUND, false, DRD_NONE) :
			Command<Commands::BuriedTrack>::Do(EXECUTE, to(3), to(1), RAILTYPE_RAIL, TRACK_X, GROUND, false));
	/* What was built below the ground goes first: the mouths came before it. */
	this->UndoAll(height);
	CHECK(_unfinished_portals.empty());
	CHECK(_unfinished_road_portals.empty());
}

TEST_CASE_METHOD(UndoPriceFixture, "Undo - one dock of a station goes and the other one stays, for the price that is announced", "[blueprint][undo][undo-price][dock]")
{
	const bool lower = GENERATE(false, true);
	const TileIndex first = TileXY(20, 20), second = TileXY(20, 24);
	StationID station = NEW_STATION;
	for (TileIndex land : {first, second}) {
		for (TileIndex corner : TileArea(TileAddXY(land, 1, 0), 1, 2)) SetTileHeight(corner, GROUND - 1);
		for (TileIndex corner : TileArea(TileAddXY(land, 2, -1), 4, 4)) SetTileHeight(corner, GROUND - 1);
		for (int x : {1, 2, 3}) MakeCanal(TileAddXY(land, x, 0), _current_company, 0);
		SetTileHeight(land, GROUND);
		SetTileHeight(TileAddXY(land, 0, 1), GROUND);
		REQUIRE(GetInclinedSlopeDirection(GetTileSlope(land)) == DiagDirection::NE);
		Build(Command<Commands::BuildDock>::Do(EXECUTE, land, station, true));
		station = GetStationIndex(land);
	}
	REQUIRE(GetStationIndex(first) == GetStationIndex(second));
	const BlueprintUndoRecord record = *GetBlueprintUndoRecord();
	BlueprintUndoData data = TakeBack(record, GROUND);
	if (lower) {
		/* The shore below the other one would go down. It is in the way there, and it stays. */
		data.restore_terrain = true;
		data.built.width = 3;
		data.built.height = 5;
		data.built.corner_heights.clear();
		for (TileIndex corner : TileArea(first, 4, 6)) data.built.corner_heights.push_back(TileHeight(corner));
		data.built.corner_heights[0] = data.built.corner_heights[4] = GROUND - 1;
		data.built.docks.front().offset = {0, 4};
		UndoForAnnouncedPrice(first, data);
		CHECK(TileHeight(first) == GROUND);
	} else {
		CHECK(UndoForAnnouncedPrice(record.origin, data).Succeeded());
	}
	CHECK(IsDockTile(first));
	CHECK_FALSE(IsDockTile(second));
}

TEST_CASE_METHOD(UndoPriceFixture, "Undo - platforms and stops on a bridge go with it for the price that is announced", "[blueprint][undo][undo-price][bridge]")
{
	const bool rail = GENERATE(false, true);
	const int height = GENERATE(GROUND - 1, GROUND);
	CAPTURE(rail, height);
	const TileIndex source = TileXY(10, 10), end = TileXY(17, 10), target = TileXY(30, 30);
	const auto raise = [](TileIndex north) {
		for (TileIndex ramp : {north, TileAddXY(north, 7, 0)}) for (TileIndex corner : TileArea(ramp, 2, 2)) SetTileHeight(corner, GROUND + 1);
	};
	raise(source);
	raise(target);
	Build(Command<Commands::BuildBridge>::Do(EXECUTE, end, source, rail ? TransportType::Rail : TransportType::Road, 0, 0, BuildBridgeFlags::None));
	for (int x : {2, 3, 5}) {
		const TileIndex deck = TileAddXY(source, x, 0);
		Build(rail ? Command<Commands::BridgePlatform>::Do(EXECUTE, deck, 1, false, StationID::Invalid(), true, STAT_CLASS_DFLT, 0, 1) :
				Command<Commands::BridgeRoadStop>::Do(EXECUTE, deck, 1, false, RoadStopType::Bus, StationID::Invalid(), true, ROADSTOP_CLASS_DFLT, 0));
	}
	Blueprint bp;
	REQUIRE(CopyAreaToBlueprint(TileArea(source, end), bp) == 4);
	ClearBlueprintUndoStack();
	Build(Command<Commands::PasteBlueprint>::Do(EXECUTE, target, PrepareBlueprintPaste(bp, {}, INVALID_RAILTYPE)));
	REQUIRE(IsBridgeTile(target));
	this->UndoAll(height);
	CHECK(IsTileType(target, TileType::Clear));
	CHECK(IsBridgeTile(source));
}

TEST_CASE_METHOD(UndoPriceFixture, "Undo - the test of an undo leaves a step alone that is being recorded", "[blueprint][undo][undo-price]")
{
	Rail(TileXY(20, 20), TileXY(24, 20), TRACK_X);
	const BlueprintUndoRecord step = *GetBlueprintUndoRecord();
	BeginBlueprintUndoGroup();
	RecordBlueprintUndoRailTrack(TileXY(30, 30), TRACK_X, RAILTYPE_RAIL);
	CHECK(Command<Commands::UndoBlueprintPaste>::Do({}, step.origin, TakeBack(step, GROUND)).Succeeded());
	EndBlueprintUndoGroup(true);
	CHECK(GetBlueprintUndoStack().size() == 2);
}

TEST_CASE_METHOD(UndoPriceFixture, "Airport - nothing is added to the landing place of an oil rig", "[airport]")
{
	const TileIndex rig = TileXY(20, 20), beside = TileXY(22, 20);
	Station *st = Station::Create(rig);
	st->owner = _current_company; // Not the owner is to be the reason.
	st->facilities = {StationFacility::Airport, StationFacility::Dock};
	st->rect.BeforeAddTile(rig, StationRect::ADD_FORCE);
	MakeOilrig(rig, st->index, WaterClass::Sea);
	st->airport.type = AT_OILRIG;
	st->airport.air_type = AIRTYPE_ASPHALT;
	st->airport.Add(rig);
	for (DoCommandFlags flags : {DoCommandFlags{}, EXECUTE}) {
		const CommandCost tiles = Command<Commands::AddRemoveAirportTiles>::Do(flags, beside, beside, true, AIRTYPE_ASPHALT, st->index, true);
		CHECK(tiles.Failed());
		CHECK(tiles.GetErrorMessage() == STR_ERROR_TOO_CLOSE_TO_ANOTHER_AIRPORT);
		CHECK(Command<Commands::BuildAirport>::Do(flags, beside, AT_SMALL, 0, AIRTYPE_ASPHALT, DiagDirection::Begin, st->index, true).Failed());
	}
	CHECK(IsTileType(beside, TileType::Clear));
	CHECK(st->airport.w == 1);
}

TEST_CASE_METHOD(UndoPriceFixture, "Autoreplace - a road vehicle that is renewed with its load has the weight of that load at once", "[autoreplace]")
{
	SetupCargoForClimate(LandscapeType::Temperate);
	const auto clean = scope_guard([] {
		_vehicle_pool.CleanPool();
		_cargopacket_pool.CleanPool();
		_engine_pool.CleanPool();
	});
	const TileIndex depot = TileXY(20, 20);
	Build(Command<Commands::BuildRoadDepot>::Do(EXECUTE, depot, ROADTYPE_ROAD, DiagDirection::NW));
	AutoRestoreBackup<UnitID> road_vehicles{_settings_game.vehicle.max_roadveh, UnitID{10}};
	std::vector<EngineID> engines;
	for (uint8_t weight : {uint8_t{20}, uint8_t{40}}) {
		Engine *e = Engine::Create(VehicleType::Road, 0);
		e->info.climates = LandscapeTypes{LandscapeType::Temperate};
		e->info.cargo_type = GetCargoTypeByLabel(CT_COAL);
		e->info.refit_mask = {};
		e->info.base_life = CalTime::YearDelta{15};
		e->VehInfo<RoadVehicleInfo>().roadtype = ROADTYPE_ROAD;
		e->VehInfo<RoadVehicleInfo>().capacity = 20;
		e->VehInfo<RoadVehicleInfo>().weight = weight;
		e->VehInfo<RoadVehicleInfo>().max_speed = 100;
		e->company_avail.Set(this->company->index);
		engines.push_back(e->index);
	}
	const CommandCost built = Command<Commands::BuildVehicle>::Do(EXECUTE, depot, engines[0], false, INVALID_CARGO, ClientID::Invalid);
	Build(built);
	RoadVehicle *v = RoadVehicle::Get(*built.GetResultData<VehicleID>());
	v->cargo.Append(CargoPacket::Create(uint16_t{16}, uint16_t{0}, StationID::Invalid(), depot, Money{0}));
	v->CargoChanged();
	const uint32_t weight_before = v->gcache.cached_weight;

	Build(AddEngineReplacementForCompany(this->company, engines[0], engines[1], ALL_GROUP, false, EXECUTE));
	const CommandCost renewed = Command<Commands::AutoreplaceVehicle>::Do(EXECUTE, v->index, false);
	Build(renewed);
	const RoadVehicle *front = nullptr;
	for (const RoadVehicle *u : RoadVehicle::IterateFrontOnly()) front = u;
	REQUIRE(front != nullptr);
	REQUIRE(front->engine_type == engines[1]);
	REQUIRE(front->cargo.TotalCount() == 16);
	CHECK(front->gcache.cached_weight == weight_before + 5); // It is heavier itself by 20 quarters of a ton.
	RemoveAllEngineReplacementForCompany(this->company);
}

/*
 * This file is part of OpenTTD.
 * OpenTTD is free software; you can redistribute it and/or modify it under the terms of the GNU General Public License as published by the Free Software Foundation, version 2.
 * OpenTTD is distributed in the hope that it will be useful, but WITHOUT ANY WARRANTY; without even the implied warranty of MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.
 * See the GNU General Public License for more details. You should have received a copy of the GNU General Public License along with OpenTTD. If not, see <https://www.gnu.org/licenses/old-licenses/gpl-2.0>.
 */

/** @file building_joint.cpp Tests of the pieces of road and track that join a new building to what is in front of it. */

#include "../stdafx.h"

#include "../3rdparty/catch2/catch.hpp"

#include "../blueprint.h"
#include "../building_joint.h"
#include "../command_func.h"
#include "../company_base.h"
#include "../company_func.h"
#include "../core/backup_type.hpp"
#include "../depot_base.h"
#include "../depot_design.h"
#include "../landscape_cmd.h"
#include "../map_func.h"
#include "../network/network.h"
#include "../newgrf_newsignals.h"
#include "../newgrf_roadstop.h"
#include "../newgrf_station.h"
#include "../openttd.h"
#include "../order_base.h"
#include "../rail.h"
#include "../rail_cmd.h"
#include "../rail_map.h"
#include "../road.h"
#include "../road_cmd.h"
#include "../road_map.h"
#include "../roadstop_base.h"
#include "../roadveh.h"
#include "../settings_type.h"
#include "../signal_func.h"
#include "../station_base.h"
#include "../station_cmd.h"
#include "../station_kdtree.h"
#include "../town.h"
#include "../town_kdtree.h"
#include "../track_func.h"
#include "../train.h"
#include "../tunnelbridge_cmd.h"
#include "../underground_road.h"
#include "../underground_road_cmd.h"
#include "../vehicle_func.h"

#include "table/strings.h"

#include "../safeguards.h"

namespace {

/** A flat map, and a player whose company can build roads and tracks. */
class JointFixture {
	AutoRestoreBackup<bool> headless{_network_dedicated, true};
	AutoRestoreBackup<CompanyID> current{_current_company, OWNER_NONE};
	AutoRestoreBackup<CompanyID> local{_local_company, OWNER_NONE};
	AutoRestoreBackup<uint8_t> money_on_the_map{_extra_display_opt, 0};
	AutoRestoreBackup<uint8_t> time_of_messages{_settings_client.gui.errmsg_duration, 0};
	AutoRestoreBackup<bool> keep_tool{_settings_client.gui.persistent_buildingtools, true};
	AutoRestoreBackup<bool> sound{_settings_client.sound.confirm, false};
	AutoRestoreBackup<uint8_t> height_limit{_settings_game.construction.map_height_limit, 30};
	AutoRestoreBackup<uint8_t> spread{_settings_game.station.station_spread, 12};

protected:
	CompanyID ours, theirs;

	JointFixture()
	{
		AllocateMap(64, 64);
		if (GetRailTypeInfo(RAILTYPE_RAIL)->label.Empty()) ResetRailTypes();
		if (GetRoadTypeInfo(ROADTYPE_ROAD)->label.Empty()) ResetRoadTypes();
		if (StationClass::GetClassCount() == 0) StationClass::Reset();
		if (RoadStopClass::GetClassCount() == 0) RoadStopClass::Reset();
		ResetVehicleHash();
		ClearBlueprintUndoStack();
		ClearBuildingJoints();
		for (CompanyID *id : {&theirs, &ours}) {
			Company *company = Company::Create();
			company->money = 10000000;
			company->clear_limit = company->terraform_limit = UINT32_MAX;
			company->avail_railtypes.Set(RAILTYPE_RAIL);
			company->avail_roadtypes = {ROADTYPE_ROAD, ROADTYPE_TRAM};
			*id = company->index;
		}
		_current_company = _local_company = ours;
		Town::Create(TileXY(50, 50));
		RebuildStationKdtree();
		RebuildTownKdtree();
	}

	~JointFixture()
	{
		ClearBuildingJoints();
		UpdateSignalsInBuffer();
		ClearBlueprintUndoStack();
		_vehicle_pool.CleanPool();
		ResetVehicleHash();
		_station_pool.CleanPool();
		_roadstop_pool.CleanPool();
		_depot_pool.CleanPool();
		_town_pool.CleanPool();
		_company_pool.CleanPool();
		RebuildStationKdtree();
		RebuildTownKdtree();
		_buried_roads.clear();
		DeallocateMap();
	}

	static void Road(TileIndex tile, RoadBits bits, RoadType roadtype = ROADTYPE_ROAD)
	{
		REQUIRE(Command<Commands::BuildRoad>::Do(DoCommandFlag::Execute, tile, bits, roadtype, {}, TownID::Invalid(), BuildRoadFlags{}).Succeeded());
	}

	static void Track_(TileIndex tile, Track track)
	{
		REQUIRE(Command<Commands::BuildRail>::Do(DoCommandFlag::Execute, tile, RAILTYPE_RAIL, track, BuildRailTrackFlags::None).Succeeded());
	}

	/** Build it as a click of the player does. */
	static void RoadDepot(TileIndex tile, DiagDirection door, RoadType roadtype = ROADTYPE_ROAD)
	{
		REQUIRE(Command<Commands::BuildRoadDepot>::Post(STR_ERROR_CAN_T_BUILD_ROAD_DEPOT, CommandCallback::RoadDepot, tile, roadtype, door));
	}

	static void TrainDepot(TileIndex tile, DiagDirection door)
	{
		REQUIRE(Command<Commands::BuildRailDepot>::Post(STR_ERROR_CAN_T_BUILD_TRAIN_DEPOT, CommandCallback::RailDepot, tile, RAILTYPE_RAIL, door, DepotDesign::Shed, BuildRailDepotFlags::None));
	}

	/** Something that stands on the road. */
	RoadVehicle *Lorry(TileIndex tile)
	{
		RoadVehicle *lorry = RoadVehicle::Create();
		lorry->owner = theirs;
		lorry->SetFrontEngine();
		lorry->roadtype = ROADTYPE_ROAD;
		lorry->state = to_underlying(TRACKDIR_X_NE);
		Move(lorry, tile);
		return lorry;
	}

	Train *Engine(TileIndex tile, Track track)
	{
		Train *engine = Train::Create();
		engine->owner = theirs;
		engine->SetFrontEngine();
		engine->track = TrackToTrackBits(track);
		Move(engine, tile);
		return engine;
	}

	static void Move(Vehicle *v, TileIndex tile)
	{
		v->tile = tile;
		v->x_pos = TileX(tile) * TILE_SIZE + TILE_SIZE / 2;
		v->y_pos = TileY(tile) * TILE_SIZE + TILE_SIZE / 2;
		v->UpdatePosition();
	}

	static bool HasRoad(TileIndex tile, DiagDirection dir, RoadType roadtype = ROADTYPE_ROAD) { return GetRoadBits(tile, GetRoadTramType(roadtype)).All(DiagDirToRoadBits(dir)); }

	/** Draw a road from the one tile to the other, as the player does. */
	static void DrawRoad(TileIndex from, TileIndex to, bool half_begin = false, bool half_end = true, RoadType roadtype = ROADTYPE_ROAD)
	{
		REQUIRE(Command<Commands::BuildRoadLong>::Post(STR_ERROR_CAN_T_BUILD_ROAD_HERE, CommandCallback::ExternalRoadLong, to, from, roadtype, TileY(from) == TileY(to) ? Axis::X : Axis::Y, {}, half_begin, half_end, false));
	}

	/** Below the ground. */
	static constexpr int16_t LEVEL = -2;

	static void DrawBuriedRoad(TileIndex from, TileIndex to)
	{
		REQUIRE(Command<Commands::BuildLongBuriedRoad>::Post(STR_ERROR_CAN_T_BUILD_ROAD_HERE, CommandCallback::BuriedRoadLong, to, from, static_cast<uint8_t>(ROADTYPE_ROAD),
				static_cast<uint8_t>(TileY(from) == TileY(to) ? Axis::X : Axis::Y), false, true, false, LEVEL, {}));
	}

	static void BuriedDepot(TileIndex tile, DiagDirection door)
	{
		REQUIRE(Command<Commands::BuildBuriedRoadDepot>::Post(STR_ERROR_CAN_T_BUILD_ROAD_DEPOT, CommandCallback::BuriedRoadDepot, tile, LEVEL, ROADTYPE_ROAD, door));
	}

	static void BuriedStop(TileIndex tile, DiagDirection dir, bool drive_through)
	{
		REQUIRE(Command<Commands::BuriedRoadStation>::Post(STR_ERROR_CAN_T_BUILD_TRUCK_STATION, CommandCallback::BuriedRoadStop, tile, tile, LEVEL, drive_through ? 1 : 2, static_cast<uint8_t>(ROADTYPE_ROAD),
				static_cast<uint8_t>(RoadStopType::Truck), static_cast<uint8_t>(dir), false, ROADSTOP_CLASS_DFLT, 0, NEW_STATION));
	}

	static bool HasBuriedRoad(TileIndex tile, DiagDirection dir)
	{
		const auto it = _buried_roads.find({LEVEL, tile});
		return it != _buried_roads.end() && static_cast<RoadBits>(it->second.bits).All(DiagDirToRoadBits(dir));
	}

	static void Wait(uint tries = 3) { for (uint i = 0; i < tries; i++) RetryBuildingJoints(); }
};

} // namespace

TEST_CASE_METHOD(JointFixture, "A depot is joined to the road before its door", "[joint]")
{
	const DiagDirection door = GENERATE(DiagDirection::NE, DiagDirection::SE, DiagDirection::SW, DiagDirection::NW);
	const RoadType roadtype = GENERATE(ROADTYPE_ROAD, ROADTYPE_TRAM);
	CAPTURE(door, roadtype);
	const TileIndex depot = TileXY(20, 20), road = TileAddByDiagDir(depot, door);
	const RoadBits along = AxisToRoadBits(OtherAxis(DiagDirToAxis(door)));

	SECTION("a free road") {
		Road(road, along, roadtype);
		RoadDepot(depot, door, roadtype);
		CHECK(HasRoad(road, ReverseDiagDir(door), roadtype));
		CHECK(CountWaitingBuildingJoints() == 0);
	}
	SECTION("a lorry is just passing") {
		Road(road, along, roadtype);
		RoadVehicle *lorry = Lorry(road);
		RoadDepot(depot, door, roadtype);
		CHECK(IsRoadDepotTile(depot));
		CHECK(!HasRoad(road, ReverseDiagDir(door), roadtype));
		CHECK(CountWaitingBuildingJoints() == 1);
		Wait(100);
		CHECK(!HasRoad(road, ReverseDiagDir(door), roadtype));
		CHECK(CountWaitingBuildingJoints() == 1);
		Move(lorry, TileAddByDiagDir(road, ChangeDiagDir(door, DiagDirDiff::Right90)));
		Wait();
		CHECK(HasRoad(road, ReverseDiagDir(door), roadtype));
		CHECK(CountWaitingBuildingJoints() == 0);
	}
	SECTION("no road at all") {
		RoadDepot(depot, door, roadtype);
		CHECK(CountWaitingBuildingJoints() == 0);
	}
	SECTION("only the other kind of road") {
		Road(road, along, roadtype == ROADTYPE_ROAD ? ROADTYPE_TRAM : ROADTYPE_ROAD);
		RoadDepot(depot, door, roadtype);
		CHECK(CountWaitingBuildingJoints() == 0);
		CHECK(!HasTileRoadType(road, GetRoadTramType(roadtype)));
	}
}

TEST_CASE_METHOD(JointFixture, "A piece that can never be laid is not tried for ever", "[joint]")
{
	const TileIndex depot = TileXY(20, 20), road = TileXY(20, 21);
	REQUIRE(Command<Commands::BuildRoad>::Do(DoCommandFlag::Execute, road, AxisToRoadBits(Axis::X), ROADTYPE_ROAD, DisallowedRoadDirections{DisallowedRoadDirection::Northbound}, TownID::Invalid(), BuildRoadFlags{}).Succeeded());
	RoadDepot(depot, DiagDirection::SE);
	Wait();
	CHECK(!HasRoad(road, DiagDirection::NW));
	CHECK(CountWaitingBuildingJoints() == 0);
}

TEST_CASE_METHOD(JointFixture, "What waits to be joined is forgotten when it is gone", "[joint]")
{
	const TileIndex depot = TileXY(20, 20), road = TileXY(20, 21);
	Road(road, AxisToRoadBits(Axis::X));
	RoadVehicle *lorry = Lorry(road);
	RoadDepot(depot, DiagDirection::SE);
	REQUIRE(CountWaitingBuildingJoints() == 1);

	SECTION("the depot is pulled down") {
		REQUIRE(Command<Commands::LandscapeClear>::Do(DoCommandFlag::Execute, depot).Succeeded());
	}
	SECTION("something else stands there now") {
		REQUIRE(Command<Commands::LandscapeClear>::Do(DoCommandFlag::Execute, depot).Succeeded());
		Road(depot, AxisToRoadBits(Axis::Y));
	}
	SECTION("the player has another company") {
		_current_company = _local_company = theirs;
	}
	SECTION("another game begins") {
		ClearBuildingJoints();
	}
	Move(lorry, TileXY(30, 30));
	Wait();
	CHECK(CountWaitingBuildingJoints() == 0);
	CHECK(!HasRoad(road, DiagDirection::NW));
}

TEST_CASE_METHOD(JointFixture, "Another depot in the same place, of another kind, is joined although the first one still waits", "[joint]")
{
	const TileIndex depot = TileXY(20, 20), road = TileXY(20, 21);
	Road(road, AxisToRoadBits(Axis::X));
	Road(road, AxisToRoadBits(Axis::X), ROADTYPE_TRAM);
	RoadVehicle *lorry = Lorry(road);
	RoadDepot(depot, DiagDirection::SE);
	REQUIRE(CountWaitingBuildingJoints() == 1);
	REQUIRE(Command<Commands::LandscapeClear>::Do(DoCommandFlag::Execute, depot).Succeeded());
	const RoadType roadtype = GENERATE(ROADTYPE_ROAD, ROADTYPE_TRAM);
	CAPTURE(roadtype);
	RoadDepot(depot, DiagDirection::SE, roadtype);
	Move(lorry, TileXY(30, 30));
	Wait();
	CHECK(CountWaitingBuildingJoints() == 0);
	CHECK(HasRoad(road, DiagDirection::NW, roadtype));
	CHECK(!HasRoad(road, DiagDirection::NW, roadtype == ROADTYPE_ROAD ? ROADTYPE_TRAM : ROADTYPE_ROAD));
}

TEST_CASE_METHOD(JointFixture, "The road is joined to the depot by the player before the program does it", "[joint]")
{
	const TileIndex depot = TileXY(20, 20), road = TileXY(20, 21);
	Road(road, AxisToRoadBits(Axis::X));
	RoadVehicle *lorry = Lorry(road);
	RoadDepot(depot, DiagDirection::SE);
	REQUIRE(CountWaitingBuildingJoints() == 1);
	Move(lorry, TileXY(30, 30));
	Road(road, DiagDirToRoadBits(DiagDirection::NW));
	const Money money = Company::Get(ours)->money;
	Wait();
	CHECK(CountWaitingBuildingJoints() == 0);
	CHECK(Company::Get(ours)->money == money);
}

TEST_CASE_METHOD(JointFixture, "A stop that one drives through is joined at both ends, each as soon as it is free", "[joint]")
{
	const TileIndex stop = TileXY(20, 20), one = TileXY(20, 19), other = TileXY(20, 21);
	Road(one, AxisToRoadBits(Axis::X));
	Road(other, AxisToRoadBits(Axis::X));
	RoadVehicle *lorry = Lorry(one);
	REQUIRE(Command<Commands::BuildRoadStop>::Post(STR_ERROR_CAN_T_BUILD_BUS_STATION, CommandCallback::RoadStop, stop, 1, 1, RoadStopType::Bus, true,
			DiagDirection::SE, ROADTYPE_ROAD, ROADSTOP_CLASS_DFLT, 0, NEW_STATION, false));
	REQUIRE(IsDriveThroughStopTile(stop));
	CHECK(HasRoad(other, DiagDirection::NW));
	CHECK(!HasRoad(one, DiagDirection::SE));
	Wait();
	CHECK(CountWaitingBuildingJoints() == 1);
	Move(lorry, TileXY(30, 30));
	Wait();
	CHECK(HasRoad(one, DiagDirection::SE));
	CHECK(CountWaitingBuildingJoints() == 0);
}

TEST_CASE_METHOD(JointFixture, "A train depot is joined to the tracks before its gate", "[joint]")
{
	const DiagDirection door = GENERATE(DiagDirection::NE, DiagDirection::SE, DiagDirection::SW, DiagDirection::NW);
	CAPTURE(door);
	const TileIndex depot = TileXY(20, 20), front = TileAddByDiagDir(depot, door);
	const Track passing = AxisToTrack(OtherAxis(DiagDirToAxis(door)));
	Track_(front, passing);
	const uint both_ways = 3; // The track that was there and a bend to either side.

	SECTION("a free track") {
		TrainDepot(depot, door);
		CHECK(CountBits(GetTrackBits(front)) == both_ways);
		CHECK(CountWaitingBuildingJoints() == 0);
	}
	SECTION("a train is just passing") {
		Train *engine = Engine(front, passing);
		TrainDepot(depot, door);
		CHECK(GetTrackBits(front) == TrackToTrackBits(passing));
		CHECK(CountWaitingBuildingJoints() == 2);
		Wait(100);
		CHECK(CountWaitingBuildingJoints() == 2);
		Move(engine, TileXY(30, 30));
		Wait();
		CHECK(CountBits(GetTrackBits(front)) == both_ways);
		CHECK(CountWaitingBuildingJoints() == 0);
	}
	SECTION("a track with signals") {
		AutoRestoreBackup<bool> take_signals_away{_settings_client.gui.auto_remove_signals, GENERATE(false, true)};
		AutoRestoreBackup<uint16_t> styles{_enabled_new_signal_styles_mask, 1};
		REQUIRE(Command<Commands::BuildSignal>::Do(DoCommandFlag::Execute, front, passing, SignalType::Path, SignalVariant::Electric, 0, 1, BuildSignalFlags::None, {}, 0, 0).Succeeded());
		REQUIRE(HasSignals(front));
		TrainDepot(depot, door);
		Wait();
		/* They are taken away for it only if the player wants that. Otherwise the player is told. */
		CHECK(CountBits(GetTrackBits(front)) == (_settings_client.gui.auto_remove_signals ? both_ways : 1));
		CHECK(HasSignals(front) == !_settings_client.gui.auto_remove_signals);
		CHECK(CountWaitingBuildingJoints() == 0);
	}
	SECTION("the track of another company") {
		SetTileOwner(front, theirs);
		TrainDepot(depot, door);
		CHECK(GetTrackBits(front) == TrackToTrackBits(passing));
		CHECK(CountWaitingBuildingJoints() == 0);
	}
}

TEST_CASE_METHOD(JointFixture, "The player is told why a building cannot be joined to what is in front of it", "[joint]")
{
	const TileIndex depot = TileXY(20, 20), front = TileXY(20, 21);

	SECTION("a stop that one drives through") {
		REQUIRE(Command<Commands::BuildRoadStop>::Post(STR_ERROR_CAN_T_BUILD_BUS_STATION, CommandCallback::RoadStop, front, 1, 1, RoadStopType::Bus, true,
				DiagDirection::NE, ROADTYPE_ROAD, ROADSTOP_CLASS_DFLT, 0, NEW_STATION, false));
	}
	SECTION("another depot") {
		RoadDepot(front, DiagDirection::NE);
	}
	SECTION("a level crossing") {
		Track_(front, TRACK_Y);
		Road(front, AxisToRoadBits(Axis::X));
		REQUIRE(IsLevelCrossingTile(front));
	}
	RoadDepot(depot, DiagDirection::SE);
	/* It is tried once more, and then the player gets the message. */
	CHECK(CountWaitingBuildingJoints() == 1);
	Wait(1);
	CHECK(CountWaitingBuildingJoints() == 0);
	CHECK(GetAnyRoadBits(front, RoadTramType::Road) == (IsRoadDepotTile(front) ? DiagDirToRoadBits(DiagDirection::NE) : AxisToRoadBits(Axis::X)));
}

TEST_CASE_METHOD(JointFixture, "A building that stands there first is joined when a road is drawn past it", "[joint]")
{
	const TileIndex depot = TileXY(20, 20), before = TileXY(20, 21);

	SECTION("past the door of a depot") {
		RoadDepot(depot, DiagDirection::SE);
		DrawRoad(TileXY(15, 21), TileXY(25, 21));
		CHECK(HasRoad(before, DiagDirection::NW));
		CHECK(CountWaitingBuildingJoints() == 0);
	}
	SECTION("up to the door, but half a tile too short") {
		RoadDepot(depot, DiagDirection::SE);
		DrawRoad(TileXY(20, 26), before);
		CHECK(HasRoad(before, DiagDirection::NW));
	}
	SECTION("past the open side of a stop") {
		REQUIRE(Command<Commands::BuildRoadStop>::Post(STR_ERROR_CAN_T_BUILD_BUS_STATION, CommandCallback::RoadStop, depot, 1, 1, RoadStopType::Bus, false,
				DiagDirection::SE, ROADTYPE_ROAD, ROADSTOP_CLASS_DFLT, 0, NEW_STATION, false));
		DrawRoad(TileXY(15, 21), TileXY(25, 21));
		CHECK(HasRoad(before, DiagDirection::NW));
	}
	SECTION("a lorry drives onto the new road at once") {
		RoadDepot(depot, DiagDirection::SE);
		Road(before, AxisToRoadBits(Axis::X));
		RoadVehicle *lorry = Lorry(before);
		DrawRoad(TileXY(15, 21), TileXY(25, 21));
		CHECK(!HasRoad(before, DiagDirection::NW));
		Move(lorry, TileXY(30, 30));
		Wait();
		CHECK(HasRoad(before, DiagDirection::NW));
	}
	SECTION("past the back of a depot") {
		RoadDepot(depot, DiagDirection::NW);
		DrawRoad(TileXY(15, 21), TileXY(25, 21));
		CHECK(!HasRoad(before, DiagDirection::NW));
	}
	SECTION("past the depot of somebody else") {
		RoadDepot(depot, DiagDirection::SE);
		SetTileOwner(depot, theirs);
		DrawRoad(TileXY(15, 21), TileXY(25, 21));
		CHECK(!HasRoad(before, DiagDirection::NW));
	}
	SECTION("past a stop that is joined at its other end") {
		Road(TileXY(20, 19), AxisToRoadBits(Axis::X));
		REQUIRE(Command<Commands::BuildRoadStop>::Post(STR_ERROR_CAN_T_BUILD_BUS_STATION, CommandCallback::RoadStop, depot, 1, 1, RoadStopType::Bus, true,
				DiagDirection::SE, ROADTYPE_ROAD, ROADSTOP_CLASS_DFLT, 0, NEW_STATION, false));
		REQUIRE(HasRoad(TileXY(20, 19), DiagDirection::SE));
		DrawRoad(TileXY(15, 21), TileXY(25, 21));
		CHECK(!HasRoad(before, DiagDirection::NW));
	}
}

TEST_CASE_METHOD(JointFixture, "Depots and stops below the ground are joined to the road there", "[joint]")
{
	const DiagDirection door = GENERATE(DiagDirection::NE, DiagDirection::SE, DiagDirection::SW, DiagDirection::NW);
	CAPTURE(door);
	const TileIndex building = TileXY(20, 20), front = TileAddByDiagDir(building, door), back = TileAddByDiagDir(building, ReverseDiagDir(door));
	const TileIndexDiff along = TileOffsByDiagDir(ChangeDiagDir(door, DiagDirDiff::Right90));

	SECTION("a depot beside a road") {
		DrawBuriedRoad(front - along * 3, front + along * 3);
		BuriedDepot(building, door);
		CHECK(HasBuriedRoad(front, ReverseDiagDir(door)));
	}
	SECTION("a stop with a bay beside a road") {
		DrawBuriedRoad(front - along * 3, front + along * 3);
		BuriedStop(building, door, false);
		CHECK(HasBuriedRoad(front, ReverseDiagDir(door)));
	}
	SECTION("a stop that one drives through, between two roads") {
		DrawBuriedRoad(front - along * 3, front + along * 3);
		DrawBuriedRoad(back - along * 3, back + along * 3);
		BuriedStop(building, door, true);
		CHECK(HasBuriedRoad(front, ReverseDiagDir(door)));
		CHECK(HasBuriedRoad(back, door));
	}
	SECTION("the road comes after the depot") {
		BuriedDepot(building, door);
		CHECK(!HasBuriedRoad(front, ReverseDiagDir(door)));
		DrawBuriedRoad(front - along * 3, front + along * 3);
		CHECK(HasBuriedRoad(front, ReverseDiagDir(door)));
	}
	SECTION("the road comes after the stop") {
		BuriedStop(building, door, false);
		DrawBuriedRoad(front - along * 3, front + along * 3);
		CHECK(HasBuriedRoad(front, ReverseDiagDir(door)));
	}
	SECTION("the road passes the back of the depot") {
		BuriedDepot(building, door);
		DrawBuriedRoad(back - along * 3, back + along * 3);
		CHECK(!HasBuriedRoad(back, door));
	}
	CHECK(CountWaitingBuildingJoints() == 0);
}

TEST_CASE_METHOD(JointFixture, "A depot that vehicles are sent to is joined to the road before its door", "[joint]")
{
	const TileIndex depot = TileXY(20, 20), road = TileXY(20, 21);
	Road(road, AxisToRoadBits(Axis::X));
	/* As it stands in the world of an older version: beside a road, and not joined. */
	REQUIRE(Command<Commands::BuildRoadDepot>::Do(DoCommandFlag::Execute, depot, ROADTYPE_ROAD, DiagDirection::SE).Succeeded());
	REQUIRE(!HasRoad(road, DiagDirection::NW));
	Order order;

	SECTION("sent to this depot") {
		order.MakeGoToDepot(GetDepotIndex(depot), {OrderDepotTypeFlag::PartOfOrders});
		JoinDepotOfOrder(order);
		CHECK(HasRoad(road, DiagDirection::NW));
	}
	SECTION("a lorry is just passing") {
		RoadVehicle *lorry = Lorry(road);
		order.MakeGoToDepot(GetDepotIndex(depot), {OrderDepotTypeFlag::PartOfOrders});
		JoinDepotOfOrder(order);
		CHECK(!HasRoad(road, DiagDirection::NW));
		Move(lorry, TileXY(30, 30));
		Wait();
		CHECK(HasRoad(road, DiagDirection::NW));
	}
	SECTION("many are sent to it while a lorry is in the way") {
		RoadVehicle *lorry = Lorry(road);
		order.MakeGoToDepot(GetDepotIndex(depot), {OrderDepotTypeFlag::PartOfOrders});
		for (uint i = 0; i < 20; i++) JoinDepotOfOrder(order, i < 10);
		CHECK(CountWaitingBuildingJoints() == 1);
		Move(lorry, TileXY(30, 30));
		const Money money = Company::Get(ours)->money;
		Wait();
		CHECK(HasRoad(road, DiagDirection::NW));
		CHECK(CountWaitingBuildingJoints() == 0);
		CHECK(money - Company::Get(ours)->money == RoadBuildCost(ROADTYPE_ROAD));
	}
	SECTION("a depot that leads out of the world") {
		order.MakeGoToDepot(GetDepotIndex(depot), {OrderDepotTypeFlag::PartOfOrders});
		order.SetDepotExtraFlags(OrderDepotExtraFlags{}.Set(OrderDepotExtraFlag::ExternalTrip));
		JoinDepotOfOrder(order);
		CHECK(!HasRoad(road, DiagDirection::NW));
	}
	SECTION("sent to the nearest depot") {
		order.MakeGoToDepot(GetDepotIndex(depot), {OrderDepotTypeFlag::PartOfOrders}, ONSF_STOP_EVERYWHERE, ODATFB_NEAREST_DEPOT);
		JoinDepotOfOrder(order);
		CHECK(!HasRoad(road, DiagDirection::NW));
	}
	SECTION("the depot of somebody else") {
		SetTileOwner(depot, theirs);
		order.MakeGoToDepot(GetDepotIndex(depot), {OrderDepotTypeFlag::PartOfOrders});
		JoinDepotOfOrder(order);
		CHECK(!HasRoad(road, DiagDirection::NW));
	}
	SECTION("an older world is opened, with this depot in the orders of a lorry") {
		AutoRestoreBackup<GameMode> playing{_game_mode, GameMode::Normal};
		RoadVehicle *lorry = Lorry(TileXY(30, 30));
		lorry->owner = GENERATE(0, 1) == 0 ? ours : theirs;
		order.MakeGoToDepot(GetDepotIndex(depot), {OrderDepotTypeFlag::PartOfOrders});
		lorry->orders = OrderList::Create(std::move(order), lorry);
		Wait(1);
		CHECK(HasRoad(road, DiagDirection::NW) == (lorry->owner == ours));
		lorry->orders->FreeChain();
		lorry->orders = nullptr;
	}
}

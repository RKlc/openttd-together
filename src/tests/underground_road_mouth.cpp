/* SPDX-License-Identifier: GPL-2.0-or-later */

/** @file underground_road_mouth.cpp Tests for the mouths of roads below the ground, for the roads that lead to them, and for whole tunnels of roads and railways: their copies, and the bulldozer. */

#include "../stdafx.h"

#include "../3rdparty/catch2/catch.hpp"

#include "undo_price.h"

#include "../blueprint_cmd.h"
#include "../command_func.h"
#include "../company_base.h"
#include "../company_func.h"
#include "../core/backup_type.hpp"
#include "../economy_func.h"
#include "../engine_base.h"
#include "../landscape.h"
#include "../landscape_cmd.h"
#include "../map_func.h"
#include "../network/network.h"
#include "../newgrf_house.h"
#include "../house.h"
#include "../newgrf_newsignals.h"
#include "../newgrf_object.h"
#include "../window_type.h"
#include "../object.h"
#include "../object_base.h"
#include "../openttd.h"
#include "../rail.h"
#include "../rail_cmd.h"
#include "../rail_map.h"
#include "../road.h"
#include "../road_cmd.h"
#include "../road_map.h"
#include "../settings_type.h"
#include "../station_base.h"
#include "../station_cmd.h"
#include "../depot_base.h"
#include "../derived_state_digest.h"
#include "../newgrf_roadstop.h"
#include "../newgrf_station.h"
#include "../roadstop_base.h"
#include "../roadveh.h"
#include "../scope.h"
#include "../terraform_cmd.h"
#include "../town.h"
#include "../town_map.h"
#include "../waypoint_base.h"
#include "../tunnelbridge_cmd.h"
#include "../underground_rail.h"
#include "../underground_reservation.h"
#include "../underground_road.h"
#include "../underground_road_cmd.h"
#include "../vehicle_cmd.h"
#include "../vehicle_func.h"
#include "../whole_tunnel.h"

#include "../table/strings.h"

#include <array>
#include <functional>

#include "../safeguards.h"

extern void AfterLoadStations();

/** A hill along each axis, with a slope for a mouth at both of its ends. */
class RoadMouthFixture {
protected:
	AutoRestoreBackup<bool> headless{_network_dedicated, true};
	AutoRestoreBackup<bool> view{_underground_rail_view, false};
	AutoRestoreBackup<CompanyID> current{_current_company, OWNER_NONE};
	AutoRestoreBackup<CompanyID> local{_local_company, OWNER_NONE};
	AutoRestoreBackup<Money> road_price{_price[Price::BuildRoad], Money{80}};
	AutoRestoreBackup<Money> tunnel_price{_price[Price::BuildTunnel], Money{500}};
	AutoRestoreBackup<Money> clear_price{_price[Price::ClearRoad], Money{30}};
	AutoRestoreBackup<uint8_t> height_limit{_settings_game.construction.map_height_limit, 30};
	CompanyID ours, theirs;

	RoadMouthFixture()
	{
		AllocateMap(64, 64);
		if (GetRailTypeInfo(RAILTYPE_RAIL)->label.Empty()) ResetRailTypes();
		if (GetRoadTypeInfo(ROADTYPE_ROAD)->label.Empty()) ResetRoadTypes();
		if (ObjectSpec::Count() == 0) ResetObjects();
		ClearBlueprintUndoStack();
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
		if (StationClass::GetClassCount() == 0) StationClass::Reset();
		if (RoadStopClass::GetClassCount() == 0) RoadStopClass::Reset();
	}

	~RoadMouthFixture()
	{
		ClearBlueprintUndoStack();
		_buried_tracks.clear();
		_buried_roads.clear();
		_unfinished_portals.clear();
		_unfinished_road_portals.clear();
		_underground_corners.clear();
		_station_pool.CleanPool();
		_roadstop_pool.CleanPool();
		_depot_pool.CleanPool();
		_object_pool.CleanPool();
		_town_pool.CleanPool();
		_company_pool.CleanPool();
		RebuildStationKdtree();
		RebuildTownKdtree();
		DeallocateMap();
	}

	static constexpr uint LENGTH = 6; ///< Tiles from mouth to mouth, both counted.

	static TileIndex At(TileIndex first, Axis axis, int n)
	{
		return TileAddXY(first, axis == Axis::X ? n : 0, axis == Axis::Y ? n : 0);
	}

	/** Raise the land so that \a first and the tile #LENGTH - 1 further are slopes that face away from each other. */
	static void RaiseHill(TileIndex first, Axis axis)
	{
		for (int along = 1; along < int(LENGTH); ++along) {
			for (int across = -1; across <= 2; ++across) {
				SetTileHeight(TileAddXY(first, axis == Axis::X ? along : across, axis == Axis::X ? across : along), 1);
			}
		}
	}

	static CommandCost Mouth(TileIndex tile)
	{
		return Command<Commands::RoadUndergroundPortal>::Do({DoCommandFlag::Execute, DoCommandFlag::Auto}, tile, to_underlying(ROADTYPE_ROAD), INT16_MIN);
	}

	/** As the mouse does it: from the tile where the button went down to the one where it was released. */
	static CommandCost DragRoad(TileIndex from, TileIndex to, Axis axis, RoadType type = ROADTYPE_ROAD, DisallowedRoadDirections one_way = {}, bool start_half = false, bool end_half = false)
	{
		return Command<Commands::BuildRoadLong>::Do({DoCommandFlag::Execute, DoCommandFlag::Auto}, to, from, type, axis, one_way, start_half, end_half, false);
	}

	void BuildTunnel(TileIndex first, Axis axis)
	{
		RaiseHill(first, axis);
		const TileIndex last = At(first, axis, LENGTH - 1);
		REQUIRE(Mouth(first).Succeeded());
		REQUIRE(Mouth(last).Succeeded());
		REQUIRE(Command<Commands::BuildLongBuriedRoad>::Do(DoCommandFlag::Execute, last, first, to_underlying(ROADTYPE_ROAD),
				to_underlying(axis), false, true, false, 0, DisallowedRoadDirections{}).Succeeded());
		for (uint n = 0; n < LENGTH; ++n) REQUIRE(_buried_roads.contains({0, At(first, axis, n)}));
	}

	/** Undo the newest action, over the same way as the button. */
	static void Undo()
	{
		const BlueprintUndoRecord *record = GetBlueprintUndoRecord();
		REQUIRE(record != nullptr);
		BlueprintUndoData data;
		data.built = record->built;
		data.underground_level = record->underground_level;
		data.portals = record->portals;
		REQUIRE(UndoForAnnouncedPrice(record->origin, data).Succeeded());
		ConsumeBlueprintUndoRecord(BlueprintUndoRecord(*record), {});
	}
};

TEST_CASE_METHOD(RoadMouthFixture, "The mouth of a road tunnel can be built again over the road that is left below", "[underground][road-mouth]")
{
	const Axis axis = GENERATE(Axis::X, Axis::Y);
	const bool far_end = GENERATE(false, true);
	const TileIndex first = TileXY(10, 10);
	BuildTunnel(first, axis);
	const TileIndex mouth = At(first, axis, far_end ? LENGTH - 1 : 0);
	const auto roads = _buried_roads.size();

	REQUIRE(Command<Commands::LandscapeClear>::Do(DoCommandFlag::Execute, mouth).Succeeded());
	REQUIRE_FALSE(_unfinished_road_portals.contains(mouth));
	REQUIRE(_buried_roads.contains({0, mouth}));

	const Money estimate = Command<Commands::RoadUndergroundPortal>::Do(DoCommandFlag::Auto, mouth, to_underlying(ROADTYPE_ROAD), INT16_MIN).GetCost();
	ClearBlueprintUndoStack();
	const CommandCost built = Mouth(mouth);
	REQUIRE(built.Succeeded());
	CHECK(built.GetCost() == estimate);
	CHECK(_unfinished_road_portals.contains(mouth));
	CHECK(_buried_roads.size() == roads);
	CHECK(_buried_roads.at({0, mouth}).bits == AxisToRoadBits(axis).base());

	Undo();
	CHECK_FALSE(_unfinished_road_portals.contains(mouth));
	CHECK(_buried_roads.size() == roads);
	CHECK(Mouth(mouth).Succeeded());
}

TEST_CASE_METHOD(RoadMouthFixture, "A mouth that cannot be built names what is in the way", "[underground][road-mouth]")
{
	const TileIndex first = TileXY(10, 10), last = At(first, Axis::X, LENGTH - 1);
	const TileIndex road_mouth = At(first, Axis::X, 0);

	SECTION("no slope") {
		CHECK(Mouth(first).GetErrorMessage() == STR_ERROR_UNDERGROUND_PORTALS);
	}
	SECTION("a mouth that stands already") {
		BuildTunnel(first, Axis::X);
		CHECK(Mouth(first).GetErrorMessage() == STR_ERROR_OBJECT_IN_THE_WAY);
		CHECK(CmdUndergroundPortal(DoCommandFlag::Execute, first, RAILTYPE_RAIL, INT16_MIN).Failed());
		CHECK(_unfinished_road_portals.contains(first));
	}
	SECTION("the road of another company") {
		_current_company = theirs;
		BuildTunnel(first, Axis::X);
		REQUIRE(Command<Commands::LandscapeClear>::Do(DoCommandFlag::Execute, road_mouth).Succeeded());
		_current_company = ours;
		CHECK(Mouth(road_mouth).GetErrorMessage() == STR_ERROR_OWNED_BY);
	}
	SECTION("a railway") {
		RaiseHill(first, Axis::X);
		REQUIRE(CmdUndergroundPortal(DoCommandFlag::Execute, last, RAILTYPE_RAIL, INT16_MIN).Succeeded());
		CHECK(Mouth(last).GetErrorMessage() == STR_ERROR_OBJECT_IN_THE_WAY);
		_buried_tracks[{0, first}] = BuriedTrack{first, 0, 0, TRACK_BIT_X, static_cast<uint8_t>(ours.base())};
		CHECK(Mouth(first).GetErrorMessage() == STR_ERROR_UNDERGROUND_NO_CROSSING);
	}
	SECTION("water") {
		RaiseHill(first, Axis::X);
		MakeRiver(first, 0);
		CHECK(Mouth(first).GetErrorMessage() == STR_ERROR_CAN_T_BUILD_ON_WATER);
	}
}

TEST_CASE_METHOD(RoadMouthFixture, "A road dragged up to a mouth is joined to it", "[underground][road-mouth]")
{
	const Axis axis = GENERATE(Axis::X, Axis::Y);
	const bool far_end = GENERATE(false, true);
	const bool onto_mouth = GENERATE(false, true);
	const DisallowedRoadDirections one_way = GENERATE(DisallowedRoadDirections{}, DisallowedRoadDirections{DisallowedRoadDirection::Northbound});
	const TileIndex first = TileXY(20, 20);
	BuildTunnel(first, axis);
	const int out = far_end ? int(LENGTH) : -1, step = far_end ? 1 : -1;
	const TileIndex front = At(first, axis, out), mouth = At(first, axis, out - step), start = At(first, axis, out + 3 * step);
	const RoadBits straight = AxisToRoadBits(axis);

	SECTION("a road") {
		REQUIRE(DragRoad(start, onto_mouth ? mouth : front, axis, ROADTYPE_ROAD, one_way).Succeeded());
		CHECK(GetRoadBits(front, RoadTramType::Road) == straight);
		CHECK(HasExactlyOneBit(GetRoadBits(start, RoadTramType::Road)));
		const TileIndex middle = At(first, axis, out + step);
		CHECK(GetDisallowedRoadDirections(front) == GetDisallowedRoadDirections(middle));
		CHECK(GetDisallowedRoadDirections(front).Any() == one_way.Any());
		/* Dragged the other way, starting at the mouth, the road is the same. */
		const auto directions = GetDisallowedRoadDirections(front);
		REQUIRE(Command<Commands::LandscapeClear>::Do(DoCommandFlag::Execute, front).Succeeded());
		REQUIRE(DragRoad(mouth, front, axis, ROADTYPE_ROAD, one_way).Succeeded());
		CHECK(GetRoadBits(front, RoadTramType::Road) == straight);
		CHECK(GetDisallowedRoadDirections(front).Any() == directions.Any());
	}
	SECTION("a single tile dragged onto the mouth") {
		REQUIRE(DragRoad(front, mouth, axis, ROADTYPE_ROAD, one_way).Succeeded());
		CHECK(GetRoadBits(front, RoadTramType::Road).All(DiagDirToRoadBits(GetRoadPortalDirection(mouth))));
	}
	SECTION("a tramway does not go below the ground") {
		REQUIRE(DragRoad(start, onto_mouth ? mouth : front, axis, ROADTYPE_TRAM).Succeeded());
		if (!onto_mouth) CHECK(HasExactlyOneBit(GetRoadBits(front, RoadTramType::Tram)));
	}
	SECTION("the back of the slope is no mouth") {
		const TileIndex above = At(first, axis, out - 2 * step), further = At(first, axis, out - 4 * step);
		REQUIRE(DragRoad(further, above, axis).Succeeded());
		CHECK(HasExactlyOneBit(GetRoadBits(above, RoadTramType::Road)));
	}
	CHECK(_unfinished_road_portals.contains(mouth));
}

TEST_CASE_METHOD(RoadMouthFixture, "A mouth takes up the road that ends before it", "[underground][road-mouth]")
{
	const Axis axis = GENERATE(Axis::X, Axis::Y);
	const bool far_end = GENERATE(false, true);
	const DisallowedRoadDirections one_way = GENERATE(DisallowedRoadDirections{}, DisallowedRoadDirections{DisallowedRoadDirection::Northbound});
	const TileIndex first = TileXY(20, 20);
	RaiseHill(first, axis);
	const int out = far_end ? int(LENGTH) : -1, step = far_end ? 1 : -1;
	const TileIndex front = At(first, axis, out), mouth = At(first, axis, out - step), start = At(first, axis, out + 3 * step);
	const RoadBits outer = DiagDirToRoadBits(ReverseDiagDir(GetInclinedSlopeDirection(GetTileSlope(mouth))));

	auto build = [&]() {
		ClearBlueprintUndoStack();
		const Money estimate = Command<Commands::RoadUndergroundPortal>::Do(DoCommandFlag::Auto, mouth, to_underlying(ROADTYPE_ROAD), INT16_MIN).GetCost();
		const CommandCost built = Mouth(mouth);
		REQUIRE(built.Succeeded());
		CHECK(built.GetCost() == estimate);
	};

	SECTION("our road") {
		REQUIRE(DragRoad(start, front, axis, ROADTYPE_ROAD, one_way).Succeeded());
		REQUIRE(GetRoadBits(front, RoadTramType::Road) == outer);
		build();
		CHECK(GetRoadBits(front, RoadTramType::Road) == AxisToRoadBits(axis));
		CHECK(GetDisallowedRoadDirections(front) == GetDisallowedRoadDirections(At(first, axis, out + step)));
		CHECK(GetDisallowedRoadDirections(front).Any() == one_way.Any());
		Undo();
		CHECK_FALSE(_unfinished_road_portals.contains(mouth));
		CHECK(GetRoadBits(front, RoadTramType::Road) == outer);
	}
	SECTION("a road of others") {
		const Owner owner = GENERATE_COPY(Owner{theirs}, Owner{OWNER_TOWN});
		REQUIRE(DragRoad(start, front, axis).Succeeded());
		SetRoadOwner(front, RoadTramType::Road, owner);
		build();
		CHECK(GetRoadBits(front, RoadTramType::Road) == outer);
	}
	SECTION("a road that crosses before the slope stays as it is") {
		const RoadBits across = AxisToRoadBits(OtherAxis(axis));
		REQUIRE(Command<Commands::BuildRoad>::Do(DoCommandFlag::Execute, front, across, ROADTYPE_ROAD, {}, TownID::Invalid(), BuildRoadFlags{}).Succeeded());
		build();
		CHECK(GetRoadBits(front, RoadTramType::Road) == across);
	}
}

TEST_CASE_METHOD(RoadMouthFixture, "Half a road at a mouth is completed when a saved game is opened, but not for a player who joins", "[underground][road-mouth]")
{
	const TileIndex mouth = TileXY(10, 10);
	BuildTunnel(mouth, Axis::X);
	const RoadBits half = DiagDirToRoadBits(GetRoadPortalDirection(mouth));
	_buried_roads.at({0, mouth}).bits = half.base();
	/* Far below the mouth another road ends. The slope of the land above has nothing to do with it. */
	_buried_roads.emplace(std::pair<int, TileIndex>{-3, mouth}, BuriedRoad{mouth, -3, half.base(), static_cast<uint8_t>(ours.base()), to_underlying(ROADTYPE_ROAD), DiagDirection::Invalid});

	/* On a ramp half a road is completed too, but a slope that has no road at all gets none. */
	const TileIndex ramp = TileXY(20, 20), slope = TileXY(22, 20);
	for (const auto &[tile, bits] : {std::pair{ramp, DiagDirToRoadBits(DiagDirection::NE)}, std::pair{slope, RoadBits{}}}) {
		_buried_roads.emplace(std::pair<int, TileIndex>{-3, tile}, BuriedRoad{tile, -3, bits.base(), static_cast<uint8_t>(ours.base()), to_underlying(ROADTYPE_ROAD), DiagDirection::NE});
	}

	const bool joins = GENERATE(true, false);
	AutoRestoreBackup networking{_networking, joins};
	AutoRestoreBackup server{_network_server, false};
	RebuildBuriedRoadFacilities();
	CHECK(_buried_roads.at({0, mouth}).bits == (joins ? half : ROAD_X).base());
	CHECK(_buried_roads.at({-3, mouth}).bits == half.base());
	CHECK(_buried_roads.at({-3, ramp}).bits == (joins ? DiagDirToRoadBits(DiagDirection::NE) : ROAD_X).base());
	CHECK(_buried_roads.at({-3, slope}).bits == 0);
}

TEST_CASE_METHOD(RoadMouthFixture, "What cannot be built or demolished below the ground says why", "[underground][road-mouth]")
{
	const TileIndex first = TileXY(10, 10);
	RaiseHill(first, Axis::X);
	CHECK(Command<Commands::RoadUndergroundPortal>::Do(DoCommandFlag::Execute, first, to_underlying(ROADTYPE_TRAM), INT16_MIN).GetErrorMessage() == STR_BLUEPRINT_ERROR_ROAD_TYPE);

	BuildTunnel(first, Axis::X);
	const TileIndex inside = At(first, Axis::X, 2);
	const auto demolish = [&](TileIndex from, TileIndex to) { return Command<Commands::ClearBuriedArea>::Do(DoCommandFlag::Execute, to, from, 0, false); };
	_buried_roads.at({0, inside}).owner = static_cast<uint8_t>(theirs.base());
	CHECK(demolish(inside, inside).GetErrorMessage() == STR_ERROR_OWNED_BY);
	_buried_roads.at({0, inside}).owner = static_cast<uint8_t>(ours.base());
	CHECK(demolish(inside, inside).Succeeded());
	CHECK(demolish(inside, inside).GetErrorMessage() == STR_ERROR_THERE_IS_NO_ROAD);
}

TEST_CASE_METHOD(RoadMouthFixture, "A vehicle below the ground drives on the road there, not on what lies above", "[underground][road-mouth]")
{
	const TileIndex first = TileXY(10, 10);
	BuildTunnel(first, Axis::X);
	const TileIndex inside = At(first, Axis::X, 2);
	/* A road of another kind on the surface. */
	MakeRoadNormal(inside, ROAD_X, ROADTYPE_TRAM, INVALID_ROADTYPE, TownID::Invalid(), ours, ours);
	RoadVehicle *v = RoadVehicle::Create();
	auto cleanup = scope_guard([] { _vehicle_pool.CleanPool(); });
	v->roadtype = ROADTYPE_ROAD;
	v->tile = inside;
	v->buried_level = 0;
	CHECK(v->GetRunningRoadType() == ROADTYPE_ROAD);
	v->buried_level = INT16_MIN;
	CHECK(v->GetRunningRoadType() == ROADTYPE_TRAM);

	/* The mouth has a kind of road of its own, though its tile is none of road. */
	REQUIRE(_unfinished_road_portals.at(first) == to_underlying(ROADTYPE_ROAD));
	_unfinished_road_portals.at(first) = to_underlying(ROADTYPE_TRAM);
	v->tile = first;
	CHECK(v->GetRunningRoadType() == ROADTYPE_TRAM);
	_unfinished_road_portals.at(first) = to_underlying(ROADTYPE_ROAD);
}

extern bool IndividualRoadVehicleController(RoadVehicle *v, const RoadVehicle *prev);

/** A bus that is driven over roads and stops below the ground, step by step. */
class BuriedStopFixture : public RoadMouthFixture {
protected:
	AutoRestoreBackup<uint8_t> spread{_settings_game.station.station_spread, 12};
	AutoRestoreBackup<RoadVehicleDrivingSide> side{_settings_game.vehicle.road_side, _settings_game.vehicle.road_side};
	static constexpr int16_t LEVEL = 0;
	static constexpr uint8_t BUS_LENGTH = 8;
	RoadVehicle *bus = nullptr;

	BuriedStopFixture()
	{
		ResetVehicleHash();
		for (uint y = 12; y < 32; y++) for (uint x = 12; x < 32; x++) SetTileHeight(TileXY(x, y), 3);
	}

	~BuriedStopFixture()
	{
		_vehicle_pool.CleanPool();
		ResetVehicleHash();
	}

	static void Road(TileIndex tile, RoadBits bits)
	{
		REQUIRE(CmdBuriedRoad(DoCommandFlag::Execute, tile, tile, to_underlying(ROADTYPE_ROAD), bits.base(), LEVEL, false).Succeeded());
	}

	static void Stop(TileIndex tile, DiagDirection dir)
	{
		REQUIRE(Command<Commands::BuriedRoadStation>::Do(DoCommandFlag::Execute, tile, tile, LEVEL, 1, to_underlying(ROADTYPE_ROAD),
				to_underlying(RoadStopType::Bus), to_underlying(dir), false, ROADSTOP_CLASS_DFLT, 0, NEW_STATION).Succeeded());
	}

	void PutBus(TileIndex tile, DiagDirection heading)
	{
		if (bus == nullptr) bus = RoadVehicle::Create();
		bus->owner = ours;
		bus->SetFrontEngine();
		bus->roadtype = ROADTYPE_ROAD;
		bus->compatible_roadtypes.Set(ROADTYPE_ROAD);
		bus->tile = tile;
		bus->buried_level = LEVEL;
		bus->direction = DiagDirToDir(heading);
		bus->state = to_underlying(DiagDirToDiagTrackdir(heading));
		bus->frame = 0;
		bus->gcache.cached_veh_length = bus->gcache.cached_total_length = BUS_LENGTH;
		bus->x_pos = TileX(tile) * TILE_SIZE + TILE_SIZE / 2;
		bus->y_pos = TileY(tile) * TILE_SIZE + TILE_SIZE / 2;
		bus->z_pos = LEVEL * TILE_HEIGHT;
		bus->UpdatePosition();
	}

	/** How much of a stop is taken on the side on which one drives into this direction. */
	static int Taken(TileIndex tile, DiagDirection dir)
	{
		return GetBuriedRoadStop(tile, LEVEL)->GetEntry(dir).GetOccupied();
	}

	/** One tile further, with a look at the bus and at the stop after every step. */
	TileIndex NextTile(std::function<void()> look = {})
	{
		const TileIndex from = bus->tile;
		for (uint step = 0; step < 100 && bus->tile == from; step++) {
			IndividualRoadVehicleController(bus, nullptr);
			if (look && bus->tile == from) look();
		}
		return bus->tile;
	}
};

TEST_CASE_METHOD(BuriedStopFixture, "A bus drives a stop below the ground through to its far end, whatever bend it comes from", "[underground][road-stop]")
{
	_settings_game.vehicle.road_side = GENERATE(RoadVehicleDrivingSide::Left, RoadVehicleDrivingSide::Right);
	const DiagDirection in = GENERATE(DiagDirection::NE, DiagDirection::SE, DiagDirection::SW, DiagDirection::NW);
	const DiagDirection out = ChangeDiagDir(in, GENERATE(DiagDirDiff::Left90, DiagDirDiff::Right90, DiagDirDiff::Same));
	CAPTURE(in, out);
	const TileIndex bend = TileXY(20, 20), before = TileAddByDiagDir(bend, ReverseDiagDir(in)), stop = TileAddByDiagDir(bend, out), behind = TileAddByDiagDir(stop, out);
	Road(before, AxisToRoadBits(DiagDirToAxis(in)));
	Road(bend, DiagDirToRoadBits(ReverseDiagDir(in)) | DiagDirToRoadBits(out));
	Stop(stop, out);
	Road(behind, AxisToRoadBits(DiagDirToAxis(out)));

	PutBus(before, in);
	REQUIRE(NextTile() == bend);
	REQUIRE(NextTile() == stop);
	const auto look = [&]() {
		CHECK(bus->state == (RVSB_IN_DT_ROAD_STOP | to_underlying(DiagDirToDiagTrackdir(out))));
		CHECK(DirToDiagDir(bus->direction) == out);
		CHECK(Taken(stop, out) == BUS_LENGTH);
		CHECK(Taken(stop, ReverseDiagDir(out)) == 0);
	};
	look();
	REQUIRE(NextTile(look) == behind);
	CHECK(bus->state == to_underlying(DiagDirToDiagTrackdir(out)));
	CHECK(Taken(stop, out) == 0);
	CHECK(Taken(stop, ReverseDiagDir(out)) == 0);
}

TEST_CASE_METHOD(BuriedStopFixture, "A bus is counted once in every stop of a row below the ground", "[underground][road-stop]")
{
	const DiagDirection dir = GENERATE(DiagDirection::NE, DiagDirection::SE, DiagDirection::SW, DiagDirection::NW);
	const bool stopped = GENERATE(false, true); // Whether it has loaded in the first one.
	CAPTURE(dir, stopped);
	std::array<TileIndex, 5> row{TileXY(20, 20)};
	for (size_t i = 1; i < row.size(); i++) row[i] = TileAddByDiagDir(row[i - 1], dir);
	Road(row.front(), AxisToRoadBits(DiagDirToAxis(dir)));
	for (size_t i = 1; i < 4; i++) Stop(row[i], dir);
	Road(row.back(), AxisToRoadBits(DiagDirToAxis(dir)));

	PutBus(row.front(), dir);
	for (size_t i = 1; i < 4; i++) {
		REQUIRE(NextTile() == row[i]);
		if (stopped && i == 1) SetBit(bus->state, RVS_ENTERED_STOP);
		for (size_t j = 1; j < 4; j++) CHECK(Taken(row[j], dir) == (i == j ? BUS_LENGTH : 0));
	}
	REQUIRE(NextTile() == row.back());
	for (size_t j = 1; j < 4; j++) CHECK(Taken(row[j], dir) == 0);
}

TEST_CASE_METHOD(BuriedStopFixture, "A bus crosses a stop below the ground that lies on a crossing", "[underground][road-stop]")
{
	const DiagDirection dir = GENERATE(DiagDirection::NE, DiagDirection::SE, DiagDirection::SW, DiagDirection::NW);
	CAPTURE(dir);
	const DiagDirection across = ChangeDiagDir(dir, DiagDirDiff::Right90);
	const TileIndex stop = TileXY(20, 20), before = TileAddByDiagDir(stop, ReverseDiagDir(dir)), behind = TileAddByDiagDir(stop, dir);
	Road(before, AxisToRoadBits(DiagDirToAxis(dir)));
	Road(behind, AxisToRoadBits(DiagDirToAxis(dir)));
	Road(stop, ROAD_ALL);
	Stop(stop, across);
	/* Many times, because it picks one of the ways by chance. */
	for (uint n = 0; n < 20; n++) {
		PutBus(before, dir);
		REQUIRE(NextTile() == stop);
		CHECK(bus->state == (RVSB_IN_DT_ROAD_STOP | to_underlying(DiagDirToDiagTrackdir(dir))));
		CHECK(NextTile() == behind);
		for (DiagDirection d : {dir, across, ReverseDiagDir(dir), ReverseDiagDir(across)}) CHECK(Taken(stop, d) == 0);
	}
}

TEST_CASE_METHOD(BuriedStopFixture, "No stop is built below the ground under a road vehicle", "[underground][road-stop]")
{
	/* A road, a bend and a crossing; the stop can need a piece of road more than there is. */
	const RoadBits bits = GENERATE(as<RoadBits>{}, ROAD_X, ROAD_SW | ROAD_SE, ROAD_ALL, ROAD_NE);
	const uint8_t kind = GENERATE(1, 2);
	const TileIndex tile = TileXY(20, 20), next = TileXY(21, 20);
	CAPTURE(bits.base(), kind);
	Road(tile, bits);
	Road(next, ROAD_X);
	const auto build = [&]() {
		return Command<Commands::BuriedRoadStation>::Do(DoCommandFlag::Execute, tile, tile, LEVEL, kind, to_underlying(ROADTYPE_ROAD),
				to_underlying(RoadStopType::Bus), to_underlying(DiagDirection::SW), false, ROADSTOP_CLASS_DFLT, 0, NEW_STATION);
	};
	PutBus(tile, DiagDirection::SW);
	/* Its rear part counts as well. */
	RoadVehicle *rear = RoadVehicle::Create();
	rear->owner = ours;
	rear->SetArticulatedPart();
	rear->buried_level = LEVEL;
	bus->SetNext(rear);
	for (const auto &[front_tile, rear_tile] : std::initializer_list<std::pair<TileIndex, TileIndex>>{{tile, tile}, {next, tile}}) {
		bus->tile = front_tile;
		bus->x_pos = TileX(front_tile) * TILE_SIZE + TILE_SIZE / 2;
		bus->UpdatePosition();
		rear->tile = rear_tile;
		rear->x_pos = TileX(rear_tile) * TILE_SIZE + TILE_SIZE / 2;
		rear->y_pos = TileY(rear_tile) * TILE_SIZE + TILE_SIZE / 2;
		rear->UpdatePosition();
		CHECK(build().GetErrorMessage() == STR_ERROR_ROAD_VEHICLE_IN_THE_WAY);
		CHECK(GetBuriedRoadStop(tile, LEVEL) == nullptr);
		CHECK(_buried_roads.at({LEVEL, tile}).bits == bits.base());
	}
	rear->tile = next;
	rear->x_pos = TileX(next) * TILE_SIZE + TILE_SIZE / 2;
	rear->UpdatePosition();
	CHECK(build().Succeeded());
	CHECK(GetBuriedRoadStop(tile, LEVEL) != nullptr);
}

TEST_CASE_METHOD(BuriedStopFixture, "A road that ends in the side of a stop below the ground does not lead into it", "[underground][road-stop]")
{
	const DiagDirection dir = GENERATE(DiagDirection::NE, DiagDirection::SE, DiagDirection::SW, DiagDirection::NW);
	CAPTURE(dir);
	const DiagDirection along = ChangeDiagDir(dir, DiagDirDiff::Right90);
	const TileIndex stop = TileXY(20, 20), side = TileAddByDiagDir(stop, ReverseDiagDir(dir)), before = TileAddByDiagDir(stop, ReverseDiagDir(along)), behind = TileAddByDiagDir(stop, along);
	Road(side, AxisToRoadBits(DiagDirToAxis(dir)));
	Road(stop, AxisToRoadBits(DiagDirToAxis(along)) | DiagDirToRoadBits(ReverseDiagDir(dir)));
	Stop(stop, along);
	Road(before, AxisToRoadBits(DiagDirToAxis(along)));
	Road(behind, AxisToRoadBits(DiagDirToAxis(along)));
	/* Nobody could turn into the way of the stop: it is driven through straight on. */
	PutBus(side, dir);
	for (uint step = 0; step < 200; step++) {
		IndividualRoadVehicleController(bus, nullptr);
		REQUIRE(bus->tile == side);
		REQUIRE(bus->buried_level == LEVEL);
	}
	/* And who drives through it does not turn out of it. */
	for (uint n = 0; n < 20; n++) {
		PutBus(before, along);
		REQUIRE(NextTile() == stop);
		REQUIRE(NextTile() == behind);
	}
}

TEST_CASE_METHOD(BuriedStopFixture, "A bus that cannot leave a stop below the ground turns round in it, as often as it has to", "[underground][road-stop]")
{
	const DiagDirection dir = GENERATE(DiagDirection::NE, DiagDirection::SE, DiagDirection::SW, DiagDirection::NW);
	const bool way_back = GENERATE(true, false);
	CAPTURE(dir, way_back);
	const TileIndex stop = TileXY(20, 20), before = TileAddByDiagDir(stop, ReverseDiagDir(dir));
	Road(before, AxisToRoadBits(DiagDirToAxis(dir)));
	Stop(stop, dir);
	PutBus(before, dir);
	REQUIRE(NextTile() == stop);
	if (way_back) {
		CHECK(NextTile() == before);
		CHECK(DirToDiagDir(bus->direction) == ReverseDiagDir(dir));
	} else {
		/* Somebody takes the road away behind it. */
		_buried_roads.erase({LEVEL, before});
		for (uint step = 0; step < 400; step++) {
			IndividualRoadVehicleController(bus, nullptr);
			REQUIRE(bus->tile == stop);
			REQUIRE(bus->buried_level == LEVEL);
			REQUIRE(Taken(stop, dir) + Taken(stop, ReverseDiagDir(dir)) <= BUS_LENGTH);
		}
		Road(before, AxisToRoadBits(DiagDirToAxis(dir)));
		for (uint i = 0; i < 3 && bus->tile == stop; i++) NextTile();
		CHECK(bus->tile == before);
	}
	CHECK(Taken(stop, dir) == 0);
	CHECK(Taken(stop, ReverseDiagDir(dir)) == 0);
}

TEST_CASE_METHOD(BuriedStopFixture, "A bus that stands across a stop below the ground finds its way out", "[underground][road-stop]")
{
	/* Once a stop could be built under a vehicle that was turning round at the end of a road. */
	const DiagDirection along = GENERATE(DiagDirection::NE, DiagDirection::SE), across = ChangeDiagDir(along, GENERATE(DiagDirDiff::Right90, DiagDirDiff::Left90));
	const bool road = GENERATE(true, false);
	CAPTURE(along, across, road);
	const TileIndex stop = TileXY(20, 20), one = TileAddByDiagDir(stop, along), other = TileAddByDiagDir(stop, ReverseDiagDir(along));
	Stop(stop, along);
	PutBus(stop, across);
	bus->state = to_underlying(DiagDirToDiagTrackdir(across)) + (TRACKDIR_RVREV_NE - TRACKDIR_X_NE);
	REQUIRE(IsReversingRoadTrackdir(static_cast<Trackdir>(bus->state)));
	if (!road) {
		/* It cannot leave the stop, but it stands along it from now on, and drives away as soon as there is a road. */
		for (uint step = 0; step < 400; step++) {
			IndividualRoadVehicleController(bus, nullptr);
			REQUIRE(bus->tile == stop);
			REQUIRE(bus->buried_level == LEVEL);
		}
	}
	Road(one, AxisToRoadBits(DiagDirToAxis(along)));
	Road(other, AxisToRoadBits(DiagDirToAxis(along)));
	for (uint i = 0; i < 3 && bus->tile == stop; i++) NextTile();
	CHECK((bus->tile == one || bus->tile == other));
	CHECK(DiagDirToAxis(DirToDiagDir(bus->direction)) == DiagDirToAxis(along));
	CHECK(Taken(stop, along) == 0);
	CHECK(Taken(stop, ReverseDiagDir(along)) == 0);
}

TEST_CASE_METHOD(BuriedStopFixture, "Blueprint - a one-way road below the ground is driven in the same direction after a copy of it was turned", "[blueprint][underground]")
{
	const Axis axis = GENERATE(Axis::X, Axis::Y);
	const DisallowedRoadDirections one_way = GENERATE(DRD_SOUTHBOUND, DRD_NORTHBOUND);
	const uint8_t rotation = GENERATE(0, 1, 2, 3);
	const bool reflected = GENERATE(false, true);
	CAPTURE(axis, one_way.base(), int(rotation), reflected);
	const TileIndex source = TileXY(20, 20), target = TileXY(24, 24);
	PutBus(TileXY(28, 28), DiagDirection::SW);
	const auto build = [](TileIndex tile, RoadBits bits, DisallowedRoadDirections one_way) {
		REQUIRE(CmdBuriedRoad(DoCommandFlag::Execute, tile, tile, to_underlying(ROADTYPE_ROAD), bits.base(), LEVEL, false, one_way).Succeeded());
	};
	const auto driven = [&](TileIndex tile) {
		const TrackdirBits ways = GetBuriedRoadTrackdirs(bus, tile, LEVEL);
		REQUIRE(HasExactlyOneBit(ways));
		return TrackdirToExitdir(FindFirstTrackdir(ways));
	};
	build(source, AxisToRoadBits(axis), one_way);
	Blueprint bp;
	bp.width = bp.height = 1;
	bp.roads.push_back({TileIndexDiffC{0, 0}, AxisToRoadBits(axis), ROADTYPE_ROAD, one_way});
	const Blueprint turned = TransformBlueprint(bp, rotation, reflected);
	REQUIRE(turned.roads.size() == 1);
	build(target, turned.roads[0].bits, turned.roads[0].one_way);
	CHECK(driven(target) == TransformBlueprintDiagDir(driven(source), rotation, reflected));
}

TEST_CASE_METHOD(BuriedStopFixture, "A stop below the ground or on a bridge keeps its look when the last one like it on the surface goes", "[underground][road-stop]")
{
	const TileIndex stop = TileXY(20, 20);
	Stop(stop, DiagDirection::SW);
	Station *st = Station::Get(StationID{_buried_roads.at({LEVEL, stop}).facility});
	RoadStopSpec look;
	st->roadstop_speclist.resize(2);
	st->roadstop_speclist[1].spec = &look;
	st->roadstop_speclist[1].grfid = GrfID{"\x01\x02\x03\x04"};
	SECTION("below the ground") { _buried_roads.at({LEVEL, stop}).stop_specindex = 1; }
	SECTION("on a bridge") { st->bridge_road_stop_styles = {1}; }
	DeallocateRoadStopSpecFromStation(st, 1);
	REQUIRE(st->roadstop_speclist.size() == 2);
	CHECK(st->roadstop_speclist[1].spec == &look);
	/* It is forgotten with the last one. */
	_buried_roads.at({LEVEL, stop}).stop_specindex = 0;
	st->bridge_road_stop_styles.clear();
	DeallocateRoadStopSpecFromStation(st, 1);
	CHECK(st->roadstop_speclist.empty());
}

TEST_CASE_METHOD(BuriedStopFixture, "What stands above a stop below the ground is not taken for a stop when a vehicle comes", "[underground][road-stop]")
{
	const TileIndex stop = TileXY(20, 20);
	Stop(stop, DiagDirection::SW);
	Station *st = Station::Get(StationID{_buried_roads.at({LEVEL, stop}).facility});
	RoadStopSpec look;
	look.animation.triggers.Set(StationAnimationTrigger::VehicleArrives);
	look.cargo_triggers.Set(CargoType{0});
	st->roadstop_speclist.resize(3);
	st->roadstop_speclist[2].spec = &look;
	st->roadstop_speclist[2].grfid = GrfID{"\x01\x02\x03\x04"};
	StationUpdateRoadStopCachedTriggers(st);
	REQUIRE(st->cached_roadstop_anim_triggers.Test(StationAnimationTrigger::VehicleArrives));
	/* The kind of this track is kept where a stop keeps the number of its look. Where that keeps the number of its station, a house has the one of
	 * its town: it can be the number of any station, or of none. */
	MakeRailNormal(stop, ours, TRACK_BIT_X, static_cast<RailType>(2));
	_m[stop].m2 = GENERATE(0, 5);
	TriggerRoadStopRandomisation(st, stop, StationRandomTrigger::VehicleArrives);
	TriggerRoadStopAnimation(st, stop, StationAnimationTrigger::VehicleArrives);
	CHECK(st->custom_roadstop_tile_data.empty());
	CHECK(st->tile_waiting_random_triggers.empty());
}

/** A long lorry of three parts, which is driven over roads below the ground. */
class LongLorryFixture : public BuriedStopFixture {
protected:
	static constexpr std::array<uint8_t, 3> LENGTHS{8, 8, 6};
	static constexpr std::array<size_t, 3> BEHIND{0, 8, 16}; ///< How many steps each part is behind the first one.

	/** Where a part is, and where in its drive data. Only the first part knows that it is in a stop. */
	struct Place {
		TileIndex tile;
		int level, state, frame, x, y;
		bool operator==(const Place &) const = default;
	};
	std::array<RoadVehicle *, 3> parts{};
	std::vector<Place> way; ///< Where the first part was after each of its steps.

	~LongLorryFixture() { _engine_pool.CleanPool(); }

	static Place PlaceOf(const RoadVehicle *part)
	{
		const int state = HasBit(part->state, RVS_IN_DT_ROAD_STOP) ? part->state & RVSB_ROAD_STOP_TRACKDIR_MASK : part->state;
		return {part->tile, part->buried_level, state, part->frame, part->x_pos, part->y_pos};
	}

	/** Put all parts at the same place. They start one after the other, as out of a depot. */
	void PutLorry(TileIndex tile, DiagDirection heading)
	{
		const EngineID make = Engine::Create(VehicleType::Road, 0)->index;
		for (size_t i = 0; i < parts.size(); i++) {
			bus = nullptr;
			PutBus(tile, heading);
			parts[i] = bus;
			bus->engine_type = make;
			bus->gcache.cached_veh_length = LENGTHS[i];
			if (i == 0) continue;
			bus->ClearFrontEngine();
			bus->SetArticulatedPart();
			parts[i - 1]->SetNext(bus);
		}
		bus = parts[0];
		bus->gcache.cached_total_length = 22;
		bus->dest_tile = TileXY(60, 60); // No road leads there: it takes every way that there is.
		way = {PlaceOf(bus)};
	}

	/** One step of the whole lorry. Each part has to come where the first one was when it was as far. */
	void Step()
	{
		if (!IndividualRoadVehicleController(parts[0], nullptr)) return; // It waits, and the others with it.
		way.push_back(PlaceOf(parts[0]));
		for (size_t i = 1; i < parts.size() && way.size() > BEHIND[i] + 1; i++) {
			CAPTURE(i, way.size(), TileX(parts[i]->tile), TileY(parts[i]->tile), int(parts[i]->state), int(parts[i]->frame));
			CAPTURE(TileX(parts[i - 1]->tile), TileY(parts[i - 1]->tile), int(parts[i - 1]->state), int(parts[i - 1]->frame));
			REQUIRE(IndividualRoadVehicleController(parts[i], parts[i - 1]));
			REQUIRE(PlaceOf(parts[i]) == way[way.size() - 1 - BEHIND[i]]);
		}
	}
};

TEST_CASE_METHOD(LongLorryFixture, "Every part of a long lorry drives below the ground where the first one has driven", "[underground][road-mouth]")
{
	_settings_game.vehicle.road_side = GENERATE(RoadVehicleDrivingSide::Left, RoadVehicleDrivingSide::Right);
	const TileIndex centre = TileXY(20, 20);

	SECTION("a crossing that leads nowhere") {
		Road(centre, ROAD_ALL);
	}
	SECTION("a net of crossings, bends and dead ends") {
		for (int y = 0; y < 3; y++) for (int x = 0; x < 3; x++) Road(TileAddXY(centre, x, y), ROAD_ALL);
		Road(TileAddXY(centre, 3, 0), ROAD_X);
		Road(TileAddXY(centre, 4, 0), ROAD_NE | ROAD_SE);
		Road(TileAddXY(centre, 4, 1), ROAD_NW | ROAD_NE);
		Road(TileAddXY(centre, 3, 1), ROAD_ALL ^ ROAD_NW);
		Road(TileAddXY(centre, 1, 3), ROAD_Y);
		Road(TileAddXY(centre, 0, -1), ROAD_ALL ^ ROAD_NE);
	}
	SECTION("a stop between two crossings") {
		Road(centre, ROAD_ALL);
		Road(TileAddXY(centre, 2, 0), ROAD_ALL);
		Stop(TileAddXY(centre, 1, 0), DiagDirection::SW);
	}

	PutLorry(centre, DiagDirection::SW);
	for (uint step = 0; step < 20000; step++) Step();
	CHECK(way.size() > 15000);
}

TEST_CASE_METHOD(LongLorryFixture, "Every part of a long lorry turns round in the mouth of a tunnel as the first one did", "[underground][road-mouth]")
{
	_settings_game.vehicle.road_side = GENERATE(RoadVehicleDrivingSide::Left, RoadVehicleDrivingSide::Right);
	const Axis axis = GENERATE(Axis::X, Axis::Y);
	const int lead = GENERATE(0, 2);
	const bool crossings = GENERATE(false, true);
	CAPTURE(axis, lead, crossings);
	const TileIndex first = TileXY(40, 40);
	BuildTunnel(first, axis);
	/* Right behind each mouth a crossing with two short roads that lead nowhere: a short bend right after the turn. */
	if (crossings) {
		for (int n : {1, int(LENGTH) - 2}) {
			const TileIndex crossing = At(first, axis, n);
			Road(crossing, ROAD_ALL);
			for (int side : {-1, 1}) Road(axis == Axis::X ? TileAddXY(crossing, 0, side) : TileAddXY(crossing, side, 0), axis == Axis::X ? ROAD_Y : ROAD_X);
		}
	}
	/* With a piece of road before each mouth, or with none, so that it turns round in the mouth itself. */
	if (lead > 0) {
		REQUIRE(DragRoad(At(first, axis, -lead), At(first, axis, -1), axis).Succeeded());
		REQUIRE(DragRoad(At(first, axis, LENGTH), At(first, axis, LENGTH + lead - 1), axis).Succeeded());
	}
	PutLorry(At(first, axis, 2), axis == Axis::X ? DiagDirection::SW : DiagDirection::SE);
	for (uint step = 0; step < 5000; step++) Step();
	CHECK(way.size() > 4000);
	/* It has been at both ends. */
	for (int n : {0, int(LENGTH) - 1}) CHECK(std::ranges::any_of(way, [&](const Place &place) { return place.tile == At(first, axis, n); }));
}

TEST_CASE_METHOD(LongLorryFixture, "A long lorry turns round below the ground, and before a tunnel, when the player says so", "[underground][road-mouth]")
{
	SECTION("on a road below the ground") {
		const TileIndex first = TileXY(14, 20);
		for (int n = 0; n < 12; n++) Road(TileAddXY(first, n, 0), ROAD_X);
		PutLorry(TileAddXY(first, 2, 0), DiagDirection::SW);
		for (uint step = 0; step < 40; step++) Step();
		REQUIRE(DirToDiagDir(bus->direction) == DiagDirection::SW);
		const TileIndex there = bus->tile;
		REQUIRE(Command<Commands::TurnRoadVehicle>::Do(DoCommandFlag::Execute, bus->index).Succeeded());
		for (uint step = 0; step < 30; step++) {
			Step();
			REQUIRE(TileX(bus->tile) <= TileX(there));
		}
		CHECK(DirToDiagDir(bus->direction) == DiagDirection::NE);
		CHECK(bus->reverse_ctr == 0);
	}
	SECTION("before the mouth of a tunnel") {
		const TileIndex first = TileXY(40, 40);
		BuildTunnel(first, Axis::X);
		REQUIRE(DragRoad(TileAddXY(first, -2, 0), TileAddXY(first, -1, 0), Axis::X).Succeeded());
		PutLorry(TileAddXY(first, 3, 0), DiagDirection::NE);
		/* Out of the tunnel, to the end of the road, and back to the mouth. */
		for (uint step = 0; step < 500 && (bus->tile != TileAddXY(first, -1, 0) || DirToDiagDir(bus->direction) != DiagDirection::SW || bus->frame < 9); step++) Step();
		REQUIRE(bus->tile == TileAddXY(first, -1, 0));
		REQUIRE(Command<Commands::TurnRoadVehicle>::Do(DoCommandFlag::Execute, bus->index).Succeeded());
		for (uint step = 0; step < 20; step++) {
			Step();
			REQUIRE(TileX(bus->tile) < TileX(first));
		}
		CHECK(DirToDiagDir(bus->direction) == DiagDirection::NE);
		CHECK(bus->reverse_ctr == 0);
	}
}

TEST_CASE_METHOD(LongLorryFixture, "A long lorry whose parts were torn apart below the ground comes together again", "[underground][road-mouth]")
{
	/* The first part has driven so many steps alone, as once when the others did not know their way after a turn. */
	const uint alone = GENERATE(1, 7, 20, 40, 77);
	const bool depot = GENERATE(false, true);
	CAPTURE(alone, depot);
	const TileIndex centre = TileXY(20, 20), shed = TileAddXY(centre, 4, 0);
	if (depot) {
		for (int x = 0; x < 4; x++) Road(TileAddXY(centre, x, 0), ROAD_X);
		REQUIRE(Command<Commands::BuildBuriedRoadDepot>::Do(DoCommandFlag::Execute, shed, LEVEL, ROADTYPE_ROAD, DiagDirection::NE).Succeeded());
	} else {
		for (int y = 0; y < 3; y++) for (int x = 0; x < 3; x++) Road(TileAddXY(centre, x, y), ROAD_ALL);
	}
	PutLorry(centre, DiagDirection::SW);
	for (uint step = 0; step < 20; step++) Step();
	for (uint step = 0; step < alone; step++) IndividualRoadVehicleController(parts[0], nullptr);
	for (uint step = 0; step < 300; step++) {
		for (size_t i = 0; i < parts.size(); i++) REQUIRE(IndividualRoadVehicleController(parts[i], i == 0 ? nullptr : parts[i - 1]));
	}
	for (size_t i = 1; i < parts.size(); i++) {
		CAPTURE(i);
		CHECK(abs(parts[i]->x_pos - parts[i - 1]->x_pos) <= LENGTHS[i - 1]);
		CHECK(abs(parts[i]->y_pos - parts[i - 1]->y_pos) <= LENGTHS[i - 1]);
		CHECK(parts[i]->z_pos == parts[i - 1]->z_pos);
		CHECK(parts[i]->buried_level == LEVEL);
	}
	for (const RoadVehicle *part : parts) {
		CHECK(part->IsInDepot() == depot);
		CHECK(part->vehstatus.Test(VehState::Hidden) == depot);
		if (depot) CHECK(part->tile == shed);
	}
}

TEST_CASE_METHOD(LongLorryFixture, "A part of a long lorry that has come out of a tunnel alone finds the others again", "[underground][road-mouth]")
{
	/* An older version let it drive on alone wherever there was only one way. Where it cannot follow the one in front, it goes to it. */
	const bool turning = GENERATE(false, true);
	const DiagDirection front = GENERATE(DiagDirection::SE, DiagDirection::SW);
	CAPTURE(turning, front);
	const TileIndex first = TileXY(40, 40), outside = TileAddXY(first, -1, 0), crossing = At(first, Axis::X, 2);
	BuildTunnel(first, Axis::X);
	REQUIRE(DragRoad(TileAddXY(first, turning ? -1 : -4, 0), outside, Axis::X).Succeeded());
	Road(crossing, ROAD_ALL);
	Road(TileAddXY(crossing, 0, 1), ROAD_Y);
	PutLorry(crossing, front);
	RoadVehicle *lost = parts[1];
	lost->tile = outside;
	lost->buried_level = INT16_MIN;
	lost->direction = DiagDirToDir(DiagDirection::NE);
	lost->state = to_underlying(DiagDirToDiagTrackdir(DiagDirection::NE));
	lost->frame = 0;
	lost->x_pos = TileX(outside) * TILE_SIZE + TILE_SIZE / 2;
	lost->y_pos = TileY(outside) * TILE_SIZE + TILE_SIZE / 2;
	lost->z_pos = GetSlopePixelZ(lost->x_pos, lost->y_pos);
	lost->UpdatePosition();

	bool together = false;
	for (uint step = 0; step < 200 && !together; step++) {
		IndividualRoadVehicleController(lost, parts[0]);
		together = PlaceOf(lost) == PlaceOf(parts[0]) && lost->z_pos == parts[0]->z_pos;
	}
	CHECK(together);
}

TEST_CASE_METHOD(RoadMouthFixture, "A road laid below the ground up to the tile of a mouth is a whole one there", "[underground][road-mouth]")
{
	const TileIndex first = TileXY(10, 10);
	BuildTunnel(first, Axis::X);
	for (uint n : {0u, LENGTH - 1}) CHECK(_buried_roads.at({0, At(first, Axis::X, n)}).bits == ROAD_X.base());
}

/** Everything that belongs to roads and railways below the ground, to compare it. */
struct BelowGround {
	std::map<TileIndex, uint8_t> mouths = _unfinished_road_portals;
	std::map<TileIndex, uint32_t> rail_mouths = _unfinished_portals;
	std::map<std::pair<int, TileIndex>, std::array<int, 9>> rails;
	std::map<std::pair<int, TileIndex>, int16_t> corners = _underground_corners;
	std::map<std::pair<int, TileIndex>, std::array<int, 7>> roads;
	std::vector<uint8_t> surface;

	BelowGround()
	{
		for (const auto &[key, road] : _buried_roads) {
			this->roads[key] = {road.bits, road.owner, road.roadtype, to_underlying(road.uphill), road.stop_kind, road.one_way.base(), road.IsDepot()};
		}
		for (const auto &[key, rail] : _buried_tracks) {
			this->rails[key] = {rail.bits, rail.owner, int(rail.label), to_underlying(rail.uphill), rail.signals, rail.one_way, rail.semaphore, rail.facility != UINT16_MAX, rail.IsDepot()};
		}
		for (TileIndex tile(0); tile != Map::Size(); ++tile) {
			this->surface.push_back(to_underlying(GetTileType(tile)));
			this->surface.push_back(IsPlainRailTile(tile) ? GetTrackBits(tile) : 0);
			this->surface.push_back(IsNormalRoadTile(tile) ? GetRoadBits(tile, RoadTramType::Road).base() : 0);
			this->surface.push_back(TileHeight(tile));
		}
	}
	bool operator==(const BelowGround &) const = default;
};

class RoadTunnelCopyFixture : public RoadMouthFixture {
protected:
	static constexpr uint LEAD = 2; ///< Tiles of road before each mouth.
	static inline const TileIndex source = TileIndex{4 * 64 + 4}, target = TileIndex{30 * 64 + 30};

	AutoRestoreBackup<Money> terraform_price{_price[Price::Terraform], Money{70}};
	AutoRestoreBackup<Money> bus_price{_price[Price::BuildStationBus], Money{90}};
	AutoRestoreBackup<Money> depot_price{_price[Price::BuildDepotRoad], Money{110}};
	AutoRestoreBackup<bool> distant{_settings_game.station.distant_join_stations, true};
	AutoRestoreBackup<uint8_t> spread{_settings_game.station.station_spread, 12};

	static TileIndex Along(int n) { return TileAddXY(source, n, 2); }

	/** Give the land along the X axis a profile, the same over the whole width of the area that is copied. */
	static void Shape(TileIndex origin, std::span<const int> heights, int width = 6)
	{
		for (int x = 0; x < int(heights.size()); ++x) for (int y = 0; y <= width; ++y) SetTileHeight(TileAddXY(origin, x, y), heights[x]);
	}

	/** Road, mouth, road below, mouth, road. */
	void BuildLine(DisallowedRoadDirections one_way = {})
	{
		static constexpr std::array profile{0, 0, 0, 1, 1, 1, 1, 1, 0, 0, 0, 0};
		Shape(source, profile);
		REQUIRE(Mouth(Along(2)).Succeeded());
		REQUIRE(Mouth(Along(7)).Succeeded());
		REQUIRE(Command<Commands::BuildLongBuriedRoad>::Do(DoCommandFlag::Execute, Along(6), Along(3), to_underlying(ROADTYPE_ROAD),
				to_underlying(Axis::X), false, true, false, 0, one_way).Succeeded());
		REQUIRE(DragRoad(Along(0), Along(1), Axis::X).Succeeded());
		REQUIRE(DragRoad(Along(8), Along(9), Axis::X).Succeeded());
	}

	static Blueprint Copy(uint length = 10)
	{
		Blueprint bp;
		CopyAreaToBlueprint(TileArea(source, length, 5), bp);
		return bp;
	}

	/** Lift the land at the target to the shape of the copy, so that its lowest corner lies \a above the sea. */
	static void ShapeTarget(const Blueprint &turned, int above)
	{
		/* The copy ends at its outermost parts. Around it the land goes on as at its edge, for what is moved below the ground beside it. */
		for (int y = -3; y <= turned.height + 3; ++y) {
			for (int x = -3; x <= turned.width + 3; ++x) {
				const uint cx = Clamp<int>(x, 0, turned.width), cy = Clamp<int>(y, 0, turned.height);
				SetTileHeight(TileAddXY(target, x, y), above + turned.corner_heights[cy * (turned.width + 1) + cx]);
			}
		}
	}

	static CommandCost Paste(const BlueprintPasteData &data)
	{
		/* Over the wire and back, as in a network game. */
		std::vector<uint8_t> bytes;
		data.Serialise(BufferSerialisationRef(bytes));
		DeserialisationBuffer reader(bytes.data(), bytes.size());
		BlueprintPasteData sent;
		REQUIRE(sent.Deserialise(reader, {}));

		const BelowGround before;
		const CommandCost estimate = Command<Commands::PasteBlueprint>::Do({}, target, sent);
		REQUIRE(before == BelowGround());
		ClearBlueprintUndoStack();
		const CommandCost built = Command<Commands::PasteBlueprint>::Do(DoCommandFlag::Execute, target, sent);
		CHECK(built.Succeeded() == estimate.Succeeded());
		CHECK(built.GetCost() == estimate.GetCost());
		return built;
	}
};

TEST_CASE_METHOD(RoadTunnelCopyFixture, "Blueprint - a copy from the surface holds the tunnel, turned, mirrored and raised", "[blueprint][underground][road-mouth]")
{
	const DisallowedRoadDirections one_way = GENERATE(DisallowedRoadDirections{}, DisallowedRoadDirections{DisallowedRoadDirection::Northbound});
	BuildLine(one_way);
	const Blueprint bp = Copy();
	REQUIRE(bp.tunnel_mouths.size() == 2);
	REQUIRE(bp.tunnel_roads.size() == 4);
	CHECK(bp.roads.size() == 4);

	const uint8_t rotation = GENERATE(0, 1, 2, 3);
	const bool reflected = GENERATE(false, true);
	const int above = GENERATE(0, 3);
	const Blueprint turned = TransformBlueprint(bp, rotation, reflected);
	ShapeTarget(turned, above);
	const BelowGround before;

	BlueprintPasteOptions options;
	options.rotation = rotation;
	options.reflected = reflected;
	const auto data = PrepareBlueprintPaste(bp, options, INVALID_RAILTYPE);
	REQUIRE(Paste(data).Succeeded());
	CHECK(TakeBlueprintTunnelError().Succeeded());

	const Axis axis = rotation % 2 == 0 ? Axis::X : Axis::Y;
	for (const auto &mouth : turned.tunnel_mouths) {
		const TileIndex tile = TileAddXY(target, mouth.offset.x, mouth.offset.y);
		CHECK(_unfinished_road_portals.contains(tile));
		CHECK(IsTileOwner(tile, ours));
	}
	for (const auto &road : turned.tunnel_roads) {
		const TileIndex tile = TileAddXY(target, road.offset.x, road.offset.y);
		REQUIRE(_buried_roads.contains({above, tile}));
		CHECK(_buried_roads.at({above, tile}).bits == AxisToRoadBits(axis).base());
		CHECK(_buried_roads.at({above, tile}).one_way == road.one_way);
		CHECK(road.one_way.Any() == one_way.Any());
	}
	for (const auto &road : turned.roads) CHECK(GetRoadBits(TileAddXY(target, road.offset.x, road.offset.y), RoadTramType::Road) == road.bits);

	/* A copy of the copy is the same. */
	Blueprint again;
	CopyAreaToBlueprint(TileArea(target, turned.width, turned.height), again);
	CHECK(again.tunnel_mouths.size() == bp.tunnel_mouths.size());
	CHECK(again.tunnel_roads.size() == bp.tunnel_roads.size());

	Undo();
	CHECK(before == BelowGround());
	CHECK(GetBlueprintUndoRecord() == nullptr);
}

TEST_CASE_METHOD(RoadTunnelCopyFixture, "Blueprint - a tunnel between two heights is copied with its ramp", "[blueprint][underground][road-mouth]")
{
	static constexpr std::array profile{0, 1, 2, 3, 3, 3, 3, 2, 1, 1, 1};
	Shape(source, profile);
	const bool from_above = GENERATE(false, true);
	auto lay = [](int first, int last, int16_t level) {
		return Command<Commands::BuildLongBuriedRoad>::Do(DoCommandFlag::Execute, Along(last), Along(first), to_underlying(ROADTYPE_ROAD), to_underlying(Axis::X), false, true, false, level, DisallowedRoadDirections{});
	};
	REQUIRE(Mouth(Along(7)).Succeeded());
	if (from_above) {
		/* Down at once behind the upper mouth, where only the plane above can be dug down. */
		REQUIRE(CmdLevelUnderground(DoCommandFlag::Execute, TileAddXY(Along(6), 0, 1), Along(5), false, LevelMode::Lower, 1).Succeeded());
		REQUIRE(lay(6, 6, 1).Succeeded());
		REQUIRE(lay(5, 5, 0).Succeeded());
	} else {
		REQUIRE(Mouth(Along(0)).Succeeded());
		REQUIRE(CmdLevelUnderground(DoCommandFlag::Execute, TileAddXY(Along(4), 0, 1), Along(4), false, LevelMode::Raise, 0).Succeeded());
		REQUIRE(lay(1, 3, 0).Succeeded());
		REQUIRE(lay(4, 6, 1).Succeeded());
	}
	const TileIndex ramp = Along(from_above ? 6 : 3);
	REQUIRE(_buried_roads.at({0, ramp}).uphill == DiagDirection::SW);

	const Blueprint bp = Copy(8);
	REQUIRE(bp.tunnel_mouths.size() == (from_above ? 1 : 2));
	REQUIRE(bp.tunnel_roads.size() == (from_above ? 2 : 6));
	for (const auto &road : bp.tunnel_roads) CHECK(road.cut_above == from_above);

	const uint8_t rotation = GENERATE(0, 1, 2, 3);
	const bool reflected = GENERATE(false, true);
	const Blueprint turned = TransformBlueprint(bp, rotation, reflected);
	ShapeTarget(turned, 2);
	const BelowGround before;
	BlueprintPasteOptions options;
	options.rotation = rotation;
	options.reflected = reflected;
	REQUIRE(Paste(PrepareBlueprintPaste(bp, options, INVALID_RAILTYPE)).Succeeded());
	CHECK(TakeBlueprintTunnelError().Succeeded());
	uint ramps = 0;
	for (const auto &road : turned.tunnel_roads) {
		const std::pair<int, TileIndex> key{road.level + (from_above ? 2 : 2), TileAddXY(target, road.offset.x, road.offset.y)};
		REQUIRE(_buried_roads.contains(key));
		CHECK(_buried_roads.at(key).uphill == road.uphill);
		ramps += road.uphill != DiagDirection::Invalid;
	}
	CHECK(ramps == 1);
	Undo();
	CHECK(before == BelowGround());
}

TEST_CASE_METHOD(RoadTunnelCopyFixture, "Blueprint - a tunnel that cannot be built is left out as a whole, with the reason", "[blueprint][underground][road-mouth]")
{
	BuildLine();
	const Blueprint bp = Copy();
	auto data = PrepareBlueprintPaste(bp, {}, INVALID_RAILTYPE);
	const auto middle = [&]() {
		const auto &road = bp.tunnel_roads[2];
		return TileAddXY(target, road.offset.x, road.offset.y);
	}();
	StringID reason = INVALID_STRING_ID;
	bool others_built = true;

	SECTION("flat land") {
		reason = STR_ERROR_UNDERGROUND_PORTALS;
	}
	SECTION("slopes at other heights") {
		ShapeTarget(bp, 0);
		const auto &far_mouth = bp.tunnel_mouths[1];
		for (int x = 1; x <= 4; ++x) for (int y = -1; y <= 2; ++y) SetTileHeight(TileAddXY(target, far_mouth.offset.x + x, far_mouth.offset.y + y), 1);
		for (int x = -2; x <= 0; ++x) for (int y = -1; y <= 2; ++y) SetTileHeight(TileAddXY(target, far_mouth.offset.x + x, far_mouth.offset.y + y), 2);
		reason = STR_BLUEPRINT_ERROR_TUNNEL_HEIGHTS;
	}
	SECTION("slopes the other way round") {
		ShapeTarget(bp, 0);
		for (const auto &mouth : bp.tunnel_mouths) {
			for (int y = -1; y <= 2; ++y) {
				SetTileHeight(TileAddXY(target, mouth.offset.x, mouth.offset.y + y), mouth.uphill == DiagDirection::SW);
				SetTileHeight(TileAddXY(target, mouth.offset.x + 1, mouth.offset.y + y), mouth.uphill != DiagDirection::SW);
			}
		}
		reason = STR_ERROR_LAND_SLOPED_IN_WRONG_DIRECTION;
	}
	SECTION("a valley over the road") {
		ShapeTarget(bp, 0);
		SetTileHeight(middle, 0);
		reason = STR_ERROR_UNDERGROUND_COVER;
	}
	SECTION("somebody else's road below") {
		ShapeTarget(bp, 0);
		_current_company = theirs;
		REQUIRE(CmdBuriedRoad(DoCommandFlag::Execute, middle, middle, to_underlying(ROADTYPE_ROAD), ROAD_Y.base(), 0, false).Succeeded());
		_current_company = ours;
		reason = STR_ERROR_OWNED_BY;
	}
	SECTION("a ramp of ours that comes up to this level") {
		ShapeTarget(bp, 0);
		_buried_roads[{-1, middle}] = BuriedRoad{middle, -1, ROAD_X.base(), static_cast<uint8_t>(ours.base()), to_underlying(ROADTYPE_ROAD), DiagDirection::SW};
		reason = STR_ERROR_ANOTHER_TUNNEL_IN_THE_WAY;
	}
	SECTION("a building on the slope is not torn down") {
		ShapeTarget(bp, 0);
		const auto &mouth = bp.tunnel_mouths[1];
		const TileIndex slope = TileAddXY(target, mouth.offset.x, mouth.offset.y);
		MakeRoadNormal(slope, ROAD_X, ROADTYPE_ROAD, INVALID_ROADTYPE, TownID::Invalid(), ours, ours);
		reason = STR_ERROR_MUST_REMOVE_ROAD_FIRST;
	}
	SECTION("too little money for all of it") {
		ShapeTarget(bp, 0);
		Company::Get(ours)->money = 1500;
		reason = STR_ERROR_NOT_ENOUGH_CASH_REQUIRES_CURRENCY;
		others_built = false;
	}
	SECTION("the edge of the map") {
		const TileIndex edge = TileXY(Map::MaxX() - 5, 30);
		const auto mouths = _unfinished_road_portals;
		REQUIRE(Command<Commands::PasteBlueprint>::Do(DoCommandFlag::Execute, edge, data).Succeeded());
		CHECK(_unfinished_road_portals == mouths);
		CHECK(TakeBlueprintTunnelError().GetErrorMessage() == STR_ERROR_TOO_CLOSE_TO_EDGE_OF_MAP);
		return;
	}

	const BelowGround before;
	CHECK((TestBlueprintPaste(target, data).misfits == 0) == (reason == STR_ERROR_NOT_ENOUGH_CASH_REQUIRES_CURRENCY));
	const CommandCost estimate = Command<Commands::PasteBlueprint>::Do({}, target, data);
	ClearBlueprintUndoStack();
	const CommandCost built = Command<Commands::PasteBlueprint>::Do(DoCommandFlag::Execute, target, data);
	const BelowGround after;
	CHECK(after.mouths == before.mouths);
	CHECK(after.roads == before.roads);
	CHECK(after.corners == before.corners);
	const TileIndex lead = TileAddXY(target, 0, 0);
	if (others_built) {
		REQUIRE(built.Succeeded());
		CHECK(IsNormalRoadTile(lead));
		CHECK(built.GetCost() == estimate.GetCost());
		CHECK(TakeBlueprintTunnelError().GetErrorMessage() == reason);
		CHECK(TakeBlueprintTunnelError().Succeeded());
		Undo();
		CHECK(before == BelowGround());
	} else {
		CHECK(built.GetErrorMessage() == reason);
	}
}

TEST_CASE_METHOD(RoadTunnelCopyFixture, "Blueprint - a tunnel brings its stop and its depot along", "[blueprint][underground][road-mouth]")
{
	BuildLine();
	const TileIndex stop = Along(4), junction = Along(5), depot = TileAddXY(junction, 0, 1);
	REQUIRE(Command<Commands::BuriedRoadStation>::Do(DoCommandFlag::Execute, stop, stop, 0, 1, to_underlying(ROADTYPE_ROAD), to_underlying(RoadStopType::Bus),
			to_underlying(DiagDirection::SW), false, ROADSTOP_CLASS_DFLT, 0, NEW_STATION).Succeeded());
	REQUIRE(CmdBuriedRoad(DoCommandFlag::Execute, junction, junction, to_underlying(ROADTYPE_ROAD), ROAD_SE.base(), 0, false).Succeeded());
	REQUIRE(Command<Commands::BuildBuriedRoadDepot>::Do(DoCommandFlag::Execute, depot, 0, ROADTYPE_ROAD, DiagDirection::NW).Succeeded());

	const Blueprint bp = Copy();
	REQUIRE(bp.tunnel_stops.size() == 1);
	REQUIRE(bp.tunnel_depots.size() == 1);
	REQUIRE(bp.tunnel_roads.size() == 4);
	ShapeTarget(bp, 1);
	const BelowGround before;

	const bool with_stations = GENERATE(true, false);
	BlueprintPasteOptions options;
	options.with_stations = with_stations;
	REQUIRE(Paste(PrepareBlueprintPaste(bp, options, INVALID_RAILTYPE)).Succeeded());
	const auto at = [&](TileIndexDiffC offset) { return TileAddXY(target, offset.x, offset.y); };
	const TileIndex new_stop = at(bp.tunnel_stops[0].stop.offset);
	CHECK((GetBuriedRoadStop(new_stop, 1) != nullptr) == with_stations);
	CHECK(_buried_roads.at({1, new_stop}).bits == ROAD_X.base());
	if (with_stations) CHECK(_buried_roads.at({1, new_stop}).facility != _buried_roads.at({0, stop}).facility);
	CHECK(FindBuriedRoadDepot(at(bp.tunnel_depots[0].depot.offset), 1) != nullptr);
	CHECK(ValidateBuriedRoadDepots());
	Undo();
	CHECK(before == BelowGround());
	CHECK(GetBuriedRoadStop(stop, 0) != nullptr);
}

TEST_CASE_METHOD(RoadTunnelCopyFixture, "A station below the ground has its bounds again after loading", "[underground][road-mouth]")
{
	BuildLine();
	const TileIndex stop = Along(4);
	REQUIRE(Command<Commands::BuriedRoadStation>::Do(DoCommandFlag::Execute, stop, stop, 0, 1, to_underlying(ROADTYPE_ROAD), to_underlying(RoadStopType::Bus),
			to_underlying(DiagDirection::SW), false, ROADSTOP_CLASS_DFLT, 0, NEW_STATION).Succeeded());
	Station *st = Station::Get(StationID{_buried_roads.at({0, stop}).facility});
	const Rect bounds = st->rect;
	/* Loading finds the tiles of a station on the map, and a stop below the ground is not there. */
	st->rect.MakeEmpty();
	AfterLoadStations();
	CHECK(st->rect.left == bounds.left);
	CHECK(st->rect.right == bounds.right);
	CHECK(st->rect.top == bounds.top);
	CHECK(st->rect.bottom == bounds.bottom);
	CHECK_FALSE(st->rect.IsEmpty());
}

TEST_CASE_METHOD(RoadTunnelCopyFixture, "A station that loses a stop below the ground is the same as after loading", "[underground][road-mouth]")
{
	BuildLine();
	const auto stop = [](TileIndex tile, StationID station, bool remove) {
		return Command<Commands::BuriedRoadStation>::Do(DoCommandFlag::Execute, tile, tile, 0, 1, to_underlying(ROADTYPE_ROAD), to_underlying(RoadStopType::Bus),
				to_underlying(DiagDirection::SW), remove, ROADSTOP_CLASS_DFLT, 0, station).Succeeded();
	};
	REQUIRE(stop(Along(4), NEW_STATION, false));
	Station *st = Station::Get(StationID{_buried_roads.at({0, Along(4)}).facility});
	SECTION("Another stop is left") {
		REQUIRE(stop(Along(5), st->index, false));
		REQUIRE(stop(Along(4), StationID::Invalid(), true));
		CHECK(st->buried_level == INT16_MIN); // Only a platform sets it.
		CHECK(st->buried_road_levels.size() == 1);
	}
	SECTION("A platform on the same level is left") {
		const TileIndex platform = TileAddXY(Along(4), 0, 1);
		REQUIRE(Command<Commands::BuriedFacility>::Do(DoCommandFlag::Execute, platform, platform, 0, Axis::X, STAT_CLASS_DFLT, 0, RAILTYPE_RAIL,
				st->index, false, INVALID_TRACK).Succeeded());
		REQUIRE(stop(Along(4), StationID::Invalid(), true));
		CHECK(st->buried_level == 0);
		CHECK(st->buried_road_levels.empty());
	}
	CHECK(st->buried_levels.size() == 1);

	/* A player who joins a network game loads it, and is refused when anything here differs. */
	const DerivedStateDigest running = ComputeDerivedStateDigest();
	st->rect.MakeEmpty();
	st->bus_station.Clear();
	st->buried_road_levels.clear();
	AfterLoadStations();
	RebuildBuriedRoadFacilities();
	Station::RecomputeCatchmentForAll();
	CHECK(running.DifferenceSummary(ComputeDerivedStateDigest()) == "none");
}

TEST_CASE_METHOD(RoadTunnelCopyFixture, "A ramp of a pasted tunnel does not bend the track that lies beside it", "[blueprint][underground][road-mouth]")
{
	const TileIndex track = TileXY(30, 30);
	constexpr int16_t level = -3;
	REQUIRE(CmdBuriedTrack(DoCommandFlag::Execute, track, track, RAILTYPE_RAIL, TRACK_X, level, false).Succeeded());
	const std::map<TileIndex, int16_t> corners{{track, level + 1}, {TileAddXY(track, 0, 1), level + 1}};
	std::vector<UndergroundCornerChange> changes;
	/* Already the test has to say so, or the tunnel would stop half-way. */
	CHECK(ShapeUndergroundCorners({}, level, corners, changes).GetErrorMessage() == STR_ERROR_UNDERGROUND_NO_CLEARANCE);

	REQUIRE(CmdBuriedTrack(DoCommandFlag::Execute, track, track, RAILTYPE_RAIL, TRACK_X, level, true).Succeeded());
	CHECK(ShapeUndergroundCorners({}, level, corners, changes).Succeeded());
}

TEST_CASE_METHOD(RoadTunnelCopyFixture, "Blueprint - land that is shaped for the copy gets the tunnel too", "[blueprint][underground][road-mouth]")
{
	BuildLine();
	const Blueprint bp = Copy();
	BlueprintPasteOptions options;
	options.terraform_mode = BlueprintTerraformMode::Full;
	options.height_offset = GENERATE(0, 2);
	const auto data = PrepareBlueprintPaste(bp, options, INVALID_RAILTYPE);
	const Money price = 6 * (_price[Price::BuildTunnel] + RoadBuildCost(ROADTYPE_ROAD));
	CHECK(Command<Commands::PasteBlueprint>::Do({}, target, data).GetCost() >= price);
	CHECK(TestBlueprintPaste(target, data).misfits == 0);
	REQUIRE(Paste(data).Succeeded());
	CHECK(TakeBlueprintTunnelError().Succeeded());
	for (const auto &mouth : bp.tunnel_mouths) CHECK(_unfinished_road_portals.contains(TileAddXY(target, mouth.offset.x, mouth.offset.y)));
	for (const auto &road : bp.tunnel_roads) CHECK(_buried_roads.contains({options.height_offset, TileAddXY(target, road.offset.x, road.offset.y)}));
}

TEST_CASE_METHOD(RoadTunnelCopyFixture, "Blueprint - a tunnel that cannot be built costs nothing and leaves the land as it was", "[blueprint][underground][road-mouth]")
{
	BuildLine();
	const Blueprint bp = Copy();
	BlueprintPasteOptions options;
	options.terraform_mode = BlueprintTerraformMode::Minimal;
	const auto data = PrepareBlueprintPaste(bp, options, INVALID_RAILTYPE);
	const uint tunnel_pieces = static_cast<uint>(bp.tunnel_mouths.size() + bp.tunnel_roads.size());

	/* The slopes for the two ends could be made, but there is no hill between them. */
	const bool hill = GENERATE(false, true);
	if (hill) {
		ShapeTarget(bp, 0);
		/* Now only the slope of the first mouth has to be made. */
		const auto &mouth = bp.tunnel_mouths[0];
		for (int y = 0; y <= 1; ++y) SetTileHeight(TileAddXY(target, mouth.offset.x + (mouth.uphill == DiagDirection::SW), mouth.offset.y + y), 0);
	}
	std::vector<uint> heights;
	for (TileIndex tile(0); tile < Map::Size(); ++tile) heights.push_back(TileHeight(tile));

	const BlueprintFit fit = TestBlueprintPaste(target, data);
	const CommandCost built = Command<Commands::PasteBlueprint>::Do(DoCommandFlag::Execute, target, data);
	CHECK(built.GetCost() == fit.cost);
	if (hill) {
		CHECK(fit.misfits == 0);
		CHECK(TakeBlueprintTunnelError().Succeeded());
		for (const auto &mouth : bp.tunnel_mouths) CHECK(_unfinished_road_portals.contains(TileAddXY(target, mouth.offset.x, mouth.offset.y)));
		CHECK(fit.cost >= 2 * _price[Price::Terraform]);
		return;
	}
	CHECK(fit.misfits == tunnel_pieces);
	CHECK(TakeBlueprintTunnelError().Failed());
	for (TileIndex tile(0); tile < Map::Size(); ++tile) {
		if (TileHeight(tile) != heights[tile.base()]) FAIL("The land was shaped at " << TileX(tile) << " x " << TileY(tile));
	}
	uint road_bits = 0;
	for (const auto &road : bp.roads) road_bits += CountBits(road.bits.base());
	CHECK(fit.cost == road_bits * RoadBuildCost(ROADTYPE_ROAD));
	for (const auto &mouth : bp.tunnel_mouths) CHECK(fit.blocked[mouth.offset.y * bp.width + mouth.offset.x]);
}

TEST_CASE_METHOD(RoadTunnelCopyFixture, "Blueprint - only our tunnels that open in the area are copied", "[blueprint][underground][road-mouth]")
{
	BuildLine();
	SECTION("a road below that is not reached from here") {
		REQUIRE(CmdBuriedRoad(DoCommandFlag::Execute, Along(4), Along(4), to_underlying(ROADTYPE_ROAD), ROAD_Y.base(), -3, false).Succeeded());
		CHECK(Copy().tunnel_roads.size() == 4);
	}
	SECTION("one end of a tunnel comes with the road up to the edge") {
		const Blueprint bp = Copy(5);
		CHECK(bp.tunnel_mouths.size() == 1);
		CHECK(bp.tunnel_roads.size() == 2);
	}
	SECTION("the tunnel of others") {
		_local_company = theirs;
		CHECK_FALSE(Copy().HasTunnels());
	}
	SECTION("the filter for roads") {
		BlueprintPasteOptions options;
		options.paste_road = false;
		CHECK(PrepareBlueprintPaste(Copy(), options, INVALID_RAILTYPE).blueprint.IsEmpty());
	}
	SECTION("the view below the ground copies a tunnel from the mouths that can be seen there") {
		AutoRestoreBackup<bool> view{_underground_rail_view, true};
		AutoRestoreBackup<int> slice{_rail_slice_level, 0};
		const Blueprint bp = Copy();
		CHECK(bp.tunnel_mouths.size() == 2);
		CHECK(bp.tunnel_roads.size() == 4);
		CHECK(bp.roads.size() == 4);
	}
	SECTION("without a mouth, the view below the ground copies its own level") {
		AutoRestoreBackup<bool> view{_underground_rail_view, true};
		AutoRestoreBackup<int> slice{_rail_slice_level, 0};
		Blueprint bp;
		CHECK(CopyAreaToBlueprint(TileArea(Along(3), 4, 1), bp) == 4);
		CHECK_FALSE(bp.HasTunnels());
		CHECK(bp.roads.size() == 4);
	}
}

TEST_CASE_METHOD(RoadTunnelCopyFixture, "Blueprint - only a copy with a tunnel needs the version thirteen format", "[blueprint][underground][road-mouth]")
{
	BuildLine();
	Blueprint bp = Copy();
	auto send = [&](Blueprint &read) {
		std::vector<uint8_t> bytes;
		SerialiseBlueprint(BufferSerialisationRef(bytes), bp);
		uint16_t marker = 0;
		DeserialisationBuffer prefix(bytes.data(), bytes.size());
		prefix.Recv_generic(marker);
		DeserialisationBuffer reader(bytes.data(), bytes.size());
		return std::pair{marker, DeserialiseBlueprint(reader, read, {})};
	};
	Blueprint read;
	CHECK(send(read) == std::pair{uint16_t{UINT16_MAX - 9}, true});
	REQUIRE(read.tunnel_roads.size() == bp.tunnel_roads.size());
	CHECK(read.tunnel_roads[0].bits == bp.tunnel_roads[0].bits);
	CHECK(read.tunnel_mouths[1].uphill == bp.tunnel_mouths[1].uphill);

	SECTION("without") {
		bp.tunnel_mouths.clear();
		bp.tunnel_roads.clear();
		CHECK(send(read) == std::pair{uint16_t{UINT16_MAX - 5}, true});
		CHECK_FALSE(read.HasTunnels());
	}
	SECTION("a place outside") {
		bp.tunnel_roads[0].offset.x = static_cast<int16_t>(bp.width);
		CHECK_FALSE(send(read).second);
	}
	SECTION("a level that does not exist") {
		bp.tunnel_mouths[0].level = -17;
		CHECK_FALSE(send(read).second);
	}
	SECTION("a direction that does not exist") {
		bp.tunnel_mouths[0].uphill = static_cast<DiagDirection>(7);
		CHECK_FALSE(send(read).second);
	}
	SECTION("a type of road that does not exist") {
		bp.tunnel_roads[0].roadtype = INVALID_ROADTYPE;
		CHECK_FALSE(send(read).second);
	}
	SECTION("road that belongs to no mouth is not built") {
		for (auto &road : bp.tunnel_roads) road.tunnel = 9;
		ShapeTarget(bp, 0);
		REQUIRE(Paste(PrepareBlueprintPaste(bp, {}, INVALID_RAILTYPE)).Succeeded());
		CHECK(_buried_roads.size() == 4);
	}
}

/* == Copies of railway tunnels == */

class RailTunnelCopyFixture : public RoadTunnelCopyFixture {
protected:
	AutoRestoreBackup<Money> rail_price{_price[Price::BuildRail], Money{60}};
	AutoRestoreBackup<Money> signal_price{_price[Price::BuildSignals], Money{130}};
	AutoRestoreBackup<Money> train_depot_price{_price[Price::BuildDepotTrain], Money{170}};
	AutoRestoreBackup<Money> platform_price{_price[Price::BuildStationRail], Money{190}};
	AutoRestoreBackup<Money> platform_length_price{_price[Price::BuildStationRailLength], Money{210}};
	AutoRestoreBackup<uint16_t> styles{_enabled_new_signal_styles_mask, uint16_t{1}};
	AutoRestoreBackup<uint16_t> longest{_settings_game.construction.max_tunnel_length, uint16_t{64}};
	AutoRestoreBackup<int> slice{_rail_slice_level, 0};
	const uint32_t label = FlattenNewGRFLabel(GetRailTypeInfo(RAILTYPE_RAIL)->label);

	static CommandCost RailMouth(TileIndex tile) { return CmdUndergroundPortal(DoCommandFlag::Execute, tile, RAILTYPE_RAIL, INT16_MIN); }

	static CommandCost Lay(TileIndex from, TileIndex to, Track track = TRACK_X, int16_t level = 0)
	{
		return CmdBuriedTrack(DoCommandFlag::Execute, to, from, RAILTYPE_RAIL, track, level, false);
	}

	/** Track, mouth, track below, mouth, track. */
	void BuildRailLine()
	{
		static constexpr std::array profile{0, 0, 0, 1, 1, 1, 1, 1, 0, 0, 0, 0};
		Shape(source, profile);
		REQUIRE(RailMouth(Along(2)).Succeeded());
		REQUIRE(RailMouth(Along(7)).Succeeded());
		REQUIRE(Lay(Along(3), Along(6)).Succeeded());
		for (int from : {0, 8}) {
			REQUIRE(Command<Commands::BuildRailLong>::Do(DoCommandFlag::Execute, Along(from + 1), Along(from), RAILTYPE_RAIL, TRACK_X, BuildRailTrackFlags{}, false).Succeeded());
		}
	}

	static TileIndex Target(TileIndexDiffC offset) { return TileAddXY(target, offset.x, offset.y); }
};

TEST_CASE_METHOD(RailTunnelCopyFixture, "Blueprint - a railway tunnel is copied with its mouths, its track and its signals, turned, mirrored and raised", "[blueprint][underground][rail-tunnel]")
{
	BuildRailLine();
	const Trackdir facing = GENERATE(TRACKDIR_X_SW, TRACKDIR_X_NE);
	REQUIRE(BuildBuriedSignalFacing(DoCommandFlag::Execute, Along(4), 0, facing, SignalType::PathOneWay, SignalVariant::Semaphore, 0).Succeeded());
	/* Below the ground the very mouths can be seen too. */
	const bool below = GENERATE(false, true);
	_underground_rail_view = below;
	const Blueprint bp = Copy();
	REQUIRE(bp.rail_mouths.size() == 2);
	REQUIRE(bp.tunnel_rails.size() == 4);
	REQUIRE(bp.tunnel_signals.size() == 1);
	CHECK(bp.rail_tracks.size() == 4);
	CHECK(bp.CountItems() == 11);

	const uint8_t rotation = GENERATE(0, 1, 2, 3);
	const bool reflected = GENERATE(false, true);
	const int above = GENERATE(0, 3);
	const Blueprint turned = TransformBlueprint(bp, rotation, reflected);
	ShapeTarget(turned, above);
	const BelowGround before;

	BlueprintPasteOptions options;
	options.rotation = rotation;
	options.reflected = reflected;
	_rail_slice_level = above;
	const auto data = PrepareBlueprintPaste(bp, options, INVALID_RAILTYPE);
	CHECK(TestBlueprintPaste(target, data).misfits == 0);
	const Money price = Paste(data).GetCost();
	CHECK(TakeBlueprintTunnelError().Succeeded());
	CHECK(price == 2 * (_price[Price::BuildTunnel] + RailBuildCost(RAILTYPE_RAIL)) + 4 * (TunnelExcavationCost(1) + RailBuildCost(RAILTYPE_RAIL)) +
			4 * RailBuildCost(RAILTYPE_RAIL) + _price[Price::BuildSignals]);

	const Track track = rotation % 2 == 0 ? TRACK_X : TRACK_Y;
	for (const auto &mouth : turned.rail_mouths) {
		CHECK(_unfinished_portals.contains(Target(mouth.offset)));
		CHECK(IsTileOwner(Target(mouth.offset), ours));
	}
	for (const auto &rail : turned.tunnel_rails) {
		REQUIRE(_buried_tracks.contains({above, Target(rail.offset)}));
		CHECK(_buried_tracks.at({above, Target(rail.offset)}).bits == TrackToTrackBits(track));
	}
	for (const auto &rail : turned.rail_tracks) CHECK(GetTrackBits(Target(rail.offset)) == TrackToTrackBits(track));
	const BlueprintSignal &signal = turned.tunnel_signals[0].signal;
	const BuriedTrack &with_signal = _buried_tracks.at({above, Target(signal.offset)});
	CHECK(signal.along != signal.against);
	CHECK(with_signal.signals == TrackdirToTrackdirBits(signal.along ? TrackToTrackdir(track) : ReverseTrackdir(TrackToTrackdir(track))));
	CHECK(HasBit(with_signal.one_way, track));
	CHECK(HasBit(with_signal.semaphore, track));

	/* A copy of the copy is the same. In the same place once more, everything is there already. */
	Blueprint again;
	CopyAreaToBlueprint(TileArea(target, turned.width, turned.height), again);
	CHECK(again.CountItems() == bp.CountItems());
	CHECK(again.rail_mouths.size() == 2);
	const BlueprintFit twice = TestBlueprintPaste(target, data);
	CHECK(twice.misfits == 0);
	CHECK(twice.cost == 0);
	CHECK(Command<Commands::PasteBlueprint>::Do(DoCommandFlag::Execute, target, data).GetErrorMessage() == STR_ERROR_ALREADY_BUILT);

	Undo();
	CHECK(before == BelowGround());
	CHECK(GetBlueprintUndoRecord() == nullptr);
}

TEST_CASE_METHOD(RailTunnelCopyFixture, "Blueprint - a railway tunnel between two heights is copied with its ramp", "[blueprint][underground][rail-tunnel]")
{
	static constexpr std::array profile{0, 1, 2, 3, 3, 3, 3, 2, 1, 1, 1};
	Shape(source, profile);
	const bool from_above = GENERATE(false, true);
	REQUIRE(RailMouth(Along(7)).Succeeded());
	if (from_above) {
		/* Down at once behind the upper mouth, where only the plane above can be dug down. */
		REQUIRE(CmdLevelUnderground(DoCommandFlag::Execute, TileAddXY(Along(6), 0, 1), Along(5), false, LevelMode::Lower, 1).Succeeded());
		REQUIRE(Lay(Along(6), Along(6), TRACK_X, 1).Succeeded());
		REQUIRE(Lay(Along(5), Along(5), TRACK_X, 0).Succeeded());
	} else {
		REQUIRE(RailMouth(Along(0)).Succeeded());
		REQUIRE(CmdLevelUnderground(DoCommandFlag::Execute, TileAddXY(Along(4), 0, 1), Along(4), false, LevelMode::Raise, 0).Succeeded());
		REQUIRE(Lay(Along(1), Along(3), TRACK_X, 0).Succeeded());
		REQUIRE(Lay(Along(4), Along(6), TRACK_X, 1).Succeeded());
	}
	REQUIRE(_buried_tracks.at({0, Along(from_above ? 6 : 3)}).uphill == DiagDirection::SW);

	const Blueprint bp = Copy(8);
	REQUIRE(bp.rail_mouths.size() == (from_above ? 1 : 2));
	REQUIRE(bp.tunnel_rails.size() == (from_above ? 2 : 6));
	for (const auto &rail : bp.tunnel_rails) CHECK(rail.cut_above == from_above);

	const uint8_t rotation = GENERATE(0, 1, 2, 3);
	const bool reflected = GENERATE(false, true);
	const Blueprint turned = TransformBlueprint(bp, rotation, reflected);
	ShapeTarget(turned, 2);
	const BelowGround before;
	BlueprintPasteOptions options;
	options.rotation = rotation;
	options.reflected = reflected;
	const auto data = PrepareBlueprintPaste(bp, options, INVALID_RAILTYPE);
	REQUIRE(Paste(data).Succeeded());
	CHECK(TakeBlueprintTunnelError().Succeeded());
	uint ramps = 0;
	for (const auto &rail : turned.tunnel_rails) {
		const std::pair<int, TileIndex> key{rail.level + 2, Target(rail.offset)};
		REQUIRE(_buried_tracks.contains(key));
		CHECK(_buried_tracks.at(key).uphill == rail.uphill);
		CHECK(_buried_tracks.at(key).bits == rail.tracks);
		ramps += rail.uphill != DiagDirection::Invalid;
	}
	CHECK(ramps == 1);
	const BlueprintFit twice = TestBlueprintPaste(target, data);
	CHECK(twice.misfits == 0);
	CHECK(twice.cost == 0);
	Undo();
	CHECK(before == BelowGround());
}

TEST_CASE_METHOD(RailTunnelCopyFixture, "Blueprint - the test of a road tunnel beside a railway tunnel leaves the planes below the ground as they were", "[blueprint][underground][rail-tunnel]")
{
	/* Each goes up by one in the hill, side by side, so their ramps share a corner. */
	static constexpr std::array profile{0, 1, 2, 3, 3, 3, 3, 2, 1, 1, 1};
	Shape(source, profile);
	const auto beside = [](int n) { return TileAddXY(source, n, 3); };
	for (int n : {0, 7}) {
		REQUIRE(Mouth(Along(n)).Succeeded());
		REQUIRE(RailMouth(beside(n)).Succeeded());
	}
	REQUIRE(CmdLevelUnderground(DoCommandFlag::Execute, TileAddXY(Along(4), 0, 2), Along(4), false, LevelMode::Raise, 0).Succeeded());
	for (const auto &[first, last, level] : {std::tuple<int, int, int16_t>{1, 3, 0}, std::tuple<int, int, int16_t>{4, 6, 1}}) {
		REQUIRE(Command<Commands::BuildLongBuriedRoad>::Do(DoCommandFlag::Execute, Along(last), Along(first), to_underlying(ROADTYPE_ROAD), to_underlying(Axis::X),
				false, true, false, level, DisallowedRoadDirections{}).Succeeded());
		REQUIRE(Lay(beside(first), beside(last), TRACK_X, level).Succeeded());
	}
	const Blueprint bp = Copy(8);
	REQUIRE(bp.tunnel_roads.size() == 6);
	REQUIRE(bp.tunnel_rails.size() == 6);
	ShapeTarget(bp, 2);
	const auto data = PrepareBlueprintPaste(bp, {}, INVALID_RAILTYPE);
	REQUIRE(TestBlueprintPaste(target, data).misfits == 0);

	/* One corner is moved already, such as by a ramp that is gone. What the test pulls along has to go back to that. */
	uint moved_along = 0;
	for (int plane : {2, 3}) {
		for (int height : {plane - 1, plane + 1}) {
			for (int y = -1; y <= bp.height + 1; ++y) {
				for (int x = -1; x <= bp.width + 1; ++x) {
					const std::pair<int, TileIndex> corner{plane, TileAddXY(target, x, y)};
					_underground_corners[corner] = static_cast<int16_t>(height);
					const BelowGround before;
					const BlueprintFit fit = TestBlueprintPaste(target, data);
					REQUIRE(before == BelowGround());
					moved_along += fit.misfits == 0;
					_underground_corners.erase(corner);
				}
			}
		}
	}
	CHECK(moved_along > 0);
	REQUIRE(Paste(data).Succeeded());
	CHECK(TakeBlueprintTunnelError().Succeeded());
}

TEST_CASE_METHOD(RailTunnelCopyFixture, "Undo - signals that were dragged from level track over a ramp all go", "[undo][underground][rail-tunnel]")
{
	static constexpr std::array profile{4, 4, 4, 4, 4, 4, 4, 4, 4, 4, 4, 4};
	Shape(source, profile);
	/* The ramp is seen in the plane above, which was dug down to it. */
	REQUIRE(CmdLevelUnderground(DoCommandFlag::Execute, TileAddXY(Along(5), 0, 1), Along(5), false, LevelMode::Lower, 1).Succeeded());
	REQUIRE(Lay(Along(5), Along(8), TRACK_X, 1).Succeeded());
	REQUIRE(_buried_tracks.at({0, Along(5)}).uphill == DiagDirection::SW);
	const BelowGround before;
	ClearBlueprintUndoStack();
	const bool ramp_last = GENERATE(true, false);
	const TileIndex start = Along(ramp_last ? 8 : 5), end = Along(ramp_last ? 5 : 8);
	REQUIRE(Command<Commands::BuriedSignal>::Do(DoCommandFlag::Execute, end, start, 1, TRACK_X, to_underlying(SignalType::Path), to_underlying(SignalVariant::Electric), 1, false, 0, false, SignalDragFlags{}).Succeeded());
	uint signals = 0;
	for (const auto &[key, rail] : _buried_tracks) signals += rail.signals != 0;
	CHECK(signals > 1);
	CHECK(_buried_tracks.at({0, Along(5)}).signals != 0);
	Undo();
	CHECK(before == BelowGround());
	CHECK(GetBlueprintUndoRecord() == nullptr);
}

TEST_CASE_METHOD(RailTunnelCopyFixture, "Blueprint - a railway tunnel with a branch, a station, a waypoint and a depot", "[blueprint][underground][rail-tunnel]")
{
	BuildRailLine();
	/* A branch across the corner of a tile that leads to a depot, a platform and a waypoint on the line. */
	const TileIndex junction = Along(6), depot = TileAddXY(junction, 0, 1), platform = Along(4), waypoint = Along(5);
	REQUIRE(Lay(junction, junction, TRACK_LOWER).Succeeded());
	REQUIRE(Command<Commands::BuildBuriedRailDepot>::Do(DoCommandFlag::Execute, depot, 0, RAILTYPE_RAIL, DiagDirection::NW, DepotDesign::Track).Succeeded());
	REQUIRE(Command<Commands::BuriedFacility>::Do(DoCommandFlag::Execute, platform, platform, 0, Axis::X, STAT_CLASS_DFLT, 0, RAILTYPE_RAIL, NEW_STATION, true, INVALID_TRACK).Succeeded());
	REQUIRE(Command<Commands::BuriedFacility>::Do(DoCommandFlag::Execute, waypoint, waypoint, 0, Axis::X, STAT_CLASS_WAYP, 0, RAILTYPE_RAIL, NEW_STATION, true, INVALID_TRACK).Succeeded());

	_underground_rail_view = GENERATE(false, true);
	const Blueprint bp = Copy();
	REQUIRE(bp.tunnel_rails.size() == 4);
	REQUIRE(bp.tunnel_rail_depots.size() == 1);
	REQUIRE(bp.tunnel_platforms.size() == 2);
	CHECK(bp.station_tiles.empty());
	CHECK(bp.rail_depots.empty());
	ShapeTarget(bp, 1);
	const BelowGround before;

	BlueprintPasteOptions options;
	options.with_stations = GENERATE(true, false);
	_rail_slice_level = 1;
	const auto data = PrepareBlueprintPaste(bp, options, INVALID_RAILTYPE);
	CHECK(TestBlueprintPaste(target, data).misfits == 0);
	REQUIRE(Paste(data).Succeeded());
	CHECK(TakeBlueprintTunnelError().Succeeded());
	uint stations = 0, waypoints = 0;
	for (const auto &rail : bp.tunnel_rails) {
		const BuriedTrack &built = _buried_tracks.at({1, Target(rail.offset)});
		CHECK(built.bits == rail.tracks);
		if (built.facility == UINT16_MAX) continue;
		(Waypoint::IsValidID(StationID{built.facility}) ? waypoints : stations)++;
	}
	CHECK(stations == options.with_stations);
	CHECK(waypoints == options.with_stations);
	CHECK(_buried_tracks.at({1, Target(bp.tunnel_rail_depots[0].depot.offset)}).IsDepot());
	const BlueprintFit twice = TestBlueprintPaste(target, data);
	CHECK(twice.misfits == 0);
	CHECK(twice.cost == 0);
	Undo();
	CHECK(before == BelowGround());
	CHECK(_buried_tracks.at({0, platform}).facility != UINT16_MAX);
}

TEST_CASE_METHOD(RailTunnelCopyFixture, "Blueprint - a railway tunnel that cannot be built is left out as a whole, with the reason", "[blueprint][underground][rail-tunnel]")
{
	BuildRailLine();
	const Blueprint bp = Copy();
	auto data = PrepareBlueprintPaste(bp, {}, INVALID_RAILTYPE);
	const TileIndex middle = Target(bp.tunnel_rails[2].offset);
	StringID reason = INVALID_STRING_ID;
	bool others_built = true;

	SECTION("flat land") {
		reason = STR_ERROR_UNDERGROUND_PORTALS;
	}
	SECTION("slopes at other heights") {
		ShapeTarget(bp, 0);
		const auto &far_mouth = bp.rail_mouths[1];
		for (int x = 1; x <= 4; ++x) for (int y = -1; y <= 2; ++y) SetTileHeight(TileAddXY(target, far_mouth.offset.x + x, far_mouth.offset.y + y), 1);
		for (int x = -2; x <= 0; ++x) for (int y = -1; y <= 2; ++y) SetTileHeight(TileAddXY(target, far_mouth.offset.x + x, far_mouth.offset.y + y), 2);
		reason = STR_BLUEPRINT_ERROR_TUNNEL_HEIGHTS;
	}
	SECTION("a valley over the track") {
		ShapeTarget(bp, 0);
		SetTileHeight(middle, 0);
		reason = STR_ERROR_UNDERGROUND_COVER;
	}
	SECTION("somebody else's track below") {
		ShapeTarget(bp, 0);
		_current_company = theirs;
		REQUIRE(Lay(middle, middle, TRACK_Y).Succeeded());
		_current_company = ours;
		reason = STR_ERROR_OWNED_BY;
	}
	SECTION("a road below") {
		ShapeTarget(bp, 0);
		REQUIRE(CmdBuriedRoad(DoCommandFlag::Execute, middle, middle, to_underlying(ROADTYPE_ROAD), ROAD_Y.base(), 0, false).Succeeded());
		reason = STR_ERROR_ANOTHER_TUNNEL_IN_THE_WAY;
	}
	SECTION("a ramp of ours that comes up to this level") {
		ShapeTarget(bp, 0);
		_buried_tracks[{-1, middle}] = BuriedTrack{middle, -1, label, TRACK_BIT_X, static_cast<uint8_t>(ours.base()), DiagDirection::SW};
		reason = STR_ERROR_ANOTHER_TUNNEL_IN_THE_WAY;
	}
	SECTION("a building on the slope is not torn down") {
		ShapeTarget(bp, 0);
		MakeRoadNormal(Target(bp.rail_mouths[1].offset), ROAD_X, ROADTYPE_ROAD, INVALID_ROADTYPE, TownID::Invalid(), ours, ours);
		reason = STR_ERROR_MUST_REMOVE_ROAD_FIRST;
	}
	SECTION("too little money for all of it") {
		ShapeTarget(bp, 0);
		Company::Get(ours)->money = 1500;
		reason = STR_ERROR_NOT_ENOUGH_CASH_REQUIRES_CURRENCY;
		others_built = false;
	}
	SECTION("the edge of the map") {
		const TileIndex edge = TileXY(Map::MaxX() - 5, 30);
		REQUIRE(Command<Commands::PasteBlueprint>::Do(DoCommandFlag::Execute, edge, data).Succeeded());
		CHECK(_unfinished_portals.size() == 2);
		CHECK(TakeBlueprintTunnelError().GetErrorMessage() == STR_ERROR_TOO_CLOSE_TO_EDGE_OF_MAP);
		return;
	}

	const BelowGround before;
	const BlueprintFit fit = TestBlueprintPaste(target, data);
	CHECK(fit.misfits == (reason == STR_ERROR_NOT_ENOUGH_CASH_REQUIRES_CURRENCY ? 0 : 6));
	CHECK(before == BelowGround());
	ClearBlueprintUndoStack();
	const CommandCost built = Command<Commands::PasteBlueprint>::Do(DoCommandFlag::Execute, target, data);
	const BelowGround after;
	CHECK(after.rail_mouths == before.rail_mouths);
	CHECK(after.rails == before.rails);
	CHECK(after.corners == before.corners);
	if (!others_built) {
		CHECK(built.GetErrorMessage() == reason);
		return;
	}
	REQUIRE(built.Succeeded());
	CHECK(IsPlainRailTile(target));
	CHECK(TakeBlueprintTunnelError().GetErrorMessage() == reason);
	Undo();
	CHECK(before == BelowGround());
}

TEST_CASE_METHOD(RailTunnelCopyFixture, "Blueprint - inside of a hill a tunnel is pasted without the mouths, into the plane in view", "[blueprint][underground][rail-tunnel]")
{
	const bool rail = GENERATE(true, false);
	if (rail) BuildRailLine(); else BuildLine();
	_underground_rail_view = true;
	const Blueprint bp = Copy();
	for (int y = -4; y <= 12; ++y) for (int x = -4; x <= 14; ++x) SetTileHeight(TileAddXY(target, x, y), 6);
	const BelowGround before;
	_rail_slice_level = 3;
	const auto data = PrepareBlueprintPaste(bp, {}, INVALID_RAILTYPE);
	const BlueprintFit fit = TestBlueprintPaste(target, data);
	CHECK(fit.misfits == 2);
	for (const auto &mouth : bp.rail_mouths) CHECK(fit.blocked[mouth.offset.y * bp.width + mouth.offset.x]);
	for (const auto &mouth : bp.tunnel_mouths) CHECK(fit.blocked[mouth.offset.y * bp.width + mouth.offset.x]);
	REQUIRE(Paste(data).Succeeded());
	CHECK(TakeBlueprintTunnelError().Succeeded());
	CHECK(BelowGround().rail_mouths == before.rail_mouths);
	CHECK(BelowGround().mouths == before.mouths);
	for (const auto &v : bp.tunnel_rails) CHECK(_buried_tracks.contains({3, Target(v.offset)}));
	for (const auto &v : bp.tunnel_roads) CHECK(_buried_roads.contains({3, Target(v.offset)}));
	/* What was track on the surface comes to lie in the plane in view as well. */
	for (const auto &v : bp.rail_tracks) CHECK(_buried_tracks.contains({3, Target(v.offset)}));
	Undo();
	CHECK(before == BelowGround());
}

TEST_CASE_METHOD(RailTunnelCopyFixture, "Blueprint - land that is shaped for the copy gets the railway tunnel too, or stays as it is", "[blueprint][underground][rail-tunnel]")
{
	BuildRailLine();
	const Blueprint bp = Copy();
	BlueprintPasteOptions options;
	options.terraform_mode = GENERATE(BlueprintTerraformMode::Minimal, BlueprintTerraformMode::Full);
	const auto data = PrepareBlueprintPaste(bp, options, INVALID_RAILTYPE);
	std::vector<uint> heights;
	for (TileIndex tile(0); tile < Map::Size(); ++tile) heights.push_back(TileHeight(tile));
	const BlueprintFit fit = TestBlueprintPaste(target, data);
	REQUIRE(Paste(data).GetCost() == fit.cost);
	if (options.terraform_mode == BlueprintTerraformMode::Full) {
		CHECK(fit.misfits == 0);
		CHECK(TakeBlueprintTunnelError().Succeeded());
		CHECK(_unfinished_portals.size() == 4);
		return;
	}
	/* The slopes for the two ends could be made, but there is no hill between them. */
	CHECK(fit.misfits == 6);
	CHECK(TakeBlueprintTunnelError().Failed());
	CHECK(_unfinished_portals.size() == 2);
	for (TileIndex tile(0); tile < Map::Size(); ++tile) {
		if (TileHeight(tile) != heights[tile.base()]) FAIL("The land was shaped at " << TileX(tile) << " x " << TileY(tile));
	}
}

TEST_CASE_METHOD(RailTunnelCopyFixture, "Blueprint - only a copy with a railway tunnel needs the version fourteen format", "[blueprint][underground][rail-tunnel]")
{
	BuildRailLine();
	REQUIRE(BuildBuriedSignalFacing(DoCommandFlag::Execute, Along(4), 0, TRACKDIR_X_SW, SignalType::Path, SignalVariant::Electric, 0).Succeeded());
	Blueprint bp = Copy();
	auto send = [&](Blueprint &read) {
		std::vector<uint8_t> bytes;
		SerialiseBlueprint(BufferSerialisationRef(bytes), bp);
		uint16_t marker = 0;
		DeserialisationBuffer prefix(bytes.data(), bytes.size());
		prefix.Recv_generic(marker);
		DeserialisationBuffer reader(bytes.data(), bytes.size());
		return std::pair{marker, DeserialiseBlueprint(reader, read, {})};
	};
	Blueprint read;
	CHECK(send(read) == std::pair{uint16_t{UINT16_MAX - 10}, true});
	REQUIRE(read.CountItems() == bp.CountItems());
	CHECK(read.rail_mouths[1].uphill == bp.rail_mouths[1].uphill);
	CHECK(read.tunnel_rails[3].tracks == bp.tunnel_rails[3].tracks);
	CHECK(read.tunnel_signals[0].signal.against == bp.tunnel_signals[0].signal.against);

	SECTION("a place outside") { bp.tunnel_rails[0].offset.x = static_cast<int16_t>(bp.width); }
	SECTION("a level that does not exist") { bp.rail_mouths[0].level = -17; }
	SECTION("a direction that does not exist") { bp.rail_mouths[0].uphill = static_cast<DiagDirection>(7); }
	SECTION("a type of track that does not exist") { bp.tunnel_rails[0].railtype = INVALID_RAILTYPE; }
	SECTION("no track at all") { bp.tunnel_rails[0].tracks = TRACK_BIT_NONE; }
	SECTION("a ramp with a track across it") { bp.tunnel_rails[0].uphill = DiagDirection::NW; }
	SECTION("a signal on no track") { bp.tunnel_signals[0].signal.track = INVALID_TRACK; }
	CHECK_FALSE(send(read).second);
}

TEST_CASE_METHOD(RailTunnelCopyFixture, "Blueprint - the filters hold for railway tunnels too", "[blueprint][underground][rail-tunnel]")
{
	BuildRailLine();
	REQUIRE(BuildBuriedSignalFacing(DoCommandFlag::Execute, Along(4), 0, TRACKDIR_X_SW, SignalType::Path, SignalVariant::Electric, 0).Succeeded());
	const Blueprint bp = Copy();
	BlueprintPasteOptions options;
	SECTION("no railways") {
		options.paste_rail = false;
		CHECK(PrepareBlueprintPaste(bp, options, INVALID_RAILTYPE).blueprint.IsEmpty());
	}
	SECTION("signals the other way round") {
		options.mirror_signals = true;
		CHECK(PrepareBlueprintPaste(bp, options, INVALID_RAILTYPE).blueprint.tunnel_signals[0].signal.along == bp.tunnel_signals[0].signal.against);
	}
	SECTION("another type of track") {
		options.convert_railtype = true;
		const Blueprint other = PrepareBlueprintPaste(bp, options, RAILTYPE_ELECTRIC).blueprint;
		for (const auto &rail : other.tunnel_rails) CHECK(rail.railtype == RAILTYPE_ELECTRIC);
		for (const auto &mouth : other.rail_mouths) CHECK(mouth.railtype == RAILTYPE_ELECTRIC);
	}
	SECTION("the tunnel of others") {
		_local_company = theirs;
		CHECK_FALSE(Copy().HasRailTunnels());
	}
	SECTION("one end of a tunnel comes with the track up to the edge") {
		CHECK(Copy(5).rail_mouths.size() == 1);
		CHECK(Copy(5).tunnel_rails.size() == 2);
	}
	SECTION("without a mouth, the view below the ground copies its own level, and the signal faces as before") {
		_underground_rail_view = true;
		Blueprint inside;
		CHECK(CopyAreaToBlueprint(TileArea(Along(3), 4, 1), inside) == 5);
		CHECK_FALSE(inside.HasRailTunnels());
		for (int y = -4; y <= 6; ++y) for (int x = -4; x <= 8; ++x) SetTileHeight(TileAddXY(target, x, y), 3);
		const BelowGround before;
		options.rotation = 2;
		REQUIRE(Paste(PrepareBlueprintPaste(inside, options, INVALID_RAILTYPE)).Succeeded());
		uint facing_back = 0;
		for (TileIndex tile : TileArea(target, 4, 1)) facing_back += HasBit(_buried_tracks.at({0, tile}).signals, TRACKDIR_X_NE);
		CHECK(facing_back == 1);
		/* The track goes only when the signal on it goes first. */
		Undo();
		CHECK(before == BelowGround());
	}
}

TEST_CASE_METHOD(RailTunnelCopyFixture, "Undo - a straight railway tunnel goes with the track inside", "[undo][underground][rail-tunnel]")
{
	RaiseHill(source, Axis::X);
	const BelowGround before;
	ClearBlueprintUndoStack();
	REQUIRE(Command<Commands::BuildTunnel>::Do(DoCommandFlag::Execute, source, TransportType::Rail, RAILTYPE_RAIL).Succeeded());
	REQUIRE(_buried_tracks.size() == LENGTH - 2);
	Undo();
	CHECK(before == BelowGround());
}

TEST_CASE_METHOD(RailTunnelCopyFixture, "Tunnel - a town that keeps the second house leaves no mouth without its tunnel", "[underground][rail-tunnel]")
{
	ResetHouses();
	const HouseID house = 0;
	const int decrease = HouseSpec::Get(house)->remove_rating_decrease;
	REQUIRE(decrease > 0);
	Town *town = Town::Get(TownID::Begin());
	InitializeBuildingCounts();
	const TileIndex end = At(source, Axis::X, LENGTH - 1);
	RaiseHill(source, Axis::X);
	const auto houses = [&] {
		for (TileIndex tile : {source, end}) if (IsTileType(tile, TileType::Clear)) MakeHouseTile(tile, town->index, 0, 0, house, 0, false);
	};
	const auto standing = [&](int rating) {
		town->ratings[_current_company] = rating;
		town->have_ratings.Set(_current_company);
	};
	AutoRestoreBackup<uint8_t> strict{_settings_game.difficulty.town_council_tolerance, 0};
	const DoCommandFlags paste = DoCommandFlag::Execute; // Without Auto, as in a paste: then houses go.

	/* Enough for one house. The test looks at each of them by itself, so it finds nothing wrong. */
	houses();
	standing(decrease);
	REQUIRE(Command<Commands::BuildTunnel>::Do(DoCommandFlags{}, source, TransportType::Rail, RAILTYPE_RAIL).Succeeded());
	const auto ret = Command<Commands::BuildTunnel>::Do(paste, source, TransportType::Rail, RAILTYPE_RAIL);
	CHECK(ret.Failed());
	CHECK(ret.GetErrorMessage() == STR_ERROR_LOCAL_AUTHORITY_REFUSES_TO_ALLOW_THIS);
	CHECK(_unfinished_portals.empty());
	CHECK(_buried_tracks.empty());
	CHECK(Object::GetNumItems() == 0);
	CHECK(IsTileType(source, TileType::Clear));
	CHECK(IsTileType(end, TileType::House));

	/* Not enough for any. */
	houses();
	standing(decrease - 1);
	CHECK(Command<Commands::BuildTunnel>::Do(paste, source, TransportType::Rail, RAILTYPE_RAIL).Failed());
	for (TileIndex tile : {source, end}) CHECK(IsTileType(tile, TileType::House));
	CHECK(_unfinished_portals.empty());

	/* Enough for both. */
	standing(2 * decrease);
	REQUIRE(Command<Commands::BuildTunnel>::Do(paste, source, TransportType::Rail, RAILTYPE_RAIL).Succeeded());
	CHECK(_unfinished_portals.size() == 2);
	CHECK(_buried_tracks.size() == LENGTH - 2);
}

/* == The bulldozer over a whole tunnel == */

/** Tunnels through one hill, for trains or for road vehicles. */
class WholeTunnelFixture : public RoadMouthFixture {
protected:
	AutoRestoreBackup<Money> clear_rail{_price[Price::ClearRail], Money{17}};
	AutoRestoreBackup<Money> clear_tunnel{_price[Price::ClearTunnel], Money{41}};
	AutoRestoreBackup<Money> clear_signals{_price[Price::ClearSignals], Money{23}};
	AutoRestoreBackup<Money> clear_depot{_price[Price::ClearDepotTrain], Money{61}};
	AutoRestoreBackup<uint8_t> spread{_settings_game.station.station_spread, 12};
	AutoRestoreBackup<PauseModes> paused{_pause_mode, PauseMode::Normal}; ///< No explosions are drawn then. There are no pictures here.
	static inline const TileIndex first = TileIndex{20 * 64 + 20};

	void Tunnel(bool rail, Axis axis)
	{
		if (!rail) return this->BuildTunnel(first, axis);
		RaiseHill(first, axis);
		const TileIndex last = At(first, axis, LENGTH - 1);
		for (TileIndex tile : {first, last}) REQUIRE(CmdUndergroundPortal(DoCommandFlag::Execute, tile, RAILTYPE_RAIL, INT16_MIN).Succeeded());
		REQUIRE(CmdBuriedTrack(DoCommandFlag::Execute, At(first, axis, LENGTH - 2), At(first, axis, 1), RAILTYPE_RAIL, AxisToTrack(axis), 0, false).Succeeded());
	}

	static CommandCost Clear(DoCommandFlags flags, TileIndex from, TileIndex to, bool diagonal = false)
	{
		return Command<Commands::ClearArea>::Do(flags, to, from, diagonal);
	}

	static bool AnyMouth() { return !_unfinished_portals.empty() || !_unfinished_road_portals.empty(); }
	static bool AnythingBelow() { return !_buried_tracks.empty() || !_buried_roads.empty(); }
};

TEST_CASE_METHOD(WholeTunnelFixture, "A tunnel that loses all its mouths to one drag of the bulldozer goes as a whole", "[underground][whole-tunnel]")
{
	const bool rail = GENERATE(true, false);
	const Axis axis = GENERATE(Axis::X, Axis::Y);
	Tunnel(rail, axis);
	REQUIRE(AnythingBelow());
	const TileIndex last = At(first, axis, LENGTH - 1), beside = axis == Axis::X ? TileAddXY(last, 0, 2) : TileAddXY(last, 2, 0);

	SECTION("over the hill") {
		const bool backwards = GENERATE(false, true);
		const TileIndex from = backwards ? beside : first, to = backwards ? first : beside;
		const CommandCost estimate = Clear({}, from, to);
		CHECK(AnythingBelow());
		const CommandCost cleared = Clear(DoCommandFlag::Execute, from, to);
		REQUIRE(cleared.Succeeded());
		CHECK(cleared.GetCost() == estimate.GetCost());
		CHECK(cleared.GetCost() >= (rail ? (LENGTH - 2) * Money{17} : LENGTH * Money{30 + 41}));
		CHECK_FALSE(AnyMouth());
		CHECK_FALSE(AnythingBelow());
	}
	SECTION("the hill between the mouths") {
		/* The grass on it goes, no more. */
		REQUIRE(Clear(DoCommandFlag::Execute, At(first, axis, 1), At(first, axis, LENGTH - 2)).Succeeded());
		CHECK(AnythingBelow());
		CHECK((rail ? _unfinished_portals.size() : _unfinished_road_portals.size()) == 2);
	}
	SECTION("one mouth, or a click on it") {
		const TileIndex to = GENERATE_COPY(first, At(first, axis, 2));
		const size_t below = _buried_tracks.size() + _buried_roads.size();
		REQUIRE(Clear(DoCommandFlag::Execute, first, to).Succeeded());
		CHECK((rail ? _unfinished_portals.size() : _unfinished_road_portals.size()) == 1);
		CHECK(_buried_tracks.size() + _buried_roads.size() == below);
	}
	SECTION("somebody else's") {
		const size_t below = _buried_tracks.size() + _buried_roads.size();
		_current_company = theirs;
		Clear(DoCommandFlag::Execute, first, beside);
		_current_company = ours;
		CHECK(_buried_tracks.size() + _buried_roads.size() == below);
		CHECK((rail ? _unfinished_portals.size() : _unfinished_road_portals.size()) == 2);
	}
	SECTION("when no more may be cleared half-way, what is left can be reached and goes with the next drag") {
		Company *c = Company::Get(ours);
		const auto limit = c->clear_limit;
		c->clear_limit = 3 << 16;
		REQUIRE(Clear(DoCommandFlag::Execute, first, last).Succeeded());
		CHECK((rail ? _unfinished_portals.size() : _unfinished_road_portals.size()) == 1);
		CHECK(AnythingBelow());
		c->clear_limit = limit;
		REQUIRE(Clear(DoCommandFlag::Execute, first, last).Succeeded());
		CHECK_FALSE(AnyMouth());
		CHECK_FALSE(AnythingBelow());
	}
	SECTION("without the money for all of it") {
		Company::Get(ours)->money = 100;
		CHECK(Clear(DoCommandFlag::Execute, first, last).GetErrorMessage() == STR_ERROR_NOT_ENOUGH_CASH_REQUIRES_CURRENCY);
		CHECK(AnythingBelow());
		CHECK((rail ? _unfinished_portals.size() : _unfinished_road_portals.size()) == 2);
	}
	ClearBlueprintUndoStack();
}

TEST_CASE_METHOD(WholeTunnelFixture, "A tunnel with another way out keeps what lies below the ground", "[underground][whole-tunnel]")
{
	Tunnel(true, Axis::X);
	/* A branch that comes out at the side of the hill. */
	const TileIndex junction = At(first, Axis::X, 2);
	for (int y = -3; y <= 0; ++y) for (int x = -1; x <= 2; ++x) SetTileHeight(TileAddXY(junction, x, y), y >= -2);
	const TileIndex side = TileAddXY(junction, 0, -3);
	REQUIRE(CmdUndergroundPortal(DoCommandFlag::Execute, side, RAILTYPE_RAIL, INT16_MIN).Succeeded());
	REQUIRE(CmdBuriedTrack(DoCommandFlag::Execute, TileAddXY(junction, 0, -1), TileAddXY(junction, 0, -2), RAILTYPE_RAIL, TRACK_Y, 0, false).Succeeded());
	REQUIRE(CmdBuriedTrack(DoCommandFlag::Execute, junction, junction, RAILTYPE_RAIL, TRACK_LEFT, 0, false).Succeeded());
	const TileIndex last = At(first, Axis::X, LENGTH - 1);
	CHECK(FindWholeTunnel(first).mouths == std::set<TileIndex>{first, last, side});

	const size_t below = _buried_tracks.size();
	REQUIRE(Clear(DoCommandFlag::Execute, first, last).Succeeded());
	CHECK(_unfinished_portals.size() == 1);
	CHECK(_buried_tracks.size() == below);
	/* With the last mouth, nothing leads there any more. */
	REQUIRE(Clear(DoCommandFlag::Execute, side, TileAddXY(side, 1, 0)).Succeeded());
	CHECK_FALSE(AnyMouth());
	CHECK_FALSE(AnythingBelow());
	ClearBlueprintUndoStack();
}

TEST_CASE_METHOD(WholeTunnelFixture, "A station in a tunnel brings only its own tiles to another kind of track, and costs that much", "[underground][whole-tunnel]")
{
	AutoRestoreBackup<Money> rail_price{_price[Price::BuildRail], Money{800}};
	AutoRestoreBackup<uint16_t> longest{_settings_game.construction.max_tunnel_length, uint16_t{64}};
	Company::Get(ours)->avail_railtypes.Set(RAILTYPE_ELECTRIC);
	/* In games of older versions a finished tunnel is one piece. It is opened for the station. */
	const bool one_piece = GENERATE(true, false);
	CAPTURE(one_piece);
	Tunnel(true, Axis::X);
	if (one_piece) {
		REQUIRE(Command<Commands::UndergroundRail>::Do(DoCommandFlag::Execute, first, At(first, Axis::X, LENGTH - 1), RAILTYPE_RAIL).Succeeded());
		REQUIRE(FindLaidTunnelAt(At(first, Axis::X, 2), 0) != INVALID_TILE);
	}
	const uint32_t plain = FlattenNewGRFLabel(GetRailTypeInfo(RAILTYPE_RAIL)->label), wired = FlattenNewGRFLabel(GetRailTypeInfo(RAILTYPE_ELECTRIC)->label);
	const TileIndex from = At(first, Axis::X, 2), to = At(first, Axis::X, 3);
	const auto build = [&](DoCommandFlags flags) {
		return Command<Commands::BuriedFacility>::Do(flags, from, to, 0, Axis::X, STAT_CLASS_DFLT, 0, RAILTYPE_ELECTRIC, NEW_STATION, false, INVALID_TRACK);
	};
	const CommandCost estimate = build({});
	const CommandCost built = build(DoCommandFlag::Execute);
	REQUIRE(built.Succeeded());
	CHECK(RailConvertCost(RAILTYPE_RAIL, RAILTYPE_ELECTRIC) > 0);
	CHECK(built.GetCost() == 2 * RailConvertCost(RAILTYPE_RAIL, RAILTYPE_ELECTRIC));
	CHECK(built.GetCost() == estimate.GetCost());
	for (uint n = 1; n < LENGTH - 1; n++) CHECK(_buried_tracks.at({0, At(first, Axis::X, n)}).label == (n == 2 || n == 3 ? wired : plain));
}

TEST_CASE_METHOD(WholeTunnelFixture, "A tunnel goes with its signals, its station and its depot, and not at all while a train is in it", "[underground][whole-tunnel]")
{
	Tunnel(true, Axis::X);
	const TileIndex last = At(first, Axis::X, LENGTH - 1), platform = At(first, Axis::X, 3), signal = At(first, Axis::X, 1);
	CHECK_FALSE(FindWholeTunnel(last).has_facility);
	_buried_tracks.at({0, signal}).signals = 1 << TRACKDIR_X_NE;
	REQUIRE(Command<Commands::BuriedFacility>::Do(DoCommandFlag::Execute, platform, platform, 0, Axis::X, STAT_CLASS_DFLT, 0, RAILTYPE_RAIL, NEW_STATION, false, INVALID_TRACK).Succeeded());
	REQUIRE(Station::GetNumItems() == 1);
	const WholeTunnel tunnel = FindWholeTunnel(last);
	CHECK(tunnel.has_facility);
	CHECK(tunnel.places.size() == LENGTH - 2);
	CHECK(FindTunnelsWithAllMouthsIn(last, first, false, ours).size() == 1);
	CHECK(FindTunnelsWithAllMouthsIn(platform, first, false, ours).empty());
	CHECK(FindTunnelsWithAllMouthsIn(last, first, false, theirs).empty());

	SECTION("a track beside a diagonal platform") {
		const TileIndex corner = At(first, Axis::X, 4);
		_buried_tracks.at({0, corner}).bits = TRACK_BIT_UPPER | TRACK_BIT_LOWER;
		REQUIRE(Command<Commands::BuriedFacility>::Do(DoCommandFlag::Execute, corner, corner, 0, Axis::X, STAT_CLASS_DFLT, 0, RAILTYPE_RAIL, NEW_STATION, false, TRACK_LOWER).Succeeded());
		REQUIRE(_buried_tracks.at({0, corner}).platform_bits == TRACK_BIT_LOWER);
		const CommandCost estimate = Clear({}, first, last);
		const CommandCost cleared = Clear(DoCommandFlag::Execute, first, last);
		REQUIRE(cleared.Succeeded());
		CHECK(cleared.GetCost() == estimate.GetCost());
		CHECK_FALSE(AnyMouth());
		CHECK_FALSE(AnythingBelow());
	}
	SECTION("a train") {
		/* It has the way. Then the mouths stay as well, or it could not come out again. */
		auto cleanup = scope_guard([] { _underground_reservations = {}; });
		REQUIRE(_underground_reservations.Restore(VehicleID{1}, {{signal, TRACKDIR_X_SW, 0, 0}}, 0));
		Clear(DoCommandFlag::Execute, first, last);
		CHECK(_unfinished_portals.size() == 2);
		CHECK(_buried_tracks.size() == LENGTH - 2);
	}
	SECTION("no train") {
		const CommandCost estimate = Clear({}, first, last);
		const CommandCost cleared = Clear(DoCommandFlag::Execute, first, last);
		REQUIRE(cleared.Succeeded());
		CHECK(cleared.GetCost() == estimate.GetCost());
		CHECK_FALSE(AnyMouth());
		CHECK_FALSE(AnythingBelow());
		CHECK_FALSE(Station::Get(StationID{0})->train_station.tile != INVALID_TILE);
	}
	ClearBlueprintUndoStack();
}

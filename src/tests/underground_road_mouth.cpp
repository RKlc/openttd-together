/* SPDX-License-Identifier: GPL-2.0-or-later */

/** @file underground_road_mouth.cpp Tests for the mouths of roads below the ground, for the roads that lead to them, and for copies of the whole. */

#include "../stdafx.h"

#include "../3rdparty/catch2/catch.hpp"

#include "../blueprint_cmd.h"
#include "../command_func.h"
#include "../company_base.h"
#include "../company_func.h"
#include "../core/backup_type.hpp"
#include "../economy_func.h"
#include "../landscape.h"
#include "../landscape_cmd.h"
#include "../map_func.h"
#include "../network/network.h"
#include "../newgrf_object.h"
#include "../window_type.h"
#include "../object.h"
#include "../object_base.h"
#include "../rail.h"
#include "../road.h"
#include "../road_cmd.h"
#include "../road_map.h"
#include "../settings_type.h"
#include "../station_base.h"
#include "../station_cmd.h"
#include "../depot_base.h"
#include "../newgrf_roadstop.h"
#include "../newgrf_station.h"
#include "../roadstop_base.h"
#include "../terraform_cmd.h"
#include "../town.h"
#include "../tunnelbridge_cmd.h"
#include "../underground_rail.h"
#include "../underground_road.h"
#include "../underground_road_cmd.h"

#include "../table/strings.h"

#include <array>

#include "../safeguards.h"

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
		const TileIndex origin = record->origin;
		REQUIRE(Command<Commands::UndoBlueprintPaste>::Do(DoCommandFlag::Execute, origin, data).Succeeded());
		ConsumeBlueprintUndoRecord(origin, {});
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

TEST_CASE_METHOD(RoadMouthFixture, "A road laid below the ground up to the tile of a mouth is a whole one there", "[underground][road-mouth]")
{
	const TileIndex first = TileXY(10, 10);
	BuildTunnel(first, Axis::X);
	for (uint n : {0u, LENGTH - 1}) CHECK(_buried_roads.at({0, At(first, Axis::X, n)}).bits == ROAD_X.base());
}

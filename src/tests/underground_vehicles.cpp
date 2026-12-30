/*
 * This file is part of OpenTTD.
 * OpenTTD is free software; you can redistribute it and/or modify it under the terms of the GNU General Public License as published by the Free Software Foundation, version 2.
 * OpenTTD is distributed in the hope that it will be useful, but WITHOUT ANY WARRANTY; without even the implied warranty of MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.
 * See the GNU General Public License for more details. You should have received a copy of the GNU General Public License along with OpenTTD. If not, see <https://www.gnu.org/licenses/old-licenses/gpl-2.0>.
 */

/** @file underground_vehicles.cpp Vehicles below the ground: what happens on the surface leaves them alone, and their depots work as those on the surface do. And: a purchase that is only tried out leaves no trace. */

#include "../stdafx.h"
#include "../3rdparty/catch2/catch.hpp"
#include "../map_func.h"
#include "../autoreplace_cmd.h"
#include "../buried_rail_depot.h"
#include "../cargotype.h"
#include "../command_func.h"
#include "../company_base.h"
#include "../company_func.h"
#include "../core/backup_type.hpp"
#include "../core/pool_func.hpp"
#include "../depot_base.h"
#include "../disaster_vehicle.h"
#include "../engine_base.h"
#include "../group.h"
#include "../group_cmd.h"
#include "../infrastructure_func.h"
#include "../landscape_cmd.h"
#include "../network/network.h"
#include "../newgrf_object.h"
#include "../newgrf_storage.h"
#include "../order_backup.h"
#include "../order_cmd.h"
#include "../rail_cmd.h"
#include "../rail_map.h"
#include "../road_cmd.h"
#include "../road_map.h"
#include "../roadveh.h"
#include "../settings_type.h"
#include "../station_base.h"
#include "../station_cmd.h"
#include "../station_func.h"
#include "../station_kdtree.h"
#include "../town.h"
#include "../town_kdtree.h"
#include "../tbtr_template_vehicle.h"
#include "../tbtr_template_vehicle_cmd.h"
#include "../train.h"
#include "../train_cmd.h"
#include "../timetable_cmd.h"
#include "../tunnelbridge_cmd.h"
#include "../underground_rail.h"
#include "../underground_road.h"
#include "../underground_road_cmd.h"
#include "../vehicle_cmd.h"
#include "../vehicle_func.h"
#include "../water.h"
#include "../water_map.h"
#include "../table/strings.h"
#include "mock_environment.h"

#include "../safeguards.h"

extern void ConsoleRemoveVehicle(VehicleID id);

class VehiclesBelowFixture {
protected:
	[[maybe_unused]] MockEnvironment &mock = MockEnvironment::Instance();
	AutoRestoreBackup<bool> headless{_network_dedicated, true};
	AutoRestoreBackup<bool> elrails{_settings_game.vehicle.disable_elrails, false};
	AutoRestoreBackup<CompanyID> current{_current_company, OWNER_NONE};
	AutoRestoreBackup<CompanyID> local{_local_company, OWNER_NONE};
	AutoRestoreBackup<uint8_t> length_limit{_settings_game.vehicle.max_train_length, uint8_t{64}};
	AutoRestoreBackup<UnitID> train_limit{_settings_game.vehicle.max_trains, UnitID{500}};
	AutoRestoreBackup<UnitID> road_limit{_settings_game.vehicle.max_roadveh, UnitID{500}};
	static constexpr int16_t LEVEL = -1;
	Company *company;
	Engine *locomotive, *wagon, *bus;

	VehiclesBelowFixture()
	{
		REQUIRE(_vehicle_pool.items == 0);
		REQUIRE(_engine_pool.items == 0);
		REQUIRE(Company::GetNumItems() == 0);
		REQUIRE(_buried_tracks.empty());
		REQUIRE(_buried_roads.empty());
		ResetVehicleHash();
		AllocateMap(64, 64);
		if (GetRailTypeInfo(RAILTYPE_RAIL)->label.Empty()) ResetRailTypes();
		ResetRoadTypes();
		if (ObjectSpec::Count() == 0) ResetObjects();
		SetupCargoForClimate(LandscapeType::Temperate);
		company = Company::Create();
		company->money = 100000000;
		company->clear_limit = company->terraform_limit = UINT32_MAX;
		company->avail_railtypes = {RAILTYPE_RAIL, RAILTYPE_ELECTRIC, RAILTYPE_MONO};
		company->avail_roadtypes = {ROADTYPE_ROAD, ROADTYPE_TRAM};
		_current_company = _local_company = company->index;
		Town::Create(TileXY(50, 50));
		RebuildStationKdtree();
		RebuildTownKdtree();
		for (Engine **e : {&locomotive, &wagon}) *e = Engine::Create(VehicleType::Train, 0);
		bus = Engine::Create(VehicleType::Road, 0);
		for (Engine *e : {locomotive, wagon, bus}) {
			e->flags = EngineFlag::Available;
			e->company_avail.Set(company->index);
			e->info.climates = LandscapeTypes{LandscapeType::Temperate};
			e->reliability = 10000;
		}
		wagon->VehInfo<RailVehicleInfo>().railveh_type = RailVehicleType::Wagon;
		for (Engine *e : {locomotive, wagon}) e->VehInfo<RailVehicleInfo>().railtypes = e->VehInfo<RailVehicleInfo>().intended_railtypes = RAILTYPE_RAIL;
		locomotive->VehInfo<RailVehicleInfo>().power = 1000;
		wagon->VehInfo<RailVehicleInfo>().power = 0;
		bus->VehInfo<RoadVehicleInfo>().roadtype = ROADTYPE_ROAD;
	}

	~VehiclesBelowFixture()
	{
		_order_backup_pool.CleanPool();
		_vehicle_pool.CleanPool();
		_orderlist_pool.CleanPool();
		ResetVehicleHash();
		_engine_pool.CleanPool();
		_group_pool.CleanPool();
		_buried_tracks.clear();
		_buried_roads.clear();
		_depot_pool.CleanPool();
		_station_pool.CleanPool();
		_town_pool.CleanPool();
		_company_pool.CleanPool();
		RebuildStationKdtree();
		RebuildTownKdtree();
		ResetRoadTypes();
		DeallocateMap();
	}

	/** Put a vehicle somewhere and let the map know it. */
	static void Place(Vehicle *v, TileIndex tile, int level)
	{
		v->tile = tile;
		v->x_pos = TileX(tile) * TILE_SIZE + TILE_SIZE / 2;
		v->y_pos = TileY(tile) * TILE_SIZE + TILE_SIZE / 2;
		v->z_pos = level * static_cast<int>(TILE_HEIGHT);
		v->UpdatePosition();
	}

	/** A train in one piece, written as a text: E an engine, w a wagon. */
	std::vector<Train *> MakeTrain(std::string_view text, TileIndex tile, int level, bool sheltered)
	{
		std::vector<Train *> parts;
		for (char c : text) {
			Train *v = Train::Create();
			v->owner = company->index;
			v->engine_type = (c == 'E' ? locomotive : wagon)->index;
			if (c == 'E') v->SetEngine(); else v->SetWagon();
			v->direction = Direction::SW;
			v->gcache.cached_veh_length = VEHICLE_LENGTH;
			v->railtypes = (c == 'E' ? locomotive : wagon)->VehInfo<RailVehicleInfo>().railtypes;
			v->track = sheltered ? TRACK_BIT_DEPOT : TRACK_BIT_X;
			if (sheltered) {
				v->vehstatus = {VehState::Stopped, VehState::Hidden};
				if (level < 0) v->flags.Set(VehicleRailFlag::ShelteredInBuriedDepot);
			}
			Place(v, tile, level);
			if (!parts.empty()) parts.back()->SetNext(v);
			parts.push_back(v);
		}
		BindTrainPrimary(parts.front(), nullptr);
		return parts;
	}

	RoadVehicle *MakeBus(TileIndex tile, int16_t below, bool sheltered)
	{
		RoadVehicle *v = RoadVehicle::Create();
		v->owner = company->index;
		v->engine_type = bus->index;
		v->SetFrontEngine();
		v->roadtype = ROADTYPE_ROAD;
		v->compatible_roadtypes.Set(ROADTYPE_ROAD);
		v->gcache.cached_veh_length = v->gcache.cached_total_length = VEHICLE_LENGTH;
		v->buried_level = below;
		v->state = sheltered ? RVSB_IN_DEPOT : to_underlying(TRACKDIR_X_SW);
		if (sheltered) v->vehstatus = {VehState::Stopped, VehState::Hidden};
		Place(v, tile, below == INT16_MIN ? 0 : below);
		return v;
	}

	const Depot *TrainDepotBelow(TileIndex tile)
	{
		REQUIRE(CmdBuildBuriedRailDepot(DoCommandFlag::Execute, tile, LEVEL, RAILTYPE_RAIL, DiagDirection::SW, DepotDesign::Track).Succeeded());
		return FindBuriedRailDepot(tile, LEVEL);
	}

	/** A train depot and its door, on the surface or below it. */
	const Depot *TrainDepot(TileIndex tile, DiagDirection door, bool below)
	{
		if (below) {
			REQUIRE(CmdBuildBuriedRailDepot(DoCommandFlag::Execute, tile, LEVEL, RAILTYPE_RAIL, door, DepotDesign::Track).Succeeded());
			return FindBuriedRailDepot(tile, LEVEL);
		}
		const Depot *depot = Depot::Create(tile);
		MakeRailDepot(tile, company->index, depot->index, door, RAILTYPE_RAIL);
		return depot;
	}

	const Depot *RoadDepotBelow(TileIndex tile)
	{
		REQUIRE(Command<Commands::BuildBuriedRoadDepot>::Do(DoCommandFlag::Execute, tile, LEVEL, ROADTYPE_ROAD, DiagDirection::SW).Succeeded());
		return FindBuriedRoadDepot(tile, LEVEL);
	}

	static void GiveOrders(Vehicle *v, std::vector<Order> orders)
	{
		v->orders = OrderList::Create(std::move(orders), v);
		v->primary_order = v->orders->index;
	}

	static Order ToDepot(const Depot *depot)
	{
		Order order;
		order.MakeGoToDepot(depot->index, {OrderDepotTypeFlag::PartOfOrders});
		return order;
	}
};

TEST_CASE_METHOD(VehiclesBelowFixture, "Below the ground - the sea floods what stands above and leaves alone what is below", "[underground][vehicles-below]")
{
	const TileIndex sea = TileXY(20, 20), land = TileXY(21, 20);
	MakeSea(sea);
	const bool train = GENERATE(true, false), below = GENERATE(true, false);
	CAPTURE(train, below);
	Vehicle *v;
	if (train) {
		if (below) TrainDepotBelow(land);
		v = MakeTrain("Ew", land, below ? LEVEL : 0, below)[0];
		if (!below) for (Vehicle *u = v; u != nullptr; u = u->Next()) u->vehstatus.Reset(VehState::Hidden);
	} else {
		if (below) RoadDepotBelow(land);
		v = MakeBus(land, below ? LEVEL : INT16_MIN, below);
	}
	TileLoop_Water(sea);
	REQUIRE(IsWaterTile(land));
	for (const Vehicle *u = v; u != nullptr; u = u->Next()) CHECK(u->vehstatus.Test(VehState::Crashed) == !below);
}

TEST_CASE_METHOD(VehiclesBelowFixture, "Below the ground - the small UFO cannot reach a road vehicle there", "[underground][vehicles-below]")
{
	const TileIndex tile = TileXY(20, 20);
	const bool below = GENERATE(true, false);
	CAPTURE(below);
	RoadVehicle *v = MakeBus(tile, below ? LEVEL : INT16_MIN, false);
	DisasterVehicle *ufo = DisasterVehicle::Create(v->x_pos, v->y_pos, Direction::SW, ST_SMALL_UFO);
	ufo->state = 1; // It has chosen its target.
	ufo->dest_tile = TileIndex{v->index.base()};
	ufo->z_pos = v->z_pos + 4;
	for (uint i = 0; i < 400 && DisasterVehicle::GetNumItems() != 0; i++) if (!ufo->Tick()) break;
	CHECK((v->crashed_ctr != 0) == !below);
	CHECK((v->breakdown_ctr != 0) == !below);
}

TEST_CASE_METHOD(VehiclesBelowFixture, "Below the ground - the track of a depot becomes another kind only if the trains in it can use that", "[underground][vehicles-below]")
{
	const TileIndex tile = TileXY(20, 20);
	TrainDepotBelow(tile);
	locomotive->VehInfo<RailVehicleInfo>().railtypes = locomotive->VehInfo<RailVehicleInfo>().intended_railtypes = RAILTYPE_ELECTRIC;
	const bool inside = GENERATE(true, false);
	CAPTURE(inside);
	Train *v = nullptr;
	if (inside) {
		v = MakeTrain("Ew", tile, LEVEL, true)[0];
		v->ConsistChanged(CCF_ARRANGE);
		REQUIRE(v->compatible_railtypes.Test(RAILTYPE_ELECTRIC));
		REQUIRE_FALSE(v->compatible_railtypes.Test(RAILTYPE_MONO));
		CHECK(v->gcache.cached_power == 0);
	}
	const auto label = [&]() { return _buried_tracks.at({LEVEL, tile}).label; };
	const auto convert = [&](RailType to) { return CmdConvertBuriedRail(DoCommandFlag::Execute, tile, tile, to, LEVEL, INVALID_TRACK, false); };
	const auto mono = convert(RAILTYPE_MONO);
	CHECK(mono.Succeeded() == !inside);
	if (inside) CHECK(mono.GetErrorMessage() == STR_ERROR_TRAIN_IN_THE_WAY);
	CHECK(label() == FlattenNewGRFLabel(GetRailTypeInfo(inside ? RAILTYPE_RAIL : RAILTYPE_MONO)->label));
	CHECK(convert(RAILTYPE_ELECTRIC).Succeeded());
	CHECK(label() == FlattenNewGRFLabel(GetRailTypeInfo(RAILTYPE_ELECTRIC)->label));
	/* It has its power now, without having moved. */
	if (inside) CHECK(v->gcache.cached_power == 1000);
	/* And back again, as on the surface, where it loses its power. */
	CHECK(convert(RAILTYPE_RAIL).Succeeded());
	if (inside) CHECK(v->gcache.cached_power == 0);
}

TEST_CASE_METHOD(VehiclesBelowFixture, "Below the ground - the track of a depot becomes electric while wagons without an engine stand in it", "[underground][vehicles-below]")
{
	const TileIndex tile = TileXY(20, 20);
	TrainDepotBelow(tile);
	Train *v = MakeTrain("ww", tile, LEVEL, true)[0];
	REQUIRE(v->IsFreeWagon());
	v->ConsistChanged(CCF_ARRANGE);
	CHECK(CmdConvertBuriedRail(DoCommandFlag::Execute, tile, tile, RAILTYPE_ELECTRIC, LEVEL, INVALID_TRACK, false).Succeeded());
	CHECK(_buried_tracks.at({LEVEL, tile}).label == FlattenNewGRFLabel(GetRailTypeInfo(RAILTYPE_ELECTRIC)->label));
	CHECK(CmdConvertBuriedRail(DoCommandFlag::Execute, tile, tile, RAILTYPE_MONO, LEVEL, INVALID_TRACK, false).GetErrorMessage() == STR_ERROR_TRAIN_IN_THE_WAY);
}

TEST_CASE_METHOD(VehiclesBelowFixture, "A train that is put together in the window for templates does not drive, whoever leads it", "[vehicles-below]")
{
	struct Case { std::string_view row; size_t leader; };
	const Case c = GENERATE(Case{"Ew", 0}, Case{"wE", 1}, Case{"wE", 0}, Case{"ww", 0}, Case{"ww", 1});
	CAPTURE(c.row, c.leader);
	const std::vector<Train *> v = MakeTrain(c.row, TileIndex{}, 0, true);
	for (Train *u : v) {
		u->SetVirtual();
		u->track = TRACK_BIT_DEPOT;
		u->vehstatus = u->IsEngine() ? VehStates{VehState::Hidden, VehState::Stopped} : VehStates{VehState::Hidden};
	}
	/* A wagon leads when the train was copied from one that has kept the number and the orders of an engine that was sold. */
	if (!v[c.leader]->IsEngine()) v[c.leader]->SetFrontWagon();
	BindTrainPrimary(v[0], v[c.leader]);
	Train *leader = v[0]->Primary();
	REQUIRE(leader == v[c.leader]);
	REQUIRE(leader->IsPrimaryVehicle());
	CHECK(leader->vehstatus.Test(VehState::Stopped));
	leader->vehstatus.Reset(VehState::Stopped);
	for (uint i = 0; i < 20; i++) for (Train *u : v) REQUIRE(u->Tick());
	for (const Train *u : v) CHECK(u->tile == TileIndex{});
}

TEST_CASE_METHOD(VehiclesBelowFixture, "Below the ground - a train is built after a template in a depot there", "[underground][vehicles-below]")
{
	struct NoTemplatesLeft { ~NoTemplatesLeft() { _template_pool.CleanPool(); } } cleanup;
	const TileIndex tile = TileXY(20, 20);
	const Depot *depot = TrainDepotBelow(tile);
	locomotive->info.cargo_type = GetCargoTypeByLabel(CT_PASSENGERS); // Nothing is for sale that has no cargo at all.
	const auto buy = [&](const Engine *e) {
		const CommandCost bought = CmdBuildBuriedRailVehicle(DoCommandFlag::Execute, tile, LEVEL, depot->index, e->index, false, INVALID_CARGO, ClientID::Invalid);
		REQUIRE(bought.Succeeded());
		return Train::Get(*bought.GetResultData<VehicleID>());
	};
	const auto count = [&] {
		uint n = 0;
		for (const Train *v : Train::Iterate()) if (GetShelteredBuriedRailDepot(*v) == depot) ++n;
		return n;
	};
	const Train *pattern = buy(locomotive);
	REQUIRE(Command<Commands::CloneTemplateFromTrain>::Do(DoCommandFlag::Execute, pattern->index).Succeeded());
	TemplateID id = TemplateID::Invalid();
	for (const TemplateVehicle *tv : TemplateVehicle::Iterate()) if (tv->IsPrimaryVehicle()) id = tv->index;
	REQUIRE(id != TemplateID::Invalid());
	REQUIRE(count() == 1);

	CHECK(CmdCloneBuriedRailVehicleFromTemplate({}, tile, LEVEL - 1, depot->index, id).Failed());
	CHECK(CmdCloneBuriedRailVehicleFromTemplate({}, tile, LEVEL, DepotID::Invalid(), id).Failed());
	CHECK(CmdCloneBuriedRailVehicleFromTemplate({}, tile, LEVEL, depot->index, id).Succeeded());
	CHECK(count() == 1);
	const CommandCost built = CmdCloneBuriedRailVehicleFromTemplate(DoCommandFlag::Execute, tile, LEVEL, depot->index, id);
	REQUIRE(built.Succeeded());
	CHECK(count() == 2);
	const Train *copy = Train::Get(*built.GetResultData<VehicleID>());
	CHECK(copy != pattern);
	CHECK(copy->engine_type == locomotive->index);
	CHECK(copy->IsPrimaryVehicle());
	for (const Train *v : Train::Iterate()) CHECK_FALSE(v->IsVirtual());
}

TEST_CASE_METHOD(VehiclesBelowFixture, "A template for trains is given to groups of trains only, and goes with its group", "[vehicles-below]")
{
	struct NothingLeft { ~NothingLeft() { ClearTemplateReplacements(); _template_pool.CleanPool(); _group_pool.CleanPool(); } } cleanup;
	const VehicleType type = GENERATE(VehicleType::Train, VehicleType::Road, VehicleType::Ship, VehicleType::Aircraft);
	CAPTURE(to_underlying(type));
	TemplateVehicle *tv = TemplateVehicle::Create(locomotive->index);
	tv->owner = _current_company;
	tv->SetFrontEngine();
	const TemplateID id = tv->index;
	REQUIRE(Command<Commands::CreateGroup>::Do(DoCommandFlag::Execute, type, GroupID::Invalid()).Succeeded());
	GroupID gid = GroupID::Invalid();
	for (const Group *g : Group::Iterate()) gid = g->index;
	REQUIRE(Group::IsValidID(gid));

	CHECK(Command<Commands::IssueTemplateReplacement>::Do(DoCommandFlag::Execute, gid, id).Succeeded() == (type == VehicleType::Train));
	CHECK(GetTemplateIDByGroupID(gid) == (type == VehicleType::Train ? id : INVALID_TEMPLATE));
	REQUIRE(Command<Commands::DeleteGroup>::Do(DoCommandFlag::Execute, gid).Succeeded());
	CHECK(GetTemplateIDByGroupID(gid) == INVALID_TEMPLATE);
	CHECK(Command<Commands::DeleteTemplateVehicle>::Do(DoCommandFlag::Execute, id).Succeeded());
	CHECK_FALSE(TemplateVehicle::IsValidID(id));
}

TEST_CASE_METHOD(VehiclesBelowFixture, "Below the ground - orders that lead to a depot there are copied and shared", "[underground][vehicles-below]")
{
	const Depot *depot = RoadDepotBelow(TileXY(20, 20)), *other = RoadDepotBelow(TileXY(24, 20));
	RoadVehicle *from = MakeBus(TileXY(20, 20), LEVEL, true), *to = MakeBus(TileXY(24, 20), LEVEL, true);
	const CloneOptions how = GENERATE(CO_COPY, CO_SHARE);
	CAPTURE(how);
	GiveOrders(from, {ToDepot(depot), ToDepot(other), ToDepot(depot)});
	company->settings.advance_order_on_clone = GENERATE(true, false);
	/* A depot on the surface above says nothing about the one below. */
	if (GENERATE(true, false)) MakeRoadDepot(TileXY(24, 20), company->index, Depot::Create(TileXY(24, 20))->index, DiagDirection::SW, ROADTYPE_TRAM);

	REQUIRE(CmdCloneOrder(DoCommandFlag::Execute, how, to->index, from->index).Succeeded());
	REQUIRE(to->GetNumOrders() == 3);
	CHECK(to->cur_real_order_index == (company->settings.advance_order_on_clone ? 2 : 0));

	/* A vehicle for which that road is no way still gets no such orders. */
	RoadVehicle *tram = MakeBus(TileXY(24, 20), LEVEL, true);
	tram->compatible_roadtypes = ROADTYPE_TRAM;
	CHECK(CmdCloneOrder(DoCommandFlag::Execute, how, tram->index, from->index).Failed());
}

TEST_CASE_METHOD(VehiclesBelowFixture, "Below the ground - a road vehicle there can be sent to a depot on the surface", "[underground][vehicles-below]")
{
	const TileIndex tile = TileXY(24, 24);
	const Depot *depot = Depot::Create(tile);
	MakeRoadDepot(tile, company->index, depot->index, DiagDirection::SW, ROADTYPE_ROAD);
	RoadVehicle *v = MakeBus(TileXY(20, 20), LEVEL, false);
	REQUIRE(v->SendToDepot(DoCommandFlag::Execute, DepotCommandFlag::Specific, tile).Succeeded());
	CHECK(v->current_order.IsType(OT_GOTO_DEPOT));
	CHECK(v->current_order.GetDestination() == depot->index);
	CHECK(v->dest_tile == tile);
	/* The road there counts, and not what lies above the vehicle. */
	v->current_order.Free();
	MakeRoadNormal(TileXY(20, 20), ROAD_X, ROADTYPE_ROAD, INVALID_ROADTYPE, TownID::Invalid(), company->index, company->index);
	MakeRoadDepot(tile, company->index, depot->index, DiagDirection::SW, ROADTYPE_TRAM);
	CHECK(v->SendToDepot(DoCommandFlag::Execute, DepotCommandFlag::Specific, tile).Failed());
}

TEST_CASE_METHOD(VehiclesBelowFixture, "Below the ground - the orders kept from a sale go with the window of that depot and with no other", "[underground][vehicles-below]")
{
	const TileIndex tile = TileXY(20, 20);
	const Depot *depot = TrainDepotBelow(tile);
	const bool below = GENERATE(true, false);
	CAPTURE(below);
	if (!below) MakeRailDepot(tile, company->index, Depot::Create(tile)->index, DiagDirection::SW, RAILTYPE_RAIL);
	Train *v = MakeTrain("E", tile, below ? LEVEL : 0, true)[0];
	GiveOrders(v, {ToDepot(depot)});
	CHECK(GetBuriedDepotOf(v) == (below ? depot->index : DepotID::Invalid()));
	OrderBackup::Backup(v, ClientID::Server);
	REQUIRE(OrderBackup::GetNumItems() == 1);
	OrderBackup::Reset(tile, false, below ? DepotID::Invalid() : depot->index);
	CHECK(OrderBackup::GetNumItems() == 1);
	OrderBackup::Reset(TileXY(21, 20), false, below ? depot->index : DepotID::Invalid());
	CHECK(OrderBackup::GetNumItems() == 1);
	OrderBackup::Reset(tile, false, below ? depot->index : DepotID::Invalid());
	CHECK(OrderBackup::GetNumItems() == 0);
}

TEST_CASE_METHOD(VehiclesBelowFixture, "Below the ground - a train in a depot is not turned round", "[underground][vehicles-below]")
{
	const TileIndex tile = TileXY(20, 20);
	const bool below = GENERATE(true, false);
	CAPTURE(below);
	if (below) TrainDepotBelow(tile); else MakeRailDepot(tile, company->index, Depot::Create(tile)->index, DiagDirection::SW, RAILTYPE_RAIL);
	const std::vector<Train *> v = MakeTrain("EwE", tile, below ? LEVEL : 0, true);
	GroupStatistics::UpdateAfterLoad();
	REQUIRE(CmdReverseTrainDirection(DoCommandFlag::Execute, v[0]->index, false).Succeeded());
	CHECK_FALSE(v[0]->vehicle_flags.Test(VehicleFlag::DrivingBackwards));
	CHECK_FALSE(v[0]->flags.Test(VehicleRailFlag::Reversed));
	CHECK(v[0]->Next() == v[1]);
	CHECK(v[1]->Next() == v[2]);
}

TEST_CASE_METHOD(VehiclesBelowFixture, "Train depots back to back are one hall with a door at each end", "[vehicles-below][depot-hall]")
{
	AutoRestoreBackup<RailTypes> kinds{const_cast<RailTypeInfo *>(GetRailTypeInfo(RAILTYPE_RAIL))->indirect_compatible_railtypes, RailTypes{RAILTYPE_RAIL}};
	AutoRestoreBackup through(_settings_game.vehicle.drive_through_train_depot, true);
	AutoRestoreBackup always_stops(_settings_game.vehicle.train_no_depot_temporary_stop, false);
	const bool below = GENERATE(false, true);
	CAPTURE(below);
	/* Which way the door of each depot of the row leads, < to lower X and > to higher X. */
	const std::string_view row = GENERATE("<", ">", "<>", "><", "<<", ">>", "<<>", "<>>", "<<<", "><>", "<><>");
	CAPTURE(row);
	std::vector<const Depot *> depots;
	for (uint i = 0; i < row.size(); i++) depots.push_back(TrainDepot(TileXY(20 + i, 20), row[i] == '<' ? DiagDirection::NE : DiagDirection::SW, below));
	Train *v = MakeTrain("Ew", TileXY(10, 20), 0, true)[0];
	for (Train *u = v; u != nullptr; u = u->Next()) u->compatible_railtypes = u->railtypes = RAILTYPE_RAIL;

	const auto is_there = [&](size_t ordered, size_t reached) {
		const Order order = ToDepot(depots[ordered]);
		return below ? IsBuriedRailDepotOrdered(*v, order, *depots[reached]) : IsTrainDepotOrdered(*v, order, depots[reached]->xy);
	};
	const auto check = [&](bool hall) {
		for (size_t i = 0; i < row.size(); i++) for (size_t j = 0; j < row.size(); j++) {
			CAPTURE(i, j);
			CHECK(is_there(i, j) == (hall || i == j));
		}
	};
	const bool hall = row.size() > 1 && row.front() == '<' && row.back() == '>';
	check(hall);
	if (!hall) return;

	const auto has_doors_of_its_own = [&](size_t i) {
		return below ? GetBuriedRailDepotDoors(*v, *depots[i]) == std::array<const Depot *, 2>{depots[i], nullptr} : GetTrainDepotDoors(*v, depots[i]->xy) == std::array<TileIndex, 2>{depots[i]->xy, INVALID_TILE};
	};

	/* The doors are named in the same order, whichever depot is asked. */
	for (const Depot *depot : depots) {
		if (below) {
			CHECK(GetBuriedRailDepotDoors(*v, *depot) == std::array<const Depot *, 2>{depots.back(), depots.front()});
		} else {
			CHECK(GetTrainDepotDoors(*v, depot->xy) == std::array<TileIndex, 2>{depots.back()->xy, depots.front()->xy});
		}
	}

	SECTION("Not if trains do not drive through") {
		_settings_game.vehicle.drive_through_train_depot = false;
		check(false);
	}
	SECTION("Not if every train stays in a depot until the player starts it") {
		_settings_game.vehicle.train_no_depot_temporary_stop = true;
		check(false);
	}
	SECTION("Not with a kind of track in it that the train cannot use") {
		if (below) {
			_buried_tracks.at({LEVEL, depots.back()->xy}).label = FlattenNewGRFLabel(GetRailTypeInfo(RAILTYPE_MONO)->label);
		} else {
			SetRailType(depots.back()->xy, RAILTYPE_MONO);
		}
		CHECK_FALSE(is_there(0, row.size() - 1));
		/* An order that names it leads nowhere else. Otherwise the train would go into its neighbour and out again for ever. */
		CHECK_FALSE(is_there(row.size() - 1, 0));
		CHECK(has_doors_of_its_own(row.size() - 1));
	}
	SECTION("Not when a part of it belongs to somebody else") {
		Company *other = Company::Create();
		if (below) {
			_buried_tracks.at({LEVEL, depots.back()->xy}).owner = other->index.base();
		} else {
			SetTileOwner(depots.back()->xy, other->index);
		}
		CHECK_FALSE(is_there(0, row.size() - 1));
		CHECK_FALSE(is_there(row.size() - 1, 0));
		CHECK(has_doors_of_its_own(row.size() - 1));
	}
	SECTION("A journey beyond the edge of the map begins at one place only") {
		Order order = ToDepot(depots.front());
		order.SetDepotExtraFlags(OrderDepotExtraFlag::ExternalTrip);
		CHECK_FALSE((below ? IsBuriedRailDepotOrdered(*v, order, *depots.back()) : IsTrainDepotOrdered(*v, order, depots.back()->xy)));
	}
}

TEST_CASE_METHOD(VehiclesBelowFixture, "A train comes to a hall of depots by the door on its way, whichever of them its order names", "[vehicles-below][depot-hall]")
{
	AutoRestoreBackup through(_settings_game.vehicle.drive_through_train_depot, true);
	AutoRestoreBackup always_stops(_settings_game.vehicle.train_no_depot_temporary_stop, false);
	AutoRestoreBackup reserve(_settings_game.pf.reserve_paths, true);
	AutoRestoreBackup<uint8_t> tries_again(_settings_game.pf.path_backoff_interval, 20);
	AutoRestoreBackup<uint8_t> waits(_settings_game.pf.wait_for_pbs_path, 30);
	AutoRestoreBackup braking(_settings_game.vehicle.train_braking_model, GENERATE(uint8_t{TBM_ORIGINAL}, uint8_t{TBM_REALISTIC}));
	AutoRestoreBackup<uint8_t> braking_force(_settings_game.vehicle.train_acc_braking_percent, 100);
	AutoRestoreBackup acceleration(_settings_game.vehicle.train_acceleration_model, AccelerationModel::Realistic);
	AutoRestoreBackup breakdowns(_settings_game.difficulty.vehicle_breakdowns, VehicleBreakdowns::None);
	AutoRestoreBackup<RailTypes> kinds{const_cast<RailTypeInfo *>(GetRailTypeInfo(RAILTYPE_RAIL))->indirect_compatible_railtypes, RailTypes{RAILTYPE_RAIL}};
	const bool below = GENERATE(false, true);
	const bool from_left = GENERATE(true, false);
	const uint length = GENERATE(2u, 3u);
	const uint ordered = GENERATE(0u, 1u, 2u);
	if (ordered >= length) return;
	CAPTURE(below, from_left, length, ordered);
	locomotive->VehInfo<RailVehicleInfo>().max_speed = 160;
	locomotive->VehInfo<RailVehicleInfo>().weight = 50;
	locomotive->VehInfo<RailVehicleInfo>().tractive_effort = 76;

	/* A depot at each end of the line, and the hall in the middle. */
	const Depot *left = TrainDepot(TileXY(10, 20), DiagDirection::SW, below), *right = TrainDepot(TileXY(29 + length, 20), DiagDirection::NE, below);
	const auto track = [&](uint from, uint to) {
		if (below) {
			REQUIRE(Command<Commands::BuriedTrack>::Do(DoCommandFlag::Execute, TileXY(from, 20), TileXY(to, 20), RAILTYPE_RAIL, TRACK_X, LEVEL, false).Succeeded());
		} else {
			for (uint x = from; x <= to; x++) MakeRailNormal(TileXY(x, 20), company->index, TRACK_BIT_X, RAILTYPE_RAIL);
		}
	};
	track(11, 18);
	track(19 + length, 28 + length);
	std::vector<const Depot *> hall;
	for (uint i = 0; i < length; i++) hall.push_back(TrainDepot(TileXY(19 + i, 20), i + 1 < length ? DiagDirection::NE : DiagDirection::SW, below));

	const Depot *start = from_left ? left : right, *goal = from_left ? right : left;
	Train *v = MakeTrain("Ew", start->xy, below ? LEVEL : 0, true)[0];
	GroupStatistics::UpdateAfterLoad();
	v->ConsistChanged(CCF_ARRANGE);
	REQUIRE(v->gcache.cached_power != 0);
	const bool stops = GENERATE(true, false);
	CAPTURE(stops);
	Order visit = ToDepot(hall[ordered]), last = ToDepot(goal);
	if (stops) visit.SetDepotActionType(ODATFB_HALT);
	last.SetDepotActionType(ODATFB_HALT);
	GiveOrders(v, {visit, last});
	v->vehstatus.Reset(VehState::Stopped);
	InvalidateVehicleTickCaches();

	bool lost = false;
	uint steps = 0;
	AutoRestoreBackup nobody(_current_company, OWNER_NONE);
	for (; steps < 20000 && !v->vehstatus.Test(VehState::Stopped); steps++) {
		CallVehicleTicks();
		lost |= v->vehicle_flags.Test(VehicleFlag::PathfinderLost);
	}
	CAPTURE(steps, TileX(v->tile), v->cur_real_order_index);
	CHECK_FALSE(lost);
	CHECK(v->vehstatus.Test(VehState::Stopped));
	/* It is there as soon as it is inside, and goes on through the other door. */
	CHECK(v->tile == (stops ? hall[from_left ? 0 : length - 1]->xy : goal->xy));
	CHECK(v->cur_real_order_index == (stops ? 1 : 0));
}

TEST_CASE_METHOD(VehiclesBelowFixture, "A train that is led from behind gives its booked way back when it goes", "[vehicles-below]")
{
	AutoRestoreBackup sharing(_settings_game.economy.infrastructure_sharing[to_underlying(VehicleType::Train)], true);
	AutoRestoreBackup<RailTypes> kinds{const_cast<RailTypeInfo *>(GetRailTypeInfo(RAILTYPE_RAIL))->indirect_compatible_railtypes, RailTypes{RAILTYPE_RAIL}};
	for (uint x = 10; x < 24; x++) MakeRailNormal(TileXY(x, 20), company->index, TRACK_BIT_X, RAILTYPE_RAIL);
	const std::string_view row = GENERATE("Ew", "wE");
	CAPTURE(row);
	const std::vector<Train *> v = MakeTrain(row, TileXY(14, 20), 0, false);
	REQUIRE(v[row.find('E')]->Primary() == v[row.find('E')]);
	GroupStatistics::UpdateAfterLoad();
	for (Train *u : v) u->compatible_railtypes = u->railtypes = RAILTYPE_RAIL;
	/* The way ahead: the front looks to higher X. */
	for (uint x = 14; x < 19; x++) REQUIRE(TryReserveRailTrack(TileXY(x, 20), TRACK_X));
	ConsoleRemoveVehicle(v[0]->index);
	CHECK(Train::GetNumItems() == 0);
	for (uint x = 10; x < 24; x++) { CAPTURE(x); CHECK(GetReservedTrackbits(TileXY(x, 20)) == TRACK_BIT_NONE); }
}

TEST_CASE_METHOD(VehiclesBelowFixture, "A vehicle that is bought only to learn its price leaves the tickets of everybody alone", "[vehicles-below]")
{
	const bool below = GENERATE(true, false);
	CAPTURE(below);
	const TileIndex tile = TileXY(20, 20);
	const Depot *depot;
	if (below) {
		depot = RoadDepotBelow(tile);
	} else {
		depot = Depot::Create(tile);
		MakeRoadDepot(tile, company->index, depot->index, DiagDirection::SW, ROADTYPE_ROAD);
	}
	/* It carries passengers and can be made to carry mail. */
	const CargoType passengers = GetCargoTypeByLabel(CT_PASSENGERS), mail = GetCargoTypeByLabel(CT_MAIL);
	REQUIRE(IsValidCargoType(passengers));
	REQUIRE(IsValidCargoType(mail));
	bus->info.cargo_type = passengers;
	bus->info.refit_mask.Set(passengers);
	bus->info.refit_mask.Set(mail);
	bus->VehInfo<RoadVehicleInfo>().capacity = 30;

	Station *from = Station::Create(TileXY(30, 30)), *to = Station::Create(TileXY(40, 40));
	const auto note = [&]() { from->passenger_misses[{to->index, 0}] = PassengerSaleMiss{}; };
	const auto build = [&](DoCommandFlags flags) {
		return below ? Command<Commands::BuildBuriedRoadVehicle>::Do(flags, tile, LEVEL, depot->index, bus->index, true, mail, ClientID::Invalid) :
				Command<Commands::BuildVehicle>::Do(flags, tile, bus->index, true, mail, ClientID::Invalid);
	};
	note();
	const uint vehicles = Vehicle::GetNumItems();
	const CommandCost price = build(DoCommandFlag::QueryCost);
	REQUIRE(price.Succeeded());
	CHECK(Vehicle::GetNumItems() == vehicles);
	CHECK(from->passenger_misses.size() == 1);

	/* The trial that every order begins with. */
	BasePersistentStorageArray::SwitchMode(PSM_ENTER_TESTMODE);
	REQUIRE(build({}).Succeeded());
	BasePersistentStorageArray::SwitchMode(PSM_LEAVE_TESTMODE);
	CHECK(from->passenger_misses.size() == 1);

	/* A vehicle that is sold in earnest may have been meant by one of them. */
	RoadVehicle *v = MakeBus(tile, below ? LEVEL : INT16_MIN, true);
	BasePersistentStorageArray::SwitchMode(PSM_ENTER_COMMAND);
	delete v;
	BasePersistentStorageArray::SwitchMode(PSM_LEAVE_COMMAND);
	CHECK(from->passenger_misses.empty());
}

TEST_CASE_METHOD(VehiclesBelowFixture, "A replacement that is only tried out leaves the old vehicle as it was, also without orders", "[vehicles-below]")
{
	const bool below = GENERATE(true, false), with_orders = GENERATE(true, false);
	CAPTURE(below, with_orders);
	const TileIndex tile = TileXY(20, 20);
	const Depot *depot;
	if (below) {
		depot = RoadDepotBelow(tile);
	} else {
		depot = Depot::Create(tile);
		MakeRoadDepot(tile, company->index, depot->index, DiagDirection::SW, ROADTYPE_ROAD);
	}
	Engine *newer = Engine::Create(VehicleType::Road, 1);
	newer->flags = EngineFlag::Available;
	newer->company_avail.Set(company->index);
	newer->info.climates = LandscapeTypes{LandscapeType::Temperate};
	newer->reliability = 10000;
	newer->VehInfo<RoadVehicleInfo>().roadtype = ROADTYPE_ROAD;
	const CargoType passengers = GetCargoTypeByLabel(CT_PASSENGERS);
	for (Engine *e : {bus, newer}) {
		e->info.cargo_type = passengers;
		e->VehInfo<RoadVehicleInfo>().capacity = 30;
	}
	REQUIRE(CmdSetAutoReplace(DoCommandFlag::Execute, ALL_GROUP, bus->index, newer->index, false).Succeeded());

	RoadVehicle *v = MakeBus(tile, below ? LEVEL : INT16_MIN, true);
	v->cargo_type = passengers;
	v->cargo_cap = 30;
	v->unitnumber = 1;
	if (with_orders) GiveOrders(v, {ToDepot(depot)});
	GroupStatistics::UpdateAfterLoad();
	const auto replace = [&](DoCommandFlags flags) {
		return below ? CmdBuriedRoadDepotMassAutoReplace(flags, tile, LEVEL, depot->index) : CmdDepotMassAutoReplace(flags, tile, VehicleType::Road);
	};
	const OrderList *orders = v->orders;
	const OrderListID home = v->primary_order;
	const CommandCost price = replace({});
	REQUIRE(price.Succeeded());
	CHECK(OrderList::GetNumItems() == (with_orders ? 1u : 0u));
	CHECK(v->orders == orders);
	CHECK(v->primary_order == home);
	CHECK(RoadVehicle::GetNumItems() == 1);

	REQUIRE(replace(DoCommandFlag::Execute).Succeeded());
	REQUIRE(RoadVehicle::GetNumItems() == 1);
	for (const RoadVehicle *u : RoadVehicle::Iterate()) {
		CHECK(u->engine_type == newer->index);
		CHECK(u->GetNumOrders() == (with_orders ? 1 : 0));
	}
}

TEST_CASE_METHOD(VehiclesBelowFixture, "The vehicles of a company follow a setting for the timetables of new ones, and forget the times that they have learned", "[vehicles-below][timetable]")
{
	std::vector<Order> stops;
	for (int x : {20, 30, 40}) {
		Station *st = Station::Create(TileXY(x, 20));
		st->owner = company->index;
		stops.emplace_back().MakeGoToStation(st->index);
	}
	auto make = [&](bool automatic) {
		RoadVehicle *v = MakeBus(TileXY(20, 20), INT16_MIN, false);
		GiveOrders(v, stops);
		v->vehicle_flags.Set(VehicleFlag::AutomateTimetable, automatic);
		v->vehicle_flags.Set(VehicleFlag::TimetableSeparation, automatic);
		for (VehicleOrderID i = 0; i < 3; i++) {
			REQUIRE(CmdChangeTimetable(DoCommandFlag::Execute, OrderTargetType::Vehicle, v->index.base(), i, MTF_WAIT_TIME, 3000, {}).Succeeded());
			REQUIRE(CmdChangeTimetable(DoCommandFlag::Execute, OrderTargetType::Vehicle, v->index.base(), i, MTF_TRAVEL_TIME, 500, {}).Succeeded());
		}
		return v;
	};

	/* One that has learned its times but for a locked one, and one that shares its orders and waits for its time. */
	RoadVehicle *learned = make(true), *sharing = MakeBus(TileXY(21, 20), INT16_MIN, false);
	REQUIRE(CmdChangeTimetable(DoCommandFlag::Execute, OrderTargetType::Vehicle, learned->index.base(), 1, MTF_SET_WAIT_FIXED, 1, {}).Succeeded());
	REQUIRE(CmdCloneOrder(DoCommandFlag::Execute, CO_SHARE, sharing->index, learned->index).Succeeded());
	REQUIRE(sharing->vehicle_flags.Test(VehicleFlag::AutomateTimetable));
	sharing->cur_real_order_index = 0;
	sharing->current_order = *sharing->GetOrder(0);
	sharing->current_order.MakeLoading(true);
	sharing->vehicle_flags.Set(VehicleFlag::LoadingFinished);
	sharing->current_order_time = 100;
	sharing->lateness_counter = -50;
	CHECK(sharing->IsWaitingForTimetable());

	/* One with a timetable of its player, one without orders, one with a schedule for departures, and one of somebody else. */
	RoadVehicle *own = make(false), *idle = MakeBus(TileXY(22, 20), INT16_MIN, false), *scheduled = make(false), *foreign = make(true);
	idle->vehicle_flags.Set({VehicleFlag::AutomateTimetable, VehicleFlag::TimetableSeparation});
	for (VehicleOrderID i = 0; i < 3; i++) {
		REQUIRE(CmdChangeTimetable(DoCommandFlag::Execute, OrderTargetType::Vehicle, scheduled->index.base(), i, MTF_WAIT_TIME, 0, ModifyTimetableCtrlFlag::ClearField).Succeeded());
		REQUIRE(CmdChangeTimetable(DoCommandFlag::Execute, OrderTargetType::Vehicle, scheduled->index.base(), i, MTF_TRAVEL_TIME, 0, ModifyTimetableCtrlFlag::ClearField).Succeeded());
	}
	scheduled->vehicle_flags.Set(VehicleFlag::ScheduledDispatch);
	Company *other = Company::Create();
	foreign->owner = other->index;

	auto times = [](const Vehicle *v) {
		std::vector<TimetableTicks> result;
		for (const Order *order : v->Orders()) {
			result.push_back(order->GetTimetabledWait());
			result.push_back(order->GetTimetabledTravel());
		}
		return result;
	};
	const std::vector<TimetableTicks> all{3000, 500, 3000, 500, 3000, 500}, only_locked{0, 0, 3000, 0, 0, 0};
	const bool separation = GENERATE(true, false);
	const VehicleFlag flag = separation ? VehicleFlag::TimetableSeparation : VehicleFlag::AutomateTimetable;
	const VehicleFlag other_flag = separation ? VehicleFlag::AutomateTimetable : VehicleFlag::TimetableSeparation;
	CAPTURE(separation);

	/* Only to ask changes nothing. */
	REQUIRE(Command<Commands::FollowTimetableDefault>::Do({}, separation, false, true).Succeeded());
	CHECK(learned->vehicle_flags.Test(flag));
	CHECK(times(learned) == all);

	REQUIRE(Command<Commands::FollowTimetableDefault>::Do(DoCommandFlag::Execute, separation, false, false).Succeeded());
	for (const RoadVehicle *v : {learned, sharing, idle}) {
		CHECK_FALSE(v->vehicle_flags.Test(flag));
		CHECK(v->vehicle_flags.Test(other_flag));
	}
	CHECK(times(learned) == only_locked);
	CHECK_FALSE(sharing->IsWaitingForTimetable());
	CHECK(sharing->lateness_counter == 0);
	CHECK(times(own) == all);
	CHECK(foreign->vehicle_flags.Test(flag));
	CHECK(times(foreign) == all);

	/* And back. The automatic timetable keeps away from one that its player has made, and nothing keeps a distance besides a schedule. */
	REQUIRE(Command<Commands::FollowTimetableDefault>::Do(DoCommandFlag::Execute, separation, true, false).Succeeded());
	for (const RoadVehicle *v : {learned, sharing, idle}) CHECK(v->vehicle_flags.Test(flag));
	CHECK(own->vehicle_flags.Test(flag) == separation);
	CHECK(times(own) == all);
	CHECK_FALSE(scheduled->vehicle_flags.Test(flag));

	/* What a player has made goes only on its own word, but for what is locked. The schedule stays, and so does everything of others. */
	REQUIRE(CmdChangeTimetable(DoCommandFlag::Execute, OrderTargetType::Vehicle, scheduled->index.base(), 0, MTF_WAIT_TIME, 700, {}).Succeeded());
	CHECK(HasTimetableOfItsOwn(own));
	for (const RoadVehicle *v : {learned, sharing, idle, scheduled}) CHECK_FALSE(HasTimetableOfItsOwn(v));
	REQUIRE(CmdChangeTimetable(DoCommandFlag::Execute, OrderTargetType::Vehicle, own->index.base(), 1, MTF_SET_WAIT_FIXED, 1, {}).Succeeded());
	CHECK(Command<Commands::FollowTimetableDefault>::Do(DoCommandFlag::Execute, separation, true, true).Failed());
	CHECK(times(own) == all);
	REQUIRE(Command<Commands::FollowTimetableDefault>::Do(DoCommandFlag::Execute, separation, false, true).Succeeded());
	CHECK(times(own) == only_locked);
	CHECK_FALSE(HasTimetableOfItsOwn(own));
	CHECK(times(scheduled) == std::vector<TimetableTicks>{700, 0, 0, 0, 0, 0});
	CHECK(times(foreign) == all);

	/* Nobody can do that for a company that does not exist. */
	_current_company = OWNER_NONE;
	CHECK(Command<Commands::FollowTimetableDefault>::Do(DoCommandFlag::Execute, separation, false, false).Failed());
	_current_company = company->index;
}

TEST_CASE_METHOD(VehiclesBelowFixture, "A vehicle waits for its timetable once it has loaded, and not longer than it has to", "[vehicles-below][timetable]")
{
	RoadVehicle *v = MakeBus(TileXY(20, 20), INT16_MIN, false);
	v->current_order.MakeGoToStation(StationID(1));
	v->current_order.SetWaitTimetabled(true);
	v->current_order.SetWaitTime(200);
	v->current_order_time = 150;
	CHECK_FALSE(v->IsWaitingForTimetable()); // It is still on its way.
	v->current_order.MakeLoading(true);
	CHECK_FALSE(v->IsWaitingForTimetable()); // It loads.
	v->vehicle_flags.Set(VehicleFlag::LoadingFinished);
	CHECK(v->IsWaitingForTimetable());
	v->lateness_counter = 49;
	CHECK(v->IsWaitingForTimetable());
	v->lateness_counter = 50;
	CHECK_FALSE(v->IsWaitingForTimetable()); // It is late, so it has waited long enough.
	v->lateness_counter = -100;
	CHECK(v->IsWaitingForTimetable()); // It has come too early.
	v->current_order.SetLeaveType(OLT_LEAVE_EARLY);
	CHECK_FALSE(v->IsWaitingForTimetable());
	v->current_order.SetLeaveType(OLT_NORMAL);
	v->current_order_time = 300;
	CHECK_FALSE(v->IsWaitingForTimetable());
}

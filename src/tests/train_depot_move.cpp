/*
 * This file is part of OpenTTD.
 * OpenTTD is free software; you can redistribute it and/or modify it under the terms of the GNU General Public License as published by the Free Software Foundation, version 2.
 * OpenTTD is distributed in the hope that it will be useful, but WITHOUT ANY WARRANTY; without even the implied warranty of MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.
 * See the GNU General Public License for more details. You should have received a copy of the GNU General Public License along with OpenTTD. If not, see <https://www.gnu.org/licenses/old-licenses/gpl-2.0>.
 */

/** @file train_depot_move.cpp A drag in a depot moves the clicked vehicle, all of it and nothing of its neighbours. */

#include "../stdafx.h"
#include "../3rdparty/catch2/catch.hpp"
#include "../train.h"
#include "../train_cmd.h"
#include "../vehicle_cmd.h"
#include "../vehicle_func.h"
#include "../command_func.h"
#include "../company_base.h"
#include "../company_func.h"
#include "../engine_base.h"
#include "../group.h"
#include "../rail_map.h"
#include "../core/backup_type.hpp"
#include "../core/pool_func.hpp"
#include "mock_environment.h"

#include "../safeguards.h"

/** A depot with one row of vehicles, written as a text: E an engine, w a wagon, W a wagon with two parts behind it, M the same after the train was turned round, D..d the halves of a dual-headed engine. */
class DepotRowFixture {
protected:
	[[maybe_unused]] MockEnvironment &mock = MockEnvironment::Instance();
	AutoRestoreBackup<CompanyID> company_backup{_current_company, AutoRestoreBackupNoNewValueTag{}};
	AutoRestoreBackup<uint8_t> length_limit{_settings_game.vehicle.max_train_length, uint8_t{64}};
	Engine *locomotive, *wagon, *dual;
	TileIndex depot;

	DepotRowFixture()
	{
		REQUIRE(_vehicle_pool.items == 0);
		REQUIRE(_engine_pool.items == 0);
		REQUIRE(Company::GetNumItems() == 0);
		ResetVehicleHash();
		AllocateMap(64, 64);
		_current_company = Company::Create()->index;
		depot = TileXY(10, 10);
		MakeRailDepot(depot, _current_company, DepotID{0}, DiagDirection::SW, RAILTYPE_RAIL);
		for (Engine **e : {&locomotive, &wagon, &dual}) *e = Engine::Create(VehicleType::Train, 0);
		wagon->VehInfo<RailVehicleInfo>().railveh_type = RailVehicleType::Wagon;
		dual->VehInfo<RailVehicleInfo>().railveh_type = RailVehicleType::Multihead;
	}

	~DepotRowFixture()
	{
		_vehicle_pool.CleanPool();
		ResetVehicleHash();
		_engine_pool.CleanPool();
		_group_pool.CleanPool();
		_company_pool.CleanPool();
		DeallocateMap();
	}

	Train *MakePart(const Engine *type)
	{
		REQUIRE(Train::CanAllocateItem());
		Train *v = Train::Create();
		v->owner = _current_company;
		v->tile = depot;
		v->track = TRACK_BIT_DEPOT;
		v->direction = Direction::SW;
		v->vehstatus = {VehState::Stopped, VehState::Hidden};
		v->engine_type = type->index;
		v->gcache.cached_veh_length = VEHICLE_LENGTH;
		if (type == wagon) v->SetWagon(); else v->SetEngine();
		return v;
	}

	/** Put a row together. */
	std::vector<Train *> MakeRow(std::string_view text)
	{
		std::vector<Train *> row;
		Train *front_half = nullptr;
		for (char c : text) {
			if (c == 'E' || c == 'w') row.push_back(MakePart(c == 'E' ? locomotive : wagon));
			if (c == 'W' || c == 'M') {
				Train *base = MakePart(wagon), *middle = MakePart(wagon), *end = MakePart(wagon);
				for (Train *part : {middle, end}) part->SetArticulatedPart();
				for (Train *part : {base, middle, end}) part->SetUnitMain(base);
				if (c == 'W') row.insert(row.end(), {base, middle, end}); else row.insert(row.end(), {end, middle, base});
			}
			if (c == 'D' || c == 'd') {
				Train *half = MakePart(dual);
				half->SetMultiheaded();
				if (c == 'D') {
					front_half = half;
				} else {
					half->ClearEngine();
					half->other_multiheaded_part = front_half;
					front_half->other_multiheaded_part = half;
				}
				half->SetUnitMain(front_half);
				row.push_back(half);
			}
		}
		for (size_t i = 1; i < row.size(); i++) row[i - 1]->SetNext(row[i]);
		BindTrainPrimary(row.front(), nullptr);
		return row;
	}

	/** The row in which a vehicle stands, with everything in it that has to agree. */
	static std::vector<const Train *> RowOf(const Train *v)
	{
		std::vector<const Train *> row;
		const Train *front = v;
		while (front->Previous() != nullptr) front = front->Previous();
		for (const Train *u = front; u != nullptr; u = u->Next()) {
			if (u->Next() != nullptr) CHECK(u->Next()->Previous() == u);
			CHECK(u->First() == front);
			CHECK(u->Primary() == front->Primary());
			CHECK(u->Primary()->First() == front);
			if (u->HasUnitMain()) CHECK(u->GetUnitMain()->First() == front);
			row.push_back(u);
		}
		for (const Train *u : row) CHECK(u->Last() == row.back());
		return row;
	}

	using Row = std::vector<const Train *>;
};

TEST_CASE_METHOD(DepotRowFixture, "Depot - a wagon behind an articulated one moves alone")
{
	const bool turned = GENERATE(false, true);
	std::vector<Train *> v = MakeRow(turned ? "EMw" : "EWw");
	std::vector<Train *> other = MakeRow("E");
	GroupStatistics::UpdateAfterLoad();
	Train *last = v[4];

	SECTION("to another train") {
		REQUIRE(CmdMoveRailVehicle(DoCommandFlag::Execute, last->index, other[0]->index, MoveRailVehicleFlags::None).Succeeded());
		CHECK(RowOf(v[0]) == Row{v[0], v[1], v[2], v[3]});
		CHECK(RowOf(other[0]) == Row{other[0], last});
	}
	SECTION("in front of the articulated one") {
		REQUIRE(CmdMoveRailVehicle(DoCommandFlag::Execute, last->index, v[0]->index, MoveRailVehicleFlags::None).Succeeded());
		CHECK(RowOf(v[0]) == Row{v[0], last, v[1], v[2], v[3]});
	}
	SECTION("sold") {
		REQUIRE(CmdSellVehicle(DoCommandFlag::Execute, depot, last->index, SellVehicleFlags::None, ClientID::Invalid).Succeeded());
		CHECK(RowOf(v[0]) == Row{v[0], v[1], v[2], v[3]});
	}
	SECTION("the articulated one goes, and the wagon stays") {
		REQUIRE(CmdMoveRailVehicle(DoCommandFlag::Execute, v[2]->index, other[0]->index, MoveRailVehicleFlags::None).Succeeded());
		CHECK(RowOf(v[0]) == Row{v[0], last});
		CHECK(RowOf(other[0]) == Row{other[0], v[1], v[2], v[3]});
	}
	/* Whatever was tried, the parts still belong together. */
	const Train *base = turned ? v[3] : v[1];
	for (size_t i = 1; i <= 3; i++) CHECK(v[i]->GetUnitMain() == base);
}

TEST_CASE_METHOD(DepotRowFixture, "Depot - a wagon in front of an articulated one moves alone")
{
	const bool turned = GENERATE(false, true);
	std::vector<Train *> v = MakeRow(turned ? "EwM" : "EwW");
	std::vector<Train *> other = MakeRow("E");
	GroupStatistics::UpdateAfterLoad();

	SECTION("to another train") {
		REQUIRE(CmdMoveRailVehicle(DoCommandFlag::Execute, v[1]->index, other[0]->index, MoveRailVehicleFlags::None).Succeeded());
		CHECK(RowOf(v[0]) == Row{v[0], v[2], v[3], v[4]});
		CHECK(RowOf(other[0]) == Row{other[0], v[1]});
	}
	SECTION("a wagon dropped behind it does not go into the articulated one") {
		std::vector<Train *> single = MakeRow("w");
		REQUIRE(CmdMoveRailVehicle(DoCommandFlag::Execute, single[0]->index, v[1]->index, MoveRailVehicleFlags::None).Succeeded());
		CHECK(RowOf(v[0]) == Row{v[0], v[1], single[0], v[2], v[3], v[4]});
	}
}

TEST_CASE_METHOD(DepotRowFixture, "Depot - a loose row whose first wagon goes keeps the articulated one behind it")
{
	const bool turned = GENERATE(false, true);
	std::vector<Train *> v = MakeRow(turned ? "wMw" : "wWw");
	std::vector<Train *> other = MakeRow("E");
	GroupStatistics::UpdateAfterLoad();
	REQUIRE(CmdMoveRailVehicle(DoCommandFlag::Execute, v[0]->index, other[0]->index, MoveRailVehicleFlags::None).Succeeded());
	CHECK(RowOf(other[0]) == Row{other[0], v[0]});
	CHECK(RowOf(v[1]) == Row{v[1], v[2], v[3], v[4]});
}

TEST_CASE_METHOD(DepotRowFixture, "Depot - half of a dual-headed engine behind an articulated wagon is not a part of it")
{
	const bool turned = GENERATE(false, true);
	std::vector<Train *> v = MakeRow(turned ? "MDd" : "WDd");
	std::vector<Train *> other = MakeRow("E");
	GroupStatistics::UpdateAfterLoad();
	CHECK(v[3]->GetUnitChainFront() == v[3]);
	CHECK(v[4]->GetUnitChainFront() == v[4]);
	REQUIRE(CmdMoveRailVehicle(DoCommandFlag::Execute, v[3]->index, other[0]->index, MoveRailVehicleFlags::None).Succeeded());
	CHECK(RowOf(v[0]) == Row{v[0], v[1], v[2]});
	CHECK(RowOf(other[0]) == Row{other[0], v[3], v[4]});
}

TEST_CASE_METHOD(DepotRowFixture, "Depot - the step from vehicle to vehicle ends where the neighbour begins")
{
	std::vector<Train *> v = MakeRow("wMwWw");
	CHECK_FALSE(v[0]->HasArticulatedPart());
	CHECK(v[0]->GetLastEnginePart() == v[0]);
	CHECK(v[0]->GetEnginePartsCount() == 1);
	/* The vehicles, by the first of each. */
	std::vector<const Train *> steps;
	for (const Train *u = v[0]; u != nullptr; u = u->GetNextVehicle()) steps.push_back(u);
	CHECK(steps == std::vector<const Train *>{v[0], v[1], v[4], v[5], v[8]});
	for (size_t i : {1, 2, 3, 5, 6, 7}) CHECK(v[i]->GetEnginePartsCount() == 3);
	/* A train is cut between two vehicles only. */
	for (uint count = 1; count < 5; count++) CHECK(GetDecoupleVehicleForCount(v[0], count) == steps[count]);
}

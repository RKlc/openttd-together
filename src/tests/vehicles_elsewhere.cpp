/*
 * This file is part of OpenTTD.
 * OpenTTD is free software; you can redistribute it and/or modify it under the terms of the GNU General Public License as published by the Free Software Foundation, version 2.
 * OpenTTD is distributed in the hope that it will be useful, but WITHOUT ANY WARRANTY; without even the implied warranty of MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.
 * See the GNU General Public License for more details. You should have received a copy of the GNU General Public License along with OpenTTD. If not, see <https://www.gnu.org/licenses/old-licenses/gpl-2.0>.
 */

/** @file vehicles_elsewhere.cpp Tests for vehicles that are not on the land of their tile: one on a bridge, and the train in the window for templates. */

#include "../stdafx.h"

#include "../3rdparty/catch2/catch.hpp"

#include "../bridge.h"
#include "../bridge_map.h"
#include "../command_func.h"
#include "../company_base.h"
#include "../company_func.h"
#include "../core/backup_type.hpp"
#include "../map_func.h"
#include "../network/network.h"
#include "../rail.h"
#include "../road.h"
#include "../roadveh.h"
#include "../train.h"
#include "../underground_road.h"
#include "../vehicle_cmd.h"

#include "../safeguards.h"

/** Empty land and one company. */
class ElsewhereFixture {
protected:
	AutoRestoreBackup<bool> headless{_network_dedicated, true};
	AutoRestoreBackup<CompanyID> current{_current_company, OWNER_NONE};
	AutoRestoreBackup<CompanyID> local{_local_company, OWNER_NONE};
	CompanyID company;

	ElsewhereFixture()
	{
		AllocateMap(64, 64);
		if (GetRailTypeInfo(RAILTYPE_RAIL)->label.Empty()) ResetRailTypes();
		if (GetRoadTypeInfo(ROADTYPE_ROAD)->label.Empty()) ResetRoadTypes();
		Company *c = Company::Create();
		c->money = 10000000;
		this->company = _current_company = _local_company = c->index;
	}

	~ElsewhereFixture()
	{
		_vehicle_pool.CleanPool();
		_company_pool.CleanPool();
		DeallocateMap();
	}
};

TEST_CASE_METHOD(ElsewhereFixture, "Vehicles elsewhere - A lorry on a bridge is at no road stop, whatever kind of bridge it is")
{
	const TileIndex north = TileXY(20, 20), south = TileXY(24, 20);
	RoadVehicle *lorry = RoadVehicle::Create();
	lorry->SetFrontEngine();
	lorry->owner = this->company;
	lorry->tile = north;
	lorry->x_pos = 22 * TILE_SIZE + TILE_SIZE / 2;
	lorry->y_pos = 20 * TILE_SIZE + TILE_SIZE / 2;
	lorry->state = RVSB_WORMHOLE;
	for (BridgeType kind = 0; kind < MAX_BRIDGES; ++kind) {
		MakeRoadBridgeRamp(north, this->company, this->company, OWNER_NONE, kind, DiagDirection::SW, ROADTYPE_ROAD, INVALID_ROADTYPE);
		MakeRoadBridgeRamp(south, this->company, this->company, OWNER_NONE, kind, DiagDirection::NE, ROADTYPE_ROAD, INVALID_ROADTYPE);
		INFO("kind of bridge: " << kind);
		CHECK(GetRoadStopForVehicle(lorry) == nullptr);
	}
}

TEST_CASE_METHOD(ElsewhereFixture, "Vehicles elsewhere - The train in the window for templates can neither be started nor sent to a depot")
{
	Train *draft = Train::Create();
	draft->SetFrontEngine();
	draft->SetVirtual();
	draft->owner = this->company;
	draft->railtypes = RAILTYPE_RAIL;
	draft->direction = Direction::NE;
	draft->track = TRACK_BIT_X;
	draft->vehstatus.Set(VehState::Stopped);
	draft->gcache.cached_power = 1000;
	REQUIRE(draft->IsPrimaryVehicle());
	CHECK(Command<Commands::StartStopVehicle>::Do(DoCommandFlag::Execute, draft->index, false).Failed());
	CHECK(draft->vehstatus.Test(VehState::Stopped));
	CHECK(Command<Commands::SendVehicleToDepot>::Do({}, draft->index, {}, {}).Failed());
	CHECK(Command<Commands::SendVehicleToDepot>::Do(DoCommandFlag::Execute, draft->index, {}, {}).Failed());
}

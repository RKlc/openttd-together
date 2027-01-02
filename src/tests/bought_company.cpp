/*
 * This file is part of OpenTTD.
 * OpenTTD is free software; you can redistribute it and/or modify it under the terms of the GNU General Public License as published by the Free Software Foundation, version 2.
 * OpenTTD is distributed in the hope that it will be useful, but WITHOUT ANY WARRANTY; without even the implied warranty of MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.
 * See the GNU General Public License for more details. You should have received a copy of the GNU General Public License along with OpenTTD. If not, see <https://www.gnu.org/licenses/old-licenses/gpl-2.0>.
 */

/** @file bought_company.cpp Tests for what goes over to the new owner when a company is bought. */

#include "../stdafx.h"

#include "../3rdparty/catch2/catch.hpp"

#include "../command_func.h"
#include "../company_base.h"
#include "../company_func.h"
#include "../core/backup_type.hpp"
#include "../economy_func.h"
#include "../group.h"
#include "../group_cmd.h"
#include "../map_func.h"
#include "../network/network.h"
#include "../rail.h"
#include "../road.h"

#include <map>

#include "../safeguards.h"

/** Empty land and two companies with other colours. */
class BoughtCompanyFixture {
protected:
	AutoRestoreBackup<bool> headless{_network_dedicated, true};
	AutoRestoreBackup<CompanyID> current{_current_company, OWNER_NONE};
	AutoRestoreBackup<CompanyID> local{_local_company, OWNER_NONE};
	Company *buyer, *bought;

	BoughtCompanyFixture()
	{
		AllocateMap(64, 64);
		if (GetRailTypeInfo(RAILTYPE_RAIL)->label.Empty()) ResetRailTypes();
		if (GetRoadTypeInfo(ROADTYPE_ROAD)->label.Empty()) ResetRoadTypes();
		this->buyer = Company::Create();
		this->bought = Company::Create();
		SetColours(this->buyer, Colours::Red, Colours::Yellow);
		SetColours(this->bought, Colours::Blue, Colours::Green);
		_current_company = _local_company = this->bought->index;
	}

	~BoughtCompanyFixture()
	{
		_group_pool.CleanPool();
		_company_pool.CleanPool();
		DeallocateMap();
	}

	static void SetColours(Company *c, Colours first, Colours second)
	{
		c->livery[LiveryScheme::Default].colour1 = first;
		c->livery[LiveryScheme::Default].colour2 = second;
		UpdateCompanyLiveries(c);
	}

	static Group *MakeGroup(GroupID parent = GroupID::Invalid())
	{
		const CommandCost made = Command<Commands::CreateGroup>::Do(DoCommandFlag::Execute, VehicleType::Road, parent);
		REQUIRE(made.Succeeded());
		return Group::Get(*made.GetResultData<GroupID>());
	}

	static void Paint(const Group *g, bool primary, Colours colour)
	{
		REQUIRE(Command<Commands::SetGroupLivery>::Do(DoCommandFlag::Execute, g->index, primary, colour).Succeeded());
	}
};

TEST_CASE_METHOD(BoughtCompanyFixture, "Bought company - A group keeps its own colours and takes the others from the new owner, as in a game that loads this world")
{
	Group *plain = MakeGroup(), *half = MakeGroup(), *below = MakeGroup(half->index), *own = MakeGroup();
	Paint(half, true, Colours::White);
	Paint(own, true, Colours::Pink);
	Paint(own, false, Colours::Brown);
	REQUIRE(half->livery.colour2 == Colours::Green);

	ChangeOwnershipOfCompanyItems(this->bought->index, this->buyer->index);

	CHECK(plain->owner == this->buyer->index);
	CHECK(plain->livery.colour1 == Colours::Red);
	CHECK(plain->livery.colour2 == Colours::Yellow);
	CHECK(half->livery.colour1 == Colours::White);
	CHECK(half->livery.colour2 == Colours::Yellow);
	CHECK(below->livery.colour1 == Colours::White);
	CHECK(below->livery.colour2 == Colours::Yellow);
	CHECK(own->livery.colour1 == Colours::Pink);
	CHECK(own->livery.colour2 == Colours::Brown);

	/* What a player who joins works out is the same. */
	std::map<GroupID, std::pair<Colours, Colours>> here;
	for (const Group *g : Group::Iterate()) here[g->index] = {g->livery.colour1, g->livery.colour2};
	UpdateCompanyLiveries(this->buyer);
	for (const Group *g : Group::Iterate()) CHECK(here[g->index] == std::pair{g->livery.colour1, g->livery.colour2});
}

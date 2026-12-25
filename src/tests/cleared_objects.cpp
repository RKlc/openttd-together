/*
 * This file is part of OpenTTD.
 * OpenTTD is free software; you can redistribute it and/or modify it under the terms of the GNU General Public License as published by the Free Software Foundation, version 2.
 * OpenTTD is distributed in the hope that it will be useful, but WITHOUT ANY WARRANTY; without even the implied warranty of MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.
 * See the GNU General Public License for more details. You should have received a copy of the GNU General Public License along with OpenTTD. If not, see <https://www.gnu.org/licenses/old-licenses/gpl-2.0>.
 */

/** @file cleared_objects.cpp Tests that an object which an order has only tried to clear is not taken for gone. */

#include "../stdafx.h"

#include "../3rdparty/catch2/catch.hpp"

#include "../command_func.h"
#include "../company_base.h"
#include "../company_func.h"
#include "../core/backup_type.hpp"
#include "../map_func.h"
#include "../network/network.h"
#include "../newgrf_object.h"
#include "../window_type.h"
#include "../object.h"
#include "../object_base.h"
#include "../object_map.h"
#include "../settings_type.h"
#include "../terraform_cmd.h"
#include "../tile_map.h"
#include "../town.h"

#include "../safeguards.h"

namespace {

/** A flat map with a company, and two kinds of object: one that gives way when something is built, and one that does not. */
class ObjectsInTheWay {
	AutoRestoreBackup<bool> headless{_network_dedicated, true};
	AutoRestoreBackup<uint8_t> height_limit{_settings_game.construction.map_height_limit, 15};
	AutoRestoreBackup<CompanyID> current{_current_company, OWNER_NONE};
	AutoRestoreBackup<CompanyID> local{_local_company, OWNER_NONE};
	ObjectSpec *spec = nullptr;
	ObjectFlags flags{};
	uint8_t size = 0;

public:
	Town *town = nullptr;

	ObjectsInTheWay()
	{
		AllocateMap(64, 64);
		for (TileIndex tile(0); tile < Map::Size(); ++tile) SetTileHeight(tile, 1);
		if (ObjectSpec::Count() == 0) ResetObjects();

		Company *company = Company::Create();
		company->money = 1000000;
		company->terraform_limit = 1000 << 16;
		company->clear_limit = 1000 << 16;
		_current_company = company->index;
		this->town = Town::Create(TileXY(31, 31));

		/* An object of two tiles, like those of many sets. */
		this->spec = const_cast<ObjectSpec *>(ObjectSpec::Get(OBJECT_TRANSMITTER));
		this->flags = this->spec->flags;
		this->size = this->spec->size;
		this->spec->flags = {ObjectFlag::Autoremove};
		this->spec->size = 0x12;
	}

	~ObjectsInTheWay()
	{
		this->spec->flags = this->flags;
		this->spec->size = this->size;
		_object_pool.CleanPool();
		_town_pool.CleanPool();
		_company_pool.CleanPool();
		DeallocateMap();
	}

	void Build(ObjectType type, TileIndex tile) { BuildObject(type, tile, _current_company, this->town); }
};

}

TEST_CASE_METHOD(ObjectsInTheWay, "Levelling - an object that a failed step pretended to clear is not built over")
{
	const TileIndex first = TileXY(10, 10), second = TileXY(11, 10), lighthouse = TileXY(10, 11);
	this->Build(OBJECT_TRANSMITTER, first);
	this->Build(OBJECT_LIGHTHOUSE, lighthouse);
	REQUIRE(IsTileType(second, TileType::Object));

	/* The first two corners also belong to the lighthouse, which stays. The third one belongs to the second tile of the other object, but not to the first one. */
	REQUIRE(Command<Commands::LevelLand>::Do(DoCommandFlag::Execute, TileXY(10, 11), TileXY(12, 11), false, LevelMode::Raise).Succeeded());

	CHECK(TileHeight(TileXY(10, 11)) == 1);
	CHECK(TileHeight(TileXY(11, 11)) == 1);
	CHECK(TileHeight(TileXY(12, 11)) == 2);
	CHECK(IsObjectType(lighthouse, OBJECT_LIGHTHOUSE));
	CHECK(!IsTileType(first, TileType::Object));
	CHECK(!IsTileType(second, TileType::Object));
	CHECK(Object::GetNumItems() == 1);
}

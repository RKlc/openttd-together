/*
 * This file is part of OpenTTD.
 * OpenTTD is free software; you can redistribute it and/or modify it under the terms of the GNU General Public License as published by the Free Software Foundation, version 2.
 * OpenTTD is distributed in the hope that it will be useful, but WITHOUT ANY WARRANTY; without even the implied warranty of MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.
 * See the GNU General Public License for more details. You should have received a copy of the GNU General Public License along with OpenTTD. If not, see <https://www.gnu.org/licenses/old-licenses/gpl-2.0>.
 */

/** @file vehicle_pictures.cpp Tests for the pictures of vehicles with a load for which their graphics set has none. */

#include "../stdafx.h"

#include "../3rdparty/catch2/catch.hpp"

#include "../cargotype.h"
#include "../engine_base.h"
#include "../newgrf.h"
#include "../newgrf_engine.h"
#include "../newgrf_spritegroup.h"
#include "../roadveh.h"

#include "../safeguards.h"

/** A road vehicle whose graphics set has pictures for passengers, for coal, and for a load that this game does not have. With any other load it has none. */
class PictureFixture {
protected:
	static constexpr SpriteID WITH_PASSENGERS = 1000;
	static constexpr SpriteID WITH_COAL = 2000;
	static constexpr SpriteID WITH_UNKNOWN = 3000;

	GRFFile grf{};
	Engine *engine = nullptr;
	RoadVehicle *vehicle = nullptr;
	DeterministicSpriteGroup *choice = nullptr;

	PictureFixture()
	{
		SetupCargoForClimate(LandscapeType::Temperate);
		ResetVehicleSpritesOfOtherLoads();

		this->grf.grf_version = 8;
		this->grf.cargo_list = {CT_PASSENGERS, CT_COAL, CargoLabel{"WXYZ"}};
		this->grf.cargo_map.fill(UINT8_MAX);
		this->grf.cargo_map[GetCargoTypeByLabel(CT_PASSENGERS)] = 0;
		this->grf.cargo_map[GetCargoTypeByLabel(CT_COAL)] = 1;

		this->choice = DeterministicSpriteGroup::Create();
		this->choice->var_scope = VarSpriteGroupScope::Self;
		this->choice->size = DeterministicSpriteGroupSize::DWord;
		DeterministicSpriteGroupAdjust &load = this->choice->adjusts.emplace_back();
		load.operation = DSGA_OP_ADD;
		load.type = DSGA_TYPE_NONE;
		load.variable = 0x47;
		load.and_mask = 0xFF;
		this->choice->ranges.push_back({ResultSpriteGroup::Create(WITH_PASSENGERS, 8), 0, 0});
		this->choice->ranges.push_back({ResultSpriteGroup::Create(WITH_COAL, 8), 1, 1});
		this->choice->ranges.push_back({ResultSpriteGroup::Create(WITH_UNKNOWN, 8), 2, 2});

		this->engine = Engine::Create(VehicleType::Road, 0);
		this->engine->grf_prop.SetGRFFile(&this->grf);
		this->engine->grf_prop.SetSpriteGroup(CargoGRFFileProps::SG_DEFAULT, this->choice);
		this->engine->info.cargo_type = GetCargoTypeByLabel(CT_PASSENGERS);
		this->engine->info.refit_mask = ALL_CARGOTYPES;

		this->vehicle = RoadVehicle::Create();
		this->vehicle->engine_type = this->engine->index;
	}

	~PictureFixture()
	{
		_vehicle_pool.CleanPool();
		_engine_pool.CleanPool();
		_spritegroup_pool.CleanPool();
		ResetVehicleSpritesOfOtherLoads();
	}

	/** Get the picture of the vehicle to the south-west with a load, or 0 if there is none. */
	SpriteID GetPicture(CargoLabel label, bool other_loads)
	{
		this->vehicle->cargo_type = GetCargoTypeByLabel(label);
		VehicleSpriteSeq seq;
		if (other_loads) {
			const bool found = GetCustomVehicleSpriteOfOtherLoad(this->vehicle, Direction::SW, EngineImageType::OnMap, &seq);
			CHECK(found == seq.IsValid());
		} else {
			GetCustomVehicleSprite(this->vehicle, Direction::SW, EngineImageType::OnMap, &seq);
		}
		return seq.IsValid() ? seq.seq[0].sprite - to_underlying(Direction::SW) : 0;
	}
};

TEST_CASE_METHOD(PictureFixture, "Vehicle pictures - a load that the set does not know has none of its own")
{
	CHECK(this->GetPicture(CT_PASSENGERS, false) == WITH_PASSENGERS);
	CHECK(this->GetPicture(CT_COAL, false) == WITH_COAL);
	CHECK(this->GetPicture(CT_IRON_ORE, false) == 0);
	CHECK(this->GetPicture(CT_MAIL, false) == 0);
}

TEST_CASE_METHOD(PictureFixture, "Vehicle pictures - without one of its own a vehicle looks as with the most similar load")
{
	CHECK(this->GetPicture(CT_IRON_ORE, true) == WITH_COAL);
	/* Nothing is like mail, so it is the load with which the vehicle is sold. */
	CHECK(this->GetPicture(CT_MAIL, true) == WITH_PASSENGERS);
	/* The second time the answer is known already. */
	CHECK(this->GetPicture(CT_IRON_ORE, true) == WITH_COAL);
}

TEST_CASE_METHOD(PictureFixture, "Vehicle pictures - a load that the vehicle can carry goes before a more similar one")
{
	this->engine->info.refit_mask = {GetCargoTypeByLabel(CT_PASSENGERS), GetCargoTypeByLabel(CT_IRON_ORE)};
	CHECK(this->GetPicture(CT_IRON_ORE, true) == WITH_PASSENGERS);
}

TEST_CASE_METHOD(PictureFixture, "Vehicle pictures - a load that only the set knows is better than the vehicle of another set")
{
	this->choice->ranges.erase(this->choice->ranges.begin(), this->choice->ranges.begin() + 2);
	CHECK(this->GetPicture(CT_COAL, false) == 0);
	CHECK(this->GetPicture(CT_COAL, true) == WITH_UNKNOWN);
}

TEST_CASE_METHOD(PictureFixture, "Vehicle pictures - where the set has none at all there is none")
{
	this->choice->ranges.clear();
	CHECK(this->GetPicture(CT_COAL, true) == 0);
	CHECK(this->GetPicture(CT_COAL, true) == 0);
}

TEST_CASE_METHOD(PictureFixture, "Vehicle pictures - other sets are asked anew")
{
	this->choice->ranges.clear();
	CHECK(this->GetPicture(CT_IRON_ORE, true) == 0);
	this->choice->ranges.push_back({ResultSpriteGroup::Create(WITH_UNKNOWN, 8), 1, 1});
	CHECK(this->GetPicture(CT_IRON_ORE, true) == 0); // It is known that there is none.
	ResetVehicleSpritesOfOtherLoads();
	CHECK(this->GetPicture(CT_IRON_ORE, true) == WITH_UNKNOWN);
}

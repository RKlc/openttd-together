/*
 * This file is part of OpenTTD.
 * OpenTTD is free software; you can redistribute it and/or modify it under the terms of the GNU General Public License as published by the Free Software Foundation, version 2.
 * OpenTTD is distributed in the hope that it will be useful, but WITHOUT ANY WARRANTY; without even the implied warranty of MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.
 * See the GNU General Public License for more details. You should have received a copy of the GNU General Public License along with OpenTTD. If not, see <https://www.gnu.org/licenses/old-licenses/gpl-2.0>.
 */

/** @file cargo_icons.cpp Tests for the pictures of the cargoes. */

#include "../stdafx.h"

#include "../3rdparty/catch2/catch.hpp"

#include "../cargo_icons.h"
#include "../cargotype.h"
#include "../core/backup_type.hpp"

#include "../table/strings.h"

#include <set>

#include "../safeguards.h"

TEST_CASE("Cargo icons - every cargo of the four lands has a picture of its own")
{
	const LandscapeType landscape = GENERATE(LandscapeType::Temperate, LandscapeType::Arctic, LandscapeType::Tropic, LandscapeType::Toyland);
	SetupCargoForClimate(landscape);
	std::set<CargoPicture> seen;
	uint count = 0;
	for (const CargoSpec *cs : CargoSpec::Iterate()) {
		const CargoPicture picture = GetCargoPicture(cs->Index());
		CAPTURE(to_underlying(landscape), cs->label.AsString(), to_underlying(picture));
		CHECK(picture < CargoPicture::End);
		CHECK(seen.insert(picture).second);
		const Colour ground = CARGO_PICTURE_GROUNDS[to_underlying(picture)], button = GetCargoColour(cs->Index());
		CHECK((ground.r == button.r && ground.g == button.g && ground.b == button.b));
		++count;
	}
	CHECK(count >= 10);
}

TEST_CASE("Cargo icons - livestock is a sheep, and what a set calls cattle is a cow")
{
	SetupCargoForClimate(LandscapeType::Temperate);
	const CargoType livestock = GetCargoTypeByLabel(CT_LIVESTOCK);
	REQUIRE(IsValidCargoType(livestock));
	CHECK(GetCargoPicture(livestock) == CargoPicture::Sheep);
	AutoRestoreBackup<StringID> name{CargoSpec::Get(livestock)->name, STR_CARGO_PLURAL_FOOD};
	CHECK(GetCargoPicture(livestock) == CargoPicture::Cattle);
}

TEST_CASE("Cargo icons - a cargo that nobody knows gets the picture of its kind")
{
	SetupCargoForClimate(LandscapeType::Temperate);
	CargoSpec *cs = CargoSpec::Get(GetCargoTypeByLabel(CT_COAL));
	AutoRestoreBackup<CargoLabel> label{cs->label, CargoLabel{"XYZ1"}};
	AutoRestoreBackup<CargoClasses> classes{cs->classes, CargoClasses{}};
	const auto picture_of = [cs](CargoClasses of) { cs->classes = of; return GetCargoPicture(cs->Index()); };
	CHECK(picture_of(CargoClass::Passengers) == CargoPicture::Passengers);
	CHECK(picture_of({CargoClass::Liquid, CargoClass::Hazardous}) == CargoPicture::Chemicals);
	CHECK(picture_of(CargoClass::Liquid) == CargoPicture::Barrels);
	CHECK(picture_of({CargoClass::Bulk, CargoClass::Covered}) == CargoPicture::Covered);
	CHECK(picture_of(CargoClass::Bulk) == CargoPicture::Heap);
	CHECK(picture_of(CargoClass::PieceGoods) == CargoPicture::Crate);
}

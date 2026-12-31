/*
 * This file is part of OpenTTD.
 * OpenTTD is free software; you can redistribute it and/or modify it under the terms of the GNU General Public License as published by the Free Software Foundation, version 2.
 * OpenTTD is distributed in the hope that it will be useful, but WITHOUT ANY WARRANTY; without even the implied warranty of MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.
 * See the GNU General Public License for more details. You should have received a copy of the GNU General Public License along with OpenTTD. If not, see <https://www.gnu.org/licenses/old-licenses/gpl-2.0>.
 */

/** @file industry_chain.cpp Test which industries the arcs of the industry chains connect. */

#include "../stdafx.h"

#include "../3rdparty/catch2/catch.hpp"

#include "../industry_chain.h"

#include "../safeguards.h"

static constexpr CargoType COAL = static_cast<CargoType>(1);
static constexpr CargoType STEEL = static_cast<CargoType>(2);
static constexpr CargoType MAIL = static_cast<CargoType>(3);

static constexpr IndustryType MINE = 0;
static constexpr IndustryType MILL = 1;
static constexpr IndustryType PLANT = 2;
static constexpr IndustryType BANK = 3;

static IndustryChainPlace MakePlace(uint16_t index, IndustryType type, int x, int y)
{
	IndustryChainPlace place{IndustryID(index), type, x, y};
	switch (type) {
		case MINE: place.produced.Set(COAL); break;
		case MILL: place.accepted.Set(COAL); place.produced.Set(STEEL); break;
		case PLANT: place.accepted.Set(COAL).Set(STEEL); break;
		case BANK: place.accepted.Set(MAIL); place.produced.Set(MAIL); break;
	}
	return place;
}

static CargoTypes FindCargoes(const std::vector<IndustryChainArc> &arcs, uint16_t from, uint16_t to)
{
	for (const IndustryChainArc &arc : arcs) {
		if (arc.from == IndustryID(from) && arc.to == IndustryID(to)) return arc.cargoes;
	}
	return {};
}

TEST_CASE("IndustryChain - every industry has an arc to and from the nearest one")
{
	/* The second mine is far away. Its coal goes to the plant, and the plant gets its coal from the first one. */
	const std::vector<IndustryChainPlace> places{MakePlace(0, MINE, 0, 0), MakePlace(1, MINE, 100, 0), MakePlace(2, MILL, 10, 0), MakePlace(3, PLANT, 30, 0)};
	const auto arcs = FindIndustryChainArcs(places, std::nullopt);
	CHECK(FindCargoes(arcs, 0, 2) == CargoTypes{}.Set(COAL));
	CHECK(FindCargoes(arcs, 1, 3) == CargoTypes{}.Set(COAL));
	CHECK(FindCargoes(arcs, 0, 3) == CargoTypes{}.Set(COAL));
	CHECK(FindCargoes(arcs, 2, 3) == CargoTypes{}.Set(STEEL));
	CHECK(arcs.size() == 4);
}

TEST_CASE("IndustryChain - an industry has no arc to itself, and nobody is left alone with one")
{
	CHECK(FindIndustryChainArcs({}, std::nullopt).empty());
	CHECK(FindIndustryChainArcs({MakePlace(0, BANK, 5, 5)}, std::nullopt).empty());
	const auto arcs = FindIndustryChainArcs({MakePlace(0, BANK, 5, 5), MakePlace(1, BANK, 9, 5)}, std::nullopt);
	CHECK(arcs.size() == 2);
	CHECK(FindCargoes(arcs, 0, 1).Test(MAIL));
	CHECK(FindCargoes(arcs, 1, 0).Test(MAIL));
}

TEST_CASE("IndustryChain - a linked window asks for the nearest one of each type")
{
	const std::vector<IndustryChainPlace> places{MakePlace(0, MINE, 0, 0), MakePlace(1, MILL, 10, 0), MakePlace(2, PLANT, 30, 0), MakePlace(3, PLANT, 90, 0), MakePlace(4, MILL, 60, 0)};
	auto arcs = FindIndustryChainArcs(places, IndustryChainLink{.type = MINE});
	CHECK(arcs.size() == 2);
	CHECK(FindCargoes(arcs, 0, 1).Test(COAL));
	CHECK(FindCargoes(arcs, 0, 2).Test(COAL));

	/* The plant that is farther away has an arc too, if each of them is to have one. */
	arcs = FindIndustryChainArcs(places, IndustryChainLink{.type = MINE, .from_others = true});
	CHECK(arcs.size() == 4);
	CHECK(FindCargoes(arcs, 0, 3).Test(COAL));

	/* Only who brings something, or only who gets something. */
	arcs = FindIndustryChainArcs(places, IndustryChainLink{.type = MILL, .customers = false});
	CHECK(arcs.size() == 2);
	CHECK(FindCargoes(arcs, 0, 1).Test(COAL));
	CHECK(FindCargoes(arcs, 0, 4).Test(COAL));
	arcs = FindIndustryChainArcs(places, IndustryChainLink{.type = MILL, .producers = false});
	CHECK(FindCargoes(arcs, 1, 2) == CargoTypes{}.Set(STEEL));
	CHECK(arcs.size() == 2);
}

TEST_CASE("IndustryChain - a linked window with a cargo shows only this cargo")
{
	const std::vector<IndustryChainPlace> places{MakePlace(0, MINE, 0, 0), MakePlace(1, MILL, 10, 0), MakePlace(2, PLANT, 30, 0)};
	const auto arcs = FindIndustryChainArcs(places, IndustryChainLink{.cargo = STEEL});
	CHECK(arcs.size() == 1);
	CHECK(FindCargoes(arcs, 1, 2) == CargoTypes{}.Set(STEEL));
}

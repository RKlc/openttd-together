/*
 * This file is part of OpenTTD.
 * OpenTTD is free software; you can redistribute it and/or modify it under the terms of the GNU General Public License as published by the Free Software Foundation, version 2.
 * OpenTTD is distributed in the hope that it will be useful, but WITHOUT ANY WARRANTY; without even the implied warranty of MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.
 * See the GNU General Public License for more details. You should have received a copy of the GNU General Public License along with OpenTTD. If not, see <https://www.gnu.org/licenses/gpl-2.0>.
 */

/** @file cargo_flow.cpp Tests for the cargo flow: its scale with two handles, what the plates on the arcs show, and where they have room. */

#include "../stdafx.h"

#include "../3rdparty/catch2/catch.hpp"

#include "../cargo_flow.h"
#include "../cargotype.h"
#include "../command_type.h"
#include "../core/random_func.hpp"
#include "../linkgraph/linkgraph.h"
#include "../linkgraph/linkgraph_gui.h"
#include "../map_func.h"
#include "../route_line.h"
#include "../station_base.h"
#include "../table/strings.h"
#include "../window_gui.h"
#include "../zoom_func.h"

#include "../safeguards.h"

/** Make a load that is so many percent of a capacity of 1000. */
static CargoLoad MakeLoad(uint8_t cargo, uint percent, uint capacity = 1000)
{
	return {static_cast<CargoType>(cargo), capacity, capacity * percent / 100 + (percent > 0 ? 1 : 0)};
}

TEST_CASE("Cargo flow - the steps of the scale are those of the original")
{
	for (uint capacity : {1U, 7U, 100U, 1000U, 123456U}) {
		uint before = 0;
		for (uint usage = 0; usage <= capacity * 3; usage += std::max(1U, capacity / 97)) {
			const CargoLoad load{static_cast<CargoType>(0), capacity, usage};
			const uint original = std::min(capacity * 2 + 1, usage) * CARGO_FLOW_STEPS / (capacity * 2 + 2);
			REQUIRE(load.GetStep() == original);
			REQUIRE(load.GetStep() >= before);
			REQUIRE(load.GetStep() < CARGO_FLOW_STEPS);
			before = load.GetStep();
		}
		if (capacity >= 5) CHECK(before == CARGO_FLOW_STEPS - 1); // Less than that has not enough whole numbers for all steps.
	}
	/* So much is never carried, but the numbers have room for it. */
	CHECK(CargoLoad{static_cast<CargoType>(0), UINT32_MAX, UINT32_MAX}.GetStep() == CARGO_FLOW_SATURATED_STEP);
	CHECK(CargoLoad{static_cast<CargoType>(0), 0, UINT32_MAX}.GetStep() < CARGO_FLOW_STEPS);
}

TEST_CASE("Cargo flow - the words say when nothing is carried, when the vehicles are full, and when there is too much")
{
	CHECK(GetCargoFlowWord(MakeLoad(0, 0)) == STR_CARGO_FLOW_UNUSED);
	CHECK(GetCargoFlowWord(MakeLoad(0, 5)) == STR_NULL);
	CHECK(GetCargoFlowWord(MakeLoad(0, 80)) == STR_NULL);
	CHECK(GetCargoFlowWord(MakeLoad(0, 90)) == STR_CARGO_FLOW_SATURATED);
	CHECK(GetCargoFlowWord({static_cast<CargoType>(0), 1000, 1000}) == STR_CARGO_FLOW_SATURATED);
	CHECK(GetCargoFlowWord(MakeLoad(0, 101)) == STR_CARGO_FLOW_OVERLOADED);
	CHECK(GetCargoFlowWord(MakeLoad(0, 500)) == STR_CARGO_FLOW_OVERLOADED);
}

TEST_CASE("Cargo flow - the handles go to the nearest border between two colours")
{
	const CargoFlowRange all;
	CHECK(all.Move(false, 5.4f) == CargoFlowRange{5, 11});
	CHECK(all.Move(false, 5.6f) == CargoFlowRange{6, 11});
	CHECK(all.Move(true, 5.6f) == CargoFlowRange{0, 5});
	CHECK(all.Move(false, -100.0f) == all);
	CHECK(all.Move(true, 100.0f) == all);
}

TEST_CASE("Cargo flow - one colour always stays between the handles")
{
	for (uint first = 0; first < CARGO_FLOW_STEPS; first++) {
		for (uint last = first; last < CARGO_FLOW_STEPS; last++) {
			for (float at = -3.0f; at < CARGO_FLOW_STEPS + 3.0f; at += 0.25f) {
				for (bool move_last : {false, true}) {
					const CargoFlowRange range = CargoFlowRange{first, last}.Move(move_last, at);
					REQUIRE(range.first <= range.last);
					REQUIRE(range.last < CARGO_FLOW_STEPS);
					REQUIRE((move_last ? range.first == first : range.last == last));
				}
			}
		}
	}
}

TEST_CASE("Cargo flow - a click takes the nearer handle, and beyond both the outer one")
{
	const CargoFlowRange range{5, 7}; // The handles stand at 5 and at 8.
	CHECK_FALSE(range.IsLastNearer(0.0f));
	CHECK_FALSE(range.IsLastNearer(6.0f));
	CHECK(range.IsLastNearer(7.0f));
	CHECK(range.IsLastNearer(12.0f));
	CHECK(range.Contains(5));
	CHECK(range.Contains(7));
	CHECK_FALSE(range.Contains(4));
	CHECK_FALSE(range.Contains(8));
	/* Both together at one end: the one that can still move is taken. */
	CHECK(CargoFlowRange{11, 11}.IsLastNearer(12.0f));
	CHECK_FALSE(CargoFlowRange{0, 0}.IsLastNearer(0.0f));
}

TEST_CASE("Cargo flow - up to three cargoes are all on the plate, of more the two fullest and a number")
{
	std::vector<CargoLoad> loads;
	for (uint8_t count = 1; count <= 9; count++) {
		loads.push_back(MakeLoad(count, count * 10));
		SortCargoLoads(loads);
		const CargoFlowPlateContent content = ChoosePlateContent(loads);
		INFO(static_cast<int>(count));
		CHECK(content.loads.size() == (count <= 3 ? count : 2));
		CHECK(content.loads.size() + content.more == count);
		CHECK(content.loads.front().cargo == static_cast<CargoType>(count));
	}
}

TEST_CASE("Cargo flow - of two that are equally full the larger amount comes first")
{
	std::vector<CargoLoad> loads{{static_cast<CargoType>(1), 99, 50}, {static_cast<CargoType>(2), 999, 500}, {static_cast<CargoType>(3), 99, 99}};
	SortCargoLoads(loads);
	CHECK(loads[0].cargo == static_cast<CargoType>(3));
	CHECK(loads[1].cargo == static_cast<CargoType>(2));
	CHECK(loads[2].cargo == static_cast<CargoType>(1));
}

TEST_CASE("Cargo flow - a cargo that could be carried but is not is only on a plate where nothing is carried")
{
	const CargoFlowPlateContent some = ChoosePlateContent({MakeLoad(1, 40), MakeLoad(2, 0), MakeLoad(3, 0), MakeLoad(4, 0)});
	REQUIRE(some.loads.size() == 1);
	CHECK(some.loads[0].cargo == static_cast<CargoType>(1));
	CHECK(some.more == 0);

	const CargoFlowPlateContent nothing = ChoosePlateContent({MakeLoad(1, 0), MakeLoad(2, 0)});
	CHECK(nothing.loads.size() == 2);
	CHECK(ChoosePlateContent({}).loads.empty());
}

TEST_CASE("Cargo flow - what goes both ways is on the plate once, as full as in the fuller direction")
{
	const std::vector<CargoLoad> merged = MergeCargoLoads({MakeLoad(1, 20), MakeLoad(2, 90)}, {MakeLoad(1, 70), MakeLoad(2, 10), MakeLoad(3, 80)});
	REQUIRE(merged.size() == 3);
	CHECK(merged[0] == MakeLoad(2, 90));
	CHECK(merged[1] == MakeLoad(3, 80));
	CHECK(merged[2] == MakeLoad(1, 70));
	CHECK(MergeCargoLoads({}, {}).empty());
}

TEST_CASE("Cargo flow - the grid finds what is at a place, as looking at everything would")
{
	Randomizer random;
	random.SetSeed(4711);
	auto place = [&]() {
		const int x = static_cast<int>(random.Next(3000)) - 1500;
		const int y = static_cast<int>(random.Next(3000)) - 1500;
		return Rect{x, y, x + static_cast<int>(random.Next(300)), y + static_cast<int>(random.Next(60))};
	};
	PlaceGrid grid;
	std::vector<Rect> places;
	uint taken = 0;
	for (uint i = 0; i < 400; i++) {
		const Rect r = place();
		const bool is_taken = std::ranges::any_of(places, [&](const Rect &o) { return o.left <= r.right && o.right >= r.left && o.top <= r.bottom && o.bottom >= r.top; });
		REQUIRE(grid.IsTaken(r) == is_taken);
		if (is_taken) taken++;
		if (i % 4 == 0) {
			grid.Add(r);
			places.push_back(r);
		}
	}
	CHECK(taken > 20);
	CHECK(taken < 380);
}

TEST_CASE("Cargo flow - an arc from the left to the right goes up, and one point of it is the same as in the whole line")
{
	const Point from{4000, 9000};
	const Point to = GENERATE(Point{9000, 9000}, Point{5000, 4000}, Point{5000, 14000}, Point{60000, 9100});
	for (ZoomLevel zoom : {ZoomLevel::Min, ZoomLevel::Normal, ZoomLevel::Max}) {
		const float scale = static_cast<float>(ScaleByZoom(1, zoom));
		const RoutePoint middle = GetRouteArcPoint(from, to, zoom, 1.5f, 0.5f);
		CHECK(middle.y < (from.y + to.y) / 2.0f / scale);
		const std::vector<RoutePoint> line = GetRouteArc(from, to, zoom, 1.5f);
		const size_t i = line.size() / 3;
		const RoutePoint one = GetRouteArcPoint(from, to, zoom, 1.5f, static_cast<float>(i) / (line.size() - 1));
		CHECK(std::abs(one.x - line[i].x) < 0.01f);
		CHECK(std::abs(one.y - line[i].y) < 0.01f);
		/* It is higher than the way of a vehicle. */
		CHECK(GetRouteArcPoint(from, to, zoom, 1.0f, 0.5f).y > middle.y);
	}
}

TEST_CASE("Cargo flow - every change of the links has a number of its own")
{
	SetupCargoForClimate(LandscapeType::Temperate);
	AllocateMap(64, 64);
	const CargoType cargo = GetCargoTypeByLabel(CT_PASSENGERS);
	LinkGraph *graph = LinkGraph::Create(cargo);

	auto build = [&](uint x) {
		Station *st = Station::Create(TileXY(x, 20));
		st->owner = OWNER_BEGIN;
		st->rect.BeforeAddTile(st->xy, StationRect::ADD_FORCE);
		st->goods[cargo].link_graph = graph->index;
		st->goods[cargo].node = graph->AddNode(st);
		return st->goods[cargo].node;
	};
	const NodeID a = build(10), b = build(20);
	graph->UpdateEdge(a, b, 100, 50, 10, {EdgeUpdateMode::Increase, EdgeUpdateMode::Unrestricted});

	/* A view of the whole map. */
	ViewportData view{};
	view.zoom = ZoomLevel::DrawMap;
	view.virtual_left = view.virtual_top = -100000;
	view.virtual_width = view.virtual_height = 200000;
	WindowDesc desc{__FILE__, __LINE__, WindowPosition::Manual, nullptr, 0, 0, WindowClass::None, WindowClass::None, {}, {}};
	struct MapWindow : Window {
		MapWindow(WindowDesc &desc) : Window(desc) {}
	};
	MapWindow window(desc);
	window.viewport = &view;

	CargoTypes all{};
	all.Set(cargo);
	CompanyMask companies{};
	companies.Set(OWNER_BEGIN);
	LinkGraphOverlay overlay(&window, 0, all, companies, 1);
	std::vector<uint64_t> numbers;
	auto rebuild = [&](bool incremental) {
		overlay.RebuildCache(incremental);
		numbers.push_back(overlay.GetRebuildCounter());
	};

	rebuild(false);
	CHECK(overlay.GetStations().size() == 2);
	CHECK(overlay.GetLinks().size() == 1);

	/* Nothing is new while the map is scrolled. */
	overlay.RebuildCache(true);
	CHECK(overlay.GetRebuildCounter() == numbers.back());

	/* A new station is found while it is scrolled, and then the player chooses other cargoes. */
	build(30);
	rebuild(true);
	CHECK(overlay.GetStations().size() == 3);
	rebuild(false);

	/* The same in a second window, which has links of its own. */
	LinkGraphOverlay other(&window, 0, all, companies, 1);
	other.RebuildCache(false);
	numbers.push_back(other.GetRebuildCounter());
	build(40);
	rebuild(true);
	other.RebuildCache(false);
	numbers.push_back(other.GetRebuildCounter());

	std::ranges::sort(numbers);
	CHECK(std::ranges::adjacent_find(numbers) == numbers.end());
	window.viewport = nullptr;
	window.window_class = WindowClass::Invalid;
}

/*
 * This file is part of OpenTTD.
 * OpenTTD is free software; you can redistribute it and/or modify it under the terms of the GNU General Public License as published by the Free Software Foundation, version 2.
 * OpenTTD is distributed in the hope that it will be useful, but WITHOUT ANY WARRANTY; without even the implied warranty of MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.
 * See the GNU General Public License for more details. You should have received a copy of the GNU General Public License along with OpenTTD. If not, see <https://www.gnu.org/licenses/old-licenses/gpl-2.0>.
 */

/** @file depot_plan.cpp Tests of where a train depot goes when a player clicks on a tile, and of the order that builds it. */

#include "../stdafx.h"

#include "../3rdparty/catch2/catch.hpp"

#include "../blueprint.h"
#include "../blueprint_cmd.h"
#include "../command_func.h"
#include "../company_base.h"
#include "../company_func.h"
#include "../core/backup_type.hpp"
#include "../core/random_func.hpp"
#include "../depot_base.h"
#include "../depot_design.h"
#include "../depot_plan.h"
#include "../landscape_cmd.h"
#include "../map_func.h"
#include "../network/network.h"
#include "../newgrf_newsignals.h"
#include "../rail.h"
#include "../rail_cmd.h"
#include "../rail_map.h"
#include "../settings_type.h"
#include "../signal_func.h"
#include "../town.h"
#include "../town_kdtree.h"

#include "table/strings.h"

#include "../safeguards.h"

extern void AfterLoadCompanyStats();

namespace {

static constexpr Point MIDDLE{8, 8}, AT_NE{0, 8}, AT_SE{8, 15}, AT_SW{15, 8}, AT_NW{8, 0}; ///< Points on a tile.

/** A flat map with a company that has two kinds of track. */
class DepotPlanFixture {
	AutoRestoreBackup<bool> headless{_network_dedicated, true};
	AutoRestoreBackup<CompanyID> current{_current_company, AutoRestoreBackupNoNewValueTag{}};
	AutoRestoreBackup<CompanyID> local{_local_company, AutoRestoreBackupNoNewValueTag{}};
	AutoRestoreBackup<bool> drive_through{_settings_game.vehicle.drive_through_train_depot, true};
	AutoRestoreBackup<bool> always_stop{_settings_game.vehicle.train_no_depot_temporary_stop, false};
	AutoRestoreBackup<uint16_t> styles{_enabled_new_signal_styles_mask, 1};

public:
	RailDepotChoice choice{RAILTYPE_RAIL, DiagDirection::NE, DepotDesign::Shed, false};

	DepotPlanFixture()
	{
		AllocateMap(64, 64);
		for (TileIndex tile(0); tile < Map::Size(); ++tile) SetTileHeight(tile, 1);
		if (GetRailTypeInfo(RAILTYPE_RAIL)->label.Empty()) ResetRailTypes();
		ClearBlueprintUndoStack();
		Company *company = Company::Create();
		_current_company = _local_company = company->index;
		company->money = 100000000;
		company->clear_limit = 10000 << 16;
		company->avail_railtypes.Set(RAILTYPE_RAIL).Set(RAILTYPE_ELECTRIC);
		Town::Create(TileXY(50, 50));
		RebuildTownKdtree();
	}

	~DepotPlanFixture()
	{
		UpdateSignalsInBuffer();
		ClearBlueprintUndoStack();
		_depot_pool.CleanPool();
		_town_pool.CleanPool();
		_company_pool.CleanPool();
		RebuildTownKdtree();
		DeallocateMap();
	}

	void Rail(uint x, uint y, Track track, RailType railtype = RAILTYPE_RAIL)
	{
		REQUIRE(Command<Commands::BuildRail>::Do(DoCommandFlag::Execute, TileXY(x, y), railtype, track, BuildRailTrackFlags::None).Succeeded());
	}

	/** A straight line of track along the X axis. */
	void Line(uint x0, uint x1, uint y, RailType railtype = RAILTYPE_RAIL)
	{
		for (uint x = x0; x <= x1; x++) this->Rail(x, y, TRACK_X, railtype);
	}

	RailDepotPlan Plan(uint x, uint y, Point position = MIDDLE) { return PlanRailDepot(TileXY(x, y), position, this->choice); }

	static CommandCost Build(const RailDepotPlan &plan, DoCommandFlags flags = DoCommandFlag::Execute)
	{
		return Command<Commands::BuildRailDepot>::Do(flags, plan.tile, plan.railtype, plan.dir, plan.design, plan.flags);
	}
};

} // namespace

TEST_CASE_METHOD(DepotPlanFixture, "Train depot - on open land as chosen")
{
	for (DiagDirection dir : EnumRange(DiagDirection::End)) {
		this->choice.dir = dir;
		const RailDepotPlan plan = this->Plan(10, 10, AT_SE);
		CHECK(plan.possible);
		CHECK(plan.dir == dir);
		CHECK(plan.railtype == RAILTYPE_RAIL);
		CHECK(plan.design == DepotDesign::Shed);
		CHECK(plan.flags == BuildRailDepotFlags::None);
	}
}

TEST_CASE_METHOD(DepotPlanFixture, "Train depot - beside a track the gate turns to it")
{
	this->Line(5, 15, 9, RAILTYPE_ELECTRIC);

	const RailDepotPlan plan = this->Plan(10, 10, AT_SE);
	CHECK(plan.possible);
	CHECK(plan.dir == DiagDirection::NW);
	CHECK(plan.railtype == RAILTYPE_ELECTRIC);

	/* Of two tracks the one on the side of the mouse, whatever direction is chosen. */
	this->Line(5, 15, 11);
	for (DiagDirection dir : EnumRange(DiagDirection::End)) {
		this->choice.dir = dir;
		CHECK(this->Plan(10, 10, AT_NW).dir == DiagDirection::NW);
		CHECK(this->Plan(10, 10, AT_NW).railtype == RAILTYPE_ELECTRIC);
		CHECK(this->Plan(10, 10, AT_SE).dir == DiagDirection::SE);
		CHECK(this->Plan(10, 10, AT_SE).railtype == RAILTYPE_RAIL);
	}
	this->choice.dir = DiagDirection::NE;

	/* With Ctrl nothing is changed. */
	this->choice.exactly = true;
	const RailDepotPlan exact = this->Plan(10, 10, AT_SE);
	CHECK(exact.possible);
	CHECK(exact.dir == DiagDirection::NE);
	CHECK(exact.railtype == RAILTYPE_RAIL);
}

TEST_CASE_METHOD(DepotPlanFixture, "Train depot - at the end of a track it takes the place of the last piece")
{
	this->Line(5, 10, 10);

	const RailDepotPlan plan = this->Plan(10, 10, AT_SW);
	CHECK(plan.possible);
	CHECK(plan.dir == DiagDirection::NE);
	CHECK(plan.flags == BuildRailDepotFlags::ReplaceTrack);
	REQUIRE(Build(plan).Succeeded());
	REQUIRE(IsRailDepotTile(TileXY(10, 10)));
	CHECK(GetRailDepotDirection(TileXY(10, 10)) == DiagDirection::NE);
	CHECK(Depot::GetByTile(TileXY(10, 10))->design == DepotDesign::Shed);
	CHECK(IsPlainRailTile(TileXY(9, 10)));

	/* Without the flag the track stays, as for scripts and copied blueprints. */
	const CommandCost refused = Command<Commands::BuildRailDepot>::Do(DoCommandFlag::Auto, TileXY(5, 10), RAILTYPE_RAIL, DiagDirection::SW, DepotDesign::Track, BuildRailDepotFlags::None);
	CHECK(refused.Failed());
	CHECK(refused.GetErrorMessage() == STR_ERROR_MUST_REMOVE_RAILROAD_TRACK);
}

TEST_CASE_METHOD(DepotPlanFixture, "Train depot - in the middle of a track two of them stand back to back")
{
	this->Line(5, 15, 10);

	for (auto [position, second, dir] : {std::tuple{AT_SW, TileXY(11, 10), DiagDirection::NE}, std::tuple{AT_NE, TileXY(9, 10), DiagDirection::SW}}) {
		const RailDepotPlan plan = this->Plan(10, 10, position);
		CHECK(plan.possible);
		CHECK(plan.flags == BuildRailDepotFlags::All);
		CHECK(plan.dir == dir);
		CHECK(plan.GetSecondTile() == second);
	}

	const RailDepotPlan plan = this->Plan(10, 10, AT_SW);
	const CommandCost tried = Build(plan, DoCommandFlag::Auto);
	const uint before = Company::Get(_current_company)->infrastructure.rail[RAILTYPE_RAIL];
	const CommandCost built = Build(plan, {DoCommandFlag::Auto, DoCommandFlag::Execute});
	REQUIRE(built.Succeeded());
	CHECK(tried.GetCost() == built.GetCost());
	CHECK(Company::Get(_current_company)->infrastructure.rail[RAILTYPE_RAIL] == before);
	CHECK(GetRailDepotDirection(TileXY(10, 10)) == DiagDirection::NE);
	CHECK(GetRailDepotDirection(TileXY(11, 10)) == DiagDirection::SW);

	/* If one of the two cannot be built, there is none. */
	this->Rail(7, 10, TRACK_Y);
	const RailDepotPlan other_side = this->Plan(6, 10, AT_SW);
	CHECK(other_side.possible);
	CHECK(other_side.GetSecondTile() == TileXY(5, 10));
	const RailDepotPlan forced{TileXY(6, 10), RAILTYPE_RAIL, DiagDirection::NE, DepotDesign::Hall, BuildRailDepotFlags::Through};
	CHECK(Build(forced, {DoCommandFlag::Auto, DoCommandFlag::Execute}).Failed());
	CHECK(IsPlainRailTile(TileXY(6, 10)));
	CHECK(IsPlainRailTile(TileXY(7, 10)));

	/* In a world where trains do not drive through depots, two of them would only cut the line. A single one still replaces the track, if the player wants exactly that. */
	const RailDepotPlan through = this->Plan(13, 10, AT_SW);
	CHECK(through.possible);
	SECTION("Not allowed at all") { _settings_game.vehicle.drive_through_train_depot = false; }
	SECTION("Every train stops in a depot") { _settings_game.vehicle.train_no_depot_temporary_stop = true; }
	RailDepotPlan cut = this->Plan(13, 10, AT_SW);
	CHECK_FALSE(cut.possible);
	cut.possible = true;
	CHECK(cut == through);
	this->choice.exactly = true;
	CHECK(this->Plan(13, 10, AT_SW).possible);
}

TEST_CASE_METHOD(DepotPlanFixture, "Train depot - both or none, also when a company has cleared too much at once")
{
	this->Line(5, 15, 10);
	const RailDepotPlan plan = this->Plan(10, 10, AT_SW);
	Company *company = Company::Get(_current_company);
	company->clear_limit = 1 << 16;
	for (DoCommandFlags flags : {DoCommandFlags{DoCommandFlag::Auto}, DoCommandFlags{DoCommandFlag::Auto, DoCommandFlag::Execute}}) {
		const CommandCost refused = Build(plan, flags);
		CHECK(refused.Failed());
		CHECK(refused.GetErrorMessage() == STR_ERROR_CLEARING_LIMIT_REACHED);
	}
	CHECK(IsPlainRailTile(TileXY(10, 10)));
	CHECK(IsPlainRailTile(TileXY(11, 10)));

	company->clear_limit = 2 << 16;
	CHECK(Build(plan, {DoCommandFlag::Auto, DoCommandFlag::Execute}).Succeeded());
	CHECK(company->clear_limit == 0);
}

TEST_CASE_METHOD(DepotPlanFixture, "Train depot - the signals on both sides learn that the track is gone")
{
	this->Line(5, 15, 10);
	for (uint x : {8, 12}) {
		REQUIRE(CmdBuildSingleSignal(DoCommandFlag::Execute, TileXY(x, 10), TRACK_X, SignalType::Block, SignalVariant::Electric, 0, 1, BuildSignalFlags::None, {}, 0, SignalOnTrack(TRACK_X)).Succeeded());
	}
	UpdateSignalsInBuffer();

	/* As if there was a train between the two signals. */
	for (uint x : {8, 12}) SetSignalStates(TileXY(x, 10), 0);
	this->choice.exactly = true;
	REQUIRE(this->choice.dir == DiagDirection::NE);
	REQUIRE(Build(this->Plan(10, 10)).Succeeded());
	UpdateSignalsInBuffer();
	CHECK(GetSignalStateByTrackdir(TileXY(8, 10), TRACKDIR_X_SW) == SignalState::Green); // To the gate.
	CHECK(GetSignalStateByTrackdir(TileXY(12, 10), TRACKDIR_X_NE) == SignalState::Green); // To the back of the building.
}

TEST_CASE_METHOD(DepotPlanFixture, "Train depot - junctions, curves and other tiles")
{
	this->Line(5, 15, 10);
	this->Rail(10, 10, TRACK_Y);
	this->Rail(10, 9, TRACK_Y);
	const RailDepotPlan junction = this->Plan(10, 10);
	CHECK_FALSE(junction.possible);
	CHECK(junction.flags == BuildRailDepotFlags::None);

	/* A piece that lies alone keeps its axis. */
	this->Rail(30, 30, TRACK_Y);
	const RailDepotPlan alone = this->Plan(30, 30, AT_NW);
	CHECK(alone.possible);
	CHECK(alone.dir == DiagDirection::NW);
	this->choice.dir = DiagDirection::SE;
	CHECK(this->Plan(30, 30, AT_NW).dir == DiagDirection::SE);

	/* Beyond the edge of the map there is no place for the second one. */
	CHECK(Command<Commands::BuildRailDepot>::Do({}, TileXY(0, 20), RAILTYPE_RAIL, DiagDirection::SW, DepotDesign::Shed, BuildRailDepotFlags::Through).Failed());

	/* Values that no player sends. */
	CHECK(Command<Commands::BuildRailDepot>::Do({}, TileXY(20, 20), RAILTYPE_RAIL, DiagDirection::SW, DepotDesign::End, BuildRailDepotFlags::None).Failed());
	CHECK(Command<Commands::BuildRailDepot>::Do({}, TileXY(20, 20), RAILTYPE_RAIL, DiagDirection::SW, DepotDesign::Shed, static_cast<BuildRailDepotFlags>(4)).Failed());
}

TEST_CASE_METHOD(DepotPlanFixture, "Train depot - another building and another gate for one that stands there")
{
	this->Line(5, 15, 9);
	this->Line(5, 15, 11);
	const TileIndex tile = TileXY(10, 10);
	REQUIRE(Build(this->Plan(10, 10, AT_SE)).Succeeded());
	const DepotID id = GetDepotIndex(tile);
	REQUIRE(GetRailDepotDirection(tile) == DiagDirection::SE);
	/* Only the building changes, and the gate stays where it is. */
	this->choice.design = DepotDesign::Grey;
	const RailDepotPlan plan = this->Plan(10, 10, AT_NW);
	CHECK(plan.dir == DiagDirection::SE);
	CHECK(Build(plan).Succeeded());
	CHECK(Depot::GetByTile(tile)->design == DepotDesign::Grey);
	CHECK(GetDepotIndex(tile) == id);

	/* With Ctrl it is turned as chosen. */
	this->choice.dir = DiagDirection::NW;
	this->choice.exactly = true;
	REQUIRE(Build(this->Plan(10, 10)).Succeeded());
	CHECK(GetRailDepotDirection(tile) == DiagDirection::NW);
	CHECK(GetDepotIndex(tile) == id);

	/* It keeps its building on another track. */
	REQUIRE(Command<Commands::ConvertRail>::Do(DoCommandFlag::Execute, tile, tile, RAILTYPE_ELECTRIC, false).Succeeded());
	CHECK(GetRailType(tile) == RAILTYPE_ELECTRIC);
	CHECK(Depot::GetByTile(tile)->design == DepotDesign::Grey);
}

TEST_CASE_METHOD(DepotPlanFixture, "Train depot - undo brings back the track")
{
	this->Line(5, 15, 10, RAILTYPE_ELECTRIC);
	REQUIRE(Build(this->Plan(10, 10, AT_SW)).Succeeded());

	BlueprintUndoData undo;
	undo.built.width = 2;
	undo.built.height = 1;
	undo.built.rail_depots.push_back({{0, 0}, DiagDirection::NE, RAILTYPE_ELECTRIC, DepotDesign::Track, TRACK_BIT_X, RAILTYPE_ELECTRIC});
	undo.built.rail_depots.push_back({{1, 0}, DiagDirection::SW, RAILTYPE_ELECTRIC, DepotDesign::Track, TRACK_BIT_X, RAILTYPE_ELECTRIC});
	std::vector<uint8_t> bytes;
	undo.Serialise(BufferSerialisationRef(bytes));
	DeserialisationBuffer reader(bytes.data(), bytes.size());
	BlueprintUndoData decoded;
	REQUIRE(decoded.Deserialise(reader, {}));
	REQUIRE(Command<Commands::UndoBlueprintPaste>::Do(DoCommandFlag::Execute, TileXY(10, 10), decoded).Succeeded());
	for (uint x : {10, 11}) {
		REQUIRE(IsPlainRailTile(TileXY(x, 10)));
		CHECK(GetTrackBits(TileXY(x, 10)) == TRACK_BIT_X);
		CHECK(GetRailType(TileXY(x, 10)) == RAILTYPE_ELECTRIC);
	}
}

TEST_CASE("Blueprint - the building of a train depot is copied")
{
	Blueprint bp;
	bp.width = 3;
	bp.height = 1;
	bp.rail_depots.push_back({{0, 0}, DiagDirection::NE, RAILTYPE_RAIL});
	for (const bool with_design : {false, true}) {
		if (with_design) bp.rail_depots.push_back({{2, 0}, DiagDirection::SW, RAILTYPE_RAIL, DepotDesign::Hall});
		std::vector<uint8_t> bytes;
		SerialiseBlueprint(BufferSerialisationRef(bytes), bp);
		DeserialisationBuffer prefix(bytes.data(), bytes.size());
		uint16_t marker = 0;
		prefix.Recv_generic(marker);
		CHECK(marker == UINT16_MAX - (with_design ? 8 : 5));
		DeserialisationBuffer reader(bytes.data(), bytes.size());
		Blueprint decoded;
		REQUIRE(DeserialiseBlueprint(reader, decoded, {}));
		REQUIRE(decoded.rail_depots.size() == bp.rail_depots.size());
		CHECK(decoded.rail_depots.front().design == DepotDesign::Track);
		if (with_design) CHECK(decoded.rail_depots.back().design == DepotDesign::Hall);

		/* A file that was changed by hand must not bring a number that there is no building for. */
		if (with_design) {
			bytes[bytes.size() - 3] = to_underlying(DepotDesign::End);
			DeserialisationBuffer bad(bytes.data(), bytes.size());
			CHECK_FALSE(DeserialiseBlueprint(bad, decoded, {}));
		}
	}
}

TEST_CASE_METHOD(DepotPlanFixture, "Train depot - whatever is planned as possible is built, at the price that was tried")
{
	Randomizer random;
	random.SetSeed(53);
	auto number = [&](uint limit) { return random.Next(limit); };

	uint built = 0, through = 0, replaced = 0;
	for (uint round = 0; round < 3000; round++) {
		UpdateSignalsInBuffer(); // As after every order in the game.
		const TileIndex tile = TileXY(20 + number(7), 20 + number(7));
		if (number(4) == 0) {
			const bool along_x = number(2) == 0;
			Command<Commands::BuildRailLong>::Do({DoCommandFlag::Auto, DoCommandFlag::Execute}, TileAddXY(tile, along_x ? 4 : 0, along_x ? 0 : 4), tile, RAILTYPE_RAIL, along_x ? TRACK_X : TRACK_Y, BuildRailTrackFlags::None, false);
			continue;
		}
		if (number(4) == 0) {
			Command<Commands::BuildRail>::Do({DoCommandFlag::Auto, DoCommandFlag::Execute}, tile, number(4) == 0 ? RAILTYPE_ELECTRIC : RAILTYPE_RAIL, static_cast<Track>(number(TRACK_END)), BuildRailTrackFlags::None);
			continue;
		}
		if (number(3) == 0) {
			Command<Commands::LandscapeClear>::Do(DoCommandFlag::Execute, tile);
			continue;
		}
		this->choice = {number(2) == 0 ? RAILTYPE_RAIL : RAILTYPE_ELECTRIC, static_cast<DiagDirection>(number(4)), static_cast<DepotDesign>(1 + number(4)), number(4) == 0};
		const RailDepotPlan plan = PlanRailDepot(tile, {static_cast<int>(number(16)), static_cast<int>(number(16))}, this->choice);
		CHECK(plan.tile == tile);
		const CommandCost tried = Build(plan, DoCommandFlag::Auto);
		CHECK(tried.Succeeded() == plan.possible);
		if (!plan.possible) continue;

		const size_t depots = Depot::GetNumItems();
		const bool was_depot = IsRailDepotTile(tile);
		const CommandCost cost = Build(plan, {DoCommandFlag::Auto, DoCommandFlag::Execute});
		REQUIRE(cost.Succeeded());
		REQUIRE(cost.GetCost() == tried.GetCost());
		REQUIRE(IsRailDepotTile(tile));
		REQUIRE(GetRailDepotDirection(tile) == plan.dir);
		REQUIRE(GetRailType(tile) == plan.railtype);
		REQUIRE(Depot::GetByTile(tile)->design == plan.design);
		const TileIndex second = plan.GetSecondTile();
		REQUIRE(Depot::GetNumItems() == depots + (was_depot ? 0 : 1) + (second != INVALID_TILE ? 1 : 0));
		if (second != INVALID_TILE) {
			REQUIRE(IsRailDepotTile(second));
			REQUIRE(GetRailDepotDirection(second) == ReverseDiagDir(plan.dir));
			through++;
		}
		if (HasFlag(plan.flags, BuildRailDepotFlags::ReplaceTrack)) replaced++;
		built++;
	}
	CHECK(built > 200);
	CHECK(through > 5);
	CHECK(replaced > 50);

	/* The company's count of its track is still right. */
	const auto counted = Company::Get(_current_company)->infrastructure.rail;
	AfterLoadCompanyStats();
	CHECK(counted == Company::Get(_current_company)->infrastructure.rail);
}

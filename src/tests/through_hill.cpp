/*
 * This file is part of OpenTTD.
 * OpenTTD is free software; you can redistribute it and/or modify it under the terms of the GNU General Public License as published by the Free Software Foundation, version 2.
 * OpenTTD is distributed in the hope that it will be useful, but WITHOUT ANY WARRANTY; without even the implied warranty of MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.
 * See the GNU General Public License for more details. You should have received a copy of the GNU General Public License along with OpenTTD. If not, see <https://www.gnu.org/licenses/old-licenses/gpl-2.0>.
 */

/** @file through_hill.cpp Tests of a line that goes from the land into the opened ground. */

#include "../stdafx.h"

#include "../3rdparty/catch2/catch.hpp"

#include "../blueprint.h"
#include "../blueprint_cmd.h"
#include "../command_func.h"
#include "../company_base.h"
#include "../company_func.h"
#include "../core/backup_type.hpp"
#include "../depot_base.h"
#include "../landscape.h"
#include "../landscape_cmd.h"
#include "../map_func.h"
#include "../network/network.h"
#include "../newgrf_object.h"
#include "../window_type.h"
#include "../object.h"
#include "../object_base.h"
#include "../object_cmd.h"
#include "../rail.h"
#include "../rail_cmd.h"
#include "../rail_map.h"
#include "../road.h"
#include "../road_cmd.h"
#include "../road_map.h"
#include "../settings_type.h"
#include "../slope_func.h"
#include "../station_base.h"
#include "../station_func.h"
#include "../station_kdtree.h"
#include "../table/strings.h"
#include "../terraform_cmd.h"
#include "../through_hill.h"
#include "../town.h"
#include "../town_kdtree.h"
#include "../tunnelbridge_cmd.h"
#include "../underground_rail.h"
#include "../underground_road.h"
#include "undo_price.h"

#include "../safeguards.h"

/** A hill with a slope at both of its ends, and a line that goes through it. */
class ThroughHillFixture {
protected:
	AutoRestoreBackup<bool> headless{_network_dedicated, true};
	AutoRestoreBackup<bool> view{_underground_rail_view, false};
	AutoRestoreBackup<CompanyID> current{_current_company, OWNER_NONE};
	AutoRestoreBackup<CompanyID> local{_local_company, OWNER_NONE};
	AutoRestoreBackup<Money> rail_price{_price[Price::BuildRail], Money{70}};
	AutoRestoreBackup<Money> road_price{_price[Price::BuildRoad], Money{80}};
	AutoRestoreBackup<Money> tunnel_price{_price[Price::BuildTunnel], Money{500}};
	AutoRestoreBackup<Money> land_price{_price[Price::Terraform], Money{900}};
	AutoRestoreBackup<uint8_t> height_limit{_settings_game.construction.map_height_limit, 30};
	AutoRestoreBackup<bool> foundations{_settings_game.construction.build_on_slopes, true};
	AutoRestoreBackup<bool> autoslope{_settings_game.construction.autoslope, true};
	Axis axis = Axis::X;
	bool road = false;

	static constexpr int FIRST = 20, LAST = 25; ///< The squares of the hill along the line. The line begins at 16 and ends at 29.

	ThroughHillFixture()
	{
		AllocateMap(64, 64);
		if (GetRailTypeInfo(RAILTYPE_RAIL)->label.Empty()) ResetRailTypes();
		if (GetRoadTypeInfo(ROADTYPE_ROAD)->label.Empty()) ResetRoadTypes();
		if (ObjectSpec::Count() == 0) ResetObjects();
		ClearBlueprintUndoStack();
		Company *company = Company::Create();
		company->money = 10000000;
		company->clear_limit = company->terraform_limit = UINT32_MAX;
		company->avail_railtypes.Set(RAILTYPE_RAIL);
		company->avail_roadtypes = {ROADTYPE_ROAD, ROADTYPE_TRAM};
		_current_company = _local_company = company->index;
		Town::Create(TileXY(50, 50));
		RebuildStationKdtree();
		RebuildTownKdtree();
	}

	~ThroughHillFixture()
	{
		ClearBlueprintUndoStack();
		_buried_tracks.clear();
		_buried_roads.clear();
		_unfinished_portals.clear();
		_unfinished_road_portals.clear();
		_underground_corners.clear();
		_depot_pool.CleanPool();
		_object_pool.CleanPool();
		_town_pool.CleanPool();
		_company_pool.CleanPool();
		RebuildStationKdtree();
		RebuildTownKdtree();
		DeallocateMap();
	}

	/** A place beside or on the line. Of a square it is the northern corner. */
	TileIndex At(int along, int across = 0) const
	{
		return this->axis == Axis::X ? TileXY(along, 30 + across) : TileXY(30 + across, along);
	}

	void RaiseHill(int first = FIRST, int last = LAST) const
	{
		for (int along = first + 1; along <= last; along++) {
			for (int across = -2; across <= 3; across++) SetTileHeight(this->At(along, across), 1);
		}
	}

	WayThroughHillTool Tool() const { return {this->road, this->road ? static_cast<uint8_t>(ROADTYPE_ROAD) : static_cast<uint8_t>(RAILTYPE_RAIL), 0, TileXY(1, 1), TileXY(62, 62)}; }

	CommandCost Drag(DoCommandFlags flags, int from, int to) const
	{
		const auto tool = this->Tool();
		return Command<Commands::BuildWayThroughHill>::Do(DoCommandFlags{flags}.Set(DoCommandFlag::Auto), this->At(to), this->At(from), tool.road, tool.type, tool.level, tool.open_from, tool.open_to);
	}

	bool IsMouth(int along) const { return this->road ? _unfinished_road_portals.contains(this->At(along)) : _unfinished_portals.contains(this->At(along)); }
	size_t CountMouths() const { return _unfinished_portals.size() + _unfinished_road_portals.size(); }

	/** Does the line lie there, in one piece, from the square to the other one? */
	void CheckLine(int from, int to) const
	{
		for (int along = from; along <= to; along++) {
			const TileIndex tile = this->At(along);
			CAPTURE(along, this->road, to_underlying(this->axis));
			if (this->IsMouth(along)) continue;
			if (this->road) {
				const RoadBits both = AxisToRoadBits(this->axis);
				const bool is_end = along == from || along == to;
				RoadBits bits{};
				if (GetTileZ(tile) > 0) {
					REQUIRE(_buried_roads.contains({0, tile}));
					bits = static_cast<RoadBits>(_buried_roads.at({0, tile}).bits);
				} else {
					REQUIRE(IsNormalRoadTile(tile));
					bits = GetAnyRoadBits(tile, RoadTramType::Road);
				}
				if (is_end) CHECK(bits.Any(both)); else CHECK(bits == both);
			} else {
				const TrackBits track = TrackToTrackBits(AxisToTrack(this->axis));
				if (GetTileZ(tile) > 0) {
					REQUIRE(_buried_tracks.contains({0, tile}));
					CHECK(_buried_tracks.at({0, tile}).bits == track);
				} else {
					REQUIRE(IsPlainRailTile(tile));
					CHECK(GetTrackBits(tile) == track);
				}
			}
		}
	}

	/** Everything that a line can change. */
	struct World {
		std::vector<std::tuple<uint8_t, uint8_t, uint16_t, uint8_t>> tiles;
		size_t mouths, tracks, roads, objects;
		bool operator==(const World &) const = default;
	};

	World Look() const
	{
		World world{{}, this->CountMouths(), _buried_tracks.size(), _buried_roads.size(), Object::GetNumItems()};
		for (TileIndex tile{}; tile < Map::Size(); ++tile) world.tiles.emplace_back(_m[tile].type, _m[tile].height, _m[tile].m2, IsTileType(tile, TileType::Clear) ? 0 : _m[tile].m5); // Where somebody has dug, the grass has to grow again.
		return world;
	}

	/** Is everything as it was? Tells the first thing that is not. */
	void CheckAsBefore(const World &before) const
	{
		const World now = this->Look();
		CHECK(now.mouths == before.mouths);
		CHECK(now.tracks == before.tracks);
		CHECK(now.roads == before.roads);
		CHECK(now.objects == before.objects);
		for (TileIndex tile{}; tile < Map::Size(); ++tile) {
			if (now.tiles[tile.base()] == before.tiles[tile.base()]) continue;
			CAPTURE(TileX(tile), TileY(tile), this->axis == Axis::X);
			CHECK(std::get<0>(now.tiles[tile.base()]) == std::get<0>(before.tiles[tile.base()]));
			CHECK(std::get<1>(now.tiles[tile.base()]) == std::get<1>(before.tiles[tile.base()]));
			CHECK(std::get<2>(now.tiles[tile.base()]) == std::get<2>(before.tiles[tile.base()]));
			CHECK(std::get<3>(now.tiles[tile.base()]) == std::get<3>(before.tiles[tile.base()]));
			return;
		}
	}

	static void Undo()
	{
		const BlueprintUndoRecord *record = GetBlueprintUndoRecord();
		REQUIRE(record != nullptr);
		BlueprintUndoData data;
		data.built = record->built;
		data.underground_level = record->underground_level;
		data.portals = record->portals;
		data.restore_terrain = true;
		REQUIRE(UndoForAnnouncedPrice(record->origin, data).Succeeded());
		ConsumeBlueprintUndoRecord(BlueprintUndoRecord(*record), {});
	}

	/** Build it for the price that was told before, and not a part of it. */
	void BuildForToldPrice(int from, int to)
	{
		const World before = this->Look();
		const CommandCost told = this->Drag({}, from, to);
		INFO(told.SummaryMessage(INVALID_STRING_ID));
		REQUIRE(told.Succeeded());
		this->CheckAsBefore(before); // To ask changes nothing.
		ClearBlueprintUndoStack();
		const CommandCost paid = this->Drag(DoCommandFlag::Execute, from, to);
		REQUIRE(paid.Succeeded());
		CHECK(paid.GetCost() == told.GetCost());
	}
};

TEST_CASE_METHOD(ThroughHillFixture, "One drag goes through a hill and digs both mouths", "[underground][through-hill]")
{
	this->axis = GENERATE(Axis::X, Axis::Y);
	this->road = GENERATE(false, true);
	const bool backwards = GENERATE(false, true);
	this->RaiseHill();
	const World before = this->Look();

	this->BuildForToldPrice(backwards ? 29 : 16, backwards ? 16 : 29);
	CHECK(this->CountMouths() == 2);
	CHECK(this->IsMouth(FIRST));
	CHECK(this->IsMouth(LAST));
	this->CheckLine(16, 29);

	/* One step back takes all of it away. */
	Undo();
	this->CheckAsBefore(before);
}

TEST_CASE_METHOD(ThroughHillFixture, "A line that begins or ends below the ground digs one mouth", "[underground][through-hill]")
{
	this->axis = GENERATE(Axis::X, Axis::Y);
	this->road = GENERATE(false, true);
	this->RaiseHill();
	SECTION("into the hill") { this->BuildForToldPrice(16, 23); CHECK(this->IsMouth(FIRST)); this->CheckLine(16, 23); }
	SECTION("out of it") { this->BuildForToldPrice(22, 29); CHECK(this->IsMouth(LAST)); this->CheckLine(22, 29); }
	SECTION("up to the mouth itself") { this->BuildForToldPrice(16, FIRST); CHECK(this->IsMouth(FIRST)); this->CheckLine(16, FIRST - 1); }
	CHECK(this->CountMouths() == 1);
}

TEST_CASE_METHOD(ThroughHillFixture, "A line goes on through mouths that stand there", "[underground][through-hill]")
{
	this->road = GENERATE(false, true);
	this->RaiseHill();
	REQUIRE(this->Drag(DoCommandFlag::Execute, FIRST - 1, FIRST).Succeeded());
	REQUIRE(this->CountMouths() == 1);
	const auto plan = PlanWayThroughHill(this->At(16), this->At(29), this->Tool());
	REQUIRE(plan.has_value());
	REQUIRE(plan->mouths.size() == 2);
	CHECK(plan->mouths[0].there);
	CHECK_FALSE(plan->mouths[1].there);
	this->BuildForToldPrice(16, 29);
	CHECK(this->CountMouths() == 2);
	this->CheckLine(16, 29);
	CHECK(this->Drag(DoCommandFlag::Execute, 16, 29).GetErrorMessage() == STR_ERROR_ALREADY_BUILT);
}

TEST_CASE_METHOD(ThroughHillFixture, "The land is trimmed for a mouth", "[underground][through-hill]")
{
	this->axis = GENERATE(Axis::X, Axis::Y);
	this->road = GENERATE(false, true);
	this->RaiseHill();
	size_t moved = 1;
	SECTION("one corner is too low") { SetTileHeight(this->At(FIRST + 1, 1), 0); }
	SECTION("one corner is too high") { SetTileHeight(this->At(LAST + 1, 0), 1); }
	SECTION("one at each end") { SetTileHeight(this->At(FIRST + 1, 0), 0); SetTileHeight(this->At(LAST + 1, 1), 1); moved = 2; }
	const World before = this->Look();
	const auto plan = PlanWayThroughHill(this->At(16), this->At(29), this->Tool());
	REQUIRE(plan.has_value());
	CHECK(plan->corners.size() == moved);

	std::map<TileIndex, std::pair<Slope, int>> changed;
	REQUIRE(TryWayThroughHill({}, this->At(16), this->At(29), *plan, this->Tool(), &changed).Succeeded());
	CHECK(changed.size() == 4 * moved); // Each corner belongs to four squares.
	this->BuildForToldPrice(16, 29);
	for (const auto &[tile, land] : changed) CHECK((GetTileSlopeZ(tile) == land));
	CHECK(this->CountMouths() == 2);
	this->CheckLine(16, 29);
	for (const auto &mouth : plan->mouths) CHECK(GetInclinedSlopeDirection(GetTileSlope(mouth.tile)) == mouth.uphill);

	Undo();
	this->CheckAsBefore(before);
}

TEST_CASE_METHOD(ThroughHillFixture, "A line through a hill is refused as a whole", "[underground][through-hill]")
{
	this->road = GENERATE(false, true);
	this->RaiseHill();
	StringID reason = INVALID_STRING_ID;
	WayThroughHillTool tool = this->Tool();
	SECTION("something stands where the mouth would be") {
		const uint8_t other = this->road ? static_cast<uint8_t>(RAILTYPE_RAIL) : static_cast<uint8_t>(ROADTYPE_ROAD);
		REQUIRE((this->road ? CmdUndergroundPortal(DoCommandFlag::Execute, this->At(LAST), other, INT16_MIN) : CmdRoadUndergroundPortal(DoCommandFlag::Execute, this->At(LAST), other, INT16_MIN)).Succeeded());
	}
	SECTION("something stands on the land that would be trimmed") {
		/* On both sides: a mouth can also be made by raising the corner on the other side of the line. */
		for (int across : {-1, 1}) {
			REQUIRE(Command<Commands::BuildRailDepot>::Do(DoCommandFlag::Execute, this->At(LAST + 1, across), RAILTYPE_RAIL, AxisToDiagDir(this->axis), DepotDesign{}, BuildRailDepotFlags{}).Succeeded());
		}
		SetTileHeight(this->At(LAST + 1, 1), 1);
		_settings_game.construction.autoslope = false;
	}
	SECTION("the hill is a cliff") {
		for (int along = FIRST + 1; along <= LAST; along++) {
			for (int across = 0; across <= 1; across++) SetTileHeight(this->At(along, across), 3);
		}
		reason = STR_ERROR_WAY_THROUGH_HILL_UNEVEN;
	}
	SECTION("the company may not move more land") {
		SetTileHeight(this->At(LAST + 1, 1), 1);
		Company::Get(_current_company)->terraform_limit = 0;
		reason = STR_ERROR_TERRAFORM_LIMIT_REACHED;
	}
	const World before = this->Look();
	const CommandCost refused = this->Drag(DoCommandFlag::Execute, 16, 29);
	CAPTURE(this->road);
	REQUIRE(refused.Failed());
	if (reason != INVALID_STRING_ID) CHECK(refused.GetErrorMessage() == reason);
	this->CheckAsBefore(before);
}

TEST_CASE_METHOD(ThroughHillFixture, "Only hills that are opened are dug through", "[underground][through-hill]")
{
	this->RaiseHill();
	WayThroughHillTool tool = this->Tool();
	/* Nothing of the hill is opened: the line goes over it. */
	tool.open_from = TileXY(40, 1);
	CHECK_FALSE(PlanWayThroughHill(this->At(16), this->At(29), tool).has_value());
	/* One half is opened, and the line ends where one sees the top of the hill. */
	tool.open_from = TileXY(1, 1);
	tool.open_to = TileXY(22, 62);
	const auto plan = PlanWayThroughHill(this->At(16), this->At(24), tool);
	REQUIRE(plan.has_value());
	CHECK(plan->problem == STR_ERROR_WAY_THROUGH_HILL_ENDS_HIGHER);
	/* It may come out on the other side, though. */
	CHECK(PlanWayThroughHill(this->At(16), this->At(29), tool)->problem == INVALID_STRING_ID);
	/* On the land or below it alone, and across the squares, it is a line as always. */
	CHECK_FALSE(PlanWayThroughHill(this->At(10), this->At(16), this->Tool()).has_value());
	CHECK_FALSE(PlanWayThroughHill(this->At(22), this->At(23), this->Tool()).has_value());
	CHECK_FALSE(PlanWayThroughHill(this->At(16), this->At(20, 4), this->Tool()).has_value());
}

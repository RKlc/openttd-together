/* SPDX-License-Identifier: GPL-2.0-or-later */

#include "../stdafx.h"
#include "../3rdparty/catch2/catch.hpp"
#include "../command_type.h"
#include "../company_base.h"
#include "../company_func.h"
#include "../core/backup_type.hpp"
#include "../depot_base.h"
#include "../map_func.h"
#include "../network/network.h"
#include "../newgrf_object.h"
#include "../newgrf_railtype.h"
#include "../newgrf_roadtype.h"
#include "../newgrf_station.h"
#include "../window_type.h"
#include "../object.h"
#include "../object_base.h"
#include "../object_map.h"
#include "../rail_cmd.h"
#include "../road.h"
#include "../road_cmd.h"
#include "../scope.h"
#include "../settings_type.h"
#include "../signal_type.h"
#include "../station_base.h"
#include "../station_cmd.h"
#include "../table/strings.h"
#include "../town.h"
#include "../train.h"
#include "../tunnelbridge_cmd.h"
#include "../tunnelbridge_map.h"
#include "../underground_rail.h"
#include "../underground_reservation.h"
#include "../underground_road.h"
#include "../safeguards.h"

class UndergroundConversionFixture {
protected:
	AutoRestoreBackup<bool> headless{_network_dedicated, true};
	AutoRestoreBackup<bool> elrails{_settings_game.vehicle.disable_elrails, false};
	AutoRestoreBackup<CompanyID> current{_current_company, OWNER_NONE};
	AutoRestoreBackup<CompanyID> local{_local_company, OWNER_NONE};
	/* The commands must use their level argument, not these client globals. */
	AutoRestoreBackup<bool> view{_underground_rail_view, false};
	AutoRestoreBackup<int> cut{_rail_slice_level, -16};
	AutoRestoreBackup<Money> rail_price{_price[Price::BuildRail], Money{80}};
	AutoRestoreBackup<Money> road_price{_price[Price::BuildRoad], Money{80}};
	Company *company;
	Town *town;
	RoadType new_road;

	UndergroundConversionFixture()
	{
		AllocateMap(64, 64);
		_tunnel_pool.CleanPool();
		if (GetRailTypeInfo(RAILTYPE_RAIL)->label.Empty()) ResetRailTypes();
		if (ObjectSpec::Count() == 0) ResetObjects();
		ResetRoadTypes();
		new_road = AllocateRoadType(RoadTypeLabel{"TEST"}, RoadTramType::Road);
		REQUIRE(new_road != INVALID_ROADTYPE);
		company = Company::Create();
		_current_company = company->index;
		company->avail_railtypes = {RAILTYPE_RAIL, RAILTYPE_ELECTRIC, RAILTYPE_MONO};
		company->avail_roadtypes = {ROADTYPE_ROAD, ROADTYPE_TRAM, new_road};
		town = Town::Create(TileXY(31, 31));
	}

	~UndergroundConversionFixture()
	{
		_vehicle_pool.CleanPool();
		_object_pool.CleanPool();
		_tunnel_pool.CleanPool();
		_town_pool.CleanPool();
		_company_pool.CleanPool();
		ResetRoadTypes();
		DeallocateMap();
	}

	static uint32_t RailLabel(RailType type)
	{
		return FlattenNewGRFLabel(GetRailTypeInfo(type)->label);
	}

	static void SetMouthSlope(TileIndex tile, DiagDirection dir)
	{
		const Slope slope = InclinedSlope(dir);
		SetTileHeight(tile, (slope & SLOPE_N) != 0);
		SetTileHeight(TileAddXY(tile, 1, 0), (slope & SLOPE_W) != 0);
		SetTileHeight(TileAddXY(tile, 0, 1), (slope & SLOPE_E) != 0);
		SetTileHeight(TileAddXY(tile, 1, 1), (slope & SLOPE_S) != 0);
		REQUIRE(GetInclinedSlopeDirection(GetTileSlope(tile)) == dir);
	}

	void BuildMouth(TileIndex tile, DiagDirection dir)
	{
		SetMouthSlope(tile, dir);
		BuildObject(OBJECT_OWNED_LAND, tile, company->index, town);
	}
};

TEST_CASE_METHOD(UndergroundConversionFixture, "Rail conversion changes only the selected mouth and its matching signal record", "[underground-conversion]")
{
	const TileIndex mouth = TileXY(10, 10), other = TileXY(14, 10);
	const auto old_label = RailLabel(RAILTYPE_RAIL), new_label = RailLabel(RAILTYPE_ELECTRIC);
	BuildMouth(mouth, DiagDirection::SW);
	BuildMouth(other, DiagDirection::NE);
	_unfinished_portals = {{mouth, old_label}, {other, old_label}};
	auto &signal = _buried_tracks[{0, mouth}] = {mouth, 0, old_label, TRACK_BIT_X, company->index.base()};
	signal.signals = TRACKDIR_BIT_X_SW;
	signal.one_way = TRACK_BIT_X;
	_buried_tracks[{-1, mouth}] = {mouth, -1, old_label, TRACK_BIT_X, company->index.base()};
	const bool from_cut = GENERATE(false, true);
	auto convert = [&](DoCommandFlags flags, Track track) {
		return from_cut ? CmdConvertBuriedRail(flags, mouth, mouth, RAILTYPE_ELECTRIC, 0, track, false) :
				CmdConvertRailTrack(flags, mouth, mouth, track, RAILTYPE_ELECTRIC);
	};
	CHECK(convert({}, TRACK_Y).Failed());
	const auto test = convert({}, TRACK_X);
	REQUIRE(test.Succeeded());
	CHECK(test.GetCost() == RailConvertCost(RAILTYPE_RAIL, RAILTYPE_ELECTRIC));
	CHECK(_unfinished_portals.at(mouth) == old_label);
	CHECK(signal.label == old_label);
	const auto exec = convert(DoCommandFlag::Execute, TRACK_X);
	REQUIRE(exec.Succeeded());
	CHECK(exec.GetCost() == test.GetCost());
	CHECK(IsObjectType(mouth, OBJECT_OWNED_LAND));
	CHECK(_unfinished_portals.at(mouth) == new_label);
	CHECK(signal.label == new_label);
	CHECK(signal.signals == TRACKDIR_BIT_X_SW);
	CHECK(signal.one_way == TRACK_BIT_X);
	CHECK(_buried_tracks.at({-1, mouth}).label == old_label);
	CHECK(_unfinished_portals.at(other) == old_label);
}

TEST_CASE_METHOD(UndergroundConversionFixture, "Rail ramp upgrade uses its stored lower key from either plane", "[underground-conversion]")
{
	const TileIndex tile = TileXY(10, 10), parallel = TileXY(11, 10);
	constexpr int16_t low = -3;
	const auto old_label = RailLabel(RAILTYPE_RAIL);
	auto &ramp = _buried_tracks[{low, tile}] = {tile, low, old_label, TRACK_BIT_X, company->index.base(), DiagDirection::SW};
	ramp.portal_mouth = true;
	_buried_tracks[{low - 2, tile}] = {tile, low - 2, old_label, TRACK_BIT_Y, company->index.base()};
	_buried_tracks[{low, parallel}] = {parallel, low, old_label, TRACK_BIT_X, company->index.base()};
	const auto level = static_cast<int16_t>(low + GENERATE(0, 1));
	auto convert = [&](DoCommandFlags flags) { return CmdConvertBuriedRail(flags, tile, tile, RAILTYPE_ELECTRIC, level, TRACK_X, false); };
	{
		AutoRestoreBackup claims{_underground_reservations, UndergroundReservations{}};
		REQUIRE(_underground_reservations.Restore(VehicleID{25}, {{tile, TRACKDIR_X_SW, low, low + 1}}, 0));
		CHECK(convert({}).GetErrorMessage() == STR_ERROR_TRAIN_IN_THE_WAY);
		CHECK(ramp.label == old_label);
	}
	REQUIRE(convert(DoCommandFlag::Execute).Succeeded());
	CHECK(ramp.label == RailLabel(RAILTYPE_ELECTRIC));
	CHECK(ramp.level == low);
	CHECK(ramp.uphill == DiagDirection::SW);
	CHECK(ramp.portal_mouth);
	CHECK_FALSE(_buried_tracks.contains({low + 1, tile}));
	CHECK(_buried_tracks.at({low - 2, tile}).label == old_label);
	CHECK(_buried_tracks.at({low, parallel}).label == old_label);
}

TEST_CASE_METHOD(UndergroundConversionFixture, "Road conversion preserves a graded one-way mouth and isolated levels", "[underground-conversion]")
{
	const TileIndex mouth = TileXY(10, 10);
	BuildMouth(mouth, DiagDirection::SW);
	_unfinished_road_portals.emplace(mouth, ROADTYPE_ROAD);
	constexpr int16_t low = -3;
	auto &ramp = _buried_roads[{low, mouth}] = {mouth, low, ROAD_X.base(), company->index.base(), ROADTYPE_ROAD, DiagDirection::SW};
	ramp.one_way = DRD_SOUTHBOUND;
	ramp.portal_mouth = true;
	const auto generation = GetBuriedRoadLayoutGeneration();
	const bool from_cut = GENERATE(false, true);
	auto convert = [&](DoCommandFlags flags) {
		return from_cut ? CmdConvertRoadAtLevel(flags, mouth, mouth, new_road, false, 0) : CmdConvertRoad(flags, mouth, mouth, new_road, false);
	};
	const auto test = convert({});
	REQUIRE(test.Succeeded());
	CHECK(GetBuriedRoadLayoutGeneration() == generation);
	CHECK(_unfinished_road_portals.at(mouth) == ROADTYPE_ROAD);
	const auto exec = convert(DoCommandFlag::Execute);
	REQUIRE(exec.Succeeded());
	CHECK(exec.GetCost() == test.GetCost());
	CHECK(_unfinished_road_portals.at(mouth) == new_road);
	CHECK(ramp.roadtype == ROADTYPE_ROAD);
	CHECK(GetBuriedRoadLayoutGeneration() > generation);
	CHECK(CmdConvertRoadAtLevel({}, mouth, mouth, ROADTYPE_TRAM, false, low + 1).Failed());
	REQUIRE(CmdConvertRoadAtLevel(DoCommandFlag::Execute, mouth, mouth, new_road, false, low + 1).Succeeded());
	CHECK(ramp.roadtype == new_road);
	CHECK(ramp.level == low);
	CHECK(ramp.uphill == DiagDirection::SW);
	CHECK(ramp.portal_mouth);
	CHECK(ramp.bits == ROAD_X.base());
	CHECK(ramp.one_way == DRD_SOUTHBOUND);
	CHECK_FALSE(_buried_roads.contains({low + 1, mouth}));
}

TEST_CASE_METHOD(UndergroundConversionFixture, "Native tunnel conversion converts the logical span exactly once", "[underground-conversion]")
{
	const TileIndex start = TileXY(10, 10), middle = TileXY(11, 10), end = TileXY(12, 10);
	SetMouthSlope(start, DiagDirection::SW);
	SetMouthSlope(end, DiagDirection::NE);
	const bool road = GENERATE(false, true);
	std::vector<TileIndex> laid;
	if (!road) laid.push_back(middle);
	const auto *tunnel = Tunnel::Create(start, end, 0, false, laid);
	const auto id = tunnel->index;
	for (TileIndex head : {start, end}) {
		const auto dir = head == start ? DiagDirection::SW : DiagDirection::NE;
		if (road) MakeRoadTunnel(head, company->index, id, dir, ROADTYPE_ROAD, ROADTYPE_TRAM);
		else MakeRailTunnel(head, company->index, id, dir, RAILTYPE_RAIL);
	}
	if (road) {
		AddRoadTunnelBridgeInfrastructure(start, end);
		auto convert = [&](DoCommandFlags flags) { return CmdConvertRoadAtLevel(flags, end, start, new_road, false, 0); };
		const auto test = convert({});
		REQUIRE(test.Succeeded());
		CHECK(test.GetCost() == 6 * RoadConvertCost(ROADTYPE_ROAD, new_road));
		const auto old_road_count = company->infrastructure.road[ROADTYPE_ROAD];
		const auto tram_count = company->infrastructure.road[ROADTYPE_TRAM];
		const auto exec = convert(DoCommandFlag::Execute);
		REQUIRE(exec.Succeeded());
		CHECK(exec.GetCost() == test.GetCost());
		CHECK(company->infrastructure.road[ROADTYPE_ROAD] == 0);
		CHECK(company->infrastructure.road[new_road] == old_road_count);
		CHECK(company->infrastructure.road[ROADTYPE_TRAM] == tram_count);
		for (TileIndex head : {start, end}) {
			CHECK(GetRoadTypeRoad(head) == new_road);
			CHECK(GetRoadTypeTram(head) == ROADTYPE_TRAM);
		}
	} else {
		AddRailTunnelBridgeInfrastructure(start, end);
		const auto old_label = RailLabel(RAILTYPE_RAIL);
		_buried_tracks[{0, middle}] = {middle, 0, old_label, TRACK_BIT_X, company->index.base()};
		_buried_tracks[{-1, middle}] = {middle, -1, old_label, TRACK_BIT_Y, company->index.base()};
		const bool from_interior = GENERATE(false, true);
		auto convert = [&](DoCommandFlags flags) {
			return from_interior ? CmdConvertBuriedRail(flags, middle, middle, RAILTYPE_ELECTRIC, 0, TRACK_X, false) :
					CmdConvertRail(flags, end, start, RAILTYPE_ELECTRIC, false);
		};
		const auto test = convert({});
		REQUIRE(test.Succeeded());
		CHECK(test.GetCost() == 3 * RailConvertCost(RAILTYPE_RAIL, RAILTYPE_ELECTRIC));
		const auto old_count = company->infrastructure.rail[RAILTYPE_RAIL];
		const auto exec = convert(DoCommandFlag::Execute);
		REQUIRE(exec.Succeeded());
		CHECK(exec.GetCost() == test.GetCost());
		CHECK(company->infrastructure.rail[RAILTYPE_RAIL] == 0);
		CHECK(company->infrastructure.rail[RAILTYPE_ELECTRIC] == old_count);
		CHECK(GetRailType(start) == RAILTYPE_ELECTRIC);
		CHECK(GetRailType(end) == RAILTYPE_ELECTRIC);
		CHECK(_buried_tracks.at({0, middle}).label == RailLabel(RAILTYPE_ELECTRIC));
		CHECK(_buried_tracks.at({-1, middle}).label == old_label);
	}
	REQUIRE(IsTunnelTile(start));
	CHECK(Tunnel::GetByTile(start)->index == id);
	CHECK(Tunnel::GetByTile(start)->laid_route == laid);
}

TEST_CASE_METHOD(UndergroundConversionFixture, "Rail exits use the visiting train's compatible rail types", "[underground-conversion]")
{
	const TileIndex in = TileXY(10, 10), between = TileXY(11, 10), out = TileXY(12, 10);
	BuildMouth(in, DiagDirection::SW);
	BuildMouth(out, DiagDirection::NE);
	const auto label = RailLabel(RAILTYPE_RAIL);
	_unfinished_portals = {{in, label}, {out, RailLabel(RAILTYPE_ELECTRIC)}};
	_buried_tracks[{0, between}] = {between, 0, label, TRACK_BIT_X, company->index.base()};
	auto *rail = const_cast<RailTypeInfo *>(GetRailTypeInfo(RAILTYPE_RAIL));
	AutoRestoreBackup types{rail->indirect_compatible_railtypes, rail->compatible_railtypes};
	auto *train = Train::Create();
	train->owner = company->index;
	train->railtypes = {RAILTYPE_RAIL};
	const auto connections = FindUndergroundConnections(in, INVALID_TILE, nullptr, train);
	CHECK(connections.exits.contains(out));
	CHECK(connections.has_junction);
	_unfinished_portals.at(out) = RailLabel(RAILTYPE_MONO);
	CHECK_FALSE(FindUndergroundConnections(in, INVALID_TILE, nullptr, train).exits.contains(out));
	SetTileOwner(out, OWNER_NONE);
	CHECK_FALSE(FindUndergroundConnections(in).exits.contains(out));
}

TEST_CASE_METHOD(UndergroundConversionFixture, "Rail conversion of a mouth changes the whole passage behind it", "[underground-conversion]")
{
	const TileIndex mouth = TileXY(10, 10), other = TileXY(14, 10), middle = TileXY(12, 10);
	const auto old_label = RailLabel(RAILTYPE_RAIL);
	BuildMouth(mouth, DiagDirection::SW);
	BuildMouth(other, DiagDirection::NE);
	const auto lay = [&](uint32_t mouths) {
		_unfinished_portals = {{mouth, mouths}, {other, mouths}};
		_buried_tracks.clear();
		for (uint x = 11; x <= 13; ++x) _buried_tracks[{0, TileXY(x, 10)}] = {TileXY(x, 10), 0, old_label, TRACK_BIT_X, company->index.base()};
		_buried_tracks[{-1, middle}] = {middle, -1, old_label, TRACK_BIT_Y, company->index.base()};
	};
	/** How many of the five pieces are of a certain kind. */
	const auto count = [&](RailType type) {
		uint n = 0;
		for (TileIndex tile : {mouth, other}) n += _unfinished_portals.at(tile) == RailLabel(type);
		for (uint x = 11; x <= 13; ++x) n += _buried_tracks.at({0, TileXY(x, 10)}).label == RailLabel(type);
		return n;
	};
	lay(old_label);
	const bool area = GENERATE(true, false);
	const auto convert = [&](DoCommandFlags flags, TileIndex from, RailType to) {
		return area ? CmdConvertRail(flags, from, from, to, false) : CmdConvertRailTrack(flags, from, from, TRACK_X, to);
	};

	SECTION("From either end, and for the price of all of it") {
		const TileIndex from = GENERATE(true, false) ? mouth : other;
		const auto test = convert({}, from, RAILTYPE_ELECTRIC);
		REQUIRE(test.Succeeded());
		CHECK(test.GetCost() == 5 * RailConvertCost(RAILTYPE_RAIL, RAILTYPE_ELECTRIC));
		CHECK(count(RAILTYPE_RAIL) == 5);
		const auto exec = convert(DoCommandFlag::Execute, from, RAILTYPE_ELECTRIC);
		REQUIRE(exec.Succeeded());
		CHECK(exec.GetCost() == test.GetCost());
		CHECK(count(RAILTYPE_ELECTRIC) == 5);
		CHECK(_buried_tracks.at({-1, middle}).label == old_label); // The line below it is another one.
		CHECK(convert(DoCommandFlag::Execute, from, RAILTYPE_ELECTRIC).GetErrorMessage() == STR_ERROR_NO_SUITABLE_RAILROAD_TRACK);
	}
	SECTION("Both ends in one drag count once") {
		const auto exec = area ? CmdConvertRail(DoCommandFlag::Execute, other, mouth, RAILTYPE_ELECTRIC, false) : CmdConvertRailTrack(DoCommandFlag::Execute, other, mouth, TRACK_X, RAILTYPE_ELECTRIC);
		REQUIRE(exec.Succeeded());
		CHECK(exec.GetCost() == 5 * RailConvertCost(RAILTYPE_RAIL, RAILTYPE_ELECTRIC));
		CHECK(count(RAILTYPE_ELECTRIC) == 5);
	}
	SECTION("Only the mouths were converted, by an earlier version") {
		lay(RailLabel(RAILTYPE_ELECTRIC));
		REQUIRE(convert(DoCommandFlag::Execute, mouth, RAILTYPE_ELECTRIC).Succeeded());
		CHECK(count(RAILTYPE_ELECTRIC) == 5);
	}
	SECTION("A junction makes a railway of its own of it") {
		_buried_tracks.at({0, middle}).bits |= TRACK_BIT_UPPER;
		REQUIRE(convert(DoCommandFlag::Execute, mouth, RAILTYPE_ELECTRIC).Succeeded());
		CHECK(count(RAILTYPE_ELECTRIC) == 1);
	}
	SECTION("A line that crosses it changes with it, if its trains can still use it") {
		_buried_tracks.at({0, middle}).bits |= TRACK_BIT_Y;
		const RailType to = GENERATE(RAILTYPE_ELECTRIC, RAILTYPE_MONO);
		REQUIRE(convert(DoCommandFlag::Execute, mouth, to).Succeeded());
		CHECK(count(to) == (to == RAILTYPE_ELECTRIC ? 5 : 1));
	}
	SECTION("A train inside is in the way only if it could not go on") {
		auto *train = Train::Create();
		train->owner = company->index;
		train->railtypes = {RAILTYPE_RAIL};
		train->compatible_railtypes = {RAILTYPE_RAIL, RAILTYPE_ELECTRIC};
		AutoRestoreBackup claims{_underground_reservations, UndergroundReservations{}};
		REQUIRE(_underground_reservations.Restore(train->index, {{middle, TRACKDIR_X_SW, 0, 0}, {TileXY(13, 10), TRACKDIR_X_SW, 0, 0}}, 0));
		CHECK(convert({}, mouth, RAILTYPE_ELECTRIC).Succeeded());
		CHECK(convert({}, mouth, RAILTYPE_MONO).GetErrorMessage() == STR_ERROR_TRAIN_IN_THE_WAY);
		CHECK(convert(DoCommandFlag::Execute, mouth, RAILTYPE_MONO).Failed());
		CHECK(count(RAILTYPE_RAIL) == 5);
	}
}

TEST_CASE_METHOD(UndergroundConversionFixture, "Two passages that cross are converted in one drag for the price of each piece once", "[underground-conversion]")
{
	const auto old_label = RailLabel(RAILTYPE_RAIL);
	const TileIndex cross = TileXY(12, 12);
	BuildMouth(TileXY(10, 12), DiagDirection::SW);
	BuildMouth(TileXY(14, 12), DiagDirection::NE);
	BuildMouth(TileXY(12, 10), DiagDirection::SE);
	BuildMouth(TileXY(12, 14), DiagDirection::NW);
	_unfinished_portals = {{TileXY(10, 12), old_label}, {TileXY(14, 12), old_label}, {TileXY(12, 10), old_label}, {TileXY(12, 14), old_label}};
	for (uint x : {11, 13}) _buried_tracks[{0, TileXY(x, 12)}] = {TileXY(x, 12), 0, old_label, TRACK_BIT_X, company->index.base()};
	for (uint y : {11, 13}) _buried_tracks[{0, TileXY(12, y)}] = {TileXY(12, y), 0, old_label, TRACK_BIT_Y, company->index.base()};
	_buried_tracks[{0, cross}] = {cross, 0, old_label, TRACK_BIT_CROSS, company->index.base()};
	const auto convert = [&](DoCommandFlags flags) { return CmdConvertRail(flags, TileXY(14, 14), TileXY(10, 10), RAILTYPE_ELECTRIC, false); };
	const auto test = convert({});
	REQUIRE(test.Succeeded());
	CHECK(test.GetCost() == 10 * RailConvertCost(RAILTYPE_RAIL, RAILTYPE_ELECTRIC)); // Four mouths, four pieces, and two tracks in the middle.
	const auto exec = convert(DoCommandFlag::Execute);
	REQUIRE(exec.Succeeded());
	CHECK(exec.GetCost() == test.GetCost());
	for (const auto &[at, rail] : _buried_tracks) CHECK(rail.label == RailLabel(RAILTYPE_ELECTRIC));
	for (const auto &[at, label] : _unfinished_portals) CHECK(label == RailLabel(RAILTYPE_ELECTRIC));
}

TEST_CASE_METHOD(UndergroundConversionFixture, "Roads below the ground stay what they are when other NewGRFs move or lose road types", "[underground-conversion][saveload]")
{
	const RoadType tram = AllocateRoadType(RoadTypeLabel{"TRAM"}, RoadTramType::Tram);
	const RoadType lost_road = AllocateRoadType(RoadTypeLabel{"LOSR"}, RoadTramType::Road);
	const RoadType lost_tram = AllocateRoadType(RoadTypeLabel{"LOST"}, RoadTramType::Tram);
	REQUIRE(lost_tram != INVALID_ROADTYPE);

	constexpr int16_t level = -3;
	uint x = 10;
	auto lay = [&](RoadType type) -> uint8_t & {
		const TileIndex tile = TileXY(x++, 10);
		return (_buried_roads[{level, tile}] = {tile, level, ROAD_X.base(), company->index.base(), type}).roadtype;
	};
	const uint8_t &plain = lay(ROADTYPE_ROAD), &below = lay(new_road), &below_tram = lay(tram), &without = lay(lost_road), &without_tram = lay(lost_tram), &unset = lay(INVALID_ROADTYPE);
	const uint8_t &mouth = _unfinished_road_portals.emplace(TileXY(10, 20), new_road).first->second;
	const uint8_t &mouth_without = _unfinished_road_portals.emplace(TileXY(11, 20), lost_road).first->second;
	const TileIndex surface = TileXY(10, 30);
	MakeRoadNormal(surface, ROAD_X, new_road, tram, town->index, company->index, company->index);
	SetCurrentRoadTypeLabelList(); // As it is written into a saved game.

	/* With the same types nothing changes. */
	ConvertRoadTypes();
	CHECK(below == new_road);
	CHECK(below_tram == tram);
	CHECK(without == lost_road);

	/* Another NewGRF brings a tram type that takes the first place, and two types are gone. */
	ResetRoadTypes();
	REQUIRE(AllocateRoadType(RoadTypeLabel{"MORE"}, RoadTramType::Tram) == new_road);
	const RoadType tram_now = AllocateRoadType(RoadTypeLabel{"TRAM"}, RoadTramType::Tram);
	AllocateRoadType(RoadTypeLabel{"MOR2"}, RoadTramType::Road);
	const RoadType road_now = AllocateRoadType(RoadTypeLabel{"TEST"}, RoadTramType::Road);
	REQUIRE(road_now != new_road);
	ConvertRoadTypes();
	ClearRoadTypeLabelList();

	CHECK(GetRoadTypeRoad(surface) == road_now);
	CHECK(GetRoadTypeTram(surface) == tram_now);
	CHECK(plain == ROADTYPE_ROAD);
	CHECK(below == road_now);
	CHECK(below_tram == tram_now);
	CHECK(without == ROADTYPE_ROAD);
	CHECK(without_tram == ROADTYPE_TRAM);
	CHECK(unset == INVALID_ROADTYPE);
	CHECK(mouth == road_now);
	CHECK(mouth_without == ROADTYPE_ROAD);
}

TEST_CASE_METHOD(UndergroundConversionFixture, "Track below the ground becomes ordinary rail when no NewGRF brings its kind any more", "[underground-conversion][saveload]")
{
	const RailType set_type = AllocateRailType(RailTypeLabel{"TEST"});
	REQUIRE(set_type != INVALID_RAILTYPE);
	const uint32_t label = RailLabel(set_type);
	constexpr int16_t level = -3;
	const TileIndex lost = TileXY(10, 10), electric = TileXY(11, 10), portal = TileXY(12, 10);
	_buried_tracks[{level, lost}] = {lost, level, label, TRACK_BIT_X, company->index.base()};
	_buried_tracks[{level, electric}] = {electric, level, RailLabel(RAILTYPE_ELECTRIC), TRACK_BIT_X, company->index.base()};
	_unfinished_portals.emplace(portal, label);

	ConvertUndergroundRailTypes();
	CHECK(_buried_tracks.at({level, lost}).label == label);
	CHECK(_unfinished_portals.at(portal) == label);

	ResetRailTypes();
	REQUIRE(GetRailTypeByLabel(UnflattenNewGRFLabel<RailTypeLabel>(label)) == INVALID_RAILTYPE);
	ConvertUndergroundRailTypes();
	CHECK(_buried_tracks.at({level, lost}).label == RailLabel(RAILTYPE_RAIL));
	CHECK(_buried_tracks.at({level, electric}).label == RailLabel(RAILTYPE_ELECTRIC));
	CHECK(_unfinished_portals.at(portal) == RailLabel(RAILTYPE_RAIL));
}

TEST_CASE_METHOD(UndergroundConversionFixture, "Track of another kind joins the track below the ground by the rule of the surface", "[underground-conversion]")
{
	const TileIndex tile = TileXY(10, 10);
	constexpr int16_t level = -3;
	/* Trains of ordinary rail drive under wires as well, but not the other way round. */
	struct Case { RailType present, laid, result; };
	const Case c = GENERATE(Case{RAILTYPE_RAIL, RAILTYPE_RAIL, RAILTYPE_RAIL}, Case{RAILTYPE_ELECTRIC, RAILTYPE_RAIL, RAILTYPE_ELECTRIC},
			Case{RAILTYPE_RAIL, RAILTYPE_ELECTRIC, RAILTYPE_ELECTRIC}, Case{RAILTYPE_RAIL, RAILTYPE_MONO, INVALID_RAILTYPE}, Case{RAILTYPE_MONO, RAILTYPE_ELECTRIC, INVALID_RAILTYPE});
	CAPTURE(c.present, c.laid);
	auto &rail = _buried_tracks[{level, tile}] = {tile, level, RailLabel(c.present), TRACK_BIT_X, company->index.base()};
	const auto lay = [&](DoCommandFlags flags, Track track) { return CmdBuriedTrack(flags, tile, tile, to_underlying(c.laid), track, level, false); };

	const auto test = lay({}, TRACK_Y);
	CHECK(rail.bits == TRACK_BIT_X);
	CHECK(rail.label == RailLabel(c.present));
	const auto exec = lay(DoCommandFlag::Execute, TRACK_Y);
	REQUIRE(test.Succeeded() == exec.Succeeded());
	REQUIRE(test.Succeeded() == (c.result != INVALID_RAILTYPE));
	if (c.result == INVALID_RAILTYPE) {
		CHECK(test.GetErrorMessage() == STR_ERROR_IMPOSSIBLE_TRACK_COMBINATION);
		CHECK(exec.GetErrorMessage() == STR_ERROR_IMPOSSIBLE_TRACK_COMBINATION);
		CHECK(rail.bits == TRACK_BIT_X);
		CHECK(rail.label == RailLabel(c.present));
		return;
	}
	CHECK(exec.GetCost() == test.GetCost());
	CHECK(test.GetCost() == RailBuildCost(c.laid) + (c.result == c.present ? Money{0} : RailConvertCost(c.present, c.laid)));
	CHECK(rail.bits == (TRACK_BIT_X | TRACK_BIT_Y));
	CHECK(rail.label == RailLabel(c.result));
	CHECK(lay({}, TRACK_Y).GetErrorMessage() == STR_ERROR_ALREADY_BUILT);
}

TEST_CASE_METHOD(UndergroundConversionFixture, "Track below the ground does not become another kind under a train that could not drive on it", "[underground-conversion]")
{
	const TileIndex tile = TileXY(10, 10);
	constexpr int16_t level = -3;
	auto &rail = _buried_tracks[{level, tile}] = {tile, level, RailLabel(RAILTYPE_RAIL), TRACK_BIT_UPPER, company->index.base()};
	AutoRestoreBackup claims{_underground_reservations, UndergroundReservations{}};
	REQUIRE(_underground_reservations.Restore(VehicleID{25}, {{tile, TRACKDIR_UPPER_E, level, level}}, 0));
	for (DoCommandFlags flags : {DoCommandFlags{}, DoCommandFlags{DoCommandFlag::Execute}}) {
		CHECK(CmdBuriedTrack(flags, tile, tile, to_underlying(RAILTYPE_ELECTRIC), TRACK_LOWER, level, false).GetErrorMessage() == STR_ERROR_TRAIN_IN_THE_WAY);
		CHECK(rail.bits == TRACK_BIT_UPPER);
		CHECK(rail.label == RailLabel(RAILTYPE_RAIL));
	}
	/* The kind that is there stays, so there is nothing in the way of an ordinary piece beside it. */
	CHECK(CmdBuriedTrack({}, tile, tile, to_underlying(RAILTYPE_RAIL), TRACK_LOWER, level, false).Succeeded());
}

TEST_CASE_METHOD(UndergroundConversionFixture, "What is left of a tile below the ground keeps its kind when a piece is taken away", "[underground-conversion]")
{
	const TileIndex tile = TileXY(10, 10);
	constexpr int16_t level = -3;
	auto &rail = _buried_tracks[{level, tile}] = {tile, level, RailLabel(RAILTYPE_RAIL), TRACK_BIT_X | TRACK_BIT_Y, company->index.base()};
	const auto chosen = GENERATE(RAILTYPE_RAIL, RAILTYPE_ELECTRIC, RAILTYPE_MONO);
	REQUIRE(CmdBuriedTrack(DoCommandFlag::Execute, tile, tile, to_underlying(chosen), TRACK_Y, level, true).Succeeded());
	CHECK(rail.bits == TRACK_BIT_X);
	CHECK(rail.label == RailLabel(RAILTYPE_RAIL));
}

TEST_CASE_METHOD(UndergroundConversionFixture, "Depots and mouths take the track below the ground as it is, and say what is in the way", "[underground-conversion]")
{
	const TileIndex tile = TileXY(10, 10);
	constexpr int16_t level = -3;
	const auto depot = [&](DoCommandFlags flags, RailType type) { return CmdBuildBuriedRailDepot(flags, tile, level, type, DiagDirection::SW, DepotDesign::Track); };
	const auto mouth = [&](DoCommandFlags flags, RailType type) { return CmdUndergroundPortal(flags, tile, to_underlying(type), level); };
	auto &rail = _buried_tracks[{level, tile}] = {tile, level, RailLabel(RAILTYPE_ELECTRIC), TRACK_BIT_X, company->index.base()};

	SECTION("A depot on track of a kind that suits its own") {
		/* It is named after the nearest town. */
		RebuildTownKdtree();
		const auto cleanup = scope_guard([]() { _depot_pool.CleanPool(); });
		REQUIRE(depot(DoCommandFlag::Execute, RAILTYPE_RAIL).Succeeded());
		CHECK(rail.IsDepot());
		CHECK(rail.label == RailLabel(RAILTYPE_ELECTRIC));
		CHECK(depot({}, RAILTYPE_RAIL).GetErrorMessage() == STR_ERROR_MUST_REMOVE_RAILWAY_STATION_FIRST);
	}
	SECTION("A depot where its own trains could not get out") {
		CHECK(depot({}, RAILTYPE_MONO).GetErrorMessage() == STR_ERROR_IMPOSSIBLE_TRACK_COMBINATION);
		rail.signals = TRACKDIR_BIT_X_SW;
		CHECK(depot({}, RAILTYPE_ELECTRIC).GetErrorMessage() == STR_ERROR_MUST_REMOVE_SIGNALS_FIRST);
		rail.signals = 0;
		rail.bits = TRACK_BIT_X | TRACK_BIT_Y;
		CHECK(depot({}, RAILTYPE_ELECTRIC).GetErrorMessage() == STR_ERROR_MUST_REMOVE_RAILROAD_TRACK);
	}
	SECTION("A mouth at the end of a ramp") {
		rail.uphill = DiagDirection::SW;
		CHECK(mouth({}, RAILTYPE_MONO).GetErrorMessage() == STR_ERROR_IMPOSSIBLE_TRACK_COMBINATION);
		REQUIRE(mouth(DoCommandFlag::Execute, RAILTYPE_RAIL).Succeeded());
		CHECK(rail.portal_mouth);
		CHECK(rail.label == RailLabel(RAILTYPE_ELECTRIC));
		CHECK(mouth({}, RAILTYPE_RAIL).GetErrorMessage() == STR_ERROR_ALREADY_BUILT);
	}
	SECTION("A piece across a ramp") {
		rail.uphill = DiagDirection::SW;
		CHECK(CmdBuriedTrack({}, tile, tile, to_underlying(RAILTYPE_ELECTRIC), TRACK_Y, level, false).GetErrorMessage() == STR_UNDERGROUND_GRADE_ERROR);
	}
	SECTION("A station") {
		AutoRestoreBackup<uint8_t> spread{_settings_game.station.station_spread, 12};
		if (StationClass::GetClassCount() == 0) StationClass::Reset();
		const auto station = [&](TileIndex end) {
			return CmdBuriedFacility({}, tile, end, level, Axis::X, STAT_CLASS_DFLT, 0, RAILTYPE_ELECTRIC, StationID::Invalid(), false, INVALID_TRACK);
		};
		CHECK(station(TileXY(30, 10)).GetErrorMessage() == STR_ERROR_STATION_TOO_SPREAD_OUT);
		rail.bits = TRACK_BIT_Y;
		CHECK(station(tile).GetErrorMessage() == STR_ERROR_MUST_REMOVE_RAILROAD_TRACK);
		rail.bits = TRACK_BIT_X;
		rail.signals = TRACKDIR_BIT_X_SW;
		CHECK(station(tile).GetErrorMessage() == STR_ERROR_MUST_REMOVE_SIGNALS_FIRST);
	}
}

TEST_CASE_METHOD(UndergroundConversionFixture, "A station joins track of another kind below the ground by the same rule as track", "[underground-conversion]")
{
	const TileIndex tile = TileXY(10, 10), end = TileXY(11, 10);
	constexpr int16_t level = -3;
	struct Case { RailType present, built, result; };
	const Case c = GENERATE(Case{RAILTYPE_RAIL, RAILTYPE_RAIL, RAILTYPE_RAIL}, Case{RAILTYPE_ELECTRIC, RAILTYPE_RAIL, RAILTYPE_ELECTRIC},
			Case{RAILTYPE_RAIL, RAILTYPE_ELECTRIC, RAILTYPE_ELECTRIC}, Case{RAILTYPE_RAIL, RAILTYPE_MONO, INVALID_RAILTYPE});
	CAPTURE(c.present, c.built);
	AutoRestoreBackup<uint8_t> spread{_settings_game.station.station_spread, 12};
	if (StationClass::GetClassCount() == 0) StationClass::Reset();
	RebuildTownKdtree();
	RebuildStationKdtree();
	const auto cleanup = scope_guard([]() { _station_pool.CleanPool(); RebuildStationKdtree(); });
	/* Track lies on the first tile only. */
	_buried_tracks[{level, tile}] = {tile, level, RailLabel(c.present), TRACK_BIT_X, company->index.base()};
	const auto build = [&](DoCommandFlags flags) {
		return CmdBuriedFacility(flags, tile, end, level, Axis::X, STAT_CLASS_DFLT, 0, c.built, NEW_STATION, true, INVALID_TRACK);
	};
	const auto test = build({});
	const auto exec = build(DoCommandFlag::Execute);
	REQUIRE(test.Succeeded() == (c.result != INVALID_RAILTYPE));
	REQUIRE(exec.Succeeded() == test.Succeeded());
	if (c.result == INVALID_RAILTYPE) {
		CHECK(test.GetErrorMessage() == STR_ERROR_IMPOSSIBLE_TRACK_COMBINATION);
		CHECK(_buried_tracks.at({level, tile}).label == RailLabel(c.present));
		CHECK_FALSE(_buried_tracks.contains({level, end}));
		return;
	}
	CHECK(exec.GetCost() == test.GetCost());
	CHECK(_buried_tracks.at({level, tile}).label == RailLabel(c.result));
	CHECK(_buried_tracks.at({level, end}).label == RailLabel(c.built));
	for (TileIndex t : {tile, end}) CHECK(_buried_tracks.at({level, t}).facility != UINT16_MAX);
}

TEST_CASE_METHOD(UndergroundConversionFixture, "Track that joins another kind in a dug plane leaves the track on the land alone", "[underground-conversion]")
{
	const TileIndex tile = TileXY(10, 10);
	/* The land is as high as the plane, and the plane is dug by one level here. */
	AutoRestoreBackup corners(_underground_corners, decltype(_underground_corners){});
	for (TileIndex corner : TileArea(tile, 2, 2)) _underground_corners.emplace(std::pair{0, corner}, int16_t{-1});
	MakeRailNormal(tile, company->index, TRACK_BIT_X, RAILTYPE_RAIL);
	_buried_tracks[{-1, tile}] = {tile, -1, RailLabel(RAILTYPE_RAIL), TRACK_BIT_X, company->index.base()};
	const auto lay = [&](DoCommandFlags flags) { return CmdBuriedTrack(flags, tile, tile, to_underlying(RAILTYPE_ELECTRIC), TRACK_Y, 0, false); };
	const auto test = lay({});
	REQUIRE(test.Succeeded());
	CHECK(test.GetCost() == RailBuildCost(RAILTYPE_ELECTRIC) + RailConvertCost(RAILTYPE_RAIL, RAILTYPE_ELECTRIC));
	REQUIRE(lay(DoCommandFlag::Execute).Succeeded());
	CHECK(GetRailType(tile) == RAILTYPE_RAIL);
	CHECK(_buried_tracks.at({-1, tile}).label == RailLabel(RAILTYPE_ELECTRIC));
	CHECK(_buried_tracks.at({-1, tile}).bits == (TRACK_BIT_X | TRACK_BIT_Y));
}

TEST_CASE_METHOD(UndergroundConversionFixture, "The road in a depot below the ground stays what it is, and the player hears why", "[underground-conversion]")
{
	const TileIndex tile = TileXY(10, 10);
	constexpr int16_t level = -3;
	RebuildTownKdtree();
	const auto cleanup = scope_guard([]() { _depot_pool.CleanPool(); });
	REQUIRE(CmdBuildBuriedRoadDepot(DoCommandFlag::Execute, tile, level, ROADTYPE_ROAD, DiagDirection::SW).Succeeded());
	REQUIRE(_buried_roads.at({level, tile}).IsDepot());
	CHECK_FALSE(ConvertUndergroundRoadType({}, tile, level, ROADTYPE_ROAD).has_value());
	const auto other = ConvertUndergroundRoadType({}, tile, level, new_road);
	REQUIRE(other.has_value());
	CHECK(other->GetErrorMessage() == STR_ERROR_BUILDING_MUST_BE_DEMOLISHED);
}

TEST_CASE_METHOD(UndergroundConversionFixture, "Road of another kind joins the road below the ground by the rule of the surface", "[underground-conversion]")
{
	const TileIndex tile = TileXY(10, 10);
	constexpr int16_t level = -3;
	auto &road = _buried_roads[{level, tile}] = {tile, level, ROAD_X.base(), company->index.base(), static_cast<uint8_t>(ROADTYPE_ROAD)};
	/* What drives on what: nothing, the vehicles of the new road on the old one, those of the old road on the new one. */
	const uint powered = GENERATE(0u, 1u, 2u);
	CAPTURE(powered);
	AutoRestoreBackup<RoadTypes> on_new{const_cast<RoadTypeInfo *>(GetRoadTypeInfo(new_road))->powered_roadtypes, AutoRestoreBackupNoNewValueTag{}};
	AutoRestoreBackup<RoadTypes> on_old{const_cast<RoadTypeInfo *>(GetRoadTypeInfo(ROADTYPE_ROAD))->powered_roadtypes, AutoRestoreBackupNoNewValueTag{}};
	if (powered == 1) const_cast<RoadTypeInfo *>(GetRoadTypeInfo(new_road))->powered_roadtypes.Set(ROADTYPE_ROAD);
	if (powered == 2) const_cast<RoadTypeInfo *>(GetRoadTypeInfo(ROADTYPE_ROAD))->powered_roadtypes.Set(new_road);

	const auto lay = [&](DoCommandFlags flags) { return CmdBuriedRoad(flags, tile, tile, static_cast<uint8_t>(new_road), ROAD_Y.base(), level, false, DRD_NONE); };
	const auto test = lay({});
	CHECK(road.bits == ROAD_X.base());
	CHECK(road.roadtype == ROADTYPE_ROAD);
	const auto exec = lay(DoCommandFlag::Execute);
	REQUIRE(test.Succeeded() == exec.Succeeded());
	REQUIRE(test.Succeeded() == (powered != 0));
	if (powered == 0) {
		CHECK(test.GetErrorMessage() == STR_ERROR_UNDERGROUND_OTHER_ROAD_TYPE);
		CHECK(road.bits == ROAD_X.base());
		return;
	}
	const RoadType result = powered == 1 ? ROADTYPE_ROAD : new_road;
	CHECK(exec.GetCost() == test.GetCost());
	CHECK(test.GetCost() == RoadBuildCost(result) + (powered == 1 ? Money{0} : 2 * RoadConvertCost(ROADTYPE_ROAD, new_road)));
	CHECK(road.bits == ROAD_ALL.base());
	CHECK(road.roadtype == result);
}

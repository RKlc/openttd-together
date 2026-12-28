/* SPDX-License-Identifier: GPL-2.0-or-later */

/** @file underground_road_mouth.cpp Tests for the mouths of roads below the ground, for the roads that lead to them, and for copies of the whole. */

#include "../stdafx.h"

#include "../3rdparty/catch2/catch.hpp"

#include "../blueprint_cmd.h"
#include "../command_func.h"
#include "../company_base.h"
#include "../company_func.h"
#include "../core/backup_type.hpp"
#include "../economy_func.h"
#include "../landscape.h"
#include "../landscape_cmd.h"
#include "../map_func.h"
#include "../network/network.h"
#include "../newgrf_object.h"
#include "../window_type.h"
#include "../object.h"
#include "../object_base.h"
#include "../rail.h"
#include "../road.h"
#include "../road_cmd.h"
#include "../road_map.h"
#include "../settings_type.h"
#include "../station_base.h"
#include "../station_cmd.h"
#include "../depot_base.h"
#include "../derived_state_digest.h"
#include "../newgrf_roadstop.h"
#include "../newgrf_station.h"
#include "../roadstop_base.h"
#include "../roadveh.h"
#include "../scope.h"
#include "../terraform_cmd.h"
#include "../town.h"
#include "../tunnelbridge_cmd.h"
#include "../underground_rail.h"
#include "../underground_road.h"
#include "../underground_road_cmd.h"

#include "../table/strings.h"

#include <array>

#include "../safeguards.h"

extern void AfterLoadStations();

/** A hill along each axis, with a slope for a mouth at both of its ends. */
class RoadMouthFixture {
protected:
	AutoRestoreBackup<bool> headless{_network_dedicated, true};
	AutoRestoreBackup<bool> view{_underground_rail_view, false};
	AutoRestoreBackup<CompanyID> current{_current_company, OWNER_NONE};
	AutoRestoreBackup<CompanyID> local{_local_company, OWNER_NONE};
	AutoRestoreBackup<Money> road_price{_price[Price::BuildRoad], Money{80}};
	AutoRestoreBackup<Money> tunnel_price{_price[Price::BuildTunnel], Money{500}};
	AutoRestoreBackup<Money> clear_price{_price[Price::ClearRoad], Money{30}};
	AutoRestoreBackup<uint8_t> height_limit{_settings_game.construction.map_height_limit, 30};
	CompanyID ours, theirs;

	RoadMouthFixture()
	{
		AllocateMap(64, 64);
		if (GetRailTypeInfo(RAILTYPE_RAIL)->label.Empty()) ResetRailTypes();
		if (GetRoadTypeInfo(ROADTYPE_ROAD)->label.Empty()) ResetRoadTypes();
		if (ObjectSpec::Count() == 0) ResetObjects();
		ClearBlueprintUndoStack();
		for (CompanyID *id : {&theirs, &ours}) {
			Company *company = Company::Create();
			company->money = 10000000;
			company->clear_limit = company->terraform_limit = UINT32_MAX;
			company->avail_railtypes.Set(RAILTYPE_RAIL);
			company->avail_roadtypes = {ROADTYPE_ROAD, ROADTYPE_TRAM};
			*id = company->index;
		}
		_current_company = _local_company = ours;
		Town::Create(TileXY(50, 50));
		RebuildStationKdtree();
		RebuildTownKdtree();
		if (StationClass::GetClassCount() == 0) StationClass::Reset();
		if (RoadStopClass::GetClassCount() == 0) RoadStopClass::Reset();
	}

	~RoadMouthFixture()
	{
		ClearBlueprintUndoStack();
		_buried_tracks.clear();
		_buried_roads.clear();
		_unfinished_portals.clear();
		_unfinished_road_portals.clear();
		_underground_corners.clear();
		_station_pool.CleanPool();
		_roadstop_pool.CleanPool();
		_depot_pool.CleanPool();
		_object_pool.CleanPool();
		_town_pool.CleanPool();
		_company_pool.CleanPool();
		RebuildStationKdtree();
		RebuildTownKdtree();
		DeallocateMap();
	}

	static constexpr uint LENGTH = 6; ///< Tiles from mouth to mouth, both counted.

	static TileIndex At(TileIndex first, Axis axis, int n)
	{
		return TileAddXY(first, axis == Axis::X ? n : 0, axis == Axis::Y ? n : 0);
	}

	/** Raise the land so that \a first and the tile #LENGTH - 1 further are slopes that face away from each other. */
	static void RaiseHill(TileIndex first, Axis axis)
	{
		for (int along = 1; along < int(LENGTH); ++along) {
			for (int across = -1; across <= 2; ++across) {
				SetTileHeight(TileAddXY(first, axis == Axis::X ? along : across, axis == Axis::X ? across : along), 1);
			}
		}
	}

	static CommandCost Mouth(TileIndex tile)
	{
		return Command<Commands::RoadUndergroundPortal>::Do({DoCommandFlag::Execute, DoCommandFlag::Auto}, tile, to_underlying(ROADTYPE_ROAD), INT16_MIN);
	}

	/** As the mouse does it: from the tile where the button went down to the one where it was released. */
	static CommandCost DragRoad(TileIndex from, TileIndex to, Axis axis, RoadType type = ROADTYPE_ROAD, DisallowedRoadDirections one_way = {}, bool start_half = false, bool end_half = false)
	{
		return Command<Commands::BuildRoadLong>::Do({DoCommandFlag::Execute, DoCommandFlag::Auto}, to, from, type, axis, one_way, start_half, end_half, false);
	}

	void BuildTunnel(TileIndex first, Axis axis)
	{
		RaiseHill(first, axis);
		const TileIndex last = At(first, axis, LENGTH - 1);
		REQUIRE(Mouth(first).Succeeded());
		REQUIRE(Mouth(last).Succeeded());
		REQUIRE(Command<Commands::BuildLongBuriedRoad>::Do(DoCommandFlag::Execute, last, first, to_underlying(ROADTYPE_ROAD),
				to_underlying(axis), false, true, false, 0, DisallowedRoadDirections{}).Succeeded());
		for (uint n = 0; n < LENGTH; ++n) REQUIRE(_buried_roads.contains({0, At(first, axis, n)}));
	}

	/** Undo the newest action, over the same way as the button. */
	static void Undo()
	{
		const BlueprintUndoRecord *record = GetBlueprintUndoRecord();
		REQUIRE(record != nullptr);
		BlueprintUndoData data;
		data.built = record->built;
		data.underground_level = record->underground_level;
		data.portals = record->portals;
		REQUIRE(Command<Commands::UndoBlueprintPaste>::Do(DoCommandFlag::Execute, record->origin, data).Succeeded());
		ConsumeBlueprintUndoRecord(BlueprintUndoRecord(*record), {});
	}
};

TEST_CASE_METHOD(RoadMouthFixture, "The mouth of a road tunnel can be built again over the road that is left below", "[underground][road-mouth]")
{
	const Axis axis = GENERATE(Axis::X, Axis::Y);
	const bool far_end = GENERATE(false, true);
	const TileIndex first = TileXY(10, 10);
	BuildTunnel(first, axis);
	const TileIndex mouth = At(first, axis, far_end ? LENGTH - 1 : 0);
	const auto roads = _buried_roads.size();

	REQUIRE(Command<Commands::LandscapeClear>::Do(DoCommandFlag::Execute, mouth).Succeeded());
	REQUIRE_FALSE(_unfinished_road_portals.contains(mouth));
	REQUIRE(_buried_roads.contains({0, mouth}));

	const Money estimate = Command<Commands::RoadUndergroundPortal>::Do(DoCommandFlag::Auto, mouth, to_underlying(ROADTYPE_ROAD), INT16_MIN).GetCost();
	ClearBlueprintUndoStack();
	const CommandCost built = Mouth(mouth);
	REQUIRE(built.Succeeded());
	CHECK(built.GetCost() == estimate);
	CHECK(_unfinished_road_portals.contains(mouth));
	CHECK(_buried_roads.size() == roads);
	CHECK(_buried_roads.at({0, mouth}).bits == AxisToRoadBits(axis).base());

	Undo();
	CHECK_FALSE(_unfinished_road_portals.contains(mouth));
	CHECK(_buried_roads.size() == roads);
	CHECK(Mouth(mouth).Succeeded());
}

TEST_CASE_METHOD(RoadMouthFixture, "A mouth that cannot be built names what is in the way", "[underground][road-mouth]")
{
	const TileIndex first = TileXY(10, 10), last = At(first, Axis::X, LENGTH - 1);
	const TileIndex road_mouth = At(first, Axis::X, 0);

	SECTION("no slope") {
		CHECK(Mouth(first).GetErrorMessage() == STR_ERROR_UNDERGROUND_PORTALS);
	}
	SECTION("a mouth that stands already") {
		BuildTunnel(first, Axis::X);
		CHECK(Mouth(first).GetErrorMessage() == STR_ERROR_OBJECT_IN_THE_WAY);
		CHECK(CmdUndergroundPortal(DoCommandFlag::Execute, first, RAILTYPE_RAIL, INT16_MIN).Failed());
		CHECK(_unfinished_road_portals.contains(first));
	}
	SECTION("the road of another company") {
		_current_company = theirs;
		BuildTunnel(first, Axis::X);
		REQUIRE(Command<Commands::LandscapeClear>::Do(DoCommandFlag::Execute, road_mouth).Succeeded());
		_current_company = ours;
		CHECK(Mouth(road_mouth).GetErrorMessage() == STR_ERROR_OWNED_BY);
	}
	SECTION("a railway") {
		RaiseHill(first, Axis::X);
		REQUIRE(CmdUndergroundPortal(DoCommandFlag::Execute, last, RAILTYPE_RAIL, INT16_MIN).Succeeded());
		CHECK(Mouth(last).GetErrorMessage() == STR_ERROR_OBJECT_IN_THE_WAY);
		_buried_tracks[{0, first}] = BuriedTrack{first, 0, 0, TRACK_BIT_X, static_cast<uint8_t>(ours.base())};
		CHECK(Mouth(first).GetErrorMessage() == STR_ERROR_UNDERGROUND_NO_CROSSING);
	}
	SECTION("water") {
		RaiseHill(first, Axis::X);
		MakeRiver(first, 0);
		CHECK(Mouth(first).GetErrorMessage() == STR_ERROR_CAN_T_BUILD_ON_WATER);
	}
}

TEST_CASE_METHOD(RoadMouthFixture, "A road dragged up to a mouth is joined to it", "[underground][road-mouth]")
{
	const Axis axis = GENERATE(Axis::X, Axis::Y);
	const bool far_end = GENERATE(false, true);
	const bool onto_mouth = GENERATE(false, true);
	const DisallowedRoadDirections one_way = GENERATE(DisallowedRoadDirections{}, DisallowedRoadDirections{DisallowedRoadDirection::Northbound});
	const TileIndex first = TileXY(20, 20);
	BuildTunnel(first, axis);
	const int out = far_end ? int(LENGTH) : -1, step = far_end ? 1 : -1;
	const TileIndex front = At(first, axis, out), mouth = At(first, axis, out - step), start = At(first, axis, out + 3 * step);
	const RoadBits straight = AxisToRoadBits(axis);

	SECTION("a road") {
		REQUIRE(DragRoad(start, onto_mouth ? mouth : front, axis, ROADTYPE_ROAD, one_way).Succeeded());
		CHECK(GetRoadBits(front, RoadTramType::Road) == straight);
		CHECK(HasExactlyOneBit(GetRoadBits(start, RoadTramType::Road)));
		const TileIndex middle = At(first, axis, out + step);
		CHECK(GetDisallowedRoadDirections(front) == GetDisallowedRoadDirections(middle));
		CHECK(GetDisallowedRoadDirections(front).Any() == one_way.Any());
		/* Dragged the other way, starting at the mouth, the road is the same. */
		const auto directions = GetDisallowedRoadDirections(front);
		REQUIRE(Command<Commands::LandscapeClear>::Do(DoCommandFlag::Execute, front).Succeeded());
		REQUIRE(DragRoad(mouth, front, axis, ROADTYPE_ROAD, one_way).Succeeded());
		CHECK(GetRoadBits(front, RoadTramType::Road) == straight);
		CHECK(GetDisallowedRoadDirections(front).Any() == directions.Any());
	}
	SECTION("a single tile dragged onto the mouth") {
		REQUIRE(DragRoad(front, mouth, axis, ROADTYPE_ROAD, one_way).Succeeded());
		CHECK(GetRoadBits(front, RoadTramType::Road).All(DiagDirToRoadBits(GetRoadPortalDirection(mouth))));
	}
	SECTION("a tramway does not go below the ground") {
		REQUIRE(DragRoad(start, onto_mouth ? mouth : front, axis, ROADTYPE_TRAM).Succeeded());
		if (!onto_mouth) CHECK(HasExactlyOneBit(GetRoadBits(front, RoadTramType::Tram)));
	}
	SECTION("the back of the slope is no mouth") {
		const TileIndex above = At(first, axis, out - 2 * step), further = At(first, axis, out - 4 * step);
		REQUIRE(DragRoad(further, above, axis).Succeeded());
		CHECK(HasExactlyOneBit(GetRoadBits(above, RoadTramType::Road)));
	}
	CHECK(_unfinished_road_portals.contains(mouth));
}

TEST_CASE_METHOD(RoadMouthFixture, "A mouth takes up the road that ends before it", "[underground][road-mouth]")
{
	const Axis axis = GENERATE(Axis::X, Axis::Y);
	const bool far_end = GENERATE(false, true);
	const DisallowedRoadDirections one_way = GENERATE(DisallowedRoadDirections{}, DisallowedRoadDirections{DisallowedRoadDirection::Northbound});
	const TileIndex first = TileXY(20, 20);
	RaiseHill(first, axis);
	const int out = far_end ? int(LENGTH) : -1, step = far_end ? 1 : -1;
	const TileIndex front = At(first, axis, out), mouth = At(first, axis, out - step), start = At(first, axis, out + 3 * step);
	const RoadBits outer = DiagDirToRoadBits(ReverseDiagDir(GetInclinedSlopeDirection(GetTileSlope(mouth))));

	auto build = [&]() {
		ClearBlueprintUndoStack();
		const Money estimate = Command<Commands::RoadUndergroundPortal>::Do(DoCommandFlag::Auto, mouth, to_underlying(ROADTYPE_ROAD), INT16_MIN).GetCost();
		const CommandCost built = Mouth(mouth);
		REQUIRE(built.Succeeded());
		CHECK(built.GetCost() == estimate);
	};

	SECTION("our road") {
		REQUIRE(DragRoad(start, front, axis, ROADTYPE_ROAD, one_way).Succeeded());
		REQUIRE(GetRoadBits(front, RoadTramType::Road) == outer);
		build();
		CHECK(GetRoadBits(front, RoadTramType::Road) == AxisToRoadBits(axis));
		CHECK(GetDisallowedRoadDirections(front) == GetDisallowedRoadDirections(At(first, axis, out + step)));
		CHECK(GetDisallowedRoadDirections(front).Any() == one_way.Any());
		Undo();
		CHECK_FALSE(_unfinished_road_portals.contains(mouth));
		CHECK(GetRoadBits(front, RoadTramType::Road) == outer);
	}
	SECTION("a road of others") {
		const Owner owner = GENERATE_COPY(Owner{theirs}, Owner{OWNER_TOWN});
		REQUIRE(DragRoad(start, front, axis).Succeeded());
		SetRoadOwner(front, RoadTramType::Road, owner);
		build();
		CHECK(GetRoadBits(front, RoadTramType::Road) == outer);
	}
	SECTION("a road that crosses before the slope stays as it is") {
		const RoadBits across = AxisToRoadBits(OtherAxis(axis));
		REQUIRE(Command<Commands::BuildRoad>::Do(DoCommandFlag::Execute, front, across, ROADTYPE_ROAD, {}, TownID::Invalid(), BuildRoadFlags{}).Succeeded());
		build();
		CHECK(GetRoadBits(front, RoadTramType::Road) == across);
	}
}

TEST_CASE_METHOD(RoadMouthFixture, "Half a road at a mouth is completed when a saved game is opened, but not for a player who joins", "[underground][road-mouth]")
{
	const TileIndex mouth = TileXY(10, 10);
	BuildTunnel(mouth, Axis::X);
	const RoadBits half = DiagDirToRoadBits(GetRoadPortalDirection(mouth));
	_buried_roads.at({0, mouth}).bits = half.base();
	/* Far below the mouth another road ends. The slope of the land above has nothing to do with it. */
	_buried_roads.emplace(std::pair<int, TileIndex>{-3, mouth}, BuriedRoad{mouth, -3, half.base(), static_cast<uint8_t>(ours.base()), to_underlying(ROADTYPE_ROAD), DiagDirection::Invalid});

	/* On a ramp half a road is completed too, but a slope that has no road at all gets none. */
	const TileIndex ramp = TileXY(20, 20), slope = TileXY(22, 20);
	for (const auto &[tile, bits] : {std::pair{ramp, DiagDirToRoadBits(DiagDirection::NE)}, std::pair{slope, RoadBits{}}}) {
		_buried_roads.emplace(std::pair<int, TileIndex>{-3, tile}, BuriedRoad{tile, -3, bits.base(), static_cast<uint8_t>(ours.base()), to_underlying(ROADTYPE_ROAD), DiagDirection::NE});
	}

	const bool joins = GENERATE(true, false);
	AutoRestoreBackup networking{_networking, joins};
	AutoRestoreBackup server{_network_server, false};
	RebuildBuriedRoadFacilities();
	CHECK(_buried_roads.at({0, mouth}).bits == (joins ? half : ROAD_X).base());
	CHECK(_buried_roads.at({-3, mouth}).bits == half.base());
	CHECK(_buried_roads.at({-3, ramp}).bits == (joins ? DiagDirToRoadBits(DiagDirection::NE) : ROAD_X).base());
	CHECK(_buried_roads.at({-3, slope}).bits == 0);
}

TEST_CASE_METHOD(RoadMouthFixture, "What cannot be built or demolished below the ground says why", "[underground][road-mouth]")
{
	const TileIndex first = TileXY(10, 10);
	RaiseHill(first, Axis::X);
	CHECK(Command<Commands::RoadUndergroundPortal>::Do(DoCommandFlag::Execute, first, to_underlying(ROADTYPE_TRAM), INT16_MIN).GetErrorMessage() == STR_BLUEPRINT_ERROR_ROAD_TYPE);

	BuildTunnel(first, Axis::X);
	const TileIndex inside = At(first, Axis::X, 2);
	const auto demolish = [&](TileIndex from, TileIndex to) { return Command<Commands::ClearBuriedArea>::Do(DoCommandFlag::Execute, to, from, 0, false); };
	_buried_roads.at({0, inside}).owner = static_cast<uint8_t>(theirs.base());
	CHECK(demolish(inside, inside).GetErrorMessage() == STR_ERROR_OWNED_BY);
	_buried_roads.at({0, inside}).owner = static_cast<uint8_t>(ours.base());
	CHECK(demolish(inside, inside).Succeeded());
	CHECK(demolish(inside, inside).GetErrorMessage() == STR_ERROR_THERE_IS_NO_ROAD);
}

TEST_CASE_METHOD(RoadMouthFixture, "A vehicle below the ground drives on the road there, not on what lies above", "[underground][road-mouth]")
{
	const TileIndex first = TileXY(10, 10);
	BuildTunnel(first, Axis::X);
	const TileIndex inside = At(first, Axis::X, 2);
	/* A road of another kind on the surface. */
	MakeRoadNormal(inside, ROAD_X, ROADTYPE_TRAM, INVALID_ROADTYPE, TownID::Invalid(), ours, ours);
	RoadVehicle *v = RoadVehicle::Create();
	auto cleanup = scope_guard([] { _vehicle_pool.CleanPool(); });
	v->roadtype = ROADTYPE_ROAD;
	v->tile = inside;
	v->buried_level = 0;
	CHECK(v->GetRunningRoadType() == ROADTYPE_ROAD);
	v->buried_level = INT16_MIN;
	CHECK(v->GetRunningRoadType() == ROADTYPE_TRAM);

	/* The mouth has a kind of road of its own, though its tile is none of road. */
	REQUIRE(_unfinished_road_portals.at(first) == to_underlying(ROADTYPE_ROAD));
	_unfinished_road_portals.at(first) = to_underlying(ROADTYPE_TRAM);
	v->tile = first;
	CHECK(v->GetRunningRoadType() == ROADTYPE_TRAM);
	_unfinished_road_portals.at(first) = to_underlying(ROADTYPE_ROAD);
}

TEST_CASE_METHOD(RoadMouthFixture, "A road laid below the ground up to the tile of a mouth is a whole one there", "[underground][road-mouth]")
{
	const TileIndex first = TileXY(10, 10);
	BuildTunnel(first, Axis::X);
	for (uint n : {0u, LENGTH - 1}) CHECK(_buried_roads.at({0, At(first, Axis::X, n)}).bits == ROAD_X.base());
}

/** Everything that belongs to roads below the ground, to compare it. */
struct BelowGround {
	std::map<TileIndex, uint8_t> mouths = _unfinished_road_portals;
	std::map<std::pair<int, TileIndex>, int16_t> corners = _underground_corners;
	std::map<std::pair<int, TileIndex>, std::array<int, 7>> roads;
	std::vector<uint8_t> surface;

	BelowGround()
	{
		for (const auto &[key, road] : _buried_roads) {
			this->roads[key] = {road.bits, road.owner, road.roadtype, to_underlying(road.uphill), road.stop_kind, road.one_way.base(), road.IsDepot()};
		}
		for (TileIndex tile(0); tile != Map::Size(); ++tile) {
			this->surface.push_back(to_underlying(GetTileType(tile)));
			this->surface.push_back(IsNormalRoadTile(tile) ? GetRoadBits(tile, RoadTramType::Road).base() : 0);
			this->surface.push_back(TileHeight(tile));
		}
	}
	bool operator==(const BelowGround &) const = default;
};

class RoadTunnelCopyFixture : public RoadMouthFixture {
protected:
	static constexpr uint LEAD = 2; ///< Tiles of road before each mouth.
	static inline const TileIndex source = TileIndex{4 * 64 + 4}, target = TileIndex{30 * 64 + 30};

	AutoRestoreBackup<Money> terraform_price{_price[Price::Terraform], Money{70}};
	AutoRestoreBackup<Money> bus_price{_price[Price::BuildStationBus], Money{90}};
	AutoRestoreBackup<Money> depot_price{_price[Price::BuildDepotRoad], Money{110}};
	AutoRestoreBackup<bool> distant{_settings_game.station.distant_join_stations, true};
	AutoRestoreBackup<uint8_t> spread{_settings_game.station.station_spread, 12};

	static TileIndex Along(int n) { return TileAddXY(source, n, 2); }

	/** Give the land along the X axis a profile, the same over the whole width of the area that is copied. */
	static void Shape(TileIndex origin, std::span<const int> heights, int width = 6)
	{
		for (int x = 0; x < int(heights.size()); ++x) for (int y = 0; y <= width; ++y) SetTileHeight(TileAddXY(origin, x, y), heights[x]);
	}

	/** Road, mouth, road below, mouth, road. */
	void BuildLine(DisallowedRoadDirections one_way = {})
	{
		static constexpr std::array profile{0, 0, 0, 1, 1, 1, 1, 1, 0, 0, 0, 0};
		Shape(source, profile);
		REQUIRE(Mouth(Along(2)).Succeeded());
		REQUIRE(Mouth(Along(7)).Succeeded());
		REQUIRE(Command<Commands::BuildLongBuriedRoad>::Do(DoCommandFlag::Execute, Along(6), Along(3), to_underlying(ROADTYPE_ROAD),
				to_underlying(Axis::X), false, true, false, 0, one_way).Succeeded());
		REQUIRE(DragRoad(Along(0), Along(1), Axis::X).Succeeded());
		REQUIRE(DragRoad(Along(8), Along(9), Axis::X).Succeeded());
	}

	static Blueprint Copy(uint length = 10)
	{
		Blueprint bp;
		CopyAreaToBlueprint(TileArea(source, length, 5), bp);
		return bp;
	}

	/** Lift the land at the target to the shape of the copy, so that its lowest corner lies \a above the sea. */
	static void ShapeTarget(const Blueprint &turned, int above)
	{
		/* The copy ends at its outermost parts. Around it the land goes on as at its edge, for what is moved below the ground beside it. */
		for (int y = -3; y <= turned.height + 3; ++y) {
			for (int x = -3; x <= turned.width + 3; ++x) {
				const uint cx = Clamp<int>(x, 0, turned.width), cy = Clamp<int>(y, 0, turned.height);
				SetTileHeight(TileAddXY(target, x, y), above + turned.corner_heights[cy * (turned.width + 1) + cx]);
			}
		}
	}

	static CommandCost Paste(const BlueprintPasteData &data)
	{
		/* Over the wire and back, as in a network game. */
		std::vector<uint8_t> bytes;
		data.Serialise(BufferSerialisationRef(bytes));
		DeserialisationBuffer reader(bytes.data(), bytes.size());
		BlueprintPasteData sent;
		REQUIRE(sent.Deserialise(reader, {}));

		const BelowGround before;
		const CommandCost estimate = Command<Commands::PasteBlueprint>::Do({}, target, sent);
		REQUIRE(before == BelowGround());
		ClearBlueprintUndoStack();
		const CommandCost built = Command<Commands::PasteBlueprint>::Do(DoCommandFlag::Execute, target, sent);
		CHECK(built.Succeeded() == estimate.Succeeded());
		CHECK(built.GetCost() == estimate.GetCost());
		return built;
	}
};

TEST_CASE_METHOD(RoadTunnelCopyFixture, "Blueprint - a copy from the surface holds the tunnel, turned, mirrored and raised", "[blueprint][underground][road-mouth]")
{
	const DisallowedRoadDirections one_way = GENERATE(DisallowedRoadDirections{}, DisallowedRoadDirections{DisallowedRoadDirection::Northbound});
	BuildLine(one_way);
	const Blueprint bp = Copy();
	REQUIRE(bp.tunnel_mouths.size() == 2);
	REQUIRE(bp.tunnel_roads.size() == 4);
	CHECK(bp.roads.size() == 4);

	const uint8_t rotation = GENERATE(0, 1, 2, 3);
	const bool reflected = GENERATE(false, true);
	const int above = GENERATE(0, 3);
	const Blueprint turned = TransformBlueprint(bp, rotation, reflected);
	ShapeTarget(turned, above);
	const BelowGround before;

	BlueprintPasteOptions options;
	options.rotation = rotation;
	options.reflected = reflected;
	const auto data = PrepareBlueprintPaste(bp, options, INVALID_RAILTYPE);
	REQUIRE(Paste(data).Succeeded());
	CHECK(TakeBlueprintTunnelError().Succeeded());

	const Axis axis = rotation % 2 == 0 ? Axis::X : Axis::Y;
	for (const auto &mouth : turned.tunnel_mouths) {
		const TileIndex tile = TileAddXY(target, mouth.offset.x, mouth.offset.y);
		CHECK(_unfinished_road_portals.contains(tile));
		CHECK(IsTileOwner(tile, ours));
	}
	for (const auto &road : turned.tunnel_roads) {
		const TileIndex tile = TileAddXY(target, road.offset.x, road.offset.y);
		REQUIRE(_buried_roads.contains({above, tile}));
		CHECK(_buried_roads.at({above, tile}).bits == AxisToRoadBits(axis).base());
		CHECK(_buried_roads.at({above, tile}).one_way == road.one_way);
		CHECK(road.one_way.Any() == one_way.Any());
	}
	for (const auto &road : turned.roads) CHECK(GetRoadBits(TileAddXY(target, road.offset.x, road.offset.y), RoadTramType::Road) == road.bits);

	/* A copy of the copy is the same. */
	Blueprint again;
	CopyAreaToBlueprint(TileArea(target, turned.width, turned.height), again);
	CHECK(again.tunnel_mouths.size() == bp.tunnel_mouths.size());
	CHECK(again.tunnel_roads.size() == bp.tunnel_roads.size());

	Undo();
	CHECK(before == BelowGround());
	CHECK(GetBlueprintUndoRecord() == nullptr);
}

TEST_CASE_METHOD(RoadTunnelCopyFixture, "Blueprint - a tunnel between two heights is copied with its ramp", "[blueprint][underground][road-mouth]")
{
	static constexpr std::array profile{0, 1, 2, 3, 3, 3, 3, 2, 1, 1, 1};
	Shape(source, profile);
	const bool from_above = GENERATE(false, true);
	auto lay = [](int first, int last, int16_t level) {
		return Command<Commands::BuildLongBuriedRoad>::Do(DoCommandFlag::Execute, Along(last), Along(first), to_underlying(ROADTYPE_ROAD), to_underlying(Axis::X), false, true, false, level, DisallowedRoadDirections{});
	};
	REQUIRE(Mouth(Along(7)).Succeeded());
	if (from_above) {
		/* Down at once behind the upper mouth, where only the plane above can be dug down. */
		REQUIRE(CmdLevelUnderground(DoCommandFlag::Execute, TileAddXY(Along(6), 0, 1), Along(5), false, LevelMode::Lower, 1).Succeeded());
		REQUIRE(lay(6, 6, 1).Succeeded());
		REQUIRE(lay(5, 5, 0).Succeeded());
	} else {
		REQUIRE(Mouth(Along(0)).Succeeded());
		REQUIRE(CmdLevelUnderground(DoCommandFlag::Execute, TileAddXY(Along(4), 0, 1), Along(4), false, LevelMode::Raise, 0).Succeeded());
		REQUIRE(lay(1, 3, 0).Succeeded());
		REQUIRE(lay(4, 6, 1).Succeeded());
	}
	const TileIndex ramp = Along(from_above ? 6 : 3);
	REQUIRE(_buried_roads.at({0, ramp}).uphill == DiagDirection::SW);

	const Blueprint bp = Copy(8);
	REQUIRE(bp.tunnel_mouths.size() == (from_above ? 1 : 2));
	REQUIRE(bp.tunnel_roads.size() == (from_above ? 2 : 6));
	for (const auto &road : bp.tunnel_roads) CHECK(road.cut_above == from_above);

	const uint8_t rotation = GENERATE(0, 1, 2, 3);
	const bool reflected = GENERATE(false, true);
	const Blueprint turned = TransformBlueprint(bp, rotation, reflected);
	ShapeTarget(turned, 2);
	const BelowGround before;
	BlueprintPasteOptions options;
	options.rotation = rotation;
	options.reflected = reflected;
	REQUIRE(Paste(PrepareBlueprintPaste(bp, options, INVALID_RAILTYPE)).Succeeded());
	CHECK(TakeBlueprintTunnelError().Succeeded());
	uint ramps = 0;
	for (const auto &road : turned.tunnel_roads) {
		const std::pair<int, TileIndex> key{road.level + (from_above ? 2 : 2), TileAddXY(target, road.offset.x, road.offset.y)};
		REQUIRE(_buried_roads.contains(key));
		CHECK(_buried_roads.at(key).uphill == road.uphill);
		ramps += road.uphill != DiagDirection::Invalid;
	}
	CHECK(ramps == 1);
	Undo();
	CHECK(before == BelowGround());
}

TEST_CASE_METHOD(RoadTunnelCopyFixture, "Blueprint - a tunnel that cannot be built is left out as a whole, with the reason", "[blueprint][underground][road-mouth]")
{
	BuildLine();
	const Blueprint bp = Copy();
	auto data = PrepareBlueprintPaste(bp, {}, INVALID_RAILTYPE);
	const auto middle = [&]() {
		const auto &road = bp.tunnel_roads[2];
		return TileAddXY(target, road.offset.x, road.offset.y);
	}();
	StringID reason = INVALID_STRING_ID;
	bool others_built = true;

	SECTION("flat land") {
		reason = STR_ERROR_UNDERGROUND_PORTALS;
	}
	SECTION("slopes at other heights") {
		ShapeTarget(bp, 0);
		const auto &far_mouth = bp.tunnel_mouths[1];
		for (int x = 1; x <= 4; ++x) for (int y = -1; y <= 2; ++y) SetTileHeight(TileAddXY(target, far_mouth.offset.x + x, far_mouth.offset.y + y), 1);
		for (int x = -2; x <= 0; ++x) for (int y = -1; y <= 2; ++y) SetTileHeight(TileAddXY(target, far_mouth.offset.x + x, far_mouth.offset.y + y), 2);
		reason = STR_BLUEPRINT_ERROR_TUNNEL_HEIGHTS;
	}
	SECTION("slopes the other way round") {
		ShapeTarget(bp, 0);
		for (const auto &mouth : bp.tunnel_mouths) {
			for (int y = -1; y <= 2; ++y) {
				SetTileHeight(TileAddXY(target, mouth.offset.x, mouth.offset.y + y), mouth.uphill == DiagDirection::SW);
				SetTileHeight(TileAddXY(target, mouth.offset.x + 1, mouth.offset.y + y), mouth.uphill != DiagDirection::SW);
			}
		}
		reason = STR_ERROR_LAND_SLOPED_IN_WRONG_DIRECTION;
	}
	SECTION("a valley over the road") {
		ShapeTarget(bp, 0);
		SetTileHeight(middle, 0);
		reason = STR_ERROR_UNDERGROUND_COVER;
	}
	SECTION("somebody else's road below") {
		ShapeTarget(bp, 0);
		_current_company = theirs;
		REQUIRE(CmdBuriedRoad(DoCommandFlag::Execute, middle, middle, to_underlying(ROADTYPE_ROAD), ROAD_Y.base(), 0, false).Succeeded());
		_current_company = ours;
		reason = STR_ERROR_OWNED_BY;
	}
	SECTION("a ramp of ours that comes up to this level") {
		ShapeTarget(bp, 0);
		_buried_roads[{-1, middle}] = BuriedRoad{middle, -1, ROAD_X.base(), static_cast<uint8_t>(ours.base()), to_underlying(ROADTYPE_ROAD), DiagDirection::SW};
		reason = STR_ERROR_ANOTHER_TUNNEL_IN_THE_WAY;
	}
	SECTION("a building on the slope is not torn down") {
		ShapeTarget(bp, 0);
		const auto &mouth = bp.tunnel_mouths[1];
		const TileIndex slope = TileAddXY(target, mouth.offset.x, mouth.offset.y);
		MakeRoadNormal(slope, ROAD_X, ROADTYPE_ROAD, INVALID_ROADTYPE, TownID::Invalid(), ours, ours);
		reason = STR_ERROR_MUST_REMOVE_ROAD_FIRST;
	}
	SECTION("too little money for all of it") {
		ShapeTarget(bp, 0);
		Company::Get(ours)->money = 1500;
		reason = STR_ERROR_NOT_ENOUGH_CASH_REQUIRES_CURRENCY;
		others_built = false;
	}
	SECTION("the edge of the map") {
		const TileIndex edge = TileXY(Map::MaxX() - 5, 30);
		const auto mouths = _unfinished_road_portals;
		REQUIRE(Command<Commands::PasteBlueprint>::Do(DoCommandFlag::Execute, edge, data).Succeeded());
		CHECK(_unfinished_road_portals == mouths);
		CHECK(TakeBlueprintTunnelError().GetErrorMessage() == STR_ERROR_TOO_CLOSE_TO_EDGE_OF_MAP);
		return;
	}

	const BelowGround before;
	CHECK((TestBlueprintPaste(target, data).misfits == 0) == (reason == STR_ERROR_NOT_ENOUGH_CASH_REQUIRES_CURRENCY));
	const CommandCost estimate = Command<Commands::PasteBlueprint>::Do({}, target, data);
	ClearBlueprintUndoStack();
	const CommandCost built = Command<Commands::PasteBlueprint>::Do(DoCommandFlag::Execute, target, data);
	const BelowGround after;
	CHECK(after.mouths == before.mouths);
	CHECK(after.roads == before.roads);
	CHECK(after.corners == before.corners);
	const TileIndex lead = TileAddXY(target, 0, 0);
	if (others_built) {
		REQUIRE(built.Succeeded());
		CHECK(IsNormalRoadTile(lead));
		CHECK(built.GetCost() == estimate.GetCost());
		CHECK(TakeBlueprintTunnelError().GetErrorMessage() == reason);
		CHECK(TakeBlueprintTunnelError().Succeeded());
		Undo();
		CHECK(before == BelowGround());
	} else {
		CHECK(built.GetErrorMessage() == reason);
	}
}

TEST_CASE_METHOD(RoadTunnelCopyFixture, "Blueprint - a tunnel brings its stop and its depot along", "[blueprint][underground][road-mouth]")
{
	BuildLine();
	const TileIndex stop = Along(4), junction = Along(5), depot = TileAddXY(junction, 0, 1);
	REQUIRE(Command<Commands::BuriedRoadStation>::Do(DoCommandFlag::Execute, stop, stop, 0, 1, to_underlying(ROADTYPE_ROAD), to_underlying(RoadStopType::Bus),
			to_underlying(DiagDirection::SW), false, ROADSTOP_CLASS_DFLT, 0, NEW_STATION).Succeeded());
	REQUIRE(CmdBuriedRoad(DoCommandFlag::Execute, junction, junction, to_underlying(ROADTYPE_ROAD), ROAD_SE.base(), 0, false).Succeeded());
	REQUIRE(Command<Commands::BuildBuriedRoadDepot>::Do(DoCommandFlag::Execute, depot, 0, ROADTYPE_ROAD, DiagDirection::NW).Succeeded());

	const Blueprint bp = Copy();
	REQUIRE(bp.tunnel_stops.size() == 1);
	REQUIRE(bp.tunnel_depots.size() == 1);
	REQUIRE(bp.tunnel_roads.size() == 4);
	ShapeTarget(bp, 1);
	const BelowGround before;

	const bool with_stations = GENERATE(true, false);
	BlueprintPasteOptions options;
	options.with_stations = with_stations;
	REQUIRE(Paste(PrepareBlueprintPaste(bp, options, INVALID_RAILTYPE)).Succeeded());
	const auto at = [&](TileIndexDiffC offset) { return TileAddXY(target, offset.x, offset.y); };
	const TileIndex new_stop = at(bp.tunnel_stops[0].stop.offset);
	CHECK((GetBuriedRoadStop(new_stop, 1) != nullptr) == with_stations);
	CHECK(_buried_roads.at({1, new_stop}).bits == ROAD_X.base());
	if (with_stations) CHECK(_buried_roads.at({1, new_stop}).facility != _buried_roads.at({0, stop}).facility);
	CHECK(FindBuriedRoadDepot(at(bp.tunnel_depots[0].depot.offset), 1) != nullptr);
	CHECK(ValidateBuriedRoadDepots());
	Undo();
	CHECK(before == BelowGround());
	CHECK(GetBuriedRoadStop(stop, 0) != nullptr);
}

TEST_CASE_METHOD(RoadTunnelCopyFixture, "A station below the ground has its bounds again after loading", "[underground][road-mouth]")
{
	BuildLine();
	const TileIndex stop = Along(4);
	REQUIRE(Command<Commands::BuriedRoadStation>::Do(DoCommandFlag::Execute, stop, stop, 0, 1, to_underlying(ROADTYPE_ROAD), to_underlying(RoadStopType::Bus),
			to_underlying(DiagDirection::SW), false, ROADSTOP_CLASS_DFLT, 0, NEW_STATION).Succeeded());
	Station *st = Station::Get(StationID{_buried_roads.at({0, stop}).facility});
	const Rect bounds = st->rect;
	/* Loading finds the tiles of a station on the map, and a stop below the ground is not there. */
	st->rect.MakeEmpty();
	AfterLoadStations();
	CHECK(st->rect.left == bounds.left);
	CHECK(st->rect.right == bounds.right);
	CHECK(st->rect.top == bounds.top);
	CHECK(st->rect.bottom == bounds.bottom);
	CHECK_FALSE(st->rect.IsEmpty());
}

TEST_CASE_METHOD(RoadTunnelCopyFixture, "A station that loses a stop below the ground is the same as after loading", "[underground][road-mouth]")
{
	BuildLine();
	const auto stop = [](TileIndex tile, StationID station, bool remove) {
		return Command<Commands::BuriedRoadStation>::Do(DoCommandFlag::Execute, tile, tile, 0, 1, to_underlying(ROADTYPE_ROAD), to_underlying(RoadStopType::Bus),
				to_underlying(DiagDirection::SW), remove, ROADSTOP_CLASS_DFLT, 0, station).Succeeded();
	};
	REQUIRE(stop(Along(4), NEW_STATION, false));
	Station *st = Station::Get(StationID{_buried_roads.at({0, Along(4)}).facility});
	SECTION("Another stop is left") {
		REQUIRE(stop(Along(5), st->index, false));
		REQUIRE(stop(Along(4), StationID::Invalid(), true));
		CHECK(st->buried_level == INT16_MIN); // Only a platform sets it.
		CHECK(st->buried_road_levels.size() == 1);
	}
	SECTION("A platform on the same level is left") {
		const TileIndex platform = TileAddXY(Along(4), 0, 1);
		REQUIRE(Command<Commands::BuriedFacility>::Do(DoCommandFlag::Execute, platform, platform, 0, Axis::X, STAT_CLASS_DFLT, 0, RAILTYPE_RAIL,
				st->index, false, INVALID_TRACK).Succeeded());
		REQUIRE(stop(Along(4), StationID::Invalid(), true));
		CHECK(st->buried_level == 0);
		CHECK(st->buried_road_levels.empty());
	}
	CHECK(st->buried_levels.size() == 1);

	/* A player who joins a network game loads it, and is refused when anything here differs. */
	const DerivedStateDigest running = ComputeDerivedStateDigest();
	st->rect.MakeEmpty();
	st->bus_station.Clear();
	st->buried_road_levels.clear();
	AfterLoadStations();
	RebuildBuriedRoadFacilities();
	Station::RecomputeCatchmentForAll();
	CHECK(running.DifferenceSummary(ComputeDerivedStateDigest()) == "none");
}

TEST_CASE_METHOD(RoadTunnelCopyFixture, "A ramp of a pasted tunnel does not bend the track that lies beside it", "[blueprint][underground][road-mouth]")
{
	const TileIndex track = TileXY(30, 30);
	constexpr int16_t level = -3;
	REQUIRE(CmdBuriedTrack(DoCommandFlag::Execute, track, track, RAILTYPE_RAIL, TRACK_X, level, false).Succeeded());
	const std::map<TileIndex, int16_t> corners{{track, level + 1}, {TileAddXY(track, 0, 1), level + 1}};
	std::vector<UndergroundCornerChange> changes;
	/* Already the test has to say so, or the tunnel would stop half-way. */
	CHECK(ShapeUndergroundCorners({}, level, corners, changes).GetErrorMessage() == STR_ERROR_UNDERGROUND_NO_CLEARANCE);

	REQUIRE(CmdBuriedTrack(DoCommandFlag::Execute, track, track, RAILTYPE_RAIL, TRACK_X, level, true).Succeeded());
	CHECK(ShapeUndergroundCorners({}, level, corners, changes).Succeeded());
}

TEST_CASE_METHOD(RoadTunnelCopyFixture, "Blueprint - land that is shaped for the copy gets the tunnel too", "[blueprint][underground][road-mouth]")
{
	BuildLine();
	const Blueprint bp = Copy();
	BlueprintPasteOptions options;
	options.terraform_mode = BlueprintTerraformMode::Full;
	options.height_offset = GENERATE(0, 2);
	const auto data = PrepareBlueprintPaste(bp, options, INVALID_RAILTYPE);
	const Money price = 6 * (_price[Price::BuildTunnel] + RoadBuildCost(ROADTYPE_ROAD));
	CHECK(Command<Commands::PasteBlueprint>::Do({}, target, data).GetCost() >= price);
	CHECK(TestBlueprintPaste(target, data).misfits == 0);
	REQUIRE(Paste(data).Succeeded());
	CHECK(TakeBlueprintTunnelError().Succeeded());
	for (const auto &mouth : bp.tunnel_mouths) CHECK(_unfinished_road_portals.contains(TileAddXY(target, mouth.offset.x, mouth.offset.y)));
	for (const auto &road : bp.tunnel_roads) CHECK(_buried_roads.contains({options.height_offset, TileAddXY(target, road.offset.x, road.offset.y)}));
}

TEST_CASE_METHOD(RoadTunnelCopyFixture, "Blueprint - a tunnel that cannot be built costs nothing and leaves the land as it was", "[blueprint][underground][road-mouth]")
{
	BuildLine();
	const Blueprint bp = Copy();
	BlueprintPasteOptions options;
	options.terraform_mode = BlueprintTerraformMode::Minimal;
	const auto data = PrepareBlueprintPaste(bp, options, INVALID_RAILTYPE);
	const uint tunnel_pieces = static_cast<uint>(bp.tunnel_mouths.size() + bp.tunnel_roads.size());

	/* The slopes for the two ends could be made, but there is no hill between them. */
	const bool hill = GENERATE(false, true);
	if (hill) {
		ShapeTarget(bp, 0);
		/* Now only the slope of the first mouth has to be made. */
		const auto &mouth = bp.tunnel_mouths[0];
		for (int y = 0; y <= 1; ++y) SetTileHeight(TileAddXY(target, mouth.offset.x + (mouth.uphill == DiagDirection::SW), mouth.offset.y + y), 0);
	}
	std::vector<uint> heights;
	for (TileIndex tile(0); tile < Map::Size(); ++tile) heights.push_back(TileHeight(tile));

	const BlueprintFit fit = TestBlueprintPaste(target, data);
	const CommandCost built = Command<Commands::PasteBlueprint>::Do(DoCommandFlag::Execute, target, data);
	CHECK(built.GetCost() == fit.cost);
	if (hill) {
		CHECK(fit.misfits == 0);
		CHECK(TakeBlueprintTunnelError().Succeeded());
		for (const auto &mouth : bp.tunnel_mouths) CHECK(_unfinished_road_portals.contains(TileAddXY(target, mouth.offset.x, mouth.offset.y)));
		CHECK(fit.cost >= 2 * _price[Price::Terraform]);
		return;
	}
	CHECK(fit.misfits == tunnel_pieces);
	CHECK(TakeBlueprintTunnelError().Failed());
	for (TileIndex tile(0); tile < Map::Size(); ++tile) {
		if (TileHeight(tile) != heights[tile.base()]) FAIL("The land was shaped at " << TileX(tile) << " x " << TileY(tile));
	}
	uint road_bits = 0;
	for (const auto &road : bp.roads) road_bits += CountBits(road.bits.base());
	CHECK(fit.cost == road_bits * RoadBuildCost(ROADTYPE_ROAD));
	for (const auto &mouth : bp.tunnel_mouths) CHECK(fit.blocked[mouth.offset.y * bp.width + mouth.offset.x]);
}

TEST_CASE_METHOD(RoadTunnelCopyFixture, "Blueprint - only our tunnels that open in the area are copied", "[blueprint][underground][road-mouth]")
{
	BuildLine();
	SECTION("a road below that is not reached from here") {
		REQUIRE(CmdBuriedRoad(DoCommandFlag::Execute, Along(4), Along(4), to_underlying(ROADTYPE_ROAD), ROAD_Y.base(), -3, false).Succeeded());
		CHECK(Copy().tunnel_roads.size() == 4);
	}
	SECTION("one end of a tunnel comes with the road up to the edge") {
		const Blueprint bp = Copy(5);
		CHECK(bp.tunnel_mouths.size() == 1);
		CHECK(bp.tunnel_roads.size() == 2);
	}
	SECTION("the tunnel of others") {
		_local_company = theirs;
		CHECK_FALSE(Copy().HasTunnels());
	}
	SECTION("the filter for roads") {
		BlueprintPasteOptions options;
		options.paste_road = false;
		CHECK(PrepareBlueprintPaste(Copy(), options, INVALID_RAILTYPE).blueprint.IsEmpty());
	}
	SECTION("the view below the ground copies its own level as before") {
		AutoRestoreBackup<bool> view{_underground_rail_view, true};
		AutoRestoreBackup<int> slice{_rail_slice_level, 0};
		const Blueprint bp = Copy();
		CHECK_FALSE(bp.HasTunnels());
		CHECK(bp.roads.size() == 8);
	}
}

TEST_CASE_METHOD(RoadTunnelCopyFixture, "Blueprint - only a copy with a tunnel needs the version thirteen format", "[blueprint][underground][road-mouth]")
{
	BuildLine();
	Blueprint bp = Copy();
	auto send = [&](Blueprint &read) {
		std::vector<uint8_t> bytes;
		SerialiseBlueprint(BufferSerialisationRef(bytes), bp);
		uint16_t marker = 0;
		DeserialisationBuffer prefix(bytes.data(), bytes.size());
		prefix.Recv_generic(marker);
		DeserialisationBuffer reader(bytes.data(), bytes.size());
		return std::pair{marker, DeserialiseBlueprint(reader, read, {})};
	};
	Blueprint read;
	CHECK(send(read) == std::pair{uint16_t{UINT16_MAX - 9}, true});
	REQUIRE(read.tunnel_roads.size() == bp.tunnel_roads.size());
	CHECK(read.tunnel_roads[0].bits == bp.tunnel_roads[0].bits);
	CHECK(read.tunnel_mouths[1].uphill == bp.tunnel_mouths[1].uphill);

	SECTION("without") {
		bp.tunnel_mouths.clear();
		bp.tunnel_roads.clear();
		CHECK(send(read) == std::pair{uint16_t{UINT16_MAX - 5}, true});
		CHECK_FALSE(read.HasTunnels());
	}
	SECTION("a place outside") {
		bp.tunnel_roads[0].offset.x = static_cast<int16_t>(bp.width);
		CHECK_FALSE(send(read).second);
	}
	SECTION("a level that does not exist") {
		bp.tunnel_mouths[0].level = -17;
		CHECK_FALSE(send(read).second);
	}
	SECTION("a direction that does not exist") {
		bp.tunnel_mouths[0].uphill = static_cast<DiagDirection>(7);
		CHECK_FALSE(send(read).second);
	}
	SECTION("a type of road that does not exist") {
		bp.tunnel_roads[0].roadtype = INVALID_ROADTYPE;
		CHECK_FALSE(send(read).second);
	}
	SECTION("road that belongs to no mouth is not built") {
		for (auto &road : bp.tunnel_roads) road.tunnel = 9;
		ShapeTarget(bp, 0);
		REQUIRE(Paste(PrepareBlueprintPaste(bp, {}, INVALID_RAILTYPE)).Succeeded());
		CHECK(_buried_roads.size() == 4);
	}
}

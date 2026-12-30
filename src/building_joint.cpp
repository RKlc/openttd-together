/*
 * This file is part of OpenTTD.
 * OpenTTD is free software; you can redistribute it and/or modify it under the terms of the GNU General Public License as published by the Free Software Foundation, version 2.
 * OpenTTD is distributed in the hope that it will be useful, but WITHOUT ANY WARRANTY; without even the implied warranty of MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.
 * See the GNU General Public License for more details. You should have received a copy of the GNU General Public License along with OpenTTD. If not, see <https://www.gnu.org/licenses/old-licenses/gpl-2.0>.
 */

/**
 * @file building_joint.cpp Joins a building to the road or track in front of it, also when a vehicle is in the way at that moment.
 *
 * After a player has built a depot, a stop, a tunnel or a bridge, the piece that joins it to the road or track in front of it is laid in the name of the player. That is an order of its
 * own, and it is refused while a vehicle stands or drives there. It must not be forgotten then, for nobody sees that the piece is missing, and vehicles with an order to go there look for
 * the way in for ever. So the order is given again until the tile is free. Where the piece can never be laid, the player is told.
 * Below the ground nothing is in the way of a new piece, so there it is laid at once.
 *
 * A depot or a stop may also stand first, and the road comes later: it is joined when the player draws a road past its open side. And a depot that vehicles are sent to is joined when it
 * gets into their orders. For the depots of older worlds that is made up for when the world is opened.
 *
 * All of this happens in the program of the player who built it. The other players in a network game get nothing but ordinary orders.
 */

#include "stdafx.h"
#include "building_joint.h"

#include "command_func.h"
#include "company_func.h"
#include "depot_base.h"
#include "depot_map.h"
#include "depot_plan.h"
#include "error.h"
#include "game_recording.h"
#include "gfx_func.h"
#include "network/network.h"
#include "newgrf_roadstop.h"
#include "openttd.h"
#include "order_base.h"
#include "rail_cmd.h"
#include "rail_map.h"
#include "road_cmd.h"
#include "road_func.h"
#include "road_map.h"
#include "settings_type.h"
#include "station_base.h"
#include "station_map.h"
#include "strings_func.h"
#include "tile_map.h"
#include "timer/timer.h"
#include "timer/timer_window.h"
#include "track_func.h"
#include "underground_road.h"
#include "underground_road_cmd.h"
#include "vehicle_base.h"

#include "table/strings.h"

#include <algorithm>
#include <memory>
#include <ranges>
#include <vector>

#include "safeguards.h"

static constexpr TimerWindow::TPeriod RETRY_INTERVAL{250}; ///< How often the piece is tried again. A vehicle in dense traffic leaves a tile free for less than a second.
static constexpr uint TRIES_BEFORE_NOTICE = 40; ///< After so many tries, about ten seconds, the player gets to know that the piece is missing.
static constexpr uint TRIES_WHILE_SENT = 8; ///< For so many tries an order that was sent to the server is given time to come back.
static constexpr uint MOST_ORDERS_AT_ONCE = 4; ///< So many orders are sent to the server at a time. It ends the connection to a player of whom too many are waiting.

/** The piece of road or track that joins a building to what is in front of it. */
class BuildingJoint {
public:
	const TileIndex building; ///< The building.
	const DiagDirection side; ///< The side of it that is joined.
	const TileIndex front; ///< The tile before that side, where the piece goes.
	const int16_t level; ///< Its level below the ground, or #ON_THE_GROUND.
	const uint kind; ///< Tells the pieces on the same side of a building apart.

	static constexpr int16_t ON_THE_GROUND = INT16_MIN;

	BuildingJoint(TileIndex building, DiagDirection side, int16_t level, uint kind) : building(building), side(side), front(TileAddByDiagDir(building, side)), level(level), kind(kind) {}
	virtual ~BuildingJoint() = default;

	/** Is this another piece for the same building? */
	bool IsForSameBuilding(const BuildingJoint &other) const { return this->building == other.building && this->level == other.level; }
	/** Is this the very same piece? */
	bool IsSame(const BuildingJoint &other) const { return this->IsForSameBuilding(other) && this->side == other.side && this->kind == other.kind; }

	/** Does the building still stand there, with a road or track in front of it that it can be joined to? */
	virtual bool IsWanted() const = 0;
	/** Is the piece there? */
	virtual bool IsLaid() const = 0;
	/** Is the building joined to something, if not by this piece then by another one? */
	virtual bool IsReachable() const = 0;
	/** What would be said if the piece were laid now? */
	virtual CommandCost Test() const = 0;
	/** Give the order to lay it. */
	virtual void Lay() const = 0;
	/** What the player is told if the piece can never be laid. */
	virtual StringID GetRefusal() const = 0;
	/** What the player is told if it takes long. */
	virtual StringID GetNotice() const = 0;
};

/**
 * Ask whether a command is possible, without giving it.
 * @param args The arguments of the command.
 * @return What it would cost, or why it is refused.
 */
template <Commands Tcmd, typename... Targs>
static CommandCost TestCommand(Targs... args)
{
	return Command<Tcmd>::Do(CommandFlagsToDCFlags(GetCommandFlags<Tcmd>()), args...);
}

/**
 * Does a stop want no road but the one that the player leads to it?
 * @param spec Its design, or \c nullptr.
 * @return Whether it does.
 */
static bool IsLeftAlone(const RoadStopSpec *spec)
{
	return spec != nullptr && spec->flags.Test(RoadStopSpecFlag::NoAutoRoadConnection);
}

/** A piece of road. */
class RoadJoint : public BuildingJoint {
	const RoadType roadtype; ///< The kind of road of the building.
	const TileType type; ///< What the building is.
	const bool depot; ///< Whether it is a depot.
	const Owner owner; ///< Whose it is.

	RoadBits GetPiece() const { return DiagDirToRoadBits(ReverseDiagDir(this->side)); }
	RoadTramType GetSort() const { return GetRoadTramType(this->roadtype); }

public:
	RoadJoint(TileIndex building, DiagDirection side, RoadType roadtype) :
			BuildingJoint(building, side, ON_THE_GROUND, to_underlying(roadtype)), roadtype(roadtype), type(GetTileType(building)), depot(IsRoadDepotTile(building)), owner(GetTileOwner(building)) {}

	StringID GetRefusal() const override { return STR_ERROR_CAN_T_JOIN_TO_ROAD; }
	StringID GetNotice() const override { return STR_ERROR_NOT_JOINED_TO_ROAD_YET; }

	bool IsWanted() const override
	{
		return IsTileType(this->building, this->type) && IsRoadDepotTile(this->building) == this->depot && IsTileOwner(this->building, this->owner) &&
				GetAnyRoadBits(this->building, this->GetSort()).All(DiagDirToRoadBits(this->side)) &&
				IsValidTile(this->front) && GetAnyRoadBits(this->front, this->GetSort()).Any();
	}

	bool IsLaid() const override { return GetAnyRoadBits(this->front, this->GetSort()).All(this->GetPiece()); }

	bool IsReachable() const override
	{
		for (DiagDirection dir : EnumRange(DiagDirection::End)) {
			if (!GetAnyRoadBits(this->building, this->GetSort()).All(DiagDirToRoadBits(dir))) continue;
			const TileIndex next = TileAddByDiagDir(this->building, dir);
			if (IsValidTile(next) && GetAnyRoadBits(next, this->GetSort()).All(DiagDirToRoadBits(ReverseDiagDir(dir)))) return true;
		}
		return false;
	}

	CommandCost Test() const override { return TestCommand<Commands::BuildRoad>(this->front, this->GetPiece(), this->roadtype, DisallowedRoadDirections{}, TownID::Invalid(), BuildRoadFlags::None); }
	void Lay() const override { Command<Commands::BuildRoad>::Post(this->front, this->GetPiece(), this->roadtype, {}, TownID::Invalid(), BuildRoadFlags::None); }
};

/**
 * Get the sides on which vehicles drive into a depot or stop below the ground.
 * @param building The depot or stop.
 * @return The sides.
 */
static RoadBits GetOpenSides(const BuriedRoad &building)
{
	if (building.IsDepot()) return DiagDirToRoadBits(building.depot_facing);
	switch (building.stop_kind) {
		case 1: return AxisToRoadBits(static_cast<Axis>(building.stop_axis));
		case 2: return DiagDirToRoadBits(building.bay_dir);
		default: return {};
	}
}

/**
 * Get the design of a stop below the ground.
 * @param building The stop, or something else.
 * @return Its design, or \c nullptr if it has none of its own.
 */
static const RoadStopSpec *GetStopSpec(const BuriedRoad &building)
{
	const Station *st = building.stop_kind == 0 ? nullptr : Station::GetIfValid(StationID{building.facility});
	return st == nullptr || building.stop_specindex >= st->roadstop_speclist.size() ? nullptr : st->roadstop_speclist[building.stop_specindex].spec;
}

/** A piece of road below the ground. */
class BuriedRoadJoint : public BuildingJoint {
	/**
	 * Get the road on this level.
	 * @param tile Where.
	 * @return The road, or \c nullptr.
	 */
	const BuriedRoad *GetRoad(TileIndex tile) const
	{
		if (!IsValidTile(tile)) return nullptr;
		const auto it = _buried_roads.find({this->level, tile});
		return it == _buried_roads.end() || it->second.bits == 0 ? nullptr : &it->second;
	}

	RoadBits GetPiece() const { return DiagDirToRoadBits(ReverseDiagDir(this->side)); }

	bool IsJoined(DiagDirection side) const { return CanConnectToBuriedRoad(this->building, side, this->level, this->GetRoad(this->building)->roadtype); }

public:
	BuriedRoadJoint(TileIndex building, int16_t level, DiagDirection side) : BuildingJoint(building, side, level, 0) {}

	StringID GetRefusal() const override { return STR_ERROR_CAN_T_JOIN_TO_ROAD; }
	StringID GetNotice() const override { return STR_ERROR_NOT_JOINED_TO_ROAD_YET; }

	bool IsWanted() const override
	{
		const BuriedRoad *own = this->GetRoad(this->building);
		return own != nullptr && own->owner == _local_company.base() && GetOpenSides(*own).All(DiagDirToRoadBits(this->side)) && !IsLeftAlone(GetStopSpec(*own)) && this->GetRoad(this->front) != nullptr;
	}

	bool IsLaid() const override { return this->IsJoined(this->side); }

	bool IsReachable() const override
	{
		const RoadBits open = GetOpenSides(*this->GetRoad(this->building));
		for (DiagDirection side : EnumRange(DiagDirection::End)) {
			if (open.All(DiagDirToRoadBits(side)) && this->IsJoined(side)) return true;
		}
		return false;
	}

	CommandCost Test() const override
	{
		return TestCommand<Commands::BuriedRoad>(this->front, this->front, this->GetRoad(this->building)->roadtype, this->GetPiece().base(), this->level, false, DisallowedRoadDirections{});
	}

	void Lay() const override
	{
		Command<Commands::BuriedRoad>::Post(this->front, this->front, this->GetRoad(this->building)->roadtype, this->GetPiece().base(), this->level, false, DisallowedRoadDirections{});
	}
};

/** One of the three pieces of track that can lead out of a train depot. */
class TrackJoint : public BuildingJoint {
	const RailType railtype; ///< The kind of track of the depot.
	const uint8_t piece; ///< Which of the three it is: the straight one is the second.

	Track GetPiece() const { return _place_depot_extra_track[this->piece][this->side]; }
	/** Which tracks there have to be already for this piece to lead anywhere? */
	TrackBits GetNeeded() const { return DiagdirReachesTracks(_place_depot_extra_dir[this->piece][this->side]); }
	/** Does it lead straight to another tile, which may have a depot of its own? */
	bool IsStraight() const { return this->piece == 1; }

	static BuildRailTrackFlags GetFlags() { return _settings_client.gui.auto_remove_signals ? BuildRailTrackFlags::AutoRemoveSignals : BuildRailTrackFlags::None; }

public:
	TrackJoint(TileIndex building, DiagDirection side, RailType railtype, uint8_t piece) :
			BuildingJoint(building, side, ON_THE_GROUND, to_underlying(railtype) * static_cast<uint>(_place_depot_extra_track.size()) + piece), railtype(railtype), piece(piece) {}

	StringID GetRefusal() const override { return STR_ERROR_CAN_T_JOIN_TO_TRACK; }
	StringID GetNotice() const override { return STR_ERROR_NOT_JOINED_TO_TRACK_YET; }

	bool IsWanted() const override
	{
		if (!IsRailDepotTile(this->building) || !IsTileOwner(this->building, _local_company) || GetRailDepotDirection(this->building) != this->side) return false;
		if (!IsValidTile(this->front) || !IsTileType(this->front, TileType::Railway) || IsRailDepotTile(this->front)) return false;
		if (!IsTileOwner(this->front, _local_company)) return false;
		if ((GetTrackBits(this->front) & this->GetNeeded()) == TRACK_BIT_NONE) return false;
		if (!this->IsStraight()) return true;
		const TileIndex across = TileAddByDiagDir(this->front, this->side);
		return !IsValidTile(across) || !IsRailDepotTile(across);
	}

	bool IsLaid() const override { return HasTrack(this->front, this->GetPiece()); }
	bool IsReachable() const override { return (GetTrackBits(this->front) & DiagdirReachesTracks(this->side)) != TRACK_BIT_NONE; }
	CommandCost Test() const override { return TestCommand<Commands::BuildRail>(this->front, this->railtype, this->GetPiece(), GetFlags()); }
	void Lay() const override { Command<Commands::BuildRail>::Post(this->front, this->railtype, this->GetPiece(), GetFlags()); }
};

/** A piece that is not there yet. */
struct WaitingJoint {
	std::unique_ptr<BuildingJoint> joint; ///< The piece.
	CompanyID company; ///< The company of the player who built it.
	uint sent = 0; ///< For how many more tries the order may be on its way.
	uint refused = 0; ///< How often something was in the way.
	bool quiet = false; ///< Whether the player is told nothing about it.
	bool told = false; ///< Whether the player knows that the building is not joined yet.
};

static std::vector<WaitingJoint> _waiting_joints; ///< What still has to be joined.
static uint _orders_sent = 0; ///< How many orders have been sent to the server since the last try.
static CompanyID _depots_looked_at = CompanyID::Invalid(); ///< The company whose depots have been looked at since this world was opened.

/** Forget everything that still has to be joined. */
void ClearBuildingJoints()
{
	_waiting_joints.clear();
	_depots_looked_at = CompanyID::Invalid();
}

/**
 * Get the number of pieces that are not there yet.
 * @return The number.
 */
size_t CountWaitingBuildingJoints()
{
	return _waiting_joints.size();
}

/**
 * Will what is in the way go away by itself?
 * @param refusal The reason why the piece cannot be laid.
 * @return Whether it makes sense to wait.
 */
static bool IsPassing(const CommandCost &refusal)
{
	static constexpr StringID passing[] = {STR_ERROR_TRAIN_IN_THE_WAY, STR_ERROR_ROAD_VEHICLE_IN_THE_WAY, STR_ERROR_ROAD_WORKS_IN_PROGRESS};
	return std::ranges::find(passing, refusal.GetErrorMessage()) != std::end(passing);
}

/** May anything be built now? While a game is paused that depends on a setting. */
static bool IsBuildingAllowedNow()
{
	return _pause_mode.None() || IsCommandAllowedWhilePaused(Commands::BuildRoad);
}

/**
 * Tell the player about a piece that is missing.
 * @param joint The piece.
 * @param message What to tell.
 * @param refusal Why it is missing.
 */
static void TellAboutJoint(const BuildingJoint &joint, StringID message, CommandCost &refusal)
{
	ShowErrorMessage(GetEncodedString(message), TileX(joint.building) * TILE_SIZE, TileY(joint.building) * TILE_SIZE, refusal);
}

/**
 * Give the order to lay a piece, unless the server has enough to do with those that were given just now.
 * @param joint The piece.
 * @return Whether the order was given.
 */
static bool GiveOrder(const BuildingJoint &joint)
{
	if (_networking && !_network_server && _orders_sent++ >= MOST_ORDERS_AT_ONCE) return false;
	joint.Lay();
	return true;
}

/**
 * Try to lay a piece that is not there yet.
 * @param joints All pieces that are not there yet.
 * @param waiting The one to try.
 * @return Whether it has to be tried again.
 */
static bool TryWaitingJoint(std::vector<WaitingJoint> &joints, WaitingJoint &waiting)
{
	const BuildingJoint &joint = *waiting.joint;
	if (waiting.company != _local_company || !joint.IsWanted() || joint.IsLaid()) return false;
	if (!IsBuildingAllowedNow()) return true;

	auto same_building = std::views::filter(joints, [&joint](const WaitingJoint &other) { return other.joint->IsForSameBuilding(joint); });

	CommandCost refusal = joint.Test();
	if (refusal.Succeeded()) {
		if (waiting.sent > 0) {
			waiting.sent--;
		} else if (GiveOrder(joint)) {
			waiting.sent = TRIES_WHILE_SENT;
		}
		return true;
	}

	if (!IsPassing(refusal)) {
		/* Another piece may still do. */
		if (!waiting.quiet && !joint.IsReachable() && std::ranges::distance(same_building) == 1) TellAboutJoint(joint, joint.GetRefusal(), refusal);
		return false;
	}

	/* While the game is paused nothing drives away. */
	if (_pause_mode.None()) waiting.refused++;
	if (waiting.refused >= TRIES_BEFORE_NOTICE && !waiting.quiet && !waiting.told && !joint.IsReachable()) {
		TellAboutJoint(joint, joint.GetNotice(), refusal);
		for (WaitingJoint &other : same_building) other.told = true;
	}
	return true;
}

/**
 * Lay a piece now, or as soon as that is possible.
 * @param joint The piece.
 * @param quiet Whether the player is told nothing when it takes long or cannot be done.
 */
static void Join(std::unique_ptr<BuildingJoint> joint, bool quiet = false)
{
	if (!joint->IsWanted() || joint->IsLaid()) return;

	/* Many vehicles can have orders to the same depot. */
	auto same = std::ranges::find_if(_waiting_joints, [&joint](const WaitingJoint &other) { return other.company == _local_company && other.joint->IsSame(*joint) && other.joint->IsWanted(); });
	if (same != _waiting_joints.end()) {
		same->quiet &= quiet;
		return;
	}

	const bool given = !_shift_pressed && IsBuildingAllowedNow() && GiveOrder(*joint);
	/* In a network game the order has only been sent. */
	if (joint->IsWanted() && !joint->IsLaid()) _waiting_joints.push_back({std::move(joint), _local_company, _networking && given ? TRIES_WHILE_SENT : 0, 0, quiet});
}

/**
 * Join a new building to the road in front of it.
 * @param building A tile of the building.
 * @param side The side of it that is joined.
 * @param roadtype The kind of road of the building.
 */
void JoinToRoad(TileIndex building, DiagDirection side, RoadType roadtype)
{
	Join(std::make_unique<RoadJoint>(building, side, roadtype));
}

/**
 * Join a new train depot to the tracks in front of it.
 * @param building The tile of the depot.
 * @param side The side with the gate.
 * @param railtype The kind of track of the depot.
 */
void JoinToTrack(TileIndex building, DiagDirection side, RailType railtype)
{
	for (uint8_t piece = 0; piece < _place_depot_extra_track.size(); piece++) Join(std::make_unique<TrackJoint>(building, side, railtype, piece));
}

/**
 * Join a new depot or stop below the ground to the road in front of it.
 * @param building The tile of the building.
 * @param level Its level.
 */
void JoinToBuriedRoad(TileIndex building, int16_t level)
{
	const auto it = _buried_roads.find({level, building});
	if (it == _buried_roads.end()) return;
	const RoadBits open = GetOpenSides(it->second);
	for (DiagDirection side : EnumRange(DiagDirection::End)) {
		if (open.All(DiagDirToRoadBits(side))) Join(std::make_unique<BuriedRoadJoint>(building, level, side));
	}
}

/**
 * The player has drawn a road. Join the depots and stops that stood there before it, with their open side to the road, and that nothing leads to yet.
 * @param start Where the road begins.
 * @param end Where it ends.
 */
void JoinBuildingsToNewRoad(TileIndex start, TileIndex end)
{
	for (TileIndex road : TileArea(start, end)) {
		for (DiagDirection side : EnumRange(DiagDirection::End)) {
			const TileIndex building = TileAddByDiagDir(road, ReverseDiagDir(side));
			if (!IsValidTile(building) || (!IsRoadDepotTile(building) && !IsStationRoadStopTile(building)) || !IsTileOwner(building, _local_company)) continue;
			if (IsStationRoadStopTile(building) && IsLeftAlone(GetRoadStopSpec(building))) continue;
			for (RoadTramType sort : {RoadTramType::Road, RoadTramType::Tram}) {
				if (!HasTileRoadType(building, sort)) continue;
				auto joint = std::make_unique<RoadJoint>(building, side, GetRoadType(building, sort));
				if (!joint->IsReachable()) Join(std::move(joint));
			}
		}
	}
}

/**
 * The same below the ground.
 * @param start Where the road begins.
 * @param end Where it ends.
 * @param level Its level.
 */
void JoinBuildingsToNewBuriedRoad(TileIndex start, TileIndex end, int16_t level)
{
	for (TileIndex road : TileArea(start, end)) {
		for (DiagDirection side : EnumRange(DiagDirection::End)) {
			auto joint = std::make_unique<BuriedRoadJoint>(TileAddByDiagDir(road, ReverseDiagDir(side)), level, side);
			if (joint->IsWanted() && !joint->IsReachable()) Join(std::move(joint));
		}
	}
}

/**
 * Vehicles are sent to a depot. If nothing leads to it although there is a road before its door, join it.
 * @param order The order. Everything but one to a certain depot for road vehicles is left alone.
 * @param quiet Whether the player is told nothing when that cannot be done.
 */
void JoinDepotOfOrder(const Order &order, bool quiet)
{
	if (!order.IsType(OT_GOTO_DEPOT) || order.IsExternalTripOrder() || (order.GetDepotActionType() & ODATFB_NEAREST_DEPOT) != 0) return;
	const Depot *depot = Depot::GetIfValid(order.GetDestination().ToDepotID());
	if (depot == nullptr) return;

	std::unique_ptr<BuildingJoint> joint;
	if (depot->IsBuried()) {
		const auto it = _buried_roads.find({depot->buried_level, depot->xy});
		if (it == _buried_roads.end() || !it->second.IsDepot()) return;
		joint = std::make_unique<BuriedRoadJoint>(depot->xy, depot->buried_level, it->second.depot_facing);
	} else {
		if (!IsRoadDepotTile(depot->xy) || !IsTileOwner(depot->xy, _local_company)) return;
		const RoadTramType sort = HasTileRoadType(depot->xy, RoadTramType::Road) ? RoadTramType::Road : RoadTramType::Tram;
		joint = std::make_unique<RoadJoint>(depot->xy, GetRoadDepotDirection(depot->xy), GetRoadType(depot->xy, sort));
	}
	if (joint->IsWanted() && !joint->IsReachable()) Join(std::move(joint), quiet);
}

/** Look at all depots in the orders of the player's road vehicles. In a world of an older version there can be some that were never joined. */
static void JoinDepotsOfAllOrders()
{
	for (const OrderList *list : OrderList::Iterate()) {
		const Vehicle *v = list->GetFirstSharedVehicle();
		if (v == nullptr || v->type != VehicleType::Road || v->owner != _local_company) continue;
		for (const Order &order : list->GetOrderVector()) JoinDepotOfOrder(order, true);
	}
}

/** Try to lay all pieces that are not there yet. */
void RetryBuildingJoints()
{
	_orders_sent = 0;
	if (_shift_pressed) return; // The player would only be told what it costs.

	if (_depots_looked_at != _local_company && _game_mode == GameMode::Normal && !IsGamePlaybackActive()) {
		_depots_looked_at = _local_company;
		JoinDepotsOfAllOrders();
	}

	for (size_t i = 0; i < _waiting_joints.size();) {
		if (TryWaitingJoint(_waiting_joints, _waiting_joints[i])) {
			i++;
		} else {
			_waiting_joints.erase(_waiting_joints.begin() + i);
		}
	}
}

static const IntervalTimer<TimerWindow> _retry_building_joints{RETRY_INTERVAL, [](auto) { RetryBuildingJoints(); }};

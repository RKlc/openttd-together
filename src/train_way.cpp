/*
 * This file is part of OpenTTD.
 * OpenTTD is free software; you can redistribute it and/or modify it under the terms of the GNU General Public License as published by the Free Software Foundation, version 2.
 * OpenTTD is distributed in the hope that it will be useful, but WITHOUT ANY WARRANTY; without even the implied warranty of MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.
 * See the GNU General Public License for more details. You should have received a copy of the GNU General Public License along with OpenTTD. If not, see <https://www.gnu.org/licenses/old-licenses/gpl-2.0>.
 */

/** @file train_way.cpp Whether a train can come to its next stop at all. */

#include "stdafx.h"
#include "depot_base.h"
#include "depot_map.h"
#include "infrastructure_func.h"
#include "station_base.h"
#include "station_map.h"
#include "train.h"
#include "train_way.h"
#include "underground_rail.h"
#include "underground_reservation.h"
#include "waypoint_base.h"
#include "buried_rail_depot.h"
#include "pathfinder/follow_track.hpp"
#include "pathfinder/yapf/yapf.h"
#include "3rdparty/robin_hood/robin_hood.h"

#include "safeguards.h"

/**
 * Goes over every track that a train can come to, on the land and below the ground. At the end of a line and at the back of a one-way signal it turns round, as a train does there.
 * The pathfinder knows no way that needs such a turn, and yet a train that looks for its way often comes to its goal like that.
 * Red signals, other trains and programs of signals do not matter. If in doubt, there is a way.
 */
template <class Follower>
class TrackWalk {
	const Train *train;                                ///< Whose way it is.
	const Order &order;                                ///< Where it is to go.
	const RailTypes compatible;                        ///< The kinds of track that it can use.
	std::vector<uint32_t> stands_on;                   ///< The kinds of track below the ground on which it stands. It can go on over these, too, even if they are none of the others.
	std::vector<std::pair<TileIndex, Trackdir>> open;  ///< Pieces of track on the land to go on from.
	std::vector<UndergroundRouteStep> open_below;      ///< The same below the ground.
	robin_hood::unordered_flat_set<uint64_t> seen;     ///< Every piece that it has come to, with the direction.
	bool arrived = false;                              ///< Whether one of them belongs to the goal.

	static constexpr uint64_t LAND = 0x1000;           ///< Stands for the land where otherwise the level below the ground is told.

	bool IsNew(uint64_t level, TileIndex tile, Trackdir td) { return this->seen.insert(level << 36 | uint64_t{tile.base()} << 4 | to_underlying(td)).second; }

	/** Come to a piece of track on the land. */
	void Reach(TileIndex tile, Trackdir td)
	{
		if (!this->IsNew(LAND, tile, td)) return;
		this->open.emplace_back(tile, td);
		if (this->order.IsType(OT_GOTO_DEPOT)) {
			if (IsRailDepotTile(tile) && IsTrainDepotOrdered(*this->train, this->order, tile)) this->arrived = true;
		} else if (HasStationTileRail(tile) && GetStationIndex(tile) == this->order.GetDestination().ToStationID()) {
			this->arrived = true;
		}
	}

	/** Come to a piece of track below the ground, or to a mouth. */
	void Reach(const UndergroundRouteStep &step)
	{
		if (!this->IsNew(step.entry_level + 0x800, step.tile, step.direction)) return;
		this->open_below.push_back(step);
		const auto it = FindBuriedTile(std::min(step.entry_level, step.exit_level), step.tile);
		if (it == _buried_tracks.end()) return;
		const BuriedTrack &rail = it->second;
		if (this->order.IsType(OT_GOTO_DEPOT)) {
			const Depot *depot = rail.IsDepot() ? Depot::GetIfValid(DepotID{rail.depot}) : nullptr;
			if (depot != nullptr && IsBuriedRailDepotOrdered(*this->train, this->order, *depot)) this->arrived = true;
		} else if (rail.facility == this->order.GetDestination().base()) {
			this->arrived = true;
		}
	}

	static UndergroundRouteStep Reverse(const UndergroundRouteStep &step) { return {step.tile, ReverseTrackdir(step.direction), step.exit_level, step.entry_level}; }

	bool CanUse(const BuriedTrack &rail) const
	{
		if (!IsInfraUsageAllowed(VehicleType::Train, this->train->owner, Owner{rail.owner})) return false;
		const RailType type = GetRailTypeByLabel(UnflattenNewGRFLabel<RailTypeLabel>(rail.label));
		return (type != INVALID_RAILTYPE && this->compatible.Test(type)) || std::ranges::find(this->stands_on, rail.label) != this->stands_on.end();
	}

	/** Come to all tracks on the land that follow, and turn round if a one-way signal stands against the train. */
	bool ReachNext(const Follower &ahead)
	{
		bool turns = false;
		for (Trackdir td : SetTrackdirBitIterator(ahead.new_td_bits)) {
			if (HasOnewaySignalBlockingTrackdir(ahead.new_tile, td)) {
				turns = true;
			} else {
				this->Reach(ahead.new_tile, td);
			}
		}
		return !turns;
	}

	/** Go into the ground. */
	void Enter(TileIndex mouth)
	{
		const auto step = GetBuriedRailPortal(mouth);
		if (step.has_value() && CanUseUndergroundEntrance(this->train, mouth) && !IsWrongWayBuriedSignal(*step)) this->Reach(*step);
	}

	/** Go on on the land. */
	void GoOn(TileIndex tile, Trackdir td)
	{
		Follower ahead(this->train);
		if (ahead.Follow(tile, td)) {
			if (this->ReachNext(ahead)) return;
		} else if (const TileIndex mouth = GetUndergroundApproach(tile, td); mouth != INVALID_TILE) {
			this->Enter(mouth);
		}
		this->Reach(tile, ReverseTrackdir(td));
	}

	/**
	 * Go on below the ground, or come out of it.
	 * @return Whether the train goes on in any case. Otherwise it may also have to turn round.
	 */
	bool GoOnBelow(const UndergroundRouteStep &step)
	{
		const DiagDirection travel = TrackdirToExitdir(step.direction);
		if (IsBuriedPortalExit(step)) {
			Follower ahead(this->train);
			if (ahead.FollowFromUndergroundExit(step.tile, travel)) return this->ReachNext(ahead);
			if (const TileIndex mouth = GetUndergroundApproach(step.tile, step.direction); mouth != INVALID_TILE) this->Enter(mouth);
			return false;
		}
		const TileIndex tile = AddTileIndexDiffCWrap(step.tile, TileIndexDiffCByDiagDir(travel));
		if (!IsValidTile(tile)) return false;
		if (const auto mouth = GetBuriedRailPortal(tile); mouth.has_value() && mouth->entry_level == step.exit_level) {
			const UndergroundRouteStep out = Reverse(*mouth);
			if (TrackdirToExitdir(out.direction) != travel || !CanUseUndergroundEntrance(this->train, tile) || IsWrongWayBuriedSignal(out)) return false;
			this->Reach(out);
			return true;
		}
		const auto it = FindBuriedTile(step.exit_level, tile);
		if (it == _buried_tracks.end() || !this->CanUse(it->second)) return false;
		bool goes_on = false, turns = it->second.IsDepot(); // Nobody drives through a depot.
		for (Track track : SetTrackBitIterator(static_cast<TrackBits>(it->second.bits & DiagdirReachesTracks(travel)))) {
			const auto next = GetBuriedRailStep(it->second, step.exit_level, TrackEnterdirToTrackdir(track, travel));
			if (!next.has_value()) continue;
			if (IsWrongWayBuriedSignal(*next)) {
				turns = true;
			} else {
				this->Reach(*next);
				goes_on = true;
			}
		}
		return goes_on && !turns;
	}

public:
	TrackWalk(const Train *train) : train(train), order(train->current_order), compatible(train->GetIndirectCompatibleRailTypes()) {}

	/**
	 * Begin where a part of the train stands.
	 * @param part The part.
	 * @param back Whether to go back from there.
	 */
	void Begin(const Train *part, bool back)
	{
		if (const auto step = GetTrainBuriedPosition(part); step.has_value()) {
			if (const auto it = FindBuriedTile(std::min(step->entry_level, step->exit_level), step->tile); it != _buried_tracks.end()) this->stands_on.push_back(it->second.label);
			this->Reach(back ? Reverse(*step) : *step);
		} else {
			this->Reach(part->tile, back ? ReverseTrackdir(part->GetVehicleTrackdir()) : part->GetVehicleTrackdir());
		}
	}

	/**
	 * Whether it comes to its goal from any of the places where it began.
	 * @param most After so many pieces of track it gives up, and says that there may be a way.
	 */
	bool Arrives(size_t most)
	{
		while (!this->arrived && (!this->open.empty() || !this->open_below.empty())) {
			if (this->seen.size() > most) return true;
			if (!this->open.empty()) {
				const auto [tile, td] = this->open.back();
				this->open.pop_back();
				this->GoOn(tile, td);
			} else {
				const UndergroundRouteStep step = this->open_below.back();
				this->open_below.pop_back();
				if (!this->GoOnBelow(step)) this->Reach(Reverse(step));
			}
		}
		return this->arrived;
	}
};

/**
 * Whether a train may find its way from here, or nobody can say so.
 * @param consist The train.
 * @param part The part of the train that would go first.
 * @param back Whether the train would turn round.
 */
static bool MayFindWay(const Train *consist, const Train *part, bool back)
{
	if (IsTrainOnBuriedRail(part)) {
		auto from = GetTrainBuriedPosition(part);
		if (!from.has_value()) return true;
		if (back) from = {from->tile, ReverseTrackdir(from->direction), from->exit_level, from->entry_level};
		return !HasNoBuriedWay(consist, part->tile, &*from);
	}
	const Trackdir td = part->GetVehicleTrackdir();
	if (!IsValidTrackdir(td)) return true;
	const auto reason = YapfTrainPlanRouteForReachability(consist, part->tile, back ? ReverseTrackdir(td) : td, std::max(1u, _settings_game.pf.yapf.max_search_nodes)).reason;
	return reason != YapfRailRouteReason::NoPath && reason != YapfRailRouteReason::NodeBudget;
}

/** Walk from both ends of a train. */
template <class Follower>
static bool Arrives(const Train *consist, size_t most)
{
	TrackWalk<Follower> walk(consist);
	walk.Begin(consist->GetMovingFront(), false);
	walk.Begin(consist->GetMovingBack(), true);
	return walk.Arrives(most);
}

/**
 * Does no way lead a train to its destination, neither from its front nor from its back, even if it turns round at the end of a line?
 * A red signal, a program of a signal or another train on the way does not matter. If nobody can be sure, there may be one.
 * @param consist The train.
 * @param most So many pieces of track are looked at. If there are more, there may be a way.
 * @return Whether it is certain that there is none.
 */
bool HasNoWay(const Train *consist, size_t most)
{
	if (consist->current_order.IsBaseStationOrder()) {
		/* A platform or a waypoint on a bridge is only known to the pathfinder. */
		const StationID id = consist->current_order.GetDestination().ToStationID();
		if (const Station *st = Station::GetIfValid(id); st != nullptr && st->platform_bridge != INVALID_TILE) return false;
		if (const Waypoint *wp = Waypoint::GetIfValid(id); wp != nullptr && wp->bridge_ramp != INVALID_TILE) return false;
	}
	if (MayFindWay(consist, consist->GetMovingFront(), false) || MayFindWay(consist, consist->GetMovingBack(), true)) return false;
	return !(_settings_game.pf.forbid_90_deg ? Arrives<CFollowTrackRailNo90>(consist, most) : Arrives<CFollowTrackRail>(consist, most));
}

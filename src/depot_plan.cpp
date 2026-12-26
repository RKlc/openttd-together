/*
 * This file is part of OpenTTD.
 * OpenTTD is free software; you can redistribute it and/or modify it under the terms of the GNU General Public License as published by the Free Software Foundation, version 2.
 * OpenTTD is distributed in the hope that it will be useful, but WITHOUT ANY WARRANTY; without even the implied warranty of MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.
 * See the GNU General Public License for more details. You should have received a copy of the GNU General Public License along with OpenTTD. If not, see <https://www.gnu.org/licenses/old-licenses/gpl-2.0>.
 */

/**
 * @file depot_plan.cpp Where a train depot goes when a player clicks on a tile.
 *
 * Beside a track the depot turns its gate to it and takes over the kind of track; the pieces that join the two are laid after it is built. At the end of a track it takes the place of the
 * last piece, in the middle of one two of them take the place of two pieces, back to back. The direction that the player has chosen counts on open land, or when it has to be exactly this
 * one. The same plan is drawn under the mouse and built by the click.
 */

#include "stdafx.h"
#include "depot_plan.h"

#include "command_func.h"
#include "company_func.h"
#include "depot_design.h"
#include "depot_map.h"
#include "landscape.h"
#include "pathfinder/follow_track.hpp"
#include "rail.h"
#include "rail_map.h"
#include "settings_type.h"
#include "station_cmd.h"
#include "tile_cmd.h"
#include "tile_track_func.h"
#include "track_func.h"
#include "viewport_func.h"

#include "table/sprites.h"

#include "safeguards.h"

static RailDepotPlan _rail_depot_plan; ///< What is drawn under the mouse.

/**
 * Get the tile of the second depot.
 * @return Its tile, or INVALID_TILE if there is only one.
 */
TileIndex RailDepotPlan::GetSecondTile() const
{
	return this->tile != INVALID_TILE && HasFlag(this->flags, BuildRailDepotFlags::Through) ? GetTileBehindDepot(this->tile, this->dir) : INVALID_TILE;
}

/**
 * Does one of the depots go on a tile?
 * @param tile The tile.
 * @return Whether it does.
 */
bool RailDepotPlan::IsOn(TileIndex tile) const
{
	return this->tile != INVALID_TILE && (tile == this->tile || tile == this->GetSecondTile());
}

/**
 * Try whether something can be built, without regard to the money.
 * @param args The parameters of the order.
 * @return Whether it can.
 */
template <Commands Tcmd, typename... Targs>
static bool IsPossible(Targs... args)
{
	return Command<Tcmd>::Do(CommandFlagsToDCFlags(GetCommandFlags<Tcmd>()).Set(DoCommandFlag::QueryCost), args...).Succeeded();
}

static bool IsPossible(const RailDepotPlan &plan)
{
	return IsPossible<Commands::BuildRailDepot>(plan.tile, plan.railtype, plan.dir, plan.design, plan.flags);
}

/**
 * Get the edges of a tile, beginning with the one that a point is nearest to.
 * @param position The point, 0 to 15 along each axis.
 * @return All four edges.
 */
static std::array<DiagDirection, 4> GetEdgesByDistance(Point position)
{
	auto distance = [&](DiagDirection edge) {
		switch (edge) {
			case DiagDirection::NE: return position.x;
			case DiagDirection::SW: return static_cast<int>(TILE_SIZE) - 1 - position.x;
			case DiagDirection::NW: return position.y;
			default:                return static_cast<int>(TILE_SIZE) - 1 - position.y;
		}
	};
	std::array<DiagDirection, 4> edges{DiagDirection::NE, DiagDirection::SE, DiagDirection::SW, DiagDirection::NW};
	std::ranges::stable_sort(edges, {}, distance);
	return edges;
}

/** Is this plain track of the player? */
static bool IsOwnTrack(TileIndex tile)
{
	return IsPlainRailTile(tile) && IsTileOwner(tile, _local_company);
}

/**
 * Do trains go on from a piece of track to the next tile?
 * @param tile The tile with the track.
 * @param edge The edge to go over.
 * @return Whether there is a track beyond it that belongs to the player and joins.
 */
static bool IsConnected(TileIndex tile, DiagDirection edge)
{
	CFollowTrackRail follow(_local_company, GetRailTypeInfo(GetRailType(tile))->compatible_railtypes);
	for (Trackdir td : SetTrackdirBitIterator(TrackBitsToTrackdirBits(GetTrackBits(tile)))) {
		if (TrackdirToExitdir(td) == edge && follow.Follow(tile, td)) return true;
	}
	return false;
}

/**
 * Get the kind of track that a depot joins when its gate faces a certain way.
 * @param tile The tile of the depot.
 * @param dir The way that its gate faces.
 * @return The type of the track, or INVALID_RAILTYPE if there is none, or if it cannot be joined.
 */
static RailType GetTrackBeforeGate(TileIndex tile, DiagDirection dir)
{
	const TileIndex next = AddTileIndexDiffCWrap(tile, TileIndexDiffCByDiagDir(dir));
	if (next == INVALID_TILE || !IsValidTile(next)) return INVALID_RAILTYPE;

	/* A track that leads to the gate already, also out of a station or over a bridge. */
	if (!IsRailDepotTile(next)) {
		const TrackBits tracks = TrackdirBitsToTrackBits(GetTileTrackdirBits(next, TransportType::Rail, 0, ReverseDiagDir(dir))) & DiagdirReachesTracks(dir);
		if (tracks != TRACK_BIT_NONE && IsTileOwner(next, _local_company)) return GetTileRailTypeByEntryDir(next, dir);
	}

	/* A track that passes, and a curve that would join it. */
	if (!IsOwnTrack(next)) return INVALID_RAILTYPE;
	const RailType railtype = GetRailType(next);
	for (size_t i = 0; i < _place_depot_extra_track.size(); i++) {
		if ((GetTrackBits(next) & DiagdirReachesTracks(_place_depot_extra_dir[i][dir])) == TRACK_BIT_NONE) continue;
		if (IsPossible<Commands::BuildRail>(next, railtype, _place_depot_extra_track[i][dir], BuildRailTrackFlags::None)) return railtype;
	}
	return INVALID_RAILTYPE;
}

/**
 * Do trains drive through two depots that stand back to back?
 * @return Whether the rules of this world allow it. A game that was begun before version 5.3 keeps what it had.
 */
bool CanTrainsDriveThroughDepots()
{
	return _settings_game.vehicle.drive_through_train_depot && !_settings_game.vehicle.train_no_depot_temporary_stop;
}

/**
 * Plan a depot on track of the player: on the last piece one depot, on a piece in the middle two.
 * @param tile The tile of the track.
 * @param edges The edges of the tile, the one nearest to the mouse first.
 * @param choice What the player has chosen.
 * @return The plan. Junctions and curves have none; there the track has to go first.
 */
static std::optional<RailDepotPlan> PlanOnTrack(TileIndex tile, std::span<const DiagDirection> edges, const RailDepotChoice &choice)
{
	const TrackBits tracks = GetTrackBits(tile);
	RailDepotPlan plan{tile, GetRailType(tile), choice.dir, choice.design, BuildRailDepotFlags::ReplaceTrack};
	if (choice.exactly) return plan;

	std::vector<DiagDirection> connected;
	std::ranges::copy_if(edges, std::back_inserter(connected), [&](DiagDirection edge) { return IsConnected(tile, edge); });

	if (connected.empty()) {
		/* A piece that lies alone: the gate faces one of its ends. */
		auto is_end = [&](DiagDirection edge) { return (tracks & DiagdirReachesTracks(ReverseDiagDir(edge))) != TRACK_BIT_NONE; };
		if (!is_end(plan.dir)) plan.dir = *std::ranges::find_if(edges, is_end);
		return plan;
	}
	if (connected.size() == 1) {
		plan.dir = connected.front();
		return plan;
	}
	if (connected.size() != 2 || tracks != DiagDirToDiagTrackBits(connected.front())) return std::nullopt;

	/* The second depot goes to the side of the mouse, if it can. */
	plan.flags |= BuildRailDepotFlags::Through;
	std::optional<RailDepotPlan> first;
	for (DiagDirection side : connected) {
		plan.dir = ReverseDiagDir(side);
		const TileIndex second = plan.GetSecondTile();
		if (second == INVALID_TILE || !IsOwnTrack(second) || GetTrackBits(second) != tracks || GetRailType(second) != plan.railtype) continue;
		if (IsPossible(plan)) return plan;
		if (!first.has_value()) first = plan;
	}
	return first;
}

/**
 * Plan the depot that a click on a tile builds.
 * @param tile The tile.
 * @param position Where on the tile, 0 to 15 along each axis.
 * @param choice What the player has chosen.
 * @return The plan. What cannot be built is planned as chosen, so that the order says why not.
 */
RailDepotPlan PlanRailDepot(TileIndex tile, Point position, const RailDepotChoice &choice)
{
	RailDepotPlan plan{tile, choice.railtype, choice.dir, choice.design};
	const std::array<DiagDirection, 4> edges = GetEdgesByDistance(position);
	const bool is_depot = IsRailDepotTile(tile) && IsTileOwner(tile, _local_company);

	if (IsOwnTrack(tile)) {
		if (const std::optional<RailDepotPlan> on_track = PlanOnTrack(tile, edges, choice); on_track.has_value()) plan = *on_track;
	} else {
		if (is_depot) plan.railtype = GetRailType(tile);

		if (!choice.exactly) {
			/* The gate turns to a track. Of several it is the one on the side of the mouse, except that a depot which has one already keeps it. */
			std::vector<DiagDirection> gates{edges.begin(), edges.end()};
			if (is_depot) gates.insert(gates.begin(), GetRailDepotDirection(tile));

			for (DiagDirection gate : gates) {
				const RailType railtype = GetTrackBeforeGate(tile, gate);
				if (railtype == INVALID_RAILTYPE) continue;
				RailDepotPlan joined{tile, is_depot ? plan.railtype : railtype, gate, choice.design};
				if (!is_depot && !HasRailTypeAvail(_local_company, railtype) && IsCompatibleRail(choice.railtype, railtype)) joined.railtype = choice.railtype; // The kind that lies there is not built any more.
				if (!IsPossible(joined)) continue;
				plan = joined;
				break;
			}
		}
	}

	/* Two depots that no train drives through would only cut the line. */
	plan.possible = IsPossible(plan) && (!HasFlag(plan.flags, BuildRailDepotFlags::Through) || CanTrainsDriveThroughDepots());
	return plan;
}

/**
 * Plan a depot below ground. There it goes exactly where the player clicks, with the gate as chosen.
 * @param tile The tile.
 * @param level The level.
 * @param choice What the player has chosen.
 * @return The plan.
 */
RailDepotPlan PlanBuriedRailDepot(TileIndex tile, int16_t level, const RailDepotChoice &choice)
{
	RailDepotPlan plan{tile, choice.railtype, choice.dir, choice.design};
	plan.level = level;
	plan.possible = IsPossible<Commands::BuildBuriedRailDepot>(tile, level, plan.railtype, plan.dir, plan.design);
	return plan;
}

/**
 * Show another plan under the mouse.
 * @param plan The plan, or an empty one for nothing.
 */
void SetRailDepotPlan(const RailDepotPlan &plan)
{
	if (plan == _rail_depot_plan) return;
	const RailDepotPlan old = std::exchange(_rail_depot_plan, plan);
	for (const RailDepotPlan &p : {old, plan}) {
		for (TileIndex tile : {p.tile, p.GetSecondTile()}) {
			if (tile != INVALID_TILE && IsValidTile(tile)) MarkTileDirtyByTile(tile, VMDF_NOT_MAP_MODE, 0, p.level.value_or(TileHeight(tile)));
		}
	}
}

/** Forget the plan, because there is another world now. */
void ResetRailDepotPlan()
{
	_rail_depot_plan = {};
}

/**
 * Is the building of a depot that is planned drawn on a tile? Then what stands there already is not.
 * @param tile The tile.
 * @return Whether it is.
 */
bool IsRailDepotPlannedAt(TileIndex tile)
{
	return _rail_depot_plan.possible && !_rail_depot_plan.level.has_value() && _rail_depot_plan.IsOn(tile);
}

/**
 * Draw the plan on a tile under the mouse.
 * @param ti The tile.
 * @return Whether there is one, so that the tile is not marked in the ordinary way.
 */
bool DrawRailDepotPlan(const TileInfo *ti)
{
	const RailDepotPlan &plan = _rail_depot_plan;
	if (!plan.IsOn(ti->tile)) return false;

	/* On a slope the building stands on a foundation, below ground at the level of the cut. */
	TileInfo building = *ti;
	building.z = plan.level.has_value() ? *plan.level * static_cast<int>(TILE_HEIGHT) : GetTileMaxPixelZ(ti->tile);
	if (plan.level.has_value() && ti->z != building.z) return false;

	DrawTileSelectionRect(ti, plan.possible ? PAL_NONE : PALETTE_SEL_TILE_RED);
	if (plan.possible) DrawPlannedTrainDepot(ti, building, ti->tile == plan.tile ? plan.dir : ReverseDiagDir(plan.dir), plan.railtype, plan.design, HasFlag(plan.flags, BuildRailDepotFlags::Through));
	return true;
}

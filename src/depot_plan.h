/*
 * This file is part of OpenTTD.
 * OpenTTD is free software; you can redistribute it and/or modify it under the terms of the GNU General Public License as published by the Free Software Foundation, version 2.
 * OpenTTD is distributed in the hope that it will be useful, but WITHOUT ANY WARRANTY; without even the implied warranty of MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.
 * See the GNU General Public License for more details. You should have received a copy of the GNU General Public License along with OpenTTD. If not, see <https://www.gnu.org/licenses/old-licenses/gpl-2.0>.
 */

/** @file depot_plan.h Where a train depot goes when a player clicks on a tile. */

#ifndef DEPOT_PLAN_H
#define DEPOT_PLAN_H

#include "core/geometry_type.hpp"
#include "depot_type.h"
#include "direction_type.h"
#include "rail_cmd.h"
#include "rail_type.h"
#include "tile_type.h"

#include <optional>

struct TileInfo;

/** What a player has chosen for the next train depot. */
struct RailDepotChoice {
	RailType railtype;   ///< The kind of track.
	DiagDirection dir;   ///< The way that the gate faces.
	DepotDesign design;  ///< The building.
	bool exactly;        ///< Whether it has to be exactly this gate, and not one that fits the tracks around.
};

/** The train depot that a click would build. */
struct RailDepotPlan {
	TileIndex tile = INVALID_TILE;                         ///< Its tile, or INVALID_TILE for no plan.
	RailType railtype = INVALID_RAILTYPE;                  ///< Its track.
	DiagDirection dir = DiagDirection::Invalid;            ///< The way that its gate faces.
	DepotDesign design = DepotDesign::Track;               ///< Its building.
	BuildRailDepotFlags flags = BuildRailDepotFlags::None; ///< What is done besides.
	std::optional<int16_t> level{};                        ///< Its level below ground, or nothing for one on the surface.
	bool possible = false;                                 ///< Whether it can be built.

	bool operator==(const RailDepotPlan &) const = default;

	TileIndex GetSecondTile() const;
	bool IsOn(TileIndex tile) const;
};

bool CanTrainsDriveThroughDepots();
RailDepotPlan PlanRailDepot(TileIndex tile, Point position, const RailDepotChoice &choice);
RailDepotPlan PlanBuriedRailDepot(TileIndex tile, int16_t level, const RailDepotChoice &choice);

void SetRailDepotPlan(const RailDepotPlan &plan);
void ResetRailDepotPlan();
bool IsRailDepotPlannedAt(TileIndex tile);
bool DrawRailDepotPlan(const TileInfo *ti);

/** Additional pieces of track to add at the entrance of a depot. */
static constexpr std::array<DiagDirectionIndexArray<Track>, 3> _place_depot_extra_track{{
	{TRACK_LEFT,  TRACK_UPPER, TRACK_UPPER, TRACK_RIGHT}, // First additional track for directions 0..3
	{TRACK_X,     TRACK_Y,     TRACK_X,     TRACK_Y},     // Second additional track
	{TRACK_LOWER, TRACK_LEFT,  TRACK_RIGHT, TRACK_LOWER}, // Third additional track
}};

/** Direction to check for existing track pieces. */
static constexpr std::array<DiagDirectionIndexArray<DiagDirection>, 3> _place_depot_extra_dir{{
	{DiagDirection::SE, DiagDirection::SW, DiagDirection::SE, DiagDirection::SW}, // First additional track for directions 0..3
	{DiagDirection::SW, DiagDirection::NW, DiagDirection::NE, DiagDirection::SE}, // Second additional track
	{DiagDirection::NW, DiagDirection::NE, DiagDirection::NW, DiagDirection::NE}, // Third additional track
}};

#endif /* DEPOT_PLAN_H */

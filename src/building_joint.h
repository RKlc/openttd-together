/*
 * This file is part of OpenTTD.
 * OpenTTD is free software; you can redistribute it and/or modify it under the terms of the GNU General Public License as published by the Free Software Foundation, version 2.
 * OpenTTD is distributed in the hope that it will be useful, but WITHOUT ANY WARRANTY; without even the implied warranty of MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.
 * See the GNU General Public License for more details. You should have received a copy of the GNU General Public License along with OpenTTD. If not, see <https://www.gnu.org/licenses/old-licenses/gpl-2.0>.
 */

/** @file building_joint.h Joins a building to the road or track in front of it, also when a vehicle is in the way at that moment. */

#ifndef BUILDING_JOINT_H
#define BUILDING_JOINT_H

#include "direction_type.h"
#include "rail_type.h"
#include "road_type.h"
#include "tile_type.h"
#include "track_type.h"

struct Order;

void JoinToRoad(TileIndex building, DiagDirection side, RoadType roadtype);
void JoinToTrack(TileIndex building, DiagDirection side, RailType railtype);
void JoinToBuriedRoad(TileIndex building, int16_t level);

void JoinBuildingsToNewRoad(TileIndex start, TileIndex end);
void JoinBuildingsToNewBuriedRoad(TileIndex start, TileIndex end, int16_t level);
void JoinDepotOfOrder(const Order &order, bool quiet = false);

void RetryBuildingJoints();
size_t CountWaitingBuildingJoints();
void ClearBuildingJoints();

#endif /* BUILDING_JOINT_H */

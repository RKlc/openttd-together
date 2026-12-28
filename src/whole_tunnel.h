/*
 * This file is part of OpenTTD.
 * OpenTTD is free software; you can redistribute it and/or modify it under the terms of the GNU General Public License as published by the Free Software Foundation, version 2.
 * OpenTTD is distributed in the hope that it will be useful, but WITHOUT ANY WARRANTY; without even the implied warranty of MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.
 * See the GNU General Public License for more details. You should have received a copy of the GNU General Public License along with OpenTTD. If not, see <https://www.gnu.org/licenses/old-licenses/gpl-2.0>.
 */

/** @file whole_tunnel.h A tunnel together with everything that belongs to it below the ground. */

#ifndef WHOLE_TUNNEL_H
#define WHOLE_TUNNEL_H

#include "command_type_fwd_declare.h"
#include "company_type.h"
#include "tile_type.h"

#include <set>
#include <vector>

/** A tile on one of the planes below the ground. */
struct BuriedPlace {
	TileIndex tile;
	int16_t level; ///< The plane on which the bulldozer finds what lies there.

	auto operator<=>(const BuriedPlace &) const = default;
};

/** A railway or a road below the ground, from its mouths on: everything that hangs together, whatever signals or one-way roads say. */
struct WholeTunnel {
	std::set<TileIndex> mouths;   ///< All its mouths on the surface.
	std::set<BuriedPlace> places; ///< Its track or its road, with stations and depots.
	bool has_facility = false;    ///< Whether a station, a waypoint or a depot is among it.
};

class CommandCost ClearBuriedPlaces(DoCommandFlags flags, const std::set<BuriedPlace> &places, bool whole);

WholeTunnel FindWholeTunnel(TileIndex mouth);
std::vector<WholeTunnel> FindTunnelsWithAllMouthsIn(TileIndex end, TileIndex start, bool diagonal, Owner owner);

#endif /* WHOLE_TUNNEL_H */

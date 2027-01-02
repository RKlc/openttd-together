/*
 * This file is part of OpenTTD.
 * OpenTTD is free software; you can redistribute it and/or modify it under the terms of the GNU General Public License as published by the Free Software Foundation, version 2.
 * OpenTTD is distributed in the hope that it will be useful, but WITHOUT ANY WARRANTY; without even the implied warranty of MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.
 * See the GNU General Public License for more details. You should have received a copy of the GNU General Public License along with OpenTTD. If not, see <https://www.gnu.org/licenses/old-licenses/gpl-2.0>.
 */

/** @file through_hill.h One drag lays track or road from the land into the opened ground, and digs the mouths of the tunnel on the way. */

#ifndef THROUGH_HILL_H
#define THROUGH_HILL_H

#include "command_type.h"
#include "direction_type.h"
#include "slope_type.h"
#include "strings_type.h"
#include "tile_type.h"

#include <map>
#include <optional>
#include <vector>

struct TileInfo;

/** What is laid, and what is opened of the land. */
struct WayThroughHillTool {
	bool road = false;    ///< A road, otherwise a track.
	uint8_t type = 0;     ///< Its type.
	int16_t level = 0;    ///< The level one looks at.
	TileIndex open_from;  ///< The northern corner of the opened land.
	TileIndex open_to;    ///< Its southern corner.

	bool operator==(const WayThroughHillTool &) const = default;
};

/** A straight line that lies partly on the land and partly below it. */
struct WayThroughHill {
	struct Mouth {
		TileIndex tile;
		DiagDirection uphill; ///< The way into the hill.
		bool there;           ///< It stands there already.
	};
	DiagDirection dir = DiagDirection::Invalid; ///< The way from the first square to the last one.
	std::vector<TileIndex> on_land;             ///< Squares of the land with track or road.
	std::vector<TileIndex> below;               ///< Squares below the ground.
	std::vector<Mouth> mouths;                  ///< In the order in which the line comes to them.
	std::map<TileIndex, int> corners;           ///< Corners of the land that are moved, with their new heights.
	StringID problem = INVALID_STRING_ID;       ///< Why there is no such line, although it would need mouths.
};

std::optional<WayThroughHill> PlanWayThroughHill(TileIndex start, TileIndex end, const WayThroughHillTool &tool);

CommandCost TryWayThroughHill(DoCommandFlags flags, TileIndex start, TileIndex end, const WayThroughHill &plan, const WayThroughHillTool &tool, std::map<TileIndex, std::pair<Slope, int>> *changed = nullptr);
CommandCost CmdBuildWayThroughHill(DoCommandFlags flags, TileIndex end, TileIndex start, bool road, uint8_t type, int16_t level, TileIndex open_from, TileIndex open_to);

DEF_CMD_TUPLE(Commands::BuildWayThroughHill, CmdBuildWayThroughHill, CMD_AUTO | CMD_NO_TEST, CommandType::LandscapeConstruction, CmdDataT<TileIndex, bool, uint8_t, int16_t, TileIndex, TileIndex>) // it tries everything by itself before it builds

/* What the player sees while the button is held. */
std::optional<WayThroughHillTool> GetWayThroughHillTool(bool road, uint8_t type);
bool MayDragThroughHill();
void UseToolThroughHill(const std::optional<WayThroughHillTool> &tool);
bool ShowWayThroughHill(TileIndex start, TileIndex end);
void HideWayThroughHill();
void ForgetWayThroughHill();
bool DrawWayThroughHill(TileInfo &ti);
bool BuildWayThroughHill(TileIndex start, TileIndex end, bool road, uint8_t type);

#endif /* THROUGH_HILL_H */

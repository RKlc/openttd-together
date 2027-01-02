/*
 * This file is part of OpenTTD.
 * OpenTTD is free software; you can redistribute it and/or modify it under the terms of the GNU General Public License as published by the Free Software Foundation, version 2.
 * OpenTTD is distributed in the hope that it will be useful, but WITHOUT ANY WARRANTY; without even the implied warranty of MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.
 * See the GNU General Public License for more details. You should have received a copy of the GNU General Public License along with OpenTTD. If not, see <https://www.gnu.org/licenses/old-licenses/gpl-2.0>.
 */

/** @file through_hill.cpp One drag lays track or road from the land into the opened ground, and digs the mouths of the tunnel on the way. */

#include "stdafx.h"

#include "through_hill.h"

#include "command_func.h"
#include "company_base.h"
#include "company_func.h"
#include "core/backup_type.hpp"
#include "landscape.h"
#include "landscape_cmd.h"
#include "map_trial.h"
#include "object_base.h"
#include "rail.h"
#include "rail_cmd.h"
#include "road.h"
#include "road_cmd.h"
#include "settings_type.h"
#include "slope_func.h"
#include "terraform_cmd.h"
#include "track_func.h"
#include "underground_rail.h"
#include "underground_road.h"

#include "table/strings.h"

#include "safeguards.h"

bool CanConnectToRoad(TileIndex tile, RoadType rt, DiagDirection dir);

/** The land is only trimmed a little for a mouth: no corner moves by more than one step, and there are no more of them than this for each mouth. */
static constexpr int MOST_CORNERS_OF_MOUTH = 4;
/** How far a mouth may stand from where the hill begins. */
static constexpr int MOST_SQUARES_TO_MOUTH = 3;

/** Get the two corners at a side of a square. */
static std::array<TileIndex, 2> GetCornersAtSide(TileIndex tile, DiagDirection side)
{
	const uint x = TileX(tile), y = TileY(tile);
	switch (side) {
		case DiagDirection::NE: return {TileXY(x, y), TileXY(x, y + 1)};
		case DiagDirection::SE: return {TileXY(x, y + 1), TileXY(x + 1, y + 1)};
		case DiagDirection::SW: return {TileXY(x + 1, y), TileXY(x + 1, y + 1)};
		case DiagDirection::NW: return {TileXY(x, y), TileXY(x + 1, y)};
		default: NOT_REACHED();
	}
}

/** Goes along a line, finds where it enters the ground and leaves it, and how the land has to be for that. */
class WayThroughHillPlanner {
	const WayThroughHillTool &tool;
	WayThroughHill plan;
	std::vector<TileIndex> line;
	std::vector<std::array<TileIndex, 2>> edges; ///< The corners before each square, and those behind the last one.

	bool IsOpen(TileIndex tile) const
	{
		return IsInsideMM(TileX(tile), TileX(this->tool.open_from), TileX(this->tool.open_to) + 1) && IsInsideMM(TileY(tile), TileY(this->tool.open_from), TileY(this->tool.open_to) + 1);
	}

	bool IsMouth(size_t i, DiagDirection uphill) const
	{
		const TileIndex tile = this->line[i];
		return (this->tool.road ? _unfinished_road_portals.contains(tile) : _unfinished_portals.contains(tile)) && IsTileOwner(tile, _current_company) &&
				GetTileZ(tile) == this->tool.level && GetInclinedSlopeDirection(GetTileSlope(tile)) == uphill;
	}

	/** Have the corners of an edge at a height, or not below it, or not above it. */
	struct Trim {
		std::map<TileIndex, int> corners;
		bool possible = true;

		void Move(const std::array<TileIndex, 2> &edge, int lowest, int highest)
		{
			for (TileIndex corner : edge) {
				const int now = TileHeight(corner), then = Clamp(now, lowest, highest);
				if (now == then) continue;
				if (Delta(now, then) > 1) this->possible = false;
				this->corners[corner] = then;
			}
		}
	};

	/**
	 * Plan one way through a hill.
	 * @param first The first square of the line that is higher than the level.
	 * @param last The last one.
	 */
	void Dig(int first, int last)
	{
		const int level = this->tool.level, size = static_cast<int>(this->line.size());
		const auto begins_below = [&](int i) { return GetTileZ(this->line[i]) > level; };
		const bool enters = first > 0 || !begins_below(first), leaves = last < size - 1 || !begins_below(last);
		if ((!enters && !this->IsOpen(this->line[first])) || (!leaves && !this->IsOpen(this->line[last]))) {
			this->plan.problem = STR_ERROR_WAY_THROUGH_HILL_ENDS_HIGHER;
			return;
		}

		std::optional<Trim> best;
		int best_worth = INT_MAX, entrance = -1, exit = -1;
		for (int in = first; in <= (enters ? std::min(first + MOST_SQUARES_TO_MOUTH, last) : first); in++) {
			for (int out = last; out >= (leaves ? std::max(last - MOST_SQUARES_TO_MOUTH, first) : last); out--) {
				bool way_in = enters, way_out = leaves;
				if (way_in && way_out && in >= out) {
					/* The line may begin or end in a mouth. */
					if (in == last && out == last && last == size - 1) {
						way_out = false;
					} else if (in == first && out == first && first == 0) {
						way_in = false;
					} else {
						continue;
					}
				}
				Trim trim;
				for (int i = first; i <= last + 1; i++) {
					if ((way_in && i == in) || (way_out && i == out + 1)) trim.Move(this->edges[i], level, level);
					else if ((way_in && i < in) || (way_out && i > out)) trim.Move(this->edges[i], 0, level);
					else if ((way_in && i == in + 1) || (way_out && i == out)) trim.Move(this->edges[i], level + 1, level + 1);
					else trim.Move(this->edges[i], level + 1, INT_MAX);
				}
				if (!trim.possible || static_cast<int>(trim.corners.size()) > MOST_CORNERS_OF_MOUTH * (way_in + way_out)) continue;
				/* A mouth that stands there is used in any case. Otherwise it goes where the least land is moved, and as near to the end of the hill as possible. */
				int worth = static_cast<int>(trim.corners.size()) * 16 + (way_in ? in - first : 0) + (way_out ? last - out : 0);
				if (way_in && this->IsMouth(in, this->plan.dir)) worth -= 1024;
				if (way_out && this->IsMouth(out, ReverseDiagDir(this->plan.dir))) worth -= 1024;
				if (worth >= best_worth) continue;
				best_worth = worth;
				best = std::move(trim);
				entrance = way_in ? in : -1;
				exit = way_out ? out : size;
			}
		}
		if (!best.has_value()) {
			this->plan.problem = STR_ERROR_WAY_THROUGH_HILL_UNEVEN;
			return;
		}

		this->plan.corners.insert(best->corners.begin(), best->corners.end());
		if (entrance >= 0) this->plan.mouths.push_back({this->line[entrance], this->plan.dir, this->IsMouth(entrance, this->plan.dir)});
		if (exit < size) this->plan.mouths.push_back({this->line[exit], ReverseDiagDir(this->plan.dir), this->IsMouth(exit, ReverseDiagDir(this->plan.dir))});
		for (int i = first; i <= last; i++) {
			if (i == entrance || i == exit) continue;
			(i < entrance || i > exit ? this->plan.on_land : this->plan.below).push_back(this->line[i]);
		}
	}

public:
	WayThroughHillPlanner(const WayThroughHillTool &tool) : tool(tool) {}

	std::optional<WayThroughHill> Plan(TileIndex start, TileIndex end)
	{
		this->plan.dir = DiagdirBetweenTiles(start, end);
		if (this->plan.dir == DiagDirection::Invalid) return std::nullopt;
		for (TileIndex tile = start;; tile += TileOffsByDiagDir(this->plan.dir)) {
			if (!IsValidTile(tile)) return std::nullopt;
			this->line.push_back(tile);
			this->edges.push_back(GetCornersAtSide(tile, ReverseDiagDir(this->plan.dir)));
			if (tile == end) break;
		}
		this->edges.push_back(GetCornersAtSide(end, this->plan.dir));

		const int size = static_cast<int>(this->line.size());
		for (int i = 0; i < size;) {
			if (GetTileMaxZ(this->line[i]) <= this->tool.level) {
				this->plan.on_land.push_back(this->line[i++]);
				continue;
			}
			const int first = i;
			bool opened = false;
			for (; i < size && GetTileMaxZ(this->line[i]) > this->tool.level; i++) opened |= this->IsOpen(this->line[i]);
			if (opened) {
				this->Dig(first, i - 1);
				if (this->plan.problem != INVALID_STRING_ID) return this->plan;
			} else {
				/* Nothing of this hill is opened: the line goes over it, as one sees it. */
				this->plan.on_land.insert(this->plan.on_land.end(), this->line.begin() + first, this->line.begin() + i);
			}
		}
		if (this->plan.mouths.empty()) return std::nullopt;
		return this->plan;
	}
};

/**
 * Plan a straight line that goes from the land below it, or comes out of it.
 * @param start Where the line begins.
 * @param end Where it ends.
 * @param tool What is laid, and what is opened.
 * @return The plan, maybe with a problem. Nothing if the line lies only on the land, or only below it, or is not straight along an axis of the map.
 */
std::optional<WayThroughHill> PlanWayThroughHill(TileIndex start, TileIndex end, const WayThroughHillTool &tool)
{
	if (!IsValidTile(start) || !IsValidTile(end) || start == end || !IsValidTile(tool.open_from) || !IsValidTile(tool.open_to)) return std::nullopt;
	return WayThroughHillPlanner(tool).Plan(start, end);
}

/** Builds such a line, one part after another. In a test each part finds what the parts before it would have built. */
class WayThroughHillBuilder {
	const DoCommandFlags flags;
	const WayThroughHill &plan;
	const WayThroughHillTool &tool;
	CommandCost total{ExpensesType::Construction};
	RoadTunnelTrial roads;
	bool built = false;

	/** @return Whether it worked out, or was there already. */
	template <typename Tbuild>
	CommandCost Part(Tbuild build)
	{
		MapTrial *trial = this->flags.Test(DoCommandFlag::Execute) ? nullptr : MapTrial::Get();
		_cleared_object_areas.clear();
		if (trial != nullptr) trial->StartPart();
		CommandCost ret = build();
		if (ret.Failed()) return ret.GetErrorMessage() == STR_ERROR_ALREADY_BUILT ? CommandCost() : ret;
		if (trial != nullptr) trial->FinishPart();
		this->total.AddCost(ret.GetCost());
		this->built = true;
		return CommandCost();
	}

	CommandCost TrimLand()
	{
		/* A corner takes others with it where the land would be too steep otherwise, so look again whether all are as they have to be. */
		for (int pass = 0; pass < 2; pass++) {
			for (const auto &[corner, height] : this->plan.corners) {
				const int now = TileHeight(corner);
				if (now == height) continue;
				if (Delta(now, height) > 1) return CommandCost(STR_ERROR_WAY_THROUGH_HILL_UNEVEN);
				if (auto ret = this->Part([&] { return Command<Commands::TerraformLand>::Do(this->flags, corner, SLOPE_N, now < height); }); ret.Failed()) return ret;
			}
		}
		for (const auto &[corner, height] : this->plan.corners) {
			if (static_cast<int>(TileHeight(corner)) != height) return CommandCost(STR_ERROR_WAY_THROUGH_HILL_UNEVEN);
		}
		return CommandCost();
	}

	CommandCost DigTrack()
	{
		const RailType railtype = static_cast<RailType>(this->tool.type);
		RailTunnelPlan tunnel;
		for (const auto &mouth : this->plan.mouths) {
			if (!mouth.there) {
				tunnel.mouths.push_back({mouth.tile, this->tool.level, mouth.uphill, railtype});
			} else if (const RailType there = GetBuriedPortalRailType(mouth.tile); !IsCompatibleRail(railtype, there) && !IsCompatibleRail(there, railtype)) {
				return CommandCost(STR_ERROR_UNDERGROUND_OTHER_RAIL_TYPE);
			}
		}
		for (TileIndex tile : this->plan.below) tunnel.pieces.push_back({tile, this->tool.level, TrackToTrackBits(DiagDirToDiagTrack(this->plan.dir)), railtype, DiagDirection::Invalid, false});
		if (tunnel.mouths.empty() && tunnel.pieces.empty()) return CommandCost();
		return this->Part([&] { return BuildRailTunnel(this->flags, tunnel); });
	}

	CommandCost DigRoad(TileIndex start, TileIndex end)
	{
		const RoadType roadtype = static_cast<RoadType>(this->tool.type);
		RoadTunnelPlan tunnel;
		for (const auto &mouth : this->plan.mouths) {
			if (!mouth.there) {
				tunnel.mouths.push_back({mouth.tile, this->tool.level, mouth.uphill, roadtype, false});
			} else if (const RoadType there = static_cast<RoadType>(_unfinished_road_portals.at(mouth.tile)); !HasPowerOnRoad(roadtype, there) && !HasPowerOnRoad(there, roadtype)) {
				return CommandCost(STR_ERROR_UNDERGROUND_OTHER_ROAD_TYPE);
			}
		}
		for (TileIndex tile : this->plan.below) {
			RoadBits bits = AxisToRoadBits(DiagDirToAxis(this->plan.dir));
			/* An end that leads nowhere stops in the middle of its square. */
			if (tile == end && !CanConnectToBuriedRoad(tile, this->plan.dir, this->tool.level, this->tool.type)) bits = DiagDirToRoadBits(ReverseDiagDir(this->plan.dir));
			if (tile == start && !CanConnectToBuriedRoad(tile, ReverseDiagDir(this->plan.dir), this->tool.level, this->tool.type)) bits = DiagDirToRoadBits(this->plan.dir);
			tunnel.pieces.push_back({tile, this->tool.level, bits, roadtype, DiagDirection::Invalid, false, DRD_NONE});
		}
		if (tunnel.mouths.empty() && tunnel.pieces.empty()) return CommandCost();
		return this->Part([&] { return BuildRoadTunnel(this->flags, tunnel, this->flags.Test(DoCommandFlag::Execute) ? nullptr : &this->roads); });
	}

	CommandCost LayOnLand(TileIndex tile, TileIndex start, TileIndex end)
	{
		const DoCommandFlags dry = DoCommandFlags{this->flags}.Set(DoCommandFlag::NoWater);
		if (!this->tool.road) {
			return this->Part([&] { return Command<Commands::BuildRail>::Do(dry, tile, static_cast<RailType>(this->tool.type), DiagDirToDiagTrack(this->plan.dir), BuildRailTrackFlags::None); });
		}
		const RoadType roadtype = static_cast<RoadType>(this->tool.type);
		RoadBits bits = AxisToRoadBits(DiagDirToAxis(this->plan.dir));
		if (tile == end && !CanConnectToRoad(tile, roadtype, this->plan.dir)) bits = DiagDirToRoadBits(ReverseDiagDir(this->plan.dir));
		if (tile == start && !CanConnectToRoad(tile, roadtype, ReverseDiagDir(this->plan.dir))) bits = DiagDirToRoadBits(this->plan.dir);
		return this->Part([&] { return Command<Commands::BuildRoad>::Do(dry, tile, bits, roadtype, DRD_NONE, TownID::Invalid(), BuildRoadFlags::NoCustomBridgeHeads); });
	}

public:
	WayThroughHillBuilder(DoCommandFlags flags, const WayThroughHill &plan, const WayThroughHillTool &tool) : flags(DoCommandFlags{flags}.Set(DoCommandFlag::Auto)), plan(plan), tool(tool) {}

	CommandCost Build(TileIndex start, TileIndex end)
	{
		if (auto ret = this->TrimLand(); ret.Failed()) return ret;
		if (auto ret = this->tool.road ? this->DigRoad(start, end) : this->DigTrack(); ret.Failed()) return ret;
		for (TileIndex tile : this->plan.on_land) {
			if (auto ret = this->LayOnLand(tile, start, end); ret.Failed()) {
				ret.SetTile(tile);
				return ret;
			}
		}
		return this->built ? this->total : CommandCost(STR_ERROR_ALREADY_BUILT);
	}
};

/**
 * Try to build a line that goes below the land, and take everything back.
 * @param[out] changed If not \c nullptr, gets every square whose land would change, with its new slope and height.
 * @return The cost, or the reason why it cannot be built.
 */
CommandCost TryWayThroughHill(DoCommandFlags flags, TileIndex start, TileIndex end, const WayThroughHill &plan, const WayThroughHillTool &tool, std::map<TileIndex, std::pair<Slope, int>> *changed)
{
	if (plan.problem != INVALID_STRING_ID) return CommandCost(plan.problem);
	MapTrial trial;
	WayThroughHillBuilder builder(DoCommandFlags{flags}.Reset(DoCommandFlag::Execute), plan, tool);

	/* A corner that moves by one step takes others along only as far as the land is steep. */
	static constexpr int REACH = 6;
	std::map<TileIndex, std::pair<Slope, int>> before;
	if (changed != nullptr) {
		for (const auto &[corner, height] : plan.corners) {
			for (int x = std::max<int>(0, TileX(corner) - REACH); x < std::min<int>(Map::MaxX(), TileX(corner) + REACH); x++) {
				for (int y = std::max<int>(0, TileY(corner) - REACH); y < std::min<int>(Map::MaxY(), TileY(corner) + REACH); y++) {
					before.try_emplace(TileXY(x, y), GetTileSlopeZ(TileXY(x, y)));
				}
			}
		}
	}
	CommandCost ret = builder.Build(start, end);
	for (const auto &[tile, land] : before) {
		if (const auto now = GetTileSlopeZ(tile); now != land) changed->emplace(tile, now);
	}
	_cleared_object_areas.clear();
	return ret;
}

/**
 * Lay track or road in a straight line that goes from the land into the ground, or comes out of it, with everything that belongs to it.
 * @param flags Type of operation.
 * @param end Where the line ends.
 * @param start Where it begins.
 * @param road Whether it is a road.
 * @param type The type of the track or of the road.
 * @param level The level of the track or the road below the ground, and of the mouths.
 * @param open_from The northern corner of the opened land. Other hills are left as they are.
 * @param open_to Its southern corner.
 * @return The cost, or an error. Either everything is built or nothing.
 */
CommandCost CmdBuildWayThroughHill(DoCommandFlags flags, TileIndex end, TileIndex start, bool road, uint8_t type, int16_t level, TileIndex open_from, TileIndex open_to)
{
	if (!Company::IsValidID(_current_company) || !IsValidTile(start) || !IsValidTile(end) || level < 0 || level > _settings_game.construction.map_height_limit) return CMD_ERROR;
	if (road ? !ValParamRoadType(static_cast<RoadType>(type)) : !ValParamRailType(static_cast<RailType>(type))) return CMD_ERROR;
	if (road && RoadTypeIsTram(static_cast<RoadType>(type))) return CommandCost(STR_BLUEPRINT_ERROR_ROAD_TYPE);
	const WayThroughHillTool tool{road, type, level, open_from, open_to};
	const auto plan = PlanWayThroughHill(start, end, tool);
	if (!plan.has_value()) return CMD_ERROR;
	if (!Object::CanAllocateItem(plan->mouths.size())) return CommandCost(STR_ERROR_TOO_MANY_OBJECTS);

	CommandCost price = TryWayThroughHill(flags, start, end, *plan, tool);
	if (price.Failed() || !flags.Test(DoCommandFlag::Execute)) return price;
	if (price.GetCost() > 0 && !CheckCompanyHasMoney(price)) return price;
	return WayThroughHillBuilder(flags, *plan, tool).Build(start, end);
}

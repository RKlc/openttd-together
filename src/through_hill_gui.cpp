/*
 * This file is part of OpenTTD.
 * OpenTTD is free software; you can redistribute it and/or modify it under the terms of the GNU General Public License as published by the Free Software Foundation, version 2.
 * OpenTTD is distributed in the hope that it will be useful, but WITHOUT ANY WARRANTY; without even the implied warranty of MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.
 * See the GNU General Public License for more details. You should have received a copy of the GNU General Public License along with OpenTTD. If not, see <https://www.gnu.org/licenses/old-licenses/gpl-2.0>.
 */

/** @file through_hill_gui.cpp What one sees of a line that goes into the opened ground, before the button is released. */

#include "stdafx.h"

#include "through_hill.h"

#include "command_func.h"
#include "company_base.h"
#include "company_func.h"
#include "excavation.h"
#include "excavation_gui.h"
#include "gui.h"
#include "own_mouth.h"
#include "rail.h"
#include "road.h"
#include "settings_type.h"
#include "slope_func.h"
#include "strings_func.h"
#include "tile_cmd.h"
#include "tilearea_type.h"
#include "tilehighlight_func.h"
#include "tilehighlight_type.h"
#include "underground_rail.h"
#include "viewport_func.h"
#include "window_func.h"
#include "window_gui.h"
#include "zoning.h"

#include "table/sprites.h"
#include "table/strings.h"

#include <chrono>

#include "safeguards.h"

static std::optional<WayThroughHillTool> _tool_through_hill; ///< What the player drags at this moment, if it may go into the ground.

/** What is shown while the button is held. Only this computer knows of it. */
struct ShownWayThroughHill {
	TileIndex start = INVALID_TILE;
	TileIndex end = INVALID_TILE;
	WayThroughHillTool tool;
	std::optional<WayThroughHill> plan;
	CommandCost cost;
	std::map<TileIndex, std::pair<Slope, int>> changed; ///< The squares whose land will be different.
	std::chrono::steady_clock::time_point found;        ///< When this was found out. The world goes on meanwhile.
};
static ShownWayThroughHill _way_through_hill;

/** What belongs to the tool in the hand, if a part of the land is opened. */
std::optional<WayThroughHillTool> GetWayThroughHillTool(bool road, uint8_t type)
{
	if ((!_underground_rail_view && !SurfaceAction::IsGoingOn()) || _rail_slice_level < 0 || !Company::IsValidID(_local_company)) return std::nullopt;
	if (road && RoadTypeIsTram(static_cast<RoadType>(type))) return std::nullopt;
	WayThroughHillTool tool{road, type, static_cast<int16_t>(_rail_slice_level), TileXY(1, 1), TileXY(Map::MaxX() - 1, Map::MaxY() - 1)};
	if (_excavation.open) {
		if (_excavation.IsEmpty()) return std::nullopt;
		const auto inside = [](int x, int y) { return TileXY(Clamp<int>(x, 1, Map::MaxX() - 1), Clamp<int>(y, 1, Map::MaxY() - 1)); };
		tool.open_from = inside(_excavation.left, _excavation.top);
		tool.open_to = inside(_excavation.right, _excavation.bottom);
	}
	return tool;
}

/** Is a track or a road dragged, and not anything else with the same tools? */
static bool IsWayDragged()
{
	if (_special_mouse_mode != SpecialMouseMode::Sizing || !_tool_through_hill.has_value()) return false;
	switch (_thd.select_proc) {
		case DDSP_PLACE_RAIL:
		case DDSP_PLACE_ROAD_X_DIR:
		case DDSP_PLACE_ROAD_Y_DIR:
		case DDSP_PLACE_AUTOROAD: return true;
		default: return false;
	}
}

/** Is a track or a road dragged while a part of the land is opened? It may begin on the land and go on below it, or the other way round. */
bool MayDragThroughHill()
{
	return HasExcavation() && IsWayDragged();
}

/** Say what is dragged, before its length is measured. */
void UseToolThroughHill(const std::optional<WayThroughHillTool> &tool)
{
	_tool_through_hill = tool;
}

/** Have all squares drawn anew on which something is shown, with the masonry that stands out above them. */
static void MarkWayThroughHillDirty()
{
	const auto mark = [](TileIndex tile) {
		if (tile < Map::Size() && IsValidTile(tile)) MarkTileDirtyByTile(tile, VMDF_NOT_MAP_MODE, 4, _rail_slice_level);
		if (tile < Map::Size() && IsValidTile(tile)) MarkTileDirtyByTile(tile, VMDF_NOT_MAP_MODE);
	};
	if (!_way_through_hill.plan.has_value()) return;
	for (const auto &mouth : _way_through_hill.plan->mouths) mark(mouth.tile);
	for (const auto &[tile, land] : _way_through_hill.changed) mark(tile);
	const TileIndex start = _way_through_hill.start, end = _way_through_hill.end;
	if (!IsValidTile(start) || !IsValidTile(end)) return;
	for (TileIndex tile : TileArea(start, end)) mark(tile);
}

/** Nothing is dragged any more. */
void HideWayThroughHill()
{
	if (_way_through_hill.start == INVALID_TILE) return;
	MarkWayThroughHillDirty();
	_way_through_hill = {};
}

/** Another world begins. */
void ForgetWayThroughHill()
{
	_way_through_hill = {};
	_tool_through_hill.reset();
}

/**
 * Show what the line that is dragged would become, if it goes from the land into the ground.
 * @param start Where it begins.
 * @param end Where the mouse is.
 * @return Whether that is so. Otherwise it is measured as always.
 */
bool ShowWayThroughHill(TileIndex start, TileIndex end)
{
	if (!IsWayDragged()) return false;
	ShownWayThroughHill &shown = _way_through_hill;
	const auto now = std::chrono::steady_clock::now();
	if (shown.start != start || shown.end != end || shown.tool != *_tool_through_hill || now - shown.found > std::chrono::milliseconds(500)) {
		ShownWayThroughHill next{start, end, *_tool_through_hill, PlanWayThroughHill(start, end, *_tool_through_hill), {}, {}, now};
		if (next.plan.has_value()) next.cost = TryWayThroughHill(DoCommandFlag::Auto, start, end, *next.plan, next.tool, &next.changed);
		MarkWayThroughHillDirty();
		shown = std::move(next);
		MarkWayThroughHillDirty();
	}
	if (!shown.plan.has_value()) return false;
	if (!_settings_client.gui.measure_tooltip) return true;

	const uint length = DistanceManhattan(start, end) + 1;
	const auto mouths = std::ranges::count_if(shown.plan->mouths, [](const auto &mouth) { return !mouth.there; });
	EncodedString text;
	if (shown.cost.Failed()) {
		text = GetEncodedString(STR_MEASURE_THROUGH_HILL_IMPOSSIBLE, length, shown.cost.GetErrorMessage() == INVALID_STRING_ID ? STR_ERROR_SITE_UNSUITABLE_FOR_TUNNEL : shown.cost.GetErrorMessage());
	} else if (!shown.changed.empty()) {
		text = GetEncodedString(STR_MEASURE_THROUGH_HILL_LANDSCAPING, length, mouths, shown.changed.size(), shown.cost.GetCost());
	} else if (mouths != 0) {
		text = GetEncodedString(STR_MEASURE_THROUGH_HILL_MOUTHS, length, mouths, shown.cost.GetCost());
	} else {
		text = GetEncodedString(STR_MEASURE_THROUGH_HILL, length, shown.cost.GetCost());
	}
	GuiShowTooltips(_thd.GetCallbackWnd(), std::move(text), TooltipCloseCondition::ExitViewport);
	return true;
}

/** Draw the masonry of a mouth that is not there yet. */
static void DrawPlannedMouth(const TileInfo &land, DiagDirection dir)
{
	const WayThroughHillTool &tool = _way_through_hill.tool;
	SpriteID image;
	if (HasOwnMouth(&land)) {
		image = GetOwnMouth(&land, dir, tool.road);
	} else {
		image = (tool.road ? SPR_TUNNEL_ENTRY_REAR_ROAD : GetRailTypeInfo(static_cast<RailType>(tool.type))->base_sprites.tunnel) + 2 * to_underlying(dir);
	}
	DrawSelectionSprite(image, PAL_NONE, &land, 0, FoundationPart::Normal);
	AddSortableSpriteToDraw(image + 1, PAL_NONE, land, _own_mouth_bounds[dir]);
}

/**
 * Draw what the line that is dragged would change on a square.
 * @param[in,out] ti The square. If the line goes over it, it gets the height and the slope on which the track or the road will lie.
 * @return Whether the line goes over it.
 */
bool DrawWayThroughHill(TileInfo &ti)
{
	const ShownWayThroughHill &shown = _way_through_hill;
	if (!shown.plan.has_value() || ti.tile == INVALID_TILE) return false;

	const auto mouth = std::ranges::find(shown.plan->mouths, ti.tile, &WayThroughHill::Mouth::tile);
	const bool is_mouth = mouth != shown.plan->mouths.end();
	const bool is_below = !is_mouth && std::ranges::find(shown.plan->below, ti.tile) != shown.plan->below.end();
	const auto change = shown.changed.find(ti.tile);
	if (change != shown.changed.end()) {
		if (!is_mouth && IsSquareOpened(ti.tile)) {
			DrawZoningSquare(&ti, SPR_ZONING_INNER_HIGHLIGHT_YELLOW, true);
		} else {
			TileInfo land = ti;
			land.tileh = change->second.first;
			land.z = change->second.second * static_cast<int>(TILE_HEIGHT);
			DrawZoningSquare(&land, SPR_ZONING_INNER_HIGHLIGHT_YELLOW, true);
			if (!is_mouth && !is_below) ti = land;
		}
	}
	if (is_mouth) {
		ti.tileh = SLOPE_FLAT;
		ti.z = shown.tool.level * static_cast<int>(TILE_HEIGHT);
		if (!mouth->there && shown.cost.Succeeded()) DrawPlannedMouth(ti, mouth->uphill);
		return true;
	}
	return IsInsideMM(TileX(ti.tile), std::min(TileX(shown.start), TileX(shown.end)), std::max(TileX(shown.start), TileX(shown.end)) + 1) &&
			IsInsideMM(TileY(ti.tile), std::min(TileY(shown.start), TileY(shown.end)), std::max(TileY(shown.start), TileY(shown.end)) + 1);
}

/**
 * Build the line, if it goes from the land into the ground.
 * @param start Where it begins.
 * @param end Where it ends.
 * @param road Whether it is a road.
 * @param type Its type.
 * @return Whether it is such a line. Otherwise it is built as always.
 */
bool BuildWayThroughHill(TileIndex start, TileIndex end, bool road, uint8_t type)
{
	const auto tool = GetWayThroughHillTool(road, type);
	if (!tool.has_value() || !PlanWayThroughHill(start, end, *tool).has_value()) return false;
	Command<Commands::BuildWayThroughHill>::Post(road ? STR_ERROR_CAN_T_BUILD_ROAD_HERE : STR_ERROR_CAN_T_BUILD_RAILROAD_TRACK,
			road ? CommandCallback::PlaySound_CONSTRUCTION_OTHER : CommandCallback::PlaySound_CONSTRUCTION_RAIL,
			end, start, road, type, tool->level, tool->open_from, tool->open_to);
	return true;
}

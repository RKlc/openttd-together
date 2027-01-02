/*
 * This file is part of OpenTTD.
 * OpenTTD is free software; you can redistribute it and/or modify it under the terms of the GNU General Public License as published by the Free Software Foundation, version 2.
 * OpenTTD is distributed in the hope that it will be useful, but WITHOUT ANY WARRANTY; without even the implied warranty of MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.
 * See the GNU General Public License for more details. You should have received a copy of the GNU General Public License along with OpenTTD. If not, see <https://www.gnu.org/licenses/old-licenses/gpl-2.0>.
 */

/** @file excavation_gui.cpp The player drags the handles of the excavation. */

#include "stdafx.h"

#include "below_ground.h"
#include "company_base.h"
#include "company_func.h"
#include "excavation.h"
#include "excavation_gui.h"
#include "gfx_func.h"
#include "gui.h"
#include "landscape.h"
#include "map_func.h"
#include "settings_type.h"
#include "strings_func.h"
#include "through_hill.h"
#include "tilehighlight_func.h"
#include "timer/timer.h"
#include "timer/timer_window.h"
#include "underground_rail.h"
#include "viewport_func.h"
#include "window_func.h"
#include "window_gui.h"
#include "zoom_func.h"

#include "table/sprites.h"
#include "table/strings.h"

#include "safeguards.h"

/** Which part of its picture the player can take a handle by, seen from its foot, in points of the nearest zoom. */
static constexpr Rect POLE_GRIP{-14, -168, 70, 12};
static constexpr Rect DIGGER_GRIP{-82, -124, 74, 15};

/** What the player is dragging. */
struct ExcavationDrag {
	ExcavationHandle handle = ExcavationHandle::End; ///< The handle, or the end for none.
	Point away{}; ///< How far the pointer is from its foot, in the numbers of the viewport.
	Point from{}; ///< The place on the map where its foot was at the beginning.
	ExcavationArea before; ///< What was opened at the beginning.
	WindowClass window_class = WindowClass::Invalid; ///< The window in which it is dragged.
	WindowNumber window_number{}; ///< And its number.
};

static ExcavationDrag _drag;

/** Where does the digger stand? Beside the upper right edge, where nothing is opened. */
static Point GetPlaceOfDigger(const ExcavationArea &area, const ExcavationTips &tips)
{
	const Point top = tips[static_cast<size_t>(ExcavationHandle::Top)];
	auto place = [](int x, int y, int dx, int dy) { return Point{Clamp(x * int(TILE_SIZE) + dx, 1, int(Map::MaxX() * TILE_SIZE) - 1), Clamp(y * int(TILE_SIZE) + dy, 1, int(Map::MaxY() * TILE_SIZE) - 1)}; };
	auto opened = [&area](Point at) { const int x = at.x / int(TILE_SIZE), y = at.y / int(TILE_SIZE); return area.Contains(x, y) && IsSquareAboveLevel(TileXY(x, y)); };
	/* On the top of a hill the edge is not straight: from the top on it is followed downwards until there is room. */
	for (int along = 2; along < 8; along++) {
		for (int aside = 0; aside < 4; aside++) {
			const Point at = place(top.x - aside, top.y + along, -11, 5);
			if (!opened(at) && !opened({at.x - 8, at.y}) && !opened({at.x, at.y + 8})) return at;
		}
	}
	return place(area.left, area.top + 2, -11, 5);
}

/** Get the handles as they stand now. While the player drags one they stand where the excavation will be. */
ExcavationHandlePictures GetExcavationHandles()
{
	static constexpr SpriteID POLES = SPR_TUNNEL_MOUTHS_BASE + 146;
	const ExcavationArea &area = _excavation_plan.shown ? _excavation_plan.area : _excavation;
	const ExcavationTips &tips = _excavation_plan.shown ? _excavation_plan.tips : _excavation.tips;
	const PaletteID colour = Company::IsValidID(_local_company) ? GetCompanyPalette(_local_company) : PAL_NONE;

	ExcavationHandlePictures handles;
	for (size_t i = 0; i < tips.size(); i++) {
		const Point &tip = tips[i];
		handles[i] = {static_cast<SpriteID>(POLES + i), colour, RemapCoords(tip.x * TILE_SIZE, tip.y * TILE_SIZE, TileHeight(TileXY(tip.x, tip.y)) * TILE_HEIGHT)};
	}
	const Point digger = GetPlaceOfDigger(area, tips);
	handles.back() = {static_cast<SpriteID>(POLES + tips.size()), PAL_NONE, RemapCoords2(digger.x, digger.y)};
	return handles;
}

/** From far away the handles stay as large on the screen as from a middle distance. */
ZoomLevel GetZoomOfHandles(ZoomLevel zoom)
{
	return std::min(zoom, ZoomLevel::Normal);
}

/** Find the handle at a place on the screen. */
static ExcavationHandle GetHandleAt(const Viewport *vp, int x, int y, Point &away)
{
	if (!HasExcavation() || !_excavation.opened || vp->zoom >= ZoomLevel::DrawMap || _game_mode == GameMode::Menu) return ExcavationHandle::End;
	const ExcavationHandlePictures handles = GetExcavationHandles();
	const ZoomLevel zoom = GetZoomOfHandles(vp->zoom);
	/* The last one is drawn over the others. */
	for (size_t i = handles.size(); i-- > 0;) {
		const Point foot{UnScaleByZoom(handles[i].foot.x - vp->virtual_left, vp->zoom) + vp->left, UnScaleByZoom(handles[i].foot.y - vp->virtual_top, vp->zoom) + vp->top};
		const Rect &grip = i == static_cast<size_t>(ExcavationHandle::Digger) ? DIGGER_GRIP : POLE_GRIP;
		const int dx = ScaleByZoom(x - foot.x, zoom), dy = ScaleByZoom(y - foot.y, zoom);
		if (dx < grip.left || dx > grip.right || dy < grip.top || dy > grip.bottom) continue;
		away = {ScaleByZoom(x - foot.x, vp->zoom), ScaleByZoom(y - foot.y, vp->zoom)};
		return static_cast<ExcavationHandle>(i);
	}
	return ExcavationHandle::End;
}

/** What does the thing below the pointer do? */
StringID GetExcavationTooltipAt(const Viewport *vp, Point pt)
{
	Point away;
	switch (GetHandleAt(vp, pt.x, pt.y, away)) {
		case ExcavationHandle::End: return STR_NULL;
		case ExcavationHandle::Digger: return STR_EXCAVATION_TOOLTIP_DIGGER;
		default: return STR_EXCAVATION_TOOLTIP_POLE;
	}
}

/** Show what would be opened if the player let go now. It does not go where nothing would be opened, such as beyond a hill. */
static void ShowPlan(const ExcavationArea &wanted)
{
	if (_excavation_plan.shown && _excavation_plan.wanted == wanted) return;
	const ExcavationArea area = ClearExcavationEdges(wanted);
	if (!IsAnythingToOpen(area)) return;
	_excavation_plan.wanted = wanted;
	_excavation_plan.area = area;
	_excavation_plan.tips = GetExcavationTips(_excavation_plan.area);
	_excavation_plan.shown = true;
	MarkWholeNonMapViewportsDirty();
	if (_settings_client.gui.measure_tooltip) {
		GuiShowTooltips(GetMainWindow(), GetEncodedString(STR_MEASURE_AREA, _excavation_plan.area.LengthX(), _excavation_plan.area.LengthY()), TooltipCloseCondition::ExitViewport);
	}
}

/** Nobody drags a handle any more. */
static void EndDrag()
{
	_drag.handle = ExcavationHandle::End;
	_excavation_plan.shown = false;
	CloseWindowById(WindowClass::ToolTips, 0);
	MarkWholeNonMapViewportsDirty();
}

/** The player lets go of the handle without moving the excavation, or the view below the ground ends. */
void CancelExcavationDrag()
{
	if (_drag.handle != ExcavationHandle::End) EndDrag();
}

/**
 * The player has clicked on the map.
 * @param vp The viewport.
 * @param x Where, on the screen.
 * @param y Where, on the screen.
 * @return Whether it was a handle, which is dragged from now on.
 */
bool ClickExcavationHandle(const Viewport *vp, int x, int y)
{
	Point away;
	const ExcavationHandle handle = GetHandleAt(vp, x, y, away);
	if (handle == ExcavationHandle::End) return false;
	const Window *w = FindWindowFromPt(x, y);
	if (w == nullptr) return false;

	CloseWindowById(WindowClass::ToolTips, 0);
	_drag.handle = handle;
	_drag.away = away;
	_drag.window_class = w->window_class;
	_drag.window_number = w->window_number;
	/* On the top of a hill the land ends before the edges do. The handle stands where it ends, so there the edges are, too. */
	_drag.before = handle == ExcavationHandle::Digger ? _excavation.wanted : TrimExcavation(_excavation);
	const Point foot = GetExcavationHandles()[static_cast<size_t>(handle)].foot;
	_drag.from = InverseRemapCoords2(foot.x, foot.y, true);
	return true;
}

/**
 * Move one edge, but leave the excavation as long as it has to be, and no longer than it may be.
 * @param[in,out] first The first row of squares.
 * @param[in,out] last The last row of squares.
 * @param at_first Whether the first row moves, or the last one.
 * @param by How many squares it is moved.
 * @param least How many rows there are at least.
 * @param largest How many rows there are at most.
 * @param end The last row of the map.
 */
static void MoveEdge(int &first, int &last, bool at_first, int by, int least, int largest, int end)
{
	const int now = last - first + 1, length = Clamp(at_first ? now - by : now + by, std::min(now, least), std::max(now, largest));
	if (at_first) first = std::max(1, last - length + 1); else last = std::min(end - 1, first + length - 1);
}

/**
 * Get what is to be opened when a handle is dragged.
 * @param handle The handle.
 * @param before What was to be opened before.
 * @param by_x How many squares it is dragged along x.
 * @param by_y How many squares it is dragged along y.
 * @return The digger takes everything along, a pole only the two edges that meet there. They keep to the limits of the player's settings and of the map.
 */
ExcavationArea GetDraggedExcavation(ExcavationHandle handle, const ExcavationArea &before, int by_x, int by_y)
{
	ExcavationArea area = before;
	const int end_x = Map::MaxX(), end_y = Map::MaxY();
	if (handle == ExcavationHandle::Digger) {
		const int x = Clamp(by_x, std::min(0, 1 - area.left), std::max(0, end_x - 1 - area.right)), y = Clamp(by_y, std::min(0, 1 - area.top), std::max(0, end_y - 1 - area.bottom));
		return {area.left + x, area.top + y, area.right + x, area.bottom + y};
	}
	const int least = GetLeastExcavation((area.left + area.right) / 2, (area.top + area.bottom) / 2), largest = GetLargestExcavation();
	MoveEdge(area.left, area.right, handle == ExcavationHandle::Top || handle == ExcavationHandle::Right, by_x, least, largest, end_x);
	MoveEdge(area.top, area.bottom, handle == ExcavationHandle::Top || handle == ExcavationHandle::Left, by_y, least, largest, end_y);
	return area;
}

/**
 * Go on with what the player is dragging.
 * @param put_back Whether the player does not want it any more.
 * @return Whether a handle is dragged, so that the mouse does nothing else.
 */
bool DragExcavationHandle(bool put_back)
{
	if (_drag.handle == ExcavationHandle::End) return false;
	const Window *w = FindWindowById(_drag.window_class, _drag.window_number);
	if (put_back || w == nullptr || w->viewport == nullptr || !HasExcavation()) {
		EndDrag();
		return true;
	}
	if (_left_button_down) {
		const Viewport *vp = w->viewport;
		const Point pointer{ScaleByZoom(_cursor.pos.x - vp->left, vp->zoom) + vp->virtual_left, ScaleByZoom(_cursor.pos.y - vp->top, vp->zoom) + vp->virtual_top};
		const Point at = InverseRemapCoords2(pointer.x - _drag.away.x, pointer.y - _drag.away.y, true);
		auto squares = [](int distance) { return DivTowardsNegativeInf(distance + int(TILE_SIZE) / 2, int(TILE_SIZE)); };
		const ExcavationArea area = GetDraggedExcavation(_drag.handle, _drag.before, squares(at.x - _drag.from.x), squares(at.y - _drag.from.y));
		if (_excavation_plan.shown || area != _drag.before) ShowPlan(area);
		return true;
	}
	if (_excavation_plan.shown) {
		_excavation.wanted = _excavation_plan.wanted;
		SettleExcavation();
	}
	EndDrag();
	return true;
}

/** What stands on the land changes, and the edges jump over what was built at them meanwhile. */
static const IntervalTimer<TimerWindow> _settle_excavation{TimerWindow::TPeriod(1000), [](auto) {
	if (HasExcavation() && _drag.handle == ExcavationHandle::End && SettleExcavation()) MarkWholeNonMapViewportsDirty();
}};

static bool _surface_action = false; ///< Whether a tool is used beside the excavation at this moment.

/** @param beside Whether the tool is used beside the excavation. If not, nothing happens. */
SurfaceAction::SurfaceAction(bool beside)
{
	if (!beside || _surface_action || !HasExcavation()) return;
	this->begun = true;
	_surface_action = true;
	_underground_rail_view = false;
}

SurfaceAction::~SurfaceAction()
{
	if (this->begun) ViewChanges();
}

/** Is a tool used beside the excavation at this moment? */
bool SurfaceAction::IsGoingOn()
{
	return _surface_action;
}

/** What the tool has done changes the view: it was below the ground all the time. */
void SurfaceAction::ViewChanges()
{
	if (!_surface_action) return;
	_surface_action = false;
	_underground_rail_view = true;
}

/** Another world begins, and nothing of it is opened yet. */
void ForgetExcavation()
{
	_drag = {};
	_surface_action = false;
	_underground_rail_view = false;
	_excavation = {};
	_excavation_plan = {};
	ForgetWayThroughHill();
	ForgetFollowedLayer();
	ForgetStationFrames();
}

/** Get the level on which the tool in the hand works where the mouse pointer is, or INT16_MIN for the surface. */
int16_t GetLevelOfTool()
{
	return _underground_rail_view && !IsPointerBesideExcavation() ? static_cast<int16_t>(_rail_slice_level) : INT16_MIN;
}

/*
 * This file is part of OpenTTD.
 * OpenTTD is free software; you can redistribute it and/or modify it under the terms of the GNU General Public License as published by the Free Software Foundation, version 2.
 * OpenTTD is distributed in the hope that it will be useful, but WITHOUT ANY WARRANTY; without even the implied warranty of MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.
 * See the GNU General Public License for more details. You should have received a copy of the GNU General Public License along with OpenTTD. If not, see <https://www.gnu.org/licenses/old-licenses/gpl-2.0>.
 */

/** @file ground_grid.cpp When the grid is shown, and how its lines look. */

#include "stdafx.h"

#include "ground_grid.h"
#include "openttd.h"
#include "settings_func.h"
#include "settings_type.h"
#include "tilehighlight_func.h"
#include "viewport_func.h"

#include "safeguards.h"

static bool _grid_wanted = false; ///< Whether the player has switched it on, or holds a tool with which it comes.

/**
 * Is this a tool that builds something, or that tells something about the land?
 * @param mode What the mouse does on the map.
 * @param owner The window to which the tool belongs.
 */
bool IsToolForLand(HighLightStyle mode, WindowClass owner)
{
	if ((mode & HT_DRAG_MASK) == HT_NONE) return false; // There is none, or it only looks for a vehicle.
	switch (owner) {
		/* They look for a station, a depot, a vehicle or a signal. */
		case WindowClass::VehicleOrders:
		case WindowClass::OrderList:
		case WindowClass::OrderListEditor:
		case WindowClass::OrderListTimetable:
		case WindowClass::OrderListSchedule:
		case WindowClass::VehicleTimetable:
		case WindowClass::ScheduledDispatchSlots:
		case WindowClass::DepartureBoard:
		case WindowClass::PassengerTicketQuery:
		case WindowClass::StationView:
		case WindowClass::WaypointView:
		case WindowClass::VehicleView:
		case WindowClass::VehicleDepot:
		case WindowClass::TrainList:
		case WindowClass::RoadVehicleList:
		case WindowClass::ShipList:
		case WindowClass::AircraftList:
		case WindowClass::TraceRestrict:
		case WindowClass::TraceRestrictSlots:
		case WindowClass::TraceRestrictCounters:
		case WindowClass::ProgrammablePresigProgram:
			return false;

		default:
			return true;
	}
}

/** See whether the grid is wanted now, after the player has taken a tool or put it down, or has changed a setting. */
void UpdateGrid()
{
	const bool wanted = _settings_client.gui.show_grid || (_settings_client.gui.grid_with_tool && IsToolForLand(_thd.place_mode, _thd.window_class));
	if (std::exchange(_grid_wanted, wanted) != wanted) MarkWholeNonMapViewportsDirty();
}

/** Switch the grid on or off. With a tool it comes by itself, whatever this switch says. */
void FlipGrid()
{
	_settings_client.gui.show_grid = !_settings_client.gui.show_grid;
	UpdateGrid();
}

/** Is the grid drawn now? */
bool IsGridShown()
{
	return _grid_wanted && _game_mode != GameMode::Menu;
}

/** @param zoom How far away one is, 0 for the nearest. */
GridLines::GridLines(uint zoom)
{
	static constexpr std::array<float, 5> STRENGTH{.105f, .105f, .105f, .08f, .04f};
	this->strength = zoom < STRENGTH.size() && IsGridShown() ? STRENGTH[zoom] : 0.f;
	this->across = 114.5f / (1 << zoom);
}

/**
 * Draw a line over the ground: a light one on dark ground such as grass, and a dark one on sand and snow.
 * @param c The ground.
 * @param cover How much of the pixel the line covers.
 * @param around How bright the ground around it is on the whole, from 0 to 255. A single stone or blade of grass does not change the line.
 */
Colour GridLines::Draw(Colour c, float cover, float around) const
{
	static constexpr float BRIGHT = 117.f; // From here on the line is dark.
	static constexpr float SAND = 152.f, SNOW = 206.f; // As bright as these are. On snow a line is one fifth weaker than on sand, or it would be too strong.
	const int part = int(256 * this->strength * cover * (1 - .2f * std::clamp((around - SAND) / (SNOW - SAND), 0.f, 1.3f)));
	const int to = around < BRIGHT ? 255 : 0;
	auto of = [part, to](int ground) { return static_cast<uint8_t>(ground + ((to - ground) * part >> 8)); };
	return Colour(of(c.r), of(c.g), of(c.b));
}

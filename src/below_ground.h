/*
 * This file is part of OpenTTD.
 * OpenTTD is free software; you can redistribute it and/or modify it under the terms of the GNU General Public License as published by the Free Software Foundation, version 2.
 * OpenTTD is distributed in the hope that it will be useful, but WITHOUT ANY WARRANTY; without even the implied warranty of MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.
 * See the GNU General Public License for more details. You should have received a copy of the GNU General Public License along with OpenTTD. If not, see <https://www.gnu.org/licenses/old-licenses/gpl-2.0>.
 */

/** @file below_ground.h Finding what lies below the ground: the way there from windows and labels, the pins in the titles of windows, and the frame around the tiles of a station. */

#ifndef BELOW_GROUND_H
#define BELOW_GROUND_H

#include "gfx_type.h"
#include "station_type.h"
#include "strings_type.h"
#include "tile_type.h"
#include "vehicle_type.h"
#include "widget_type.h"
#include "window_type.h"
#include "zoom_type.h"

#include <vector>

struct BaseStation;
struct Window;
enum class TooltipCloseCondition : uint8_t;

/** A place on the map, on the surface or on a level below it. */
struct MapPlace {
	static constexpr int16_t SURFACE = INT16_MIN; ///< The level of everything that does not lie below the ground.

	TileIndex tile = INVALID_TILE; ///< The tile.
	int16_t level = SURFACE;       ///< The level, in the height levels of the map.

	/** Does it lie below the ground? */
	bool IsBelow() const { return this->level != SURFACE; }
};

void ShowBelowGround(TileIndex tile, int level, bool own_view);
void ShowOnSurface(TileIndex tile, bool own_view, int z = -1);
void ShowMapPlace(const MapPlace &place, bool own_view);

/** Tiles of a station that lie side by side, all on the surface, on a bridge, or on the same level below the ground. */
struct StationPart {
	int16_t level = MapPlace::SURFACE; ///< The level below the ground.
	bool deck = false;                 ///< They lie on a bridge.
	bool rail = false;                 ///< Trains stop here.
	bool road = false;                 ///< Road vehicles stop here.
	std::vector<TileIndex> tiles;      ///< The tiles, sorted.

	/** Does it lie below the ground? */
	bool IsBelow() const { return this->level != MapPlace::SURFACE; }
	TileIndex GetCentre() const;
};

/** One side of a tile, as a piece of the line around a part of a station. */
struct OutlineSide {
	TileIndex tile; ///< The tile. It lies on the inner side of the line.
	uint8_t side;   ///< The side: towards the smaller Y, the larger X, the larger Y and the smaller X. So the line goes from corner to corner around the tile.

	bool operator==(const OutlineSide &) const = default;
};

std::vector<std::vector<TileIndex>> SplitIntoParts(std::vector<TileIndex> tiles);
std::vector<std::vector<OutlineSide>> GetOutline(const std::vector<TileIndex> &tiles);

std::vector<StationPart> GetStationParts(const BaseStation &st);
std::vector<StationPart> GetStationPartsBelow(const BaseStation &st);
int GetDepthBelowGround(TileIndex tile, int level);
MapPlace GetStopPlace(const BaseStation &st, VehicleType type);
MapPlace GetOrderPlace(const Vehicle &v);
int16_t GetVehicleLevel(const Vehicle &v);
bool ShowStationOfLabelBelowGround();

static constexpr uint64_t LABEL_BELOW_GROUND = 1 << 16; ///< Added to the facilities of a station when its label is made: it has a part below the ground.
uint64_t GetLabelFacilities(const BaseStation &st);

void SetLocationPin(Window &w, WidgetID widget, bool below);

/** The two pins in the title of a window about a station or a waypoint: one for its part on the surface, one for that below the ground. */
class LocationPins {
public:
	LocationPins(Window &window, WidgetID surface_selection, WidgetID below_selection, WidgetID below_pin);
	~LocationPins();
	LocationPins(const LocationPins &) = delete;
	LocationPins &operator=(const LocationPins &) = delete;

	void Init(StationID station);
	void ShowBelow(bool own_view);
	void ShowSurface(bool own_view, TileIndex usual);
	bool ShowTooltip(WidgetID widget, TooltipCloseCondition close_cond);
	void Refresh();

private:
	/** Which of the two are there. */
	struct Needed {
		bool surface = true;
		bool below = false;

		bool operator==(const Needed &) const = default;
	};

	Needed GetNeeded() const;

	Window &window;                           ///< The window.
	const WidgetID surface_selection;         ///< What holds the pin for the surface.
	const WidgetID below_selection;           ///< What holds the one for below the ground.
	const WidgetID below_pin;                 ///< The pin for below the ground itself.
	StationID station = StationID::Invalid(); ///< The station or waypoint.
	Needed shown;                             ///< What the window shows now.
	size_t next = 0;                          ///< The part that the next click goes to.
};

void UpdateStationFrames();
void ForgetStationFrames();
void DrawStationFrames(const DrawPixelInfo &dpi, ZoomLevel zoom);

#endif /* BELOW_GROUND_H */

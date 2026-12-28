/*
 * This file is part of OpenTTD.
 * OpenTTD is free software; you can redistribute it and/or modify it under the terms of the GNU General Public License as published by the Free Software Foundation, version 2.
 * OpenTTD is distributed in the hope that it will be useful, but WITHOUT ANY WARRANTY; without even the implied warranty of MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.
 * See the GNU General Public License for more details. You should have received a copy of the GNU General Public License along with OpenTTD. If not, see <https://www.gnu.org/licenses/old-licenses/gpl-2.0>.
 */

/** @file map_trial.h The tests of a command that does many things one after another find what the things before them would have built. */

#ifndef MAP_TRIAL_H
#define MAP_TRIAL_H

#include "map_func.h"
#include "company_type.h"

#include <functional>
#include <vector>

/**
 * A command that does many things can test each of them only in the world as it is. But a track is to be laid on land that an earlier part has levelled,
 * and a signal belongs on a track that is not there yet. While a trial lives, each part that can be done changes the map, the records of what lies below
 * the ground, the airport of a station that is cleared and the limits of the company, and nothing else: no other station, no vehicle and no window hears
 * of it, nothing is drawn, and nobody pays. At the end everything is as it was, the last change taken back first. So whatever else changes these for a
 * test has to end in the same order. And whatever is looked up in a record during a test may be gone from the map: look at the tile first.
 *
 * A command takes part by #Later, in its test and only there. What it leaves there is done as soon as the part that it belongs to has succeeded.
 */
class MapTrial {
public:
	using Change = std::function<void(MapTrial &)>;

	MapTrial();
	MapTrial(const MapTrial &) = delete;
	MapTrial &operator=(const MapTrial &) = delete;
	~MapTrial();

	/** The trial that runs now, or \c nullptr. */
	static MapTrial *Get() { return MapTrial::running; }

	/** Change the map as soon as the current part has succeeded. */
	void Later(Change change) { this->waiting.push_back(std::move(change)); }

	void StartPart() { this->waiting.clear(); }
	void FinishPart();
	void HandOver();

	void Keep(TileIndex tile);
	void ClearTile(TileIndex tile);

	/** Say how to take back a change of something that is no tile. */
	void TakeBack(std::function<void()> undo) { this->others.push_back(std::move(undo)); }

private:
	/** A tile before it was changed. */
	struct KeptTile {
		TileIndex tile;
		Tile::TileBase base;
		Tile::TileExtended extended;
	};

	static inline MapTrial *running = nullptr;
	MapTrial *outer;                           ///< The trial that goes on when this one ends.
	std::vector<Change> waiting;               ///< What the current part would change.
	std::vector<KeptTile> kept;                ///< Every tile that was changed, once for each change.
	std::vector<std::function<void()>> others; ///< How the other changes are taken back.
	CompanyID company;                         ///< The company whose limits are counted down as in earnest.
	uint32_t terraform_limit = 0;
	uint32_t clear_limit = 0;

	void Bare(TileIndex tile);
	void LeaveWater(TileIndex tile);
};

#endif /* MAP_TRIAL_H */

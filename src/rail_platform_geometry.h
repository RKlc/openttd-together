/*
 * This file is part of OpenTTD.
 * OpenTTD is free software; you can redistribute it and/or modify it under the terms of the GNU General Public License as published by the Free Software Foundation, version 2.
 * OpenTTD is distributed in the hope that it will be useful, but WITHOUT ANY WARRANTY; without even the implied warranty of MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.
 * See the GNU General Public License for more details. You should have received a copy of the GNU General Public License along with OpenTTD. If not, see <https://www.gnu.org/licenses/old-licenses/gpl-2.0>.
 */

/** @file rail_platform_geometry.h Distances along a connected station platform. */

#ifndef RAIL_PLATFORM_GEOMETRY_H
#define RAIL_PLATFORM_GEOMETRY_H

#include <optional>
#include "rail_type.h"
#include "station_map.h"

std::vector<RailPlatformPosition> GetDiagonalStationDrag(TileIndex start, TileIndex end, Track track);

/** Height in terrain levels of one corner track on its railway foundation. */
int GetCornerRailHeight(Slope slope, int base, TrackBits tracks, Track track);

/** Height in terrain levels of the rail beside this platform. */
int GetRailPlatformHeight(TileIndex tile, Track track);

/** Whether changing the tracks leaves all remaining corner tracks at their old heights. */
bool CanChangeDiagonalStationTracks(Slope slope, TrackBits current, TrackBits future);

/**
 * Advance from a station platform to the connected piece, including across bends.
 * @param p The position. It is moved when there is such a piece.
 * @param usable The kinds of track that a train can use, when only the part of the platform that serves this train is asked for. None for all of it.
 */
bool AdvanceRailPlatform(RailPlatformPosition &p, RailTypes usable = {});

/**
 * Distance to the platform exit, including the entire origin piece, in train movement steps.
 * @param origin Where to begin, and in which direction.
 * @param usable The kinds of track that a train can use, when it is about where this train can stand: an electric one has no use for the part without wires. None for all of it.
 */
int GetRailPlatformLengthAhead(RailPlatformPosition origin, RailTypes usable = {});

/**
 * Go back from the end of a platform to the last piece that a train can use.
 * @param p A piece of the platform, in the direction of travel. It is moved back while the train has no use for it.
 * @param usable The kinds of track that the train can use. None for all of them.
 * @return How far it was moved, in train movement steps.
 */
int RetreatToUsableRailPlatform(RailPlatformPosition &p, RailTypes usable);

/** Buried platforms use the same piece lengths as surface platforms, but live in per-level rail records. */
struct BuriedTrack;
struct Train;
struct UndergroundRouteStep;

/** Tracks of a buried rail record that actually carry platforms. */
TrackBits GetBuriedPlatformTrackBits(const BuriedTrack &rail);

/** Infer a platform track from a facing direction when no exact rail piece is available. */
std::optional<RailPlatformPosition> GetBuriedPlatformPosition(int level, TileIndex tile, uint16_t facility, Direction dir);

/** Use the exact rail piece (and travel direction) of a route step or a moving train part. */
std::optional<RailPlatformPosition> GetBuriedPlatformPosition(const UndergroundRouteStep &step, uint16_t facility);
std::optional<RailPlatformPosition> GetBuriedPlatformPosition(const Train *part, uint16_t facility);

/** Whether this exact directed position lies on the buried platform of \a facility. */
bool IsBuriedPlatformPosition(int level, RailPlatformPosition p, uint16_t facility);

/** The next piece of the buried platform of \a facility, or nothing where the platform ends. */
std::optional<RailPlatformPosition> NextBuriedPlatformPosition(int level, RailPlatformPosition p, uint16_t facility);

/** Distance to the platform exit on a buried platform, including the entire origin piece. */
int GetBuriedPlatformLengthAhead(int level, RailPlatformPosition origin, uint16_t facility);

/** Total pixel length of the buried platform \a origin belongs to. */
int GetBuriedPlatformLength(int level, RailPlatformPosition origin, uint16_t facility);

#endif /* RAIL_PLATFORM_GEOMETRY_H */

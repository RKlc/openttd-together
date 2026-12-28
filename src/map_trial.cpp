/*
 * This file is part of OpenTTD.
 * OpenTTD is free software; you can redistribute it and/or modify it under the terms of the GNU General Public License as published by the Free Software Foundation, version 2.
 * OpenTTD is distributed in the hope that it will be useful, but WITHOUT ANY WARRANTY; without even the implied warranty of MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.
 * See the GNU General Public License for more details. You should have received a copy of the GNU General Public License along with OpenTTD. If not, see <https://www.gnu.org/licenses/old-licenses/gpl-2.0>.
 */

/** @file map_trial.cpp The tests of a command that does many things one after another find what the things before them would have built. */

#include "stdafx.h"
#include "map_trial.h"
#include "bridge_map.h"
#include "clear_map.h"
#include "company_base.h"
#include "company_func.h"
#include "house.h"
#include "industry.h"
#include "object_base.h"
#include "object_map.h"
#include "rail_map.h"
#include "station_base.h"
#include "station_func.h"
#include "station_map.h"
#include "town.h"
#include "town_map.h"
#include "tunnel_map.h"
#include "tunnelbridge_map.h"
#include "underground_rail.h"
#include "underground_road.h"
#include "water_map.h"

#include "safeguards.h"

MapTrial::MapTrial() : outer(MapTrial::running), company(_current_company)
{
	if (const Company *c = Company::GetIfValid(this->company); c != nullptr) {
		this->terraform_limit = c->terraform_limit;
		this->clear_limit = c->clear_limit;
	}
	MapTrial::running = this;
}

MapTrial::~MapTrial()
{
	/* The last change first: what was changed twice gets back what it had at the beginning. */
	while (!this->others.empty()) {
		this->others.back()();
		this->others.pop_back();
	}
	for (auto it = this->kept.rbegin(); it != this->kept.rend(); ++it) {
		_m[it->tile] = it->base;
		_me[it->tile] = it->extended;
	}
	if (Company *c = Company::GetIfValid(this->company); c != nullptr) {
		c->terraform_limit = this->terraform_limit;
		c->clear_limit = this->clear_limit;
	}
	MapTrial::running = this->outer;
}

/** The current part has succeeded, so its changes are done. */
void MapTrial::FinishPart()
{
	std::vector<Change> changes = std::exchange(this->waiting, {});
	for (const Change &change : changes) change(*this);
}

/** This trial has gone well: what it has changed stays until the trial around it ends. Without one around it, everything is taken back as always. */
void MapTrial::HandOver()
{
	if (this->outer == nullptr) return;
	this->outer->kept.insert(this->outer->kept.end(), this->kept.begin(), this->kept.end());
	std::ranges::move(this->others, std::back_inserter(this->outer->others));
	this->kept.clear();
	this->others.clear();
	if (const Company *c = Company::GetIfValid(this->company); c != nullptr) {
		this->terraform_limit = c->terraform_limit;
		this->clear_limit = c->clear_limit;
	}
}

/**
 * Remember a tile. This has to come before each change of it.
 * @param tile The tile that is about to be changed.
 */
void MapTrial::Keep(TileIndex tile)
{
	this->kept.push_back({tile, _m[tile], _me[tile]});
}

/** Leave nothing but grass. */
void MapTrial::Bare(TileIndex tile)
{
	this->Keep(tile);
	MakeClear(tile, ClearGround::Grass, 0);
}

/** Leave the water that something stands on, or grass. */
void MapTrial::LeaveWater(TileIndex tile)
{
	const WaterClass wc = HasTileWaterClass(tile) ? GetWaterClass(tile) : WaterClass::Invalid;
	const Owner owner = IsTileType(tile, TileType::Industry) ? OWNER_WATER : GetTileOwner(tile);
	this->Bare(tile);
	if (const Slope slope = GetTileSlope(tile); slope != SLOPE_FLAT && (wc != WaterClass::River || GetInclinedSlopeDirection(slope) == DiagDirection::Invalid)) return;
	switch (wc) {
		case WaterClass::Sea:
			if (GetTileZ(tile) == 0) {
				MakeSea(tile);
			} else {
				MakeCanal(tile, owner, 0);
			}
			break;
		case WaterClass::Canal: MakeCanal(tile, owner, 0); break;
		case WaterClass::River: MakeRiver(tile, 0); break;
		default: break;
	}
}

/**
 * Take the signals of a track away, as the command does that removes them.
 * @param tile Tile with the track.
 * @param track Which one.
 */
void MapTrial::TakeSignal(TileIndex tile, Track track)
{
	if ((!IsPlainRailTile(tile) && !IsDiagonalRailStationTile(tile)) || !HasSignalOnTrack(tile, track)) return;
	this->Keep(tile);
	SetPresentSignals(tile, GetPresentSignals(tile) & ~SignalOnTrack(track));
	if (GetPresentSignals(tile) != 0) return;
	SetSignalStates(tile, 0);
	SetHasSignals(tile, false);
}

/**
 * Take a piece of track away, as the command does that removes it. Its signals go with it.
 * @param tile Tile with the track.
 * @param track Which one.
 */
void MapTrial::TakeTrack(TileIndex tile, Track track)
{
	this->TakeSignal(tile, track);
	if (IsLevelCrossingTile(tile)) {
		this->Keep(tile);
		MakeRoadNormal(tile, GetCrossingRoadBits(tile), GetRoadTypeRoad(tile), GetRoadTypeTram(tile), GetTownIndex(tile), GetRoadOwner(tile, RoadTramType::Road), GetRoadOwner(tile, RoadTramType::Tram));
	} else if (IsDiagonalRailStationTile(tile)) {
		const TrackBits left = GetRailStationTrackBits(tile) & ~TrackToTrackBits(track);
		const RailType type = GetTileRailTypeByTrackBit(tile, left);
		this->Keep(tile);
		SetRailStationReservation(tile, track, false);
		SetDiagonalRailStationTracks(tile, left, GetRailStationPlatformBits(tile));
		SetRailType(tile, type);
		SetSecondaryRailType(tile, type);
	} else if (IsPlainRailTile(tile)) {
		const TrackBits present = GetTrackBits(tile);
		const TrackBits left = present & ~TrackToTrackBits(track);
		if (left == TRACK_BIT_NONE) {
			this->ClearTile(tile);
			return;
		}
		this->Keep(tile);
		if (present == TRACK_BIT_HORZ || present == TRACK_BIT_VERT) SetRailType(tile, GetTileRailTypeByTrackBit(tile, left)); // The other one can be of another kind.
		SetTrackBits(tile, left);
		SetTrackReservation(tile, GetRailReservationTrackBits(tile) & left);
		if (left == TRACK_BIT_HORZ || left == TRACK_BIT_VERT) SetSecondaryRailType(tile, GetRailType(tile));
	}
}

/**
 * Take the mouth of a tunnel away, as it goes when its tile is cleared.
 * @param tile The tile of the mouth.
 */
void MapTrial::TakePortal(TileIndex tile)
{
	const std::pair<int, TileIndex> below{GetTileZ(tile), tile};
	if (_unfinished_road_portals.contains(tile)) {
		this->KeepRecord(_unfinished_road_portals, tile);
		_unfinished_road_portals.erase(tile);
		if (const auto road = _buried_roads.find(below); road != _buried_roads.end()) {
			this->KeepRecord(_buried_roads, below);
			road->second.portal_mouth = false;
		}
	}
	if (_unfinished_portals.contains(tile)) {
		this->KeepRecord(_unfinished_portals, tile);
		_unfinished_portals.erase(tile);
		if (_buried_tracks.contains(below)) {
			this->KeepRecord(_buried_tracks, below);
			_buried_tracks.erase(below);
		}
	}
	this->LeaveWater(tile);
}

/**
 * Take a platform or a stop on a bridge away. The bridge itself can be cleared then.
 * @param tile The tile below it.
 */
void MapTrial::TakeDeck(TileIndex tile)
{
	if (MapTrial::taken_decks.insert(tile).second) this->TakeBack([tile] { MapTrial::taken_decks.erase(tile); });
}

/**
 * Move a corner of a plane below the ground.
 * @param level The plane.
 * @param tile The corner.
 * @param height Its new height.
 */
void MapTrial::MoveUndergroundCorner(int16_t level, TileIndex tile, int16_t height)
{
	const std::pair<int, TileIndex> key{level, tile};
	this->KeepRecord(_underground_corners, key);
	if (height == level) {
		_underground_corners.erase(key);
	} else {
		_underground_corners[key] = height;
	}
}

/**
 * Make of a tile what is left when it is cleared. Everything that goes with it goes from the other tiles too: no test may ever meet half of a house or of
 * a bridge.
 * @param tile Tile that could be cleared.
 */
void MapTrial::ClearTile(TileIndex tile)
{
	switch (GetTileType(tile)) {
		case TileType::Clear:
		case TileType::Trees:
		case TileType::Road:
			this->Bare(tile);
			break;

		case TileType::Railway: {
			const bool shore = IsPlainRail(tile) && GetRailGroundType(tile) == RailGroundType::HalfTileWater && IsSlopeWithOneCornerRaised(GetTileSlope(tile));
			this->Bare(tile);
			if (shore) MakeShore(tile);
			break;
		}

		case TileType::Water:
			if (IsLock(tile)) {
				const TileIndexDiff delta = TileOffsByDiagDir(GetLockDirection(tile));
				const TileIndex middle = tile + (GetLockPart(tile) == LockPart::Lower ? delta : GetLockPart(tile) == LockPart::Upper ? -delta : 0);
				for (TileIndex t : {middle, middle + delta, middle - delta}) this->LeaveWater(t);
			} else if (IsShipDepot(tile)) {
				const TileIndex other = GetOtherShipDepotTile(tile);
				this->LeaveWater(tile);
				this->LeaveWater(other);
			} else {
				this->Bare(tile);
			}
			break;

		case TileType::House: {
			HouseID house = GetHouseType(tile);
			const TileIndex north = tile + GetHouseNorthPart(house);
			const BuildingFlags flags = HouseSpec::Get(house)->building_flags;
			this->Bare(north);
			if (flags.Any(BUILDING_2_TILES_Y)) this->Bare(north + TileDiffXY(0, 1));
			if (flags.Any(BUILDING_2_TILES_X)) this->Bare(north + TileDiffXY(1, 0));
			if (flags.Any(BUILDING_HAS_4_TILES)) this->Bare(north + TileDiffXY(1, 1));
			break;
		}

		case TileType::Station: {
			const StationType type = GetStationType(tile);
			if (IsAnyRoadStopTile(tile)) {
				this->Bare(tile);
				break;
			}
			if (type == StationType::Dock) {
				/* A station can have several of them. */
				const TileIndex land = FindDockLandPart(tile);
				if (land == INVALID_TILE) break;
				const TileIndex water = land + TileOffsByDiagDir(GetDockDirection(land));
				this->Bare(land);
				this->LeaveWater(water);
				break;
			}
			const StationID station = GetStationIndex(tile);
			const Rect &rect = BaseStation::GetByTile(tile)->rect;
			if (type == StationType::Airport) {
				/* What a later part adds to the station looks for a tile of its airport. */
				Airport &airport = Station::Get(station)->airport;
				this->TakeBack([station, area = static_cast<TileArea>(airport)] {
					Station *st = Station::Get(station);
					static_cast<TileArea &>(st->airport) = area;
					st->facilities.Set(StationFacility::Airport);
				});
				airport.Clear();
				Station::Get(station)->facilities.Reset(StationFacility::Airport);
			}
			for (TileIndex t : TileArea(TileXY(rect.left, rect.top), TileXY(rect.right, rect.bottom))) {
				if (IsTileType(t, TileType::Station) && GetStationIndex(t) == station && GetStationType(t) == type) this->LeaveWater(t);
			}
			break;
		}

		case TileType::TunnelBridge: {
			const TileIndex other = GetOtherTunnelBridgeEnd(tile);
			if (IsBridge(tile)) {
				const Axis axis = DiagDirToAxis(GetTunnelBridgeDirection(tile));
				const TileIndexDiff delta = TileOffsByDiagDir(GetTunnelBridgeDirection(tile));
				for (TileIndex t = tile + delta; t != other; t += delta) {
					this->Keep(t);
					ClearSingleBridgeMiddle(t, axis);
				}
			}
			this->Bare(tile);
			this->Bare(other);
			break;
		}

		case TileType::Industry: {
			const Industry *industry = Industry::GetByTile(tile);
			for (TileIndex t : industry->location) {
				if (IsTileType(t, TileType::Industry) && GetIndustryIndex(t) == industry->index) this->LeaveWater(t);
			}
			break;
		}

		case TileType::Object: {
			/* The mouth of a tunnel is known to the tracks and roads below the ground too. It stays. */
			if (_unfinished_portals.contains(tile) || _unfinished_road_portals.contains(tile)) break;
			const Object *object = Object::GetByTile(tile);
			for (TileIndex t : object->location) {
				if (IsTileType(t, TileType::Object) && GetObjectIndex(t) == object->index) this->LeaveWater(t);
			}
			break;
		}

		case TileType::Void:
			break;

		default: NOT_REACHED();
	}
}

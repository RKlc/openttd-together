/*
 * This file is part of OpenTTD.
 * OpenTTD is free software; you can redistribute it and/or modify it under the terms of the GNU General Public License as published by the Free Software Foundation, version 2.
 * OpenTTD is distributed in the hope that it will be useful, but WITHOUT ANY WARRANTY; without even the implied warranty of MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.
 * See the GNU General Public License for more details. You should have received a copy of the GNU General Public License along with OpenTTD. If not, see <https://www.gnu.org/licenses/old-licenses/gpl-2.0>.
 */

/** @file whole_tunnel.cpp A tunnel together with everything that belongs to it below the ground. */

#include "stdafx.h"

#include "whole_tunnel.h"

#include "station_base.h"
#include "tilearea_type.h"
#include "track_func.h"
#include "underground_rail.h"
#include "underground_road.h"

#include "safeguards.h"

/** Follows the track or the road below the ground from a mouth on. */
template <typename Tkind>
class WholeTunnelWalker {
public:
	WholeTunnel tunnel;

	WholeTunnelWalker(TileIndex mouth) : owner(GetTileOwner(mouth))
	{
		this->AddMouth(mouth);
		while (!this->open.empty()) {
			const Face face = this->open.back();
			this->open.pop_back();
			this->Follow(face);
		}
	}

private:
	/** The side of a tile on which the track or the road leaves it. */
	struct Face {
		TileIndex tile;
		int level;
		DiagDirection dir;
	};

	const Owner owner;
	std::vector<Face> open;
	std::set<std::pair<int, TileIndex>> known; ///< The records that have been visited.

	void AddMouth(TileIndex tile)
	{
		if (!this->tunnel.mouths.insert(tile).second) return;
		const int level = GetTileZ(tile);
		/* A road can go on below its mouth, on the same tile. */
		if (const auto below = Tkind::Records().find({level, tile}); below != Tkind::Records().end()) this->AddPiece(below->second);
		this->open.push_back({tile, level, GetInclinedSlopeDirection(GetTileSlope(tile))});
	}

	void AddPiece(const typename Tkind::Piece &piece)
	{
		if (piece.owner != this->owner.base() || piece.bits == 0 || !this->known.insert({piece.level, piece.tile}).second) return;
		this->tunnel.places.insert({piece.tile, GetPlane(piece)});
		for (DiagDirection dir = DiagDirection::Begin; dir < DiagDirection::End; dir++) {
			if (Tkind::LeadsTo(piece, dir)) this->open.push_back({piece.tile, GetExitLevel(piece, dir), dir});
		}
		if (!piece.HasFacility()) return;
		this->tunnel.has_facility = true;
		/* All platforms of a station on one level go together. */
		if (piece.facility == UINT16_MAX) return;
		for (auto it = Tkind::Records().lower_bound({piece.level, TileIndex{}}); it != Tkind::Records().end() && it->first.first == piece.level; ++it) {
			if (it->second.facility == piece.facility) this->AddPiece(it->second);
		}
	}

	void Follow(const Face &face)
	{
		const TileIndex next = AddTileIndexDiffCWrap(face.tile, TileIndexDiffCByDiagDir(face.dir));
		if (!IsValidTile(next)) return;
		const DiagDirection back = ReverseDiagDir(face.dir);
		if (Tkind::Mouths().contains(next) && IsTileOwner(next, this->owner) && GetTileZ(next) == face.level && GetInclinedSlopeDirection(GetTileSlope(next)) == back) {
			this->AddMouth(next);
			return;
		}
		const auto piece = Tkind::Find(face.level, next);
		if (piece != Tkind::Records().end() && GetExitLevel(piece->second, back) == face.level && Tkind::LeadsTo(piece->second, back)) this->AddPiece(piece->second);
	}

	static int GetExitLevel(const typename Tkind::Piece &piece, DiagDirection dir)
	{
		return piece.level + (piece.uphill != DiagDirection::Invalid && piece.uphill == dir);
	}

	/** Get the plane that shows a piece: its own one, or for a ramp maybe the one above, if that was dug down to it. */
	static int16_t GetPlane(const typename Tkind::Piece &piece)
	{
		if (piece.uphill == DiagDirection::Invalid) return piece.level;
		const auto [slope, level] = GetUndergroundGround(piece.level + 1, piece.tile);
		return level == piece.level && GetInclinedSlopeDirection(slope) == piece.uphill ? piece.level + 1 : piece.level;
	}
};

/** What #WholeTunnelWalker has to know of railways. */
struct RailTunnelKind {
	using Piece = BuriedTrack;
	static const BuriedTrackMap &Records() { return _buried_tracks; }
	static const auto &Mouths() { return _unfinished_portals; }
	static auto Find(int level, TileIndex tile) { return FindBuriedTile(level, tile); }

	static bool LeadsTo(const BuriedTrack &rail, DiagDirection dir)
	{
		if (rail.IsDepot()) return rail.depot_facing == dir;
		for (Track track : SetTrackBitIterator(static_cast<TrackBits>(rail.bits))) {
			const Trackdir td = TrackToTrackdir(track);
			if (TrackdirToExitdir(td) == dir || TrackdirToExitdir(ReverseTrackdir(td)) == dir) return true;
		}
		return false;
	}
};

/** What #WholeTunnelWalker has to know of roads. */
struct RoadTunnelKind {
	using Piece = BuriedRoad;
	static const BuriedRoadMap &Records() { return _buried_roads; }
	static const auto &Mouths() { return _unfinished_road_portals; }
	static auto Find(int level, TileIndex tile) { return FindBuriedRoadTile(level, tile); }

	static bool LeadsTo(const BuriedRoad &road, DiagDirection dir)
	{
		if (road.IsDepot()) return road.depot_facing == dir;
		if (road.stop_kind == 2) return road.bay_dir == dir;
		return static_cast<RoadBits>(road.bits).Any(DiagDirToRoadBits(dir));
	}
};

/**
 * Find everything that belongs to a tunnel.
 * @param mouth One of its mouths, of a railway or of a road.
 * @return The tunnel, with this mouth and all others.
 */
WholeTunnel FindWholeTunnel(TileIndex mouth)
{
	if (_unfinished_road_portals.contains(mouth)) return WholeTunnelWalker<RoadTunnelKind>(mouth).tunnel;
	assert(_unfinished_portals.contains(mouth));
	return WholeTunnelWalker<RailTunnelKind>(mouth).tunnel;
}

/**
 * Find the tunnels that have all their mouths in an area. Once these are gone, nobody can see or reach what is left of such a tunnel.
 * @param end One corner of the area.
 * @param start The other one.
 * @param diagonal Whether the area is one with diagonal edges.
 * @param owner Whose tunnels.
 * @return The tunnels.
 */
std::vector<WholeTunnel> FindTunnelsWithAllMouthsIn(TileIndex end, TileIndex start, bool diagonal, Owner owner)
{
	std::vector<WholeTunnel> found;
	if (_unfinished_portals.empty() && _unfinished_road_portals.empty()) return found;

	std::set<TileIndex> mouths;
	for (OrthogonalOrDiagonalTileIterator it(end, start, diagonal); *it != INVALID_TILE; ++it) {
		const TileIndex tile = *it;
		if ((_unfinished_portals.contains(tile) || _unfinished_road_portals.contains(tile)) && IsTileOwner(tile, owner)) mouths.insert(tile);
	}
	std::set<TileIndex> known;
	for (TileIndex mouth : mouths) {
		if (known.contains(mouth)) continue;
		WholeTunnel tunnel = FindWholeTunnel(mouth);
		known.insert(tunnel.mouths.begin(), tunnel.mouths.end());
		if (!tunnel.places.empty() && std::ranges::includes(mouths, tunnel.mouths)) found.push_back(std::move(tunnel));
	}
	return found;
}

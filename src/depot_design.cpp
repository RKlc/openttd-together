/*
 * This file is part of OpenTTD.
 * OpenTTD is free software; you can redistribute it and/or modify it under the terms of the GNU General Public License as published by the Free Software Foundation, version 2.
 * OpenTTD is distributed in the hope that it will be useful, but WITHOUT ANY WARRANTY; without even the implied warranty of MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.
 * See the GNU General Public License for more details. You should have received a copy of the GNU General Public License along with OpenTTD. If not, see <https://www.gnu.org/licenses/old-licenses/gpl-2.0>.
 */

/**
 * @file depot_design.cpp The buildings of train depots.
 *
 * A player chooses one of four, and each of them goes on every kind of track. Their pictures are in two files of our own: every building is complete on its tile, and two depots of the
 * same design that stand back to back are drawn as one long building with a gate at each end.
 *
 * Without a choice (AI players, scripts) a depot has the building that the graphics sets give to its track. Two of those that CZTR Rails draws are one half of a long building; they are
 * exchanged for the complete ones. The other half is an object of the set CZTR Rail addons, which a player may place by hand on the tile behind the depot. Then the depot is drawn as the
 * half that it is in the set.
 */

#include "stdafx.h"
#include "depot_design.h"

#include "buried_rail_depot.h"
#include "company_func.h"
#include "depot_base.h"
#include "newgrf_config.h"
#include "newgrf_object.h"
#include "newgrf_railtype.h"
#include "object_base.h"
#include "object_map.h"
#include "rail.h"
#include "rail_map.h"
#include "spritecache.h"
#include "underground_rail.h"
#include "viewport_func.h"

#include "table/sprites.h"

#include "safeguards.h"

DepotDesign _last_depot_design = DepotDesign::Original; ///< The design that the player chose last.

/** What stands behind a train depot. Its building goes on over that tile, or ends before it. */
enum class DepotNeighbour : uint8_t {
	Other,      ///< Nothing that the building goes on with.
	SameDesign, ///< A depot of the same design, back to back with this one.
	SecondHalf, ///< The object that a graphics set has for the other half of the building.
};

static constexpr GrfID CZTR_RAILS{"\x4D\x49\x01\x04"};       ///< The set CZTR Rails.
static constexpr GrfID CZTR_RAIL_ADDONS{"\x4D\x49\x03\x07"}; ///< The set CZTR Rail addons.
static constexpr uint16_t SECOND_HALF_OF_SHED = 100;           ///< Its number for the object "Kacov Depot".
static constexpr uint16_t SECOND_HALF_OF_HALL = 102;           ///< Its number for the object "Prague South Depot".

/** The fingerprint of a set. */
using SetFingerprint = std::array<uint8_t, 16>;

static constexpr SetFingerprint CZTR_RAILS_2_2_4{0x48, 0x1f, 0xc5, 0x1b, 0xa3, 0x75, 0x08, 0xdd, 0x84, 0x16, 0x4f, 0x5f, 0x9d, 0x03, 0x06, 0xb8};
static constexpr SetFingerprint CZTR_RAIL_ADDONS_1_1_2{0x20, 0x39, 0xeb, 0x57, 0x63, 0x47, 0x5c, 0x31, 0x30, 0xae, 0x18, 0x6a, 0x61, 0xaf, 0xe2, 0xe4};

/**
 * Does the game use this very version of a set? Another one may draw other buildings, or have them under other numbers.
 * @param grfid The set.
 * @param version The fingerprint of the version that all numbers here were taken from.
 * @return Whether it does.
 */
static bool IsVersionOfSet(GrfID grfid, const SetFingerprint &version)
{
	const GRFConfig *config = GetGRFConfig(grfid);
	return config != nullptr && std::ranges::equal(config->ident.md5sum, version);
}

/**
 * Get the first of the pictures of a design. There are always six, in the order of those in the base graphics.
 * @param design The design, but not that of the track.
 * @param behind What stands behind the depot.
 * @return The picture.
 */
static SpriteID GetFirstPicture(DepotDesign design, DepotNeighbour behind)
{
	switch (design) {
		case DepotDesign::Original: return SPR_DEPOT_DESIGNS_BASE + (behind == DepotNeighbour::SameDesign ? 6 : 0);
		case DepotDesign::Shed:     return SPR_DEPOT_DESIGNS_BASE + 12 + (behind == DepotNeighbour::SameDesign ? 6 : behind == DepotNeighbour::SecondHalf ? 12 : 0);
		case DepotDesign::Hall:     return SPR_DEPOT_DESIGNS_BASE + 30 + (behind == DepotNeighbour::Other ? 0 : 6); // the two halves of the set are the long building
		case DepotDesign::Grey:     return SPR_DEPOT_DESIGNS_BASE + 42; // two of them meet at a wall of their own
		default: NOT_REACHED();
	}
}

/**
 * Are the pictures of a design there?
 * @param design The design.
 * @return Whether they are. Those of the track always are.
 */
bool IsDepotDesignAvailable(DepotDesign design)
{
	return design == DepotDesign::Track || SpriteExists(GetFirstPicture(design, DepotNeighbour::Other));
}

/**
 * Get the design that the graphics sets have for a track.
 * @param railtype The type of the track.
 * @param tile The tile of the depot, or INVALID_TILE.
 * @return The design, or DepotDesign::Track for a building that is none of ours.
 */
DepotDesign GetDepotDesignOfTrack(RailType railtype, TileIndex tile)
{
	static constexpr uint32_t FIRST_OF_SHED = 1818; ///< The place of its first picture in the file.
	static constexpr uint32_t FIRST_OF_HALL = 1998; ///< The place of its first picture in the file.

	const RailTypeInfo *rti = GetRailTypeInfo(railtype);
	const SpriteID sprite = GetCustomRailSprite(rti, tile, RailSpriteType::Depot);
	if (sprite != 0) {
		const uint32_t place = GetSpriteLocalID(sprite);
		if (place != FIRST_OF_SHED && place != FIRST_OF_HALL) return DepotDesign::Track;
		const GRFFile *file = rti->grffile[RailSpriteType::Depot];
		if (file == nullptr || file->grfid != CZTR_RAILS || !IsVersionOfSet(CZTR_RAILS, CZTR_RAILS_2_2_4)) return DepotDesign::Track;
		return place == FIRST_OF_SHED ? DepotDesign::Shed : DepotDesign::Hall;
	}

	/* The pictures of the base graphics, or what a set has put in their place. */
	if (rti->GetRailtypeSpriteOffset() != 0 || !SpriteExists(SPR_RAIL_DEPOT_SE_1)) return DepotDesign::Track;
	const std::string &origin = GetOriginFile(SPR_RAIL_DEPOT_SE_1)->GetSimplifiedFilename();
	if (origin == "cztr_rails") return IsVersionOfSet(CZTR_RAILS, CZTR_RAILS_2_2_4) ? DepotDesign::Grey : DepotDesign::Track;
	return origin.starts_with("ogfx2") ? DepotDesign::Original : DepotDesign::Track;
}

/**
 * Get the building that a depot shows.
 * @param depot The depot.
 * @param railtype Its track.
 * @param tile Its tile, or INVALID_TILE for one below ground.
 * @return The design, or DepotDesign::Track for a building that is none of ours.
 */
static DepotDesign GetShownDesign(const Depot &depot, RailType railtype, TileIndex tile)
{
	return depot.design == DepotDesign::Track || !IsDepotDesignAvailable(depot.design) ? GetDepotDesignOfTrack(railtype, tile) : depot.design;
}

/**
 * Get the tile on which the building of a depot may go on.
 * @param tile The tile of the depot.
 * @param dir The way that its gate faces.
 * @return The tile, or INVALID_TILE beyond the edge of the map.
 */
TileIndex GetTileBehindDepot(TileIndex tile, DiagDirection dir)
{
	return AddTileIndexDiffCWrap(tile, TileIndexDiffCByDiagDir(ReverseDiagDir(dir)));
}

/**
 * Is this a certain object of the set CZTR Rail addons?
 * @param spec The object.
 * @param number The number that the set has for it.
 * @return Whether it is.
 */
static bool IsObjectOfAddons(const ObjectSpec *spec, uint16_t number)
{
	return spec->grf_prop.local_id == number && spec->grf_prop.grfid == CZTR_RAIL_ADDONS && IsVersionOfSet(CZTR_RAIL_ADDONS, CZTR_RAIL_ADDONS_1_1_2);
}

/**
 * Is this object the second half of a train depot's building?
 * @param spec The object.
 * @return Whether it is.
 */
bool IsSecondDepotHalf(const ObjectSpec *spec)
{
	return IsObjectOfAddons(spec, SECOND_HALF_OF_HALL) || IsObjectOfAddons(spec, SECOND_HALF_OF_SHED);
}

/**
 * Does an object go on with the building of a depot?
 * @param object The object on the tile behind it.
 * @param dir The way that the gate of the depot faces.
 * @param design The building of the depot.
 * @return Whether it is the other half, turned the right way.
 */
static bool IsSecondHalfOf(const Object &object, DiagDirection dir, DepotDesign design)
{
	/* For a gate to the north-east, south-east, south-west and north-west. */
	static constexpr DiagDirectionIndexArray<uint8_t> VIEWS_OF_SHED{3, 0, 1, 2};
	static constexpr DiagDirectionIndexArray<uint8_t> VIEWS_OF_HALL{0, 1, 0, 1};

	const ObjectSpec *spec = ObjectSpec::Get(object.type);
	if (design == DepotDesign::Shed) return object.view == VIEWS_OF_SHED[dir] && IsObjectOfAddons(spec, SECOND_HALF_OF_SHED);
	return design == DepotDesign::Hall && object.view == VIEWS_OF_HALL[dir] && IsObjectOfAddons(spec, SECOND_HALF_OF_HALL);
}

/**
 * Find out what stands behind a train depot.
 * @param tile The tile of the depot.
 * @param dir The way that its gate faces.
 * @param design Its building.
 * @param owner Its owner.
 * @return Whether the building goes on there.
 */
static DepotNeighbour GetNeighbourBehind(TileIndex tile, DiagDirection dir, DepotDesign design, Owner owner)
{
	const TileIndex behind = GetTileBehindDepot(tile, dir);
	if (behind == INVALID_TILE || GetTileMaxZ(behind) != GetTileMaxZ(tile)) return DepotNeighbour::Other;

	if (IsRailDepotTile(behind)) {
		if (GetRailDepotDirection(behind) != ReverseDiagDir(dir) || GetTileOwner(behind) != owner) return DepotNeighbour::Other;
		const Depot &depot = *Depot::GetByTile(behind);
		return !depot.is_external_connection && GetShownDesign(depot, GetRailType(behind), behind) == design ? DepotNeighbour::SameDesign : DepotNeighbour::Other;
	}
	return IsTileType(behind, TileType::Object) && IsSecondHalfOf(*Object::GetByTile(behind), dir, design) ? DepotNeighbour::SecondHalf : DepotNeighbour::Other;
}

/**
 * Get the pictures that the graphics sets have for the depots of a track.
 * @param railtype The type of the track.
 * @param tile The tile of the depot, or INVALID_TILE.
 * @return The distance of these pictures from those of the first track in the base graphics.
 */
static int GetPicturesOfTrack(RailType railtype, TileIndex tile)
{
	const RailTypeInfo *rti = GetRailTypeInfo(railtype);
	const SpriteID sprite = GetCustomRailSprite(rti, tile, RailSpriteType::Depot);
	return sprite != 0 ? sprite - SPR_RAIL_DEPOT_SE_1 : rti->GetRailtypeSpriteOffset();
}

/**
 * Get the pictures of a train depot.
 * @param tile Its tile.
 * @return The distance of these pictures from those of the first track in the base graphics.
 */
int GetRailDepotPictures(TileIndex tile)
{
	const RailType railtype = GetRailType(tile);
	const DepotDesign design = GetShownDesign(*Depot::GetByTile(tile), railtype, tile);
	if (design == DepotDesign::Track || !IsDepotDesignAvailable(design)) return GetPicturesOfTrack(railtype, tile);
	return GetFirstPicture(design, GetNeighbourBehind(tile, GetRailDepotDirection(tile), design, GetTileOwner(tile))) - SPR_RAIL_DEPOT_SE_1;
}

/**
 * Get the pictures of a train depot below ground.
 * @param track The track in it.
 * @param railtype The type of this track.
 * @return The distance of these pictures from those of the first track in the base graphics.
 */
int GetBuriedRailDepotPictures(const BuriedTrack &track, RailType railtype)
{
	const DepotDesign design = GetShownDesign(*Depot::Get(DepotID{track.depot}), railtype, INVALID_TILE);
	if (design == DepotDesign::Track || !IsDepotDesignAvailable(design)) return GetPicturesOfTrack(railtype, INVALID_TILE);

	DepotNeighbour behind = DepotNeighbour::Other;
	const TileIndex next = GetTileBehindDepot(track.tile, track.depot_facing);
	const auto it = next == INVALID_TILE ? _buried_tracks.end() : _buried_tracks.find({track.level, next});
	if (it != _buried_tracks.end() && it->second.depot != UINT16_MAX && it->second.depot_facing == ReverseDiagDir(track.depot_facing) && it->second.owner == track.owner) {
		const Depot *other = Depot::GetIfValid(DepotID{it->second.depot});
		const RailType other_type = GetRailTypeByLabel(UnflattenNewGRFLabel<RailTypeLabel>(it->second.label));
		if (other != nullptr && other_type != INVALID_RAILTYPE && GetShownDesign(*other, other_type, INVALID_TILE) == design) behind = DepotNeighbour::SameDesign;
	}
	return GetFirstPicture(design, behind) - SPR_RAIL_DEPOT_SE_1;
}

/**
 * Get the pictures of a depot that is not built yet.
 * @param railtype Its track.
 * @param design Its building.
 * @param tile Its tile, or INVALID_TILE to show it in a window.
 * @param dir The way that its gate faces.
 * @param through Whether a second one is built behind it, back to back.
 * @return The distance of these pictures from those of the first track in the base graphics.
 */
int GetPlannedRailDepotPictures(RailType railtype, DepotDesign design, TileIndex tile, DiagDirection dir, bool through)
{
	if (design == DepotDesign::Track || !IsDepotDesignAvailable(design)) design = GetDepotDesignOfTrack(railtype);
	if (design == DepotDesign::Track || !IsDepotDesignAvailable(design)) return GetPicturesOfTrack(railtype, INVALID_TILE);
	const DepotNeighbour behind = through ? DepotNeighbour::SameDesign : tile == INVALID_TILE ? DepotNeighbour::Other : GetNeighbourBehind(tile, dir, design, _local_company);
	return GetFirstPicture(design, behind) - SPR_RAIL_DEPOT_SE_1;
}

/**
 * Get another picture for an object that is the second half of a hall, if nothing goes on with the building towards the viewer. The set has none: its object was made to stand behind a
 * gate that faces the viewer, where the other half hides its open end.
 * @param tile The tile of the object.
 * @param spec The object.
 * @param view Its view.
 * @return The picture, or 0 to draw the set's own.
 */
SpriteID GetClosedDepotHalf(TileIndex tile, const ObjectSpec *spec, uint8_t view)
{
	if (!IsObjectOfAddons(spec, SECOND_HALF_OF_HALL) || view >= CLOSED_DEPOT_HALF_COUNT) return 0;
	const SpriteID closed = SPR_CLOSED_DEPOT_HALVES_BASE + view;
	if (!SpriteExists(closed)) return 0;

	const DiagDirection open_end = view == 0 ? DiagDirection::SW : DiagDirection::SE;
	const TileIndex next = AddTileIndexDiffCWrap(tile, TileIndexDiffCByDiagDir(open_end));
	if (next == INVALID_TILE || GetTileMaxZ(next) != GetTileMaxZ(tile)) return closed;

	if (IsTileType(next, TileType::Object)) {
		const Object *object = Object::GetByTile(next);
		if (object->view == view && IsObjectOfAddons(ObjectSpec::Get(object->type), SECOND_HALF_OF_HALL)) return 0;
	} else if (IsRailDepotTile(next) && GetRailDepotDirection(next) == open_end) {
		const Depot &depot = *Depot::GetByTile(next);
		if (!depot.is_external_connection && GetShownDesign(depot, GetRailType(next), next) == DepotDesign::Hall) return 0;
	}
	return closed;
}

/**
 * Draw the buildings again that may go on over a tile, because something there was built or removed.
 * @param tile The tile.
 */
void MarkDepotsBehindDirty(TileIndex tile)
{
	for (DiagDirection dir : EnumRange(DiagDirection::End)) {
		const TileIndex next = AddTileIndexDiffCWrap(tile, TileIndexDiffCByDiagDir(dir));
		if (next == INVALID_TILE) continue;
		const bool goes_on = IsTileType(next, TileType::Object) ? IsSecondDepotHalf(ObjectSpec::Get(Object::GetByTile(next)->type)) : IsRailDepotTile(next) && GetRailDepotDirection(next) == dir;
		if (goes_on) MarkTileDirtyByTile(next, VMDF_NOT_MAP_MODE);
	}
}

/** Give the depots of a saved game that does not know designs the one that they were drawn with, so that they keep it when their track is changed. */
void SetDepotDesignsOfOldGame()
{
	for (Depot *depot : Depot::Iterate()) {
		if (depot->design < DepotDesign::End) continue;
		depot->design = DepotDesign::Track;
		if (!depot->IsBuried() && !depot->is_external_connection && IsRailDepotTile(depot->xy)) depot->design = GetDepotDesignOfTrack(GetRailType(depot->xy), depot->xy);
	}
}

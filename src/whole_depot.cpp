/*
 * This file is part of OpenTTD.
 * OpenTTD is free software; you can redistribute it and/or modify it under the terms of the GNU General Public License as published by the Free Software Foundation, version 2.
 * OpenTTD is distributed in the hope that it will be useful, but WITHOUT ANY WARRANTY; without even the implied warranty of MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.
 * See the GNU General Public License for more details. You should have received a copy of the GNU General Public License along with OpenTTD. If not, see <https://www.gnu.org/licenses/old-licenses/gpl-2.0>.
 */

/**
 * @file whole_depot.cpp Train depots whose building goes on over the tile behind them.
 *
 * Two of the depots that the graphics set CZTR Rails draws are one half of a long building. The other half is an object of the set CZTR Rail addons, which a player
 * places by hand on the tile behind the depot. Here the game learns which object, and which of its views, belongs to which depot.
 */

#include "stdafx.h"
#include "whole_depot.h"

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
#include "viewport_func.h"

#include "table/sprites.h"

#include "safeguards.h"

bool _whole_rail_depots = true; ///< Whether the player places train depots together with the second half of their building.

/** The buildings of the graphics set CZTR Rails for train depots. */
enum class DepotBuilding : uint8_t {
	Other, ///< Any building that is complete on one tile, and those of all other sets.
	Shed,  ///< The old shed.
	Hall,  ///< The hall with the skylights.
};

static constexpr GrfID CZTR_RAIL_ADDONS{"\x4D\x49\x03\x07"}; ///< The set CZTR Rail addons.
static constexpr uint16_t SECOND_HALF_OF_SHED = 100;           ///< Its number for the object "Kacov Depot".
static constexpr uint16_t SECOND_HALF_OF_HALL = 102;           ///< Its number for the object "Prague South Depot".

/** The fingerprint of a set. */
using SetFingerprint = std::array<uint8_t, 16>;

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
 * Get the building that a track has for its depots.
 * @param railtype The type of the track.
 * @param tile The tile of the depot, or INVALID_TILE.
 * @return The building.
 */
static DepotBuilding GetDepotBuilding(RailType railtype, TileIndex tile)
{
	static constexpr SetFingerprint CZTR_RAILS_2_2_4{0x48, 0x1f, 0xc5, 0x1b, 0xa3, 0x75, 0x08, 0xdd, 0x84, 0x16, 0x4f, 0x5f, 0x9d, 0x03, 0x06, 0xb8};
	static constexpr uint32_t FIRST_OF_SHED = 1818; ///< The place of its first picture in the file.
	static constexpr uint32_t FIRST_OF_HALL = 1998; ///< The place of its first picture in the file.

	const RailTypeInfo *rti = GetRailTypeInfo(railtype);
	const SpriteID sprite = GetCustomRailSprite(rti, tile, RailSpriteType::Depot);
	if (sprite == 0) return DepotBuilding::Other;
	const uint32_t place = GetSpriteLocalID(sprite);
	if (place != FIRST_OF_SHED && place != FIRST_OF_HALL) return DepotBuilding::Other;
	const GRFFile *file = rti->grffile[RailSpriteType::Depot];
	if (file == nullptr || !IsVersionOfSet(file->grfid, CZTR_RAILS_2_2_4)) return DepotBuilding::Other;
	return place == FIRST_OF_SHED ? DepotBuilding::Shed : DepotBuilding::Hall;
}

/**
 * Is this a certain object of the set CZTR Rail addons?
 * @param spec The object.
 * @param number The number that the set has for it.
 * @return Whether it is.
 */
static bool IsObjectOfAddons(const ObjectSpec *spec, uint16_t number)
{
	static constexpr SetFingerprint CZTR_RAIL_ADDONS_1_1_2{0x20, 0x39, 0xeb, 0x57, 0x63, 0x47, 0x5c, 0x31, 0x30, 0xae, 0x18, 0x6a, 0x61, 0xaf, 0xe2, 0xe4};
	return spec->grf_prop.local_id == number && spec->grf_prop.grfid == CZTR_RAIL_ADDONS && IsVersionOfSet(CZTR_RAIL_ADDONS, CZTR_RAIL_ADDONS_1_1_2);
}

/**
 * Is this object the second half of the hall?
 * @param spec The object.
 * @return Whether it is.
 */
static bool IsSecondHalfOfHall(const ObjectSpec *spec)
{
	return IsObjectOfAddons(spec, SECOND_HALF_OF_HALL);
}

/**
 * Is this object the second half of a train depot's building?
 * @param spec The object.
 * @return Whether it is.
 */
bool IsSecondDepotHalf(const ObjectSpec *spec)
{
	return IsSecondHalfOfHall(spec) || IsObjectOfAddons(spec, SECOND_HALF_OF_SHED);
}

/**
 * Get the object that goes on with the building of a train depot.
 * @param railtype The type of the track.
 * @param dir The way that the gate of the depot faces.
 * @return The object, or nothing if the building is complete without one, or if the object cannot be built (yet).
 */
std::optional<SecondDepotHalf> GetSecondDepotHalf(RailType railtype, DiagDirection dir)
{
	/* For a gate to the north-east, south-east, south-west and north-west. */
	static constexpr DiagDirectionIndexArray<uint8_t> VIEWS_OF_SHED{3, 0, 1, 2};
	static constexpr DiagDirectionIndexArray<uint8_t> VIEWS_OF_HALL{0, 1, 0, 1};

	const DepotBuilding building = GetDepotBuilding(railtype, INVALID_TILE);
	if (building == DepotBuilding::Other) return std::nullopt;

	const uint16_t number = building == DepotBuilding::Shed ? SECOND_HALF_OF_SHED : SECOND_HALF_OF_HALL;
	const uint8_t view = building == DepotBuilding::Shed ? VIEWS_OF_SHED[dir] : VIEWS_OF_HALL[dir];
	for (const ObjectSpec &spec : ObjectSpec::Specs()) {
		if (!IsObjectOfAddons(&spec, number)) continue;
		if (!spec.IsAvailable() || view >= spec.views) break;
		return SecondDepotHalf{&spec, view};
	}
	return std::nullopt;
}

/**
 * Get the tile on which the building of a depot goes on.
 * @param tile The tile of the depot.
 * @param dir The way that its gate faces.
 * @return The tile, or INVALID_TILE beyond the edge of the map.
 */
TileIndex GetTileBehindDepot(TileIndex tile, DiagDirection dir)
{
	return AddTileIndexDiffCWrap(tile, TileIndexDiffCByDiagDir(ReverseDiagDir(dir)));
}

/**
 * Does the second half of a building stand on a tile already?
 * @param tile The tile, may be INVALID_TILE.
 * @param half The second half.
 * @return Whether the very same view of it does, and belongs to the player.
 */
bool IsSecondDepotHalfTile(TileIndex tile, const SecondDepotHalf &half)
{
	if (tile == INVALID_TILE || !IsTileType(tile, TileType::Object) || !IsTileOwner(tile, _local_company)) return false;
	const Object *object = Object::GetByTile(tile);
	return object->type == half.spec->Index() && object->view == half.view;
}

/**
 * Get our picture of the second half of the hall with its end closed. The set has none: its object was made to stand behind a gate that faces the viewer, where the other
 * half hides its open end.
 * @param spec The object.
 * @param view Its view.
 * @return The picture, or 0 if there is none.
 */
static SpriteID GetClosedPicture(const ObjectSpec *spec, uint8_t view)
{
	if (!IsSecondHalfOfHall(spec) || view >= CLOSED_DEPOT_HALF_COUNT) return 0;
	const SpriteID sprite = SPR_CLOSED_DEPOT_HALVES_BASE + view;
	return SpriteExists(sprite) ? sprite : 0;
}

/**
 * Get another picture for an object that is the second half of a hall, if nothing goes on with the building towards the viewer.
 * @param tile The tile of the object.
 * @param spec The object.
 * @param view Its view.
 * @return The picture, or 0 to draw the set's own.
 */
SpriteID GetClosedDepotHalf(TileIndex tile, const ObjectSpec *spec, uint8_t view)
{
	const SpriteID closed = GetClosedPicture(spec, view);
	if (closed == 0) return 0;

	const DiagDirection open_end = view == 0 ? DiagDirection::SW : DiagDirection::SE;
	const TileIndex next = AddTileIndexDiffCWrap(tile, TileIndexDiffCByDiagDir(open_end));
	if (next == INVALID_TILE || GetTileMaxZ(next) != GetTileMaxZ(tile)) return closed;

	if (IsTileType(next, TileType::Object)) {
		const Object *object = Object::GetByTile(next);
		if (object->view == view && IsSecondHalfOfHall(ObjectSpec::Get(object->type))) return 0;
	} else if (IsRailDepotTile(next)) {
		if (GetRailDepotDirection(next) == open_end && !Depot::GetByTile(next)->is_external_connection && GetDepotBuilding(GetRailType(next), next) == DepotBuilding::Hall) return 0;
	}
	return closed;
}

/**
 * Draw the second half of a building in a window.
 * @param x Position of the tile's upper corner.
 * @param y Position of the tile's upper corner.
 * @param half The second half.
 * @param dir The way that the gate of the depot faces.
 * @param draw_ground Whether to draw the ground, too.
 */
void DrawSecondDepotHalfInGUI(int x, int y, const SecondDepotHalf &half, DiagDirection dir, bool draw_ground)
{
	const bool nearer = dir == DiagDirection::NE || dir == DiagDirection::NW; // than the depot, so that its end is seen
	DrawNewObjectTileInGUI(x, y, half.spec, half.view, nearer ? GetClosedPicture(half.spec, half.view) : 0, draw_ground);
}

/**
 * Draw the halves of halls again that may end at a tile, because something there was built or removed, see #GetClosedDepotHalf.
 * @param tile The tile.
 */
void MarkDepotHalvesBehindDirty(TileIndex tile)
{
	for (DiagDirection dir : {DiagDirection::NE, DiagDirection::NW}) {
		const TileIndex behind = AddTileIndexDiffCWrap(tile, TileIndexDiffCByDiagDir(dir));
		if (behind == INVALID_TILE || !IsTileType(behind, TileType::Object)) continue;
		if (IsSecondHalfOfHall(ObjectSpec::Get(Object::GetByTile(behind)->type))) MarkTileDirtyByTile(behind, VMDF_NOT_MAP_MODE);
	}
}

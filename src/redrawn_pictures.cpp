/*
 * This file is part of OpenTTD.
 * OpenTTD is free software; you can redistribute it and/or modify it under the terms of the GNU General Public License as published by the Free Software Foundation, version 2.
 * OpenTTD is distributed in the hope that it will be useful, but WITHOUT ANY WARRANTY; without even the implied warranty of MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.
 * See the GNU General Public License for more details. You should have received a copy of the GNU General Public License along with OpenTTD. If not, see <https://www.gnu.org/licenses/old-licenses/gpl-2.0>.
 */

/** @file redrawn_pictures.cpp Pictures of the original game that are drawn anew in high resolution. */

#include "stdafx.h"
#include "base_media_base.h"
#include "base_media_graphics.h"
#include "blitter/factory.hpp"
#include "core/enum_type.hpp"
#include "gfx_func.h"
#include "redrawn_pictures.h"
#include "settings_type.h"
#include "spritecache.h"
#include "spriteloader/sprite_file_type.hpp"
#include "tree_map.h"
#include "table/sprites.h"

#include <array>
#include <optional>

#include "safeguards.h"

/** One of the old pictures, the first of the new ones, and the switch that turns them on. */
struct RedrawnPictures {
	SpriteID original; ///< One of the old pictures of the base graphics. The others come from the same file, but for a climate that has some of its own.
	SpriteID redrawn;  ///< The first of the new pictures.
	bool GUISettings::*enabled; ///< The setting of the player.
};

/** The pictures for each kind of #RedrawnPicture. */
static constexpr std::array<RedrawnPictures, to_underlying(RedrawnPicture::End)> _redrawn_pictures = {{
	{SPR_HUGEHQ_NORTH_BUILD, SPR_HEADQUARTERS_BASE, &GUISettings::redrawn_pictures},
	{SPR_ORIGINAL_SHIPS, SPR_SHIPS_BASE, &GUISettings::redrawn_pictures},
	{SPR_ORIGINAL_TREES, SPR_TREES_BASE, &GUISettings::redrawn_trees},
}};

/** The files the old pictures come from as long as neither a climate nor a NewGRF has brought others. */
static std::array<const SpriteFile *, to_underlying(RedrawnPicture::End)> _original_files{};

/** Whether the further file of the base graphics shows a kind of tree as the first one does. It is found out when such a tree is drawn for the first time. */
static std::array<std::optional<bool>, TREE_KIND_COUNT> _same_tree{};

/** Keep in mind which files the old pictures come from, before a climate or a NewGRF can bring others. */
void RememberOriginalPictures()
{
	for (size_t i = 0; i < _redrawn_pictures.size(); i++) _original_files[i] = GetOriginFile(_redrawn_pictures[i].original);

	_same_tree.fill(std::nullopt);
	for (uint8_t kind = 0; kind < TREE_KIND_COUNT; kind++) {
		DupSprite(SPR_ORIGINAL_TREES + kind * TREE_STAGE_COUNT + to_underlying(TreeGrowthStage::Grown), SPR_DUP_TREES_BASE + kind);
	}
}

/**
 * Whether new pictures are there, wanted, and possible on this screen. There are none for a screen with 256 colours.
 * @param what What is drawn.
 * @return True if they can be drawn.
 */
static bool HasRedrawnPictures(RedrawnPicture what)
{
	const RedrawnPictures &pictures = _redrawn_pictures[to_underlying(what)];
	return _settings_client.gui.*pictures.enabled && SpriteExists(pictures.redrawn) && BlitterFactory::GetCurrentBlitter()->GetScreenDepth() != 8;
}

/**
 * Whether something is drawn with the new pictures. What toyland or a NewGRF brings is never covered by them, and there are none for a screen with 256 colours.
 * @param what What is drawn.
 * @param original The old picture that it would be drawn with.
 * @return True if the new pictures are to be used.
 */
bool IsRedrawn(RedrawnPicture what, SpriteID original)
{
	return HasRedrawnPictures(what) && GetOriginFile(original) == _original_files[to_underlying(what)];
}

/**
 * Whether the old picture of a tree is one that the new pictures are made after. OpenGFX2 brings its trees with leaves once more, in the further file of the base graphics. There a player can also
 * choose the trees of another climate: they have other sizes, and they stay as they are.
 * @param original The old picture of the tree.
 * @param kind The kind of the tree.
 * @return True if the new picture shows the same tree.
 */
static bool IsOriginalTree(SpriteID original, uint8_t kind)
{
	const SpriteFile *file = GetOriginFile(original);
	if (file == _original_files[to_underlying(RedrawnPicture::Trees)]) return true;

	const GraphicsSet *set = BaseGraphics::GetUsedSet();
	if (file == nullptr || set == nullptr || file->GetFilename() != set->files[to_underlying(GraphicsFileType::Extra)].filename) return false;

	if (!_same_tree[kind].has_value()) {
		Point first, further;
		const Dimension first_size = GetTraditionalSpriteSize(SPR_DUP_TREES_BASE + kind, &first, ZoomLevel::Normal);
		const Dimension further_size = GetTraditionalSpriteSize(SPR_ORIGINAL_TREES + kind * TREE_STAGE_COUNT + to_underlying(TreeGrowthStage::Grown), &further, ZoomLevel::Normal);
		_same_tree[kind] = first_size == further_size && first == further;
	}
	return *_same_tree[kind];
}

/**
 * Which of the new pictures belongs to an old picture of a tree.
 * @param original The old picture of the tree, in the stage of growth that it has.
 * @param place Any number that belongs to the place of the tree. It chooses among the trees that are fully grown, so that a wood has not only one shape.
 * @return The number of the new picture, counted from the first one, or nothing if the old picture is not one of a tree that is drawn anew.
 */
std::optional<uint> GetTreePictureNumber(SpriteID original, uint place)
{
	if (!IsInsideBS(original, SPR_ORIGINAL_TREES, TREE_KIND_COUNT * TREE_STAGE_COUNT)) return std::nullopt;

	const uint kind = (original - SPR_ORIGINAL_TREES) / TREE_STAGE_COUNT;
	uint picture = (original - SPR_ORIGINAL_TREES) % TREE_STAGE_COUNT;
	if (picture == to_underlying(TreeGrowthStage::Grown)) {
		const uint which = ((place * 0x9E3779B1U) >> 16) % (TREE_MORE_GROWN_COUNT + 1);
		if (which != 0) picture = TREE_STAGE_COUNT + which - 1;
	}
	return kind * TREE_SPRITES_PER_KIND + picture;
}

/**
 * The picture a tree is drawn with.
 * @param original The old picture of the tree, in the stage of growth that it has.
 * @param place Any number that belongs to the place of the tree, see #GetTreePictureNumber.
 * @return The new picture, or the old one where there is no new one.
 */
SpriteID GetTreePicture(SpriteID original, uint place)
{
	const std::optional<uint> number = GetTreePictureNumber(original, place);
	if (!number.has_value() || !HasRedrawnPictures(RedrawnPicture::Trees) || !IsOriginalTree(original, *number / TREE_SPRITES_PER_KIND)) return original;
	return SPR_TREES_BASE + *number;
}

/*
 * This file is part of OpenTTD.
 * OpenTTD is free software; you can redistribute it and/or modify it under the terms of the GNU General Public License as published by the Free Software Foundation, version 2.
 * OpenTTD is distributed in the hope that it will be useful, but WITHOUT ANY WARRANTY; without even the implied warranty of MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.
 * See the GNU General Public License for more details. You should have received a copy of the GNU General Public License along with OpenTTD. If not, see <https://www.gnu.org/licenses/old-licenses/gpl-2.0>.
 */

/** @file tree_pictures.cpp Tests for the new pictures of the trees: which one belongs to which tree. */

#include "../stdafx.h"

#include "../3rdparty/catch2/catch.hpp"

#include "../redrawn_pictures.h"
#include "../tree_map.h"
#include "../table/sprites.h"
#include "../table/tree_land.h"

#include <map>
#include <set>

#include "../safeguards.h"

/** The first old picture of each kind that a type of tree is drawn with, on both kinds of ground. */
static std::set<SpriteID> GetTreesOfTypes(uint first, uint count)
{
	std::set<SpriteID> result;
	for (uint index = first * 4; index < (first + count) * 4; index++) {
		for (const PalSpriteID &tree : _tree_layout_sprite[index]) result.insert(tree.sprite);
	}
	return result;
}

TEST_CASE("TreePictures - every tree of the cold and the hot land has new pictures, and no other tree")
{
	const uint temperate = TREE_TEMPERATE, cold = TREE_SUB_ARCTIC, hot = TREE_RAINFOREST, toyland = TREE_TOYLAND;
	std::set<SpriteID> old = GetTreesOfTypes(cold, TREE_COUNT_SUB_ARCTIC);
	CHECK(old.size() == 8);
	old.merge(GetTreesOfTypes(hot, toyland - hot));
	CHECK(old.size() == 8 + 18);
	old.merge(GetTreesOfTypes(toyland + TREE_COUNT_TOYLAND, TREE_COUNT_SUB_ARCTIC)); // The same trees on snow stand behind all others.
	CHECK(old.size() == TREE_KIND_COUNT);

	std::set<uint> kinds;
	for (SpriteID tree : old) {
		std::optional<uint> young = GetTreePictureNumber(tree, 0);
		REQUIRE(young.has_value());
		CHECK(*young % TREE_SPRITES_PER_KIND == 0); // What the game calls the first picture of a tree is the first one of a kind.
		kinds.insert(*young / TREE_SPRITES_PER_KIND);
	}
	CHECK(kinds.size() == TREE_KIND_COUNT);

	for (SpriteID tree : GetTreesOfTypes(temperate, TREE_COUNT_TEMPERATE)) CHECK_FALSE(GetTreePictureNumber(tree, 0).has_value());
	for (SpriteID tree : GetTreesOfTypes(toyland, TREE_COUNT_TOYLAND)) CHECK_FALSE(GetTreePictureNumber(tree, 0).has_value());
	CHECK_FALSE(GetTreePictureNumber(SPR_ORIGINAL_TREES - 1, 0).has_value());
	CHECK_FALSE(GetTreePictureNumber(SPR_ORIGINAL_TREES + TREE_KIND_COUNT * TREE_STAGE_COUNT, 0).has_value());
}

TEST_CASE("TreePictures - a tree keeps its stage of growth, and only grown ones have several shapes")
{
	for (uint kind = 0; kind < TREE_KIND_COUNT; kind++) {
		for (TreeGrowthStage stage = TreeGrowthStage::Growing1; stage <= TreeGrowthStage::Dead; stage = static_cast<TreeGrowthStage>(to_underlying(stage) + 1)) {
			std::set<uint> pictures;
			for (uint place = 0; place < 4000; place++) pictures.insert(*GetTreePictureNumber(SPR_ORIGINAL_TREES + kind * TREE_STAGE_COUNT + to_underlying(stage), place));

			CHECK(pictures.contains(kind * TREE_SPRITES_PER_KIND + to_underlying(stage)));
			if (stage == TreeGrowthStage::Grown) {
				CHECK(pictures.size() == 1 + TREE_MORE_GROWN_COUNT);
				CHECK(*pictures.rbegin() == (kind + 1) * TREE_SPRITES_PER_KIND - 1);
			} else {
				CHECK(pictures.size() == 1);
			}
		}
	}
}

TEST_CASE("TreePictures - neighbours are mixed, whatever the width of the map")
{
	const SpriteID grown = SPR_ORIGINAL_TREES + to_underlying(TreeGrowthStage::Grown);
	for (uint width : {64, 256, 1024, 4096}) {
		std::map<uint, uint> seen;
		uint same = 0;
		uint pairs = 0;
		for (uint y = 0; y < 60; y++) {
			for (uint x = 0; x < 60; x++) {
				for (uint tree = 0; tree < 4; tree++) {
					const uint picture = *GetTreePictureNumber(grown, (y * width + x) * 4 + tree);
					seen[picture]++;
					/* The same tree on the next squares in both directions, and the next tree on the same square. */
					for (uint other : {(y * width + x + 1) * 4 + tree, ((y + 1) * width + x) * 4 + tree, (y * width + x) * 4 + (tree + 1) % 4}) {
						pairs++;
						if (*GetTreePictureNumber(grown, other) == picture) same++;
					}
				}
			}
		}
		REQUIRE(seen.size() == 1 + TREE_MORE_GROWN_COUNT);
		for (const auto &[picture, count] : seen) CHECK(count > 60 * 60 * 4 / 6);
		CHECK(same < pairs * 2 / 5);
	}
}

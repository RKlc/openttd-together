/*
 * This file is part of OpenTTD.
 * OpenTTD is free software; you can redistribute it and/or modify it under the terms of the GNU General Public License as published by the Free Software Foundation, version 2.
 * OpenTTD is distributed in the hope that it will be useful, but WITHOUT ANY WARRANTY; without even the implied warranty of MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.
 * See the GNU General Public License for more details. You should have received a copy of the GNU General Public License along with OpenTTD. If not, see <https://www.gnu.org/licenses/old-licenses/gpl-2.0>.
 */

/** @file undo_price.h An undo that is looked at before it is done: its price has to be the one that is paid. */

#ifndef TESTS_UNDO_PRICE_H
#define TESTS_UNDO_PRICE_H

#include "../blueprint_cmd.h"
#include "../command_func.h"
#include "../company_base.h"
#include "../company_func.h"
#include "../core/backup_type.hpp"
#include "../economy_func.h"
#include "../map_func.h"
#include "../underground_rail.h"
#include "../underground_road.h"

#include <map>
#include <tuple>
#include <vector>

/** Everything that a test of an undo could leave changed: the map, what lies below the ground, and the limits of the company. */
struct WorldBeforeUndo {
	std::vector<uint8_t> map;
	std::map<std::pair<int, TileIndex>, std::tuple<int, uint32_t, int, int, int, int, int, int, bool, int, int>> tracks;
	std::map<std::pair<int, TileIndex>, std::tuple<int, int, int, int, int, int, int, int, bool, int, int>> roads;
	std::map<std::pair<int, TileIndex>, int16_t> corners = _underground_corners;
	std::map<TileIndex, uint32_t> rail_mouths = _unfinished_portals;
	std::map<TileIndex, uint8_t> road_mouths = _unfinished_road_portals;
	uint32_t terraform_limit = Company::Get(_current_company)->terraform_limit;
	uint32_t clear_limit = Company::Get(_current_company)->clear_limit;

	WorldBeforeUndo()
	{
		const auto add = [this](const auto *first) {
			const uint8_t *begin = reinterpret_cast<const uint8_t *>(first);
			this->map.insert(this->map.end(), begin, begin + sizeof(*first) * Map::Size());
		};
		add(&_m[TileIndex{0}]);
		add(&_me[TileIndex{0}]);
		for (const auto &[key, v] : _buried_tracks) {
			this->tracks[key] = {v.level, v.label, v.bits, v.owner, to_underlying(v.uphill), v.signals, v.facility, v.style, v.portal_mouth, v.platform_bits, v.depot};
		}
		for (const auto &[key, v] : _buried_roads) {
			this->roads[key] = {v.level, v.bits, v.roadtype, v.owner, to_underlying(v.uphill), v.facility, v.stop, v.stop_kind, v.portal_mouth, v.one_way.base(), v.depot};
		}
	}

	bool operator==(const WorldBeforeUndo &) const = default;
};

/** Prices that all differ, so that no mistake can hide behind another one, and money for all of them. */
class DifferentPrices {
	AutoRestoreBackup<Prices> prices{_price, AutoRestoreBackupNoNewValueTag{}};
	AutoRestoreBackup<Money> money{Company::Get(_current_company)->money, Money{INT64_MAX / 4}};

public:
	DifferentPrices()
	{
		int64_t price = 1009;
		for (uint i = 0; i < to_underlying(Price::End); ++i) {
			_price[static_cast<Price>(i)] = price;
			price += 64 + 8 * i;
		}
	}
};

/**
 * Undo something. The test before it has to tell what is paid, and to change nothing.
 * @param origin Where it is.
 * @param data What is undone.
 * @return The result.
 */
inline CommandCost UndoForAnnouncedPrice(TileIndex origin, const BlueprintUndoData &data)
{
	const DifferentPrices prices;
	const WorldBeforeUndo before;
	const CommandCost announced = Command<Commands::UndoBlueprintPaste>::Do({}, origin, data);
	CHECK(before == WorldBeforeUndo());
	const CommandCost paid = Command<Commands::UndoBlueprintPaste>::Do(DoCommandFlag::Execute, origin, data);
	CHECK(announced.Succeeded() == paid.Succeeded());
	if (announced.Succeeded()) CHECK(announced.GetCost() == paid.GetCost());
	return paid;
}

#endif /* TESTS_UNDO_PRICE_H */

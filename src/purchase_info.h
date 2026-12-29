/*
 * This file is part of OpenTTD.
 * OpenTTD is free software; you can redistribute it and/or modify it under the terms of the GNU General Public License as published by the Free Software Foundation, version 2.
 * OpenTTD is distributed in the hope that it will be useful, but WITHOUT ANY WARRANTY; without even the implied warranty of MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.
 * See the GNU General Public License for more details. You should have received a copy of the GNU General Public License along with OpenTTD. If not, see <https://www.gnu.org/licenses/old-licenses/gpl-2.0>.
 */

/** @file purchase_info.h What a window for buying vehicles tells about a vehicle: what drives it, and how much of the text of its graphics set is shown. */

#ifndef PURCHASE_INFO_H
#define PURCHASE_INFO_H

#include "economy_type.h"
#include "engine_type.h"
#include "strings_type.h"
#include "table/toolbar_icons.h"

#include <optional>
#include <string>
#include <string_view>

struct Engine;
struct StringFilter;

/** How much a window for buying vehicles tells. The order is that of the setting gui.purchase_view. */
enum class PurchaseView : uint8_t {
	Basic,  ///< What the game itself knows.
	Normal, ///< Also the short facts that a graphics set adds.
	Full,   ///< Also its long texts.
	End,    ///< End marker.
};

/** What drives an engine. */
enum class EngineDrive : uint8_t {
	Steam,    ///< Steam.
	Diesel,   ///< Diesel, or another fuel.
	Electric, ///< Electricity.
	End,      ///< End marker.
};

/** Bitset of \c EngineDrive elements. */
using EngineDrives = EnumBitSet<EngineDrive, uint8_t>;

/** What a rail vehicle says about its drive. */
struct EngineDriveFacts {
	EngineClass engclass;      ///< Its class. Many graphics sets do not give one, and then it is steam.
	Price running_cost_class;  ///< What its running costs go by. A graphics set has to choose this one.
	bool has_power;            ///< Whether it can move by itself.
	bool needs_wires;          ///< Whether it only runs below wires.
	bool never_smokes;         ///< Whether its graphics set has switched off its smoke, and does not work it out in another way.
};

std::optional<EngineDrive> GetEngineDrive(const EngineDriveFacts &facts);
std::optional<EngineDrive> GetEngineDrive(const Engine *e);

StringID GetEngineDriveName(EngineDrive drive);
SmallMark GetEngineDriveMark(EngineDrive drive);

bool IsVehicleFound(StringFilter &filter, const Engine *e);
std::string GetShortFacts(std::string_view text);
std::string GetValuesOfFacts(std::string_view facts);
std::string_view TrimEmptyLines(std::string_view text);

#endif /* PURCHASE_INFO_H */

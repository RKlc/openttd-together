/*
 * This file is part of OpenTTD.
 * OpenTTD is free software; you can redistribute it and/or modify it under the terms of the GNU General Public License as published by the Free Software Foundation, version 2.
 * OpenTTD is distributed in the hope that it will be useful, but WITHOUT ANY WARRANTY; without even the implied warranty of MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.
 * See the GNU General Public License for more details. You should have received a copy of the GNU General Public License along with OpenTTD. If not, see <https://www.gnu.org/licenses/old-licenses/gpl-2.0>.
 */

/** @file new_world_sets.cpp The graphics sets that this edition chose for new worlds: once after an update, the list in the settings of a player gets their newest releases. */

#include "stdafx.h"

#include "core/format.hpp"
#include "new_world_sets.h"
#include "string_func.h"

#include "safeguards.h"

static constexpr std::string_view SAME_RELEASE = "";      ///< The earlier list had the very same release.
static constexpr std::string_view ANY_RELEASE = "any";    ///< Our own set: whichever release stands in the list, there is only the one that the game brings.
static constexpr std::string_view NOT_THERE = "not there"; ///< The earlier list did not have this set.

/** A graphics set in the list for new worlds. */
struct SetOfNewWorlds {
	std::string_view grfid;      ///< Its number.
	std::string_view release;    ///< The checksum of its release.
	std::string_view before;     ///< The checksum of the release in the earlier list, or one of the words above.
	std::string_view file;       ///< Its file, for the case that nobody knows the checksum.
	std::string_view parameters; ///< What is chosen in it.
};

/** The number of this list. It goes up by one when the sets change, and the settings of a player say which one they have had. */
static constexpr std::string_view LIST_NUMBER = "2";
static constexpr std::string_view LIST_NUMBER_NAME = "sets_of_new_worlds"; ///< Where the settings say it, in the group "version".

/** The list, as together/installer/openttd.cfg has it for a new player: make.py compares them. The one before is that of the previews up to 0.6.2. */
static constexpr SetOfNewWorlds SETS_OF_NEW_WORLDS[] = {
	{"4D490102", "e474f3ecb6e44b7f13c4fd9e87e3ad61", SAME_RELEASE, "CZTR_Ground.grf", "0 1"},
	{"4D490302", "938bc78caac2e69dbbc919fc869c0767", SAME_RELEASE, "CZTR_Tree_set.grf", ""},
	{"4D490104", "481fc51ba37508dd84164f5f9d0306b8", SAME_RELEASE, "CZTR_Rails.grf", "0"},
	{"4D490101", "86b4286daa2c27b7a5dccefdd90601d8", SAME_RELEASE, "CZTR_Road_set.grf", "1"},
	{"4F540301", "fecf638260a301fe182f9e0747168479", ANY_RELEASE, "CZTR_Bridges_roads.grf", ""},
	{"4D490320", "f44a46cf9f06e21db4c2fb9c121245e5", SAME_RELEASE, "CZTR_Infrastructure.grf", ""},
	{"4D490106", "0219afb3b9fd41cd65e4f053b18ef690", "dcf501b5e0a93bfc631025dbd9cfe346", "CZTR_Stations_set.grf", "0 0"},
	{"4D490107", "24ba81d699f43a5f94980d93981ce642", NOT_THERE, "CZTR_Cargo_stations_set.grf", "0"},
	{"4D490307", "2039eb5763475c3130ae186a61afe2e4", SAME_RELEASE, "CZTR_Rail_addons.grf", ""},
	{"4D490401", "22b2d1d195fc972e3c3439de72e6d80a", SAME_RELEASE, "CZTR_Efects.grf", ""},
	{"52444345", "aef5c1fc7000a17d4a8d038de7465f1e", SAME_RELEASE, "Real_houses_townset.grf", "1"},
	{"54454D39", "fbd4729c3bd61153367ab86d99064d90", SAME_RELEASE, "Real_Industries.grf", ""},
	{"54454D22", "4c2caf7b8b3153a9e211e1b1a80e01ef", SAME_RELEASE, "Real_Airports.grf", ""},
	{"54454D21", "fa6e3c50a9343371a6634af2a343fba9", SAME_RELEASE, "real_docks.grf", "1 1"},
	{"4D490212", "0ac21a8cbd52eb1922cda447bb170f8c", "e06b48391edb58153031343af70b2057", "CZTR_Wagons_pass.grf", ""},
	{"4D490213", "2e0b4136df1bcf8f784b4b1e105f9810", "376079a0505deac50052d5466a058554", "CZTR_Wagons_cargo.grf", ""},
	{"4D490207", "8d08ee3fe7b66b7bbcc87f08028fceb4", SAME_RELEASE, "CZTR_Steam.grf", ""},
	{"4D490209", "261174fc74e3aedb08b74c7bc5337c8e", SAME_RELEASE, "CZTR_Diesel.grf", "0 1"},
	{"4D490208", "2b93672c00ecbbaaaebff56779187172", "f22af84e6f7781751559635c17d807eb", "CZTR_Electric.grf", ""},
	{"4D490210", "cb922212435d33493d454848cc2d5059", "7503afb8a265d2e9bae103f104ee6d69", "CZTR_EMU.grf", ""},
	{"4D490211", "0f30408421dd534561d523a9bd21fe0a", "e02cb82229c53287d13be6b122a12a47", "CZTR_DMU.grf", ""},
	{"4D490217", "feaccfb66908330da79d4f8feaa1f493", "9e6d2bfd6aa0d0d273f15af6ae52534d", "CZTR_NTU.grf", ""},
	{"4D490214", "836eae1aab09141e9d0a32734badc026", NOT_THERE, "CZTR_SERVICE_VEHICLES.grf", ""},
	{"4D490202", "e9d5daab5a4e941f3917c49b13a7134a", SAME_RELEASE, "CZTR_Tram_set.grf", "0 1 1 1 0 1 1"},
	{"4D490201", "e93717006f62a8f104b9e996efd8bb5e", SAME_RELEASE, "CZTR_Bus_set.grf", ""},
	{"54454D09", "a79546cb79471be56b1e31b33614fcf8", SAME_RELEASE, "Real_Trucks.grf", "0"},
	{"54454D11", "25bf39fbb7b82ab3bdd2523f3ea3db6c", SAME_RELEASE, "Semi_Trucks.grf", "0"},
	{"54454D29", "fcd49964094c203bd5862d7a9bdf21f4", SAME_RELEASE, "Real_Aircrafts.grf", "0 4 5"},
	{"54454D20", "14b89e03446091a1f78beca806139dc9", SAME_RELEASE, "Real_Ships.grf", ""},
};

/** A line of a list of graphics sets: "<number>|<checksum>|<file>", and its parameters behind that. */
struct LineOfSet {
	std::string_view grfid{};
	std::string_view release{};
	std::string_view parameters{};

	LineOfSet(const IniItem &item)
	{
		const std::string_view name = item.name;
		const size_t first = name.find('|');
		const size_t second = first == std::string_view::npos ? first : name.find('|', first + 1);
		if (second == std::string_view::npos) return;
		this->grfid = name.substr(0, first);
		this->release = name.substr(first + 1, second - first - 1);
		if (item.value.has_value()) this->parameters = StrTrimView(*item.value, " \t");
	}

	/** Is it this set of ours, in the release of the earlier list or already in the one of this list? */
	bool Is(const SetOfNewWorlds &set) const
	{
		if (!StrEqualsIgnoreCase(this->grfid, set.grfid) || this->parameters != set.parameters) return false;
		return set.before == ANY_RELEASE || StrEqualsIgnoreCase(this->release, set.release) || StrEqualsIgnoreCase(this->release, set.before);
	}
};

/**
 * Put the newest releases into one list, if it is the one that this edition wrote.
 * A player who has added, removed, moved or adjusted a set has made a list of their own, and nothing in it changes.
 * @param group The list.
 * @return Whether it has changed.
 */
static bool RenewList(IniGroup &group)
{
	auto item = group.items.begin();
	for (const SetOfNewWorlds &set : SETS_OF_NEW_WORLDS) {
		if (item != group.items.end() && LineOfSet(*item).Is(set)) {
			++item;
		} else if (set.before != NOT_THERE) {
			return false;
		}
	}
	if (item != group.items.end()) return false;

	bool changed = false;
	item = group.items.begin();
	for (const SetOfNewWorlds &set : SETS_OF_NEW_WORLDS) {
		const bool is_there = item != group.items.end() && LineOfSet(*item).Is(set);
		if (is_there && (set.before == ANY_RELEASE || StrEqualsIgnoreCase(LineOfSet(*item).release, set.release))) {
			++item;
			continue;
		}

		IniItem line(fmt::format("{}|{}|{}", set.grfid, set.release, set.file));
		line.SetValue(set.parameters);
		if (is_there) {
			line.comment = std::move(item->comment);
			*item++ = std::move(line);
		} else {
			group.items.insert(item, std::move(line));
		}
		changed = true;
	}
	return changed;
}

/**
 * Give new worlds the newest releases of the graphics sets that this edition chose: in the list of the settings, and in the preset "Beautiful".
 * It happens once. Afterwards the settings say so, and a player who goes back to an older release keeps it. While a new release is not installed, nothing happens.
 * Worlds that are there already have a list of their own in the saved game.
 * @param ini The settings.
 * @param is_here Tells whether a release is installed.
 * @return What has changed in the settings.
 */
RenewedSets RenewSetsOfNewWorlds(IniLoadFile &ini, IsSetHereProc *is_here)
{
	if (const IniGroup *version = ini.GetGroup("version"); version != nullptr) {
		const IniItem *number = version->GetItem(LIST_NUMBER_NAME);
		if (number != nullptr && number->value == LIST_NUMBER) return {};
	}

	for (const SetOfNewWorlds &set : SETS_OF_NEW_WORLDS) {
		if (set.before == SAME_RELEASE || set.before == ANY_RELEASE) continue;
		GRFIdentifier ident{};
		if (!ConvertHexToBytes(set.grfid, ident.grfid) || !ConvertHexToBytes(set.release, ident.md5sum) || !is_here(ident)) return {};
	}

	RenewedSets renewed{.settings = true};
	if (IniGroup *list = ini.GetGroup("newgrf"); list != nullptr) renewed.list = RenewList(*list);
	if (IniGroup *preset = ini.GetGroup("preset-Beautiful"); preset != nullptr) RenewList(*preset);
	ini.GetOrCreateGroup("version").GetOrCreateItem(LIST_NUMBER_NAME).SetValue(LIST_NUMBER);
	return renewed;
}

/**
 * A default that a new version has changed reaches those, too, who have played before: their settings remember the earlier one.
 * Trains wait in the station while there is no way to the next one, since version 7.1. It happens once, and what a player chooses afterwards stays.
 * @param ini The settings.
 * @return Whether they have changed.
 */
bool RenewDefaultsOfNewWorlds(IniLoadFile &ini)
{
	static constexpr std::string_view DEFAULTS_NUMBER = "1"; // It goes up by one with every such change.
	IniItem &number = ini.GetOrCreateGroup("version").GetOrCreateItem("defaults_of_new_worlds");
	if (number.value == DEFAULTS_NUMBER) return false;
	number.SetValue(DEFAULTS_NUMBER);
	ini.GetOrCreateGroup("pf").GetOrCreateItem("wait_in_station_without_way").SetValue("true");
	return true;
}

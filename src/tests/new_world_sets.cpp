/*
 * This file is part of OpenTTD.
 * OpenTTD is free software; you can redistribute it and/or modify it under the terms of the GNU General Public License as published by the Free Software Foundation, version 2.
 * OpenTTD is distributed in the hope that it will be useful, but WITHOUT ANY WARRANTY; without even the implied warranty of MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.
 * See the GNU General Public License for more details. You should have received a copy of the GNU General Public License along with OpenTTD. If not, see <https://www.gnu.org/licenses/old-licenses/gpl-2.0>.
 */

/** @file new_world_sets.cpp Tests for the list of graphics sets for new worlds, which gets the newest releases once. */

#include "../stdafx.h"

#include "../3rdparty/catch2/catch.hpp"

#include "../core/format.hpp"
#include "../ini_type.h"
#include "../new_world_sets.h"
#include "../settings_internal.h"
#include "../string_func.h"

#include "../safeguards.h"

/** The list that version 6.2 wrote, as the game saves it: with the whole paths of the files, and checksums in capitals. */
static const std::pair<std::string_view, std::string_view> LIST_OF_6_2[] = {
	{"4D490102|E474F3ECB6E44B7F13C4FD9E87E3AD61|some_set.tar/CZTR_GROUND.GRF", "0 1"},
	{"4D490302|938BC78CAAC2E69DBBC919FC869C0767|some_set.tar/CZTR_TREE_SET.GRF", ""},
	{"4D490104|481FC51BA37508DD84164F5F9D0306B8|some_set.tar/CZTR_RAILS.GRF", "0"},
	{"4D490101|86B4286DAA2C27B7A5DCCEFDD90601D8|some_set.tar/CZTR_ROAD_SET.GRF", "1"},
	{"4F540301|FECF638260A301FE182F9E0747168479|some_set.tar/CZTR_BRIDGES_ROADS.GRF", ""},
	{"4D490320|F44A46CF9F06E21DB4C2FB9C121245E5|some_set.tar/CZTR_INFRASTRUCTURE.GRF", ""},
	{"4D490106|DCF501B5E0A93BFC631025DBD9CFE346|some_set.tar/CZTR_STATIONS_SET.GRF", "0 0"},
	{"4D490307|2039EB5763475C3130AE186A61AFE2E4|some_set.tar/CZTR_RAIL_ADDONS.GRF", ""},
	{"4D490401|22B2D1D195FC972E3C3439DE72E6D80A|some_set.tar/CZTR_EFECTS.GRF", ""},
	{"52444345|AEF5C1FC7000A17D4A8D038DE7465F1E|some_set.tar/REAL_HOUSES_TOWNSET.GRF", "1"},
	{"54454D39|FBD4729C3BD61153367AB86D99064D90|some_set.tar/REAL_INDUSTRIES.GRF", ""},
	{"54454D22|4C2CAF7B8B3153A9E211E1B1A80E01EF|some_set.tar/REAL_AIRPORTS.GRF", ""},
	{"54454D21|FA6E3C50A9343371A6634AF2A343FBA9|some_set.tar/REAL_DOCKS.GRF", "1 1"},
	{"4D490212|E06B48391EDB58153031343AF70B2057|some_set.tar/CZTR_WAGONS_PASS.GRF", ""},
	{"4D490213|376079A0505DEAC50052D5466A058554|some_set.tar/CZTR_WAGONS_CARGO.GRF", ""},
	{"4D490207|8D08EE3FE7B66B7BBCC87F08028FCEB4|some_set.tar/CZTR_STEAM.GRF", ""},
	{"4D490209|261174FC74E3AEDB08B74C7BC5337C8E|some_set.tar/CZTR_DIESEL.GRF", "0 1"},
	{"4D490208|F22AF84E6F7781751559635C17D807EB|some_set.tar/CZTR_ELECTRIC.GRF", ""},
	{"4D490210|7503AFB8A265D2E9BAE103F104EE6D69|some_set.tar/CZTR_EMU.GRF", ""},
	{"4D490211|E02CB82229C53287D13BE6B122A12A47|some_set.tar/CZTR_DMU.GRF", ""},
	{"4D490217|9E6D2BFD6AA0D0D273F15AF6AE52534D|some_set.tar/CZTR_NTU.GRF", ""},
	{"4D490202|E9D5DAAB5A4E941F3917C49B13A7134A|some_set.tar/CZTR_TRAM_SET.GRF", "0 1 1 1 0 1 1"},
	{"4D490201|E93717006F62A8F104B9E996EFD8BB5E|some_set.tar/CZTR_BUS_SET.GRF", ""},
	{"54454D09|A79546CB79471BE56B1E31B33614FCF8|some_set.tar/REAL_TRUCKS.GRF", "0"},
	{"54454D11|25BF39FBB7B82AB3BDD2523F3EA3DB6C|some_set.tar/SEMI_TRUCKS.GRF", "0"},
	{"54454D29|FCD49964094C203BD5862D7A9BDF21F4|some_set.tar/REAL_AIRCRAFTS.GRF", "0 4 5"},
	{"54454D20|14B89E03446091A1F78BECA806139DC9|some_set.tar/REAL_SHIPS.GRF", ""},
};

/** Write a list into the settings. */
static IniGroup &WriteList(IniFile &ini, std::string_view name)
{
	IniGroup &group = ini.GetOrCreateGroup(name);
	for (const auto &[line, parameters] : LIST_OF_6_2) group.CreateItem(line).SetValue(parameters);
	return group;
}

/** Read a list as text. */
static std::vector<std::string> ReadList(const IniGroup &group)
{
	std::vector<std::string> lines;
	for (const IniItem &item : group.items) lines.push_back(item.name + " = " + item.value.value_or(""));
	return lines;
}

static bool AllHere(const GRFIdentifier &) { return true; }

/** The sets of 6.2 and everything new but the cargo stations. */
static bool OneIsMissing(const GRFIdentifier &ident) { return FormatArrayAsHex(ident.md5sum) != "24BA81D699F43A5F94980D93981CE642"; }

static constexpr std::string_view STATIONS = "4D490106|0219afb3b9fd41cd65e4f053b18ef690|CZTR_Stations_set.grf = 0 0";
static constexpr std::string_view CARGO_STATIONS = "4D490107|24ba81d699f43a5f94980d93981ce642|CZTR_Cargo_stations_set.grf = 0";

TEST_CASE("New worlds - the list of version 6.2 gets the newest releases, each in its place")
{
	IniFile ini;
	IniGroup &list = WriteList(ini, "newgrf");
	IniGroup &preset = WriteList(ini, "preset-Beautiful");
	IniGroup &own = WriteList(ini, "preset-Mine");
	const std::vector<std::string> before = ReadList(list);

	const RenewedSets renewed = RenewSetsOfNewWorlds(ini, AllHere);
	CHECK(renewed.list);
	CHECK(renewed.settings);

	const std::vector<std::string> after = ReadList(list);
	REQUIRE(after.size() == 29);
	CHECK(after[6] == STATIONS);
	CHECK(after[7] == CARGO_STATIONS);
	CHECK(after[22] == "4D490214|836eae1aab09141e9d0a32734badc026|CZTR_SERVICE_VEHICLES.grf = ");

	/* Seven lines are new, two are added, and all others are as they were. */
	size_t same = 0;
	for (const std::string &line : before) same += std::ranges::count(after, line);
	CHECK(same == 20);
	for (size_t i = 0; i < before.size(); i++) CHECK(after[i + (i > 6 ? 1 : 0) + (i > 20 ? 1 : 0)].substr(0, 8) == before[i].substr(0, 8));

	CHECK(ReadList(preset) == after);
	CHECK(ReadList(own) == before);
}

TEST_CASE("New worlds - it happens once")
{
	IniFile ini;
	IniGroup &list = WriteList(ini, "newgrf");
	REQUIRE(RenewSetsOfNewWorlds(ini, AllHere).list);

	/* A player goes back to the older releases. */
	list.Clear();
	WriteList(ini, "newgrf");
	const std::vector<std::string> before = ReadList(list);
	CHECK_FALSE(RenewSetsOfNewWorlds(ini, AllHere).settings);
	CHECK(ReadList(list) == before);
}

TEST_CASE("New worlds - a list that the player has changed stays")
{
	IniFile ini;
	IniGroup &list = WriteList(ini, "newgrf");

	SECTION("one set less") { list.items.pop_back(); }
	SECTION("the first one is gone") { list.items.pop_front(); }
	SECTION("a set more") { list.CreateItem("12345678|00000000000000000000000000000000|another.grf"); }
	SECTION("another order") { std::swap(list.items.front(), list.items.back()); }
	SECTION("another choice in a set") { list.items.front().SetValue("1 1"); }
	SECTION("another release of a set") { list.items.back().name[10] = 'X'; }
	SECTION("a line that is none") { list.items.front().name = "ground.grf"; }
	SECTION("nothing at all") { list.Clear(); }

	const std::vector<std::string> before = ReadList(list);
	IniGroup &preset = WriteList(ini, "preset-Beautiful");
	const RenewedSets renewed = RenewSetsOfNewWorlds(ini, AllHere);
	CHECK_FALSE(renewed.list);
	CHECK(renewed.settings);
	CHECK(ReadList(list) == before);

	/* The preset is still ours, and has the newest sets for whoever wants them. */
	CHECK(preset.items.size() == 29);
}

TEST_CASE("New worlds - nothing happens while a new set is not there")
{
	IniFile ini;
	IniGroup &list = WriteList(ini, "newgrf");
	const std::vector<std::string> before = ReadList(list);
	CHECK_FALSE(RenewSetsOfNewWorlds(ini, OneIsMissing).settings);
	CHECK(ReadList(list) == before);
	CHECK(ini.GetGroup("version") == nullptr);

	/* As soon as it is, the list changes. */
	CHECK(RenewSetsOfNewWorlds(ini, AllHere).list);
	CHECK(list.items.size() == 29);
}

TEST_CASE("New worlds - our own set of bridges is ours in every release")
{
	IniFile ini;
	IniGroup &list = WriteList(ini, "newgrf");
	IniItem &bridges = *std::next(list.items.begin(), 4);
	REQUIRE(bridges.name.starts_with("4F540301|"));
	bridges.name = "4F540301|62A44E99FE02F4244282C7F6F980A8CD|CZTR_Bridges_roads.grf";
	CHECK(RenewSetsOfNewWorlds(ini, AllHere).list);
	CHECK(std::next(list.items.begin(), 4)->name == "4F540301|62A44E99FE02F4244282C7F6F980A8CD|CZTR_Bridges_roads.grf");
}

TEST_CASE("New worlds - a list that has the newest releases already stays as it is")
{
	IniFile ini;
	IniGroup &list = WriteList(ini, "newgrf");
	REQUIRE(RenewSetsOfNewWorlds(ini, AllHere).list);
	const std::vector<std::string> newest = ReadList(list);
	ini.RemoveGroup("version");

	SECTION("all of them") {}
	SECTION("only some, because one was not there at the first start") { *std::next(list.items.begin(), 6) = IniItem("4D490106|DCF501B5E0A93BFC631025DBD9CFE346|CZTR_Stations_set.grf"); std::next(list.items.begin(), 6)->SetValue("0 0"); }

	RenewSetsOfNewWorlds(ini, AllHere);
	CHECK(ReadList(list) == newest);
}

TEST_CASE("New worlds - trains wait in them while there is no way, also for those who have played before, until they choose otherwise")
{
	const SettingDesc *setting = GetSettingFromName("pf.wait_in_station_without_way");
	REQUIRE(setting != nullptr);
	CHECK(setting->AsIntSetting()->GetDefaultValue() == 1);

	IniFile ini;
	IniItem &waits = ini.GetOrCreateGroup("pf").GetOrCreateItem("wait_in_station_without_way");
	waits.SetValue("false");
	CHECK(RenewDefaultsOfNewWorlds(ini));
	CHECK(waits.value == "true");

	/* Somebody does not want it. */
	waits.SetValue("false");
	CHECK_FALSE(RenewDefaultsOfNewWorlds(ini));
	CHECK(waits.value == "false");

	/* The marks of the sets and of the defaults do not stand in each other's way. */
	IniFile other;
	WriteList(other, "newgrf");
	CHECK(RenewSetsOfNewWorlds(other, AllHere).settings);
	CHECK(RenewDefaultsOfNewWorlds(other));
	CHECK_FALSE(RenewSetsOfNewWorlds(other, AllHere).settings);
	CHECK_FALSE(RenewDefaultsOfNewWorlds(other));
}

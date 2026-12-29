/*
 * This file is part of OpenTTD.
 * OpenTTD is free software; you can redistribute it and/or modify it under the terms of the GNU General Public License as published by the Free Software Foundation, version 2.
 * OpenTTD is distributed in the hope that it will be useful, but WITHOUT ANY WARRANTY; without even the implied warranty of MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.
 * See the GNU General Public License for more details. You should have received a copy of the GNU General Public License along with OpenTTD. If not, see <https://www.gnu.org/licenses/old-licenses/gpl-2.0>.
 */

/** @file purchase_window.cpp Tests for what the windows for buying vehicles tell and filter. */

#include "../stdafx.h"

#include "../3rdparty/catch2/catch.hpp"

#include "../company_func.h"
#include "../core/backup_type.hpp"
#include "../core/serialisation.hpp"
#include "../currency_func.h"
#include "../engine_base.h"
#include "../engine_cmd.h"
#include "../purchase_filter.h"
#include "../settings_type.h"
#include "../slider_func.h"

#include "../table/control_codes.h"

#include "../safeguards.h"

/* == What drives an engine == */

TEST_CASE("Purchase window - what drives an engine")
{
	struct Case {
		const char *name;
		EngineDriveFacts facts;
		std::optional<EngineDrive> expected;
	};
	using enum EngineClass;
	static const Case cases[] = {
		{"original steam", {Steam, Price::RunningTrainSteam, true, false, false}, EngineDrive::Steam},
		{"original diesel", {Diesel, Price::RunningTrainDiesel, true, false, false}, EngineDrive::Diesel},
		{"original electric", {Electric, Price::RunningTrainElectric, true, true, false}, EngineDrive::Electric},
		{"original monorail", {Monorail, Price::RunningTrainElectric, true, false, false}, EngineDrive::Electric},
		{"maglev without a price", {Maglev, Price::Invalid, true, false, false}, EngineDrive::Electric},
		{"275.0, whose set works its smoke out", {Steam, Price::RunningTrainSteam, true, false, false}, EngineDrive::Steam},
		{"754, without a class", {Steam, Price::RunningTrainDiesel, true, false, false}, EngineDrive::Diesel},
		{"742, a diesel that says maglev", {Maglev, Price::RunningTrainDiesel, true, false, false}, EngineDrive::Diesel},
		{"362, without a class", {Steam, Price::RunningTrainElectric, true, true, false}, EngineDrive::Electric},
		{"a carriage of an electric unit", {Steam, Price::RunningTrainElectric, false, true, false}, EngineDrive::Electric},
		{"M 120.4, a petrol car at the price of steam", {Steam, Price::RunningTrainSteam, true, false, true}, EngineDrive::Diesel},
		{"M 124.0, a steam car", {Steam, Price::RunningTrainSteam, true, false, false}, EngineDrive::Steam},
		{"Bfhpvee, a control car", {Steam, Price::RunningTrainDiesel, false, false, true}, std::nullopt},
		{"a set that tells nothing", {Steam, Price::Invalid, true, false, false}, std::nullopt},
		{"a set that gives the class and another price", {Diesel, Price::RunningTrainSteam, true, false, false}, EngineDrive::Diesel},
	};
	for (const Case &c : cases) {
		INFO(c.name);
		CHECK(GetEngineDrive(c.facts) == c.expected);
	}
}

/* == The texts of the sets == */

/** Write the codes of a text so that it can be read. */
static std::string Encode(std::string_view text)
{
	static const std::pair<std::string_view, char32_t> codes[] = {{"{PUSH}", SCC_PUSH_COLOUR}, {"{POP}", SCC_POP_COLOUR}, {"{GOLD}", SCC_GOLD}, {"{BLACK}", SCC_BLACK}, {"{DKGREEN}", SCC_DKGREEN}, {"{GREEN}", SCC_GREEN}, {"{}", '\n'}};
	std::string result{text};
	for (const auto &[name, code] : codes) {
		const auto [buffer, length] = EncodeUtf8(code);
		for (size_t pos = result.find(name); pos != std::string::npos; pos = result.find(name)) result.replace(pos, name.size(), std::string_view(buffer, length));
	}
	return result;
}

TEST_CASE("Purchase window - the short facts of a text")
{
	/* An engine with facts and a story. */
	CHECK(GetShortFacts(Encode("{PUSH}Purpose: {GOLD}Express trains{BLACK}{}Manufacturer: {GOLD}Škoda Plzeň{BLACK}{}Units built: {GOLD}82 units{DKGREEN}{}The first Class 362 locomotive was created in 1990.{}Class 162: not included.{POP}")) ==
			Encode("{BLACK}Purpose: {GOLD}Express trains{}{BLACK}Manufacturer: {GOLD}Škoda Plzeň{}{BLACK}Units built: {GOLD}82 units"));

	/* Facts go on after the story, be it green or black. */
	CHECK(GetShortFacts(Encode("{PUSH}Built: {GOLD}1985{DKGREEN}{}A long story.{BLACK}{}Model author: {GOLD}Ricar{POP}")) == Encode("{BLACK}Built: {GOLD}1985{}{BLACK}Model author: {GOLD}Ricar"));
	CHECK(GetShortFacts(Encode("{PUSH} Two prototype units were built in 1974 at Vagónka Studénka.{BLACK}{}Model author: {GOLD}Skura{POP}")) == Encode("{BLACK}Model author: {GOLD}Skura"));
	CHECK(GetShortFacts(Encode("{PUSH} Modern train consist intended for higher-category trains.{GREEN}Recommended consist: Ampz + Bbmpz {BLACK}{}Model author: {GOLD}Jiří Tovačovský{POP}")) == Encode("{BLACK}Model author: {GOLD}Jiří Tovačovský"));

	/* Nothing but a story. */
	CHECK(GetShortFacts(" These are series of open-plan passenger coaches from the Czech Railways fleet. All of these coaches were manufactured between 1986 and 1991 by the Moravian-Silesian company Vagónka Studénka.").empty());
	CHECK(GetShortFacts("").empty());
	CHECK(GetShortFacts(Encode("{PUSH}{BLACK}{}{POP}")).empty());

	/* A golden value may be long. */
	const std::string makers = "{BLACK}Výrobce: {GOLD}vagonky Dessau, Görlitz, Hannover, Uerdingen, Niesky, Busch Bautzen, Brmen, Linke Hoffman Breslau, Killing & Sohn Hagen, Ammendorf, Lüttgens, Mechernich, Oldenburg, Rastatt, Talbot Aachen, Werdau, Wismar, Goosens, Zwickau, Königshütte";
	CHECK(GetShortFacts(Encode(makers)) == Encode(makers));

	/* Sets without colours: the form decides. */
	CHECK(GetShortFacts(Encode("Use: Express{}Requires third rail.{}This engine was the pride of the railway for many years, until faster ones came.{}Livery")) == Encode("{BLACK}Use: Express{}{BLACK}Requires third rail.{}{BLACK}Livery"));
	CHECK(GetShortFacts("Note: " + std::string(200, 'x')).empty());
	CHECK(GetShortFacts("It was built in 1950. After that it ran for years: nobody knows why, but it certainly did, and it was loved.").empty());

	/* A value stands alone in a line of its own. */
	CHECK(GetShortFacts(Encode("{PUSH}Manufacturer: {GOLD}Siemens{}Pars Nova{POP}")) == Encode("{BLACK}Manufacturer: {GOLD}Siemens{}{GOLD}Pars Nova"));

	/* Who looks for a word finds what is told, not the words before it. */
	CHECK(GetValuesOfFacts(GetShortFacts(Encode("{PUSH}Purpose: {GOLD}Express trains{BLACK}{}Units built: {GOLD}82 units{DKGREEN}{}The first Class 362 locomotive was created in 1990.{POP}"))) == "Express trains\n82 units");
	CHECK(GetValuesOfFacts("").empty());
}

TEST_CASE("Purchase window - empty lines at the end of a text")
{
	CHECK(TrimEmptyLines(Encode("{PUSH}Built: {GOLD}31{DKGREEN}{}{POP}")) == Encode("{PUSH}Built: {GOLD}31"));
	CHECK(TrimEmptyLines("One{}\n\nTwo \n") == "One{}\n\nTwo");
	CHECK(TrimEmptyLines(Encode("{PUSH}{}{POP}")).empty());
	CHECK(TrimEmptyLines("").empty());
}

/* == The filter == */

TEST_CASE("Purchase window - a range")
{
	ValueRange range;
	CHECK_FALSE(range.IsActive());
	CHECK(range.Contains(std::nullopt));

	range.from = 40;
	CHECK(range.IsActive());
	CHECK_FALSE(range.Contains(39));
	CHECK(range.Contains(40));
	CHECK(range.Contains(NO_LIMIT)); // A wagon that goes as fast as its engine.
	CHECK_FALSE(range.Contains(std::nullopt)); // It has no such number.

	range.to = 60;
	CHECK(range.Contains(60));
	CHECK_FALSE(range.Contains(61));
	CHECK_FALSE(range.Contains(NO_LIMIT));
}

TEST_CASE("Purchase window - moving the ends of a range")
{
	static constexpr ValueLimits limits{18, 180};
	ValueRange range;
	SetRangeEnd(range, false, 50, limits);
	SetRangeEnd(range, true, 100, limits);
	CHECK(range == ValueRange{50, 100});

	/* They do not go past each other. */
	SetRangeEnd(range, false, 170, limits);
	CHECK(range == ValueRange{100, 100});
	SetRangeEnd(range, true, 20, limits);
	CHECK(range == ValueRange{100, 100});

	/* At the limits there is no range any more, so a faster vehicle that is invented later is seen. */
	SetRangeEnd(range, false, 18, limits);
	SetRangeEnd(range, true, 180, limits);
	CHECK_FALSE(range.IsActive());
	SetRangeEnd(range, true, 5000, limits);
	CHECK_FALSE(range.IsActive());

	/* A number that is typed can lie past the limits. */
	SetRangeEnd(range, false, 5000, limits);
	CHECK(range == ValueRange{180, {}});
	SetRangeEnd(range, false, 3, limits);
	SetRangeEnd(range, true, 3, limits);
	CHECK(range == ValueRange{{}, 18});
}

TEST_CASE("Purchase window - round numbers between two limits")
{
	for (const ValueLimits &limits : {ValueLimits{0, 9655}, ValueLimits{1839, 2015}, ValueLimits{2314, 412345678}, ValueLimits{0, 1}, ValueLimits{7, 7}, ValueLimits{-5, 90}}) {
		INFO(limits.from << " to " << limits.to);
		CHECK(GetValueAtPosition(0, limits) == limits.from);
		CHECK(GetValueAtPosition(1, limits) == limits.to);
		int64_t last = limits.from;
		size_t values = 1;
		for (int i = 0; i <= 1000; i++) {
			const int64_t value = GetValueAtPosition(i / 1000.0, limits);
			CHECK(value >= last);
			CHECK(value <= limits.to);
			if (value != last) values++;
			last = value;
			const double position = GetPositionInLimits(value, limits);
			CHECK((position >= 0 && position <= 1));
			if (limits.to > limits.from) CHECK(std::abs(position - i / 1000.0) <= std::max(0.0255, 0.51 / (limits.to - limits.from)));
		}
		CHECK(values <= 53);
	}
	CHECK(GetValueAtPosition(0.204, {0, 230}) == 45);
	CHECK(GetValueAtPosition(0.5, {2314, 412345678}) == 210000000);
}

TEST_CASE("Slider for a range - its handles")
{
	const Rect r{100, 0, 399, 20};
	for (int i = 0; i <= 20; i++) CHECK(std::abs(GetRangeSliderPosition(r, 100 + i * 15) - i / 20.0) < 0.03);
	CHECK(GetRangeSliderPosition(r, -500) == 0);
	CHECK(GetRangeSliderPosition(r, 5000) == 1);

	CHECK(GetRangeSliderHandle(r, 120, {0, 1}) == RangeSliderHandle::From);
	CHECK(GetRangeSliderHandle(r, 390, {0, 1}) == RangeSliderHandle::To);
	/* Both at the same place: the one that can be moved to that side. */
	CHECK(GetRangeSliderHandle(r, 200, {0.5, 0.5}) == RangeSliderHandle::From);
	CHECK(GetRangeSliderHandle(r, 300, {0.5, 0.5}) == RangeSliderHandle::To);
	CHECK(GetRangeSliderHandle(r, 399, {1, 1}) == RangeSliderHandle::From);
	CHECK(GetRangeSliderHandle(r, 100, {0, 0}) == RangeSliderHandle::To);
}

TEST_CASE("Purchase window - a filter when the units or the settings change")
{
	AutoRestoreBackup weight{GetGameSettings().locale.units_weight, uint8_t{1}};
	AutoRestoreBackup model{_settings_game.vehicle.roadveh_acceleration_model, AccelerationModel::Realistic};

	PurchaseFilter filter;
	CHECK_FALSE(filter.HasOtherUnits(VehicleType::Road));
	CHECK_FALSE(filter.Refresh(VehicleType::Road, PurchaseList::All));
	filter[EngineValue::Power] = {100, 500};
	filter[EngineValue::Cost] = {1000, {}};
	CHECK_FALSE(filter.Refresh(VehicleType::Road, PurchaseList::All));
	CHECK(filter[EngineValue::Power].IsActive());

	/* A number that the vehicles do not have any more has no row in the window, so nobody could take its limits away. */
	_settings_game.vehicle.roadveh_acceleration_model = AccelerationModel::Original;
	CHECK_FALSE(filter.Refresh(VehicleType::Road, PurchaseList::All));
	CHECK_FALSE(filter[EngineValue::Power].IsActive());
	CHECK(filter[EngineValue::Cost].IsActive());

	GetGameSettings().locale.units_weight = 2;
	CHECK(filter.HasOtherUnits(VehicleType::Road));
	CHECK(filter.Refresh(VehicleType::Road, PurchaseList::All));
	CHECK_FALSE(filter.IsActive());
	CHECK_FALSE(filter.HasOtherUnits(VehicleType::Road));

	/* The player's own currency stays the same one when it gets another rate. */
	AutoRestoreBackup currency{GetGameSettings().locale.currency, Currency::Custom};
	AutoRestoreBackup rate{GetCustomCurrency().rate, uint16_t{2}};
	CHECK(filter.Refresh(VehicleType::Road, PurchaseList::All));
	filter[EngineValue::Cost] = {1000, {}};
	GetCustomCurrency().rate = 3;
	CHECK(filter.HasOtherUnits(VehicleType::Road));
	CHECK(filter.Refresh(VehicleType::Road, PurchaseList::All));
	CHECK_FALSE(filter.IsActive());
}

TEST_CASE("Purchase window - filters are forgotten with the world")
{
	GetLastPurchaseFilter(VehicleType::Train, PurchaseList::Wagons)[EngineValue::Speed].from = 100;
	GetLastPurchaseFilter(VehicleType::Ship, PurchaseList::All).cargo = CargoType{2};
	CHECK(GetLastPurchaseFilter(VehicleType::Train, PurchaseList::Wagons).IsActive());
	CHECK_FALSE(GetLastPurchaseFilter(VehicleType::Train, PurchaseList::Engines).IsActive());
	CHECK_FALSE(GetLastPurchaseFilter(VehicleType::Aircraft, PurchaseList::All).IsActive());
	ForgetPurchaseFilters();
	CHECK_FALSE(GetLastPurchaseFilter(VehicleType::Train, PurchaseList::Wagons).IsActive());
	CHECK_FALSE(GetLastPurchaseFilter(VehicleType::Ship, PurchaseList::All).IsActive());
}

TEST_CASE("Purchase window - what stands in a list, and what is counted")
{
	_engine_pool.CleanPool();
	AutoRestoreBackup local_company(_local_company, CompanyID{1});
	AutoRestoreBackup type_of_model{_settings_game.vehicle.roadveh_acceleration_model, AccelerationModel::Realistic};
	Engine *seen = Engine::Create(VehicleType::Ship, 0);
	Engine *hidden = Engine::Create(VehicleType::Ship, 1);
	Engine *other_name = Engine::Create(VehicleType::Ship, 2);
	hidden->company_hidden.Set(CompanyID{1});

	PurchaseFilterColumn column;
	auto fill = [&](bool show_hidden) {
		column.Clear();
		std::vector<EngineID> list;
		for (const Engine *e : {seen, hidden, other_name}) {
			if (column.Add(e, show_hidden, [&]() { return e != other_name; })) list.push_back(e->index);
		}
		return list;
	};

	CHECK(fill(false) == std::vector{seen->index});
	CHECK(column.candidates.size() == 3); // The limits of the numbers are those of all of them.
	CHECK(column.found == std::vector{seen->index, hidden->index}); // Hidden ones can be shown again.
	CHECK(column.total == 2);
	CHECK(column.shown == 1);

	CHECK(fill(true) == std::vector{seen->index, hidden->index});
	CHECK(column.total == 3);
	CHECK(column.shown == 2);
	_engine_pool.CleanPool();
}

/* == Hiding many vehicles at once == */

TEST_CASE("Hiding many vehicles - the command keeps its list")
{
	SetVehiclesVisibilityCmdData data;
	data.hide = true;
	for (uint16_t i = 0; i < SetVehiclesVisibilityCmdData::MAX_ENGINES; i++) data.engines.push_back(EngineID(i * 3));

	std::vector<uint8_t> bytes;
	data.SerialisePayload(BufferSerialisationRef(bytes));
	DeserialisationBuffer buffer(bytes.data(), bytes.size());
	SetVehiclesVisibilityCmdData received;
	REQUIRE(received.Deserialise(buffer, {}));
	CHECK(received.hide);
	CHECK(received.engines == data.engines);

	/* A list that says it is longer than it is, and one that is too long. */
	bytes.resize(bytes.size() - 1);
	DeserialisationBuffer cut(bytes.data(), bytes.size());
	CHECK_FALSE(received.Deserialise(cut, {}));
	data.engines.push_back(EngineID(1));
	bytes.clear();
	data.SerialisePayload(BufferSerialisationRef(bytes));
	DeserialisationBuffer longer(bytes.data(), bytes.size());
	CHECK_FALSE(received.Deserialise(longer, {}));
}

TEST_CASE("Hiding many vehicles - what the server does not accept")
{
	_engine_pool.CleanPool();
	AutoRestoreBackup company_backup(_current_company, CompanyID{1});
	Engine *own = Engine::Create(VehicleType::Ship, 0);
	Engine *foreign = Engine::Create(VehicleType::Ship, 1);
	for (Engine *e : {own, foreign}) e->flags.Set(EngineFlag::Available);
	own->company_avail.Set(CompanyID{1});
	own->info.climates = foreign->info.climates = LandscapeTypes{LandscapeType::Temperate, LandscapeType::Arctic, LandscapeType::Tropic, LandscapeType::Toyland};

	auto run = [](bool hide, std::vector<EngineID> engines) {
		SetVehiclesVisibilityCmdData data;
		data.hide = hide;
		data.engines = std::move(engines);
		return CmdSetVehiclesVisibility(DoCommandFlag::Execute, data).Succeeded();
	};

	CHECK_FALSE(run(true, {}));
	CHECK_FALSE(run(true, {own->index, EngineID(5000)})); // There is no such vehicle, so nothing is done.
	CHECK_FALSE(own->IsHidden(CompanyID{1}));
	CHECK_FALSE(run(true, std::vector<EngineID>(SetVehiclesVisibilityCmdData::MAX_ENGINES + 1, own->index)));

	/* What this company cannot buy stays as it is. The others are hidden, for this company alone. */
	CHECK(run(true, {foreign->index, own->index}));
	CHECK(own->IsHidden(CompanyID{1}));
	CHECK_FALSE(own->IsHidden(CompanyID{0}));
	CHECK_FALSE(foreign->IsHidden(CompanyID{1}));
	CHECK(run(false, {own->index}));
	CHECK_FALSE(own->IsHidden(CompanyID{1}));

	_current_company = OWNER_DEITY;
	CHECK_FALSE(run(true, {own->index}));
	_engine_pool.CleanPool();
}

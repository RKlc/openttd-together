/*
 * This file is part of OpenTTD.
 * OpenTTD is free software; you can redistribute it and/or modify it under the terms of the GNU General Public License as published by the Free Software Foundation, version 2.
 * OpenTTD is distributed in the hope that it will be useful, but WITHOUT ANY WARRANTY; without even the implied warranty of MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.
 * See the GNU General Public License for more details. You should have received a copy of the GNU General Public License along with OpenTTD. If not, see <https://www.gnu.org/licenses/old-licenses/gpl-2.0>.
 */

/** @file purchase_filter.cpp The filter of a list of vehicles for sale. */

#include "stdafx.h"
#include "purchase_filter.h"

#include "cargotype.h"
#include "currency_func.h"
#include "date_func.h"
#include "engine_base.h"
#include "settings_type.h"
#include "strings_func.h"
#include "unit_conversion.h"

#include "table/strings.h"

#include <cmath>

#include "safeguards.h"

bool CargoAndEngineFilter(const Engine *e, CargoType cargo_type); // build_vehicle_gui.cpp

/** The filters that were used last, for the next window. They belong to the world that is played. */
struct LastPurchaseFilters {
	std::array<PurchaseFilter, to_underlying(VehicleType::CompanyEnd)> all{}; ///< Those of the windows with one list.
	PurchaseFilter engines{}; ///< That of the engines beside the wagons.
	PurchaseFilter wagons{};  ///< That of the wagons.
};
static LastPurchaseFilters _last_purchase_filters;

/**
 * Get the filter that a list had last.
 * @param type The type of its vehicles.
 * @param list Which list it is.
 * @return The filter.
 */
PurchaseFilter &GetLastPurchaseFilter(VehicleType type, PurchaseList list)
{
	switch (list) {
		case PurchaseList::Engines: return _last_purchase_filters.engines;
		case PurchaseList::Wagons: return _last_purchase_filters.wagons;
		default: return _last_purchase_filters.all[to_underlying(type)];
	}
}

/** Forget all filters, for another world is played now. */
void ForgetPurchaseFilters()
{
	_last_purchase_filters = {};
}

/**
 * Does a value lie within the range?
 * @param value The value, or nothing if the vehicle has none.
 * @return Whether it does. Without a value a vehicle is only shown if there is no range. No limit is more than any value.
 */
bool ValueRange::Contains(std::optional<int64_t> value) const
{
	if (!this->IsActive()) return true;
	return value.has_value() && *value >= this->from.value_or(*value) && *value <= this->to.value_or(*value);
}

/** Does the filter leave anything out? */
bool PurchaseFilter::IsActive() const
{
	return this->cargo != CargoFilterCriteria::CF_ANY || this->drives.Any() || std::ranges::any_of(this->ranges, &ValueRange::IsActive);
}

/**
 * Is a vehicle shown?
 * @param e The vehicle.
 * @param capacities How much the vehicles carry.
 * @return \c true if it is.
 */
bool PurchaseFilter::Matches(const Engine *e, const GUIEngineListSortCache &capacities) const
{
	if (!CargoAndEngineFilter(e, this->cargo)) return false;
	if (this->drives.Any()) {
		const std::optional<EngineDrive> drive = GetEngineDrive(e);
		if (!drive.has_value() || !this->drives.Test(*drive)) return false;
	}
	for (EngineValue value : EnumRange(EngineValue::End)) {
		const ValueRange &range = (*this)[value];
		if (range.IsActive() && !range.Contains(GetEngineValue(e, value, capacities))) return false;
	}
	return true;
}

/**
 * Get the units and the currency of the player as one number, with the rate of the currency: that of the player's own can be changed.
 * @param type The type of the vehicles.
 * @return The number. It is never 0.
 */
static uint64_t GetUnits(VehicleType type)
{
	const LocaleSettings &locale = GetGameSettings().locale;
	return uint64_t{GetCurrency().rate} << 32 | 1U << 31 | to_underlying(locale.currency) << 16 | GetVelocityUnitCode(type) << 12 | locale.units_power << 8 | locale.units_weight << 4 | locale.units_force;
}

/**
 * Has the player changed the units or the currency since the filter was made?
 * @param type The type of the vehicles.
 * @return Whether it is so. The list has to be made anew then.
 */
bool PurchaseFilter::HasOtherUnits(VehicleType type) const
{
	return this->units != 0 && this->units != GetUnits(type);
}

/**
 * Take out of the filter what does not mean the same any more: a cargo that is not there, a number that these vehicles do not have with the current settings, and all numbers if the units have
 * changed since.
 * @param type The type of the vehicles.
 * @param list Which list it is.
 * @return Whether the units have changed.
 */
bool PurchaseFilter::Refresh(VehicleType type, PurchaseList list)
{
	if (this->cargo < NUM_CARGO && !_standard_cargo_mask.Test(this->cargo)) this->cargo = CargoFilterCriteria::CF_ANY;

	const bool other_units = this->HasOtherUnits(type);
	if (other_units) this->ranges = {};
	this->units = GetUnits(type);
	for (EngineValue value : EnumRange(EngineValue::End)) {
		if (!HasEngineValue(value, type, list)) (*this)[value] = {};
	}
	return other_units;
}

/** Forget what stands in the list. */
void PurchaseFilterColumn::Clear()
{
	this->candidates.clear();
	this->found.clear();
	this->total = 0;
	this->shown = 0;
}

/**
 * Get everything ready for the list to be made anew.
 * @param type The type of the vehicles.
 * @param parent The window for buying that the list is in, or \c nullptr if nothing is bought there.
 */
void PurchaseFilterColumn::Start(VehicleType type, const BuildVehicleWindowBase *parent)
{
	this->Clear();
	if (this->filter.Refresh(type, this->list)) this->ForgetLimits();
	this->capacities.UpdateCargoFilter(parent, this->filter.cargo);
}

/**
 * Get the text of the button that opens the filter.
 * @return The text. While the filter is on, it says how many of all vehicles are shown.
 */
std::string PurchaseFilterColumn::GetButtonText() const
{
	return this->filter.IsActive() ? GetString(STR_PURCHASE_FILTER_BUTTON_ACTIVE, this->shown, this->total) : GetString(STR_PURCHASE_FILTER_BUTTON);
}

/**
 * Get the least and the greatest number that any vehicle of the list has.
 * @param value Which number.
 * @return Both, or \c std::nullopt if no vehicle has such a number.
 */
std::optional<ValueLimits> PurchaseFilterColumn::GetLimits(EngineValue value) const
{
	if (!this->limits.has_value()) {
		this->limits.emplace();
		for (EngineID engine : this->candidates) {
			const Engine *e = Engine::GetIfValid(engine);
			if (e == nullptr) continue;
			for (EngineValue v : EnumRange(EngineValue::End)) {
				if (!HasEngineValue(v, e->type, this->list)) continue;
				const std::optional<int64_t> number = GetEngineValue(e, v, this->capacities);
				if (!number.has_value() || *number == NO_LIMIT) continue;
				std::optional<ValueLimits> &found = (*this->limits)[to_underlying(v)];
				if (!found.has_value()) found = {*number, *number};
				found->from = std::min(found->from, *number);
				found->to = std::max(found->to, *number);
			}
		}
	}
	return (*this->limits)[to_underlying(value)];
}

/**
 * Do the vehicles of a list have a certain number at all? It is so if the window tells it for one of them.
 * @param value Which number.
 * @param type The type of the vehicles.
 * @param list Which list it is.
 * @return Whether they do.
 */
bool HasEngineValue(EngineValue value, VehicleType type, PurchaseList list)
{
	const bool wagons = list == PurchaseList::Wagons;
	switch (value) {
		case EngineValue::Cost:
		case EngineValue::RunningCost:
		case EngineValue::Designed:
			return true;

		case EngineValue::Capacity:
			return list != PurchaseList::Engines;

		case EngineValue::Speed:
			return !wagons || _settings_game.vehicle.wagon_speed_limits;

		case EngineValue::Life:
		case EngineValue::Reliability:
			return !wagons;

		case EngineValue::Weight:
			return type == VehicleType::Train || (type == VehicleType::Road && _settings_game.vehicle.roadveh_acceleration_model != AccelerationModel::Original);

		case EngineValue::Power:
			return (type == VehicleType::Train && !wagons) || (type == VehicleType::Road && _settings_game.vehicle.roadveh_acceleration_model != AccelerationModel::Original);

		case EngineValue::TractiveEffort:
			return (type == VehicleType::Train && !wagons && _settings_game.vehicle.train_acceleration_model != AccelerationModel::Original) ||
					(type == VehicleType::Road && _settings_game.vehicle.roadveh_acceleration_model != AccelerationModel::Original);

		case EngineValue::Range:
			return type == VehicleType::Aircraft;

		default: NOT_REACHED();
	}
}

/**
 * Get a number of a vehicle.
 * @param e The vehicle.
 * @param value Which number.
 * @param capacities How much the vehicles carry.
 * @return The number as the player reads it, #NO_LIMIT, or \c std::nullopt if the vehicle has no such number.
 */
std::optional<int64_t> GetEngineValue(const Engine *e, EngineValue value, const GUIEngineListSortCache &capacities)
{
	const bool wagon = e->type == VehicleType::Train && e->VehInfo<RailVehicleInfo>().railveh_type == RailVehicleType::Wagon;
	if (!HasEngineValue(value, e->type, wagon ? PurchaseList::Wagons : PurchaseList::All)) return std::nullopt;

	switch (value) {
		case EngineValue::Capacity: {
			if (e->type != VehicleType::Aircraft) return capacities.GetArticulatedCapacity(e->index);
			uint16_t mail;
			const uint passengers = e->GetDisplayDefaultCapacity(&mail);
			return passengers + mail;
		}

		case EngineValue::Speed: {
			uint speed = e->GetDisplayMaxSpeed();
			if (wagon && speed == 0) return NO_LIMIT;
			if (e->type == VehicleType::Ship) {
				const ShipVehicleInfo &info = e->VehInfo<ShipVehicleInfo>();
				speed = std::max(info.ApplyWaterClassSpeedFrac(speed, true), info.ApplyWaterClassSpeedFrac(speed, false));
			}
			return ConvertKmhishSpeedToIntegerDisplaySpeed(speed, e->type);
		}

		case EngineValue::Power: return ConvertPowerToDisplayPower(e->GetPower());
		case EngineValue::Cost: return static_cast<int64_t>(e->GetCost() * GetCurrency().rate);
		case EngineValue::RunningCost: return static_cast<int64_t>(e->GetDisplayRunningCost() * GetCurrency().rate);
		case EngineValue::TractiveEffort: return ConvertForceToDisplayForce(e->GetDisplayMaxTractiveEffort());
		case EngineValue::Weight: return ConvertWeightToDisplayWeight(e->GetDisplayWeight());
		case EngineValue::Designed: return CalTime::ConvertDateToYMD(e->intro_date).year.base();
		case EngineValue::Life: return DateDeltaToYearDelta(e->GetLifeLengthInDays()).base();
		case EngineValue::Reliability: return ToPercent16(e->reliability);
		case EngineValue::Range:
			if (const uint16_t range = e->GetRange(); range != 0) return range;
			return NO_LIMIT;

		default: NOT_REACHED();
	}
}

/**
 * Get where a value lies between two limits.
 * @param value The value.
 * @param limits The limits.
 * @return The position from 0 to 1.
 */
double GetPositionInLimits(int64_t value, const ValueLimits &limits)
{
	if (limits.to <= limits.from) return 0;
	return std::clamp(static_cast<double>(value - limits.from) / static_cast<double>(limits.to - limits.from), 0.0, 1.0);
}

/**
 * Get the value at a position between two limits.
 * @param position The position from 0 to 1.
 * @param limits The limits.
 * @return A round number near the position, or one of the limits.
 */
int64_t GetValueAtPosition(double position, const ValueLimits &limits)
{
	if (position <= 0 || limits.to <= limits.from) return limits.from;
	if (position >= 1) return limits.to;

	/* About fifty steps from one end to the other, each of 1, 2 or 5 with as many zeros as it takes. */
	const int64_t least = (limits.to - limits.from + 49) / 50;
	int64_t step = 1;
	for (int i = 0; step < least; i++) step = i % 3 == 1 ? step / 2 * 5 : step * 2;

	const double raw = limits.from + position * (limits.to - limits.from);
	return Clamp<int64_t>(std::llround(raw / step) * step, limits.from, limits.to);
}

/**
 * Give an end of a range a new value.
 * @param range The range.
 * @param upper Whether it is the upper end.
 * @param value The value. The end does not go past the other one or past a limit, and at the limit it is no end any more.
 * @param limits The least and the greatest value that there are.
 */
void SetRangeEnd(ValueRange &range, bool upper, int64_t value, const ValueLimits &limits)
{
	value = std::clamp(value, limits.from, limits.to);
	if (upper) {
		if (range.from.has_value()) value = std::max(value, *range.from);
		range.to = value < limits.to ? std::optional(value) : std::nullopt;
	} else {
		if (range.to.has_value()) value = std::min(value, *range.to);
		range.from = value > limits.from ? std::optional(value) : std::nullopt;
	}
}

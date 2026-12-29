/*
 * This file is part of OpenTTD.
 * OpenTTD is free software; you can redistribute it and/or modify it under the terms of the GNU General Public License as published by the Free Software Foundation, version 2.
 * OpenTTD is distributed in the hope that it will be useful, but WITHOUT ANY WARRANTY; without even the implied warranty of MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.
 * See the GNU General Public License for more details. You should have received a copy of the GNU General Public License along with OpenTTD. If not, see <https://www.gnu.org/licenses/old-licenses/gpl-2.0>.
 */

/** @file purchase_filter.h The filter of a list of vehicles for sale. */

#ifndef PURCHASE_FILTER_H
#define PURCHASE_FILTER_H

#include "cargo_type.h"
#include "company_func.h"
#include "dropdown_type.h"
#include "engine_base.h"
#include "engine_gui.h"
#include "purchase_info.h"

#include <array>
#include <limits>

/** Everything about a vehicle that is a number, in the order of the window. */
enum class EngineValue : uint8_t {
	Capacity,       ///< How much it carries.
	Speed,          ///< Its speed.
	Power,          ///< Its power.
	Cost,           ///< What it costs.
	RunningCost,    ///< What it costs in a year.
	TractiveEffort, ///< How strongly it pulls.
	Weight,         ///< Its weight.
	Designed,       ///< The year when it was designed.
	Life,           ///< How many years it lasts.
	Reliability,    ///< How reliable it is, in percent.
	Range,          ///< How far it flies.
	End,            ///< End marker.
};

/** All numbers are those that the player reads: in the units and in the currency of the player. */
static constexpr int64_t NO_LIMIT = std::numeric_limits<int64_t>::max(); ///< The speed of a wagon that may be drawn as fast as one likes.

/** The least and the greatest value. */
struct ValueLimits {
	int64_t from; ///< The least one.
	int64_t to;   ///< The greatest one.

	bool operator==(const ValueLimits &) const = default;
};

/** What a value has to lie between. */
struct ValueRange {
	std::optional<int64_t> from{}; ///< The least that is shown, or nothing if there is no such limit.
	std::optional<int64_t> to{};   ///< The most that is shown, or nothing if there is no such limit.

	bool IsActive() const { return this->from.has_value() || this->to.has_value(); }
	bool Contains(std::optional<int64_t> value) const;
	bool operator==(const ValueRange &) const = default;
};

/** Which list a filter is for. */
enum class PurchaseList : uint8_t {
	All,     ///< All vehicles of a type.
	Engines, ///< The engines, beside the wagons.
	Wagons,  ///< The wagons.
};

/** What a list of vehicles for sale shows. */
struct PurchaseFilter {
	CargoType cargo = CargoFilterCriteria::CF_ANY; ///< What they are for.
	EngineDrives drives{};                         ///< What drives them, or none if that does not matter.
	std::array<ValueRange, to_underlying(EngineValue::End)> ranges{}; ///< What their numbers have to lie between.
	uint64_t units = 0;                            ///< The units that the ranges were made in.

	ValueRange &operator[](EngineValue value) { return this->ranges[to_underlying(value)]; }
	const ValueRange &operator[](EngineValue value) const { return this->ranges[to_underlying(value)]; }

	bool IsActive() const;
	bool Matches(const Engine *e, const GUIEngineListSortCache &capacities) const;
	bool HasOtherUnits(VehicleType type) const;
	bool Refresh(VehicleType type, PurchaseList list);
};

/** A list of vehicles for sale, and what its filter does. */
struct PurchaseFilterColumn {
	PurchaseList list = PurchaseList::All; ///< Which list it is.
	PurchaseFilter filter{};               ///< The filter.
	std::vector<EngineID> candidates{};    ///< All vehicles that there are for this list, hidden ones too.
	std::vector<EngineID> found{};         ///< Those of them that are found by the filter and by the text that is looked for, hidden ones too.
	uint total = 0;                        ///< How many would be shown without the filter and without that text.
	uint shown = 0;                        ///< How many are shown.
	GUIEngineListSortCache capacities{};   ///< How much the vehicles carry.

	void Clear();
	void Start(VehicleType type, const struct BuildVehicleWindowBase *parent);
	std::string GetButtonText() const;
	std::optional<ValueLimits> GetLimits(EngineValue value) const;

	/**
	 * Decide on a vehicle that could stand in the list, and count it.
	 * @param e The vehicle.
	 * @param show_hidden Whether hidden vehicles are shown.
	 * @param is_searched Whether its name has the text that is looked for.
	 * @return \c true if it is shown.
	 */
	template <typename F>
	bool Add(const Engine *e, bool show_hidden, F &&is_searched)
	{
		const bool hidden = !show_hidden && e->IsVariantHidden(_local_company);
		this->candidates.push_back(e->index);
		if (!hidden) this->total++;
		if (!this->filter.Matches(e, this->capacities) || !is_searched()) return false;
		this->found.push_back(e->index);
		if (hidden) return false;
		this->shown++;
		return true;
	}

	/** Something about the vehicles has changed, or they are bought for another cargo. */
	void ForgetLimits()
	{
		this->limits.reset();
		this->capacities.capacities.clear();
	}

private:
	mutable std::optional<std::array<std::optional<ValueLimits>, to_underlying(EngineValue::End)>> limits{}; ///< The least and the greatest numbers of all candidates, once they were asked for.
};

/** A window with lists of vehicles for sale, as the window with the filter sees it. */
struct PurchaseFilterOwner {
	virtual ~PurchaseFilterOwner() = default;

	virtual VehicleType GetFilterVehicleType() const = 0;
	virtual PurchaseFilterColumn &GetFilterColumn(PurchaseList list) = 0;
	virtual void ApplyFilter(PurchaseList list) = 0;
};

bool HasEngineValue(EngineValue value, VehicleType type, PurchaseList list);
std::optional<int64_t> GetEngineValue(const Engine *e, EngineValue value, const GUIEngineListSortCache &capacities);

double GetPositionInLimits(int64_t value, const ValueLimits &limits);
int64_t GetValueAtPosition(double position, const ValueLimits &limits);
void SetRangeEnd(ValueRange &range, bool upper, int64_t value, const ValueLimits &limits);

PurchaseFilter &GetLastPurchaseFilter(VehicleType type, PurchaseList list);
void ForgetPurchaseFilters();

StringID GetFilterCargoName(CargoType cargo);
DropDownList GetFilterCargoList(VehicleType type, PurchaseList list);
Dimension GetFilterButtonSize(const Dimension &padding);
void UpdateFilterButton(class NWidgetCore &button, const PurchaseFilterColumn &column);
void TogglePurchaseFilterWindow(Window *parent, PurchaseFilterOwner &owner, PurchaseList list);
void UpdatePurchaseFilterWindows(const Window *parent);

#endif /* PURCHASE_FILTER_H */

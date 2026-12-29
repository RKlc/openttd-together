/*
 * This file is part of OpenTTD.
 * OpenTTD is free software; you can redistribute it and/or modify it under the terms of the GNU General Public License as published by the Free Software Foundation, version 2.
 * OpenTTD is distributed in the hope that it will be useful, but WITHOUT ANY WARRANTY; without even the implied warranty of MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.
 * See the GNU General Public License for more details. You should have received a copy of the GNU General Public License along with OpenTTD. If not, see <https://www.gnu.org/licenses/old-licenses/gpl-2.0>.
 */

/** @file purchase_filter_gui.cpp The window with the filter of a list of vehicles for sale. */

#include "stdafx.h"
#include "purchase_filter.h"

#include "cargotype.h"
#include "command_func.h"
#include "company_base.h"
#include "company_func.h"
#include "core/string_consumer.hpp"
#include "currency_func.h"
#include "dropdown_func.h"
#include "engine_base.h"
#include "engine_cmd.h"
#include "light_look.h"
#include "settings_type.h"
#include "slider_func.h"
#include "strings_func.h"
#include "textbuf_gui.h"
#include "toolbar_icons.h"
#include "window_func.h"
#include "window_gui.h"
#include "window_place.h"
#include "zoom_func.h"

#include "widgets/purchase_filter_widget.h"

#include "table/strings.h"

#include "safeguards.h"

/**
 * Make a row for each number: its name, the least value, the slider, the greatest value and the unit. The window shows those that its vehicles have.
 * @return The rows.
 */
static std::unique_ptr<NWidgetBase> MakeRangeRows()
{
	auto rows = std::make_unique<NWidgetVertical>();
	for (EngineValue value : EnumRange(EngineValue::End)) {
		const WidgetID i = to_underlying(value);
		const NWidgetPart parts[] = {
			NWidget(NWID_SELECTION, Colours::Invalid, WID_PF_ROW_SEL + i),
				NWidget(NWID_HORIZONTAL), SetPIP(0, WidgetDimensions::unscaled.hsep_wide, 0),
					NWidget(WWT_TEXT, Colours::Invalid, WID_PF_LABEL + i), SetFill(0, 1), SetTextStyle(TextColour::Black), SetStringTip(STR_PURCHASE_FILTER_CAPACITY + i),
					NWidget(WWT_EMPTY, Colours::Grey, WID_PF_FROM + i), SetToolTip(STR_PURCHASE_FILTER_FROM_TOOLTIP),
					NWidget(WWT_EMPTY, Colours::Grey, WID_PF_SLIDER + i), SetMinimalSize(130, 0), SetFill(1, 1), SetToolTip(STR_PURCHASE_FILTER_SLIDER_TOOLTIP),
					NWidget(WWT_EMPTY, Colours::Grey, WID_PF_TO + i), SetToolTip(STR_PURCHASE_FILTER_TO_TOOLTIP),
					NWidget(WWT_TEXT, Colours::Invalid, WID_PF_UNIT + i), SetFill(0, 1), SetTextStyle(TextColour::Grey),
				EndContainer(),
			EndContainer(),
		};
		rows->Add(MakeNWidgets(parts, nullptr));
	}
	return rows;
}

static constexpr std::initializer_list<NWidgetPart> _nested_purchase_filter_widgets = {
	NWidget(NWID_HORIZONTAL),
		NWidget(WWT_CLOSEBOX, Colours::Grey),
		NWidget(WWT_CAPTION, Colours::Grey, WID_PF_CAPTION), SetTextStyle(TextColour::White),
	EndContainer(),
	NWidget(WWT_PANEL, Colours::Grey),
		NWidget(NWID_VERTICAL), SetPIP(0, WidgetDimensions::unscaled.vsep_normal, 0), SetPadding(WidgetDimensions::unscaled.framerect),
			NWidget(NWID_SELECTION, Colours::Invalid, WID_PF_DRIVE_SEL),
				NWidget(NWID_HORIZONTAL), SetPIP(0, WidgetDimensions::unscaled.hsep_wide, 0),
					NWidget(WWT_TEXT, Colours::Invalid, WID_PF_DRIVE_LABEL), SetFill(0, 1), SetTextStyle(TextColour::Black), SetStringTip(STR_PURCHASE_FILTER_ENGINE),
					NWidget(NWID_HORIZONTAL, NWidContainerFlag::EqualSize),
						NWidget(WWT_TEXTBTN, Colours::Orange, WID_PF_DRIVE_FIRST), SetFill(1, 0), SetToolTip(STR_PURCHASE_FILTER_DRIVE_TOOLTIP),
						NWidget(WWT_TEXTBTN, Colours::Orange, WID_PF_DRIVE_FIRST + 1), SetFill(1, 0), SetToolTip(STR_PURCHASE_FILTER_DRIVE_TOOLTIP),
						NWidget(WWT_TEXTBTN, Colours::Orange, WID_PF_DRIVE_LAST), SetFill(1, 0), SetToolTip(STR_PURCHASE_FILTER_DRIVE_TOOLTIP),
					EndContainer(),
				EndContainer(),
			EndContainer(),
			NWidget(NWID_HORIZONTAL), SetPIP(0, WidgetDimensions::unscaled.hsep_wide, 0),
				NWidget(WWT_TEXT, Colours::Invalid, WID_PF_CARGO_LABEL), SetFill(0, 1), SetTextStyle(TextColour::Black), SetStringTip(STR_PURCHASE_FILTER_CARGO),
				NWidget(WWT_DROPDOWN, Colours::Grey, WID_PF_CARGO), SetFill(1, 0), SetToolTip(STR_PURCHASE_FILTER_CARGO_TOOLTIP),
			EndContainer(),
			NWidgetFunction(MakeRangeRows),
			NWidget(NWID_HORIZONTAL), SetPIP(0, 0, 0), SetPadding(WidgetDimensions::unscaled.vsep_normal, 0, 0, 0),
				NWidget(WWT_TEXT, Colours::Invalid, WID_PF_SHOWN), SetFill(1, 1),
				NWidget(WWT_PUSHTXTBTN, Colours::Grey, WID_PF_CLEAR), SetMinimalSize(56, 0), SetStringTip(STR_PURCHASE_FILTER_CLEAR, STR_PURCHASE_FILTER_CLEAR_TOOLTIP),
				NWidget(WWT_PUSHTXTBTN, Colours::Grey, WID_PF_HIDE), SetToolTip(STR_PURCHASE_FILTER_HIDE_TOOLTIP),
				NWidget(WWT_PUSHTXTBTN, Colours::Grey, WID_PF_OK), SetMinimalSize(56, 0), SetStringTip(STR_BUTTON_OK, STR_PURCHASE_FILTER_OK_TOOLTIP),
			EndContainer(),
		EndContainer(),
	EndContainer(),
};

static WindowDesc _purchase_filter_desc(__FILE__, __LINE__,
	WindowPosition::Automatic, nullptr, 0, 0,
	WindowClass::PurchaseFilter, WindowClass::None,
	WindowDefaultFlag::Construction,
	_nested_purchase_filter_widgets
);

/**
 * Get the name of what vehicles are for.
 * @param cargo A cargo, or one of the #CargoFilterCriteria.
 * @return The name.
 */
StringID GetFilterCargoName(CargoType cargo)
{
	switch (cargo) {
		case CargoFilterCriteria::CF_ANY: return STR_PURCHASE_INFO_ALL_TYPES;
		case CargoFilterCriteria::CF_ENGINES: return STR_PURCHASE_INFO_ENGINES_ONLY;
		case CargoFilterCriteria::CF_NONE: return STR_PURCHASE_INFO_NONE;
		default: return CargoSpec::Get(cargo)->name;
	}
}

/**
 * Get everything that the vehicles of a list can be for.
 * @param type The type of the vehicles.
 * @param list Which list it is.
 * @return The entries for a list to choose from.
 */
DropDownList GetFilterCargoList(VehicleType type, PurchaseList list)
{
	DropDownList cargoes;

	/* Add item for disabling filtering. */
	cargoes.push_back(MakeDropDownListStringItem(GetFilterCargoName(CargoFilterCriteria::CF_ANY), CargoFilterCriteria::CF_ANY, false));
	/* Specific filters for trains. */
	if (type == VehicleType::Train) {
		if (list == PurchaseList::All) {
			/* Add item for locomotives only in case of trains. */
			cargoes.push_back(MakeDropDownListStringItem(GetFilterCargoName(CargoFilterCriteria::CF_ENGINES), CargoFilterCriteria::CF_ENGINES, false));
		}

		/* Add item for vehicles not carrying anything, e.g. train engines.
		 * This could also be useful for eyecandy vehicles of other types, but is likely too confusing for joe, */
		cargoes.push_back(MakeDropDownListStringItem(GetFilterCargoName(CargoFilterCriteria::CF_NONE), CargoFilterCriteria::CF_NONE, false));
	}

	/* Add cargos */
	const Dimension d = GetLargestCargoIconSize();
	for (const CargoSpec *cs : _sorted_standard_cargo_specs) {
		cargoes.push_back(MakeDropDownListIconItem(d, cs->GetCargoIcon(), PAL_NONE, cs->name, cs->Index(), false));
	}

	return cargoes;
}

/**
 * Get the size of the button of a filter.
 * @param padding The padding of the button.
 * @return The size. There is room in it for all that the button can say.
 */
Dimension GetFilterButtonSize(const Dimension &padding)
{
	const Dimension size = GetStringBoundingBox(GetString(STR_PURCHASE_FILTER_BUTTON_ACTIVE, GetParamMaxDigits(3), GetParamMaxDigits(3)));
	return {size.width + padding.width, size.height + padding.height};
}

/**
 * Let the button of a filter show whether it leaves anything out.
 * @param button The button.
 * @param column The list with the filter.
 */
void UpdateFilterButton(NWidgetCore &button, const PurchaseFilterColumn &column)
{
	const bool active = column.filter.IsActive();
	button.colour = !active ? Colours::Grey : HasLightLook() ? Colours::Orange : Colours::Yellow;
	button.SetLowered(active && HasLightLook()); // This is how the light look has its golden buttons.
}

/** The window with the filter of a list of vehicles for sale. It belongs to the window with that list, and closes with it. */
struct PurchaseFilterWindow final : Window {
	PurchaseFilterOwner &owner_window; ///< The window with the list.
	const PurchaseList list;           ///< Which list of it.
	RangeSliderHandle handle{};        ///< The handle that the mouse holds.
	WidgetID asked = INVALID_WIDGET;   ///< The field that a number is typed for.
	uint64_t units = 0;                ///< The units and the currency that the window is wide enough for.

	PurchaseFilterWindow(WindowDesc &desc, WindowNumber number, Window *parent, PurchaseFilterOwner &owner_window, PurchaseList list) : Window(desc), owner_window(owner_window), list(list)
	{
		this->parent = parent;
		this->CreateNestedTree();
		this->GetWidget<NWidgetStacked>(WID_PF_DRIVE_SEL)->SetDisplayedPlane(this->Type() == VehicleType::Train ? 0 : SZSP_NONE);
		for (EngineValue value : EnumRange(EngineValue::End)) {
			/* With most sets every aircraft flies as far as it likes. */
			const bool shown = HasEngineValue(value, this->Type(), list) && (value != EngineValue::Range || this->Column().GetLimits(value).has_value());
			this->GetWidget<NWidgetStacked>(WID_PF_ROW_SEL + to_underlying(value))->SetDisplayedPlane(shown ? 0 : SZSP_NONE);
		}
		this->units = this->Column().filter.units;
		this->FinishInitNested(number);
		this->owner = parent->owner;
	}

	VehicleType Type() const { return this->owner_window.GetFilterVehicleType(); }
	PurchaseFilterColumn &Column() const { return this->owner_window.GetFilterColumn(this->list); }

	/** The window opens beside the list, so that both are seen. */
	Point OnInitialPosition(int16_t sm_width, int16_t sm_height, int window_number) override
	{
		const Rect place{this->parent->left, this->parent->top, this->parent->left + this->parent->width - 1, this->parent->top + this->parent->height - 1};
		const Rect area{0, GetMainViewTop(), _screen.width - 1, GetMainViewBottom() - 1};
		const int top = std::max(area.top, std::min(place.top, area.bottom + 1 - sm_height));
		const bool at_right = place.right + sm_width <= area.right;
		const bool at_left = place.left - sm_width >= area.left;
		if (at_right || at_left) return {at_right && (_current_text_dir != TD_RTL || !at_left) ? place.right + 1 : place.left - sm_width, top};
		if (const std::optional<Point> pt = FindPlaceAtParent(place, {}, Dimension(sm_width, sm_height), area, _current_text_dir == TD_RTL); pt.has_value()) return *pt;

		/* No room beside it. At least the list that it is for stays in sight. */
		return {_current_text_dir == TD_RTL ? 0 : std::max(0, area.right + 1 - sm_width), std::max(area.top, area.bottom + 1 - sm_height)};
	}

	/**
	 * Write a number as the player reads it, without its unit.
	 * @param value Which number.
	 * @param number The number.
	 * @return The text.
	 */
	static std::string GetNumberText(EngineValue value, int64_t number)
	{
		switch (value) {
			case EngineValue::Cost:
			case EngineValue::RunningCost: {
				const CurrencySpec &currency = GetCurrency();
				std::string text = GetString(STR_JUST_COMMA, number);
				if (currency.symbol_pos.Test(CurrencySymbolPosition::Prefix)) text.insert(0, currency.prefix);
				if (currency.symbol_pos.Test(CurrencySymbolPosition::Suffix)) text += currency.suffix;
				return text;
			}
			case EngineValue::Designed: return GetString(STR_JUST_INT, number);
			default: return GetString(STR_JUST_COMMA, number);
		}
	}

	/**
	 * Get the unit of a number.
	 * @param value Which number.
	 * @return The text, or #STR_EMPTY if it has none, or has it in the number.
	 */
	StringID GetUnit(EngineValue value) const
	{
		const LocaleSettings &locale = GetGameSettings().locale;
		switch (value) {
			case EngineValue::Speed: return GetVelocityUnitName(this->Type());
			case EngineValue::Power: return STR_UNIT_NAME_POWER_IMPERIAL + locale.units_power;
			case EngineValue::RunningCost: return EconTime::UsingWallclockUnits() ? STR_PURCHASE_FILTER_UNIT_PER_PERIOD : STR_PURCHASE_FILTER_UNIT_PER_YEAR;
			case EngineValue::TractiveEffort: return STR_UNIT_NAME_FORCE_IMPERIAL + locale.units_force;
			case EngineValue::Weight: return STR_UNIT_NAME_WEIGHT_IMPERIAL + locale.units_weight;
			case EngineValue::Life: return STR_PURCHASE_FILTER_UNIT_YEARS;
			case EngineValue::Reliability: return STR_PURCHASE_FILTER_UNIT_PERCENT;
			case EngineValue::Range: return STR_PURCHASE_FILTER_UNIT_TILES;
			default: return STR_EMPTY;
		}
	}

	/** A widget in the row of a number. */
	struct RowWidget {
		WidgetID column = INVALID_WIDGET; ///< Which part of the row.
		EngineValue value{};              ///< Which number.
	};

	/**
	 * Find out which row a widget belongs to.
	 * @param widget The widget.
	 * @return The part of the row and its number.
	 */
	static RowWidget GetRowWidget(WidgetID widget)
	{
		if (widget < WID_PF_ROW_SEL) return {};
		return {widget & ~0xFF, static_cast<EngineValue>(widget & 0xFF)};
	}

	/**
	 * Get the number that a field shows: the end of the range, or else the least or the greatest number that there is.
	 * @param row The field.
	 * @return The number, or \c std::nullopt if no vehicle has one.
	 */
	std::optional<int64_t> GetFieldNumber(const RowWidget &row) const
	{
		const ValueRange &range = this->Column().filter[row.value];
		const std::optional<int64_t> &end = row.column == WID_PF_TO ? range.to : range.from;
		if (end.has_value()) return end;
		const std::optional<ValueLimits> limits = this->Column().GetLimits(row.value);
		if (!limits.has_value()) return std::nullopt;
		return row.column == WID_PF_TO ? limits->to : limits->from;
	}

	std::string GetWidgetString(WidgetID widget, StringID stringid) const override
	{
		const PurchaseFilterColumn &column = this->Column();
		switch (widget) {
			case WID_PF_CAPTION:
				return GetString(STR_PURCHASE_FILTER_CAPTION, this->list == PurchaseList::Engines ? STR_BUY_VEHICLE_TRAIN_LOCOMOTIVES : STR_VEHICLE_TYPE_TRAINS + to_underlying(this->Type()));

			case WID_PF_CARGO:
				return GetString(GetFilterCargoName(column.filter.cargo));

			case WID_PF_SHOWN:
				return GetString(STR_PURCHASE_FILTER_SHOWN, column.shown, column.total);

			case WID_PF_HIDE: {
				const std::vector<EngineID> shown = this->GetVisible();
				return shown.empty() && !column.found.empty() ? GetString(STR_PURCHASE_FILTER_SHOW_AGAIN, column.found.size()) : GetString(STR_PURCHASE_FILTER_HIDE, shown.size());
			}

			default:
				if (const RowWidget row = GetRowWidget(widget); row.column == WID_PF_UNIT) return GetString(this->GetUnit(row.value));
				return this->Window::GetWidgetString(widget, stringid);
		}
	}

	void UpdateWidgetSize(WidgetID widget, Dimension &size, const Dimension &padding, [[maybe_unused]] Dimension &fill, [[maybe_unused]] Dimension &resize) override
	{
		auto widest = [&](StringID first, uint count) {
			for (uint i = 0; i < count; i++) size.width = std::max(size.width, GetStringBoundingBox(first + i).width + padding.width);
		};

		if (IsInsideMM(widget, WID_PF_DRIVE_FIRST, WID_PF_DRIVE_LAST + 1)) {
			for (EngineDrive drive : EnumRange(EngineDrive::End)) size.width = std::max(size.width, GetDriveSize(drive).width + 2 * WidgetDimensions::scaled.hsep_wide + padding.width);
			size.height = std::max(size.height, GetCharacterHeight(FontSize::Normal) + padding.height);
			return;
		}

		switch (widget) {
			case WID_PF_DRIVE_LABEL:
			case WID_PF_CARGO_LABEL:
				widest(STR_PURCHASE_FILTER_ENGINE, 1);
				widest(STR_PURCHASE_FILTER_CARGO, 1);
				widest(STR_PURCHASE_FILTER_CAPACITY, to_underlying(EngineValue::End));
				return;

			case WID_PF_SHOWN:
				size.width = GetStringBoundingBox(GetString(STR_PURCHASE_FILTER_SHOWN, GetParamMaxDigits(4), GetParamMaxDigits(4))).width + WidgetDimensions::scaled.hsep_wide;
				return;

			case WID_PF_HIDE:
				for (StringID str : {STR_PURCHASE_FILTER_HIDE, STR_PURCHASE_FILTER_SHOW_AGAIN}) size.width = std::max(size.width, GetStringBoundingBox(GetString(str, GetParamMaxDigits(4))).width + padding.width);
				return;

			default: break;
		}

		const RowWidget row = GetRowWidget(widget);
		switch (row.column) {
			case WID_PF_LABEL:
				this->UpdateWidgetSize(WID_PF_CARGO_LABEL, size, padding, fill, resize);
				break;

			case WID_PF_FROM:
			case WID_PF_TO:
				for (EngineValue value : EnumRange(EngineValue::End)) {
					if (!HasEngineValue(value, this->Type(), this->list)) continue;
					const std::optional<ValueLimits> limits = this->Column().GetLimits(value);
					if (limits.has_value()) size.width = std::max(size.width, GetStringBoundingBox(GetNumberText(value, limits->to)).width);
				}
				size.width = std::max(size.width, GetStringBoundingBox(GetNumberText(EngineValue::Cost, 100000)).width) + WidgetDimensions::scaled.frametext.Horizontal();
				size.height = GetCharacterHeight(FontSize::Normal) + WidgetDimensions::scaled.framerect.Vertical() + 2 * WidgetDimensions::scaled.vsep_normal / 2;
				break;

			case WID_PF_UNIT:
				for (EngineValue value : EnumRange(EngineValue::End)) {
					if (HasEngineValue(value, this->Type(), this->list)) size.width = std::max(size.width, GetStringBoundingBox(this->GetUnit(value)).width + padding.width);
				}
				break;

			default: break;
		}
	}

	/**
	 * Get the size of a drive with its mark, as it stands on a button.
	 * @param drive The drive.
	 * @return The size.
	 */
	static Dimension GetDriveSize(EngineDrive drive)
	{
		Dimension size = GetStringBoundingBox(GetEngineDriveName(drive));
		if (const SpriteID mark = GetSharpMark(GetEngineDriveMark(drive), GetCharacterHeight(FontSize::Normal)); mark != 0) size.width += GetSpriteSize(mark, nullptr, ZoomLevel::Normal).width + WidgetDimensions::scaled.hsep_normal;
		return size;
	}

	void DrawWidget(const Rect &r, WidgetID widget) const override
	{
		if (IsInsideMM(widget, WID_PF_DRIVE_FIRST, WID_PF_DRIVE_LAST + 1)) {
			/* The mark and the word stand in the middle of the button. */
			const EngineDrive drive = static_cast<EngineDrive>(widget - WID_PF_DRIVE_FIRST);
			const Dimension size = GetDriveSize(drive);
			const bool rtl = _current_text_dir == TD_RTL;
			Rect place = r.WithX(CentreBounds(r.left, r.right, size.width), CentreBounds(r.left, r.right, size.width) + size.width - 1);
			if (const SpriteID mark = GetSharpMark(GetEngineDriveMark(drive), GetCharacterHeight(FontSize::Normal)); mark != 0) {
				const Dimension d = GetSpriteSize(mark, nullptr, ZoomLevel::Normal);
				DrawSprite(mark, PAL_NONE, place.WithWidth(d.width, rtl).left, CentreBounds(r.top, r.bottom, d.height), nullptr, ZoomLevel::Normal);
				place = place.Indent(d.width + WidgetDimensions::scaled.hsep_normal, rtl);
			}
			DrawString(place.left, place.right, CentreBounds(r.top, r.bottom, GetCharacterHeight(FontSize::Normal)), GetEngineDriveName(drive), TextColour::Black);
			return;
		}

		const RowWidget row = GetRowWidget(widget);
		const ValueRange &range = row.column == INVALID_WIDGET ? ValueRange{} : this->Column().filter[row.value];
		switch (row.column) {
			case WID_PF_FROM:
			case WID_PF_TO: {
				const bool set = row.column == WID_PF_TO ? range.to.has_value() : range.from.has_value();
				const Rect field = r.Shrink(RectPadding::zero, WidgetDimensions::scaled.bevel);
				if (HasLightLook()) {
					const LightShades &shades = GetLightShades(Colours::Grey);
					DrawRoundedBox(field, LIGHT_PAPER, set ? LIGHT_GOLD_LINE : shades.button_line, set ? std::max(2, GetLightLineWidth()) : GetLightHairWidth(), GetLightButtonRadius());
				} else {
					DrawFrameRect(field, Colours::Grey, {FrameFlag::Lowered, FrameFlag::Darkened});
					GfxFillRect(field.Shrink(WidgetDimensions::scaled.bevel), PC_BLACK);
				}
				const std::optional<int64_t> number = this->GetFieldNumber(row);
				if (!number.has_value()) break;
				const Rect text = field.Shrink(WidgetDimensions::scaled.frametext, RectPadding::zero);
				const TextColour colour = HasLightLook() ? TextColour::Black : set ? TextColour::Yellow : TextColour::Silver;
				DrawString(text.left, text.right, CentreBounds(text.top, text.bottom, GetCharacterHeight(FontSize::Normal)), GetNumberText(row.value, *number), colour, AlignmentH::End);
				break;
			}

			case WID_PF_SLIDER:
				if (const std::optional<RangeSlider> slider = this->GetSlider(row.value); slider.has_value()) DrawRangeSlider(r, Colours::Grey, *slider, range.IsActive());
				break;

			default: break;
		}
	}

	/**
	 * Get where the handles of a slider stand.
	 * @param value The number that the slider is for.
	 * @return The slider, or \c std::nullopt if all vehicles have the same number, so there is nothing to choose.
	 */
	std::optional<RangeSlider> GetSlider(EngineValue value) const
	{
		const std::optional<ValueLimits> limits = this->Column().GetLimits(value);
		if (!limits.has_value() || limits->from == limits->to) return std::nullopt;
		const ValueRange &range = this->Column().filter[value];
		return RangeSlider{range.from.has_value() ? GetPositionInLimits(*range.from, *limits) : 0, range.to.has_value() ? GetPositionInLimits(*range.to, *limits) : 1};
	}

	/**
	 * Get what the filter has found and what is not hidden yet.
	 * @return The vehicles.
	 */
	std::vector<EngineID> GetVisible() const
	{
		std::vector<EngineID> visible;
		for (EngineID engine : this->Column().found) {
			if (const Engine *e = Engine::GetIfValid(engine); e != nullptr && !e->IsVariantHidden(_local_company)) visible.push_back(engine);
		}
		return visible;
	}

	/** Hide all that the filter has found, or show it again if all of it is hidden. */
	void HideFound()
	{
		SetVehiclesVisibilityCmdData data;
		std::vector<EngineID> engines = this->GetVisible();
		data.hide = !engines.empty();
		if (!data.hide) {
			/* A vehicle is also hidden through the variant that stands for it, or for a group above it, in the list: see Engine::IsVariantHidden(). */
			auto show = [&](const Engine *e) {
				if (e->IsHidden(_local_company) && std::ranges::find(engines, e->index) == engines.end()) engines.push_back(e->index);
			};
			for (EngineID engine : this->Column().found) {
				for (const Engine *e = Engine::GetIfValid(engine); e != nullptr; e = Engine::GetIfValid(e->info.variant_id)) {
					show(e);
					show(e->GetDisplayVariant());
				}
			}
		}
		for (size_t i = 0; i < engines.size(); i += SetVehiclesVisibilityCmdData::MAX_ENGINES) {
			data.engines.assign(engines.begin() + i, engines.begin() + std::min(engines.size(), i + SetVehiclesVisibilityCmdData::MAX_ENGINES));
			DoCommandP<Commands::SetVehiclesVisibility>(data, STR_ERROR_CAN_T_HIDE_VEHICLES);
		}
	}

	void Apply()
	{
		this->owner_window.ApplyFilter(this->list);
		this->SetDirty();
	}

	void OnPaint() override
	{
		const PurchaseFilterColumn &column = this->Column();
		if (column.filter.units != 0 && column.filter.units != this->units) {
			/* In another currency the numbers are longer or shorter. */
			this->units = column.filter.units;
			this->ReInit();
			return;
		}
		for (EngineDrive drive : EnumRange(EngineDrive::End)) this->SetWidgetLoweredState(WID_PF_DRIVE_FIRST + to_underlying(drive), column.filter.drives.Test(drive));
		for (EngineDrive drive : EnumRange(EngineDrive::End)) this->GetWidget<NWidgetCore>(WID_PF_DRIVE_FIRST + to_underlying(drive))->colour = column.filter.drives.Test(drive) ? Colours::Orange : Colours::Grey;
		this->SetWidgetDisabledState(WID_PF_CLEAR, !column.filter.IsActive());
		this->SetWidgetDisabledState(WID_PF_HIDE, !column.filter.IsActive() || column.found.empty() || !Company::IsValidID(_local_company));
		this->DrawWidgets();
	}

	void OnClick(Point pt, WidgetID widget, int click_count) override
	{
		PurchaseFilterColumn &column = this->Column();
		if (IsInsideMM(widget, WID_PF_DRIVE_FIRST, WID_PF_DRIVE_LAST + 1)) {
			column.filter.drives.Flip(static_cast<EngineDrive>(widget - WID_PF_DRIVE_FIRST));
			this->Apply();
			return;
		}

		switch (widget) {
			case WID_PF_CARGO: {
				static std::string cargo_filter;
				ShowDropDownList(this, GetFilterCargoList(this->Type(), this->list), column.filter.cargo, widget, 0, DropDownOption::Filterable, &cargo_filter);
				return;
			}

			case WID_PF_CLEAR:
				column.filter = {};
				this->Apply();
				return;

			case WID_PF_HIDE:
				this->HideFound();
				return;

			case WID_PF_OK:
				this->Close();
				return;

			default: break;
		}

		const RowWidget row = GetRowWidget(widget);
		switch (row.column) {
			case WID_PF_FROM:
			case WID_PF_TO: {
				if (!this->GetFieldNumber(row).has_value()) break;
				this->asked = widget;
				/* The old number stands in the field. Here it would only be in the way of the new one. */
				ShowQueryString({}, GetEncodedString(row.column == WID_PF_TO ? STR_PURCHASE_FILTER_QUERY_TO : STR_PURCHASE_FILTER_QUERY_FROM, STR_PURCHASE_FILTER_CAPACITY + to_underlying(row.value)),
						16, this, CS_NUMERAL, {QueryStringFlag::AcceptUnchanged, QueryStringFlag::EnableDefault});
				break;
			}

			case WID_PF_SLIDER: {
				const std::optional<ValueLimits> limits = column.GetLimits(row.value);
				const std::optional<RangeSlider> slider = this->GetSlider(row.value);
				if (!slider.has_value()) break;

				const Rect r = this->GetWidget<NWidgetBase>(widget)->GetCurrentRect();
				if (click_count > 0) {
					this->handle = GetRangeSliderHandle(r, pt.x, *slider);
					this->mouse_capture_widget = widget;
				}
				const ValueRange before = column.filter[row.value];
				SetRangeEnd(column.filter[row.value], this->handle == RangeSliderHandle::To, GetValueAtPosition(GetRangeSliderPosition(r, pt.x), *limits), *limits);
				if (column.filter[row.value] != before) this->Apply();
				break;
			}

			default: break;
		}
	}

	void OnDropdownSelect(WidgetID widget, int index, int) override
	{
		if (widget != WID_PF_CARGO) return;
		this->Column().filter.cargo = static_cast<CargoType>(index);
		this->Column().ForgetLimits(); // How much a vehicle carries depends on the cargo.
		this->Apply();
	}

	void OnQueryTextFinished(std::optional<std::string> str) override
	{
		if (!str.has_value() || this->asked == INVALID_WIDGET) return;
		const RowWidget row = GetRowWidget(this->asked);
		const std::optional<ValueLimits> limits = this->Column().GetLimits(row.value);
		if (!limits.has_value()) return;

		const bool upper = row.column == WID_PF_TO;
		const std::optional<int64_t> number = ParseInteger<int64_t>(*str);
		SetRangeEnd(this->Column().filter[row.value], upper, number.value_or(upper ? limits->to : limits->from), *limits);
		this->Apply();
	}
};

/**
 * Open the window with the filter of a list, or close it if it is open.
 * @param parent The window with the list.
 * @param owner The same window.
 * @param list Which list of it.
 */
void TogglePurchaseFilterWindow(Window *parent, PurchaseFilterOwner &owner, PurchaseList list)
{
	const Window *w = FindWindowById(WindowClass::PurchaseFilter, 0);
	const bool was_open = w != nullptr && w->parent == parent;
	CloseWindowByClass(WindowClass::PurchaseFilter); // One at a time, because they all open at the same place.
	if (!was_open) new PurchaseFilterWindow(_purchase_filter_desc, 0, parent, owner, list);
}

/**
 * Let the windows with the filters show what has changed in their lists.
 * @param parent The window with the lists.
 */
void UpdatePurchaseFilterWindows(const Window *parent)
{
	if (Window *w = FindWindowById(WindowClass::PurchaseFilter, 0); w != nullptr && w->parent == parent) w->SetDirty();
}

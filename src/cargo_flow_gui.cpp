/*
 * This file is part of OpenTTD.
 * OpenTTD is free software; you can redistribute it and/or modify it under the terms of the GNU General Public License as published by the Free Software Foundation, version 2.
 * OpenTTD is distributed in the hope that it will be useful, but WITHOUT ANY WARRANTY; without even the implied warranty of MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.
 * See the GNU General Public License for more details. You should have received a copy of the GNU General Public License along with OpenTTD. If not, see <https://www.gnu.org/licenses/old-licenses/gpl-2.0>.
 */

/** @file cargo_flow_gui.cpp The window that says which part of the cargo flow is shown on the map, and the same for the window with the map. */

#include "stdafx.h"
#include "cargo_flow.h"
#include "cargo_icons.h"
#include "cargotype.h"
#include "company_base.h"
#include "company_gui.h"
#include "core/backup_type.hpp"
#include "gfx_func.h"
#include "light_look.h"
#include "linkgraph/linkgraph_gui.h"
#include "palette_func.h"
#include "strings_func.h"
#include "viewport_type.h"
#include "window_func.h"
#include "window_gui.h"
#include "zoom_func.h"

#include "table/strings.h"

#include "safeguards.h"

static constexpr Colour CARGO_FLOW_OFF{226, 231, 236};      ///< The ground of a button that is not chosen.
static constexpr Colour CARGO_FLOW_OFF_LINE{168, 178, 188}; ///< The line around it.

/** The thinnest line. */
static int GetHairWidth()
{
	return std::max(1, ScaleGUITrad(1) / 2);
}

/** Draw the ground of a button. */
static void DrawFlowTile(const Rect &r, Colour ground, Colour line, bool chosen)
{
	DrawRoundedBox(r, ground, line, chosen ? std::max(1, ScaleGUITrad(1)) : GetHairWidth(), ScaleGUITrad(3));
}

/** Draw the button of a cargo: its picture on its colour, or both grey if it is not chosen. */
static void DrawFlowCargoButton(const Rect &tile, CargoType cargo, bool chosen)
{
	const Colour colour = GetCargoColour(cargo);
	DrawFlowTile(tile, chosen ? colour : CARGO_FLOW_OFF, chosen ? MixColours(colour, {20, 26, 36}, 45) : CARGO_FLOW_OFF_LINE, chosen);
	const int size = GetCargoIconSize(tile.Width() - 2 * std::max(1, ScaleGUITrad(1)) - 2);
	DrawCargoIcon(cargo, CentreBounds(tile.left, tile.right, size), CentreBounds(tile.top, tile.bottom, size), size, chosen ? CargoIconLook::Normal : CargoIconLook::Off);
}

/** Get the text for the button of a cargo. */
static EncodedString GetFlowCargoTooltip(CargoType cargo)
{
	return GetEncodedString(STR_CARGO_FLOW_CARGO_TOOLTIP, GetCargoNameWithoutSpace(cargo));
}

/* ---- The scale. ---- */

static int GetScaleBarHeight() { return ScaleGUITrad(15); }
static int GetScaleHandleReach() { return ScaleGUITrad(3); }

/** Get how high the scale is, with its handles and its words. */
int GetCargoFlowScaleHeight()
{
	return GetScaleBarHeight() + 2 * GetScaleHandleReach() + ScaleGUITrad(1) + GetCharacterHeight(FontSize::Small);
}

/** Get how wide the scale has to be at least, so that its words do not touch. */
static uint GetScaleWidth()
{
	uint words = 0;
	for (StringID str : {STR_CARGO_FLOW_UNUSED, STR_CARGO_FLOW_SATURATED, STR_CARGO_FLOW_OVERLOADED}) words = std::max(words, GetStringBoundingBox(str, FontSize::Small).width);
	return 3 * words + 4 * ScaleGUITrad(8);
}

/** Get the place of the colours of the scale. */
static Rect GetScaleBar(const Rect &r)
{
	const int reach = GetScaleHandleReach();
	return {r.left + reach, r.top + reach, r.right - reach, r.top + reach + GetScaleBarHeight() - 1};
}

/** Get where a step of the scale begins. */
static int GetStepStart(const Rect &bar, uint step)
{
	return bar.left + bar.Width() * static_cast<int>(step) / static_cast<int>(CARGO_FLOW_STEPS);
}

/**
 * Draw the scale from unused to overloaded, with a handle on each side of what is shown on the map.
 * @param r The place.
 */
void DrawCargoFlowScale(const Rect &r)
{
	static constexpr Colour LINE{52, 60, 74};
	static constexpr Colour PAPER{255, 255, 255};
	static constexpr Colour GROUND{214, 220, 226};
	static constexpr Colour GROOVE{150, 158, 170};

	const Rect bar = GetScaleBar(r);
	const int hair = GetHairWidth();
	const int first = GetStepStart(bar, _cargo_flow_range.first);
	const int end = GetStepStart(bar, _cargo_flow_range.last + 1);

	DrawRoundedBox(bar.Expand(hair), GROUND, LINE, hair, ScaleGUITrad(2));
	for (uint i = 0; i < CARGO_FLOW_STEPS; i++) {
		/* What is not shown on the map is only a narrow stripe. */
		const Rect field{GetStepStart(bar, i), bar.top, GetStepStart(bar, i + 1) - 1, bar.bottom};
		GfxBlendRect(_cargo_flow_range.Contains(i) ? field : field.Shrink(0, field.Height() * 2 / 5), GetCargoFlowColour(i));
	}
	DrawRoundedFrame(Rect{first, bar.top, end - 1, bar.bottom}.Expand(hair), LINE, hair, ScaleGUITrad(2));

	/* The words stand below the steps that they are about. */
	const ExtendedTextColour black{TextColour::Black, ExtendedTextColourFlag::Forced};
	const int y = bar.bottom + GetScaleHandleReach() + ScaleGUITrad(1) + 1;
	const int middle = (GetStepStart(bar, CARGO_FLOW_SATURATED_STEP) + GetStepStart(bar, CARGO_FLOW_SATURATED_STEP + 1)) / 2;
	const int half = std::min(middle - bar.left, bar.right - middle);
	DrawString(bar.left, bar.right, y, STR_CARGO_FLOW_UNUSED, black, AlignmentH::ForceLeft, false, FontSize::Small);
	DrawString(middle - half, middle + half, y, STR_CARGO_FLOW_SATURATED, black, AlignmentH::Centre, false, FontSize::Small);
	DrawString(bar.left, bar.right, y, STR_CARGO_FLOW_OVERLOADED, black, AlignmentH::ForceRight, false, FontSize::Small);

	for (int at : {first, end}) {
		const int reach = GetScaleHandleReach();
		const Rect handle{at - reach, bar.top - reach, at + reach - 1, bar.bottom + reach};
		DrawRoundedBox(handle, PAPER, LINE, std::max(1, ScaleGUITrad(1)), reach);
		const int groove = CentreBounds(handle.top, handle.bottom, ScaleGUITrad(8));
		GfxBlendRect({at - hair, groove, at + hair - 1, groove + ScaleGUITrad(8) - 1}, GROOVE);
	}
}

/** Show another part of the scale, everywhere at once. */
static void SetCargoFlowRange(const CargoFlowRange &range)
{
	if (range == _cargo_flow_range) return;
	_cargo_flow_range = range;
	SetWindowDirty(WindowClass::MainWindow, 0);
	SetWindowClassesDirty(WindowClass::LinkGraphLegend);
	SetWindowClassesDirty(WindowClass::SmallMap);
}

/**
 * The mouse has pressed on the scale, or moves while it holds a handle. A double click shows everything again.
 * @param r The place of the scale.
 * @param x Where the mouse is.
 * @param click_count 0 while the button is held.
 */
void CargoFlowScaleMouse::OnClick(const Rect &r, int x, int click_count)
{
	if (click_count >= 2) {
		this->dragged.reset();
		SetCargoFlowRange({});
		return;
	}
	const Rect bar = GetScaleBar(r);
	const float at = static_cast<float>(x - bar.left) * CARGO_FLOW_STEPS / bar.Width();
	if (click_count == 1) this->dragged = _cargo_flow_range.IsLastNearer(at);
	if (this->dragged.has_value()) SetCargoFlowRange(_cargo_flow_range.Move(*this->dragged, at));
}

/* ---- The legend in the window with the map. ---- */

static int GetLegendTileSize() { return ScaleGUITrad(20); }
static int GetLegendTileStep() { return GetLegendTileSize() + std::max(1, ScaleGUITrad(2)); }
static uint GetLegendColumns(uint width) { return std::max(1U, (width + GetLegendTileStep() - GetLegendTileSize()) / GetLegendTileStep()); }

/**
 * Get how high the legend is.
 * @param width The room for it.
 * @return The height in pixels.
 */
uint GetCargoFlowLegendHeight(uint width)
{
	const uint rows = CeilDiv(std::max<uint>(1, static_cast<uint>(_sorted_cargo_specs.size())), GetLegendColumns(width));
	return GetCargoFlowScaleHeight() + ScaleGUITrad(3) + rows * GetLegendTileStep();
}

/** Get the place of the scale in the legend. It does not get wider than is good for the hand. */
Rect GetCargoFlowLegendScale(const Rect &r)
{
	const int width = std::min<int>(r.Width(), std::max<int>(ScaleGUITrad(230), GetScaleWidth()));
	return r.WithWidth(width, _current_text_dir == TD_RTL).WithHeight(GetCargoFlowScaleHeight());
}

/** Get the place of a button in the legend. */
static Rect GetCargoFlowLegendTile(const Rect &r, uint i)
{
	const uint columns = GetLegendColumns(r.Width());
	const int column = static_cast<int>(i % columns) * GetLegendTileStep();
	const int left = _current_text_dir == TD_RTL ? r.right + 1 - GetLegendTileSize() - column : r.left + column;
	const int top = r.top + GetCargoFlowScaleHeight() + ScaleGUITrad(3) + static_cast<int>(i / columns) * GetLegendTileStep();
	return {left, top, left + GetLegendTileSize() - 1, top + GetLegendTileSize() - 1};
}

/**
 * Draw the legend: the scale, and below it a button for each cargo.
 * @param r The place.
 * @param chosen The cargoes that are shown.
 */
void DrawCargoFlowLegend(const Rect &r, CargoTypes chosen)
{
	DrawCargoFlowScale(GetCargoFlowLegendScale(r));
	for (uint i = 0; i < _sorted_cargo_specs.size(); i++) {
		const CargoType cargo = _sorted_cargo_specs[i]->Index();
		DrawFlowCargoButton(GetCargoFlowLegendTile(r, i), cargo, chosen.Test(cargo));
	}
}

/**
 * Find the button at a place of the legend.
 * @param r The place of the legend.
 * @param pt The place.
 * @return Its number, in the order of the names, or nothing.
 */
std::optional<uint> GetCargoFlowLegendButton(const Rect &r, Point pt)
{
	for (uint i = 0; i < _sorted_cargo_specs.size(); i++) {
		if (GetCargoFlowLegendTile(r, i).Contains(pt)) return i;
	}
	return std::nullopt;
}

/** Show the text for what is at a place of the legend. */
bool ShowCargoFlowLegendTooltip(Window *w, const Rect &r, Point pt, TooltipCloseCondition close_cond)
{
	EncodedString text;
	if (const auto i = GetCargoFlowLegendButton(r, pt); i.has_value()) {
		text = GetFlowCargoTooltip(_sorted_cargo_specs[*i]->Index());
	} else if (GetCargoFlowLegendScale(r).Contains(pt)) {
		text = GetEncodedString(STR_CARGO_FLOW_SCALE_TOOLTIP);
	}
	GuiShowTooltips(w, std::move(text), close_cond);
	return true;
}

/* ---- The window for the main view. ---- */

/** Widgets of the window for the cargo flow. */
enum CargoFlowLegendWidgets : WidgetID {
	WID_CFL_SCALE,          ///< The scale from unused to overloaded, with two handles.
	WID_CFL_CARGOES_ALL,    ///< Chooses all cargoes.
	WID_CFL_CARGOES_NONE,   ///< Chooses no cargo.
	WID_CFL_COMPANIES,      ///< A button for each company.
	WID_CFL_COMPANIES_ALL,  ///< Chooses all companies.
	WID_CFL_COMPANIES_NONE, ///< Chooses no company.
	WID_CFL_CARGO_FIRST,    ///< The first of the buttons for the cargoes.
	WID_CFL_CARGO_LAST = WID_CFL_CARGO_FIRST + NUM_CARGO - 1, ///< The last one.
};

/** Get how many cargoes stand in a row. */
static uint GetCargoColumns()
{
	const size_t count = _sorted_cargo_specs.size();
	return count <= 32 ? 8 : count <= 50 ? 10 : 12;
}

/** Make the buttons for the cargoes. */
static std::unique_ptr<NWidgetBase> MakeCargoFlowButtons()
{
	auto rows = std::make_unique<NWidgetVertical>();
	rows->SetPIP(0, 2, 0);
	const uint count = static_cast<uint>(_sorted_cargo_specs.size());
	const uint columns = GetCargoColumns();
	for (uint first = 0; first < count; first += columns) {
		auto row = std::make_unique<NWidgetHorizontal>();
		row->SetPIP(0, 2, 0);
		for (uint i = first; i < std::min(first + columns, count); i++) {
			auto button = std::make_unique<NWidgetLeaf>(WWT_EMPTY, Colours::Invalid, WID_CFL_CARGO_FIRST + i, WidgetData{}, STR_NULL);
			button->SetMinimalSize(24, 24);
			button->SetFill(0, 0);
			row->Add(std::move(button));
		}
		if (first + columns > count) {
			auto room = std::make_unique<NWidgetSpacer>(0, 0);
			room->SetFill(1, 0);
			row->Add(std::move(room));
		}
		rows->Add(std::move(row));
	}
	return rows;
}

/** The scale on top, the cargoes below it, and then the companies. */
static constexpr std::initializer_list<NWidgetPart> _nested_cargo_flow_legend_widgets = {
	NWidget(NWID_HORIZONTAL),
		NWidget(WWT_CLOSEBOX, Colours::DarkGreen),
		NWidget(WWT_CAPTION, Colours::DarkGreen), SetStringTip(STR_LINKGRAPH_LEGEND_CAPTION, STR_TOOLTIP_WINDOW_TITLE_DRAG_THIS),
		NWidget(WWT_SHADEBOX, Colours::DarkGreen),
		NWidget(WWT_STICKYBOX, Colours::DarkGreen),
	EndContainer(),
	NWidget(WWT_PANEL, Colours::DarkGreen),
		NWidget(NWID_VERTICAL), SetPadding(5, 6, 6, 6), SetPIP(0, 6, 0),
			NWidget(WWT_EMPTY, Colours::Invalid, WID_CFL_SCALE), SetFill(1, 0), SetToolTip(STR_CARGO_FLOW_SCALE_TOOLTIP),
			NWidget(NWID_HORIZONTAL), SetPIPRatio(1, 0, 1),
				NWidgetFunction(MakeCargoFlowButtons),
			EndContainer(),
			NWidget(NWID_HORIZONTAL, NWidContainerFlag::EqualSize), SetPIP(0, 3, 0),
				NWidget(WWT_PUSHTXTBTN, Colours::Grey, WID_CFL_CARGOES_ALL), SetFill(1, 0), SetStringTip(STR_LINKGRAPH_LEGEND_ALL, STR_CARGO_FLOW_CARGOES_ALL_TOOLTIP),
				NWidget(WWT_PUSHTXTBTN, Colours::Grey, WID_CFL_CARGOES_NONE), SetFill(1, 0), SetStringTip(STR_LINKGRAPH_LEGEND_NONE, STR_CARGO_FLOW_CARGOES_NONE_TOOLTIP),
			EndContainer(),
			NWidget(NWID_HORIZONTAL), SetPIP(0, 3, 0),
				NWidget(WWT_EMPTY, Colours::Invalid, WID_CFL_COMPANIES), SetFill(1, 0),
				NWidget(NWID_VERTICAL), SetPIPRatio(1, 0, 1),
					NWidget(NWID_HORIZONTAL, NWidContainerFlag::EqualSize), SetPIP(0, 3, 0),
						NWidget(WWT_PUSHTXTBTN, Colours::Grey, WID_CFL_COMPANIES_ALL), SetMinimalSize(44, 0), SetStringTip(STR_LINKGRAPH_LEGEND_ALL, STR_CARGO_FLOW_COMPANIES_ALL_TOOLTIP),
						NWidget(WWT_PUSHTXTBTN, Colours::Grey, WID_CFL_COMPANIES_NONE), SetMinimalSize(44, 0), SetStringTip(STR_LINKGRAPH_LEGEND_NONE, STR_CARGO_FLOW_COMPANIES_NONE_TOOLTIP),
					EndContainer(),
				EndContainer(),
			EndContainer(),
		EndContainer(),
	EndContainer(),
};

static WindowDesc _cargo_flow_legend_desc(__FILE__, __LINE__,
	WindowPosition::Automatic, "cargo_flow_legend", 0, 0,
	WindowClass::LinkGraphLegend, WindowClass::None,
	{},
	_nested_cargo_flow_legend_widgets
);

/** The window that says which cargoes, which companies and which part of the scale are shown on the map. */
struct CargoFlowLegendWindow : Window {
	static constexpr uint COMPANY_COLUMNS = 6; ///< So many companies stand in a row.

	size_t cargoes = _sorted_cargo_specs.size(); ///< For so many cargoes there are buttons.
	std::vector<CompanyID> companies{};          ///< The companies in the game.
	CargoFlowScaleMouse scale{};                 ///< The mouse on the scale.

	CargoFlowLegendWindow(WindowDesc &desc, WindowNumber window_number) : Window(desc)
	{
		this->FindCompanies();
		this->InitNested(window_number);
	}

	/** Get the links that are shown on the map. */
	static LinkGraphOverlay &GetOverlay() { return *GetMainWindow()->viewport->overlay; }

	void FindCompanies()
	{
		this->companies.clear();
		for (const Company *c : Company::Iterate()) this->companies.push_back(c->index);
	}

	int GetTileSize() const { return ScaleGUITrad(24); }
	int GetTileStep() const { return this->GetTileSize() + std::max(1, ScaleGUITrad(2)); }

	/** Get the place of the button of a company. */
	Rect GetCompanyTile(const Rect &r, uint i) const
	{
		const int column = static_cast<int>(i % COMPANY_COLUMNS) * this->GetTileStep();
		const int left = _current_text_dir == TD_RTL ? r.right + 1 - this->GetTileSize() - column : r.left + column;
		const int top = r.top + static_cast<int>(i / COMPANY_COLUMNS) * this->GetTileStep();
		return {left, top, left + this->GetTileSize() - 1, top + this->GetTileSize() - 1};
	}

	/** Find the company whose button is at a place. */
	std::optional<CompanyID> GetCompanyAt(Point pt) const
	{
		const Rect r = this->GetWidget<NWidgetBase>(WID_CFL_COMPANIES)->GetCurrentRect();
		for (uint i = 0; i < this->companies.size(); i++) {
			if (this->GetCompanyTile(r, i).Contains(pt) && Company::IsValidID(this->companies[i])) return this->companies[i];
		}
		return std::nullopt;
	}

	/** Get the cargo of a button, if it has one. */
	static std::optional<CargoType> GetCargoOfButton(WidgetID widget)
	{
		if (!IsInsideMM(widget, WID_CFL_CARGO_FIRST, WID_CFL_CARGO_LAST + 1)) return std::nullopt;
		const size_t i = widget - WID_CFL_CARGO_FIRST;
		if (i >= _sorted_cargo_specs.size()) return std::nullopt;
		return _sorted_cargo_specs[i]->Index();
	}

	void UpdateWidgetSize(WidgetID widget, Dimension &size, [[maybe_unused]] const Dimension &padding, [[maybe_unused]] Dimension &fill, [[maybe_unused]] Dimension &resize) override
	{
		switch (widget) {
			case WID_CFL_COMPANIES: {
				const uint count = std::max<uint>(1, static_cast<uint>(this->companies.size()));
				const uint gap = this->GetTileStep() - this->GetTileSize();
				size = {std::min(count, COMPANY_COLUMNS) * this->GetTileStep() - gap, CeilDiv(count, COMPANY_COLUMNS) * this->GetTileStep() - gap};
				break;
			}

			case WID_CFL_SCALE:
				size = {GetScaleWidth(), static_cast<uint>(GetCargoFlowScaleHeight())};
				break;

			default:
				if (IsInsideMM(widget, WID_CFL_CARGO_FIRST, WID_CFL_CARGO_LAST + 1)) size = {static_cast<uint>(this->GetTileSize()), static_cast<uint>(this->GetTileSize())};
				break;
		}
	}

	void DrawWidget(const Rect &r, WidgetID widget) const override
	{
		if (const auto cargo = GetCargoOfButton(widget); cargo.has_value()) {
			DrawFlowCargoButton(r, *cargo, GetOverlay().GetCargoMask().Test(*cargo));
			return;
		}
		switch (widget) {
			case WID_CFL_SCALE:
				DrawCargoFlowScale(r);
				break;

			case WID_CFL_COMPANIES:
				for (uint i = 0; i < this->companies.size(); i++) {
					const Company *c = Company::GetIfValid(this->companies[i]);
					if (c == nullptr) continue;
					const Rect tile = this->GetCompanyTile(r, i);
					const Colour colour = _cur_palette.palette[GetColourGradient(c->colour, Shade::Normal).p];
					const bool on = GetOverlay().GetCompanyMask().Test(c->index);
					DrawFlowTile(tile, on ? MixColours(colour, {255, 255, 255}, 30) : CARGO_FLOW_OFF, on ? colour : CARGO_FLOW_OFF_LINE, on);
					const Rect dot = tile.Shrink(ScaleGUITrad(on ? 6 : 8));
					DrawRoundedBox(dot, colour, {28, 34, 44}, GetHairWidth(), dot.Width() / 2);
				}
				break;
		}
	}

	bool OnTooltip([[maybe_unused]] Point pt, WidgetID widget, TooltipCloseCondition close_cond) override
	{
		if (const auto cargo = GetCargoOfButton(widget); cargo.has_value()) {
			GuiShowTooltips(this, GetFlowCargoTooltip(*cargo), close_cond);
			return true;
		}
		if (widget != WID_CFL_COMPANIES) return false;
		const auto company = this->GetCompanyAt(pt);
		GuiShowTooltips(this, company.has_value() ? GetEncodedString(STR_CARGO_FLOW_COMPANY_TOOLTIP, *company) : EncodedString{}, close_cond);
		return true;
	}

	/**
	 * Choose something with a click. With Ctrl only this one, and if there is nothing else already, everything again.
	 * @param mask What is chosen now.
	 * @param one What was clicked on.
	 * @param all Everything there is.
	 * @return What is chosen then.
	 */
	template <typename TMask, typename TItem>
	static TMask Choose(TMask mask, TItem one, TMask all)
	{
		if (!_ctrl_pressed) return mask.Flip(one);
		TMask only{};
		only.Set(one);
		return mask == only ? all : only;
	}

	static CargoTypes GetAllCargoes()
	{
		CargoTypes all{};
		for (const CargoSpec *cs : _sorted_cargo_specs) all.Set(cs->Index());
		return all;
	}

	CompanyMask GetAllCompanies() const
	{
		CompanyMask all{};
		for (CompanyID c : this->companies) all.Set(c);
		return all;
	}

	void OnClick([[maybe_unused]] Point pt, WidgetID widget, [[maybe_unused]] int click_count) override
	{
		LinkGraphOverlay &overlay = GetOverlay();
		if (const auto cargo = GetCargoOfButton(widget); cargo.has_value()) {
			overlay.SetCargoMask(Choose(overlay.GetCargoMask(), *cargo, GetAllCargoes()));
		} else {
			switch (widget) {
				case WID_CFL_SCALE:
					if (click_count == 1) this->mouse_capture_widget = widget;
					this->scale.OnClick(this->GetWidget<NWidgetBase>(widget)->GetCurrentRect(), pt.x, click_count);
					return;

				case WID_CFL_CARGOES_ALL: overlay.SetCargoMask(GetAllCargoes()); break;
				case WID_CFL_CARGOES_NONE: overlay.SetCargoMask({}); break;
				case WID_CFL_COMPANIES_ALL: overlay.SetCompanyMask(this->GetAllCompanies()); break;
				case WID_CFL_COMPANIES_NONE: overlay.SetCompanyMask({}); break;

				case WID_CFL_COMPANIES: {
					const auto company = this->GetCompanyAt(pt);
					if (!company.has_value()) return;
					overlay.SetCompanyMask(Choose(overlay.GetCompanyMask(), *company, this->GetAllCompanies()));
					break;
				}

				default: return;
			}
		}
		this->SetDirty();
	}

	/**
	 * The companies or the cargoes have changed.
	 * @param data Not used.
	 * @param gui_scope Whether the window may be laid out anew now.
	 */
	void OnInvalidateData([[maybe_unused]] int data = 0, [[maybe_unused]] bool gui_scope = true) override
	{
		if (!gui_scope) return;
		if (this->cargoes != _sorted_cargo_specs.size()) {
			this->Close();
			return;
		}
		this->FindCompanies();
		this->ReInit();
	}
};

/** Open the window for the cargo flow. */
void ShowCargoFlowLegend()
{
	const Window *w = GetMainWindow();
	if (w == nullptr || w->viewport == nullptr || w->viewport->overlay == nullptr) return;
	AllocateWindowDescFront<CargoFlowLegendWindow>(_cargo_flow_legend_desc, 0);
}

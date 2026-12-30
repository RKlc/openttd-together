/*
 * This file is part of OpenTTD.
 * OpenTTD is free software; you can redistribute it and/or modify it under the terms of the GNU General Public License as published by the Free Software Foundation, version 2.
 * OpenTTD is distributed in the hope that it will be useful, but WITHOUT ANY WARRANTY; without even the implied warranty of MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.
 * See the GNU General Public License for more details. You should have received a copy of the GNU General Public License along with OpenTTD. If not, see <https://www.gnu.org/licenses/old-licenses/gpl-2.0>.
 */

/** @file zoning_gui.cpp The zoning toolbar: two boxes with what the borders of the tiles show, and four buttons that each hold a choice for both. */

#include "stdafx.h"
#include "openttd.h"
#include "dropdown_func.h"
#include "widget_type.h"
#include "window_func.h"
#include "gui.h"
#include "viewport_func.h"
#include "sound_func.h"
#include "table/sprites.h"
#include "table/strings.h"
#include "hotkeys.h"
#include "strings_func.h"
#include "gfx_func.h"
#include "core/format.hpp"
#include "core/geometry_func.hpp"
#include "core/random_func.hpp"
#include "zoning.h"
#include "zoom_func.h"
#include "debug_settings.h"
#include "light_look.h"
#include "toolbar_icons.h"

#include <initializer_list>

enum ZoningToolbarWidgets : WidgetID {
	ZTW_OUTER_DROPDOWN,
	ZTW_INNER_DROPDOWN,
	ZTW_CAPTION,
	ZTW_PRESET_BEGIN, ///< The first of the four buttons.
};

struct ZoningModeInfo {
	ZoningEvaluationMode mode;
	StringID str;
	ToolbarIcon icon; ///< The picture for the buttons, \c ToolbarIcon::End for none.
	const char *param;
	bool debug;

	ZoningModeInfo(ZoningEvaluationMode mode, StringID str, ToolbarIcon icon) : mode(mode), str(str), icon(icon), param(""), debug(false) {}
	ZoningModeInfo(ZoningEvaluationMode mode, const char *param, bool debug = true) : mode(mode), str(STR_JUST_RAW_STRING), icon(ToolbarIcon::Debug), param(param), debug(debug) {}
};

static const std::initializer_list<ZoningModeInfo> _zone_modes = {
	ZoningModeInfo(ZEM_NOTHING,          STR_ZONING_NO_ZONING,      ToolbarIcon::End),
	ZoningModeInfo(ZEM_AUTHORITY,        STR_ZONING_AUTHORITY,      ToolbarIcon::ZoneAuthority),
	ZoningModeInfo(ZEM_CAN_BUILD,        STR_ZONING_CAN_BUILD,      ToolbarIcon::ZoneNoBuild),
	ZoningModeInfo(ZEM_STA_CATCH,        STR_ZONING_STA_CATCH,      ToolbarIcon::ZoneCatch),
	ZoningModeInfo(ZEM_STA_CATCH_WIN,    STR_ZONING_STA_CATCH_OPEN, ToolbarIcon::ZoneCatchOpen),
	ZoningModeInfo(ZEM_BUL_UNSER,        STR_ZONING_BUL_UNSER,      ToolbarIcon::ZoneBuildings),
	ZoningModeInfo(ZEM_IND_UNSER,        STR_ZONING_IND_UNSER,      ToolbarIcon::ZoneIndustries),
	ZoningModeInfo(ZEM_TRACERESTRICT,    STR_ZONING_TRACERESTRICT,  ToolbarIcon::ZoneSignals),
	ZoningModeInfo(ZEM_2x2_GRID,         STR_ZONING_2x2_GRID,       ToolbarIcon::ZoneGrid2),
	ZoningModeInfo(ZEM_3x3_GRID,         STR_ZONING_3x3_GRID,       ToolbarIcon::ZoneGrid3),
	ZoningModeInfo(ZEM_ONE_WAY_ROAD,     STR_ZONING_ONE_WAY_ROAD,   ToolbarIcon::OneWay),

	ZoningModeInfo(ZEM_DBG_WATER_FLOOD,   "Debug: Flooding"),
	ZoningModeInfo(ZEM_DBG_WATER_REGION,  "Debug: Water regions"),
	ZoningModeInfo(ZEM_DBG_TROPIC_ZONE,   "Debug: Tropic zones"),
	ZoningModeInfo(ZEM_DBG_ANIMATED_TILE, "Debug: Animated tiles"),
};

static const ZoningModeInfo &ZoningEvaluationModeToInfo(ZoningEvaluationMode ev_mode)
{
	for (const ZoningModeInfo &info : _zone_modes) {
		if (info.mode == ev_mode) return info;
	}
	NOT_REACHED();
}

/**
 * Get the words for what a button holds.
 * @param preset What it holds.
 * @return One name or both, the outer border first.
 */
static std::string GetZoningPresetName(const Zoning &preset)
{
	auto name = [](ZoningEvaluationMode mode) {
		const ZoningModeInfo &info = ZoningEvaluationModeToInfo(mode);
		return GetString(info.str, info.param);
	};
	if (preset.outer == ZEM_NOTHING && preset.inner == ZEM_NOTHING) return GetString(STR_ZONING_OFF);
	if (preset.inner == ZEM_NOTHING) return name(preset.outer);
	if (preset.outer == ZEM_NOTHING) return name(preset.inner);
	return fmt::format("{} + {}", name(preset.outer), name(preset.inner));
}

struct ZoningWindow : public Window {
	static constexpr Colour PRESSED_LINE{190, 140, 50}; ///< The short line for nothing on the pressed button.

	ZoningWindow(WindowDesc &desc, int window_number)
			: Window(desc)
	{
		this->InitNested(window_number);
		this->InvalidateData();
	}

	static inline bool IsDebugEnabled()
	{
		return HasBit(_misc_debug_flags, MDF_ZONING_DEBUG_MODES);
	}

	void OnPaint() override
	{
		this->DrawWidgets();
	}

	/**
	 * Draw one of the two pictures of a button. Nothing is a short line.
	 * @param r The place, half of the button.
	 * @param mode What the picture stands for.
	 * @param pressed Whether the button is pressed.
	 */
	void DrawPresetPicture(const Rect &r, ZoningEvaluationMode mode, bool pressed) const
	{
		if (SpriteID icon = GetSharpIcon(ZoningEvaluationModeToInfo(mode).icon, ScaleGUITrad(TRADITIONAL_ICON_SIZE)); icon != 0) {
			DrawSpriteIgnorePadding(icon, PAL_NONE, r, {AlignmentH::Centre, AlignmentV::Middle});
			return;
		}

		const Dimension size(ScaleGUITrad(7), std::max(1, ScaleGUITrad(4) / 3));
		const Point pt = GetAlignedPosition(r, size, {AlignmentH::Centre, AlignmentV::Middle});
		const Rect line{pt.x, pt.y, pt.x + static_cast<int>(size.width) - 1, pt.y + static_cast<int>(size.height) - 1};
		if (HasLightLook()) {
			GfxBlendRect(line, pressed ? PRESSED_LINE : GetLightShades(Colours::Grey).button_line);
		} else {
			GfxFillRect(line, GetColourGradient(Colours::Grey, Shade::Dark));
		}
	}

	/**
	 * Draw one of the four buttons: above what the outer borders show, below the inner ones. Without the file with the icons it shows its number.
	 * @param r The place.
	 * @param number The button, from 0 on.
	 */
	void DrawPreset(const Rect &r, uint8_t number) const
	{
		const bool pressed = number == _zoning_preset;
		if (HasLightLook()) {
			const LightShades &shades = GetLightShades(Colours::Grey);
			DrawRoundedBox(r, pressed ? LIGHT_GOLD : shades.button, pressed ? LIGHT_GOLD_LINE : shades.button_line, GetLightHairWidth(), GetLightButtonRadius());
		} else {
			DrawFrameRect(r, Colours::Grey, pressed ? FrameFlag::Lowered : FrameFlags{});
		}

		if (GetSharpIcon(ToolbarIcon::ZoneCatch, ScaleGUITrad(TRADITIONAL_ICON_SIZE)) == 0) {
			DrawString(r.CentreToHeight(GetCharacterHeight(FontSize::Normal)), GetString(STR_JUST_INT, number + 1), TextColour::Black, {AlignmentH::Centre, AlignmentV::Top});
			return;
		}
		const Zoning &preset = _zoning_presets[number];
		this->DrawPresetPicture(r.WithHeight(r.Height() / 2), preset.outer, pressed);
		this->DrawPresetPicture(r.WithHeight(r.Height() / 2, true), preset.inner, pressed);
	}

	void DrawWidget(const Rect &r, WidgetID widget) const override
	{
		if (IsInsideBS(widget, ZTW_PRESET_BEGIN, ZONING_PRESET_COUNT)) this->DrawPreset(r, static_cast<uint8_t>(widget - ZTW_PRESET_BEGIN));
	}

	std::vector<uint16_t> GetWidgetKeys(WidgetID widget) const override
	{
		return IsInsideBS(widget, ZTW_PRESET_BEGIN, ZONING_PRESET_COUNT) ? GetHotkeyKeys("global", "next_zoning") : std::vector<uint16_t>{};
	}

	bool OnTooltip([[maybe_unused]] Point pt, WidgetID widget, TooltipCloseCondition close_cond) override
	{
		if (!IsInsideBS(widget, ZTW_PRESET_BEGIN, ZONING_PRESET_COUNT)) return false;
		std::string name = GetZoningPresetName(_zoning_presets[widget - ZTW_PRESET_BEGIN]);
		GuiShowTooltips(this, _tooltip_keys.empty() ? GetEncodedRawString(name) : GetEncodedString(STR_ZONING_PRESET_TOOLTIP, name), close_cond);
		return true;
	}

	void ShowZoningDropDown(WidgetID widget, ZoningEvaluationMode current)
	{
		DropDownList list;
		for (const ZoningModeInfo &info : _zone_modes) {
			if (info.debug && !IsDebugEnabled()) continue;
			list.push_back(MakeDropDownListStringItem(GetString(info.str, info.param), info.mode, false));
		}
		ShowDropDownList(this, std::move(list), current, widget);
	}

	void OnClick(Point pt, WidgetID widget, int click_count) override
	{
		if (IsInsideBS(widget, ZTW_PRESET_BEGIN, ZONING_PRESET_COUNT)) {
			/* One of them is always pressed. */
			const uint8_t preset = static_cast<uint8_t>(widget - ZTW_PRESET_BEGIN);
			if (preset == _zoning_preset) return;
			SetZoningPreset(preset);
			SndClickBeep();
			return;
		}

		switch (widget) {
			case ZTW_OUTER_DROPDOWN:
				this->ShowZoningDropDown(ZTW_OUTER_DROPDOWN, _zoning.outer);
				break;

			case ZTW_INNER_DROPDOWN:
				this->ShowZoningDropDown(ZTW_INNER_DROPDOWN, _zoning.inner);
				break;
		}
	}

	void OnDropdownSelect(WidgetID widget, int index, int) override
	{
		switch(widget) {
			case ZTW_OUTER_DROPDOWN:
				SetZoningMode(false, (ZoningEvaluationMode)index);
				break;

			case ZTW_INNER_DROPDOWN:
				SetZoningMode(true, (ZoningEvaluationMode)index);
				break;
		}
	}

	std::string GetWidgetString(WidgetID widget, StringID stringid) const override
	{
		switch (widget) {
			case ZTW_OUTER_DROPDOWN:
			case ZTW_INNER_DROPDOWN: {
				const ZoningModeInfo &info = ZoningEvaluationModeToInfo(widget == ZTW_OUTER_DROPDOWN ? _zoning.outer : _zoning.inner);
				return GetString(info.str, info.param);
			}

			default:
				return this->Window::GetWidgetString(widget, stringid);
		}
	}

	void UpdateWidgetSize(WidgetID widget, Dimension &size, const Dimension &padding, Dimension &fill, Dimension &resize) override
	{
		switch (widget) {
			case ZTW_OUTER_DROPDOWN:
			case ZTW_INNER_DROPDOWN:
				for (const ZoningModeInfo &info : _zone_modes) {
					size = maxdim(size, GetStringBoundingBox(GetString(info.str, info.param)));
				}
				break;

			default:
				return;
		}
		size.width += padding.width;
		size.height = GetCharacterHeight(FontSize::Normal) + WidgetDimensions::scaled.dropdowntext.Vertical();
	}
};

static constexpr NWidgetPart _nested_zoning_widgets[] = {
	NWidget(NWID_HORIZONTAL),
		NWidget(WWT_CLOSEBOX, Colours::Grey),
		NWidget(WWT_CAPTION, Colours::Grey, ZTW_CAPTION), SetStringTip(STR_ZONING_TOOLBAR, STR_TOOLTIP_WINDOW_TITLE_DRAG_THIS),
		NWidget(WWT_SHADEBOX, Colours::Grey),
		NWidget(WWT_STICKYBOX, Colours::Grey),
	EndContainer(),

	/* Labels and boxes stand in the middle of the upper and the lower half, like the pictures on the buttons. */
	NWidget(WWT_PANEL, Colours::Grey),
		NWidget(NWID_HORIZONTAL), SetPadding(3, 10, 3, 5), SetPIP(0, 9, 0),
			NWidget(NWID_HORIZONTAL), SetPIP(0, 3, 0),
				NWidget(WWT_EMPTY, Colours::Grey, ZTW_PRESET_BEGIN), SetMinimalSize(29, 48), SetFill(0, 1),
				NWidget(WWT_EMPTY, Colours::Grey, ZTW_PRESET_BEGIN + 1), SetMinimalSize(29, 48), SetFill(0, 1),
				NWidget(WWT_EMPTY, Colours::Grey, ZTW_PRESET_BEGIN + 2), SetMinimalSize(29, 48), SetFill(0, 1),
				NWidget(WWT_EMPTY, Colours::Grey, ZTW_PRESET_BEGIN + 3), SetMinimalSize(29, 48), SetFill(0, 1),
			EndContainer(),
			NWidget(NWID_VERTICAL),
				NWidget(WWT_TEXT, Colours::Invalid), SetStringTip(STR_ZONING_OUTER, STR_ZONING_OUTER_INFO), SetResize(1, 0), SetFill(0, 1),
				NWidget(WWT_TEXT, Colours::Invalid), SetStringTip(STR_ZONING_INNER, STR_ZONING_INNER_INFO), SetResize(1, 0), SetFill(0, 1),
			EndContainer(),
			NWidget(NWID_VERTICAL),
				NWidget(NWID_SPACER), SetMinimalSize(0, 2), SetFill(0, 1),
				NWidget(WWT_DROPDOWN, Colours::Grey, ZTW_OUTER_DROPDOWN), SetFill(1, 0),
				NWidget(NWID_SPACER), SetMinimalSize(0, 2), SetFill(0, 1),
				NWidget(NWID_SPACER), SetMinimalSize(0, 2), SetFill(0, 1),
				NWidget(WWT_DROPDOWN, Colours::Grey, ZTW_INNER_DROPDOWN), SetFill(1, 0),
				NWidget(NWID_SPACER), SetMinimalSize(0, 2), SetFill(0, 1),
			EndContainer(),
		EndContainer(),
	EndContainer()
};
static_assert(ZONING_PRESET_COUNT == 4, "The window has four buttons");

static WindowDesc _zoning_desc (__FILE__, __LINE__,
	WindowPosition::Center, "zoning_gui", 0, 0,
	WindowClass::ZoningToolbar, WindowClass::None,
	{},
	_nested_zoning_widgets
);

void ShowZoningToolbar()
{
	AllocateWindowDescFront<ZoningWindow>(_zoning_desc, 0);
}

/** Press the button after the pressed one, and after the last one the first. Where the toolbar cannot be seen, a label at the mouse says what the map shows now. */
void SwitchToNextZoningPreset()
{
	SetZoningPreset((_zoning_preset + 1) % ZONING_PRESET_COUNT);

	const Window *toolbar = FindWindowById(WindowClass::ZoningToolbar, 0);
	if (toolbar == nullptr || toolbar->IsShaded()) GuiShowTooltips(GetMainWindow(), GetEncodedRawString(GetZoningPresetName(_zoning_presets[_zoning_preset])), TooltipCloseCondition::Timed);
}

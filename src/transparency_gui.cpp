/*
 * This file is part of OpenTTD.
 * OpenTTD is free software; you can redistribute it and/or modify it under the terms of the GNU General Public License as published by the Free Software Foundation, version 2.
 * OpenTTD is distributed in the hope that it will be useful, but WITHOUT ANY WARRANTY; without even the implied warranty of MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.
 * See the GNU General Public License for more details. You should have received a copy of the GNU General Public License along with OpenTTD. If not, see <https://www.gnu.org/licenses/old-licenses/gpl-2.0>.
 */

/** @file transparency_gui.cpp What can be seen through: the two states that the player switches between, and the window with their choices. */

#include "stdafx.h"
#include "hotkeys.h"
#include "window_gui.h"
#include "light_look.h"
#include "transparency.h"
#include "sound_func.h"
#include "strings_func.h"
#include "toolbar_icons.h"
#include "window_func.h"
#include "zoom_func.h"

#include "widgets/transparency_widget.h"

#include "table/sprites.h"
#include "table/strings.h"

#include "safeguards.h"

TransparencyOptions _transparency_opt;
TransparencyOptions _invisibility_opt;
TransparencyState _transparency_state; ///< The state that the player looks at the map in. Kept in the configuration file, like the choices of both states.
TransparencyChoices _normal_choices; ///< What #TransparencyState::Normal remembers.
TransparencyChoices _see_through_choices; ///< What #TransparencyState::SeeThrough remembers.
DisplayOptions _display_opt; ///< What do we want to draw/do?
uint8_t _extra_display_opt;
StationFacilities _facility_display_opt; ///< What station facilities to draw.

/**
 * Get what a state remembers.
 * @param state The state.
 * @return Its choices.
 */
TransparencyChoices &GetTransparencyChoices(TransparencyState state)
{
	return state == TransparencyState::SeeThrough ? _see_through_choices : _normal_choices;
}

/** The configuration has been read. */
void PostTransparencyOptionLoad()
{
	const TransparencyChoices &choices = GetTransparencyChoices(_transparency_state);
	_transparency_opt = choices.transparent;
	_invisibility_opt = choices.invisible;
}

/** Draw the map with the choices of the present state. To be called whenever they or the state have changed. */
static void ApplyTransparencyChoices()
{
	const TransparencyOptions transparent = _transparency_opt;
	const TransparencyOptions invisible = _invisibility_opt;
	PostTransparencyOptionLoad();

	if ((transparent ^ _transparency_opt).Test(TransparencyOption::Tunnels)) {
		extern void UpdateAllVehiclesIsDrawn();
		UpdateAllVehiclesIsDrawn();
	}
	if ((transparent ^ _transparency_opt).Test(TransparencyOption::Trees) || (invisible ^ _invisibility_opt).Test(TransparencyOption::Trees)) {
		extern void MarkAllViewportMapLandscapesDirty();
		MarkAllViewportMapLandscapesDirty();
	}
	MarkWholeScreenDirty();
}

/**
 * How are things of a kind drawn in a state?
 * @param state The state.
 * @param to The kind.
 * @return The look of them.
 */
TransparencyLook GetTransparencyLook(TransparencyState state, TransparencyOption to)
{
	const TransparencyChoices &choices = GetTransparencyChoices(state);
	if (!choices.transparent.Test(to)) return TransparencyLook::Solid;
	return CanBeInvisible(to) && choices.invisible.Test(to) ? TransparencyLook::Invisible : TransparencyLook::SeeThrough;
}

/**
 * Choose how things of a kind are drawn in a state.
 * @param state The state, which need not be the present one.
 * @param to The kind.
 * @param look The look of them.
 */
void SetTransparencyLook(TransparencyState state, TransparencyOption to, TransparencyLook look)
{
	TransparencyChoices &choices = GetTransparencyChoices(state);
	choices.transparent.Set(to, look != TransparencyLook::Solid);
	choices.invisible.Set(to, look == TransparencyLook::Invisible);
	ApplyTransparencyChoices();
}

/**
 * Look at the map in a certain state. No choice changes with that.
 * @param state The state.
 */
void SwitchTransparencyState(TransparencyState state)
{
	_transparency_state = state;
	ApplyTransparencyChoices();
}

/** Look at the map in the other state. */
void ToggleTransparencyState()
{
	SwitchTransparencyState(_transparency_state == TransparencyState::Normal ? TransparencyState::SeeThrough : TransparencyState::Normal);
}

/**
 * Make things of a kind solid in the present state, or as they were before that: see-through or invisible.
 * @param to The kind.
 */
void ToggleTransparency(TransparencyOption to)
{
	GetTransparencyChoices(_transparency_state).transparent.Flip(to);
	ApplyTransparencyChoices();
}

/**
 * Make things of a kind invisible in the present state, or solid if they are invisible.
 * @param to The kind.
 */
void ToggleInvisibilityWithTransparency(TransparencyOption to)
{
	SetTransparencyLook(_transparency_state, to, GetTransparencyLook(_transparency_state, to) == TransparencyLook::Invisible ? TransparencyLook::Solid : TransparencyLook::Invisible);
}

/** The pictures and the names of the kinds, in the order of #TransparencyOption. */
static constexpr std::pair<SpriteID, StringID> _transparency_kinds[] = {
	{SPR_IMG_SIGN,         STR_TRANSPARENCY_SIGNS},
	{SPR_IMG_PLANTTREES,   STR_TRANSPARENCY_TREES},
	{SPR_IMG_TOWN,         STR_TRANSPARENCY_HOUSES},
	{SPR_IMG_INDUSTRY,     STR_TRANSPARENCY_INDUSTRIES},
	{SPR_IMG_COMPANY_LIST, STR_TRANSPARENCY_BUILDINGS},
	{SPR_IMG_BRIDGE,       STR_TRANSPARENCY_BRIDGES},
	{SPR_IMG_TRANSMITTER,  STR_TRANSPARENCY_STRUCTURES},
	{SPR_BUILD_X_ELRAIL,   STR_TRANSPARENCY_CATENARY},
	{SPR_IMG_TRAINLIST,    STR_TRANSPARENCY_LOADING},
	{SPR_IMG_ROAD_TUNNEL,  STR_TRANSPARENCY_TUNNELS},
};
static_assert(std::size(_transparency_kinds) == to_underlying(TransparencyOption::Invalid));

/** The names of the hotkeys that switch each kind of thing between solid and see-through. */
static constexpr std::string_view _transparency_hotkeys[] = {
	"transparency_signs", "transparency_trees", "transparency_houses", "transparency_industries", "transparency_buildings",
	"transparency_bridges", "transparency_structures", "transparency_catenary", "transparency_loading", "transparency_tunnels",
};
static_assert(std::size(_transparency_hotkeys) == std::size(_transparency_kinds));

/** The two states below each other. In each row every picture looks like the things on the map will: solid, see-through or gone. */
class TransparenciesWindow : public Window
{
	static constexpr WidgetID KINDS = to_underlying(TransparencyOption::Invalid); ///< Number of pictures in a row.
	static constexpr Colour ACTIVE_ROW{255, 241, 205}; ///< Ground of the row of the present state.
	static constexpr Colour GLASS{214, 231, 249}; ///< Ground of a picture that can be seen through.
	static constexpr Colour GLASS_LINE{134, 176, 220}; ///< Line around it.
	static constexpr Colour GONE_LINE{134, 150, 128}; ///< Broken line around the place of an invisible one.

	/**
	 * Get the state that a widget belongs to.
	 * @param widget The widget.
	 * @return The state, or \c std::nullopt if it belongs to none.
	 */
	static std::optional<TransparencyState> GetState(WidgetID widget)
	{
		if (widget == WID_TT_NORMAL_ROW || widget == WID_TT_NORMAL || IsInsideBS(widget, WID_TT_NORMAL_BEGIN, KINDS)) return TransparencyState::Normal;
		if (widget == WID_TT_SEE_THROUGH_ROW || widget == WID_TT_SEE_THROUGH || IsInsideBS(widget, WID_TT_SEE_THROUGH_BEGIN, KINDS)) return TransparencyState::SeeThrough;
		return std::nullopt;
	}

	/**
	 * Get the kind of things that a picture stands for.
	 * @param widget The widget.
	 * @return The kind, or #TransparencyOption::Invalid if it is no picture.
	 */
	static TransparencyOption GetKind(WidgetID widget)
	{
		for (WidgetID begin : {WID_TT_NORMAL_BEGIN, WID_TT_SEE_THROUGH_BEGIN}) {
			if (IsInsideBS(widget, begin, KINDS)) return static_cast<TransparencyOption>(widget - begin);
		}
		return TransparencyOption::Invalid;
	}

	/**
	 * Get the picture and the name of a state.
	 * @param state The state.
	 * @return Both of them.
	 */
	static std::pair<SpriteID, StringID> GetHead(TransparencyState state)
	{
		if (state == TransparencyState::Normal) return {GetButtonPicture(ToolbarIcon::House, SPR_IMG_TOWN), STR_TRANSPARENCY_STATE_NORMAL};
		return {GetButtonPicture(ToolbarIcon::HouseGlass, SPR_IMG_TOWN), STR_TRANSPARENCY_STATE_SEE_THROUGH};
	}

	/**
	 * Get the size of the pictures.
	 * @return Width and height in pixels of an icon that would fill its place.
	 */
	static uint GetIconSize() { return ScaleGUITrad(TRADITIONAL_ICON_SIZE); }

	/**
	 * Draw the button that switches to a state.
	 * @param r The place.
	 * @param state The state.
	 */
	void DrawHead(const Rect &r, TransparencyState state) const
	{
		const auto &[sprite, name] = GetHead(state);
		const bool active = state == _transparency_state;
		const bool rtl = _current_text_dir == TD_RTL;
		const int gap = ScaleGUITrad(4);
		const Rect picture = r.Indent(gap, rtl).WithWidth(GetIconSize(), rtl);
		const Rect text = r.Indent(2 * gap + GetIconSize(), rtl).Indent(gap, !rtl);

		if (HasLightLook()) {
			const LightShades &shades = GetLightShades(Colours::DarkGreen);
			DrawRoundedBox(r, active ? LIGHT_GOLD : shades.button, active ? LIGHT_GOLD_LINE : shades.button_line, GetLightHairWidth(), GetLightButtonRadius());
			DrawSpriteIgnorePadding(GetButtonIcon(sprite, GetIconSize()), PAL_NONE, picture, {AlignmentH::Centre, AlignmentV::Middle});
			DrawLightText(text, TextColour::Black, GetString(name), {AlignmentH::Start, AlignmentV::Middle});
		} else {
			DrawFrameRect(r, Colours::DarkGreen, active ? FrameFlag::Lowered : FrameFlags{});
			DrawSpriteIgnorePadding(GetButtonIcon(sprite, GetIconSize()), PAL_NONE, picture, {AlignmentH::Centre, AlignmentV::Middle});
			DrawString(text.CentreToHeight(GetCharacterHeight(FontSize::Normal)), name, active ? TextColour::White : TextColour::Black);
		}
	}

	/**
	 * Draw one kind of things the way they are drawn on the map.
	 * @param r The place.
	 * @param state The state.
	 * @param to The kind.
	 */
	void DrawKind(const Rect &r, TransparencyState state, TransparencyOption to) const
	{
		const TransparencyLook look = GetTransparencyLook(state, to);
		const SpriteID sprite = to == TransparencyOption::Catenary ? GetButtonPicture(ToolbarIcon::Catenary, SPR_BUILD_X_ELRAIL) : _transparency_kinds[to_underlying(to)].first;
		const SpriteID icon = GetButtonIcon(sprite, GetIconSize());
		const Alignment centre{AlignmentH::Centre, AlignmentV::Middle};

		if (!HasLightLook()) {
			DrawFrameRect(r, Colours::DarkGreen, look == TransparencyLook::Solid ? FrameFlags{} : FrameFlag::Lowered);
			DrawSpriteIgnorePadding(icon, PAL_NONE, r, centre);
			if (look == TransparencyLook::Invisible) GfxFillRect(r.Shrink(WidgetDimensions::scaled.bevel), GetColourGradient(Colours::DarkGreen, Shade::Darker), FillRectMode::Checker);
			return;
		}

		const int hair = GetLightHairWidth();
		const Rect place = r.Shrink(hair);
		Colour ground = state == _transparency_state ? ACTIVE_ROW : GetLightShades(Colours::DarkGreen).ground;
		if (look == TransparencyLook::SeeThrough) {
			ground = GLASS;
			DrawRoundedBox(place, GLASS, GLASS_LINE, hair, GetLightButtonRadius());
		}
		DrawSpriteIgnorePadding(icon, PAL_NONE, r, centre);
		if (look == TransparencyLook::Solid) return;

		/* What is left of the picture: nearly half of it, or only a trace. */
		ground.a = look == TransparencyLook::SeeThrough ? 138 : 222;
		GfxBlendRect(place.Shrink(GetLightButtonRadius() / 2), ground);
		if (look == TransparencyLook::Invisible) {
			const int width = GetLightLineWidth();
			const Rect line = place.Shrink(width / 2);
			const Point corners[] = {{line.left, line.top}, {line.right, line.top}, {line.right, line.bottom}, {line.left, line.bottom}, {line.left, line.top}};
			DrawSmoothLine(corners, GONE_LINE, 10 * width, ScaleGUITrad(3));
		}
	}

public:
	TransparenciesWindow(WindowDesc &desc, int window_number) : Window(desc)
	{
		this->InitNested(window_number);
	}

	void UpdateWidgetSize(WidgetID widget, Dimension &size, [[maybe_unused]] const Dimension &padding, [[maybe_unused]] Dimension &fill, [[maybe_unused]] Dimension &resize) override
	{
		if (widget != WID_TT_NORMAL && widget != WID_TT_SEE_THROUGH) return;

		uint text = 0;
		for (TransparencyState state : EnumRange(TransparencyState::End)) text = std::max(text, GetStringBoundingBox(GetHead(state).second).width);
		size.width = std::max(size.width, text + GetIconSize() + ScaleGUITrad(14));
	}

	void DrawWidget(const Rect &r, WidgetID widget) const override
	{
		const std::optional<TransparencyState> state = GetState(widget);
		if (!state.has_value()) return;

		if (const TransparencyOption to = GetKind(widget); to != TransparencyOption::Invalid) {
			this->DrawKind(r, *state, to);
		} else if (widget == WID_TT_NORMAL || widget == WID_TT_SEE_THROUGH) {
			this->DrawHead(r, *state);
		} else if (*state == _transparency_state && HasLightLook()) {
			DrawRoundedBox(r, ACTIVE_ROW, LIGHT_GOLD_LINE, GetLightLineWidth(), GetLightRadius());
		}
	}

	std::vector<uint16_t> GetWidgetKeys(WidgetID widget) const override
	{
		if (widget == WID_TT_NORMAL || widget == WID_TT_SEE_THROUGH) return GetGlobalHotkeys().GetKeys("toggle_transparency");
		/* The keys change the state that is on, so only its pictures name them. */
		const TransparencyOption to = GetKind(widget);
		if (to == TransparencyOption::Invalid || GetState(widget) != _transparency_state) return {};
		return GetGlobalHotkeys().GetKeys(_transparency_hotkeys[to_underlying(to)]);
	}

	bool OnTooltip([[maybe_unused]] Point pt, WidgetID widget, TooltipCloseCondition close_cond) override
	{
		const std::optional<TransparencyState> state = GetState(widget);
		if (!state.has_value()) return false;

		if (const TransparencyOption to = GetKind(widget); to != TransparencyOption::Invalid) {
			static constexpr StringID looks[] = {STR_TRANSPARENCY_LOOK_SOLID, STR_TRANSPARENCY_LOOK_SEE_THROUGH, STR_TRANSPARENCY_LOOK_INVISIBLE};
			GuiShowTooltips(this, GetEncodedString(STR_TRANSPARENCY_LOOK, _transparency_kinds[to_underlying(to)].second, looks[to_underlying(GetTransparencyLook(*state, to))]), close_cond);
		} else {
			GuiShowTooltips(this, GetEncodedString(STR_TRANSPARENCY_STATE_TOOLTIP), close_cond);
		}
		return true;
	}

	void OnClick([[maybe_unused]] Point pt, WidgetID widget, [[maybe_unused]] int click_count) override
	{
		const std::optional<TransparencyState> state = GetState(widget);
		if (!state.has_value()) return;

		if (const TransparencyOption to = GetKind(widget); to != TransparencyOption::Invalid) {
			/* From solid to see-through, then invisible, and solid again. */
			switch (GetTransparencyLook(*state, to)) {
				case TransparencyLook::Solid: SetTransparencyLook(*state, to, TransparencyLook::SeeThrough); break;
				case TransparencyLook::SeeThrough: SetTransparencyLook(*state, to, CanBeInvisible(to) ? TransparencyLook::Invisible : TransparencyLook::Solid); break;
				case TransparencyLook::Invisible: SetTransparencyLook(*state, to, TransparencyLook::Solid); break;
			}
		} else if (widget == WID_TT_NORMAL || widget == WID_TT_SEE_THROUGH) {
			SwitchTransparencyState(*state);
		} else {
			return;
		}
		SndClickBeep();
	}

	Point OnInitialPosition(int16_t sm_width, int16_t sm_height, int window_number) override
	{
		Point pt = GetToolbarAlignedWindowPosition(sm_width);
		pt.y += 2 * (sm_height - this->GetWidget<NWidgetBase>(WID_TT_SEE_THROUGH_ROW)->current_y);
		return pt;
	}
};

/**
 * Make the row of a state: a button that switches to it, and a picture for every kind of things.
 * @param head The button.
 * @param first The first picture.
 * @return The row.
 */
static std::unique_ptr<NWidgetBase> MakeTransparencyRow(WidgetID head, WidgetID first)
{
	static constexpr int HEIGHT = 21; // At an interface size of 100%, like the widths.

	auto row = std::make_unique<NWidgetHorizontal>();
	auto add = [&row](WidgetID widget, int width) {
		auto leaf = std::make_unique<NWidgetLeaf>(WWT_EMPTY, Colours::DarkGreen, widget, WidgetData{}, STR_NULL);
		leaf->SetMinimalSize(width, HEIGHT);
		row->Add(std::move(leaf));
	};
	add(head, 0);
	row->Add(std::make_unique<NWidgetSpacer>(3, 0));
	for (WidgetID i = 0; i < to_underlying(TransparencyOption::Invalid); i++) add(first + i, static_cast<TransparencyOption>(i) == TransparencyOption::Bridges ? 43 : 22);
	return row;
}

static constexpr std::initializer_list<NWidgetPart> _nested_transparency_widgets = {
	NWidget(NWID_HORIZONTAL),
		NWidget(WWT_CLOSEBOX, Colours::DarkGreen),
		NWidget(WWT_CAPTION, Colours::DarkGreen), SetStringTip(STR_TRANSPARENCY_CAPTION, STR_TOOLTIP_WINDOW_TITLE_DRAG_THIS),
		NWidget(WWT_STICKYBOX, Colours::DarkGreen),
	EndContainer(),
	NWidget(WWT_PANEL, Colours::DarkGreen),
		NWidget(NWID_VERTICAL), SetPIP(0, 1, 0), SetPadding(2),
			NWidget(WWT_PANEL, Colours::DarkGreen, WID_TT_NORMAL_ROW),
				NWidget(NWID_VERTICAL), SetPadding(2),
					NWidgetFunction([] { return MakeTransparencyRow(WID_TT_NORMAL, WID_TT_NORMAL_BEGIN); }),
				EndContainer(),
			EndContainer(),
			NWidget(WWT_PANEL, Colours::DarkGreen, WID_TT_SEE_THROUGH_ROW),
				NWidget(NWID_VERTICAL), SetPadding(2),
					NWidgetFunction([] { return MakeTransparencyRow(WID_TT_SEE_THROUGH, WID_TT_SEE_THROUGH_BEGIN); }),
				EndContainer(),
			EndContainer(),
		EndContainer(),
	EndContainer(),
};

static WindowDesc _transparency_desc(__FILE__, __LINE__,
	WindowPosition::Manual, "toolbar_transparency", 0, 0,
	WindowClass::TransparencyToolbar, WindowClass::None,
	{},
	_nested_transparency_widgets
);

/**
 * Show the transparency toolbar.
 */
void ShowTransparencyToolbar()
{
	AllocateWindowDescFront<TransparenciesWindow>(_transparency_desc, 0);
}

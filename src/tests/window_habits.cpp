/*
 * This file is part of OpenTTD.
 * OpenTTD is free software; you can redistribute it and/or modify it under the terms of the GNU General Public License as published by the Free Software Foundation, version 2.
 * OpenTTD is distributed in the hope that it will be useful, but WITHOUT ANY WARRANTY; without even the implied warranty of MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.
 * See the GNU General Public License for more details. You should have received a copy of the GNU General Public License along with OpenTTD. If not, see <https://www.gnu.org/licenses/old-licenses/gpl-2.0>.
 */

/** @file window_habits.cpp Tests for how the windows behave for somebody who has never changed a setting, and for the buttons of the window with the map. */

#include "../stdafx.h"

#include "../3rdparty/catch2/catch.hpp"

#include "mock_environment.h"

#include "../settings_internal.h"
#include "../settings_type.h"
#include "../window_gui.h"
#include "../widgets/smallmap_widget.h"

#include "../safeguards.h"

extern std::vector<WindowDesc*> *_window_descs;

static int32_t GetStandard(std::string_view name)
{
	const SettingDesc *setting = GetSettingFromName(name);
	REQUIRE(setting != nullptr);
	return setting->AsIntSetting()->GetDefaultValue();
}

TEST_CASE("Habits - the land follows the hand, a right click closes a window, and the map opens centred")
{
	CHECK(GetStandard("gui.scroll_mode") == to_underlying(ViewportScrollMode::MapRMB));
	CHECK(GetStandard("gui.right_click_wnd_close") == to_underlying(RightClickClose::YesExceptSticky));
	CHECK(GetStandard("gui.smallmap_keep_place") == 0);
}

class SmallmapButtonsTestsFixture {
	MockEnvironment &mock = MockEnvironment::Instance();
};

TEST_CASE_METHOD(SmallmapButtonsTestsFixture, "Map window - the buttons stand in one column or in two, without a gap in either")
{
	static constexpr WidgetID UPPER[] = {WID_SM_ZOOM_IN, WID_SM_ZOOM_OUT, WID_SM_CENTERMAP, WID_SM_KEEP_PLACE, WID_SM_TOGGLETOWNNAME};
	static constexpr WidgetID LOWER[] = {WID_SM_LINKSTATS, WID_SM_ROUTES, WID_SM_VEGETATION, WID_SM_OWNERS, WID_SM_CONTOUR, WID_SM_VEHICLES, WID_SM_INDUSTRIES};
	static constexpr uint COUNT = std::size(UPPER) + std::size(LOWER);

	const auto desc = std::ranges::find_if(*_window_descs, [](const WindowDesc *wd) { return wd->ini_key != nullptr && std::string_view{wd->ini_key} == "smallmap"; });
	REQUIRE(desc != _window_descs->end());
	NWidgetStacked *shade_select = nullptr;
	const std::unique_ptr<NWidgetBase> root = MakeWindowNWidgetTree((*desc)->nwid_parts, &shade_select);
	WidgetLookup lookup;
	root->FillWidgetLookup(lookup);
	const auto get = [&](WidgetID widget) {
		const auto it = lookup.find(widget);
		REQUIRE(it != lookup.end());
		return it->second;
	};

	NWidgetBase *buttons = get(WID_SM_KEEP_PLACE)->parent;
	for (WidgetID widget : UPPER) REQUIRE(get(widget)->parent == buttons);
	for (WidgetID widget : LOWER) REQUIRE(get(widget)->parent == buttons);

	/* The buttons ask a window for nothing of their own, so any will do. */
	static constexpr NWidgetPart widgets[] = { NWidget(WWT_PANEL, Colours::Grey), EndContainer() };
	static WindowDesc plain_desc(__FILE__, __LINE__, WindowPosition::Manual, nullptr, 10, 10, WindowClass::SmallMap, WindowClass::None, {}, widgets);
	class PlainWindow : public Window { public: PlainWindow() : Window(plain_desc) {} };
	PlainWindow *window = new PlainWindow();
	for (std::span<const WidgetID> half : {std::span<const WidgetID>(UPPER), std::span<const WidgetID>(LOWER)}) {
		for (WidgetID widget : half) {
			NWidgetResizeBase *button = dynamic_cast<NWidgetResizeBase *>(get(widget));
			REQUIRE(button != nullptr);
			button->SetToolbarMinimalSize(0);
			button->SetMinimalSizeAbsolute(22, 22);
		}
	}
	buttons->SetupSmallestSize(window);
	window->Window::Close();
	Window::DeleteClosedWindows();
	const int width = get(WID_SM_KEEP_PLACE)->smallest_x;
	const int height = get(WID_SM_KEEP_PLACE)->smallest_y;
	REQUIRE(width == 22);
	REQUIRE(height == 22);
	REQUIRE(buttons->smallest_x == 2U * width);
	REQUIRE(buttons->smallest_y == COUNT / 2 * height);

	for (uint room : {buttons->smallest_y, buttons->smallest_y + 1, COUNT * height - 1, COUNT * height, COUNT * height + 50}) {
		CAPTURE(room);
		const int columns = room < COUNT * height ? 2 : 1;
		CHECK(buttons->GetPreferredSizeForSize(2 * width, room).first == static_cast<uint>(columns * width));
		buttons->AssignSizePosition(SizingType::Resize, 0, 0, columns * width, room, false);

		const auto check = [&](std::span<const WidgetID> widgets, int top) {
			for (int i = 0; i < static_cast<int>(widgets.size()); i++) {
				const NWidgetBase *button = get(widgets[i]);
				CAPTURE(widgets[i]);
				CHECK(button->pos_x == i % columns * width);
				CHECK(button->pos_y == top + i / columns * height);
				CHECK(button->current_x == static_cast<uint>(width));
				CHECK(button->current_y == static_cast<uint>(height));
			}
		};
		if (columns == 1) {
			check(UPPER, 0);
			check(LOWER, room - static_cast<int>(std::size(LOWER)) * height);
		} else {
			/* The button for the names of the towns makes the lower half even. */
			std::vector<WidgetID> lower{WID_SM_TOGGLETOWNNAME};
			lower.insert(lower.end(), std::begin(LOWER), std::end(LOWER));
			check(std::span(UPPER).first(4), 0);
			check(lower, room - static_cast<int>(lower.size()) / 2 * height);
		}
	}
}

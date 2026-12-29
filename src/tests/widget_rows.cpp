/*
 * This file is part of OpenTTD.
 * OpenTTD is free software; you can redistribute it and/or modify it under the terms of the GNU General Public License as published by the Free Software Foundation, version 2.
 * OpenTTD is distributed in the hope that it will be useful, but WITHOUT ANY WARRANTY; without even the implied warranty of MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.
 * See the GNU General Public License for more details. You should have received a copy of the GNU General Public License along with OpenTTD. If not, see <https://www.gnu.org/licenses/old-licenses/gpl-2.0>.
 */

/** @file widget_rows.cpp Tests for buttons that go on in another row where a window is too narrow for them. */

#include "../stdafx.h"

#include "../3rdparty/catch2/catch.hpp"

#include "mock_environment.h"

#include "../window_gui.h"
#include "../gfx_func.h"
#include "../core/backup_type.hpp"

#include <numeric>

#include "../safeguards.h"

using Row = std::vector<uint>;
using Items = std::vector<RowItem>;

/** Four buttons and an icon, which keeps its size. */
static const Items _four_and_icon{{180}, {180}, {180}, {180}, {21, false}};

TEST_CASE("Rows - all stand in one row as long as they fit")
{
	CHECK(DivideIntoRows(_four_and_icon, 2000) == Row{5});
	CHECK(DivideIntoRows(_four_and_icon, 741) == Row{5});
	CHECK(DivideIntoRows(Items{}, 100).empty());
}

TEST_CASE("Rows - the rows are as few and as even as possible")
{
	CHECK(DivideIntoRows(_four_and_icon, 740) == Row{2, 3});
	CHECK(DivideIntoRows(_four_and_icon, 381) == Row{2, 3});
	/* The long name of a condition gets a row, and what it is compared with the next one. */
	CHECK(DivideIntoRows(Items{{350}, {150}, {60}}, 373) == Row{1, 2});
	CHECK(DivideIntoRows(Items{{100}, {100}, {100}}, 250) == Row{1, 2});
	CHECK(DivideIntoRows(Items{{100}, {100}, {100}, {100}}, 100) == Row{1, 1, 1, 1});
}

TEST_CASE("Rows - a small thing at the end never stands alone")
{
	for (uint width = 201; width <= 800; width++) {
		CAPTURE(width);
		CHECK(DivideIntoRows(_four_and_icon, width).back() >= 2);
	}
}

TEST_CASE("Rows - what is wider than a row gets one of its own, and what is not there takes none")
{
	CHECK(DivideIntoRows(Items{{500}, {100}, {100}}, 300) == Row{1, 2});
	CHECK(DivideIntoRows(Items{{100}, {500}, {100}}, 300) == Row{1, 1, 1});
	CHECK(DivideIntoRows(Items{{500}}, 300) == Row{1});
	CHECK(DivideIntoRows(Items{{150}, {0}, {0}, {150}, {0}}, 300) == Row{5});
	CHECK(DivideIntoRows(Items{{500}, {0}, {0}}, 300) == Row{3});
	CHECK(DivideIntoRows(Items{{0}, {500}, {0}, {500}}, 300) == Row{2, 2});
}

TEST_CASE("Rows - each row fits, for all widths")
{
	const Items buttons{{210}, {45}, {108}, {54}, {133}, {96}, {21, false}};
	for (bool even : {false, true}) {
		size_t rows_before = buttons.size();
		for (uint width = 210; width <= 1400; width++) {
			CAPTURE(width, even);
			const Row rows = DivideIntoRows(buttons, width, even);
			CHECK(rows.size() <= rows_before);
			rows_before = rows.size();
			auto next = buttons.begin();
			for (uint count : rows) {
				REQUIRE(count <= static_cast<size_t>(std::distance(next, buttons.end())));
				const Items row(next, next + count);
				const Row shares = ShareWidth(row, width);
				CHECK(std::accumulate(shares.begin(), shares.end(), 0U) == width);
				for (size_t i = 0; i < row.size(); i++) CHECK(shares[i] >= row[i].width);
				next += count;
			}
			CHECK(next == buttons.end());
		}
		CHECK(rows_before == 1);
	}
}

TEST_CASE("Rows - buttons that should be alike go on in another row rather than differ much")
{
	const Items buttons{{130}, {45}, {80}, {95}, {25, false}};
	CHECK(DivideIntoRows(buttons, 380) == Row{5});
	CHECK(DivideIntoRows(buttons, 380, true) == Row{2, 3});
	CHECK(DivideIntoRows(buttons, 440, true) == Row{2, 3});
	CHECK(DivideIntoRows(buttons, 441, true) == Row{5});
	/* Two of them always share a row if they fit. */
	CHECK(DivideIntoRows(Items{{176}, {203}, {130}, {214}}, 372, true) == Row{1, 2, 1});
	CHECK(DivideIntoRows(Items{{330}, {40}}, 372, true) == Row{2});
}

TEST_CASE("Rows - buttons are as wide as each other, except for those that need more")
{
	CHECK(ShareWidth(Items{{50}, {60}, {70}}, 300) == Row{100, 100, 100});
	CHECK(ShareWidth(Items{{50}, {60}, {170}}, 300) == Row{65, 65, 170});
	CHECK(ShareWidth(Items{{50}, {120}, {130}}, 300) == Row{50, 120, 130});
	CHECK(ShareWidth(Items{{500}}, 300) == Row{300});
	/* An icon keeps its size beside a button, but not alone. */
	CHECK(ShareWidth(Items{{50}, {60}, {20, false}}, 300) == Row{140, 140, 20});
	CHECK(ShareWidth(Items{{0}, {20, false}, {20, false}}, 300) == Row{0, 150, 150});
}

/** A window that is nothing but buttons without a text. */
class RowsTestWindow : public Window {
public:
	RowsTestWindow(WindowDesc &desc, WindowNumber number) : Window(desc)
	{
		this->CreateNestedTree();
		this->nested_root->AdjustPaddingForZoom();
		this->InitializeData(number);
		this->width = this->nested_root->current_x;
		this->height = this->nested_root->current_y;
	}
};

class WidgetRowsFixture {
private:
	MockEnvironment &mock = MockEnvironment::Instance();
};

TEST_CASE_METHOD(WidgetRowsFixture, "Rows - a narrow window gets higher, and a wide one low again")
{
	static constexpr NWidgetPart widgets[] = {
		NWidget(NWID_ROWS, NWidContainerFlags{}, 0),
			NWidget(WWT_PANEL, Colours::Grey, 1), SetMinimalSize(100, 40), SetResize(1, 0), EndContainer(),
			NWidget(WWT_PANEL, Colours::Grey, 2), SetMinimalSize(60, 30), SetResize(1, 0), EndContainer(),
			NWidget(NWID_SELECTION, Colours::Invalid, 3),
				NWidget(WWT_PANEL, Colours::Grey, 4), SetMinimalSize(90, 30), SetResize(1, 0), EndContainer(),
			EndContainer(),
			NWidget(WWT_PANEL, Colours::Grey, 5), SetMinimalSize(20, 40), EndContainer(),
		EndContainer(),
	};
	static WindowDesc desc(__FILE__, __LINE__, WindowPosition::Manual, nullptr, 10, 10, WindowClass::VehicleOrders, WindowClass::None, {}, widgets);
	AutoRestoreBackup width_backup(_screen.width, 4000);
	AutoRestoreBackup height_backup(_screen.height, 4000);
	auto *w = new RowsTestWindow(desc, 0x7170);
	const auto *rows = w->GetWidget<NWidgetBase>(0);
	auto rect = [w](WidgetID widget) { const Rect r = w->GetWidget<NWidgetBase>(widget)->GetCurrentRect(); return std::array{r.left, r.top, r.Width(), r.Height()}; };
	const int row = rows->current_y;
	CHECK(row >= 40);

	/* It opens with the three of them as wide as the widest, and the last one keeps its size. */
	CHECK(w->width == 320);
	CHECK(rect(1) == std::array{0, 0, 100, row});
	CHECK(rect(2) == std::array{100, 0, 100, row});
	CHECK(rect(4) == std::array{200, 0, 100, row});
	CHECK(rect(5) == std::array{300, 0, 20, row});

	w->ReInit(-120);
	w->ReInit();
	CHECK(w->width == 200);
	CHECK(rows->current_y == 2U * row);
	CHECK(rect(1) == std::array{0, 0, 100, row});
	CHECK(rect(2) == std::array{100, 0, 100, row});
	CHECK(rect(4) == std::array{0, row, 180, row});
	CHECK(rect(5) == std::array{180, row, 20, row});

	/* What is hidden leaves its place to the others. */
	w->GetWidget<NWidgetStacked>(3)->SetDisplayedPlane(SZSP_NONE);
	w->ReInit();
	CHECK(rows->smallest_y == static_cast<uint>(row));
	CHECK(rect(1) == std::array{0, 0, 100, row});
	CHECK(rect(2) == std::array{100, 0, 80, row});
	CHECK(rect(5) == std::array{180, 0, 20, row});

	/* A button that moves takes its number and its state with it. */
	w->LowerWidget(1);
	w->GetWidget<NWidgetContainer>(0)->TakeOver(w->GetWidget<NWidgetBase>(1));
	w->ReInit();
	CHECK(w->IsWidgetLowered(1));
	CHECK(rect(2) == std::array{0, 0, 80, row});
	CHECK(rect(5) == std::array{80, 0, 20, row});
	CHECK(rect(1) == std::array{100, 0, 100, row});

	w->Close();
	Window::DeleteClosedWindows();
}

TEST_CASE_METHOD(WidgetRowsFixture, "Rows - a container that shares the width of its window with something else")
{
	static constexpr NWidgetPart widgets[] = {
		NWidget(NWID_ROWS, NWidContainerFlags{}, 0),
			NWidget(WWT_PANEL, Colours::Grey, 1), SetMinimalSize(180, 30), SetResize(1, 0), EndContainer(),
			NWidget(WWT_PANEL, Colours::Grey, 2), SetMinimalSize(180, 30), SetResize(1, 0), EndContainer(),
			NWidget(WWT_PANEL, Colours::Grey, 3), SetMinimalSize(180, 30), SetResize(1, 0), EndContainer(),
			NWidget(WWT_PANEL, Colours::Grey, 4), SetMinimalSize(180, 30), SetResize(1, 0), EndContainer(),
			NWidget(WWT_PANEL, Colours::Grey, 5), SetMinimalSize(21, 30), EndContainer(),
		EndContainer(),
	};
	static WindowDesc desc(__FILE__, __LINE__, WindowPosition::Manual, nullptr, 10, 10, WindowClass::VehicleOrders, WindowClass::None, {}, widgets);
	AutoRestoreBackup width_backup(_screen.width, 4000);
	AutoRestoreBackup height_backup(_screen.height, 4000);
	auto *w = new RowsTestWindow(desc, 0x7171);
	auto *rows = w->GetWidget<NWidgetRows>(0);
	const uint row = rows->current_y;
	CHECK(w->width == 741);

	/* How wide it has to be for so many rows. */
	CHECK(rows->GetWidthForSingleRow() == 741);
	CHECK(rows->GetWidthForRows(1) == 741);
	CHECK(rows->GetWidthForRows(2) == 381);
	CHECK(rows->GetWidthForRows(3) == 360);
	CHECK(rows->GetWidthForRows(4) == 201);

	/* The window stays as wide as it is, but there is less room for the container. */
	for (uint count : {2, 3, 4}) {
		CAPTURE(count);
		rows->SetAvailableWidth(rows->GetWidthForRows(count));
		rows->SetupSmallestSize(w);
		CHECK(rows->smallest_y == count * row);
		rows->SetAvailableWidth(rows->GetWidthForRows(count) - 1);
		rows->SetupSmallestSize(w);
		CHECK(rows->smallest_y > count * row);
	}
	rows->SetAvailableWidth(0);
	rows->SetupSmallestSize(w);
	CHECK(rows->smallest_y == row);

	w->Close();
	Window::DeleteClosedWindows();
}

TEST_CASE("Rows - a button with a fixed shape gets wider in a row that is higher than itself")
{
	auto spacer = [](int width, int height, float aspect) {
		auto wid = std::make_unique<NWidgetSpacer>(0, 0);
		wid->SetMinimalSizeAbsolute(width, height);
		wid->SetFill(0, 1);
		if (aspect != 0) wid->SetAspect(aspect);
		return wid;
	};
	NWidgetHorizontal buttons;
	buttons.Add(spacer(5, 10, 1.0f));
	buttons.Add(spacer(5, 10, 0.5f));
	buttons.Add(spacer(12, 10, 0));
	buttons.SetupSmallestSize(nullptr);
	CHECK(buttons.smallest_x == 10 + 5 + 12);
	CHECK(buttons.smallest_y == 10);

	buttons.GrowToHeight(20);
	CHECK(buttons.smallest_x == 20 + 10 + 12);
	CHECK(buttons.smallest_y == 20);

	/* It does not shrink. */
	buttons.GrowToHeight(12);
	CHECK(buttons.smallest_x == 20 + 10 + 12);

	/* The same inside something that can be hidden. */
	NWidgetStacked hidden(INVALID_WIDGET);
	auto inner = std::make_unique<NWidgetHorizontal>();
	inner->Add(spacer(5, 10, 1.0f));
	hidden.Add(std::move(inner));
	hidden.SetupSmallestSize(nullptr);
	CHECK(hidden.smallest_x == 10);
	hidden.GrowToHeight(20);
	CHECK(hidden.smallest_x == 20);
	hidden.shown_plane = SZSP_NONE;
	hidden.SetupSmallestSize(nullptr);
	hidden.GrowToHeight(20);
	CHECK(hidden.smallest_x == 0);
}

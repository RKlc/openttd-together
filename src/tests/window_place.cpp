/*
 * This file is part of OpenTTD.
 * OpenTTD is free software; you can redistribute it and/or modify it under the terms of the GNU General Public License as published by the Free Software Foundation, version 2.
 * OpenTTD is distributed in the hope that it will be useful, but WITHOUT ANY WARRANTY; without even the implied warranty of MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.
 * See the GNU General Public License for more details. You should have received a copy of the GNU General Public License along with OpenTTD. If not, see <https://www.gnu.org/licenses/gpl-2.0>.
 */

/** @file window_place.cpp Tests for the places where windows open. */

#include "../stdafx.h"

#include "../3rdparty/catch2/catch.hpp"

#include "../ini_type.h"
#include "../settings_func.h"
#include "../window_gui.h"
#include "../window_place.h"

#include <array>

#include "../safeguards.h"

static constexpr Rect SCREEN{0, 0, 1919, 1079};
static constexpr Rect TOOLBAR{200, 0, 1719, 49};
static constexpr Rect STATUSBAR{200, 1050, 1719, 1079};
static constexpr Rect FREE_AREA{0, 50, 1919, 1049}; ///< Between the two.

static Rect Covered(const Point &place, const Dimension &size)
{
	return {place.x, place.y, place.x + static_cast<int>(size.width) - 1, place.y + static_cast<int>(size.height) - 1};
}

static bool Touch(const Rect &a, const Rect &b)
{
	return a.left <= b.right && b.left <= a.right && a.top <= b.bottom && b.top <= a.bottom;
}

TEST_CASE("Window places - a window stays where it was left if all of it is seen there")
{
	const Dimension size{300, 200};
	for (const Point &place : {Point{0, 0}, Point{0, 50}, Point{700, 400}, Point{1620, 880}, Point{0, 880}, Point{1620, 0}}) {
		CHECK(MoveOntoScreen(place, size, SCREEN, TOOLBAR, STATUSBAR) == place);
	}
	/* Partly behind the status bar, or behind the toolbar: the player left it like that. */
	CHECK(MoveOntoScreen({500, 870}, size, SCREEN, TOOLBAR, STATUSBAR) == Point{500, 870});
	CHECK(MoveOntoScreen({100, 10}, size, SCREEN, TOOLBAR, STATUSBAR) == Point{100, 10});
}

TEST_CASE("Window places - a window moves in from outside the screen")
{
	const Dimension size{300, 200};
	/* To the side only as far as necessary. */
	CHECK(MoveOntoScreen({1700, 400}, size, SCREEN, TOOLBAR, STATUSBAR) == Point{1620, 400});
	CHECK(MoveOntoScreen({-80, 400}, size, SCREEN, TOOLBAR, STATUSBAR) == Point{0, 400});
	/* Upwards, and above the status bar where that is. */
	CHECK(MoveOntoScreen({500, 1000}, size, SCREEN, TOOLBAR, STATUSBAR) == Point{500, 850});
	CHECK(MoveOntoScreen({1800, 1000}, size, SCREEN, TOOLBAR, STATUSBAR) == Point{1620, 850});
	CHECK(MoveOntoScreen({-200, 1000}, {180, 200}, SCREEN, TOOLBAR, STATUSBAR) == Point{0, 880});
	/* Down, and below the toolbar. */
	CHECK(MoveOntoScreen({500, -30}, size, SCREEN, TOOLBAR, STATUSBAR) == Point{500, 50});
	/* Left on a much larger screen. */
	CHECK(MoveOntoScreen({3400, 1900}, size, SCREEN, TOOLBAR, STATUSBAR) == Point{1620, 850});
	/* Without any bars, as in the main menu. */
	CHECK(MoveOntoScreen({3400, 1900}, size, SCREEN, std::nullopt, std::nullopt) == Point{1620, 880});
	/* Too large for the screen: the title bar with its buttons comes first. */
	CHECK(MoveOntoScreen({500, 500}, {2500, 1500}, SCREEN, TOOLBAR, STATUSBAR) == Point{0, 50});
	CHECK(MoveOntoScreen({500, 500}, {2500, 1500}, SCREEN, std::nullopt, std::nullopt) == Point{0, 0});
}

TEST_CASE("Window places - below the parent, otherwise beside it")
{
	const Dimension size{600, 250};
	SECTION("below, in line with its left edge") {
		const Rect parent{100, 100, 399, 299};
		CHECK(FindPlaceAtParent(parent, {}, size, FREE_AREA, false) == Point{100, 300});
		CHECK(FindPlaceAtParent(parent, {}, size, FREE_AREA, true) == Point{0, 300}); // In line with its right edge, but for the edge of the screen.
	}
	SECTION("below, but not beyond the edge of the screen") {
		const Rect parent{1600, 100, 1899, 299};
		CHECK(FindPlaceAtParent(parent, {}, size, FREE_AREA, false) == Point{1320, 300});
		CHECK(FindPlaceAtParent(parent, {}, size, FREE_AREA, true) == Point{1300, 300});
	}
	SECTION("it just fits below") {
		CHECK(FindPlaceAtParent({100, 600, 399, 799}, {}, size, FREE_AREA, false) == Point{100, 800});
		CHECK(FindPlaceAtParent({100, 601, 399, 800}, {}, size, FREE_AREA, false) == Point{400, 601});
	}
	SECTION("to the right of it, and up until all of it is seen") {
		CHECK(FindPlaceAtParent({100, 850, 399, 1049}, {}, size, FREE_AREA, false) == Point{400, 800});
		CHECK(FindPlaceAtParent({1000, 850, 1299, 1049}, {}, size, FREE_AREA, true) == Point{400, 800}); // The other way round to the left of it.
	}
	SECTION("to the left of it") {
		CHECK(FindPlaceAtParent({1500, 850, 1799, 1049}, {}, size, FREE_AREA, false) == Point{900, 800});
		CHECK(FindPlaceAtParent({100, 850, 399, 1049}, {}, size, FREE_AREA, true) == Point{400, 800});
	}
	SECTION("above it") {
		const Rect parent{400, 850, 1599, 1049};
		CHECK(FindPlaceAtParent(parent, {}, size, FREE_AREA, false) == Point{400, 600});
		CHECK(FindPlaceAtParent(parent, {}, size, FREE_AREA, true) == Point{1000, 600});
	}
	SECTION("no room at all") {
		CHECK_FALSE(FindPlaceAtParent({200, 200, 1699, 899}, {}, size, FREE_AREA, false).has_value());
		CHECK_FALSE(FindPlaceAtParent({100, 100, 399, 299}, {}, {2000, 100}, FREE_AREA, false).has_value());
		CHECK_FALSE(FindPlaceAtParent({100, 100, 399, 299}, {}, {100, 1001}, FREE_AREA, false).has_value());
	}
}

TEST_CASE("Window places - the windows of one parent do not cover each other")
{
	const Rect parent{100, 100, 399, 299};
	const Rect first{100, 300, 699, 549}; // Below the parent.
	const Dimension size{600, 250};
	SECTION("beside the first one") {
		CHECK(FindPlaceAtParent(parent, std::array{first}, size, FREE_AREA, false) == Point{700, 300});
	}
	SECTION("beside it, and up until all of it is seen") {
		const Rect low_parent{100, 600, 399, 799};
		const Rect low_first{100, 800, 699, 1049};
		CHECK(FindPlaceAtParent(low_parent, std::array{low_first}, {600, 300}, FREE_AREA, false) == Point{700, 750});
	}
	SECTION("a wide one below it") {
		CHECK(FindPlaceAtParent({100, 50, 399, 249}, std::array{Rect{100, 250, 699, 499}}, {1500, 250}, FREE_AREA, false) == Point{100, 500});
	}
	SECTION("beside the parent, and just above the first one") {
		CHECK(FindPlaceAtParent({0, 312, 499, 579}, std::array{Rect{0, 580, 1822, 827}}, {1102, 344}, FREE_AREA, false) == Point{500, 236});
		CHECK(FindPlaceAtParent({1420, 312, 1919, 579}, std::array{Rect{97, 580, 1919, 827}}, {1102, 344}, FREE_AREA, false) == Point{318, 236});
	}
	SECTION("the first one stands far away") {
		CHECK(FindPlaceAtParent(parent, std::array{Rect{1200, 700, 1799, 949}}, size, FREE_AREA, false) == Point{100, 300});
	}
	SECTION("if one has to be covered, then not the parent") {
		const std::optional<Point> place = FindPlaceAtParent(parent, std::array{first}, {1900, 700}, FREE_AREA, false);
		REQUIRE(place.has_value());
		CHECK_FALSE(Touch(Covered(*place, {1900, 700}), parent));
	}
	SECTION("and as little of the other one as possible") {
		CHECK(FindPlaceAtParent({0, 64, 496, 398}, std::array{Rect{0, 399, 1007, 748}}, {1081, 353}, {0, 64, 1919, 1043}, false) == Point{497, 64});
	}
	SECTION("away from it as far as the screen goes") {
		/* Orders and details of a train in the middle of a screen that is too small for all three. */
		const Rect area{0, 52, 1919, 1053};
		CHECK(FindPlaceAtParent({500, 312, 999, 579}, std::array{Rect{500, 580, 1518, 827}}, {1102, 344}, area, false) == Point{0, 710});
		CHECK(FindPlaceAtParent({920, 312, 1419, 579}, std::array{Rect{401, 580, 1419, 827}}, {1102, 344}, area, true) == Point{818, 710});
	}
}

TEST_CASE("Window places - wherever the parent stands, both are seen")
{
	const Dimension parent_size{373, 250};
	for (const Dimension &size : {Dimension{373, 330}, Dimension{756, 260}, Dimension{811, 265}, Dimension{1368, 260}}) {
		for (int x = 0; x + parent_size.width <= 1920; x += 31) {
			for (int y = 0; y + parent_size.height <= 1050; y += 23) {
				const Rect parent = Covered({x, y}, parent_size);
				for (bool rtl : {false, true}) {
					const std::optional<Point> first = FindPlaceAtParent(parent, {}, size, FREE_AREA, rtl);
					CAPTURE(size.width, size.height, x, y, rtl);
					REQUIRE(first.has_value());
					const Rect covered = Covered(*first, size);
					CHECK((covered.left >= 0 && covered.right <= 1919 && covered.top >= 50 && covered.bottom <= 1049));
					CHECK_FALSE(Touch(covered, parent));

					const std::optional<Point> second = FindPlaceAtParent(parent, std::array{covered}, {811, 265}, FREE_AREA, rtl);
					REQUIRE(second.has_value());
					CHECK_FALSE(Touch(Covered(*second, {811, 265}), parent));
				}
			}
		}
	}
}

TEST_CASE("Window places - the same the other way round")
{
	auto turn = [](const Rect &r) { return Rect{SCREEN.right - r.right, r.top, SCREEN.right - r.left, r.bottom}; };
	const Dimension size{600, 250};
	for (const Rect &parent : {Rect{100, 100, 399, 299}, Rect{100, 850, 399, 1049}, Rect{1500, 850, 1799, 1049}, Rect{400, 850, 1599, 1049}}) {
		const std::optional<Point> normal = FindPlaceAtParent(parent, {}, size, FREE_AREA, false);
		const std::optional<Point> turned = FindPlaceAtParent(turn(parent), {}, size, FREE_AREA, true);
		REQUIRE(normal.has_value());
		REQUIRE(turned.has_value());
		CHECK(turn(Covered(*turned, size)).left == normal->x);
		CHECK(turned->y == normal->y);
	}
}

TEST_CASE("Window places - which windows exist only once")
{
	for (WindowClass cls : {WindowClass::SmallMap, WindowClass::ExtraViewport, WindowClass::BuildToolbar, WindowClass::UndergroundView, WindowClass::BuildDepot, WindowClass::BuildTrees, WindowClass::Finances, WindowClass::TrainList, WindowClass::GameOptions}) CHECK(IsSingleWindow(cls));
	for (WindowClass cls : {WindowClass::MainWindow, WindowClass::MainToolbar, WindowClass::Statusbar, WindowClass::VehicleView, WindowClass::VehicleOrders, WindowClass::VehicleDetails, WindowClass::StationView, WindowClass::TownView, WindowClass::IndustryView, WindowClass::VehicleDepot, WindowClass::BuildVehicle, WindowClass::ErrorMessage, WindowClass::ToolTips, WindowClass::QueryString, WindowClass::DropdownMenu, WindowClass::BuildBridge}) CHECK_FALSE(IsSingleWindow(cls));
}

TEST_CASE("Window places - the place is written down and read again")
{
	WindowDescPreferences before;
	before.pref_placed = true;
	before.pref_left = -40;
	before.pref_top = 1234;
	before.pref_zoom = 0;
	before.pref_last_width = 248;
	before.pref_last_height = 311;

	IniFile ini;
	IniSaveWindowSettings(ini, "smallmap", &before);
	WindowDescPreferences after;
	IniLoadWindowSettings(ini, "smallmap", &after);
	CHECK(after.pref_placed);
	CHECK(after.pref_left == -40);
	CHECK(after.pref_top == 1234);
	CHECK(after.pref_zoom == 0);
	CHECK(after.pref_last_width == 248);
	CHECK(after.pref_last_height == 311);
	CHECK_FALSE(after.pref_sticky);
	CHECK(after.pref_width == 0);

	/* A file of an earlier version knows nothing of places. */
	IniFile old;
	old.GetOrCreateGroup("smallmap").GetOrCreateItem("pref_width").SetValue("500");
	WindowDescPreferences from_old;
	IniLoadWindowSettings(old, "smallmap", &from_old);
	CHECK(from_old.pref_width == 500);
	CHECK_FALSE(from_old.pref_placed);
	CHECK(from_old.pref_zoom == WindowDescPreferences::NO_ZOOM);
	CHECK(from_old.pref_last_width == 0);

	after.pref_width = 700;
	after.ForgetSize();
	CHECK(after.pref_last_width == 0);
	CHECK(after.pref_last_height == 0);
	CHECK(after.pref_placed);
	after.pref_last_width = 248;
	after.ForgetPlace();
	CHECK(after.pref_last_width == 0);
	CHECK_FALSE(after.pref_placed);
	CHECK(after.pref_zoom == WindowDescPreferences::NO_ZOOM);
	CHECK(after.pref_width == 700); // The size has a button of its own.
}

TEST_CASE("Window places - a tool stands beside the bar that has to stay in sight")
{
	const Dimension size{400, 40};
	const Rect bar{1520, 50, 1719, 89};
	/* It would lie on the bar, so it goes before it, and in a language from right to left after it. */
	CHECK(MoveClearOf(bar, {1320, 50}, size, {}, FREE_AREA, false) == Point{1120, 50});
	CHECK(MoveClearOf(bar, {1520, 50}, {190, 40}, {}, FREE_AREA, true) == Point{1720, 50});
	/* It does not touch the bar, so it stays. */
	CHECK(MoveClearOf(bar, {1120, 50}, size, {}, FREE_AREA, false) == Point{1120, 50});
	CHECK(MoveClearOf(bar, {1320, 90}, size, {}, FREE_AREA, false) == Point{1320, 90});
	/* The other bars in the row stay in sight as well. */
	const Rect first{1120, 50, 1519, 89}, second{800, 50, 1119, 89};
	CHECK(MoveClearOf(bar, {1320, 50}, size, std::array{first}, FREE_AREA, false) == Point{720, 50});
	CHECK(MoveClearOf(bar, {1320, 50}, size, std::array{second, first}, FREE_AREA, false) == Point{400, 50});
	/* No room before the bar: after it. No room there either: below it, and at the lower edge of the screen above it. */
	const Rect at_left{100, 300, 299, 339}, wide{100, 300, 1819, 339}, low{100, 1010, 1819, 1049};
	CHECK(MoveClearOf(at_left, {50, 290}, size, {}, FREE_AREA, false) == Point{300, 300});
	CHECK(MoveClearOf(wide, {50, 290}, size, {}, FREE_AREA, false) == Point{50, 340});
	CHECK(MoveClearOf(low, {50, 1000}, size, {}, FREE_AREA, false) == Point{50, 970});
	/* What is higher than the bar stays on the screen. */
	CHECK(MoveClearOf({1520, 1010, 1719, 1049}, {1400, 900}, {300, 200}, {}, FREE_AREA, false) == Point{1220, 850});
	/* Whatever its size: if there is room at all, the bar is seen. */
	for (int width : {30, 400, 1000, 1800}) {
		for (int height : {30, 200, 600}) {
			for (const Rect &r : {bar, first, at_left, low, Rect{900, 400, 1099, 439}}) {
				for (bool rtl : {false, true}) {
					const Dimension window(width, height);
					const Point place = MoveClearOf(r, {r.left, r.top}, window, {}, FREE_AREA, rtl);
					CHECK_FALSE(Touch(Covered(place, window), r));
				}
			}
		}
	}
}

TEST_CASE("Window places - the bars with tools, and what opens below them, make room")
{
	for (WindowClass cls : {WindowClass::BuildToolbar, WindowClass::ScenarioGenerateLandscape, WindowClass::BlueprintToolbar, WindowClass::BlueprintUndoToolbar, WindowClass::BuildStation, WindowClass::BuildDepot, WindowClass::BuildSignal}) {
		CHECK(IsToolWindow(cls));
		CHECK(IsSingleWindow(cls));
	}
	for (WindowClass cls : {WindowClass::UndergroundView, WindowClass::MainToolbar, WindowClass::VehicleView, WindowClass::TrainList, WindowClass::SmallMap, WindowClass::ErrorMessage}) CHECK_FALSE(IsToolWindow(cls));
}

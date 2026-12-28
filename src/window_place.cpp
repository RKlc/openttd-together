/*
 * This file is part of OpenTTD.
 * OpenTTD is free software; you can redistribute it and/or modify it under the terms of the GNU General Public License as published by the Free Software Foundation, version 2.
 * OpenTTD is distributed in the hope that it will be useful, but WITHOUT ANY WARRANTY; without even the implied warranty of MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.
 * See the GNU General Public License for more details. You should have received a copy of the GNU General Public License along with OpenTTD. If not, see <https://www.gnu.org/licenses/old-licenses/gpl-2.0>.
 */

/** @file window_place.cpp Where a window opens: again where the player left it, or beside the window that it belongs to. */

#include "stdafx.h"
#include "window_place.h"

#include "core/math_func.hpp"

#include <vector>

#include "safeguards.h"

/**
 * Does a window of this class exist only once, so that it opens again where the player left it?
 *
 * All others open as they always did. Those of a vehicle, a station, a town, an industry, a depot or a signal can be open for many of them side by side, and look for a free place.
 * Those that ask or tell something stay in the middle of the screen, and what is chosen at the mouse pointer, a bridge for example, stays there.
 * @param cls The class.
 * @return Whether it does.
 */
bool IsSingleWindow(WindowClass cls)
{
	switch (cls) {
		/* The tools, and the windows that belong to them. */
		case WindowClass::BuildToolbar:
		case WindowClass::BuildSignal:
		case WindowClass::BuildStation:
		case WindowClass::BuildBusStation:
		case WindowClass::BuildTruckStation:
		case WindowClass::BuildDepot:
		case WindowClass::BuildWaypoint:
		case WindowClass::BuildHeliport:
		case WindowClass::BuildAirportInfrastructure:
		case WindowClass::SelectTrackGfx:
		case WindowClass::JoinStation:
		case WindowClass::SelectTown:
		case WindowClass::UndergroundView:
		case WindowClass::ScenarioGenerateLandscape:
		case WindowClass::ScenarioBuildToolbar:
		case WindowClass::ScenarioPublicRoads:
		case WindowClass::BuildTrees:
		case WindowClass::BuildObject:
		case WindowClass::BuildHouse:
		case WindowClass::BuildIndustry:
		case WindowClass::FoundTown:
		case WindowClass::BlueprintToolbar:
		case WindowClass::BlueprintUndoToolbar:
		case WindowClass::BlueprintUndoList:
		case WindowClass::BlueprintInfo:
		case WindowClass::BlueprintText:
		case WindowClass::BlueprintFile:
		case WindowClass::Plans:
		case WindowClass::TransparencyToolbar:
		case WindowClass::ZoningToolbar:
		case WindowClass::ModifierKeyToggle:
		case WindowClass::LandInfo:
		case WindowClass::PassengerTicketQuery:
		case WindowClass::Screenshot:

		/* The map, and what is seen of the world beside the main view. */
		case WindowClass::SmallMap:
		case WindowClass::ExtraViewport:
		case WindowClass::LinkGraphLegend:

		/* The lists. */
		case WindowClass::TrainList:
		case WindowClass::RoadVehicleList:
		case WindowClass::ShipList:
		case WindowClass::AircraftList:
		case WindowClass::ReplaceVehicle:
		case WindowClass::TemplateReplacementGuiMain:
		case WindowClass::TemplateReplacementCreateTemplate:
		case WindowClass::BuildVirtualTrain:
		case WindowClass::OrderList:
		case WindowClass::TraceRestrictSlots:
		case WindowClass::TraceRestrictCounters:
		case WindowClass::StationList:
		case WindowClass::TownDirectory:
		case WindowClass::IndustryDirectory:
		case WindowClass::IndustryCargoes:
		case WindowClass::SubsidyList:
		case WindowClass::SignList:
		case WindowClass::GoalList:
		case WindowClass::StoryBook:
		case WindowClass::MessageHistory:
		case WindowClass::NetworkClientList:
		case WindowClass::ExternalCity:
		case WindowClass::ExternalCityEconomy:

		/* The company and its money. */
		case WindowClass::Company:
		case WindowClass::CompanyLivery:
		case WindowClass::CompanyManagerFace:
		case WindowClass::CompanyInfrastructure:
		case WindowClass::Finances:
		case WindowClass::PassengerTariff:

		/* The graphs. */
		case WindowClass::GraphLegend:
		case WindowClass::IncomeGraph:
		case WindowClass::OperatingProfitGraph:
		case WindowClass::DeliveredCargoGraph:
		case WindowClass::PerformanceGraph:
		case WindowClass::CompanyValueGraph:
		case WindowClass::CargoPaymentRatesGraph:
		case WindowClass::CompanyLeague:
		case WindowClass::PerformanceDetail:

		/* The options, and everything else around the game. */
		case WindowClass::GameOptions:
		case WindowClass::CustomCurrenty:
		case WindowClass::NewGRFParameters:
		case WindowClass::ScriptList:
		case WindowClass::ScriptSettings:
		case WindowClass::ScriptDebug:
		case WindowClass::Textfile:
		case WindowClass::Help:
		case WindowClass::Cheat:
		case WindowClass::SaveLoad:
		case WindowClass::GenerateLandscape:
		case WindowClass::Network:
		case WindowClass::Music:
		case WindowClass::MusicTrackSelection:
		case WindowClass::FramerateDisplay:
		case WindowClass::SpriteAligner:
			return true;

		default:
			return false;
	}
}

/**
 * Is this one of the bars with tools, or a window that opens below such a bar for one of its tools?
 * @param cls The class.
 * @return Whether it is. The bar for the view below the ground is none of them.
 */
bool IsToolWindow(WindowClass cls)
{
	switch (cls) {
		case WindowClass::BuildToolbar:
		case WindowClass::BuildSignal:
		case WindowClass::BuildStation:
		case WindowClass::BuildBusStation:
		case WindowClass::BuildTruckStation:
		case WindowClass::BuildDepot:
		case WindowClass::BuildWaypoint:
		case WindowClass::BuildHeliport:
		case WindowClass::BuildAirportInfrastructure:
		case WindowClass::SelectTrackGfx:
		case WindowClass::ScenarioGenerateLandscape:
		case WindowClass::BuildTrees:
		case WindowClass::BuildObject:
		case WindowClass::BlueprintToolbar:
		case WindowClass::BlueprintUndoToolbar:
		case WindowClass::TransparencyToolbar:
		case WindowClass::ZoningToolbar:
			return true;

		default:
			return false;
	}
}

/**
 * How much do two rectangles have in common?
 * @param a One of them.
 * @param b The other one.
 * @return The number of points that lie in both.
 */
static int GetOverlap(const Rect &a, const Rect &b)
{
	return std::max(0, std::min(a.right, b.right) - std::max(a.left, b.left) + 1) * std::max(0, std::min(a.bottom, b.bottom) - std::max(a.top, b.top) + 1);
}

/**
 * Get what a window covers.
 * @param place Its upper left corner.
 * @param size Its size.
 * @return The rectangle.
 */
static Rect GetCovered(const Point &place, const Dimension &size)
{
	return {place.x, place.y, place.x + static_cast<int>(size.width) - 1, place.y + static_cast<int>(size.height) - 1};
}

/**
 * Does a rectangle lie completely within another one?
 * @param inner The one.
 * @param outer The other one.
 * @return Whether it does.
 */
static bool IsWithin(const Rect &inner, const Rect &outer)
{
	return inner.left >= outer.left && inner.right <= outer.right && inner.top >= outer.top && inner.bottom <= outer.bottom;
}

/**
 * Get the place for a window that was left somewhere, maybe on a larger screen, or when it was smaller itself.
 * @param place Where its upper left corner was left.
 * @param size Its size now.
 * @param screen The screen.
 * @param toolbar The main toolbar, if there is one.
 * @param statusbar The status bar, if there is one.
 * @return The very same place, if the window is on the screen there. Otherwise as near as possible, but so that all of it is seen: on the screen, above the status bar and below the
 * main toolbar. Its upper left corner comes first if there is not enough room.
 */
Point MoveOntoScreen(Point place, const Dimension &size, const Rect &screen, const std::optional<Rect> &toolbar, const std::optional<Rect> &statusbar)
{
	if (IsWithin(GetCovered(place, size), screen)) return place;

	place.x = std::max(screen.left, std::min(place.x, screen.right + 1 - static_cast<int>(size.width)));
	place.y = std::max(screen.top, std::min(place.y, screen.bottom + 1 - static_cast<int>(size.height)));
	if (statusbar.has_value() && GetOverlap(GetCovered(place, size), *statusbar) != 0) place.y = std::max(screen.top, statusbar->top - static_cast<int>(size.height));
	if (toolbar.has_value() && GetOverlap(GetCovered(place, size), *toolbar) != 0) place.y = toolbar->bottom + 1;
	return place;
}

/**
 * Move a window out of the way of a bar that has to stay in sight.
 *
 * It goes into the same row, before the bar and all others that stand there, or after them if there is no room. On a narrow screen it goes below the bar, or else above it.
 * @param bar What the bar covers.
 * @param place The upper left corner of the window.
 * @param size Its size.
 * @param others The other bars, which it does not cover at its new place either, if that can be avoided.
 * @param area What it may cover of the screen.
 * @param rtl Whether everything is the other way round, for languages that are written from right to left.
 * @return Its upper left corner: the same as before if it does not touch the bar.
 */
Point MoveClearOf(const Rect &bar, Point place, const Dimension &size, std::span<const Rect> others, const Rect &area, bool rtl)
{
	if (GetOverlap(GetCovered(place, size), bar) == 0) return place;

	const int width = static_cast<int>(size.width);
	const int height = static_cast<int>(size.height);
	const int row = std::max(area.top, std::min(bar.top, area.bottom + 1 - height));

	/* Go on beyond everything that stands in the way. */
	auto go = [&](Point pt, auto beyond) {
		for (size_t i = 0; i <= others.size(); i++) {
			const auto obstacle = std::ranges::find_if(others, [&](const Rect &r) { return GetOverlap(GetCovered(pt, size), r) != 0; });
			if (obstacle == others.end()) break;
			pt = beyond(pt, *obstacle);
		}
		return pt;
	};
	const Point to_left = go({bar.left - width, row}, [&](Point pt, const Rect &r) { return Point{r.left - width, pt.y}; });
	const Point to_right = go({bar.right + 1, row}, [&](Point pt, const Rect &r) { return Point{r.right + 1, pt.y}; });
	const int x = std::max(area.left, std::min(place.x, area.right + 1 - width));
	const Point below = go({x, bar.bottom + 1}, [&](Point pt, const Rect &r) { return Point{pt.x, r.bottom + 1}; });
	const Point above = go({x, bar.top - height}, [&](Point pt, const Rect &r) { return Point{pt.x, r.top - height}; });
	for (const Point &pt : {rtl ? to_right : to_left, rtl ? to_left : to_right, below, above, Point{x, bar.bottom + 1}, Point{x, bar.top - height}}) {
		if (IsWithin(GetCovered(pt, size), area)) return pt;
	}
	return place;
}

/**
 * Find a place for a window beside the one that it belongs to, so that both are seen completely.
 *
 * It lies directly below its parent if there is room, otherwise to the right of it, to the left of it or above it. Where another window of the same parent stands already, it lies
 * beside that one. If it cannot spare it, it covers as little of it as possible. All the other windows on the screen do not matter.
 * @param parent The window that it belongs to.
 * @param siblings The other open windows of that parent.
 * @param size Its size.
 * @param area What it may cover of the screen.
 * @param rtl Whether everything is the other way round, for languages that are written from right to left.
 * @return Its upper left corner, or nothing if there is no such place.
 */
std::optional<Point> FindPlaceAtParent(const Rect &parent, std::span<const Rect> siblings, const Dimension &size, const Rect &area, bool rtl)
{
	const int width = static_cast<int>(size.width);
	const int height = static_cast<int>(size.height);
	if (width > area.Width() || height > area.Height()) return std::nullopt;

	/* Everything is looked for as if it was written from left to right. */
	auto turn = [&](const Rect &r) { return rtl ? Rect{area.left + area.right - r.right, r.top, area.left + area.right - r.left, r.bottom} : r; };
	const Rect at = turn(parent);
	std::vector<Rect> others;
	for (const Rect &r : siblings) others.push_back(turn(r));

	/* A window slides along the one beside it until it is on the screen. */
	auto slide_x = [&](int x) { return Clamp(x, area.left, area.right + 1 - width); };
	auto slide_y = [&](int y) { return Clamp(y, area.top, area.bottom + 1 - height); };
	auto below = [&](const Rect &r) { return Point{slide_x(r.left), r.bottom + 1}; };
	auto above = [&](const Rect &r) { return Point{slide_x(r.left), r.top - height}; };
	auto right = [&](const Rect &r) { return Point{r.right + 1, slide_y(r.top)}; };
	auto left = [&](const Rect &r) { return Point{r.left - width, slide_y(r.top)}; };

	std::vector<Point> places{below(at)};
	for (const Rect &r : others) places.insert(places.end(), {right(r), left(r)});
	places.insert(places.end(), {right(at), left(at)});
	for (const Rect &r : others) places.insert(places.end(), {{at.right + 1, r.top - height}, {at.left - width, r.top - height}}); // Beside the parent, but only as low as the other one allows.
	places.push_back(above(at));
	for (const Rect &r : others) places.insert(places.end(), {below(r), above(r)});

	std::optional<Point> best;
	int least = INT_MAX;
	auto choose = [&]() {
		for (const Point &place : places) {
			const Rect covered = GetCovered(place, size);
			if (!IsWithin(covered, area) || GetOverlap(covered, at) != 0) continue;
			int hidden = 0;
			for (const Rect &r : others) hidden += GetOverlap(covered, r);
			if (hidden >= least) continue;
			least = hidden;
			best = Point{turn(covered).left, covered.top};
		}
	};
	choose();

	/* On a small screen there may be no room for all of them. Before most of another one is hidden, it goes away from it as far as the screen allows. */
	int total = 0;
	for (const Rect &r : others) total += r.Width() * r.Height();
	if (best.has_value() && least > total / 4) {
		places.clear();
		for (const Rect &r : others) {
			for (int y : {slide_y(r.bottom + 1), slide_y(r.top - height)}) {
				for (int x : {slide_x(r.right + 1), slide_x(r.left - width), slide_x(r.left)}) places.push_back({x, y});
			}
		}
		choose();
	}
	return best;
}

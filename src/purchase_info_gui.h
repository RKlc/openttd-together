/*
 * This file is part of OpenTTD.
 * OpenTTD is free software; you can redistribute it and/or modify it under the terms of the GNU General Public License as published by the Free Software Foundation, version 2.
 * OpenTTD is distributed in the hope that it will be useful, but WITHOUT ANY WARRANTY; without even the implied warranty of MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.
 * See the GNU General Public License for more details. You should have received a copy of the GNU General Public License along with OpenTTD. If not, see <https://www.gnu.org/licenses/old-licenses/gpl-2.0>.
 */

/** @file purchase_info_gui.h What the windows have in common that list vehicles for sale and tell about the chosen ones below the lists. */

#ifndef PURCHASE_INFO_GUI_H
#define PURCHASE_INFO_GUI_H

#include "engine_gui.h"
#include "engine_type.h"
#include "vehicle_type.h"
#include "window_gui.h"

#include <array>
#include <optional>
#include <string>
#include <utility>

struct TestedEngineDetails;

/**
 * A window with one list of vehicles or two beside each other, and a panel below each with a text about the chosen vehicle. The player chooses how much is told, for all of these windows at
 * once, and a list gets all the room that the text does not need.
 */
struct PurchaseInfoWindow : Window {
	VehicleType vehicle_type = VehicleType::Invalid; ///< Type of vehicles shown in the window.

protected:
	const int least_rows;   ///< So many vehicles are always seen in a list, however long the text below it is.
	int details_height = 0; ///< Height of the panels with the texts. The window starts with the one that its constructor sets.

	PurchaseInfoWindow(WindowDesc &desc, VehicleType type, int least_rows) : Window(desc), vehicle_type(type), least_rows(least_rows) {}

	static Dimension GetViewButtonSize(const Dimension &padding);
	static std::string GetViewButtonText();
	void ShowViewMenu(WidgetID widget);
	static void ChooseView(int view);

	void StartReinit();
	void FinishResize();
	void FinishOpening();

	int GetNeededHeight(WidgetID panel, EngineID engine, TestedEngineDetails &te) const;
	void DrawDetails(WidgetID panel, EngineID engine, TestedEngineDetails &te) const;
	bool ShareRoom(int needed);

	static void KeepInSight(const GUIEngineList &list, Scrollbar &sb, EngineID engine, bool was_visible);
	static bool IsInSight(const GUIEngineList &list, const Scrollbar &sb, EngineID engine);

private:
	int chosen_height = 0;                    ///< The height that the player gave the window. It is only higher while a text needs it.
	int chosen_scale = 0;                     ///< The size of the interface at that time.
	std::optional<std::pair<int, int>> moved; ///< Where the upper edge was before the window had to move up to grow, and where it went.
	bool reinitialising = false;              ///< The size of the window changes, but not by the player.
	std::optional<std::array<int, 4>> answered; ///< What #ShareRoom has already laid the window out for.
};

#endif /* PURCHASE_INFO_GUI_H */

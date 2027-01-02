/*
 * This file is part of OpenTTD.
 * OpenTTD is free software; you can redistribute it and/or modify it under the terms of the GNU General Public License as published by the Free Software Foundation, version 2.
 * OpenTTD is distributed in the hope that it will be useful, but WITHOUT ANY WARRANTY; without even the implied warranty of MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.
 * See the GNU General Public License for more details. You should have received a copy of the GNU General Public License along with OpenTTD. If not, see <https://www.gnu.org/licenses/old-licenses/gpl-2.0>.
 */

/** @file menu_keys.cpp The keys that do the same as the entries of menus and the buttons of a few windows. */

#include "stdafx.h"

#include "dropdown_type.h"
#include "hotkeys.h"
#include "menu_keys.h"
#include "openttd.h"
#include "strings_func.h"
#include "window_gui.h"

#include "table/strings.h"

#include "safeguards.h"

/** An entry of a menu and the hotkey that does the same. */
struct MenuKey {
	StringID entry; ///< The text of the entry.
	std::string_view hotkey; ///< The name of the hotkey.
	bool everywhere = false; ///< Whether it is one of those that work whatever window is open. The others belong to the toolbar.
	StringID full_name = STR_NULL; ///< The name in full, if that of the entry is a short one.
};

/** Some of them have no key until the player gives them one. In the scenario editor a few have another key, and some do not exist. */
static constexpr MenuKey _menu_keys[] = {
	{STR_SETTINGS_MENU_GAME_OPTIONS,              "settings"},
	{STR_TOOLBAR_SOUND_MUSIC,                     "music"},
	{STR_SETTINGS_MENU_SANDBOX_OPTIONS,           "cheats"},
	{STR_SETTINGS_MENU_SHORT_SANDBOX,             "cheats", false, STR_SETTINGS_MENU_SANDBOX_OPTIONS},
	{STR_SETTINGS_MENU_ZONING,                    "zoning_toolbar", true},
	{STR_SETTINGS_MENU_TRANSPARENCY_OPTIONS,      "transparency_toolbar", true},
	{STR_SETTINGS_MENU_SHORT_TRANSPARENCY,        "transparency_toolbar", true, STR_SETTINGS_MENU_TRANSPARENCY_OPTIONS},
	{STR_SETTINGS_MENU_TRANSPARENT_BUILDINGS,     "transparency_houses", true},
	{STR_SETTINGS_MENU_TRANSPARENT_SIGNS,         "transparency_signs", true},
	{STR_SETTINGS_MENU_GRID,                      "grid", true},
	{STR_FILE_MENU_SAVE_GAME,                     "saveload"},
	{STR_FILE_MENU_LOAD_GAME,                     "load_game"},
	{STR_FILE_MENU_QUIT_GAME,                     "abandon", true},
	{STR_FILE_MENU_EXIT,                          "quit", true},
	{STR_SCENEDIT_FILE_MENU_SAVE_SCENARIO,        "saveload"},
	{STR_SCENEDIT_FILE_MENU_QUIT_EDITOR,          "abandon", true},
	{STR_SCENEDIT_FILE_MENU_QUIT,                 "quit", true},
	{STR_MAP_MENU_MAP_OF_WORLD,                   "smallmap"},
	{STR_MAP_MENU_EXTRA_VIEWPORT,                 "extra_viewport"},
	{STR_MAP_MENU_LINGRAPH_LEGEND,                "link_graph_legend"},
	{STR_MAP_MENU_SIGN_LIST,                      "sign_list"},
	{STR_MAP_MENU_PLAN_LIST,                      "plan_list"},
	{STR_TOWN_MENU_TOWN_DIRECTORY,                "town_list"},
	{STR_SCENEDIT_TOWN_MENU_BUILD_TOWN,           "gen_town"},
	{STR_SCENEDIT_LANDSCAPE_MENU_LAND_GENERATION, "terraform"},
	{STR_SUBSIDIES_MENU_SUBSIDIES,                "subsidies"},
	{STR_NETWORK_COMPANY_LIST_CLIENT_LIST,        "client_list"},
	{STR_GRAPH_MENU_OPERATING_PROFIT_GRAPH,       "graphs"},
	{STR_INDUSTRY_MENU_INDUSTRY_CHAIN,            "industry_chains"},
	{STR_INDUSTRY_MENU_FUND_NEW_INDUSTRY,         "industry_list"},
	{STR_WATERWAYS_MENU_WATERWAYS_CONSTRUCTION,   "build_docks"},
	{STR_LANDSCAPING_MENU_LANDSCAPING,            "terraform"},
	{STR_LANDSCAPING_MENU_PLANT_TREES,            "build_trees"},
	{STR_NEWS_MENU_MESSAGE_HISTORY_MENU,          "message_history"},
	{STR_NEWS_MENU_DELETE_ALL_MESSAGES,           "delete_all_messages", true},
	{STR_ABOUT_MENU_LAND_BLOCK_INFO,              "land_info"},
	{STR_ABOUT_MENU_TOGGLE_CONSOLE,               "console", true},
	{STR_ABOUT_MENU_AI_DEBUG,                     "ai_debug"},
	{STR_ABOUT_MENU_TOGGLE_BOUNDING_BOXES,        "bounding_boxes", true},
	{STR_ABOUT_MENU_TOGGLE_DIRTY_BLOCKS,          "dirty_blocks", true},
	{STR_ABOUT_MENU_TOGGLE_WIDGET_OUTLINES,       "widget_outlines", true},
	{STR_SCREENSHOT_SCREENSHOT,                   "small_screenshot"},
	{STR_SCREENSHOT_ZOOMIN_SCREENSHOT,            "zoomedin_screenshot"},
	{STR_SCREENSHOT_DEFAULTZOOM_SCREENSHOT,       "defaultzoom_screenshot"},
	{STR_SCREENSHOT_WORLD_SCREENSHOT_DEFAULT_ZOOM, "giant_screenshot"},
	{STR_INTRO_QUIT,                              "quit", true},
	{STR_TMPL_TEMPLATE_REPLACEMENT,               "template_replacement"},
	{STR_TRACE_RESTRICT_SLOT_MANAGE,              "train_slots"},
	{STR_TRACE_RESTRICT_COUNTER_MANAGE,           "train_counters"},
};

/**
 * Get the keys that do the same as an entry of a menu.
 * @param entry The text of the entry.
 * @return The keys as the player has set them, or nothing if there are none.
 */
std::vector<uint16_t> GetMenuKeys(StringID entry)
{
	auto it = std::ranges::find(_menu_keys, entry, &MenuKey::entry);
	if (it == std::end(_menu_keys)) return {};
	return GetHotkeyKeys(it->everywhere ? "global" : _game_mode == GameMode::Editor ? "scenedit_maintoolbar" : "maintoolbar", it->hotkey);
}

/**
 * Tell with an entry of a menu which keys do the same.
 * @param item The entry.
 * @param entry The text of the entry.
 * @return The entry, with its keys if there are some.
 */
std::unique_ptr<DropDownListItem> WithMenuKeys(std::unique_ptr<DropDownListItem> &&item, StringID entry)
{
	item->keys = GetMenuKeys(entry);
	if (item->keys.empty()) return std::move(item);

	const StringID full_name = std::ranges::find(_menu_keys, entry, &MenuKey::entry)->full_name;
	if (full_name != STR_NULL) item->tooltip = GetEncodedString(full_name);
	return std::move(item);
}

/**
 * Tell with one entry of a finished menu which keys do the same. Nothing happens if there is no such entry, or if it cannot be chosen now.
 * @param list The menu, which nobody sees yet.
 * @param result The number of the entry.
 * @param keys The keys.
 */
void SetMenuKeys(DropDownList &list, int result, std::vector<uint16_t> &&keys)
{
	auto it = std::ranges::find_if(list, [result](const auto &item) { return item->Selectable() && !item->masked && item->result == result; });
	if (it != std::end(list)) const_cast<DropDownListItem &>(**it).keys = std::move(keys);
}

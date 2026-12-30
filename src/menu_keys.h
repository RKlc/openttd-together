/*
 * This file is part of OpenTTD.
 * OpenTTD is free software; you can redistribute it and/or modify it under the terms of the GNU General Public License as published by the Free Software Foundation, version 2.
 * OpenTTD is distributed in the hope that it will be useful, but WITHOUT ANY WARRANTY; without even the implied warranty of MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.
 * See the GNU General Public License for more details. You should have received a copy of the GNU General Public License along with OpenTTD. If not, see <https://www.gnu.org/licenses/old-licenses/gpl-2.0>.
 */

/** @file menu_keys.h The keys that do the same as the entries of the menus that open from the toolbar. */

#ifndef MENU_KEYS_H
#define MENU_KEYS_H

#include "dropdown_type.h"
#include "strings_type.h"
#include "window_type.h"

std::vector<uint16_t> GetMenuKeys(StringID entry);
std::unique_ptr<DropDownListItem> WithMenuKeys(std::unique_ptr<DropDownListItem> &&item, StringID entry);
void SetKeysOfButton(const Window *w, WidgetID widget, DropDownList &list, int result);

#endif /* MENU_KEYS_H */

/*
 * This file is part of OpenTTD.
 * OpenTTD is free software; you can redistribute it and/or modify it under the terms of the GNU General Public License as published by the Free Software Foundation, version 2.
 * OpenTTD is distributed in the hope that it will be useful, but WITHOUT ANY WARRANTY; without even the implied warranty of MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.
 * See the GNU General Public License for more details. You should have received a copy of the GNU General Public License along with OpenTTD. If not, see <https://www.gnu.org/licenses/old-licenses/gpl-2.0>.
 */

/** @file rail_gui.h Functions/types etc. related to the rail GUI. */

#ifndef RAIL_GUI_H
#define RAIL_GUI_H

#include "extraplanar_rail_type.h"
#include "rail_gui_type.h"
#include "rail_type.h"
#include "dropdown_type.h"

void ShowHeightOfMouthOpposite(TileIndex tile, bool road);
struct Window *ShowBuildRailToolbar(RailType railtype);
void ShowUndergroundView(bool activate = true, bool linked = false);
void EnterUndergroundViewAt(int level, TileIndex at);
void ChangeUndergroundViewLevel(int by);
void HandleUndergroundViewClick();
bool ReleaseUndergroundView();
void CloseLinkedUndergroundView();
bool PickRailTool(TileIndex tile);
bool PickRailBridgeTool(TileIndex ramp);
bool PickRailTunnelTool(RailType railtype);
bool PickBuriedRailTool(const BuriedTrack &rail);
bool ShowBuildRailStationPickerAndSelect(StationType station_type, const StationSpec *spec);
RailType GetCurrentRailType();
void ReinitGuiAfterToggleElrail(bool disable);
void ResetSignalVariant(int32_t = 0);
void InitializeRailGUI();
DropDownList GetRailTypeDropDownList(bool for_replacement = false, bool all_option = false);

#endif /* RAIL_GUI_H */

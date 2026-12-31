/*
 * This file is part of OpenTTD.
 * OpenTTD is free software; you can redistribute it and/or modify it under the terms of the GNU General Public License as published by the Free Software Foundation, version 2.
 * OpenTTD is distributed in the hope that it will be useful, but WITHOUT ANY WARRANTY; without even the implied warranty of MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.
 * See the GNU General Public License for more details. You should have received a copy of the GNU General Public License along with OpenTTD. If not, see <https://www.gnu.org/licenses/old-licenses/gpl-2.0>.
 */

/** @file game_files_gui.h The windows for the files of the game: what is fetched at the first start, a new version, the check of all files, and a game that is played with another version. */

#ifndef GAME_FILES_GUI_H
#define GAME_FILES_GUI_H

#include "core/geometry_type.hpp"

#include <compare>
#include <optional>
#include <string>

bool RunFirstStart();

bool HasNewVersionLine();
std::string GetNewVersionLine();
void DrawNewVersionLine(const Rect &r, int second_line);
void ClickNewVersionLine();

void ShowWhatIsNew();
void ShowLookForNewVersion();
void ShowCheckFiles();
void ShowRepair();

std::string GetOwnVersion();
std::optional<std::strong_ordering> CompareWithHost(std::string_view revision);
bool ShowOtherVersion(std::string_view address, std::string_view game, std::string_view revision);
void TellHostAboutOtherVersion(std::string_view revision);

#endif /* GAME_FILES_GUI_H */

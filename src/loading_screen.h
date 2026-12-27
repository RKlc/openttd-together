/*
 * This file is part of OpenTTD.
 * OpenTTD is free software; you can redistribute it and/or modify it under the terms of the GNU General Public License as published by the Free Software Foundation, version 2.
 * OpenTTD is distributed in the hope that it will be useful, but WITHOUT ANY WARRANTY; without even the implied warranty of MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.
 * See the GNU General Public License for more details. You should have received a copy of the GNU General Public License along with OpenTTD. If not, see <https://www.gnu.org/licenses/old-licenses/gpl-2.0>.
 */

/** @file loading_screen.h What a player sees from the start of the program until the main menu is there. */

#ifndef LOADING_SCREEN_H
#define LOADING_SCREEN_H

/** The work that the bar shows, in this order. */
enum class LoadingWork : uint8_t {
	Search, ///< The graphics sets are searched.
	World,  ///< The world behind the main menu is loaded.
	End,    ///< End marker.
};

void StartLoadingScreen();
void EndLoadingScreen();
bool IsLoadingScreenShown();
void SetLoadingProgress(LoadingWork work, uint done, uint total);
void DrawLoadingScreen();
void PostponeRelocationOfWindows();

#endif /* LOADING_SCREEN_H */

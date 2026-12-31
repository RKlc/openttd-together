/*
 * This file is part of OpenTTD.
 * OpenTTD is free software; you can redistribute it and/or modify it under the terms of the GNU General Public License as published by the Free Software Foundation, version 2.
 * OpenTTD is distributed in the hope that it will be useful, but WITHOUT ANY WARRANTY; without even the implied warranty of MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.
 * See the GNU General Public License for more details. You should have received a copy of the GNU General Public License along with OpenTTD. If not, see <https://www.gnu.org/licenses/old-licenses/gpl-2.0>.
 */

/** @file loading_screen.h What a player sees from the start of the program until the main menu, or the game that it was started with, is there. */

#ifndef LOADING_SCREEN_H
#define LOADING_SCREEN_H

struct TrainBar;

/** The work that the bar shows, in this order. */
enum class LoadingWork : uint8_t {
	Graphics, ///< The base graphics are read.
	Search,   ///< The graphics sets are searched.
	Read,     ///< The files of those that are needed are read for the first time. After the computer was switched on, this takes nearly all of the time.
	Apply,    ///< They are read once more and put to work.
	World,    ///< The world behind the main menu is loaded, or that of the game.
	End,      ///< End marker.
};

void StartLoadingScreen();
void EndLoadingScreen();
bool IsLoadingScreenShown();
void SetLoadingProgress(LoadingWork work, uint64_t done, uint64_t total);
void StartLoadingFiles(LoadingWork work, uint64_t size);
void StartLoadingFile(uint64_t size);
void SetPositionInLoadingFile(uint64_t position);
TrainBar GetLoadingBar();
void DrawLoadingSign();
void DrawLoadingScreen();
void DrawLoadingTrain();
void PostponeRelocationOfWindows();
void TakeOverPointer();
void NoteTimeOfStart(std::string_view what);

#endif /* LOADING_SCREEN_H */

/*
 * This file is part of OpenTTD.
 * OpenTTD is free software; you can redistribute it and/or modify it under the terms of the GNU General Public License as published by the Free Software Foundation, version 2.
 * OpenTTD is distributed in the hope that it will be useful, but WITHOUT ANY WARRANTY; without even the implied warranty of MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.
 * See the GNU General Public License for more details. You should have received a copy of the GNU General Public License along with OpenTTD. If not, see <https://www.gnu.org/licenses/old-licenses/gpl-2.0>.
 */

/** @file last_game.h The game a player left last, which the main menu offers to continue. */

#ifndef LAST_GAME_H
#define LAST_GAME_H

#include "fios.h"
#include "date_type.h"

/** How the player took part in a game. The numbers are those of the names in the configuration file. */
enum class GameRole : uint8_t {
	Alone, ///< Nobody could join the game.
	Host,  ///< Others could join the game of this player.
	Guest, ///< The player had joined the game of somebody else.
};

/** A saved game that can be continued. */
struct LastGame {
	FiosItem file;       ///< The saved game.
	GameRole role;       ///< How the player took part in it.
	std::string company; ///< Name of the first company of a player, or empty if there is none.
	CalTime::Year year;  ///< Year in the saved game.
};

void RememberRoleInSavedGame(std::string_view filename);
void FindLastGame();
void OfferLastGame();
void RefreshMainMenu();
const std::optional<LastGame> &GetLastGame();
void ContinueLastGame();
void ForgetFormerCompany();
void ReturnToFormerCompany();

#endif /* LAST_GAME_H */

/*
 * This file is part of OpenTTD.
 * OpenTTD is free software; you can redistribute it and/or modify it under the terms of the GNU General Public License as published by the Free Software Foundation, version 2.
 * OpenTTD is distributed in the hope that it will be useful, but WITHOUT ANY WARRANTY; without even the implied warranty of MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.
 * See the GNU General Public License for more details. You should have received a copy of the GNU General Public License along with OpenTTD. If not, see <https://www.gnu.org/licenses/old-licenses/gpl-2.0>.
 */

/** @file last_game.cpp The game a player left last, which the main menu offers to continue. */

#include "stdafx.h"
#include "last_game.h"
#include "company_base.h"
#include "core/backup_type.hpp"
#include "date_func.h"
#include "error.h"
#include "load_check.h"
#include "network/network.h"
#include "network/network_func.h"
#include "openttd.h"
#include "settings_func.h"
#include "settings_type.h"
#include "sl/saveload_func.h"
#include "strings_func.h"

#include "table/strings.h"

#include "safeguards.h"

/** How many saved games are tried, the newest first, until one can be read. */
static constexpr size_t MAX_SAVED_GAMES_TO_TRY = 3;

GameRole _last_game_role; ///< How the player took part in the game that was saved last. Kept in the configuration file.

static std::optional<LastGame> _last_game; ///< The game that the main menu offers to continue.

/**
 * Get the name of a file without its folder.
 * @param path The path of the file.
 * @return Its name.
 */
static std::string_view GetNameOfFile(std::string_view path)
{
	return path.substr(path.find_last_of("/\\") + 1);
}

/**
 * Remember how the player takes part in the game that is being saved, for when it is continued from the main menu.
 * It is written to the configuration files at once, so that it is still known after a crash.
 * @param filename The file that the game is saved in. What is remembered is true for this one only.
 */
void RememberRoleInSavedGame(std::string_view filename)
{
	if (_network_dedicated || _game_mode != GameMode::Normal) return;

	GameRole role = GameRole::Alone;
	if (_networking) role = _network_server ? GameRole::Host : GameRole::Guest;
	const std::string server = role == GameRole::Guest ? _settings_client.network.last_joined : std::string{};
	const std::string_view file = GetNameOfFile(filename);
	if (role == _last_game_role && file == _settings_client.network.last_game_file && server == _settings_client.network.last_game_server) return;

	_last_game_role = role;
	_settings_client.network.last_game_file = file;
	_settings_client.network.last_game_server = server;
	if (_save_config) SaveToConfig(STCF_GENERIC | STCF_PRIVATE); // The address of the server and the name of the file are private.
}

/**
 * Read what the menu and the loading need to know about a saved game, into #_load_check_data.
 * @param file The saved game.
 * @return Whether it can be read.
 */
static bool CheckSavedGame(const FiosItem &file)
{
	_load_check_data.Clear();
	return SaveOrLoad(file.name, SaveLoadOperation::Check, DetailedFileType::GameFile, Subdirectory::None, false) == SaveLoadResult::Ok &&
			_load_check_data.checkable && !_load_check_data.HasErrors();
}

/**
 * Get the name of the first company in #_load_check_data that belongs to a player.
 * @return The name, or an empty string if there is no such company.
 */
static std::string GetCheckedCompanyName()
{
	for (const auto &[index, company] : _load_check_data.companies) {
		if (company->is_ai) continue;
		if (!company->name.empty()) return company->name;

		AutoRestoreBackup landscape_backup(_settings_game.game_creation.landscape, _load_check_data.settings.game_creation.landscape);
		return GetString(company->name_1, company->name_2);
	}
	return {};
}

/**
 * Find the game that the player left last: the newest saved game, whether the player or the program saved it.
 * A saved game is read for this, so it must not be called while another one is being loaded.
 */
void FindLastGame()
{
	_last_game.reset();
	if (_network_dedicated) return;

	WaitTillSaved(); // The game that was left just now may still be on its way to the disk.

	FileList files = FiosGetSavegamesNewestFirst();
	if (files.size() > MAX_SAVED_GAMES_TO_TRY) files.resize(MAX_SAVED_GAMES_TO_TRY);

	for (const FiosItem &file : files) {
		if (!CheckSavedGame(file)) continue;
		if (_load_check_data.companies.empty()) continue; // A world from the scenario editor is not a game.

		/* Of any other file nobody knows whether it was played with others, so nobody is let into it, and no server is asked for it. */
		GameRole role = GetNameOfFile(file.name) == _settings_client.network.last_game_file ? _last_game_role : GameRole::Alone;
		if (role == GameRole::Guest && _settings_client.network.last_game_server.empty()) role = GameRole::Alone;
		_last_game = {file, role, GetCheckedCompanyName(), CalTime::ConvertDateToYMD(_load_check_data.current_date).year};
		break;
	}
	_load_check_data.Clear();
}

/**
 * Get the game that the player left last.
 * @return The game that #FindLastGame found, or \c std::nullopt if there is none.
 */
const std::optional<LastGame> &GetLastGame()
{
	return _last_game;
}

/** Continue the last game the way it was played: alone, as the host of others, or on the server of somebody else. */
void ContinueLastGame()
{
	if (!_last_game.has_value()) return;
	const LastGame &game = *_last_game;

	if (game.role != GameRole::Alone && !_network_available) {
		ShowErrorMessage(GetEncodedString(STR_NETWORK_ERROR_NOTAVAILABLE), {}, WarningLevel::Error);
		return;
	}

	if (game.role == GameRole::Guest) {
		/* The saved game is only a copy, the others go on with that of the server. */
		NetworkClientConnectGame(_settings_client.network.last_game_server, COMPANY_SPECTATOR);
		return;
	}

	/* The window for loading shows what is wrong with a saved game that cannot be loaded as it was. What the player chooses there may be any other game, so it is not opened to others. */
	if (!CheckSavedGame(game.file) || (_load_check_data.HasNewGrfs() && _load_check_data.grf_compatibility == GRFListCompatibility::NotFound)) {
		_is_network_server = false;
		ShowSaveLoadDialog(AbstractFileType::Savegame, SaveLoadOperation::Load);
		return;
	}

	_is_network_server = game.role == GameRole::Host;
	_file_to_saveload.Set(game.file);
	_switch_mode = SwitchMode::LoadGame;
	ClearErrorMessages();
}

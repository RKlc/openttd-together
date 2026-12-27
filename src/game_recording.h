/*
 * This file is part of OpenTTD.
 * OpenTTD is free software; you can redistribute it and/or modify it under the terms of the GNU General Public License as published by the Free Software Foundation, version 2.
 * OpenTTD is distributed in the hope that it will be useful, but WITHOUT ANY WARRANTY; without even the implied warranty of MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.
 * See the GNU General Public License for more details. You should have received a copy of the GNU General Public License along with OpenTTD. If not, see <https://www.gnu.org/licenses/gpl-2.0>.
 */

/**
 * @file game_recording.h A recording of the game for finding faults, and its playback.
 *
 * The same saved game and the same commands at the same steps give the same world on every computer; network games rest on that. So a recording is the game as
 * it was when the recording began, and one line for each command that was executed since then, of all players. It lies beside the settings in the folder
 * "recording", and the one before it in "recording-1". Neither what is said in the chat nor passwords or addresses are in it. The saved game in it is like every other one.
 */

#ifndef GAME_RECORDING_H
#define GAME_RECORDING_H

#include "command_type.h"
#include "company_type.h"
#include "tile_type.h"

/** Where in a step of the game a command is executed. */
enum class RecordingPoint : char {
	Before = 'b', ///< Before the step: orders of the players, and all commands of a network game.
	World = '-', ///< In the step, by the world itself. This is not recorded, for the world does it again when it is played back.
	Script = 's', ///< In the step, where computer players and game scripts have their turn.
	Window = 'w', ///< At the end of the step, by a window.
};

/** One line of a recording. */
struct RecordedGameLine {
	/** What the line is about. */
	enum class Kind : uint8_t {
		Command, ///< A command that was executed.
		Cheat, ///< A cheat that changes the world without a command.
		Check, ///< What the world looked like.
		End, ///< The same, at the end of the recording.
	};

	Kind kind = Kind::Command; ///< What the line is about.
	uint64_t step = 0; ///< How many steps of the game there were since the recording began, those while it was paused as well.
	RecordingPoint point = RecordingPoint::Before; ///< Where in this step.
	std::string date; ///< The day in the game, as year-month-day.
	std::string clock; ///< The time of day at the player's desk, as hours:minutes:seconds.
	CompanyID company = CompanyID::Invalid(); ///< Of a command: who gave it.
	uint32_t number = 0; ///< The number of the command or of the cheat.
	uint32_t tile = 0; ///< Of a command: where.
	int64_t value = 0; ///< Of a cheat: its new value.
	std::vector<uint8_t> payload; ///< Of a command: everything else about it.
	std::string text; ///< Of a command: its name. Of a check: what the world looked like.

	std::string Write() const;
	static std::optional<RecordedGameLine> Read(std::string_view line);
};

/** What the game does with recordings at the moment. */
enum class GameRecordingState : uint8_t {
	Idle, ///< Nothing.
	Recording, ///< The game is recorded.
	Playing, ///< A recording is played back.
	Stopped, ///< The playback stands still at the date that was asked for.
};
extern GameRecordingState _game_recording_state;

/** Is this world played back at the moment? Then only the recording may change it. @return True while the playback runs or stands still. */
inline bool IsGamePlaybackActive() { return _game_recording_state == GameRecordingState::Playing || _game_recording_state == GameRecordingState::Stopped; }

void GameRecordingBeginStep();
void GameRecordingEndStep();
void GameRecordingReachPoint(RecordingPoint point);

/** The step of the game has come to a certain point. @param point Which one. */
inline void GameRecordingAt(RecordingPoint point)
{
	if (_game_recording_state != GameRecordingState::Idle) GameRecordingReachPoint(point);
}

void RecordGameCommand(Commands cmd, TileIndex tile, const CommandPayloadBase &payload, CompanyID company);
void RecordGameCheat(uint32_t number, int64_t value);
void RestartGameRecording();
void EndGameRecording();

bool IsGamePlaybackWorld();
bool IsCommandRefusedByPlayback();
void ControlGamePlayback(std::span<std::string_view> arguments);
void StartRequestedGamePlayback();
void RunGamePlayback();

#endif /* GAME_RECORDING_H */

/*
 * This file is part of OpenTTD.
 * OpenTTD is free software; you can redistribute it and/or modify it under the terms of the GNU General Public License as published by the Free Software Foundation, version 2.
 * OpenTTD is distributed in the hope that it will be useful, but WITHOUT ANY WARRANTY; without even the implied warranty of MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.
 * See the GNU General Public License for more details. You should have received a copy of the GNU General Public License along with OpenTTD. If not, see <https://www.gnu.org/licenses/gpl-2.0>.
 */

/** @file game_recording.cpp A recording of the game for finding faults, and its playback. */

#include "stdafx.h"
#include "game_recording.h"
#include "ai/ai.hpp"
#include "command_func.h"
#include "command_table.h"
#include "company_base.h"
#include "company_func.h"
#include "console_func.h"
#include "core/format.hpp"
#include "core/random_func.hpp"
#include "core/serialisation.hpp"
#include "core/string_consumer.hpp"
#include "date_func.h"
#include "debug.h"
#include "fileio_func.h"
#include "fileio_type.h"
#include "game/game.hpp"
#include "map_func.h"
#include "misc_cmd.h"
#include "network/network.h"
#include "network/network_func.h"
#include "network/core/network_game_info.h"
#include "network/network_internal.h"
#include "newgrf_config.h"
#include "openttd.h"
#include "progress.h"
#include "session_log.h"
#include "settings_type.h"
#include "sl/saveload_func.h"
#include "station_base.h"
#include "string_func.h"
#include "town.h"
#include "vehicle_base.h"
#include "video/video_driver.hpp"
#include "walltime_func.h"
#include "window_func.h"

#include <chrono>
#include <filesystem>
#include <fstream>

#include "safeguards.h"

static constexpr std::string_view RECORDING_HEADER = "OpenTTD Together recording 1"; ///< The first line of every recording.
static constexpr size_t MAX_RECORDING_SIZE = 64 * 1024 * 1024; ///< When the steps take more room than this, in bytes, a new recording begins.
static constexpr uint RECORDING_CHECK_STEPS = 2048; ///< So many steps in which the world went on lie between two checks: a minute at the usual speed.
static constexpr uint64_t STEPS_AFTER_BROKEN_END = 2 * RECORDING_CHECK_STEPS; ///< A recording that breaks off is played back so many steps longer, for what ended it came after its last line.
static constexpr uint MAP_TILES_PER_CHECK = 1 << 20; ///< A check looks at so many tiles, the next one at the next ones, so that it takes no time on a large map either.

GameRecordingState _game_recording_state = GameRecordingState::Idle;

static std::optional<FileHandle> _recorded_steps; ///< The file with the commands, while the game is recorded.
static size_t _recorded_size = 0; ///< How long it is, in bytes.
static bool _recording_restart = false; ///< The world was changed in a way that no line can tell. A new recording has to begin.
static bool _recording_fresh_world = false; ///< The world was just made or loaded, nothing has happened in it yet.
static bool _recording_sync_asked = false; ///< The host has told all players to calculate their caches anew.
static bool _recording_sync_done = false; ///< They have done so.
static bool _playback_world = false; ///< This world comes from a recording. It is not recorded again, nor saved by itself.

static uint64_t _recording_step = 0; ///< How many steps there were since the recording began.
static uint _recording_steps_to_check = 0; ///< So many steps in which the world goes on until the next check.
static uint _recording_checks = 0; ///< How many checks there were.
static RecordingPoint _recording_point = RecordingPoint::Before; ///< Where in the step the game is.

std::string RecordedGameLine::Write() const
{
	switch (this->kind) {
		case Kind::Command:
			return fmt::format("cmd {} {} {} {} {} {} {} {} {}\n", this->step, static_cast<char>(this->point), this->date, this->clock, this->company.base(), this->number, this->tile,
					this->payload.empty() ? "-" : FormatArrayAsHex(this->payload, false), this->text);
		case Kind::Cheat: return fmt::format("cheat {} {} {} {} {}\n", this->step, this->date, this->clock, this->number, this->value);
		case Kind::Check: return fmt::format("check {} {} {} {}\n", this->step, this->date, this->clock, this->text);
		case Kind::End: return fmt::format("end {} {} {} {}\n", this->step, this->date, this->clock, this->text);
		default: NOT_REACHED();
	}
}

/**
 * Read a line of a recording.
 * @param line The line, without its end.
 * @return What it says, or nothing if it is not whole.
 */
/* static */ std::optional<RecordedGameLine> RecordedGameLine::Read(std::string_view line)
{
	auto word = [&line]() {
		const size_t end = line.find(' ');
		const std::string_view found = line.substr(0, end);
		line.remove_prefix(end == std::string_view::npos ? line.size() : end + 1);
		return found;
	};
	bool good = true;
	auto number = [&]<typename T>(T &into) {
		auto value = ParseInteger<T>(word());
		if (value.has_value()) into = *value; else good = false;
	};

	RecordedGameLine l;
	const std::string_view kind = word();
	if (kind == "cmd") {
		l.kind = Kind::Command;
	} else if (kind == "cheat") {
		l.kind = Kind::Cheat;
	} else if (kind == "check") {
		l.kind = Kind::Check;
	} else if (kind == "end") {
		l.kind = Kind::End;
	} else {
		return std::nullopt;
	}

	number(l.step);
	if (l.kind == Kind::Command) {
		const std::string_view point = word();
		if (point != "b" && point != "s" && point != "w") return std::nullopt;
		l.point = static_cast<RecordingPoint>(point[0]);
	}
	l.date = word();
	l.clock = word();
	if (l.kind == Kind::Command) {
		uint8_t company = 0;
		number(company);
		l.company = static_cast<CompanyID>(company);
		number(l.number);
		number(l.tile);
		const std::string_view hex = word();
		if (hex != "-") {
			if (hex.empty() || hex.size() % 2 != 0) return std::nullopt;
			l.payload.reserve(hex.size() / 2);
			for (size_t i = 0; i < hex.size(); i += 2) {
				auto byte = ParseInteger<uint8_t>(hex.substr(i, 2), 16);
				if (!byte.has_value()) return std::nullopt;
				l.payload.push_back(*byte);
			}
		}
	} else if (l.kind == Kind::Cheat) {
		number(l.number);
		number(l.value);
	}
	l.text = line;
	if (!good || l.clock.empty() || (l.text.empty() && l.kind != Kind::Cheat)) return std::nullopt; // The program ended while it wrote this line.
	return l;
}

/** The day in the game, as year-month-day. @return The day. */
static std::string RecordingDate()
{
	const CalTime::YearMonthDay &ymd = CalTime::CurYMD();
	return fmt::format("{:04}-{:02}-{:02}", ymd.year.base(), ymd.month + 1, ymd.day);
}

/** Puts numbers together into one that tells whether any of them is another. */
struct RecordingHash {
	uint64_t value = 14695981039346656037ULL; ///< The number so far.

	void Add(uint64_t number) { this->value = (this->value ^ number) * 1099511628211ULL; this->value ^= this->value >> 32; }
};

/**
 * What the world looks like, in one line. This only reads: not even a cache may be filled here, for in a network game nobody else does it at this moment.
 * @return The line: pairs of what it is about and what it is.
 */
static std::string DescribeWorldForRecording()
{
	RecordingHash vehicles, stations, towns, map;
	for (const Vehicle *v : Vehicle::Iterate()) {
		vehicles.Add(v->index.base());
		vehicles.Add(v->tile.base());
		vehicles.Add(static_cast<uint32_t>(v->x_pos));
		vehicles.Add(static_cast<uint32_t>(v->y_pos));
		vehicles.Add(v->cur_speed);
		vehicles.Add(v->cargo.TotalCount());
	}
	for (const Station *st : Station::Iterate()) {
		stations.Add(st->index.base());
		for (const GoodsEntry &goods : st->goods) stations.Add(goods.CargoTotalCount() * 256ULL + goods.rating);
	}
	for (const Town *t : Town::Iterate()) {
		towns.Add(t->index.base());
		towns.Add(t->cache.population);
	}
	const uint tiles = std::min<uint>(Map::Size(), MAP_TILES_PER_CHECK);
	const uint first = (_recording_checks * tiles) % Map::Size();
	for (uint i = first; i < first + tiles; i++) {
		const Tile::TileBase &m = _m[TileIndex(i)];
		const Tile::TileExtended &e = _me[TileIndex(i)];
		map.Add(static_cast<uint64_t>(m.type) << 56 | static_cast<uint64_t>(m.height) << 48 | static_cast<uint64_t>(m.m2) << 32 | static_cast<uint64_t>(m.m1) << 24 | static_cast<uint64_t>(m.m3) << 16 | static_cast<uint64_t>(m.m4) << 8 | m.m5);
		map.Add(static_cast<uint64_t>(e.m6) << 32 | static_cast<uint64_t>(e.m7) << 16 | e.m8);
	}

	format_buffer text;
	text.format("random {:08x}{:08x} vehicles {:016x} stations {:016x} towns {:016x} map {:016x}", _random.state[0], _random.state[1], vehicles.value, stations.value, towns.value, map.value);
	for (const Company *c : Company::Iterate()) text.format(" money-of-{} {}", c->index.base() + 1, static_cast<int64_t>(c->money));
	return text.to_string();
}

/** Write something into the recording. It is on the disk when this returns, so that a crash loses nothing. @param line What to write. */
static void WriteIntoRecording(std::string_view line)
{
	if (!_recorded_steps.has_value()) return;
	fwrite(line.data(), 1, line.size(), *_recorded_steps);
	fflush(*_recorded_steps);
	_recorded_size += line.size();
}

/**
 * Begin a line of the recording at this moment.
 * @param kind What it is about.
 * @return The line.
 */
static RecordedGameLine LineForThisMoment(RecordedGameLine::Kind kind)
{
	RecordedGameLine line;
	line.kind = kind;
	line.step = _recording_step;
	line.point = _recording_point;
	line.date = RecordingDate();
	format_buffer clock;
	LocalTime::FormatTo(clock, "%H:%M:%S");
	line.clock = clock.to_string();
	return line;
}

/** Record what the world looks like. @param kind A check, or the end. */
static void RecordCheck(RecordedGameLine::Kind kind)
{
	RecordedGameLine line = LineForThisMoment(kind);
	line.text = DescribeWorldForRecording();
	WriteIntoRecording(line.Write());
	_recording_checks++;
	_recording_steps_to_check = RECORDING_CHECK_STEPS;
}

/** End the recording, if there is one. */
static void CloseRecording()
{
	if (_game_recording_state != GameRecordingState::Recording) return;
	_recording_point = RecordingPoint::Before;
	RecordCheck(RecordedGameLine::Kind::End);
	_recorded_steps.reset();
	_game_recording_state = GameRecordingState::Idle;
	SessionLog("The recording of the game ends.");
}

/** Begin a recording with the world as it is now, and keep the one before. */
static void OpenRecording()
{
	CloseRecording();
	_recording_restart = false;
	WaitTillSaved(); // It may still be the beginning of the last recording that is written.

	std::error_code error; // Whatever fails here shows when the file is opened.
	std::string folder = _personal_dir + "recording";
	std::filesystem::remove_all(OTTD2FS(_personal_dir + "recording-1"), error);
	std::filesystem::rename(OTTD2FS(folder), OTTD2FS(_personal_dir + "recording-1"), error);
	if (std::filesystem::exists(OTTD2FS(folder), error)) {
		/* On Windows a folder with an open file cannot be renamed: another copy of the program records there. */
		folder = _personal_dir + "recording-second";
		std::filesystem::remove_all(OTTD2FS(folder), error);
	}
	std::filesystem::create_directories(OTTD2FS(folder), error);

	_recorded_steps = FileHandle::Open(folder + PATHSEP "steps.log", "wb");
	if (!_recorded_steps.has_value()) {
		_settings_client.gui.record_game = false; // Else it would be tried again at every step.
		SessionLog("The game cannot be recorded, for the file cannot be written.");
		return;
	}

	/* The kind of saved game that a joining player gets: it has everything in it that a running game needs to go on in the very same way, but no passwords. */
	if (SaveOrLoad(folder + PATHSEP "start.sav", SaveLoadOperation::Save, DetailedFileType::GameFile, Subdirectory::None, true, SMF_NET_SERVER) != SaveLoadResult::Ok) {
		_settings_client.gui.record_game = false;
		_recorded_steps.reset();
		SessionLog("The game cannot be recorded, for it cannot be saved.");
		return;
	}

	bool scripts = Game::GetInstance() != nullptr;
	for (const Company *c : Company::Iterate()) scripts |= c->is_ai;
	if (_networking) scripts = false; // In a network game their orders come to everybody like those of the players.
	format_buffer header;
	header.format("{}\nprogram {}\nbegins {} ", RECORDING_HEADER, GetNetworkRevisionString(), RecordingDate());
	LocalTime::FormatTo(header, "%Y-%m-%d %H:%M:%S");
	header.format("\nnetwork {}\nplayer {}\nscripts {}\ncaches {}\n", _networking ? (_network_server ? "host" : "guest") : "no", _local_company.base(), scripts ? 1 : 0,
			!_networking || _network_server || _recording_fresh_world ? 1 : 0);
	_recorded_size = 0;
	WriteIntoRecording(header);

	_game_recording_state = GameRecordingState::Recording;
	_recording_step = 0;
	_recording_checks = 0;
	_recording_point = RecordingPoint::Before;
	RecordCheck(RecordedGameLine::Kind::Check);
	SessionLog("A recording of the game begins.");
}

/** Begin a recording as soon as everything is ready for it. */
static void TryToOpenRecording()
{
	/* A program that loads the game calculates everything anew that is not saved. The game that is recorded has to do the same, else the two could go different ways. In a network game
	 * all players have to do it in the same step, as they do before somebody joins. Only the host can tell them. A guest has just loaded the world, or begins without it. */
	if (!_networking) {
		CmdSyncJoinCaches(DoCommandFlag::Execute);
	} else if (_network_server) {
		if (!_recording_sync_asked) {
			_recording_sync_asked = true;
			_recording_sync_done = false;
			Command<Commands::SyncJoinCaches>::Post();
			return;
		}
		if (!_recording_sync_done) return;
		_recording_sync_asked = false;
	}
	OpenRecording();
}

/**
 * Record a command, if the game is recorded. This is called right before it is executed.
 * @param cmd The command.
 * @param tile Where.
 * @param payload Everything else about it.
 * @param company Who gave it.
 */
void RecordGameCommand(Commands cmd, TileIndex tile, const CommandPayloadBase &payload, CompanyID company)
{
	if (cmd == Commands::SyncJoinCaches) _recording_sync_done = true;
	if (_game_recording_state != GameRecordingState::Recording || _recording_point == RecordingPoint::World) return;
	if (cmd == Commands::CompanyAllowListControl) return; // This has the key of a player in it, and says only who may join.

	RecordedGameLine line = LineForThisMoment(RecordedGameLine::Kind::Command);
	line.company = company;
	line.number = to_underlying(cmd);
	line.tile = tile.base();
	payload.Serialise(BufferSerialisationRef(line.payload));
	line.text = _command_proc_table[cmd].name;
	WriteIntoRecording(line.Write());
}

/**
 * Record a cheat that changes the world without a command, if the game is recorded.
 * @param number Which one.
 * @param value Its new value.
 */
void RecordGameCheat(uint32_t number, int64_t value)
{
	if (_game_recording_state != GameRecordingState::Recording) return;
	RecordedGameLine line = LineForThisMoment(RecordedGameLine::Kind::Cheat);
	line.number = number;
	line.value = value;
	WriteIntoRecording(line.Write());
}

/** The world was changed in a way that a recording cannot tell, such as by other graphics sets: a new one has to begin. */
void RestartGameRecording()
{
	_recording_restart = true;
}

/** Another world begins, or the program ends. */
void EndGameRecording()
{
	CloseRecording();
	_recorded_steps.reset();
	_game_recording_state = GameRecordingState::Idle;
	_playback_world = false;
	_recording_restart = false;
	_recording_sync_asked = false;
	_recording_fresh_world = true;
}

/* From here on it is about the playback. */

static std::string _playback_request; ///< The folder with the recording that is to be played back next, with a separator at its end.
static std::ifstream _playback_file; ///< The steps of the recording that is played back.
static std::optional<RecordedGameLine> _playback_line; ///< The next line.
static std::optional<uint32_t> _playback_until_month; ///< Stop when this month begins, counted from the year 0.
static std::string _playback_until_clock; ///< Stop at this time of day at the player's desk, as hours:minutes or hours:minutes:seconds, or at none.
static std::string _playback_last_clock; ///< The time of day in the line before the next one.
static bool _playback_slow = false; ///< At the usual speed, for watching.
static bool _playback_network = false; ///< A network game was recorded.
static CompanyID _playback_viewer = COMPANY_SPECTATOR; ///< The company of the player who made the recording.
static uint64_t _playback_last_step = 0; ///< The step of the last line.
static uint _playback_commands = 0; ///< So many commands were executed.
static uint _playback_refused = 0; ///< So many of them did not succeed.
static uint _playback_good_checks = 0; ///< So many checks have found the same world.
static uint _playback_bad_checks = 0; ///< So many have found another one.
static bool _playback_loading = false; ///< The world of a recording is being loaded.
static bool _playback_scripts_told = false; ///< It was said that computer players are not supported.
static std::chrono::steady_clock::time_point _playback_begin; ///< When the playback began.

/** Say something about the playback, in the console, in the terminal and in the session log. @param what The words. */
static void TellAboutPlayback(const std::string &what)
{
	IConsolePrint(CC_INFO, "Playback: {}", what);
	Debug(misc, 0, "Playback: {}", what);
	SessionLog("Playback: " + what);
}

/** Read the next line of the recording. */
static void ReadPlaybackLine()
{
	if (_playback_line.has_value()) _playback_last_clock = _playback_line->clock;
	_playback_line.reset();
	std::string text;
	while (!_playback_line.has_value() && std::getline(_playback_file, text)) {
		if (_playback_file.eof()) return; // Without an end the line is not whole.
		_playback_line = RecordedGameLine::Read(text);
		if (!_playback_line.has_value()) TellAboutPlayback("a line cannot be read: " + text.substr(0, 60));
	}
	if (_playback_line.has_value()) _playback_last_step = _playback_line->step;
}

/** Computer players and game scripts have an inner life of which a recording knows nothing. */
static void TellAboutScripts()
{
	if (std::exchange(_playback_scripts_told, true)) return;
	TellAboutPlayback("there are computer players or a game script in this recording. That is not supported: they do not think here, only their recorded orders are carried out, and the worlds may differ.");
}

/** Show the world to whoever plays the recording back, through the eyes of the player who made it. */
static void LookAtPlayback()
{
	SetLocalCompany(Company::IsValidID(_playback_viewer) ? _playback_viewer : COMPANY_SPECTATOR);
	MarkWholeScreenDirty();
}

/** The playback has come to its end. The world becomes a usual one, and stands still. @param why What to say. */
static void FinishPlayback(const std::string &why)
{
	_game_recording_state = GameRecordingState::Idle;
	_playback_file.close();
	_playback_line.reset();
	_pause_mode = PauseMode::Normal;
	SetWindowDirty(WindowClass::MainToolbar, 0);
	LookAtPlayback();

	TellAboutPlayback(fmt::format("{} It is {}. {} steps, {} commands ({} of them refused) in {} s.", why, RecordingDate(), _recording_step, _playback_commands, _playback_refused,
			std::chrono::duration_cast<std::chrono::seconds>(std::chrono::steady_clock::now() - _playback_begin).count()));
	if (_playback_bad_checks == 0) {
		TellAboutPlayback(fmt::format("THE SAME WORLD at all {} checks.", _playback_good_checks));
	} else {
		TellAboutPlayback(fmt::format("ANOTHER WORLD at {} of {} checks.", _playback_bad_checks, _playback_bad_checks + _playback_good_checks));
	}

	if (std::string_view(VideoDriver::GetInstance()->GetName()) == "null") _exit_game = true; // Nobody is there to look at it.
}

/** Compare the world with what the recording says about it. @param line The line of the recording. */
static void PlayRecordedCheck(const RecordedGameLine &line)
{
	const std::string now = DescribeWorldForRecording();
	_recording_checks++;
	if (now == line.text && RecordingDate() == line.date) {
		_playback_good_checks++;
		Debug(misc, 1, "Playback: the same world at step {}, {}, {}", line.step, line.date, line.clock);
		return;
	}
	if (_playback_bad_checks++ != 0) return;

	/* Both have pairs of words. Say which ones differ. */
	std::string different;
	StringConsumer a(now), b(line.text);
	while (a.AnyBytesLeft() || b.AnyBytesLeft()) {
		const std::string_view name = a.ReadUntilChar(' ', StringConsumer::SKIP_ONE_SEPARATOR);
		const std::string_view value = a.ReadUntilChar(' ', StringConsumer::SKIP_ONE_SEPARATOR);
		const std::string_view old_name = b.ReadUntilChar(' ', StringConsumer::SKIP_ONE_SEPARATOR);
		const std::string_view old_value = b.ReadUntilChar(' ', StringConsumer::SKIP_ONE_SEPARATOR);
		if (name != old_name || value != old_value) different += fmt::format("{}{}", different.empty() ? "" : ", ", name.empty() ? old_name : name);
	}
	TellAboutPlayback(fmt::format("the FIRST DIFFERENCE is at step {}, {} (now {}), {} by the clock: {}. The check before it was right, or there was none.", line.step, line.date, RecordingDate(), line.clock, different));
}

/** Execute a recorded command. @param line The line of the recording. */
static void PlayRecordedCommand(const RecordedGameLine &line)
{
	const Commands cmd = static_cast<Commands>(line.number);
	if (!IsValidCommand(cmd) || line.text != _command_proc_table[cmd].name) {
		if (_playback_refused++ == 0) TellAboutPlayback(fmt::format("this program does not know the command {} {}. The recording was made with another version.", line.number, line.text));
		return;
	}

	const CommandInfo &info = _command_proc_table[cmd];
	const StringValidationSettings strings{StringValidationSetting::AllowControlCode, StringValidationSetting::ReplaceWithQuestionMark};
	DeserialisationBuffer buffer(line.payload.data(), line.payload.size());
	extern CommandPayloadBaseUniquePtr DeserialiseSimpleCommandPayload(const CommandPayloadBase::Operations &ops, DeserialisationBuffer &buffer, StringValidationSettings default_string_validation);
	CommandPayloadBaseUniquePtr payload = info.payload_deserialiser != nullptr ? info.payload_deserialiser(buffer, strings) : DeserialiseSimpleCommandPayload(info.operations, buffer, strings);
	bool succeeded = false;
	if (payload != nullptr && !buffer.error) {
		_current_company = line.company;
		succeeded = DoCommandPImplementation(cmd, TileIndex(line.tile), *payload, STR_NULL, CommandCallback::None, 0, DCIF_NETWORK_COMMAND | DCIF_NOT_MY_CMD | DCIF_NO_ESTIMATE);
		_current_company = _local_company;
	}
	_playback_commands++;
	if (!succeeded && _playback_refused++ == 0) {
		TellAboutPlayback(fmt::format("the first command that did not succeed is at step {}, {}: {} of company {} at tile {}. In the game it may have failed as well.", line.step, line.date, line.text, line.company.base() + 1, line.tile));
	}
}

/** Has the playback come to where it shall stop? @return True if so. */
static bool IsPlaybackAtItsStop()
{
	if (_playback_until_month.has_value()) return CalTime::CurYear().base() * 12u + CalTime::CurMonth() >= *_playback_until_month;
	/* Only the lines know the time of day. While the game goes on there is one at least once a minute. */
	if (_playback_until_clock.empty() || !_playback_line.has_value()) return false;
	const std::string &before = _playback_last_clock, &now = _playback_line->clock;
	if (before <= now) return before < _playback_until_clock && _playback_until_clock <= now;
	return before < _playback_until_clock || _playback_until_clock <= now; // Midnight lies between them.
}

/** Execute everything that the recording has for this point of this step. */
static void PlayRecordedPoint()
{
	while (_playback_line.has_value() && _game_recording_state == GameRecordingState::Playing) {
		const RecordedGameLine &line = *_playback_line;
		if (line.step > _recording_step) return;
		/* What belongs to a point that did not come, because the worlds differ already, is done now. */
		if (line.step == _recording_step && line.point != _recording_point && !(line.point == RecordingPoint::Script && _recording_point == RecordingPoint::Window)) return;

		switch (line.kind) {
			case RecordedGameLine::Kind::Command:
				if (line.point == RecordingPoint::Script) TellAboutScripts();
				PlayRecordedCommand(line);
				break;

			case RecordedGameLine::Kind::Cheat: {
				extern void PlayRecordedCheat(uint32_t number, int64_t value);
				PlayRecordedCheat(line.number, line.value);
				break;
			}

			case RecordedGameLine::Kind::Check:
				PlayRecordedCheck(line);
				break;

			case RecordedGameLine::Kind::End:
				PlayRecordedCheck(line);
				FinishPlayback("The recording ends here.");
				return;
		}
		ReadPlaybackLine();
	}
}

/** Load the world with which a recording begins, and begin to play it back. */
static void OpenPlayback()
{
	const std::string folder = std::exchange(_playback_request, {});

	_playback_file.close();
	_playback_file.clear();
	_playback_file.open(std::filesystem::path(OTTD2FS(folder + "steps.log")), std::ios::binary);
	std::string text;
	if (!_playback_file.is_open() || !std::getline(_playback_file, text) || text != RECORDING_HEADER) {
		TellAboutPlayback("there is no recording in " + folder);
		if (std::string_view(VideoDriver::GetInstance()->GetName()) == "null") _exit_game = true;
		return;
	}

	std::string program, network = "no";
	uint8_t player = COMPANY_SPECTATOR.base();
	bool scripts = false, caches = true;
	for (int i = 0; i < 6 && std::getline(_playback_file, text); i++) {
		StringConsumer line(text);
		const std::string_view name = line.ReadUntilChar(' ', StringConsumer::SKIP_ONE_SEPARATOR);
		const std::string_view value = line.GetLeftData();
		if (name == "program") program = value;
		if (name == "network") network = value;
		if (name == "player") player = ParseInteger<uint8_t>(value).value_or(player);
		if (name == "scripts") scripts = value == "1";
		if (name == "caches") caches = value == "1";
	}
	TellAboutPlayback(fmt::format("{}, a game {}.", folder, network == "no" ? "alone" : network == "host" ? "over the network, recorded by its host" : "over the network, recorded by a guest"));

	if (_networking) NetworkDisconnect();
	_is_network_server = false;
	_switch_mode = SwitchMode::None;
	AI::KillAll();
	WaitTillSaved();
	ResetGRFConfig(true);
	ResetWindowSystem();

	/* Load it as a player does who joins. A program that loads a game for itself repairs a few things in it, and the game that was recorded did not. */
	_playback_loading = true;
	_networking = true;
	_network_server = false;
	_network_own_client_id = ClientID::Invalid;
	_game_mode = GameMode::Normal;
	const SaveLoadResult result = SaveOrLoad(folder + "start.sav", SaveLoadOperation::Load, DetailedFileType::GameFile, Subdirectory::None);
	_networking = false;
	_playback_loading = false;
	if (result != SaveLoadResult::Ok) {
		TellAboutPlayback("start.sav cannot be loaded: " + GetSaveLoadErrorMessage().GetDecodedString());
		_playback_file.close();
		_switch_mode = SwitchMode::Menu;
		if (std::string_view(VideoDriver::GetInstance()->GetName()) == "null") _exit_game = true;
		return;
	}

	_game_recording_state = GameRecordingState::Playing;
	_playback_world = true;
	_playback_network = network != "no";
	_playback_viewer = static_cast<CompanyID>(player);
	_recording_step = 0;
	_recording_checks = 0;
	_recording_point = RecordingPoint::Before;
	_playback_commands = _playback_refused = _playback_good_checks = _playback_bad_checks = 0;
	_playback_scripts_told = false;
	_playback_last_step = 0;
	_playback_begin = std::chrono::steady_clock::now();
	SetLocalCompany(_playback_network || !Company::IsValidID(_playback_viewer) ? COMPANY_SPECTATOR : _playback_viewer);

	if (program != GetNetworkRevisionString()) TellAboutPlayback(fmt::format("the recording was made with {}, and this is {}. Only the same program is sure to build the same world.", program, GetNetworkRevisionString()));
	if (scripts) TellAboutScripts();
	if (!caches) TellAboutPlayback("a guest has begun this recording in the middle of the game. The host does better: small differences are possible.");
	ReadPlaybackLine();
	if (_playback_line.has_value()) _playback_last_clock = _playback_line->clock.starts_with(_playback_until_clock) ? "" : _playback_line->clock;
}

/** Begin the playback that was asked for in the console, if there is one. This is called between two steps. */
void StartRequestedGamePlayback()
{
	if (!_playback_request.empty() && !HasModalProgress()) OpenPlayback();
}

/** Play back as many steps as the time between two pictures allows, or one if it shall go at the usual speed. */
void RunGamePlayback()
{
	if (_game_recording_state == GameRecordingState::Stopped) return;
	const auto begin = std::chrono::steady_clock::now();
	do {
		if (IsPlaybackAtItsStop()) {
			_game_recording_state = GameRecordingState::Stopped;
			_playback_until_month.reset();
			_playback_until_clock.clear();
			LookAtPlayback();
			TellAboutPlayback(fmt::format("it stands still on {} at step {}. {} checks right, {} wrong. 'playback on' goes on, 'playback slow' at the usual speed, 'playback end' hands the world over to you.", RecordingDate(), _recording_step, _playback_good_checks, _playback_bad_checks));
			if (std::string_view(VideoDriver::GetInstance()->GetName()) == "null") _exit_game = true;
			return;
		}
		if (!_playback_line.has_value() && _recording_step > _playback_last_step + STEPS_AFTER_BROKEN_END) {
			FinishPlayback("The recording breaks off here: the program that made it did not end as it should.");
			return;
		}

		/* The world of a network game is played as a player sees it who joined: only what comes from the recording is executed, and nobody decides anything here. */
		_networking = _playback_network;
		extern void StateGameLoop();
		StateGameLoop();
		_networking = false;
	} while (_game_recording_state == GameRecordingState::Playing && !_playback_slow && std::chrono::steady_clock::now() - begin < std::chrono::milliseconds(20));
}

/** Must a command be refused that does not come from the recording? In a game alone the world itself gives some, for example when a company is bankrupt. @return True if so. */
bool IsCommandRefusedByPlayback()
{
	return IsGamePlaybackActive() && (_recording_point != RecordingPoint::World || _networking);
}

/** Does this world come from a recording? @return True if so, also while it is loaded and after the playback. */
bool IsGamePlaybackWorld()
{
	return _playback_world || _playback_loading;
}

/**
 * What was typed in the console: <folder> [<year> [<month>] | <hour>:<minute>], on or slow with the same end, or end.
 * @param arguments The words after the name of the command.
 */
void ControlGamePlayback(std::span<std::string_view> arguments)
{
	const std::string_view what = arguments[0];
	const bool goes_on = what == "on" || what == "slow";
	if ((goes_on || what == "end") && !IsGamePlaybackActive()) {
		IConsolePrint(CC_ERROR, "Nothing is played back.");
		return;
	}
	if (what == "end") {
		FinishPlayback("It was ended.");
		return;
	}

	_playback_until_month.reset();
	_playback_until_clock.clear();
	if (arguments.size() > 1 && arguments[1].find(':') != std::string_view::npos) {
		_playback_until_clock = arguments[1].size() == 4 ? fmt::format("0{}", arguments[1]) : std::string{arguments[1]};
	} else if (arguments.size() > 1) {
		const auto year = ParseInteger<uint32_t>(arguments[1]);
		const auto month = ParseInteger<uint32_t>(arguments.size() > 2 ? arguments[2] : "1");
		if (!year.has_value() || !month.has_value() || *month < 1 || *month > 12) {
			IConsolePrint(CC_ERROR, "That is no date.");
			return;
		}
		_playback_until_month = *year * 12 + *month - 1;
	}
	_playback_slow = what == "slow";

	if (goes_on) {
		if (_game_recording_state == GameRecordingState::Playing) return;
		SetLocalCompany(_playback_network || !Company::IsValidID(_playback_viewer) ? COMPANY_SPECTATOR : _playback_viewer);
		_game_recording_state = GameRecordingState::Playing;
		return;
	}

	std::string folder{what};
	std::error_code error;
	if (!std::filesystem::exists(OTTD2FS(folder), error)) folder = _personal_dir + folder;
	if (!folder.ends_with(PATHSEPCHAR)) folder += PATHSEPCHAR;
	_playback_request = std::move(folder);
}

/* What the game calls at every step. */

/** A step of the game begins, or would begin if the game were not paused. */
void GameRecordingBeginStep()
{
	_recording_point = RecordingPoint::Before;
	if (_game_recording_state == GameRecordingState::Playing) {
		PlayRecordedPoint();
		return;
	}
	if (!_settings_client.gui.record_game || _playback_world || _game_mode != GameMode::Normal) {
		CloseRecording();
	} else if (_game_recording_state != GameRecordingState::Recording || _recording_restart || _recorded_size > MAX_RECORDING_SIZE) {
		TryToOpenRecording();
	} else if (_recording_steps_to_check == 0) {
		RecordCheck(RecordedGameLine::Kind::Check);
	}
	_recording_fresh_world = false;
}

/** The step has come to a certain point. @param point Which one. */
void GameRecordingReachPoint(RecordingPoint point)
{
	_recording_point = point;
	if (_game_recording_state == GameRecordingState::Playing && point != RecordingPoint::World) PlayRecordedPoint();
	if (point == RecordingPoint::Window && _recording_steps_to_check > 0) _recording_steps_to_check--;
}

/** The step has ended. */
void GameRecordingEndStep()
{
	_recording_point = RecordingPoint::Before;
	_recording_step++;
}

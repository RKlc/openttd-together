/*
 * This file is part of OpenTTD.
 * OpenTTD is free software; you can redistribute it and/or modify it under the terms of the GNU General Public License as published by the Free Software Foundation, version 2.
 * OpenTTD is distributed in the hope that it will be useful, but WITHOUT ANY WARRANTY; without even the implied warranty of MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.
 * See the GNU General Public License for more details. You should have received a copy of the GNU General Public License along with OpenTTD. If not, see <https://www.gnu.org/licenses/gpl-2.0>.
 */

/** @file session_log.cpp What has happened since the program was started, so that the cause of a fault can be found afterwards. */

#include "stdafx.h"
#include "session_log.h"
#include "core/format.hpp"
#include "fileio_func.h"
#include "fileio_type.h"
#include "network/core/network_game_info.h"
#include "string_func.h"
#include "thread.h"
#include "together.h"
#include "walltime_func.h"

#include <array>
#include <chrono>
#include <filesystem>
#include <map>
#include <mutex>

#include "safeguards.h"

static constexpr int OLD_SESSION_LOGS = 5; ///< How many logs of earlier sessions are kept.
static constexpr size_t MAX_SESSION_LOG_SIZE = 2 * 1024 * 1024; ///< A log does not become longer than this, in bytes.
static constexpr uint MAX_DEBUG_LINES = 200; ///< At most so many debug messages go into one log.
static constexpr uint MAX_GRAPHICS_LINES = 40; ///< Of those about graphics sets, which can be very many, only so many. They must not take the room of the others.
static constexpr uint MAX_LINES_OF_A_KIND = 20; ///< Nor must the same message about one tile after the other.

static std::mutex _session_log_mutex; ///< Saving and other threads write into the log as well.
static std::optional<FileHandle> _session_log; ///< The log, if it could be opened.
static size_t _session_log_size = 0; ///< How long the log is, in bytes.
static uint _session_debug_lines = 0; ///< How many debug messages are in the log.
static uint _session_graphics_lines = 0; ///< How many debug messages about graphics sets are in the log.
static std::map<std::string, uint, std::less<>> _session_kinds; ///< How many debug messages of each other kind are in the log, by the words they begin with.

/** Holds the log for one thread. If the program crashes while a thread holds it, nobody ever lets go of it: then a line is left out after half a second, for the crash report has to be written. */
struct SessionLogLock {
	std::unique_lock<std::mutex> lock{_session_log_mutex, std::try_to_lock}; ///< The lock.

	SessionLogLock()
	{
		for (int i = 0; i < 100 && !this->lock.owns_lock(); i++) {
			CSleep(5);
			(void)this->lock.try_lock();
		}
	}

	explicit operator bool() const { return this->lock.owns_lock(); }
};

/**
 * Write a line into the session log. It is on the disk when this returns.
 * @param what The line, without its end.
 */
void SessionLog(std::string_view what)
{
	SessionLogLock lock;
	if (!lock || !_session_log.has_value() || _session_log_size > MAX_SESSION_LOG_SIZE) return;

	format_buffer line;
	LocalTime::FormatTo(line, "%Y-%m-%d %H:%M:%S  ");
	line.append(StrMakeValid(what, StringValidationSetting::ReplaceWithQuestionMark));
	line.push_back('\n');
	_session_log_size += line.size();
	if (_session_log_size > MAX_SESSION_LOG_SIZE) line.append("the log ends here, for it is full\n");
	fwrite(line.data(), 1, line.size(), *_session_log);
	fflush(*_session_log);
}

/**
 * Write a debug message of the lowest level into the session log. Nobody sees those on Windows otherwise.
 * @param category What the message is about.
 * @param what The message.
 */
void SessionLogDebug(std::string_view category, std::string_view what)
{
	if (category == "net") return; // These have addresses in them. What the player has to know about the network is shown in a message, and that is in the log.
	bool last_of_kind = false;
	{
		SessionLogLock lock;
		if (!lock || !_session_log.has_value()) return;
		if (category == "grf" || category == "sprite") {
			if (_session_graphics_lines++ >= MAX_GRAPHICS_LINES) return;
		} else {
			if (_session_debug_lines >= MAX_DEBUG_LINES) return;
			uint &lines = _session_kinds[fmt::format("{} {}", category, what.substr(0, std::min<size_t>(what.find_first_of("0123456789"), 24)))];
			if (lines >= MAX_LINES_OF_A_KIND) return;
			last_of_kind = ++lines == MAX_LINES_OF_A_KIND;
			_session_debug_lines++;
		}
	}
	while (!what.empty() && what.back() == '\n') what.remove_suffix(1);
	SessionLog(fmt::format("[{}] {}{}", category, what, last_of_kind ? " (more of these are left out)" : ""));
}

/** Begin a new log for this session, next to the settings, and keep those of the last ones. */
void StartSessionLog()
{
	if (_personal_dir.empty()) return;

	auto name = [](int number) { return OTTD2FS(number == 0 ? _personal_dir + "session.log" : fmt::format("{}session-{}.log", _personal_dir, number)); };
	std::error_code error; // If an old log cannot be renamed, it is written over.
	for (int i = OLD_SESSION_LOGS; i > 0; i--) std::filesystem::rename(name(i - 1), name(i), error);

	/* On Windows a file that is open cannot be renamed. If it is still there, another copy of the program is writing into it, and this one gets a file of its own. */
	const bool second = std::filesystem::exists(name(0), error);

	{
		SessionLogLock lock;
		_session_log = FileHandle::Open(_personal_dir + (second ? "session-second.log" : "session.log"), "wb");
		_session_log_size = 0;
	}
	SessionLog(fmt::format("{} ({}) begins", TOGETHER_NAME, GetNetworkRevisionString()));
}

/** Say in the log that the program ends the way it should. A log without this line belongs to a session that did not. */
void EndSessionLog()
{
	SessionLog("The program ends as it should.");
	SessionLogLock lock;
	_session_log.reset();
}

/** Something that has happened in the interface. */
struct RememberedEvent {
	std::chrono::steady_clock::time_point time{}; ///< When.
	InterfaceEvent event = InterfaceEvent::End; ///< What.
	WindowClass window_class = WindowClass::Invalid; ///< The kind of window.
	int number = 0; ///< The number of the window.
	int detail = 0; ///< The widget, the key, or the size of the interface.
};

static std::array<RememberedEvent, 64> _interface_events{}; ///< The last events, written over in a circle. No memory is asked for, so that they can be read while the program crashes.
static size_t _next_interface_event = 0; ///< Where the next one goes.

/**
 * Remember what has happened in the interface. Only the main thread does this.
 * @param event What has happened.
 * @param window_class The kind of window.
 * @param number The number of the window.
 * @param detail The widget, the key, or the size of the interface.
 */
void RememberInterfaceEvent(InterfaceEvent event, WindowClass window_class, int number, int detail)
{
	_interface_events[_next_interface_event++ % _interface_events.size()] = {std::chrono::steady_clock::now(), event, window_class, number, detail};
}

/**
 * Write the last events of the interface into a report, the newest first.
 * @param buffer The report.
 */
void LogInterfaceEvents(format_target &buffer)
{
	static constexpr std::array<std::string_view, to_underlying(InterfaceEvent::End)> names{"window opened", "window closed", "click", "right click", "key", "new layout"};

	buffer.append("The last events of the interface, newest first (window class, number, widget or key):\n");
	const auto now = std::chrono::steady_clock::now();
	const size_t count = std::min(_next_interface_event, _interface_events.size());
	for (size_t i = 0; i < count; i++) {
		const RememberedEvent &e = _interface_events[(_next_interface_event - 1 - i) % _interface_events.size()];
		if (e.event >= InterfaceEvent::End) continue;
		const auto ago = std::chrono::duration_cast<std::chrono::milliseconds>(now - e.time).count();
		buffer.format(" {:>7}.{:03} s ago  {:<13}  {}, {}, {}\n", ago / 1000, ago % 1000, names[to_underlying(e.event)], to_underlying(e.window_class), e.number, e.detail);
	}
	buffer.push_back('\n');
}

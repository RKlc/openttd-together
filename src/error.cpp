/*
 * This file is part of OpenTTD.
 * OpenTTD is free software; you can redistribute it and/or modify it under the terms of the GNU General Public License as published by the Free Software Foundation, version 2.
 * OpenTTD is distributed in the hope that it will be useful, but WITHOUT ANY WARRANTY; without even the implied warranty of MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.
 * See the GNU General Public License for more details. You should have received a copy of the GNU General Public License along with OpenTTD. If not, see <https://www.gnu.org/licenses/old-licenses/gpl-2.0>.
 */

/** @file error.cpp Reporting of errors. */

#include "stdafx.h"
#include "error_func.h"

#include <iterator>

#if !defined(STRGEN) && !defined(SETTINGSGEN)
#include "session_log.h"

#include <mutex>
#include <set>
#endif

#include "safeguards.h"

[[noreturn]] void not_reached_error(int line, const char *file)
{
	FatalErrorI(fmt::format("NOT_REACHED triggered at line {} of {}", line, file));
}

void assert_str_error(int line, const char *file, const char *expr, std::string_view str)
{
	std::string msg;

	fmt::format_to(std::back_inserter(msg), "Assertion failed at line {} of {}: {}", line, file, expr);
	if (!str.empty()) {
		msg += '\n';
		msg += str;
	}
	FatalErrorI(msg);
}

/* Do strlen here instead of assert call site for common char* case */
void assert_str_error(int line, const char *file, const char *expr, const char *str)
{
	assert_str_error(line, file, expr, std::string_view(str));
}

/* Don't require an extra argument for common case of no extra info */
void assert_str_error(int line, const char *file, const char *expr)
{
	assert_str_error(line, file, expr, std::string_view{});
}

#if !defined(STRGEN) && !defined(SETTINGSGEN)
/** Whether the game goes on when an assertion fails in a source file that only has to do with windows. The tests do not, players do. */
bool _go_on_after_interface_errors = false;

/**
 * An assertion has failed in a source file that only draws windows, or answers what a player does to them.
 * A window that looks wrong is no reason to end the game of everybody. It is written into the session log, once for every place, and the game goes on.
 * The assertions about the world stay as strict as they are, because a damaged world would be saved, and in a network game the computers would drift apart.
 * @param line The line of the assertion.
 * @param file The source file.
 * @param expr What should have been true.
 */
void assert_interface_error(int line, const char *file, const char *expr)
{
	if (!_go_on_after_interface_errors) assert_str_error(line, file, expr);

	static std::mutex mutex; // Viewports and letters are also drawn by other threads.
	static std::set<std::pair<std::string_view, int>> known;
	{
		std::lock_guard<std::mutex> lock(mutex);
		if (!known.emplace(file, line).second) return;
	}
	const std::string message = fmt::format("FAULT IN THE INTERFACE, the game goes on: line {} of {}: {}", line, file, expr);
	SessionLog(message);
	/* Not with fmt::print, which throws an exception where there is no console to write to, as on Windows. */
	fputs(message.c_str(), stderr);
	fputc('\n', stderr);
}
#endif /* !STRGEN && !SETTINGSGEN */

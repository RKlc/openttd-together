/*
 * This file is part of OpenTTD.
 * OpenTTD is free software; you can redistribute it and/or modify it under the terms of the GNU General Public License as published by the Free Software Foundation, version 2.
 * OpenTTD is distributed in the hope that it will be useful, but WITHOUT ANY WARRANTY; without even the implied warranty of MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.
 * See the GNU General Public License for more details. You should have received a copy of the GNU General Public License along with OpenTTD. If not, see <https://www.gnu.org/licenses/gpl-2.0>.
 */

/**
 * @file session_log.h What has happened since the program was started, so that the cause of a fault can be found afterwards.
 *
 * There are two kinds. The session log is a file next to the settings; each line is on the disk before the program goes on. The last events of the interface
 * are only remembered, and become a part of the crash log. Neither holds what a player types, nor passwords, addresses or invite codes.
 */

#ifndef SESSION_LOG_H
#define SESSION_LOG_H

#include "window_type.h"

struct format_target;

/** What can happen in the interface. */
enum class InterfaceEvent : uint8_t {
	Open, ///< A window has opened.
	Close, ///< A window has closed.
	Click, ///< The left mouse button on a widget.
	RightClick, ///< The right mouse button on a widget.
	Key, ///< A key; in a text field and in the console only one that writes nothing.
	Layout, ///< All windows were laid out anew, for another size of the interface, another language or another look.

	End, ///< End marker.
};

void StartSessionLog();
void EndSessionLog();
void SessionLog(std::string_view what);
void SessionLogDebug(std::string_view category, std::string_view what);

void RememberInterfaceEvent(InterfaceEvent event, WindowClass window_class, int number, int detail);
void LogInterfaceEvents(format_target &buffer);

#endif /* SESSION_LOG_H */

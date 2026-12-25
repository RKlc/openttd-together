/*
 * This file is part of OpenTTD.
 * OpenTTD is free software; you can redistribute it and/or modify it under the terms of the GNU General Public License as published by the Free Software Foundation, version 2.
 * OpenTTD is distributed in the hope that it will be useful, but WITHOUT ANY WARRANTY; without even the implied warranty of MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.
 * See the GNU General Public License for more details. You should have received a copy of the GNU General Public License along with OpenTTD. If not, see <https://www.gnu.org/licenses/gpl-2.0>.
 */

/** @file session_log.cpp Tests for what is remembered for a crash report, and for which faults do not end the game. */

#include "../stdafx.h"

#include "../3rdparty/catch2/catch.hpp"

#include "../core/format.hpp"
#include "../session_log.h"

#include "../safeguards.h"

TEST_CASE("Session log - only files that do nothing but windows go on after a failed assertion")
{
	/* Both ways to write a path, as the two compilers do. */
	CHECK(IsInterfaceSource("/home/somebody/src/depot_gui.cpp"));
	CHECK(IsInterfaceSource("C:\\somebody\\src\\network\\network_gui.cpp"));
	CHECK(IsInterfaceSource("window.cpp"));
	CHECK(IsInterfaceSource("../src/widget.cpp"));

	/* The world, saved games and the network. */
	CHECK_FALSE(IsInterfaceSource("/home/somebody/src/economy.cpp"));
	CHECK_FALSE(IsInterfaceSource("/home/somebody/src/train_cmd.cpp"));
	CHECK_FALSE(IsInterfaceSource("/home/somebody/src/sl/saveload.cpp"));
	CHECK_FALSE(IsInterfaceSource("/home/somebody/src/network/network.cpp"));

	/* The ends of arrays are guarded here. */
	CHECK_FALSE(IsInterfaceSource("/home/somebody/src/gfx_layout_fallback.cpp"));
	CHECK_FALSE(IsInterfaceSource("/home/somebody/src/os/windows/string_uniscribe.cpp"));

	/* A folder is not a file, and the name has to be the whole one. */
	CHECK_FALSE(IsInterfaceSource("/home/window.cpp/src/economy.cpp"));
	CHECK_FALSE(IsInterfaceSource("/home/somebody/src/bootstrap_window.cpp"));
}

TEST_CASE("Session log - a crash report has the last events of the interface, the newest first")
{
	for (int i = 0; i < 100; i++) RememberInterfaceEvent(InterfaceEvent::Click, WindowClass::MainToolbar, 7, i);
	RememberInterfaceEvent(InterfaceEvent::Close, WindowClass::MainToolbar, 7, 0);

	format_buffer buffer;
	LogInterfaceEvents(buffer);
	const std::string text = buffer.to_string();

	CHECK(std::ranges::count(text, '\n') == 1 + 64 + 1);
	CHECK(text.find("window closed") < text.find(", 7, 99\n"));
	CHECK(text.find(", 7, 99\n") < text.find(", 7, 98\n"));
	CHECK(text.find(", 7, 37\n") != std::string::npos);
	CHECK(text.find(", 7, 36\n") == std::string::npos);
}

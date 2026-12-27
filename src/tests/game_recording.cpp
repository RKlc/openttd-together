/*
 * This file is part of OpenTTD.
 * OpenTTD is free software; you can redistribute it and/or modify it under the terms of the GNU General Public License as published by the Free Software Foundation, version 2.
 * OpenTTD is distributed in the hope that it will be useful, but WITHOUT ANY WARRANTY; without even the implied warranty of MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.
 * See the GNU General Public License for more details. You should have received a copy of the GNU General Public License along with OpenTTD. If not, see <https://www.gnu.org/licenses/gpl-2.0>.
 */

/** @file game_recording.cpp Tests for the lines of a recording of the game. */

#include "../stdafx.h"

#include "../3rdparty/catch2/catch.hpp"

#include "../game_recording.h"

#include "../safeguards.h"

/** Write a line and read it again. @param line The line. @return What was read. */
static RecordedGameLine WrittenAndRead(const RecordedGameLine &line)
{
	std::string text = line.Write();
	REQUIRE(text.ends_with('\n'));
	text.pop_back();
	auto read = RecordedGameLine::Read(text);
	REQUIRE(read.has_value());
	CHECK(read->Write() == line.Write());
	return *read;
}

TEST_CASE("Game recording - a command is read as it was written")
{
	RecordedGameLine line;
	line.kind = RecordedGameLine::Kind::Command;
	line.step = 12345678901ULL;
	line.point = RecordingPoint::Window;
	line.date = "1950-03-04";
	line.clock = "21:35:07";
	line.company = COMPANY_SPECTATOR;
	line.number = 77;
	line.tile = 0xFFFFFFFF;
	line.payload = {0x00, 0xFF, 0x0A, 0x20};
	line.text = "CmdBuildRailroadTrack";

	const RecordedGameLine read = WrittenAndRead(line);
	CHECK(read.step == line.step);
	CHECK(read.point == line.point);
	CHECK(read.date == line.date);
	CHECK(read.clock == line.clock);
	CHECK(read.company == line.company);
	CHECK(read.number == line.number);
	CHECK(read.tile == line.tile);
	CHECK(read.payload == line.payload);
	CHECK(read.text == line.text);

	line.payload.clear();
	CHECK(WrittenAndRead(line).payload.empty());
}

TEST_CASE("Game recording - checks, cheats and the end are read as they were written")
{
	RecordedGameLine line;
	line.kind = RecordedGameLine::Kind::Check;
	line.step = 2048;
	line.date = "2051-12-31";
	line.clock = "00:00:00";
	line.text = "random 0123 money-of-1 -100000";
	CHECK(WrittenAndRead(line).text == line.text);

	line.kind = RecordedGameLine::Kind::End;
	CHECK(WrittenAndRead(line).kind == RecordedGameLine::Kind::End);

	line.kind = RecordedGameLine::Kind::Cheat;
	line.number = 7;
	line.value = -1;
	line.text.clear();
	CHECK(WrittenAndRead(line).value == -1);
}

TEST_CASE("Game recording - what is not a whole line is not read")
{
	CHECK_FALSE(RecordedGameLine::Read("").has_value());
	CHECK_FALSE(RecordedGameLine::Read("OpenTTD Together recording 1").has_value());
	CHECK_FALSE(RecordedGameLine::Read("cmd 1 b 1950-01-01 10:00:00 0 12 100 0a0").has_value());
	CHECK_FALSE(RecordedGameLine::Read("cmd 1 b 1950-01-01 10:00:00 0 12 100 0a0b").has_value());
	CHECK_FALSE(RecordedGameLine::Read("cmd 1 x 1950-01-01 10:00:00 0 12 100 0a0b CmdPause").has_value());
	CHECK_FALSE(RecordedGameLine::Read("cmd 1 b 1950-01-01 10:00:00 0 12 100 0g0b CmdPause").has_value());
	CHECK_FALSE(RecordedGameLine::Read("check 1 1950-01-01 10:00").value_or(RecordedGameLine{}).text.size() > 0);
	CHECK(RecordedGameLine::Read("cmd 1 b 1950-01-01 10:00:00 0 12 100 0a0b CmdPause").has_value());
}

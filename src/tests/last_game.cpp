/*
 * This file is part of OpenTTD.
 * OpenTTD is free software; you can redistribute it and/or modify it under the terms of the GNU General Public License as published by the Free Software Foundation, version 2.
 * OpenTTD is distributed in the hope that it will be useful, but WITHOUT ANY WARRANTY; without even the implied warranty of MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.
 * See the GNU General Public License for more details. You should have received a copy of the GNU General Public License along with OpenTTD. If not, see <https://www.gnu.org/licenses/old-licenses/gpl-2.0>.
 */

/** @file last_game.cpp Tests for finding the game that the main menu offers to continue. */

#include "../stdafx.h"

#include "../3rdparty/catch2/catch.hpp"

#include "../core/backup_type.hpp"
#include "../core/enum_type.hpp"
#include "../fileio_func.h"
#include "../fios.h"

#include <chrono>
#include <filesystem>
#include <fstream>

#include "../safeguards.h"

extern EnumIndexArray<std::string, Searchpath, Searchpath::End> _searchpaths;

namespace {

/** A folder of its own for the saved games of a test, which is gone afterwards. */
class SaveFolder {
	std::filesystem::path root;
	AutoRestoreBackup<std::string> path;
	AutoRestoreBackup<std::vector<Searchpath>> paths;
	AutoRestoreBackup<std::vector<Searchpath>> paths_without_working_dir;

public:
	/** @param name A name that no other test uses, because tests may run at the same time. */
	SaveFolder(std::string_view name) :
		root(std::filesystem::temp_directory_path() / "openttd-together-test-saves" / name),
		path(_searchpaths[Searchpath::PersonalDir], (root / "").string()),
		paths(_valid_searchpaths, {Searchpath::PersonalDir}),
		paths_without_working_dir(_valid_searchpaths_excluding_cwd, {Searchpath::PersonalDir})
	{
		std::filesystem::remove_all(this->root);
		std::filesystem::create_directories(this->root / "save" / "autosave");
	}

	~SaveFolder()
	{
		std::filesystem::remove_all(this->root);
	}

	/** Write a file that is as old as given. */
	void Write(const std::string &name, std::chrono::hours age)
	{
		std::filesystem::path file = this->root / "save" / name;
		std::filesystem::create_directories(file.parent_path());
		std::ofstream(file) << "x";
		std::filesystem::last_write_time(file, std::filesystem::file_time_type::clock::now() - age);
	}

	/** Get the names of the saved games in the order in which they would be tried. */
	std::vector<std::string> List() const
	{
		std::vector<std::string> names;
		for (const FiosItem &item : FiosGetSavegamesNewestFirst()) names.push_back(std::filesystem::path(item.name).filename().string());
		return names;
	}
};

}

using namespace std::chrono_literals;

TEST_CASE("Last game - nothing was ever saved")
{
	SaveFolder folder{"none"};
	CHECK(folder.List().empty());
}

TEST_CASE("Last game - the newest comes first, whoever saved it and wherever")
{
	SaveFolder folder{"newest"};
	folder.Write("by hand.sav", 48h);
	folder.Write("autosave/autosave0.sav", 3h);
	folder.Write("autosave/exit.sav", 5h);
	folder.Write("old games/deep/first.sav", 900h);
	CHECK(folder.List() == std::vector<std::string>{"autosave0.sav", "exit.sav", "by hand.sav", "first.sav"});

	folder.Write("autosave/exit.sav", 1h);
	CHECK(folder.List().front() == "exit.sav");
}

TEST_CASE("Last game - other files and games of Transport Tycoon are not offered")
{
	SaveFolder folder{"others"};
	folder.Write("mine.sav", 9h);
	folder.Write("trt00.sv1", 1h);
	folder.Write("notes.txt", 1h);
	folder.Write("mine.sav.title", 1h);
	folder.Write("autosave/exit.sav.tmp-1a2b", 0h);
	CHECK(folder.List() == std::vector<std::string>{"mine.sav"});
}

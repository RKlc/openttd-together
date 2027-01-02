/*
 * This file is part of OpenTTD.
 * OpenTTD is free software; you can redistribute it and/or modify it under the terms of the GNU General Public License as published by the Free Software Foundation, version 2.
 * OpenTTD is distributed in the hope that it will be useful, but WITHOUT ANY WARRANTY; without even the implied warranty of MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.
 * See the GNU General Public License for more details. You should have received a copy of the GNU General Public License along with OpenTTD. If not, see <https://www.gnu.org/licenses/old-licenses/gpl-2.0>.
 */

/** @file picture_places.cpp Tests for the notes that say where the pictures lie in a graphics set. */

#include "../stdafx.h"

#include "../3rdparty/catch2/catch.hpp"

#include "../core/backup_type.hpp"
#include "../fileio_func.h"
#include "../picture_places.h"
#include "../spritecache.h"
#include "../spriteloader/sprite_file_type.hpp"

#include <filesystem>
#include <fstream>
#include <map>
#include <random>

#include "../safeguards.h"

extern std::vector<Searchpath> _valid_searchpaths;

/** A folder that is gone after the test. It is that of the settings meanwhile. */
struct FolderOfPlaces {
	std::filesystem::path path = std::filesystem::temp_directory_path() / fmt::format("picture-places-{}", std::random_device{}());
	AutoRestoreBackup<std::string> personal_dir{_personal_dir, this->path.string() + "/"};
	AutoRestoreBackup<std::vector<Searchpath>> searchpaths{_valid_searchpaths, {Searchpath::WorkingDir}}; ///< Without any the game opens no file, not even by its whole path.

	FolderOfPlaces()
	{
		std::filesystem::create_directories(this->path);
		ForgetPicturePlaces();
	}

	~FolderOfPlaces()
	{
		ForgetPicturePlaces();
		std::error_code error;
		std::filesystem::remove_all(this->path, error);
	}

	std::string Notes() const { return (this->path / "picture-places.dat").string(); }
	std::string Set() const { return (this->path / "set.grf").string(); }
};

static std::string ReadWhole(const std::string &name)
{
	std::ifstream file(std::filesystem::path(name), std::ios::binary);
	return {std::istreambuf_iterator<char>(file), {}};
}

static void WriteWhole(const std::string &name, std::string_view content)
{
	std::ofstream file(std::filesystem::path(name), std::ios::binary);
	file.write(content.data(), content.size());
}

static void AppendNumber(std::string &to, uint32_t number)
{
	for (uint i = 0; i < 4; i++) to.push_back(static_cast<char>(number >> (8 * i)));
}

/**
 * Make a graphics set that has nothing but pictures.
 * @param pictures The length of each one, by its number. Each has two sizes, and the second is as long as the first.
 * @param[out] places Where each of them begins.
 * @return The file.
 */
static std::string MakeSet(const std::map<uint32_t, uint32_t> &pictures, std::map<uint32_t, size_t> &places)
{
	std::string set{"\0\0GRF\x82\x0D\x0A\x1A\x0A", 10};
	AppendNumber(set, 5);
	set.append(5, '\0'); // No compression, and the end of the part without pictures.
	for (const auto &[id, length] : pictures) {
		places[id] = set.size();
		for (char zoom : {0, 1}) {
			AppendNumber(set, id);
			AppendNumber(set, length);
			set.push_back(0x04);
			set.push_back(zoom);
			for (uint i = 2; i < length; i++) set.push_back(static_cast<char>(id + i));
		}
	}
	set.append(4, '\0');
	return set;
}

/** Are the places known without a walk through the set? */
static bool AreKnown(const std::string &name)
{
	SpriteFile file(name, Subdirectory::None, false);
	file.ReadDword();
	const size_t position = file.GetPos();
	GrfSpriteOffsets places;
	const bool known = RecallPicturePlaces(file, places);
	CHECK(file.GetPos() == position);
	CHECK(known == !places.empty());
	return known;
}

/** Read the places as the game does, and compare them with where the pictures were put. */
static void CheckPlaces(const std::string &name, const std::map<uint32_t, size_t> &places)
{
	SpriteFile file(name, Subdirectory::None, false);
	ReadGRFSpriteOffsets(file);
	CHECK(file.ReadByte() == 0); // The compression comes next.
	for (const auto &[id, place] : places) CHECK(GetGRFSpriteOffset(id) == place);
	CHECK(GetGRFSpriteOffset(4711) == SIZE_MAX);
}

/** Lengths that lie within a block of the walk, go over its end, and are longer than two. */
static const std::map<uint32_t, uint32_t> PICTURES = {{1, 100}, {2, 2}, {3, 700000}, {5, 400000}, {6, 2500000}, {9, 17}, {12, 4096}, {13, 4088}, {200000, 50}};

TEST_CASE("Picture places - noted after the first walk, and known at the next start")
{
	FolderOfPlaces folder;
	std::map<uint32_t, size_t> places;
	WriteWhole(folder.Set(), MakeSet(PICTURES, places));

	CHECK_FALSE(AreKnown(folder.Set()));
	CheckPlaces(folder.Set(), places);
	CHECK(AreKnown(folder.Set()));
	CHECK_FALSE(std::filesystem::exists(folder.Notes()));
	StorePicturePlaces();
	CHECK(std::filesystem::exists(folder.Notes()));
	CHECK_FALSE(std::filesystem::exists(folder.Notes() + ".new"));

	ForgetPicturePlaces();
	CHECK(AreKnown(folder.Set()));
	CheckPlaces(folder.Set(), places);

	/* Nothing new: the notes are not written again. */
	std::filesystem::remove(folder.Notes());
	StorePicturePlaces();
	CHECK_FALSE(std::filesystem::exists(folder.Notes()));
}

TEST_CASE("Picture places - known are also the sizes of each picture")
{
	FolderOfPlaces folder;
	std::map<uint32_t, size_t> places;
	WriteWhole(folder.Set(), MakeSet(PICTURES, places));
	SpriteFile file(folder.Set(), Subdirectory::None, false);
	ReadGRFSpriteOffsets(file);
	GrfSpriteOffsets known;
	REQUIRE(RecallPicturePlaces(file, known));
	for (const auto &[id, length] : PICTURES) {
		CHECK(known[id].count == 2);
		CHECK(known[id].control_flags == known[1].control_flags);
	}
	CHECK(known[1].control_flags != 0);
}

TEST_CASE("Picture places - another file under the same name is read anew")
{
	FolderOfPlaces folder;
	std::map<uint32_t, size_t> places;
	const std::string set = MakeSet(PICTURES, places);
	WriteWhole(folder.Set(), set);
	const auto time = std::filesystem::last_write_time(folder.Set());
	CheckPlaces(folder.Set(), places);
	StorePicturePlaces();
	ForgetPicturePlaces();

	SECTION("the time of the last change") {
		std::filesystem::last_write_time(folder.Set(), time + std::chrono::seconds(5));
		CHECK_FALSE(AreKnown(folder.Set()));
	}
	SECTION("the size") {
		WriteWhole(folder.Set(), set + "x");
		std::filesystem::last_write_time(folder.Set(), time);
		CHECK_FALSE(AreKnown(folder.Set()));
	}
	SECTION("the begin") {
		std::string other = set;
		other[40] ^= 1;
		WriteWhole(folder.Set(), other);
		std::filesystem::last_write_time(folder.Set(), time);
		CHECK_FALSE(AreKnown(folder.Set()));
	}
	SECTION("the end") {
		std::string other = set;
		other[other.size() - 20] ^= 1;
		WriteWhole(folder.Set(), other);
		std::filesystem::last_write_time(folder.Set(), time);
		CHECK_FALSE(AreKnown(folder.Set()));
	}
	SECTION("pictures in the middle that have moved") {
		std::map<uint32_t, uint32_t> pictures = PICTURES;
		pictures[3] += 1000;
		pictures[6] -= 1000;
		std::map<uint32_t, size_t> other_places;
		const std::string other = MakeSet(pictures, other_places);
		REQUIRE(other.size() == set.size());
		WriteWhole(folder.Set(), other);
		std::filesystem::last_write_time(folder.Set(), time);
		CHECK_FALSE(AreKnown(folder.Set()));
		CheckPlaces(folder.Set(), other_places);
		CHECK(AreKnown(folder.Set()));
	}
}

TEST_CASE("Picture places - notes that are not as they were written count for nothing")
{
	FolderOfPlaces folder;
	std::map<uint32_t, size_t> places;
	WriteWhole(folder.Set(), MakeSet(PICTURES, places));
	CheckPlaces(folder.Set(), places);
	StorePicturePlaces();
	const std::string notes = ReadWhole(folder.Notes());
	REQUIRE(notes.size() > 100);

	auto try_notes = [&](const std::string &other) {
		WriteWhole(folder.Notes(), other);
		ForgetPicturePlaces();
		CHECK_FALSE(AreKnown(folder.Set()));
	};
	for (size_t length = 0; length < notes.size(); length += 7) try_notes(notes.substr(0, length));
	for (size_t i = 0; i < notes.size(); i += 5) {
		std::string other = notes;
		other[i] ^= 0x10;
		try_notes(other);
	}
	try_notes(notes + "x");

	/* The set is read as ever, and new notes take the place of the wrong ones. */
	CheckPlaces(folder.Set(), places);
	StorePicturePlaces();
	CHECK(ReadWhole(folder.Notes()) == notes);
}

TEST_CASE("Picture places - a folder where nothing can be written")
{
	FolderOfPlaces folder;
	std::map<uint32_t, size_t> places;
	WriteWhole(folder.Set(), MakeSet(PICTURES, places));
	_personal_dir = (folder.path / "missing").string() + "/";
	CheckPlaces(folder.Set(), places);
	StorePicturePlaces();
	CheckPlaces(folder.Set(), places);
	CHECK(AreKnown(folder.Set()));

	/* The name is taken by a folder. */
	_personal_dir = folder.path.string() + "/";
	std::filesystem::create_directories(std::filesystem::path(folder.Notes()) / "something");
	ForgetPicturePlaces();
	CheckPlaces(folder.Set(), places);
	StorePicturePlaces();
	CHECK(std::filesystem::is_directory(folder.Notes()));
	CHECK_FALSE(std::filesystem::exists(folder.Notes() + ".new"));
}

TEST_CASE("Picture places - a set that is gone is forgotten, and one that is only not needed is not")
{
	FolderOfPlaces folder;
	std::map<uint32_t, size_t> places;
	const std::string set = MakeSet(PICTURES, places);
	const std::string second = (folder.path / "second.grf").string();
	const std::string third = (folder.path / "third.grf").string();
	for (const std::string &name : {folder.Set(), second}) {
		WriteWhole(name, set);
		CheckPlaces(name, places);
	}
	StorePicturePlaces();
	const size_t size = std::filesystem::file_size(folder.Notes());

	ForgetPicturePlaces();
	std::filesystem::remove(second);
	WriteWhole(third, set);
	CheckPlaces(third, places);
	StorePicturePlaces();
	CHECK(std::filesystem::file_size(folder.Notes()) == size - 1); // "third" is one letter shorter than "second".
	ForgetPicturePlaces();
	CHECK(AreKnown(third));
	CHECK(AreKnown(folder.Set()));
}

TEST_CASE("Picture places - a set that is cut off ends where it ends")
{
	FolderOfPlaces folder;
	std::map<uint32_t, size_t> places;
	const std::string set = MakeSet(PICTURES, places);
	for (size_t length : {size_t(19), size_t(25), places[3] + 2, places[6] + 100, set.size() - 3}) {
		WriteWhole(folder.Set(), set.substr(0, length));
		SpriteFile file(folder.Set(), Subdirectory::None, false);
		ReadGRFSpriteOffsets(file);
		for (const auto &[id, place] : places) {
			if (place + 4 <= length) CHECK(GetGRFSpriteOffset(id) == place);
			if (place >= length) CHECK(GetGRFSpriteOffset(id) == SIZE_MAX);
		}
	}
}

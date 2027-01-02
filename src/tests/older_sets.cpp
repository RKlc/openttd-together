/*
 * This file is part of OpenTTD.
 * OpenTTD is free software; you can redistribute it and/or modify it under the terms of the GNU General Public License as published by the Free Software Foundation, version 2.
 * OpenTTD is distributed in the hope that it will be useful, but WITHOUT ANY WARRANTY; without even the implied warranty of MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.
 * See the GNU General Public License for more details. You should have received a copy of the GNU General Public License along with OpenTTD. If not, see <https://www.gnu.org/licenses/old-licenses/gpl-2.0>.
 */

/** @file older_sets.cpp Tests for the small files in place of older releases of graphics sets. */

#include "../stdafx.h"

#include "../3rdparty/catch2/catch.hpp"

#include "../core/backup_type.hpp"
#include "../fileio_func.h"
#include "../older_sets.h"
#include "../spritecache.h"
#include "../spriteloader/sprite_file_type.hpp"

#include <filesystem>
#include <fstream>
#include <map>
#include <random>

#include "../safeguards.h"

extern std::vector<Searchpath> _valid_searchpaths;
extern EnumIndexArray<std::string, Searchpath, Searchpath::End> _searchpaths;

/** A folder with graphics sets that is gone after the test. */
struct FolderOfSets {
	std::filesystem::path path = std::filesystem::temp_directory_path() / fmt::format("older-sets-{}", std::random_device{}());
	AutoRestoreBackup<std::string> personal_dir{_personal_dir, this->path.string() + "/"};
	AutoRestoreBackup<std::vector<Searchpath>> searchpaths{_valid_searchpaths, {Searchpath::WorkingDir}};
	AutoRestoreBackup<std::string> searchpath{_searchpaths[Searchpath::WorkingDir], this->path.string() + "/"};

	FolderOfSets()
	{
		std::filesystem::create_directories(this->path / "newgrf");
		ForgetPicturePlaces();
		CloseNewerSets();
		_all_grfs.clear();
	}

	~FolderOfSets()
	{
		_all_grfs.clear();
		CloseNewerSets();
		ForgetPicturePlaces();
		std::error_code error;
		std::filesystem::remove_all(this->path, error);
	}

	std::string Name(std::string_view name) const { return (this->path / "newgrf" / name).string(); }

	void Write(std::string_view name, std::string_view content) const
	{
		std::ofstream file(std::filesystem::path(this->Name(name)), std::ios::binary);
		file.write(content.data(), content.size());
	}
};

/** The content of each picture by its number, in the order in which they lie in the file. */
using Pictures = std::vector<std::pair<uint32_t, std::string>>;

static void Append(std::string &to, uint64_t number, uint size = 4)
{
	for (uint i = 0; i < size; i++) to.push_back(static_cast<char>(number >> (8 * i)));
}

/**
 * Make a graphics set.
 * @param mark What makes its part without pictures different from that of others.
 * @param pictures Its pictures.
 * @param[out] places Where they lie.
 * @return The file.
 */
static std::string MakeSet(char mark, const Pictures &pictures, std::map<uint32_t, size_t> &places)
{
	std::string set{"\0\0GRF\x82\x0D\x0A\x1A\x0A", 10};
	Append(set, 6);
	set.push_back('\0');
	set.push_back(mark);
	set.append(4, '\0');
	for (const auto &[id, content] : pictures) {
		places[id] = set.size();
		Append(set, id);
		Append(set, content.size());
		set += content;
	}
	set.append(4, '\0');
	return set;
}

static std::string Checksum(std::string_view of)
{
	Md5 checksum;
	checksum.Append(of.data(), of.size());
	MD5Hash result;
	checksum.Finish(result);
	return {reinterpret_cast<const char *>(result.data()), result.size()};
}

static const std::string NUMBER = "TEST"; ///< The number of the graphics set.
static constexpr size_t LENGTH_OF_DATA = 20; ///< How long the part without pictures is.

/** An older release, a newer one and the small file. In the small one only the pictures 3 and 7 lie; 4 is the same as 3, and the newer release has the others, two of them under other numbers. */
struct TestSets {
	std::map<uint32_t, size_t> places_older, places_newer, places_small;
	std::string older, newer, small;

	TestSets()
	{
		const std::string a = "\x04\x01" + std::string(500, 'a'), b = "\x04\x02" + std::string(6000, 'b'), c = "\x04\x01" + std::string(70, 'c'), d = "\xFF" + std::string(300, 'd'), e = "\x04\x01" + std::string(90, 'e');
		this->older = MakeSet('o', {{1, a}, {2, b}, {3, c}, {4, c}, {5, d}, {7, e}}, this->places_older);
		this->newer = MakeSet('n', {{1, a}, {2, c + "x"}, {3, b}, {4, d}, {9, "\x04\x01new"}}, this->places_newer);
		this->MakeSmall(NUMBER, this->newer.size(), {{1, 1}, {2, 3}, {5, 4}}, {{4, 3}}, {{3, c}, {7, e}});
	}

	void MakeSmall(std::string_view number, uint64_t size, const std::vector<std::pair<uint32_t, uint32_t>> &elsewhere, const std::vector<std::pair<uint32_t, uint32_t>> &twice, Pictures own)
	{
		std::string order;
		for (const auto &[id, place] : this->places_newer) { // Their numbers and their places go up alike.
			Append(order, id);
			Append(order, place, 8);
		}
		std::string table = std::string(number) + Checksum(std::string_view(this->newer).substr(0, LENGTH_OF_DATA));
		Append(table, size, 8);
		table += Checksum(order);
		Append(table, elsewhere.size());
		Append(table, twice.size());
		for (const auto &list : {elsewhere, twice}) {
			for (const auto &[id, other] : list) {
				Append(table, id);
				Append(table, other);
			}
		}
		own.insert(own.begin(), {0xFFFFFFFF, std::string("smaller-set 1\n\0\0", 16) + Checksum(table) + table});
		this->places_small.clear();
		this->small = MakeSet('o', own, this->places_small);
	}
};

/** Look at the sets as the game does when it searches for them. */
static GRFConfigList Scan(const FolderOfSets &folder, std::initializer_list<std::string_view> names)
{
	GRFConfigList sets;
	for (std::string_view name : names) {
		auto config = std::make_unique<GRFConfig>(std::string(name));
		std::ranges::copy(NUMBER, config->ident.grfid.begin());
		auto file = FileHandle::Open(folder.Name(name), "rb");
		if (!file.has_value()) continue;
		std::array<char, LENGTH_OF_DATA> data;
		REQUIRE(fread(data.data(), 1, data.size(), *file) == data.size());
		const std::string checksum = Checksum({data.data(), data.size()});
		std::ranges::copy(checksum, config->ident.md5sum.begin());
		NoteOlderSet(*config, *file);
		sets.push_back(std::move(config));
	}
	SettleOlderSets(sets);
	return sets;
}

static std::vector<std::string> NamesOf(const GRFConfigList &sets)
{
	std::vector<std::string> names;
	for (const auto &c : sets) names.push_back(c->filename);
	return names;
}

/** Read the picture that the game would draw. */
static std::string ReadPicture(SpriteFile &set, uint32_t id)
{
	const size_t place = GetGRFSpriteOffset(id);
	if (place == SIZE_MAX) return "none";
	SpriteFile &file = *GetFileOfGRFSprite(id, &set);
	file.SeekTo(place, SEEK_SET);
	file.ReadDword();
	std::string content(file.ReadDword(), '\0');
	file.ReadBlock(content.data(), content.size());
	return content;
}

static std::string ReadPicture(const std::string &set, size_t place)
{
	return set.substr(place + 8, static_cast<uint8_t>(set[place + 4]) | static_cast<uint8_t>(set[place + 5]) << 8);
}

TEST_CASE("Older sets - a small file has all pictures of the older release")
{
	FolderOfSets folder;
	const TestSets sets;
	folder.Write("newer.grf", sets.newer);
	folder.Write("small.grf", sets.small);
	_all_grfs = Scan(folder, {"small.grf", "newer.grf"});
	REQUIRE(_all_grfs.size() == 2);
	CHECK(HasNewerSet("small.grf"));
	CHECK(HasNewerSet("newer.grf"));

	SpriteFile file("small.grf", Subdirectory::NewGrf, true);
	file.flags |= SFF_USERGRF;
	for (uint i = 0; i < 2; i++) { // From the walk, and from the notes.
		file.SeekToBegin();
		ReadGRFSpriteOffsets(file);
		CHECK(file.ReadByte() == 0);
		for (const auto &[id, place] : sets.places_older) CHECK(ReadPicture(file, id) == ReadPicture(sets.older, place));
		CHECK(GetGRFSpriteOffset(9) == SIZE_MAX);
	}
	CHECK(GetFileOfGRFSprite(3, &file) == &file);
	CHECK(GetFileOfGRFSprite(4, &file) == &file);
	SpriteFile *newer = GetFileOfGRFSprite(2, &file);
	REQUIRE(newer != &file);
	CHECK(newer->GetFilename() == "newer.grf");
	CHECK(newer->NeedsPaletteRemap());
	CHECK((newer->flags & SFF_USERGRF) != 0);

	/* A whole set is read as ever. */
	SpriteFile whole("newer.grf", Subdirectory::NewGrf, false);
	ReadGRFSpriteOffsets(whole);
	for (const auto &[id, place] : sets.places_newer) CHECK(ReadPicture(whole, id) == ReadPicture(sets.newer, place));
}

TEST_CASE("Older sets - without the very newer release the older one counts as missing")
{
	FolderOfSets folder;
	TestSets sets;
	folder.Write("newer.grf", sets.newer);
	folder.Write("small.grf", sets.small);
	const std::vector<std::string> only_newer = {"newer.grf"};

	SECTION("it is not there") {
		CHECK(Scan(folder, {"small.grf"}).empty());
	}
	SECTION("it goes after the search") {
		_all_grfs = Scan(folder, {"small.grf", "newer.grf"});
		CHECK(HasNewerSet("small.grf"));
		std::filesystem::remove(folder.Name("newer.grf"));
		CHECK_FALSE(HasNewerSet("small.grf"));
		SpriteFile file("small.grf", Subdirectory::NewGrf, false);
		ReadGRFSpriteOffsets(file);
		CHECK(ReadPicture(file, 1) == "none");
		CHECK(ReadPicture(file, 3) == ReadPicture(sets.older, sets.places_older[3]));
	}
	SECTION("it is cut off") {
		folder.Write("newer.grf", std::string_view(sets.newer).substr(0, sets.newer.size() - 30));
		CHECK(NamesOf(Scan(folder, {"small.grf", "newer.grf"})) == only_newer);
	}
	SECTION("it has other pictures") {
		std::swap(sets.newer[sets.places_newer[3]], sets.newer[sets.places_newer[4]]);
		folder.Write("newer.grf", sets.newer);
		CHECK(NamesOf(Scan(folder, {"small.grf", "newer.grf"})) == only_newer);
	}
	SECTION("it is another release") {
		sets.newer[LENGTH_OF_DATA - 5] = 'm';
		folder.Write("newer.grf", sets.newer);
		CHECK(NamesOf(Scan(folder, {"small.grf", "newer.grf"})) == only_newer);
	}
	SECTION("the table is damaged") {
		const size_t begin = sets.places_small[0xFFFFFFFF] + 4; // Without the number of the table this is a whole set.
		for (size_t i = begin; i < sets.places_small[3]; i++) {
			std::string damaged = sets.small;
			damaged[i] ^= 0x04;
			folder.Write("small.grf", damaged);
			CHECK(NamesOf(Scan(folder, {"small.grf", "newer.grf"})) == only_newer);
		}
		for (size_t length = begin + 4; length < sets.places_small[3]; length += 3) {
			folder.Write("small.grf", std::string_view(sets.small).substr(0, length));
			CHECK(NamesOf(Scan(folder, {"small.grf", "newer.grf"})) == only_newer);
		}
	}
}

TEST_CASE("Older sets - a whole older release comes before the small file")
{
	FolderOfSets folder;
	const TestSets sets;
	folder.Write("newer.grf", sets.newer);
	folder.Write("small.grf", sets.small);
	folder.Write("whole.grf", sets.older);
	const auto found = Scan(folder, {"small.grf", "newer.grf", "whole.grf"});
	CHECK(NamesOf(found) == std::vector<std::string>{"newer.grf", "whole.grf", "small.grf"});
	CHECK(found[1]->ident.md5sum == found[2]->ident.md5sum);

	/* A file that was small and is a whole one now. */
	folder.Write("small.grf", sets.older);
	CHECK(NamesOf(Scan(folder, {"small.grf", "newer.grf"})).size() == 2);
	std::filesystem::remove(folder.Name("newer.grf"));
	CHECK(HasNewerSet("small.grf"));
}

/*
 * This file is part of OpenTTD.
 * OpenTTD is free software; you can redistribute it and/or modify it under the terms of the GNU General Public License as published by the Free Software Foundation, version 2.
 * OpenTTD is distributed in the hope that it will be useful, but WITHOUT ANY WARRANTY; without even the implied warranty of MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.
 * See the GNU General Public License for more details. You should have received a copy of the GNU General Public License along with OpenTTD. If not, see <https://www.gnu.org/licenses/old-licenses/gpl-2.0>.
 */

/**
 * @file older_sets.cpp Older releases of graphics sets that take most of their pictures from the newer release beside them.
 *
 * A world needs the very release of a set that it was begun with. But a new release has nearly all pictures of the one before, byte for byte, and two whole releases fill the disk of a player twice. So there may be a small
 * file in place of the older one. Its part without pictures is that of the older release, to the last byte, and by this the game, a saved world and the other players know it: for all of them it is that release. Of the
 * pictures it has only those that the newer release lacks. In front of them lies a table that says for each of the others which one of the newer release it is. together/older-sets/ makes such files.
 *
 * Without exactly that newer release a small file is worth nothing. Then the game behaves as if it was not there either, and the older release counts as missing. Where a player has the whole older release, that one is taken.
 */

#include "stdafx.h"
#include "older_sets.h"
#include "3rdparty/md5/md5.h"
#include "debug.h"
#include "fileio_func.h"
#include "spriteloader/sprite_file_type.hpp"

#include <algorithm>
#include <array>
#include <map>
#include <memory>
#include <mutex>
#include <optional>
#include <span>
#include <string>
#include <vector>

#include "safeguards.h"

static constexpr uint32_t TABLE_ID = 0xFFFFFFFF;                 ///< The number under which the table stands among the pictures.
static constexpr std::string_view TABLE_MARK{"smaller-set 1\n\0\0", 16}; ///< What it begins with.
static constexpr size_t LENGTH_OF_HEAD = 68;                     ///< How much comes between the mark and the pictures.
static constexpr size_t MAX_TABLE_LENGTH = 32 << 20;             ///< No set has so many pictures that more is needed.

/** What a small file says about the newer release that it needs. */
struct NewerSet {
	GRFIdentifier ident{}; ///< By which the game knows it.
	uint64_t size = 0;     ///< The size of its file. 0 if the small file is damaged, for then no newer release fits it.
	MD5Hash order{};       ///< The checksum of the places of all its pictures.
};

/** The table of a small file. */
struct TableOfOlderSet {
	/** A picture that the small file does not have under its own number. */
	struct Picture {
		uint32_t id;    ///< Its number.
		uint32_t other; ///< The number of the one that is the same.
	};

	NewerSet newer;                 ///< The newer release.
	std::vector<Picture> elsewhere; ///< The pictures that are in the newer release.
	std::vector<Picture> twice;     ///< Those that are the same as another one in the small file itself.
};

static std::mutex _older_sets_lock;                                           ///< The sets are looked at by several threads.
static std::map<std::string, NewerSet> _older_sets;                           ///< The small files, by the names by which the game opens them.
static std::map<std::string, std::unique_ptr<SpriteFile>> _opened_newer_sets; ///< The newer release for each small file of the world. The world may use the newer one too, but that is opened once more, for it has a palette of its own.

/**
 * Take a number out of bytes.
 * @param[in,out] bytes The bytes. Those of the number are taken away.
 * @param size How many bytes it has.
 * @return The number.
 */
static uint64_t TakeNumber(std::span<const uint8_t> &bytes, uint size)
{
	uint64_t result = 0;
	for (uint i = 0; i < size; i++) result |= static_cast<uint64_t>(bytes[i]) << (8 * i);
	bytes = bytes.subspan(size);
	return result;
}

/**
 * Take a label or a checksum out of bytes.
 * @param[in,out] bytes The bytes. Those that are copied are taken away.
 * @param[out] to Where they go.
 */
static void TakeBytes(std::span<const uint8_t> &bytes, std::span<uint8_t> to)
{
	std::ranges::copy(bytes.first(to.size()), to.begin());
	bytes = bytes.subspan(to.size());
}

/**
 * Read the table of a small file.
 * @param file The file, where the table or the first picture begins. Afterwards it stands somewhere else.
 * @return The table, or nothing if this is a whole set.
 */
static std::optional<TableOfOlderSet> ReadTable(FILE *file)
{
	std::array<uint8_t, 8> head;
	if (fread(head.data(), 1, head.size(), file) != head.size()) return std::nullopt;
	std::span<const uint8_t> bytes = head;
	if (TakeNumber(bytes, 4) != TABLE_ID) return std::nullopt;
	const size_t length = static_cast<size_t>(TakeNumber(bytes, 4));

	TableOfOlderSet table;
	if (length < TABLE_MARK.size() + LENGTH_OF_HEAD || length > MAX_TABLE_LENGTH) return table;
	std::vector<uint8_t> content(length);
	if (fread(content.data(), 1, length, file) != length) return table;
	bytes = content;
	if (!std::ranges::equal(bytes.first(TABLE_MARK.size()), TABLE_MARK, {}, {}, [](char c) { return static_cast<uint8_t>(c); })) return table;
	bytes = bytes.subspan(TABLE_MARK.size());

	MD5Hash expected, found;
	TakeBytes(bytes, expected);
	Md5 checksum;
	checksum.Append(bytes.data(), bytes.size());
	checksum.Finish(found);
	if (found != expected) return table;

	NewerSet newer;
	TakeBytes(bytes, newer.ident.grfid);
	TakeBytes(bytes, newer.ident.md5sum);
	newer.size = TakeNumber(bytes, 8);
	TakeBytes(bytes, newer.order);
	const uint64_t elsewhere = TakeNumber(bytes, 4);
	const uint64_t twice = TakeNumber(bytes, 4);
	if (bytes.size() != 8 * (elsewhere + twice)) return table;
	while (!bytes.empty()) {
		const uint32_t id = static_cast<uint32_t>(TakeNumber(bytes, 4));
		const uint32_t other = static_cast<uint32_t>(TakeNumber(bytes, 4));
		(table.elsewhere.size() < elsewhere ? table.elsewhere : table.twice).push_back({id, other});
	}
	table.newer = newer;
	return table;
}

/**
 * While the game looks for graphics sets: note whether this one is a small file.
 * @param config The graphics set.
 * @param file Its file, at the end of the part without pictures. Afterwards it stands somewhere else.
 */
void NoteOlderSet(const GRFConfig &config, FILE *file)
{
	const auto table = ReadTable(file);

	std::lock_guard lock(_older_sets_lock);
	if (table.has_value()) {
		_older_sets[config.filename] = table->newer;
	} else {
		_older_sets.erase(config.filename);
	}
}

/**
 * Is a file the newer release that a small file needs?
 * @param set What the small file says about it.
 * @param file The file.
 * @return Whether it is.
 */
static bool IsNewerSet(const NewerSet &set, SpriteFile &file)
{
	if (set.size == 0 || file.GetContainerVersion() < 2 || file.GetEndPos() - file.GetStartPos() != set.size) return false;
	const auto order = GetOrderOfPictures(file);
	return order.has_value() && *order == set.order;
}

/**
 * Is the newer release there that a small file needs?
 * @param set What the small file says about it.
 * @param sets The graphics sets that there are.
 * @return Whether it is.
 */
static bool IsNewerSetThere(const NewerSet &set, const GRFConfigList &sets)
{
	for (const auto &c : sets) {
		if (c == nullptr || !c->ident.HasGrfIdentifier(set.ident.grfid, &set.ident.md5sum) || !FioCheckFileExists(c->filename, Subdirectory::NewGrf)) continue;
		SpriteFile file(c->filename, Subdirectory::NewGrf, false);
		if (IsNewerSet(set, file)) return true;
	}
	return false;
}

/**
 * After the game has looked for graphics sets: leave out the small files whose newer release is not there, and put the others behind all whole sets. Of two that are alike the game takes the first one.
 * @param[in,out] sets The graphics sets that were found.
 */
void SettleOlderSets(GRFConfigList &sets)
{
	if (_older_sets.empty()) return;

	const auto small = std::ranges::stable_partition(sets, [](const auto &c) { return !_older_sets.contains(c->filename); });
	std::vector<bool> is_there;
	for (const auto &c : small) is_there.push_back(IsNewerSetThere(_older_sets[c->filename], sets));
	size_t i = 0;
	const auto gone = std::ranges::remove_if(small, [&](const auto &c) {
		if (is_there[i++]) return false;
		Debug(grf, 0, "'{}' needs a newer release of the same set, which is not there; it counts as missing", c->filename);
		return true;
	});
	sets.erase(gone.begin(), gone.end());
}

/**
 * Before a graphics set is loaded: can it be?
 * @param filename Its name.
 * @return Whether it is a whole one, or the newer release that it needs is there.
 */
bool HasNewerSet(const std::string &filename)
{
	const auto it = _older_sets.find(filename);
	return it == _older_sets.end() || IsNewerSetThere(it->second, _all_grfs);
}

/**
 * Add the pictures that a small file does not have itself. Nothing happens if it is a whole set.
 * @param file The graphics set. It stays at the position where it is.
 * @param[in,out] places The places of its own pictures, and then those of all.
 */
void AddPicturesOfNewerSet(SpriteFile &file, GrfSpriteOffsets &places)
{
	const auto place_of_table = places.find(TABLE_ID);
	if (place_of_table == places.end()) return;

	KeepFilePosition keep(file.GetHandle());
	if (fseek(file.GetHandle(), static_cast<long>(place_of_table->second.file_pos), SEEK_SET) != 0) return;
	const auto table = ReadTable(file.GetHandle());
	if (!table.has_value()) return;

	std::unique_ptr<SpriteFile> &newer = _opened_newer_sets[file.GetFilename()];
	if (newer == nullptr) {
		const GRFConfig *config = FindGRFConfig(table->newer.ident.grfid, FindGRFConfigMode::Exact, &table->newer.ident.md5sum);
		if (config != nullptr && FioCheckFileExists(config->filename, Subdirectory::NewGrf)) newer = std::make_unique<SpriteFile>(config->filename, Subdirectory::NewGrf, file.NeedsPaletteRemap());
	}
	/* It was there a moment ago. If it is not any more, its pictures are missing, and no others are drawn in their place. */
	if (newer == nullptr || !IsNewerSet(table->newer, *newer)) {
		Debug(grf, 0, "The newer release that '{}' needs has gone", file.GetFilename());
		return;
	}
	newer->flags = file.flags;

	for (const auto &[id, other] : table->twice) {
		if (const auto it = places.find(other); it != places.end()) {
			const GrfSpriteOffset place = it->second;
			places[id] = place;
		}
	}
	GrfSpriteOffsets places_there;
	ReadPicturePlaces(*newer, places_there);
	places.reserve(places.size() + table->elsewhere.size());
	for (const auto &[id, other] : table->elsewhere) {
		if (const auto it = places_there.find(other); it != places_there.end()) {
			places[id] = {it->second.file_pos, it->second.count, it->second.control_flags, newer.get()};
		}
	}
}

/** The pictures of the last world are not needed any more. */
void CloseNewerSets()
{
	_opened_newer_sets.clear();
}

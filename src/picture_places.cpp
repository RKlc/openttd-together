/*
 * This file is part of OpenTTD.
 * OpenTTD is free software; you can redistribute it and/or modify it under the terms of the GNU General Public License as published by the Free Software Foundation, version 2.
 * OpenTTD is distributed in the hope that it will be useful, but WITHOUT ANY WARRANTY; without even the implied warranty of MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.
 * See the GNU General Public License for more details. You should have received a copy of the GNU General Public License along with OpenTTD. If not, see <https://www.gnu.org/licenses/old-licenses/gpl-2.0>.
 */

/**
 * @file picture_places.cpp Where the pictures lie in each graphics set, so that no set has to be walked through again when the game starts.
 *
 * A graphics set has no list of its pictures. Each one says only how long it is, so whoever looks for them has to go from one to the next through the whole file. With the sets of a player that is a hundred thousand small
 * steps through two gigabytes: a moment when the system still has the files in its memory, and up to twenty seconds when they have to come from the disk.
 *
 * So the places are noted in a file beside the settings of the player. They are believed only for the very file they were made from: its name, its size, the time of its last change, its first and its last bytes, and a few
 * pictures in between have to be right. If anything is not, or if there is no such note, the set is walked through as ever and noted anew. Nothing is lost when this file is deleted.
 */

#include "stdafx.h"
#include "picture_places.h"
#include "core/bitmath_func.hpp"
#include "core/format.hpp"
#include "fileio_func.h"
#include "loading_screen.h"
#include "session_log.h"
#include "spritecache.h"
#include "spriteloader/sprite_file_type.hpp"

#include <algorithm>
#include <array>
#include <filesystem>
#include <memory>
#include <optional>
#include <span>
#include <string>
#include <tuple>
#include <vector>

#include <sys/stat.h>

#include "safeguards.h"

static constexpr std::string_view PLACES_FILE = "picture-places.dat";     ///< The name of the file, beside the settings of the player.
static constexpr std::string_view PLACES_FORM = "picture-places 1\n";     ///< What it begins with. Another form gets another number, and then the old file counts for nothing.
static constexpr size_t MAX_PLACES_FILE_SIZE = 256 << 20;                 ///< No larger one is read.
static constexpr size_t SAMPLE_SIZE = 4096;                               ///< How much is compared at the begin and at the end of a graphics set.
static constexpr size_t BYTES_OF_PLACE = 16;                              ///< How much room a place takes in the file.

/** Where a picture lies, as it is noted. */
struct PicturePlace {
	uint32_t id;         ///< The number of the picture in its graphics set.
	uint16_t count;      ///< In how many sizes it is there.
	uint16_t flags;      ///< In which ones.
	uint64_t position;   ///< Where the first of them lies, counted from the begin of the graphics set.
};

/** The places in one graphics set. */
struct PlacesOfFile {
	std::string name;                 ///< The name by which the game opens the file.
	uint64_t size = 0;                ///< Its size.
	int64_t changed = 0;              ///< When it was changed last.
	MD5Hash sample{};                 ///< The checksum of its first and its last bytes.
	std::vector<PicturePlace> places; ///< In the order in which they lie there.
	bool used = false;                ///< Whether the game has asked for it since it was started.
};

static std::vector<PlacesOfFile> _places_of_files; ///< All that are known.
static bool _places_read = false;                  ///< Whether the file has been read.
static bool _places_changed = false;               ///< Whether the file has to be written.

/**
 * Reads a graphics set from one picture to the next. A disk is slow when it is asked for a few bytes again and again, so this asks for a large piece at a time.
 * The file itself stays at the position where it is. Behind the end of the graphics set there is nothing but zeros.
 */
class PictureWalker {
	static constexpr size_t BLOCK_SIZE = 1 << 20; ///< How much is read at a time.

	FILE *file;                       ///< What is read.
	KeepFilePosition keep;            ///< Where it was before, and will be again.
	size_t end;                       ///< Where the graphics set ends.
	size_t block_begin;               ///< Where the block lies in the file.
	size_t at = 0;                    ///< The position in the block. It may lie behind it.
	size_t filled = 0;                ///< How many bytes the block has.
	std::unique_ptr<uint8_t[]> block; ///< What has been read.

public:
	/**
	 * Begin to read.
	 * @param file The graphics set.
	 * @param position Where to begin.
	 */
	PictureWalker(SpriteFile &file, size_t position)
		: file(file.GetHandle()), keep(this->file), end(file.GetEndPos()), block_begin(position), block(std::make_unique<uint8_t[]>(BLOCK_SIZE)) {}

	size_t GetPos() const { return this->block_begin + this->at; }
	void SkipBytes(size_t count) { this->at += count; }

	/**
	 * Read a byte.
	 * @return The byte, or 0 if the file ends before it.
	 */
	uint8_t ReadByte()
	{
		if (this->at >= this->filled) {
			const size_t position = this->GetPos();
			if (position >= this->end || fseek(this->file, static_cast<long>(position), SEEK_SET) != 0) return 0;
			this->block_begin = position;
			this->at = 0;
			this->filled = fread(this->block.get(), 1, std::min(BLOCK_SIZE, this->end - position), this->file);
			if (this->filled == 0) return 0;
		}
		return this->block[this->at++];
	}

	/**
	 * Read four bytes.
	 * @return The number they make.
	 */
	uint32_t ReadDword()
	{
		uint32_t result = 0;
		for (uint i = 0; i < 4; i++) result |= static_cast<uint32_t>(this->ReadByte()) << (8 * i);
		return result;
	}
};

/** Puts numbers behind each other into memory. */
struct NoteWriter {
	std::vector<uint8_t> bytes; ///< What has been written.

	void Write(uint64_t value, uint size)
	{
		for (uint i = 0; i < size; i++) this->bytes.push_back(GB(value, 8 * i, 8));
	}

	void Write(std::span<const uint8_t> value)
	{
		this->bytes.insert(this->bytes.end(), value.begin(), value.end());
	}
};

/** Reads them again. After an attempt to read more than there is, nothing that it has given may be believed. */
struct NoteReader {
	std::span<const uint8_t> bytes; ///< What has not been read yet.
	bool failed = false;            ///< Whether there was less than was asked for.

	std::span<const uint8_t> Read(size_t size)
	{
		if (size > this->bytes.size()) {
			this->failed = true;
			return {};
		}
		const std::span<const uint8_t> result = this->bytes.first(size);
		this->bytes = this->bytes.subspan(size);
		return result;
	}

	uint64_t ReadNumber(uint size)
	{
		uint64_t result = 0;
		uint shift = 0;
		for (uint8_t byte : this->Read(size)) {
			result |= static_cast<uint64_t>(byte) << shift;
			shift += 8;
		}
		return result;
	}

	MD5Hash ReadChecksum()
	{
		MD5Hash result{};
		std::ranges::copy(this->Read(result.size()), result.begin());
		return result;
	}
};

/**
 * Get the checksum of some bytes.
 * @param bytes The bytes.
 * @return The checksum.
 */
static MD5Hash GetChecksumOf(std::span<const uint8_t> bytes)
{
	Md5 checksum;
	checksum.Append(bytes.data(), bytes.size());
	MD5Hash result{};
	checksum.Finish(result);
	return result;
}

/** Read the file with the places, if that has not been done yet. What is not as it was written counts for nothing. */
static void ReadPlacesFile()
{
	if (_places_read) return;
	_places_read = true;
	if (_personal_dir.empty()) return;

	std::vector<uint8_t> bytes;
	{
		auto file = FileHandle::Open(fmt::format("{}{}", _personal_dir, PLACES_FILE), "rb");
		if (!file.has_value() || fseek(*file, 0, SEEK_END) != 0) return;
		const long size = ftell(*file);
		if (size <= 0 || static_cast<size_t>(size) > MAX_PLACES_FILE_SIZE || fseek(*file, 0, SEEK_SET) != 0) return;
		bytes.resize(size);
		bytes.resize(fread(bytes.data(), 1, bytes.size(), *file));
	}

	NoteReader reader{bytes};
	const auto form = reader.Read(PLACES_FORM.size());
	if (reader.failed || !std::ranges::equal(form, PLACES_FORM, {}, {}, [](char c) { return static_cast<uint8_t>(c); })) return;
	const MD5Hash checksum = reader.ReadChecksum();
	if (reader.failed || checksum != GetChecksumOf(reader.bytes)) return;

	std::vector<PlacesOfFile> files;
	while (!reader.bytes.empty()) {
		PlacesOfFile &file = files.emplace_back();
		const auto name = reader.Read(reader.ReadNumber(2));
		file.name.assign(name.begin(), name.end());
		file.size = reader.ReadNumber(8);
		file.changed = static_cast<int64_t>(reader.ReadNumber(8));
		file.sample = reader.ReadChecksum();
		const size_t count = reader.ReadNumber(4);
		if (reader.failed || count > reader.bytes.size() / BYTES_OF_PLACE) return;
		file.places.reserve(count);
		for (size_t i = 0; i < count; i++) {
			PicturePlace &place = file.places.emplace_back();
			place.id = static_cast<uint32_t>(reader.ReadNumber(4));
			place.count = static_cast<uint16_t>(reader.ReadNumber(2));
			place.flags = static_cast<uint16_t>(reader.ReadNumber(2));
			place.position = reader.ReadNumber(8);
			if (place.position >= file.size) return;
		}
	}
	_places_of_files = std::move(files);
}

/**
 * Look at a graphics set as closely as it takes to know it again.
 * @param file The graphics set.
 * @return Its name, its size, the time of its last change and a sample of its content, or nothing if it cannot be told.
 */
static std::optional<PlacesOfFile> LookAtFile(SpriteFile &file)
{
	FILE *handle = file.GetHandle();
#if defined(_WIN32)
	struct _stat64 stat;
	if (_fstat64(_fileno(handle), &stat) != 0) return std::nullopt;
#else
	struct stat stat;
	if (fstat(fileno(handle), &stat) != 0) return std::nullopt;
#endif

	PlacesOfFile result;
	result.name = file.GetFilename();
	result.size = file.GetEndPos() - file.GetStartPos();
	result.changed = static_cast<int64_t>(stat.st_mtime);
	if (result.name.size() > UINT16_MAX) return std::nullopt;

	KeepFilePosition keep(handle);
	std::array<uint8_t, 2 * SAMPLE_SIZE> sample;
	const size_t length = static_cast<size_t>(std::min<uint64_t>(SAMPLE_SIZE, result.size));
	if (fseek(handle, static_cast<long>(file.GetStartPos()), SEEK_SET) != 0 || fread(sample.data(), 1, length, handle) != length) return std::nullopt;
	if (fseek(handle, static_cast<long>(file.GetEndPos() - length), SEEK_SET) != 0 || fread(sample.data() + length, 1, length, handle) != length) return std::nullopt;
	result.sample = GetChecksumOf(std::span(sample).first(2 * length));
	return result;
}

/**
 * Do a few pictures lie where they should?
 * @param file The graphics set.
 * @param places The places.
 * @return Whether all that were looked at do.
 */
static bool AreSomePicturesThere(SpriteFile &file, std::span<const PicturePlace> places)
{
	FILE *handle = file.GetHandle();
	KeepFilePosition keep(handle);
	for (size_t i = 1; i <= 3; i++) {
		if (places.empty()) break;
		const PicturePlace &place = places[(places.size() - 1) * i / 3];
		if (place.count == 0) continue; // There is no picture with the number 0.
		std::array<uint8_t, 4> id;
		if (fseek(handle, static_cast<long>(file.GetStartPos() + place.position), SEEK_SET) != 0 || fread(id.data(), 1, id.size(), handle) != id.size()) return false;
		if (NoteReader{id}.ReadNumber(4) != place.id) return false;
	}
	return true;
}

/**
 * Find what is noted about a graphics set.
 * @param file Its name and size.
 * @return What is noted, or nullptr.
 */
static PlacesOfFile *FindPlacesOfFile(const PlacesOfFile &file)
{
	auto it = std::ranges::find_if(_places_of_files, [&](const PlacesOfFile &known) { return known.name == file.name && known.size == file.size; });
	return it == _places_of_files.end() ? nullptr : &*it;
}

/**
 * Find what is noted about a graphics set, if it is still right.
 * @param file The graphics set. It stays at the position where it is.
 * @return What is noted, or nullptr.
 */
static const PlacesOfFile *RecallPlacesOfFile(SpriteFile &file)
{
	ReadPlacesFile();

	const auto seen = LookAtFile(file);
	if (!seen.has_value()) return nullptr;
	PlacesOfFile *known = FindPlacesOfFile(*seen);
	if (known == nullptr || known->changed != seen->changed || known->sample != seen->sample || !AreSomePicturesThere(file, known->places)) return nullptr;

	known->used = true;
	return known;
}

/**
 * Get the places of all pictures of a graphics set without walking through it.
 * @param file The graphics set. It stays at the position where it is.
 * @param[out] places The places, if they are known.
 * @return Whether they are.
 */
bool RecallPicturePlaces(SpriteFile &file, GrfSpriteOffsets &places)
{
	const PlacesOfFile *known = RecallPlacesOfFile(file);
	if (known == nullptr) return false;

	places.reserve(known->places.size());
	for (const PicturePlace &place : known->places) {
		places[place.id] = {place.count == 0 ? 0 : file.GetStartPos() + static_cast<size_t>(place.position), place.count, place.flags};
	}
	return true;
}

/**
 * Note the places of all pictures of a graphics set after a walk through it.
 * @param file The graphics set. It stays at the position where it is.
 * @param places The places.
 */
static void RememberPicturePlaces(SpriteFile &file, const GrfSpriteOffsets &places)
{
	auto seen = LookAtFile(file);
	if (!seen.has_value()) return;

	seen->places.reserve(places.size());
	for (const auto &[id, place] : places) {
		if (place.count > UINT16_MAX) return;
		seen->places.push_back({id, static_cast<uint16_t>(place.count), place.control_flags, place.count == 0 ? 0 : place.file_pos - file.GetStartPos()});
	}
	std::ranges::sort(seen->places, [](const PicturePlace &a, const PicturePlace &b) { return std::tie(a.position, a.id) < std::tie(b.position, b.id); });
	seen->used = true;

	if (PlacesOfFile *known = FindPlacesOfFile(*seen); known != nullptr) {
		*known = std::move(*seen);
	} else {
		_places_of_files.push_back(std::move(*seen));
	}
	_places_changed = true;
}

/**
 * Get the places of all pictures of a graphics set. If they are not known, go through it from one picture to the next, and note them.
 * @param file The graphics set. It stays at the position where it is.
 * @param[out] places The places.
 */
void ReadPicturePlaces(SpriteFile &file, GrfSpriteOffsets &places)
{
	if (RecallPicturePlaces(file, places)) return;

	/* Behind its mark the set says how long the part is that comes before the pictures. */
	PictureWalker walker(file, file.GetStartPos() + 10);
	const uint32_t length_of_data = walker.ReadDword();
	walker.SkipBytes(length_of_data);
	GrfSpriteOffset offset = { 0, 0, 0 };

	/* Loop over all sprite section entries and store the file
	 * offset for each newly encountered ID. */
	SpriteID id, prev_id = 0;
	uint sections = 0;
	while ((id = walker.ReadDword()) != 0) {
		if (++sections % 256 == 0) SetPositionInLoadingFile(walker.GetPos() - file.GetStartPos());
		if (id != prev_id) {
			places[prev_id] = offset;
			offset.file_pos = walker.GetPos() - 4;
			offset.count = 0;
			offset.control_flags = 0;
		}
		offset.count++;
		prev_id = id;
		uint length = walker.ReadDword();
		if (length > 0) {
			SpriteComponents colour{walker.ReadByte()};
			length--;
			if (length > 0) {
				uint8_t zoom = walker.ReadByte();
				length--;
				if (colour.Any()) {
					static const ZoomLevel zoom_lvl_map[6] = {ZoomLevel::Normal, ZoomLevel::In4x, ZoomLevel::In2x, ZoomLevel::Out2x, ZoomLevel::Out4x, ZoomLevel::Out8x};
					if (zoom < 6) SetBit(offset.control_flags, static_cast<uint>(zoom_lvl_map[zoom]) + static_cast<uint>((colour != SpriteComponent::Palette) ? SCC_32BPP_ZOOM_START : SCC_PAL_ZOOM_START));
				}
			}
		}
		walker.SkipBytes(length);
	}
	if (prev_id != 0) places[prev_id] = offset;

	RememberPicturePlaces(file, places);
}

/**
 * Get a checksum of the order in which the pictures of a graphics set lie, and of where each of them begins.
 * @param file The graphics set. It stays at the position where it is.
 * @return The checksum, or nothing if the places cannot be told.
 */
std::optional<MD5Hash> GetOrderOfPictures(SpriteFile &file)
{
	const PlacesOfFile *known = RecallPlacesOfFile(file);
	if (known == nullptr) {
		GrfSpriteOffsets places;
		ReadPicturePlaces(file, places);
		known = RecallPlacesOfFile(file);
		if (known == nullptr) return std::nullopt;
	}

	NoteWriter writer;
	writer.bytes.reserve(known->places.size() * 12);
	for (const PicturePlace &place : known->places) {
		if (place.count == 0) continue;
		writer.Write(place.id, 4);
		writer.Write(place.position, 8);
	}
	return GetChecksumOf(writer.bytes);
}

/** Write down the places if there are new ones. If that cannot be done, the sets are walked through again at the next start, and nothing else happens. */
void StorePicturePlaces()
{
	if (!_places_changed) return;
	_places_changed = false; // One attempt is enough. Where it fails once, it fails again.
	if (_personal_dir.empty()) return;

	/* What has not been needed since the start stays for another world, unless the file is gone. */
	std::erase_if(_places_of_files, [](const PlacesOfFile &file) {
		return !file.used && !FioCheckFileExists(file.name, Subdirectory::Baseset) && !FioCheckFileExists(file.name, Subdirectory::NewGrf);
	});

	NoteWriter writer;
	size_t pictures = 0;
	for (const PlacesOfFile &file : _places_of_files) pictures += file.places.size();
	writer.bytes.reserve(pictures * BYTES_OF_PLACE + _places_of_files.size() * 256);
	for (const PlacesOfFile &file : _places_of_files) {
		writer.Write(file.name.size(), 2);
		writer.Write(std::span(reinterpret_cast<const uint8_t *>(file.name.data()), file.name.size()));
		writer.Write(file.size, 8);
		writer.Write(static_cast<uint64_t>(file.changed), 8);
		writer.Write(file.sample);
		writer.Write(file.places.size(), 4);
		for (const PicturePlace &place : file.places) {
			writer.Write(place.id, 4);
			writer.Write(place.count, 2);
			writer.Write(place.flags, 2);
			writer.Write(place.position, 8);
		}
	}
	const MD5Hash checksum = GetChecksumOf(writer.bytes);

	/* The old file stays until the new one is whole. */
	const std::string name = fmt::format("{}{}", _personal_dir, PLACES_FILE);
	const std::string new_name = name + ".new";
	bool written;
	{
		auto file = FileHandle::Open(new_name, "wb");
		if (!file.has_value()) return;
		written = fwrite(PLACES_FORM.data(), 1, PLACES_FORM.size(), *file) == PLACES_FORM.size() &&
				fwrite(checksum.data(), 1, checksum.size(), *file) == checksum.size() &&
				fwrite(writer.bytes.data(), 1, writer.bytes.size(), *file) == writer.bytes.size();
		if (file->Close() != 0) written = false;
	}
	if (!written || !FioRenameFile(new_name, name)) {
		std::error_code error;
		std::filesystem::remove(OTTD2FS(new_name), error);
		return;
	}
	SessionLog(fmt::format("the places of {} pictures in {} graphics sets are noted", pictures, _places_of_files.size()));
}

/** Forget everything that is in memory, as if the program had just been started. */
void ForgetPicturePlaces()
{
	_places_of_files.clear();
	_places_read = false;
	_places_changed = false;
}

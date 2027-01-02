/*
 * This file is part of OpenTTD.
 * OpenTTD is free software; you can redistribute it and/or modify it under the terms of the GNU General Public License as published by the Free Software Foundation, version 2.
 * OpenTTD is distributed in the hope that it will be useful, but WITHOUT ANY WARRANTY; without even the implied warranty of MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.
 * See the GNU General Public License for more details. You should have received a copy of the GNU General Public License along with OpenTTD. If not, see <https://www.gnu.org/licenses/old-licenses/gpl-2.0>.
 */

/** @file game_files.h The files that a version of the game consists of: the list of them, and the signed text that says which version is the newest. */

#ifndef GAME_FILES_H
#define GAME_FILES_H

#include "3rdparty/md5/md5.h"
#include "3rdparty/monocypher/monocypher.h"
#include "network/core/tcp_content_type.h"

#include <atomic>
#include <span>

/** The checksum of a file: BLAKE2b with 256 bits, as "b2sum -l 256" writes it. */
using FileChecksum = std::array<uint8_t, 32>;

/** The public half of a key that signs releases: Ed25519, as OpenSSL makes it. */
using ReleaseKey = std::array<uint8_t, 32>;

/** Works out the checksum of something that comes in pieces. */
class FileChecksummer {
	crypto_blake2b_ctx context; ///< What was seen so far.

public:
	FileChecksummer() { crypto_blake2b_init(&this->context, std::tuple_size_v<FileChecksum>); }

	void Add(std::span<const uint8_t> data) { crypto_blake2b_update(&this->context, data.data(), data.size()); }

	/** Get the checksum. Nothing can be added after that. */
	FileChecksum Finish()
	{
		FileChecksum sum;
		crypto_blake2b_final(&this->context, sum.data());
		return sum;
	}
};

FileChecksum GetChecksum(std::string_view data);
std::optional<FileChecksum> GetChecksumOfFile(const std::string &path, const std::atomic<bool> *stop = nullptr, std::atomic<uint64_t> *done = nullptr);

/** A version of the game. */
struct GameVersion {
	uint32_t serial = 0;             ///< A number that grows with every release.
	std::string name{};              ///< Its name, such as 6.3.
	std::string date{};              ///< The day it came out, such as 2027-01-14.
	std::string program{};           ///< What its program calls itself in a network game.
	std::vector<std::string> news{}; ///< What is new in it, one line for each point.
};

/** The newest version there is. */
struct NewestVersion {
	GameVersion version{};        ///< The version.
	uint32_t needs = 0;           ///< A program of a version with a lower number cannot put it in: its files are packed in a way that came later.
	uint64_t list_bytes = 0;      ///< The size of the list of its files.
	FileChecksum list_checksum{}; ///< The checksum of that list.
	std::string list_address{};   ///< Where that list is. Empty when there are no files for this kind of computer.
};

/** How one part of the game is packed. */
enum class PartKind : uint8_t {
	File,  ///< Not at all: it is the file.
	Xz,    ///< One file, packed with xz.
	TarXz, ///< Files under their paths, packed with xz.
	Gz,    ///< One file, packed with gzip.
	TarGz, ///< Files in a folder of their own, packed with gzip.
};

/** Something that is fetched in one piece. One or more files of the game come out of it. */
struct FilePart {
	std::string name{};                       ///< What it is, for the player.
	uint64_t bytes = 0;                       ///< The size of what is fetched.
	FileChecksum checksum{};                  ///< The checksum of what is fetched.
	PartKind kind = PartKind::File;           ///< How it is packed.
	std::string address{};                    ///< Where it is. Empty when the content server of OpenTTD has it.
	ContentType type = ContentType::Invalid;  ///< What it is for that server.
	uint32_t unique_id = 0;                   ///< Its number there.
	MD5Hash md5sum{};                         ///< Its checksum there.

	/** Does the content server of OpenTTD have it? */
	bool IsFromContentServer() const { return this->address.empty(); }
};

/** A file of the game. */
struct GameFile {
	std::string path{};      ///< Its path below the folder of the game, with slashes.
	uint64_t bytes = 0;      ///< Its size.
	FileChecksum checksum{}; ///< Its checksum.
	uint32_t part = 0;       ///< The part that brings it.
	bool runs = false;       ///< Whether it is a program. Some systems have to be told.
};

/** All files of a version. */
struct GameFileList {
	GameVersion version{};           ///< The version.
	std::vector<FilePart> parts{};   ///< The parts that bring them.
	std::vector<GameFile> files{};   ///< The files.
	std::vector<std::string> gone{}; ///< Files of earlier versions that have to go.
	std::string newest_address{};    ///< Where the text is that says which version is the newest.
	std::string page_address{};      ///< Where a person finds the newest version.

	uint64_t GetBytes() const;
	uint64_t GetBytesToFetch(std::span<const uint32_t> wanted) const;
	std::vector<std::string> GetPathsThatGo(const GameFileList &next) const;
	std::string GetCode() const;
	const GameFile *FindFile(std::string_view path) const;
};

/** What a program of this edition calls itself in a network game, such as together-6.2 or together-6.1-3. */
struct ProgramName {
	std::array<uint32_t, 3> numbers{}; ///< The numbers of its version.
	uint32_t program = 1;              ///< Which program of that version it is. A version of the first years could have several.

	auto operator<=>(const ProgramName &other) const = default;

	std::string GetVersion() const;
};

std::optional<ProgramName> ReadProgramName(std::string_view name);
bool IsPathOfGameFile(std::string_view path);
std::optional<std::string_view> ReadSignedText(std::string_view text, std::span<const ReleaseKey> keys);
std::optional<NewestVersion> ReadNewestVersion(std::string_view text, std::span<const ReleaseKey> keys);
std::optional<GameFileList> ReadGameFileList(std::string_view text);

#endif /* GAME_FILES_H */

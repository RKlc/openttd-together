/*
 * This file is part of OpenTTD.
 * OpenTTD is free software; you can redistribute it and/or modify it under the terms of the GNU General Public License as published by the Free Software Foundation, version 2.
 * OpenTTD is distributed in the hope that it will be useful, but WITHOUT ANY WARRANTY; without even the implied warranty of MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.
 * See the GNU General Public License for more details. You should have received a copy of the GNU General Public License along with OpenTTD. If not, see <https://www.gnu.org/licenses/old-licenses/gpl-2.0>.
 */

/**
 * @file game_files.cpp The files that a version of the game consists of: the list of them, and the signed text that says which version is the newest.
 *
 * Both are texts with one thing in a line: a word that says what it is, and what belongs to it, with single spaces between. Lines with an unknown word are skipped,
 * so that a later version can add some. together/release/ writes them, and its README says what each line means.
 */

#include "stdafx.h"
#include "game_files.h"
#include "3rdparty/monocypher/monocypher-ed25519.h"
#include "core/format.hpp"
#include "core/math_func.hpp"
#include "core/string_consumer.hpp"
#include "fileio_type.h"
#include "string_func.h"

#include <set>

#include "safeguards.h"

/** The first line of the text about the newest version, below its signature. */
static constexpr std::string_view NEWEST_VERSION_FORM = "together-newest 1";

/** The first line of a list of files. */
static constexpr std::string_view FILE_LIST_FORM = "together-files 1";

/** The kind of computer this program is made for, as the text about the newest version names it. Empty when there are no files for it. */
#if defined(_WIN32) && defined(_M_X64) || defined(__MINGW64__)
static constexpr std::string_view THIS_COMPUTER = "win64";
#elif defined(__linux__) && defined(__x86_64__)
static constexpr std::string_view THIS_COMPUTER = "linux64";
#else
static constexpr std::string_view THIS_COMPUTER = "";
#endif

/** No text about a version is longer. Whatever is, did not come from us. */
static constexpr size_t MAX_NEWEST_VERSION_BYTES = 64 * 1024;

/** What belongs to the player: no list of ours may name it, whatever goes wrong with the making of one. */
static constexpr std::string_view FOLDERS_OF_PLAYER[] = {"save", "scenario", "screenshot", "recording", "blueprint", "crash", "update"};

/** Files right in the folder of the game that the program writes for the player. Every file with settings is one of them as well. */
static constexpr std::string_view FILES_OF_PLAYER[] = {"hs.dat", "session.log", "picture-places.dat", "running.lock", "together.txt", "files.txt"};

/** Names that stand for something else than a file on Windows, whatever follows behind a dot. */
static constexpr std::string_view NAMES_OF_DEVICES[] = {"con", "prn", "aux", "nul", "conin$", "conout$"};

/**
 * Get the checksum of something that is in memory.
 * @param data The thing.
 * @return The checksum.
 */
FileChecksum GetChecksum(std::string_view data)
{
	FileChecksummer sum;
	sum.Add({reinterpret_cast<const uint8_t *>(data.data()), data.size()});
	return sum.Finish();
}

/**
 * Get the checksum of a file.
 * @param path Where it is.
 * @param stop Ends the reading when it becomes true.
 * @param[in,out] done Grows by what was read.
 * @return The checksum, or nothing if the file cannot be read to its end.
 */
std::optional<FileChecksum> GetChecksumOfFile(const std::string &path, const std::atomic<bool> *stop, std::atomic<uint64_t> *done)
{
	auto file = FileHandle::Open(path, "rb");
	if (!file.has_value()) return std::nullopt;

	FileChecksummer sum;
	std::vector<uint8_t> buffer(256 * 1024);
	for (;;) {
		if (stop != nullptr && *stop) return std::nullopt;
		const size_t read = fread(buffer.data(), 1, buffer.size(), *file);
		if (read == 0) break;
		sum.Add({buffer.data(), read});
		if (done != nullptr) done->fetch_add(read, std::memory_order_relaxed);
	}
	if (ferror(*file) != 0) return std::nullopt;
	return sum.Finish();
}

/** Get the size of the whole game. */
uint64_t GameFileList::GetBytes() const
{
	uint64_t bytes = 0;
	for (const GameFile &file : this->files) bytes += file.bytes;
	return bytes;
}

/**
 * Get how much has to be fetched for some of the files.
 * @param wanted The numbers of the files.
 * @return The size of all parts that bring them.
 */
uint64_t GameFileList::GetBytesToFetch(std::span<const uint32_t> wanted) const
{
	std::set<uint32_t> parts;
	for (uint32_t index : wanted) parts.insert(this->files[index].part);
	uint64_t bytes = 0;
	for (uint32_t part : parts) bytes += this->parts[part].bytes;
	return bytes;
}

/**
 * Get what an update takes away: the files that the next version does not have any more.
 * @param next All files of that version.
 * @return Their paths, each one once. Not every one of them has to be there.
 */
std::vector<std::string> GameFileList::GetPathsThatGo(const GameFileList &next) const
{
	std::vector<std::string> paths;
	const auto add = [&](const std::string &path) {
		if (next.FindFile(path) == nullptr && std::ranges::find(paths, path) == paths.end()) paths.push_back(path);
	};
	for (const GameFile &file : this->files) add(file.path);
	for (const std::string &path : next.gone) add(path);
	return paths;
}

/**
 * Get the short code that stands for all files. Players who have the same one have the same game.
 * @return The code, such as BCAF-F086.
 */
std::string GameFileList::GetCode() const
{
	FileChecksummer sum;
	for (const GameFile &file : this->files) {
		sum.Add({reinterpret_cast<const uint8_t *>(file.path.data()), file.path.size() + 1}); // With the end of the text, so that nothing can move from one name to the next.
		sum.Add(file.checksum);
	}
	const FileChecksum checksum = sum.Finish();
	const std::string code = FormatArrayAsHex(std::span{checksum}.first(4));
	return fmt::format("{}-{}", std::string_view{code}.substr(0, 4), std::string_view{code}.substr(4));
}

/** Get the version of the program, as a player knows it. */
std::string ProgramName::GetVersion() const
{
	if (this->numbers[2] == 0) return fmt::format("{}.{}", this->numbers[0], this->numbers[1]);
	return fmt::format("{}.{}.{}", this->numbers[0], this->numbers[1], this->numbers[2]);
}

/**
 * Read what a program calls itself in a network game.
 * @param name The name.
 * @return What it says, or nothing if it is not a version of this edition that was handed out.
 */
std::optional<ProgramName> ReadProgramName(std::string_view name)
{
	StringConsumer rest{name};
	if (!rest.ReadIf("together-")) return std::nullopt;
	ProgramName program;
	for (size_t i = 0; i < program.numbers.size(); i++) {
		if (i != 0 && !rest.ReadCharIf('.')) {
			if (i == 1) return std::nullopt;
			break;
		}
		const auto number = rest.TryReadIntegerBase<uint32_t>(10);
		if (!number.has_value()) return std::nullopt;
		program.numbers[i] = *number;
	}
	if (rest.ReadCharIf('-')) {
		const auto number = rest.TryReadIntegerBase<uint32_t>(10);
		if (!number.has_value()) return std::nullopt;
		program.program = *number;
	}
	if (rest.AnyBytesLeft()) return std::nullopt;

	/* What came before 1.0 were previews. They called themselves 4 to 7.0, and in public they are 0.4 to 0.7: older than every version. This goes when a version gets one of these numbers again. */
	static constexpr uint32_t FIRST_PREVIEW = 4, LAST_PREVIEW = 7;
	if (IsInsideMM(program.numbers[0], FIRST_PREVIEW, LAST_PREVIEW + 1)) program.numbers = {0, program.numbers[0], program.numbers[1]};
	return program;
}

/**
 * Find a file.
 * @param path Its path.
 * @return The file, or nullptr if this version has none with that path.
 */
const GameFile *GameFileList::FindFile(std::string_view path) const
{
	const auto it = std::ranges::find_if(this->files, [path](const GameFile &file) { return StrEqualsIgnoreCase(file.path, path); });
	return it == this->files.end() ? nullptr : &*it;
}

/**
 * Does Windows take a name for that of a device, and not of a file?
 * @param name The name of a file or folder.
 * @return Whether it does.
 */
static bool IsNameOfDevice(std::string_view name)
{
	name = name.substr(0, name.find('.'));
	while (name.ends_with(' ')) name.remove_suffix(1);
	if (std::ranges::any_of(NAMES_OF_DEVICES, [name](std::string_view device) { return StrEqualsIgnoreCase(name, device); })) return true;
	return name.size() == 4 && (StrStartsWithIgnoreCase(name, "com") || StrStartsWithIgnoreCase(name, "lpt")) && name[3] >= '0' && name[3] <= '9';
}

/**
 * May a file with this path belong to the game? It has to stay in the folder of the game, and away from what belongs to the player.
 * @param path The path.
 * @return Whether it may.
 */
bool IsPathOfGameFile(std::string_view path)
{
	if (path.empty() || path.size() > 200 || StrEndsWithIgnoreCase(path, ".cfg")) return false;
	for (char c : path) {
		if (static_cast<uint8_t>(c) < ' ' || c == '\\' || c == ':' || c == '*' || c == '?' || c == '"' || c == '<' || c == '>' || c == '|') return false;
	}
	const std::string_view folder = path.substr(0, path.find('/'));
	for (std::string_view name : FOLDERS_OF_PLAYER) {
		if (StrEqualsIgnoreCase(folder, name)) return false;
	}
	for (std::string_view name : FILES_OF_PLAYER) {
		if (StrEqualsIgnoreCase(path, name)) return false;
	}
	for (;;) {
		const size_t end = path.find('/');
		const std::string_view name = path.substr(0, end);
		if (name.empty() || name.starts_with('.') || name.ends_with('.') || name.ends_with(' ') || IsNameOfDevice(name)) return false; // No way up, and nothing that Windows would call otherwise.
		if (end == std::string_view::npos) return true;
		path.remove_prefix(end + 1);
	}
}

/**
 * Read the next word of a line.
 * @param line The rest of the line.
 * @return The word. It is empty when there is none.
 */
static std::string_view ReadWord(StringConsumer &line)
{
	return line.ReadUntilChar(' ', StringConsumer::SKIP_ONE_SEPARATOR);
}

/**
 * Read a number that is the next word of a line.
 * @tparam T The type of the number.
 * @param line The rest of the line.
 * @param base The base it is written in.
 * @return The number, or nothing if the word is something else.
 */
template <typename T>
static std::optional<T> ReadNumber(StringConsumer &line, int base = 10)
{
	return ParseInteger<T>(ReadWord(line), base);
}

/**
 * Read bytes that are written as hexadecimal digits and are the next word of a line.
 * @param line The rest of the line.
 * @param[out] bytes The bytes.
 * @return Whether there are as many as wanted.
 */
static bool ReadBytes(StringConsumer &line, std::span<uint8_t> bytes)
{
	return ConvertHexToBytes(ReadWord(line), bytes);
}

/**
 * Take off the signatures at the beginning of a text. Each is a line with the first four bytes of its key and the signature itself. There may be several, so that a
 * release can be read by programs that know the new key, and by older ones that know only the key before it.
 * @param text The text.
 * @param keys The keys of which one has to have signed it. One that is all zeros is none.
 * @return What is signed, or nothing if it was not signed by one of the keys.
 */
std::optional<std::string_view> ReadSignedText(std::string_view text, std::span<const ReleaseKey> keys)
{
	/** A line with a signature. */
	struct Signature {
		std::array<uint8_t, 4> key;
		std::array<uint8_t, 64> signature;
	};
	std::vector<Signature> signatures;
	StringConsumer all{text};
	while (all.PeekIf("signature ")) {
		StringConsumer line{all.ReadUntilChar('\n', StringConsumer::SKIP_ONE_SEPARATOR)};
		ReadWord(line);
		Signature s;
		if (ReadBytes(line, s.key) && ReadBytes(line, s.signature) && !line.AnyBytesLeft()) signatures.push_back(s); // Any other is of a kind that came later.
	}

	const std::string_view signed_text = all.GetLeftData();
	for (const ReleaseKey &key : keys) {
		if (std::ranges::all_of(key, [](uint8_t b) { return b == 0; })) continue;
		for (const Signature &s : signatures) {
			if (!std::ranges::equal(s.key, std::span{key}.first(s.key.size()))) continue;
			if (crypto_ed25519_check(s.signature.data(), key.data(), reinterpret_cast<const uint8_t *>(signed_text.data()), signed_text.size()) == 0) return signed_text;
		}
	}
	return std::nullopt;
}

/** Is this the address of something on the internet that nobody on the way can change? */
static bool IsSafeAddress(std::string_view address)
{
	return address.starts_with("https://") && address.find_first_of("\"<>\\^`{|} ") == std::string_view::npos;
}

/**
 * Read a line that says something about a version.
 * @param word The first word of the line.
 * @param line The rest of the line.
 * @param[in,out] version What is known about it.
 */
static void ReadVersion(std::string_view word, StringConsumer &line, GameVersion &version)
{
	if (word == "serial") {
		version.serial = ReadNumber<uint32_t>(line).value_or(0);
	} else if (word == "version") {
		version.name = ReadWord(line);
	} else if (word == "date") {
		version.date = ReadWord(line);
	} else if (word == "program") {
		version.program = ReadWord(line);
	} else if (word == "new") {
		version.news.push_back(StrMakeValid(line.GetLeftData()));
	}
}

/** Is everything known about a version that has to be? */
static bool IsWhole(const GameVersion &version)
{
	return version.serial != 0 && !version.name.empty() && !version.program.empty();
}

/**
 * Read which version is the newest.
 * @param text The text, with its signature.
 * @param keys The keys of which one has to have signed it.
 * @return The version, or nothing if the text is not signed by us or not whole.
 */
std::optional<NewestVersion> ReadNewestVersion(std::string_view text, std::span<const ReleaseKey> keys)
{
	if (text.size() > MAX_NEWEST_VERSION_BYTES) return std::nullopt;
	const auto signed_text = ReadSignedText(text, keys);
	if (!signed_text.has_value()) return std::nullopt;

	StringConsumer all{*signed_text};
	if (all.ReadUntilChar('\n', StringConsumer::SKIP_ONE_SEPARATOR) != NEWEST_VERSION_FORM) return std::nullopt;

	NewestVersion newest;
	while (all.AnyBytesLeft()) {
		StringConsumer line{all.ReadUntilChar('\n', StringConsumer::SKIP_ONE_SEPARATOR)};
		const std::string_view word = ReadWord(line);
		ReadVersion(word, line, newest.version);
		if (word == "needs") newest.needs = ReadNumber<uint32_t>(line).value_or(UINT32_MAX);
		if (word == "files" && ReadWord(line) == THIS_COMPUTER) {
			newest.list_bytes = ReadNumber<uint64_t>(line).value_or(0);
			if (!ReadBytes(line, newest.list_checksum)) return std::nullopt;
			newest.list_address = ReadWord(line);
			if (newest.list_bytes == 0 || !IsSafeAddress(newest.list_address)) return std::nullopt;
		}
	}
	if (!IsWhole(newest.version)) return std::nullopt;
	return newest;
}

/** The names of the ways to pack something, as they stand in the list. */
static constexpr std::pair<std::string_view, PartKind> PART_KINDS[] = {
	{"file", PartKind::File},
	{"xz", PartKind::Xz},
	{"tar.xz", PartKind::TarXz},
	{"gz", PartKind::Gz},
	{"tar.gz", PartKind::TarGz},
};

/**
 * Read a part: its size, its checksum, how it is packed, where it is, and what it is called.
 * @param line The rest of the line.
 * @return The part, or nothing if something is wrong with it.
 */
static std::optional<FilePart> ReadPart(StringConsumer &line)
{
	FilePart part;
	const auto bytes = ReadNumber<uint64_t>(line);
	if (!bytes.has_value() || *bytes == 0 || !ReadBytes(line, part.checksum)) return std::nullopt;
	part.bytes = *bytes;

	const auto kind = std::ranges::find(PART_KINDS, ReadWord(line), &std::pair<std::string_view, PartKind>::first);
	if (kind == std::end(PART_KINDS)) return std::nullopt;
	part.kind = kind->second;

	const std::string_view where = ReadWord(line);
	if (where == "store") {
		/* The content server of OpenTTD has it: the kind of content, its number and its checksum there. */
		const auto type = ReadNumber<uint8_t>(line);
		const auto unique_id = ReadNumber<uint32_t>(line, 16);
		if (!type.has_value() || *type < to_underlying(ContentType::Begin) || *type >= to_underlying(ContentType::End)) return std::nullopt;
		if (!unique_id.has_value() || !ReadBytes(line, part.md5sum)) return std::nullopt;
		part.type = static_cast<ContentType>(*type);
		part.unique_id = *unique_id;
	} else {
		if (!IsSafeAddress(where)) return std::nullopt;
		part.address = where;
	}
	part.name = StrMakeValid(line.GetLeftData());
	return part;
}

/**
 * Read the list of the files of a version.
 * @param text The list.
 * @return The list, or nothing if something is wrong with it: half a list is worse than none.
 */
std::optional<GameFileList> ReadGameFileList(std::string_view text)
{
	StringConsumer all{text};
	if (all.ReadUntilChar('\n', StringConsumer::SKIP_ONE_SEPARATOR) != FILE_LIST_FORM) return std::nullopt;

	GameFileList list;
	std::set<std::string, CaseInsensitiveComparator> paths;
	bool ended = false;
	while (all.AnyBytesLeft() && !ended) {
		StringConsumer line{all.ReadUntilChar('\n', StringConsumer::SKIP_ONE_SEPARATOR)};
		const std::string_view word = ReadWord(line);
		ReadVersion(word, line, list.version);
		if (word == "part") {
			auto part = ReadPart(line);
			if (!part.has_value()) return std::nullopt;
			list.parts.push_back(std::move(*part));
		} else if (word == "file" || word == "run") {
			GameFile file;
			file.runs = word == "run";
			const auto bytes = ReadNumber<uint64_t>(line);
			if (!bytes.has_value() || !ReadBytes(line, file.checksum)) return std::nullopt;
			const auto part = ReadNumber<uint32_t>(line);
			if (!part.has_value() || *part < 1 || *part > list.parts.size()) return std::nullopt;
			file.bytes = *bytes;
			file.part = *part - 1;
			file.path = line.GetLeftData();
			if (!IsPathOfGameFile(file.path) || !paths.insert(file.path).second) return std::nullopt;
			list.files.push_back(std::move(file));
		} else if (word == "gone") {
			std::string path{line.GetLeftData()};
			if (!IsPathOfGameFile(path)) return std::nullopt;
			list.gone.push_back(std::move(path));
		} else if (word == "look" || word == "page") {
			const std::string_view address = ReadWord(line);
			if (!IsSafeAddress(address)) return std::nullopt;
			(word == "look" ? list.newest_address : list.page_address) = address;
		} else if (word == "end") {
			ended = true;
		}
	}
	/* Without its last line the list was cut off. */
	if (!ended || !IsWhole(list.version) || list.files.empty()) return std::nullopt;
	/* A part that is one file brings one, and only that. */
	std::vector<size_t> counts(list.parts.size());
	for (const GameFile &file : list.files) counts[file.part]++;
	for (size_t i = 0; i < counts.size(); i++) {
		const bool single = list.parts[i].kind != PartKind::TarXz && list.parts[i].kind != PartKind::TarGz;
		if (counts[i] == 0 || (single && counts[i] != 1)) return std::nullopt;
	}
	for (const std::string &path : list.gone) {
		if (paths.contains(path)) return std::nullopt;
	}
	return list;
}

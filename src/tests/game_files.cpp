/*
 * This file is part of OpenTTD.
 * OpenTTD is free software; you can redistribute it and/or modify it under the terms of the GNU General Public License as published by the Free Software Foundation, version 2.
 * OpenTTD is distributed in the hope that it will be useful, but WITHOUT ANY WARRANTY; without even the implied warranty of MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.
 * See the GNU General Public License for more details. You should have received a copy of the GNU General Public License along with OpenTTD. If not, see <https://www.gnu.org/licenses/old-licenses/gpl-2.0>.
 */

/** @file game_files.cpp Tests for the list of the files of the game, for the signed text about the newest version, and for the change of files. */

#include "../stdafx.h"

#include "../3rdparty/catch2/catch.hpp"

#include "../core/format.hpp"
#include "../game_files.h"
#include "../game_files_change.h"
#include "../game_files_fetch.h"
#include "../game_files_unpack.h"
#include "../string_func.h"
#include "../together.h"

#include <fstream>
#include <map>
#include <random>

#include "../safeguards.h"

/** A key that was made for this test and signs nothing else. */
static constexpr ReleaseKey TEST_KEY = {
	0xb2, 0xa8, 0x0b, 0x57, 0x7d, 0xfa, 0xd8, 0xb1, 0xee, 0x7d, 0x2e, 0x6b, 0x2a, 0xf1, 0xad, 0x81,
	0x16, 0x78, 0x2d, 0x1f, 0xe0, 0xc7, 0x8e, 0xec, 0x06, 0xcb, 0xff, 0xad, 0xb6, 0xa7, 0xf8, 0x4f,
};

/** What "openssl pkeyutl -sign -rawin" says to #TEST_BODY with that key. */
static const std::string TEST_SIGNATURE = "0c84de7257698cbb65e2c7c1aa8c9dd97c5dd825a6cd3e3cdf5eb93bc94d064cfc8cd6cb167d09f311bf8db1c6de20db09153d29ef3f5cf302cabc0e4510f509";

static const std::string TEST_BODY =
	"together-newest 1\n"
	"serial 63\n"
	"version 6.3\n"
	"date 2027-01-14\n"
	"program together-6.3\n"
	"new The map has colours.\n"
	"new A second point.\n"
	"something that a later version adds\n"
	"files win64 25000 d161d71145abeec5ef15abcf0459cec60a27321e2f0ac0ef7ace5254f5944476 https://github.com/somebody/something/releases/download/together-6.3/files.txt\n"
	"files linux64 25000 d161d71145abeec5ef15abcf0459cec60a27321e2f0ac0ef7ace5254f5944476 https://github.com/somebody/something/releases/download/together-6.3/files.txt\n";

TEST_CASE("Game files - checksums are those of b2sum")
{
	CHECK(FormatArrayAsHex(GetChecksum("abc"), false) == "bddd813c634239723171ef3fee98579b94964e3bb1cb3e427262c8c068d52319");
	CHECK(FormatArrayAsHex(GetChecksum("x"), false) == "d161d71145abeec5ef15abcf0459cec60a27321e2f0ac0ef7ace5254f5944476");
}

TEST_CASE("Game files - only a text that was signed by one of our keys says what is the newest version")
{
	const ReleaseKey none{};
	const std::array<ReleaseKey, 2> first = {TEST_KEY, none};
	const std::array<ReleaseKey, 2> second = {none, TEST_KEY};
	const std::string text = "signature b2a80b57 " + TEST_SIGNATURE + "\n" + TEST_BODY;

	const auto newest = ReadNewestVersion(text, first);
	REQUIRE(newest.has_value());
	CHECK(newest->version.serial == 63);
	CHECK(newest->version.name == "6.3");
	CHECK(newest->version.date == "2027-01-14");
	CHECK(newest->version.program == "together-6.3");
	CHECK(newest->version.news == std::vector<std::string>{"The map has colours.", "A second point."});
	CHECK(newest->list_bytes == 25000);
	CHECK(newest->list_checksum == GetChecksum("x"));
	CHECK(newest->list_address.ends_with("/together-6.3/files.txt"));

	/* The other key counts as well, and among several signatures one is enough: those of keys that this program does not know, or of a kind that it does not know, are skipped. */
	CHECK(ReadNewestVersion(text, second).has_value());
	const std::string other_key = "signature 01234567 " + TEST_SIGNATURE + "\n";
	CHECK(ReadNewestVersion(other_key + text, first).has_value());
	CHECK(ReadNewestVersion("signature b2a80b57 " + TEST_SIGNATURE + "\n" + other_key + TEST_BODY, first).has_value());
	CHECK(ReadNewestVersion("signature of a kind that came later\n" + text, first).has_value());
	CHECK_FALSE(ReadNewestVersion(other_key + TEST_BODY, first).has_value());
	CHECK_FALSE(ReadNewestVersion(text + other_key, first).has_value());

	/* One letter more, one less, one other, and no signature at all. */
	CHECK_FALSE(ReadNewestVersion(text + "\n", first).has_value());
	CHECK_FALSE(ReadNewestVersion(text.substr(0, text.size() - 1), first).has_value());
	for (size_t i = 0; i < text.size(); i += 7) {
		std::string other = text;
		other[i] ^= 1;
		CHECK_FALSE(ReadNewestVersion(other, first).has_value());
	}
	CHECK_FALSE(ReadNewestVersion(TEST_BODY, first).has_value());
	CHECK_FALSE(ReadNewestVersion("", first).has_value());
	CHECK_FALSE(ReadNewestVersion("signature 00000000 " + std::string(128, '0') + "\n" + TEST_BODY, std::array{none, none}).has_value());
	CHECK_FALSE(ReadNewestVersion("Not Found", first).has_value());
}

TEST_CASE("Game files - the keys of this edition take what they have signed, and nothing else")
{
	/* The same text, signed by each of them. It names no files, and its number is lower than that of every version. */
	const std::string body =
		"together-newest 1\n"
		"serial 1\n"
		"version 0\n"
		"date 2027-01-01\n"
		"program together-try\n"
		"new This text only tries a signature. It names no files.\n";
	const std::string signatures[] = {
		"signature f2cd78c8 8293443b1c4905f87d7f9f022a45d4caa0fb31388a527ce43d64b38e6adcd862fb2a774efad4c960cb1f749b88de1382da965842ed6c4e9db12ef0d4b817960c\n",
		"signature e914c7b8 99dc4b6eb797eba281a46fb301489ee1b4e8ecc8b9b6d9bec73e546d88ab60bdd8ba44baeff5fe3948f46934a872f6aa77c5d77761aece3ecd7424790339a00e\n",
	};
	for (const std::string &signature : signatures) {
		const auto newest = ReadNewestVersion(signature + body, RELEASE_KEYS);
		REQUIRE(newest.has_value());
		CHECK(newest->version.serial == 1);
		CHECK(newest->list_address.empty());
		for (size_t i = 0; i < signature.size() + body.size(); i++) {
			std::string other = signature + body;
			other[i] ^= 1;
			CHECK_FALSE(ReadNewestVersion(other, RELEASE_KEYS).has_value());
		}
	}
}

TEST_CASE("Game files - of two programs it is known which one is newer")
{
	const auto version = [](std::string_view name) { return ReadProgramName(name).value_or(ProgramName{}); };
	CHECK(version("together-1.2") == ProgramName{{1, 2, 0}, 1});
	CHECK(version("together-1.1-3") == ProgramName{{1, 1, 0}, 3});
	CHECK(version("together-1.2.1").GetVersion() == "1.2.1");
	CHECK(version("together-1.10").GetVersion() == "1.10");
	CHECK(version("together-1.1-3").GetVersion() == "1.1");
	CHECK(version("together-1.1") < version("together-1.1-2"));
	CHECK(version("together-1.1-3") < version("together-1.2"));
	CHECK(version("together-1.2") < version("together-1.2.1"));
	CHECK(version("together-1.9") < version("together-1.10"));
	for (std::string_view name : {"", "together-", "together-6", "together-6.", "together-6.2.", "together-6.2-", "together-6.2-trial-1", "together-6.2 ", "together-6.2.1.1", "6.2", "14.1", "jgrpp-0.70", "20270101-main-g0123456789", "dbg_sync-together-6.2"}) {
		INFO(name);
		CHECK_FALSE(ReadProgramName(name).has_value());
	}

	/* The previews before 1.0 called themselves 4 to 7.0. In public they have a 0 in front, and every version is newer. */
	CHECK(version("together-7.0").GetVersion() == "0.7");
	CHECK(version("together-6.2").GetVersion() == "0.6.2");
	CHECK(version("together-6.1-3").GetVersion() == "0.6.1");
	CHECK(version("together-6.1-3") < version("together-6.2"));
	CHECK(version("together-6.2") < version("together-7.0"));
	CHECK(version("together-7.0") < version("together-1.0"));
	CHECK(version("together-7.0") < version("together-1.0.1"));
	CHECK(version("together-3.0") > version("together-1.0")); // no preview that could say what it is had this number
	const auto own = ReadProgramName(TOGETHER_TAG);
	REQUIRE(own.has_value());
	CHECK((own->numbers[0] >= 1 && own->numbers[0] < 4)); // at 4.0 the rule for the previews has to go
}

TEST_CASE("Game files - a path stays in the folder of the game and away from what belongs to the player")
{
	for (std::string_view path : {"openttd-together.exe", "lang/6.2/slovak.lng", "content_download/newgrf/4d490102-CZTR_Ground_set-2.0.0.tar", "READ ME.txt", "saves.txt", "ai/a.b/c", "console.txt", "com.txt", "com10.txt", "a/nullable.txt", "docs/hs.dat"}) {
		INFO(path);
		CHECK(IsPathOfGameFile(path));
	}
	for (std::string_view path : {"", "/etc/passwd", "../x", "a/../x", "a/./x", "a//x", "a/", "C:/x", "a\\x", "a:b", "x.", "x ", ".hidden", "save/world.sav", "SAVE/world.sav", "openttd.cfg", "private.cfg", "scenario/x", "update/ready", "a\nb", "a?",
			"openttd.CFG", "a/b.Cfg", "CON", "con.txt", "a/NUL.x/b", "aux", "a/com1.log", "LPT9", "nul .txt", "hs.dat", "Session.log", "files.txt", "RUNNING.LOCK"}) {
		INFO(path);
		CHECK_FALSE(IsPathOfGameFile(path));
	}
}

TEST_CASE("Game files - it is known before an update what it fetches and what it takes away")
{
	const std::string sum(64, 'a');
	const auto read = [&](std::string_view version, const std::string &rest) {
		return ReadGameFileList(fmt::format("together-files 1\nserial {}\nversion {}\nprogram together-{}\n"
				"part 100 {} xz https://github.com/a/b/releases/download/c/program.xz The program\n"
				"part 200 {} gz store 2 4d490102 {} A set\n"
				"part 30 {} tar.xz https://github.com/a/b/releases/download/c/languages.tar.xz Languages\n{}end\n", version, version, version, sum, sum, std::string(32, 'b'), sum, rest));
	};
	const auto line = [&](int bytes, int part, std::string_view path) { return fmt::format("file {} {} {} {}\n", bytes, sum, part, path); };
	const auto own = read("63", line(1000, 2, "content_download/old.tar") + line(10, 3, "lang/6.3/a.lng") + line(11, 3, "lang/6.3/b.lng") + line(5, 1, "program.exe"));
	const auto next = read("64", line(1200, 2, "content_download/new.tar") + line(10, 3, "lang/6.4/a.lng") + line(11, 3, "lang/6.3/B.lng") + line(6, 1, "program.exe") + "gone lang/6.3/a.lng\ngone lang/5.8/a.lng\n");
	REQUIRE(own.has_value());
	REQUIRE(next.has_value());

	/* What has the same name in the new version is replaced and does not go, also when the name is written in another way. Nothing is named twice. */
	CHECK(own->GetPathsThatGo(*next) == std::vector<std::string>{"content_download/old.tar", "lang/6.3/a.lng", "lang/5.8/a.lng"});
	CHECK(own->GetPathsThatGo(*own).empty());

	/* A part is fetched once, however many of its files are wanted, and it counts with its own size and not with that of its files. */
	CHECK(next->GetBytesToFetch(std::vector<uint32_t>{0, 1, 2}) == 230);
	CHECK(next->GetBytesToFetch(std::vector<uint32_t>{}) == 0);
}

TEST_CASE("Game files - half a list, or one that contradicts itself, counts as none")
{
	const std::string sum(64, 'a');
	const std::string head = "together-files 1\nserial 63\nversion 6.3\nprogram together-6.3\nlook https://github.com/a/b/releases/latest/download/newest.txt\npage https://github.com/a/b/releases\n";
	const std::string parts = "part 100 " + sum + " xz https://github.com/a/b/releases/download/c/program.xz The program\n"
			"part 200 " + sum + " gz store 2 4d490102 " + std::string(32, 'b') + " CZTR Ground set\n"
			"part 300 " + sum + " tar.xz https://github.com/a/b/releases/download/c/languages.tar.xz Languages\n";
	const std::string files = "file 1000 " + sum + " 2 content_download/newgrf/ground.tar\n"
			"file 10 " + sum + " 3 lang/6.2/a file.lng\n"
			"file 11 " + sum + " 3 lang/6.2/b.lng\n"
			"run 2000 " + sum + " 1 openttd-together.exe\n";
	const std::string gone = "gone lang/6.1/a.lng\n";

	const auto list = ReadGameFileList(head + parts + "a line of a later version\n" + files + gone + "end\n");
	REQUIRE(list.has_value());
	REQUIRE(list->parts.size() == 3);
	CHECK(list->parts[0].name == "The program");
	CHECK(list->parts[0].kind == PartKind::Xz);
	CHECK_FALSE(list->parts[0].IsFromContentServer());
	CHECK(list->parts[1].IsFromContentServer());
	CHECK(list->parts[1].type == ContentType::NewGRF);
	CHECK(list->parts[1].unique_id == 0x4d490102);
	CHECK(list->parts[1].name == "CZTR Ground set");
	REQUIRE(list->files.size() == 4);
	CHECK(list->files[1].path == "lang/6.2/a file.lng");
	CHECK(list->files[1].part == 2);
	CHECK(list->gone == std::vector<std::string>{"lang/6.1/a.lng"});
	CHECK(list->GetBytes() == 3021);
	CHECK(list->version.serial == 63);
	CHECK(list->FindFile("OpenTTD-Together.exe") == &list->files[3]);
	CHECK(list->FindFile("x") == nullptr);
	CHECK(list->files[3].runs);
	CHECK_FALSE(list->files[0].runs);
	CHECK(list->newest_address == "https://github.com/a/b/releases/latest/download/newest.txt");
	CHECK(list->page_address == "https://github.com/a/b/releases");
	CHECK(list->GetCode().size() == 9);

	CHECK_FALSE(ReadGameFileList(head + parts + files + gone).has_value());                                                      // Cut off before its end.
	CHECK_FALSE(ReadGameFileList("together-files 2\nserial 63\nversion 6.3\nprogram together-6.3\n" + parts + files + "end\n").has_value());                                   // Another form.
	CHECK_FALSE(ReadGameFileList(head + files + parts + "end\n").has_value());                                                   // A file of a part that is not known yet.
	CHECK_FALSE(ReadGameFileList(head + parts + "end\n").has_value());                                                           // No files.
	CHECK_FALSE(ReadGameFileList(head + parts + files + "file 5 " + sum + " 3 Lang/6.2/B.lng\nend\n").has_value());              // The same file twice, for Windows.
	CHECK_FALSE(ReadGameFileList(head + parts + files + "file 5 " + sum + " 4 x\nend\n").has_value());                           // No such part.
	CHECK_FALSE(ReadGameFileList(head + parts + files + "file 5 " + sum + " 1 x\nend\n").has_value());                           // Two files out of one.
	CHECK_FALSE(ReadGameFileList(head + parts + files + "file 5 " + sum + " 3 ../x\nend\n").has_value());                        // Out of the folder.
	CHECK_FALSE(ReadGameFileList(head + parts + files + "gone openttd-together.exe\nend\n").has_value());                       // It cannot go and stay.
	CHECK_FALSE(ReadGameFileList(head + parts + files + "look http://github.com/x\nend\n").has_value());                          // Not safe on the way.
	CHECK_FALSE(ReadGameFileList(head + parts + files + "gone save/world.sav\nend\n").has_value());                             // That belongs to the player.
	CHECK_FALSE(ReadGameFileList(head + "part 5 " + sum + " xz http://github.com/x a\nfile 5 " + sum + " 1 x\nend\n").has_value()); // Not safe on the way.
	CHECK_FALSE(ReadGameFileList(head + "part 5 " + sum + " rar https://github.com/x a\nfile 5 " + sum + " 1 x\nend\n").has_value());
	CHECK_FALSE(ReadGameFileList("together-files 1\n" + parts + files + "end\n").has_value());                                   // Nobody knows which version it is.
	CHECK_FALSE(ReadGameFileList("").has_value());
}

/** Thrown when the power goes. */
struct PowerCut {};

/** A change of files in which the power goes at a chosen step. */
class CutChange : public GameFilesChange {
	int &steps; ///< How many steps there still are.

	void Step() { if (this->steps-- == 0) throw PowerCut{}; }

protected:
	bool Move(const std::filesystem::path &from, const std::filesystem::path &to) override
	{
		this->Step();
		return this->GameFilesChange::Move(from, to);
	}

	bool Remove(const std::filesystem::path &path, bool patient) override
	{
		this->Step();
		/* A folder does not go at once. */
		if (this->steps == 0) {
			std::error_code error;
			for (const auto &entry : std::filesystem::recursive_directory_iterator(path, error)) {
				if (!entry.is_regular_file()) continue;
				std::filesystem::remove(entry.path());
				break;
			}
			this->Step();
		}
		return this->GameFilesChange::Remove(path, patient);
	}

public:
	CutChange(const std::filesystem::path &game, int &steps) : GameFilesChange(game), steps(steps) {}
};

/** A game with a few files, on the disk. */
class SmallGame {
public:
	const std::filesystem::path folder;

	static std::filesystem::path MakeFolder()
	{
		static int number = 0;
		return std::filesystem::temp_directory_path() / fmt::format("game-files-{}-{}", std::random_device{}(), number++);
	}

	SmallGame() : folder(MakeFolder())
	{
		for (std::string_view path : {"changed.grf", "folder/changed.grf", "gone.txt", "same.txt", "save/world.sav", "program"}) this->Put(path, "old");
	}

	~SmallGame() { std::filesystem::remove_all(this->folder); }

	void Put(std::string_view path, std::string_view text) const
	{
		std::filesystem::create_directories((this->folder / path).parent_path());
		std::ofstream(this->folder / path, std::ios::binary) << text;
	}

	/** Get all files with what is in them, in one line. */
	std::string Read() const
	{
		std::map<std::string, std::string> files;
		for (const auto &entry : std::filesystem::recursive_directory_iterator(this->folder)) {
			if (!entry.is_regular_file()) continue;
			std::ifstream file(entry.path(), std::ios::binary);
			files[entry.path().lexically_relative(this->folder).generic_string()] = std::string{std::istreambuf_iterator<char>(file), {}};
		}
		std::string text;
		for (const auto &[path, content] : files) text += fmt::format("{}={} ", path, content);
		return text;
	}

	static constexpr std::string_view OLD = "changed.grf=old folder/changed.grf=old gone.txt=old program=old same.txt=old save/world.sav=old ";
	static constexpr std::string_view NEW = "changed.grf=new folder/changed.grf=new folder/fresh.grf=new program=new same.txt=old save/world.sav=old ";
};

/** The new version is fetched, and the program is started until it runs. Whether it does is up to the test. */
static void PlayChange(CutChange &change, const SmallGame &game, bool works)
{
	static const std::string FRESH[] = {"changed.grf", "folder/changed.grf", "folder/fresh.grf", "program"};
	static const std::string GONE[] = {"gone.txt"};
	for (int starts = 0; starts < 8; starts++) {
		if (change.HandleStart()) continue;
		std::ifstream file(game.folder / "program");
		std::string program;
		file >> program;
		REQUIRE((program == "old" || program == "new")); // There is always one that can start.
		if (program == "new") {
			if (!works) continue; // It ends before it gets anywhere.
			change.Confirm();
			return;
		}
		if (starts > 0) return; // The old one runs again.

		/* The checks stand apart from the work: the test program would take a power cut for a fault. */
		const bool begun = change.Begin();
		REQUIRE(begun);
		for (const std::string &path : FRESH) game.Put(fmt::format("{}/{}", NEW_FILES_FOLDER, path), "new");
		const bool decided = change.Decide(FRESH, GONE);
		REQUIRE(decided);
	}
	FAIL("It never comes to an end");
}

TEST_CASE("Game files - whenever the power goes, the game is whole afterwards")
{
	const bool works = GENERATE(true, false);
	const bool second_cut = GENERATE(true, false);
	int cases = 0;
	for (int first = 0;; first++) {
		bool was_cut = false;
		for (int second = 0; second < (second_cut ? 14 : 1); second++) {
			SmallGame game;
			int steps = first;
			was_cut = false;
			try {
				CutChange change(game.folder, steps);
				PlayChange(change, game, works);
			} catch (const PowerCut &) {
				was_cut = true;
			}
			if (was_cut && second_cut) {
				steps = second;
				try {
					CutChange change(game.folder, steps);
					PlayChange(change, game, works);
				} catch (const PowerCut &) {}
			}
			/* The next days: the player starts it until it stays, now without a cut. */
			steps = INT_MAX;
			CutChange change(game.folder, steps);
			for (int i = 0; i < 3; i++) PlayChange(change, game, works);
			INFO("cut at " << first << " and " << second);
			CHECK(game.Read() == (works ? SmallGame::NEW : SmallGame::OLD));
			CHECK(change.GetState() == GameFilesChange::State::None);
			cases++;
			if (!was_cut) break;
		}
		if (!was_cut) break;
	}
	CHECK(cases > (second_cut ? 250 : 20));
}

TEST_CASE("Game files - a program that still runs is left where it is, and goes later")
{
	static const std::string FRESH[] = {"changed.grf", "folder/changed.grf", "folder/fresh.grf", "program"};
	static const std::string GONE[] = {"gone.txt"};
	class RunningProgram : public GameFilesChange {
	public:
		std::filesystem::path held{}; ///< What cannot be removed.
		using GameFilesChange::GameFilesChange;
	protected:
		bool Remove(const std::filesystem::path &path, bool patient) override
		{
			if (!this->held.empty() && this->held.native().starts_with(path.native())) {
				CHECK_FALSE(patient); // Nobody waits for it.
				return false;
			}
			return this->GameFilesChange::Remove(path, patient);
		}
	};
	const bool back = GENERATE(true, false);
	SmallGame game;
	RunningProgram change(game.folder);
	REQUIRE(change.Begin());
	for (const std::string &path : FRESH) game.Put(fmt::format("{}/{}", NEW_FILES_FOLDER, path), "new");
	REQUIRE(change.Decide(FRESH, GONE));
	REQUIRE(change.HandleStart());
	REQUIRE_FALSE(change.HandleStart());
	REQUIRE(change.GetState() == GameFilesChange::State::Tried);
	/* Put back by the new program, or removed by it while the old one is still about to end. */
	change.held = game.folder / (back ? "update/new/program" : "update/old/program");
	CHECK((back ? change.HandleStart() : change.Confirm()));
	CHECK(change.GetState() == (back ? GameFilesChange::State::None : GameFilesChange::State::Done));
	CHECK(std::filesystem::exists(change.held));
	change.held.clear();
	change.TidyUp();
	CHECK(change.GetState() == GameFilesChange::State::None);
	CHECK_FALSE(std::filesystem::exists(game.folder / "update/new"));
	CHECK_FALSE(std::filesystem::exists(game.folder / "update/old"));
	if (back) {
		std::filesystem::remove_all(game.folder / "update");
		CHECK(game.Read() == SmallGame::OLD);
	}
}

TEST_CASE("Game files - a change goes back as a whole when one file cannot be moved")
{
	/** A change in which one move does not work. */
	class HeldChange : public GameFilesChange {
		int moves = 0; ///< How many there were.
		int held;      ///< Which one does not work.
	protected:
		bool Move(const std::filesystem::path &from, const std::filesystem::path &to) override
		{
			return this->moves++ != this->held && this->GameFilesChange::Move(from, to);
		}
	public:
		HeldChange(const std::filesystem::path &game, int held) : GameFilesChange(game), held(held) {}
	};

	static const std::string FRESH[] = {"changed.grf", "folder/changed.grf", "folder/fresh.grf", "program"};
	static const std::string GONE[] = {"gone.txt"};
	for (int held = 0; held < 9; held++) {
		SmallGame game;
		GameFilesChange change(game.folder);
		REQUIRE(change.Begin());
		for (const std::string &path : FRESH) game.Put(fmt::format("{}/{}", NEW_FILES_FOLDER, path), "new");
		REQUIRE(change.Decide(FRESH, GONE));

		HeldChange unlucky(game.folder, held);
		INFO("move " << held);
		CHECK_FALSE(unlucky.HandleStart());
		CHECK(change.GetState() == GameFilesChange::State::None);
		REQUIRE(change.Begin()); // What is left of it does no harm.
		std::filesystem::remove_all(game.folder / "update");
		CHECK(game.Read() == SmallGame::OLD);
	}
}

TEST_CASE("Game files - the files are changed only when no other copy of the program runs")
{
	SmallGame game;
	GameFilesInUse one, two, updater;
	CHECK(one.Hold(game.folder, false));
	CHECK(two.Hold(game.folder, false));
	CHECK_FALSE(updater.Hold(game.folder, true));
	CHECK(updater.IsBusy());
	one.Release();
	CHECK_FALSE(updater.Hold(game.folder, true, std::chrono::milliseconds(120)));
	two.Release();
	CHECK(updater.Hold(game.folder, true));
	CHECK_FALSE(one.Hold(game.folder, false));
	updater.Release();
	CHECK(one.Hold(game.folder, false));
	CHECK_FALSE(one.IsBusy());
	CHECK_FALSE(one.Hold(game.folder / "no such folder", false));
	CHECK_FALSE(one.IsBusy()); // That is not the fault of another copy.

	/* Who runs and who fetches are two things. */
	std::filesystem::create_directories(game.folder / UPDATE_FOLDER);
	GameFilesInUse fetching{FETCHING_LOCK}, other{FETCHING_LOCK};
	CHECK(one.Hold(game.folder, false));
	CHECK(fetching.Hold(game.folder, true));
	CHECK_FALSE(other.Hold(game.folder, true));
	CHECK(other.IsBusy());
	CHECK(two.Hold(game.folder, false));
	fetching.Release();
	CHECK(other.Hold(game.folder, true));
}

TEST_CASE("Game files - a new program that cannot be started gives the place back, also when that is cut off")
{
	static const std::string FRESH[] = {"changed.grf", "folder/changed.grf", "folder/fresh.grf", "program"};
	static const std::string GONE[] = {"gone.txt"};
	for (int cut = 0; cut < 20; cut++) {
		SmallGame game;
		GameFilesChange change(game.folder);
		REQUIRE(change.Begin());
		for (const std::string &path : FRESH) game.Put(fmt::format("{}/{}", NEW_FILES_FOLDER, path), "new");
		REQUIRE(change.Decide(FRESH, GONE));
		REQUIRE(change.HandleStart());

		/* The old program still runs, and takes everything back. */
		int steps = cut;
		try {
			CutChange old(game.folder, steps);
			old.Try();
			old.TakeBack();
		} catch (const PowerCut &) {}
		for (int starts = 0; starts < 4 && change.GetState() != GameFilesChange::State::None; starts++) change.HandleStart();
		INFO("cut at " << cut);
		CHECK(change.GetState() == GameFilesChange::State::None);
		std::filesystem::remove_all(game.folder / "update");
		CHECK(game.Read() == SmallGame::OLD);
	}
}

/** Write a tar as the tools of a release make it. */
static std::string MakeTar(const std::vector<std::pair<std::string, std::string>> &files)
{
	std::string tar;
	auto add = [&](std::string_view name, char type, std::string_view content) {
		std::string header(512, '\0');
		header.replace(0, std::min<size_t>(name.size(), 100), name.substr(0, 100));
		const std::string size = fmt::format("{:011o}", content.size());
		header.replace(124, size.size(), size);
		header[156] = type;
		header.replace(257, 5, "ustar");
		tar += header;
		tar += content;
		tar.resize((tar.size() + 511) / 512 * 512);
	};
	for (const auto &[name, content] : files) {
		if (name.size() > 100) add("././@LongLink", 'L', name + '\0');
		if (name.ends_with('/')) add(name, '5', ""); else add(name, '0', content);
	}
	tar.resize(tar.size() + 1024);
	return tar;
}

TEST_CASE("Game files - files come out of a tar whole, or not at all")
{
	const SmallGame game;
	const std::string long_name = "docs/" + std::string(120, 'n') + ".txt";
	const std::string large(300000, 'x');
	const auto make = [](std::string path, std::string_view content) { return GameFile{std::move(path), content.size(), GetChecksum(content), 0}; };
	std::vector<GameFile> files = {make("lang/a.lng", "aaa"), make(long_name, "long"), make("empty.txt", ""), make("large.grf", large)};
	std::vector<const GameFile *> wanted;
	for (const GameFile &file : files) wanted.push_back(&file);
	const PlaceOfFile place = [&](const GameFile &file) { return game.folder / "out" / file.path; };
	std::atomic<bool> stop = false;
	const auto unpack = [&](PartKind kind, const std::string &tar) {
		std::filesystem::remove_all(game.folder / "out");
		game.Put("x.tar", tar);
		/* Unpacked bytes stand for themselves here: the libraries that unpack have tests of their own. */
		return UnpackGameFiles(kind, game.folder / "x.tar", wanted, place, stop);
	};
	const std::string tar = MakeTar({{"lang/", ""}, {"lang/a.lng", "aaa"}, {"nobody wants this", "?"}, {long_name, "long"}, {"empty.txt", ""}, {"large.grf", large}});

	/* The program for tests has the tools of its computer beside it, so it can pack by itself. */
	game.Put("x", tar);
	REQUIRE(system(fmt::format("cd '{}' && xz -k x && gzip -k x && head -c 200 x.xz > short.xz && cat x.xz same.txt > more.xz", game.folder.string()).c_str()) == 0);
	const auto unpack_file = [&](PartKind kind, std::string_view name) {
		std::filesystem::remove_all(game.folder / "out");
		return UnpackGameFiles(kind, game.folder / name, wanted, place, stop);
	};
	CHECK(unpack_file(PartKind::TarXz, "x.xz"));
	CHECK(std::filesystem::file_size(game.folder / "out/large.grf") == large.size());
	CHECK(std::filesystem::exists(game.folder / "out" / long_name));
	CHECK(std::filesystem::exists(game.folder / "out/empty.txt"));
	CHECK_FALSE(std::filesystem::exists(game.folder / "out/nobody wants this"));
	CHECK_FALSE(unpack_file(PartKind::TarXz, "short.xz"));
	CHECK_FALSE(unpack_file(PartKind::TarXz, "more.xz"));
	CHECK_FALSE(unpack_file(PartKind::TarXz, "x.gz"));
	CHECK_FALSE(unpack_file(PartKind::TarXz, "no such file"));
	CHECK_FALSE(unpack(PartKind::Xz, tar));

	/* Another content, a file too few, and an end in the middle. */
	files[0].checksum = GetChecksum("aab");
	CHECK_FALSE(unpack_file(PartKind::TarXz, "x.xz"));
	files[0].checksum = GetChecksum("aaa");
	files[0].path = "lang/b.lng";
	CHECK_FALSE(unpack_file(PartKind::TarXz, "x.xz"));

	/* In what the content server has, everything lies in a folder with a name of its own. */
	files = {make("content_download/baseset/music/readme.txt", "r"), make("content_download/baseset/music/sub/x.mid", "m")};
	wanted = {&files[0], &files[1]};
	game.Put("music", MakeTar({{"Music-1.0/readme.txt", "r"}, {"Music-1.0/sub/x.mid", "m"}}));
	REQUIRE(system(fmt::format("cd '{}' && gzip -k music && cat music.gz music.gz > twice.gz", game.folder.string()).c_str()) == 0);
	CHECK(unpack_file(PartKind::TarGz, "music.gz"));
	CHECK(std::filesystem::exists(game.folder / "out/content_download/baseset/music/sub/x.mid"));

	/* One file alone. */
	files = {make("content_download/newgrf/x.tar", tar)};
	wanted = {&files[0]};
	CHECK(unpack_file(PartKind::Gz, "x.gz"));
	CHECK(unpack_file(PartKind::Xz, "x.xz"));
	CHECK(unpack_file(PartKind::File, "x"));
	CHECK_FALSE(unpack_file(PartKind::File, "x.gz"));
	stop = true;
	CHECK_FALSE(unpack_file(PartKind::File, "x"));
}

TEST_CASE("Game files - a program that is unpacked may be started")
{
	const SmallGame game;
	const std::vector<GameFile> files = {{"program", 3, GetChecksum("run"), 0, true}, {"text", 4, GetChecksum("read"), 0, false}};
	const std::vector<const GameFile *> wanted = {&files[0], &files[1]};
	game.Put("x", MakeTar({{"program", "run"}, {"text", "read"}}));
	REQUIRE(system(fmt::format("cd '{}' && xz x", game.folder.string()).c_str()) == 0);
	const std::atomic<bool> stop = false;
	REQUIRE(UnpackGameFiles(PartKind::TarXz, game.folder / "x.xz", wanted, [&](const GameFile &file) { return game.folder / "out" / file.path; }, stop));
	const auto may_run = [&](std::string_view name) { return (std::filesystem::status(game.folder / "out" / name).permissions() & std::filesystem::perms::owner_exec) != std::filesystem::perms::none; };
	CHECK(may_run("program"));
	CHECK_FALSE(may_run("text"));
}

/** An internet that does what a test wants. */
class FakeNetwork : public PartNetwork {
public:
	/** What is asked for. */
	struct Request {
		std::string address;                    ///< The address.
		std::shared_ptr<HTTPCallback> callback; ///< Who waits for it.
		uint64_t from;                          ///< Where to begin.
	};

	std::map<std::string, std::string> files{};      ///< What there is, under its address.
	std::function<bool(const Request &)> obstacle{}; ///< Handles a request in another way, and says whether it did.
	std::vector<std::string> log{};                  ///< All requests.
	std::vector<Request> requests{};                 ///< Those that wait.
	std::chrono::steady_clock::time_point now{std::chrono::hours(1)}; ///< The time.
	uint64_t room = UINT64_MAX;                      ///< The room on the disk.
	bool content_server = true;                      ///< Whether the content server answers.

	void Connect(const std::string &address, std::shared_ptr<HTTPCallback> callback, uint64_t from) override
	{
		this->log.push_back(fmt::format("{}@{}", address, from));
		this->requests.push_back({address, std::move(callback), from});
	}

	void FindAddresses(const std::vector<const FilePart *> &parts, std::function<void(std::vector<std::string>)> answer) override
	{
		this->log.push_back(fmt::format("find {}", parts.size()));
		std::vector<std::string> addresses;
		if (this->content_server) {
			for (const FilePart *part : parts) addresses.push_back(part->unique_id == 0xdead ? "" : fmt::format("https://store/{:x}", part->unique_id));
		}
		answer(addresses);
	}

	std::chrono::steady_clock::time_point GetTime() const override { return this->now; }
	uint64_t GetRoom(const std::filesystem::path &) const override { return this->room; }

	static void Send(HTTPCallback &callback, std::string_view data)
	{
		UniqueBuffer<char> buffer(data.size());
		std::copy(data.begin(), data.end(), buffer.get());
		callback.OnReceiveData(std::move(buffer));
	}

	void Loop() override
	{
		for (const Request &r : std::exchange(this->requests, {})) {
			if (r.callback->IsCancelled() || (this->obstacle && this->obstacle(r))) continue;
			const auto it = this->files.find(r.address);
			if (it == this->files.end()) { r.callback->OnFailure(); continue; }
			for (size_t at = r.from; at < it->second.size(); at += 1000) Send(*r.callback, std::string_view{it->second}.substr(at, 1000));
			r.callback->OnReceiveData({});
		}
		this->now += std::chrono::milliseconds(200);
	}
};

/** A list of files that is fetched from a #FakeNetwork. */
struct FakeRelease {
	SmallGame game{};
	FakeNetwork network{};
	GameFileList list{};
	std::vector<uint32_t> wanted{};

	void Add(std::string_view name, std::string address, const std::string &content, uint32_t unique_id = 0)
	{
		FilePart part;
		part.name = name;
		part.bytes = content.size();
		part.checksum = GetChecksum(content);
		if (unique_id == 0) part.address = address; else part.type = ContentType::NewGRF;
		part.unique_id = unique_id;
		this->wanted.push_back(static_cast<uint32_t>(this->list.files.size()));
		this->list.files.push_back({fmt::format("data/{}", name), content.size(), part.checksum, static_cast<uint32_t>(this->list.parts.size())});
		this->list.parts.push_back(std::move(part));
		this->network.files[address] = content;
	}

	FakeRelease()
	{
		std::filesystem::remove_all(this->game.folder);
		std::filesystem::create_directories(this->game.folder);
		this->network.files["https://github.com/robots.txt"] = "x";
		this->network.files["https://www.openttd.org/"] = "x";
		this->Add("base", "https://ours/base", std::string(50000, 'b'));
		this->Add("one", "https://store/1", std::string(30000, '1'), 1);
		this->Add("two", "https://store/2", std::string(20000, '2'), 2);
	}

	/** Let it work until it stops by itself. */
	static GameFilesFetcher::State Run(GameFilesFetcher &fetcher)
	{
		for (int i = 0; i < 2000 && fetcher.GetState() == GameFilesFetcher::State::Fetching; i++) {
			fetcher.Loop();
			std::this_thread::sleep_for(std::chrono::microseconds(200)); // Its thread has something to do as well.
		}
		return fetcher.GetState();
	}

	/** Let it work on until a file is there, which it does also while it waits for a server. */
	bool Comes(GameFilesFetcher &fetcher, std::string_view file) const
	{
		for (int i = 0; i < 2000 && !std::filesystem::exists(this->game.folder / file); i++) {
			fetcher.Loop();
			std::this_thread::sleep_for(std::chrono::microseconds(200));
		}
		return std::filesystem::exists(this->game.folder / file);
	}

	size_t Count(std::string_view text) const { return std::ranges::count_if(this->network.log, [&](const std::string &line) { return line.starts_with(text); }); }
	std::string Read() const { return this->game.Read(); }
	bool IsWhole() const { return this->Read() == this->Expect(); } // Compared here, because they are long.
	std::string Expect() const
	{
		return fmt::format("data/base={} data/one={} data/two={} ", std::string(50000, 'b'), std::string(30000, '1'), std::string(20000, '2'));
	}
};

TEST_CASE("Game files - everything is fetched and goes to its place")
{
	const bool into_place = GENERATE(true, false);
	FakeRelease release;
	GameFilesFetcher fetcher(release.network, release.game.folder, release.list, release.wanted, into_place);
	CHECK(fetcher.GetTotal() == 100000);
	CHECK(fetcher.GetCount() == 3);
	CHECK(FakeRelease::Run(fetcher) == GameFilesFetcher::State::Finished);
	CHECK(fetcher.GetDone() == 100000);
	CHECK(release.Count("find") == 1);
	if (into_place) {
		CHECK(release.IsWhole()); // And nothing else is left.
	} else {
		CHECK(std::filesystem::file_size(release.game.folder / "update/new/data/two") == 20000);
		CHECK_FALSE(std::filesystem::exists(release.game.folder / "data"));
	}
}

TEST_CASE("Game files - a connection that breaks goes on where it was, also after the program was closed")
{
	FakeRelease release;
	uint breaks = 0;
	release.network.obstacle = [&](const FakeNetwork::Request &r) {
		if (r.address != "https://ours/base" || breaks++ >= 4) return false;
		FakeNetwork::Send(*r.callback, std::string(7000, 'b'));
		r.callback->OnFailure();
		return true;
	};
	{
		GameFilesFetcher fetcher(release.network, release.game.folder, release.list, release.wanted, true);
		for (int i = 0; i < 5; i++) fetcher.Loop();
		fetcher.Pause();
		CHECK(fetcher.GetState() == GameFilesFetcher::State::Paused);
		const size_t requests = release.network.log.size();
		for (int i = 0; i < 5; i++) fetcher.Loop();
		CHECK(release.network.log.size() == requests); // A pause is a pause.
	}
	GameFilesFetcher fetcher(release.network, release.game.folder, release.list, release.wanted, true);
	CHECK(fetcher.GetDone() >= 14000);
	CHECK(FakeRelease::Run(fetcher) == GameFilesFetcher::State::Finished);
	CHECK(release.Count("https://ours/base@0") == 1);
	CHECK(release.Count("https://ours/base@28000") >= 1);
	CHECK(release.IsWhole());
}

TEST_CASE("Game files - what comes wrong is fetched anew, and in the end the player is asked")
{
	const uint wrong_times = GENERATE(1u, 100u);
	const bool too_long = GENERATE(true, false);
	FakeRelease release;
	uint times = 0;
	release.network.obstacle = [&](const FakeNetwork::Request &r) {
		if (r.address != "https://store/1" || times++ >= wrong_times) return false;
		FakeNetwork::Send(*r.callback, std::string(too_long ? 30001 : 30000, 'x'));
		r.callback->OnReceiveData({});
		return true;
	};
	GameFilesFetcher fetcher(release.network, release.game.folder, release.list, release.wanted, true);
	if (wrong_times == 1) {
		CHECK(FakeRelease::Run(fetcher) == GameFilesFetcher::State::Finished);
		CHECK(release.IsWhole());
	} else {
		CHECK(FakeRelease::Run(fetcher) == GameFilesFetcher::State::Missing);
		CHECK(times == 3);
		CHECK(fetcher.GetMissingNames() == std::vector<std::string_view>{"one"});
		CHECK(fetcher.GetMissingBytes() == 30000);
		CHECK(std::filesystem::exists(release.game.folder / "data/two")); // The others are here.
		release.network.obstacle = {};
		fetcher.GoOn();
		CHECK(FakeRelease::Run(fetcher) == GameFilesFetcher::State::Finished);
		CHECK(release.IsWhole());
	}
}

TEST_CASE("Game files - without the internet it waits and goes on by itself, and loses nothing")
{
	FakeRelease release;
	bool away = false;
	bool cut = false;
	release.network.obstacle = [&](const FakeNetwork::Request &r) {
		if (!away && !cut && r.address == "https://store/1") {
			FakeNetwork::Send(*r.callback, std::string(12000, '1'));
			cut = away = true;
			release.network.content_server = false;
		}
		if (away) r.callback->OnFailure();
		return away;
	};
	GameFilesFetcher fetcher(release.network, release.game.folder, release.list, release.wanted, true);
	CHECK(FakeRelease::Run(fetcher) == GameFilesFetcher::State::Offline);
	CHECK(fetcher.GetTimeToNextTry() == std::chrono::seconds(15));
	const auto pass = [&](std::chrono::seconds time) { release.network.now += time; fetcher.Loop(); return FakeRelease::Run(fetcher); };
	CHECK(pass(std::chrono::seconds(5)) == GameFilesFetcher::State::Offline);
	CHECK(pass(std::chrono::seconds(15)) == GameFilesFetcher::State::Offline);
	CHECK(fetcher.GetTimeToNextTry() == std::chrono::seconds(30));
	CHECK(pass(std::chrono::seconds(31)) == GameFilesFetcher::State::Offline);
	for (int i = 0; i < 5; i++) CHECK(pass(std::chrono::seconds(61)) == GameFilesFetcher::State::Offline);
	CHECK(fetcher.GetTimeToNextTry() == std::chrono::seconds(60));
	away = false;
	release.network.content_server = true;
	CHECK(pass(std::chrono::seconds(61)) == GameFilesFetcher::State::Finished);
	CHECK(release.Count("https://store/1@12000") > 0);
	CHECK(release.network.log.back() == "https://store/2@0");
	CHECK(release.IsWhole());
}

TEST_CASE("Game files - without the internet it says so after the first thing that does not come")
{
	FakeRelease release;
	release.network.obstacle = [](const FakeNetwork::Request &r) { r.callback->OnFailure(); return true; };
	release.network.content_server = false;
	GameFilesFetcher fetcher(release.network, release.game.folder, release.list, release.wanted, true);
	CHECK(FakeRelease::Run(fetcher) == GameFilesFetcher::State::Offline);
	CHECK(release.network.log.size() == 3); // One part, and one question to each server.
	CHECK_FALSE(fetcher.GetSkippedName().has_value());
}

TEST_CASE("Game files - while one server is away, what the other one has is fetched")
{
	FakeRelease release;
	release.network.obstacle = [](const FakeNetwork::Request &r) {
		if (!r.address.starts_with("https://ours/") && !r.address.starts_with("https://github.com/")) return false;
		r.callback->OnFailure();
		return true;
	};
	GameFilesFetcher fetcher(release.network, release.game.folder, release.list, release.wanted, true);
	CHECK(FakeRelease::Run(fetcher) == GameFilesFetcher::State::NoAnswer);
	CHECK(fetcher.GetSilentServer() == PartServer::GitHub);
	CHECK(release.Count("https://ours/base@0") == 1);
	CHECK(release.Comes(fetcher, "data/one"));
	CHECK(release.Comes(fetcher, "data/two"));

	/* It is there again. */
	release.network.obstacle = nullptr;
	release.network.now += std::chrono::seconds(20);
	fetcher.Loop();
	CHECK(FakeRelease::Run(fetcher) == GameFilesFetcher::State::Finished);
	CHECK(release.IsWhole());
}

TEST_CASE("Game files - it says which of the two servers does not answer")
{
	FakeRelease release;
	release.network.content_server = false;
	release.network.files.erase("https://www.openttd.org/");
	GameFilesFetcher fetcher(release.network, release.game.folder, release.list, release.wanted, true);
	CHECK(FakeRelease::Run(fetcher) == GameFilesFetcher::State::NoAnswer);
	CHECK(fetcher.GetSilentServer() == PartServer::Content);
	CHECK(fetcher.GetMissingBytes() == 50000);
	CHECK(release.Comes(fetcher, "data/base"));
	CHECK(fetcher.GetState() == GameFilesFetcher::State::NoAnswer);

	/* It gives one of its parts no more, and what shows that it is there does not come either. It is not asked for the same part again and again. */
	release.network.content_server = true;
	release.network.files.erase("https://store/1");
	for (int i = 0; i < 2; i++) {
		release.network.now += std::chrono::seconds(61);
		fetcher.Loop();
		CHECK(FakeRelease::Run(fetcher) == GameFilesFetcher::State::NoAnswer);
	}
	CHECK(release.Comes(fetcher, "data/two"));
	CHECK(fetcher.GetMissingBytes() == 30000);

	/* The server is there again, but has one of its parts no more. */
	release.network.files["https://www.openttd.org/"] = "x";
	release.network.now += std::chrono::seconds(61);
	fetcher.Loop();
	CHECK(FakeRelease::Run(fetcher) == GameFilesFetcher::State::Missing);
	CHECK(fetcher.GetMissingNames() == std::vector<std::string_view>{"one"});
	CHECK(std::filesystem::exists(release.game.folder / "data/two"));
}

TEST_CASE("Game files - what has come is not fetched again when it cannot be put in its place")
{
	FakeRelease release;
	release.game.Put("data", "somebody has put a file where a folder has to be");
	GameFilesFetcher fetcher(release.network, release.game.folder, release.list, release.wanted, true);
	CHECK(FakeRelease::Run(fetcher) == GameFilesFetcher::State::NotWritten);
	std::filesystem::remove(release.game.folder / "data");
	fetcher.GoOn();
	CHECK(FakeRelease::Run(fetcher) == GameFilesFetcher::State::Finished);
	CHECK(release.IsWhole());
	for (std::string_view address : {"https://ours/base", "https://store/1", "https://store/2"}) CHECK(release.Count(address) == 1);
}

TEST_CASE("Game files - a server that cannot begin in the middle is asked from the front in the end")
{
	FakeRelease release;
	uint asked = 0;
	release.network.obstacle = [&](const FakeNetwork::Request &r) {
		if (r.address != "https://ours/base") return false;
		if (asked++ == 0) FakeNetwork::Send(*r.callback, std::string(7000, 'b')); else if (r.from == 0) return false;
		r.callback->OnFailure();
		return true;
	};
	GameFilesFetcher fetcher(release.network, release.game.folder, release.list, release.wanted, true);
	CHECK(FakeRelease::Run(fetcher) == GameFilesFetcher::State::Finished);
	CHECK(release.IsWhole());
}

TEST_CASE("Game files - it asks for room on the disk before it fetches")
{
	FakeRelease release;
	release.network.room = 200 * 1000 * 1000 + 60000; // The base needs its own size twice for a moment.
	GameFilesFetcher fetcher(release.network, release.game.folder, release.list, release.wanted, true);
	CHECK(FakeRelease::Run(fetcher) == GameFilesFetcher::State::DiskFull);
	CHECK(fetcher.GetMissingRoom() == 90000); // All three files, the largest part, and what stays free.
	CHECK(release.network.log.empty());
	release.network.room += fetcher.GetMissingRoom();
	fetcher.GoOn();
	CHECK(FakeRelease::Run(fetcher) == GameFilesFetcher::State::Finished);
	CHECK(release.IsWhole());
}

TEST_CASE("Game files - the content server may pack its files anew, ours stay as they are")
{
	FakeRelease release;
	const std::string packed_anew(31000, '1'); // One part more than the list says, but what comes out of it is right.
	FilePart &part = release.list.parts[1];
	const std::string content = release.network.files["https://store/1"];
	release.network.files["https://store/1"] = packed_anew;
	release.list.files[1].bytes = packed_anew.size();
	release.list.files[1].checksum = GetChecksum(packed_anew);
	CHECK(part.checksum != GetChecksum(packed_anew));
	{
		GameFilesFetcher fetcher(release.network, release.game.folder, release.list, release.wanted, false);
		CHECK(FakeRelease::Run(fetcher) == GameFilesFetcher::State::Finished);
		CHECK(fetcher.GetDone() == fetcher.GetTotal());
	}

	/* Something else in it counts as not come. */
	std::filesystem::remove_all(release.game.folder / "update");
	release.network.files["https://store/1"] = content;
	GameFilesFetcher fetcher(release.network, release.game.folder, release.list, release.wanted, false);
	CHECK(FakeRelease::Run(fetcher) == GameFilesFetcher::State::Missing);
	CHECK(fetcher.GetMissingNames() == std::vector<std::string_view>{"one"});
}

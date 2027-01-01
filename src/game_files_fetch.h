/*
 * This file is part of OpenTTD.
 * OpenTTD is free software; you can redistribute it and/or modify it under the terms of the GNU General Public License as published by the Free Software Foundation, version 2.
 * OpenTTD is distributed in the hope that it will be useful, but WITHOUT ANY WARRANTY; without even the implied warranty of MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.
 * See the GNU General Public License for more details. You should have received a copy of the GNU General Public License along with OpenTTD. If not, see <https://www.gnu.org/licenses/old-licenses/gpl-2.0>.
 */

/** @file game_files_fetch.h Fetches parts of the game from the internet, one after the other, and goes on where it stopped. */

#ifndef GAME_FILES_FETCH_H
#define GAME_FILES_FETCH_H

#include "game_files.h"
#include "network/core/http.h"

#include <chrono>
#include <deque>
#include <filesystem>
#include <functional>
#include <thread>

/** Who has a part. */
enum class PartServer : uint8_t {
	GitHub,  ///< GitHub: our own files, and the base graphics of the OpenTTD team.
	Content, ///< The content server of OpenTTD.
	End,     ///< End marker.
};

/** The way to the internet. A test puts something else in its place. */
class PartNetwork {
public:
	virtual ~PartNetwork() = default;

	/**
	 * Ask for something.
	 * @param address Its address.
	 * @param callback Gets what comes.
	 * @param from The first byte that is wanted.
	 */
	virtual void Connect(const std::string &address, std::shared_ptr<HTTPCallback> callback, uint64_t from) = 0;

	/**
	 * Ask the content server of OpenTTD where it has something. The answer comes later, or never.
	 * @param parts The parts.
	 * @param answer Is called with the addresses, one for each part and empty for one that it does not have, or with none at all when it does not answer.
	 */
	virtual void FindAddresses(const std::vector<const FilePart *> &parts, std::function<void(std::vector<std::string>)> answer) = 0;

	/** Get the time. */
	virtual std::chrono::steady_clock::time_point GetTime() const { return std::chrono::steady_clock::now(); }

	/**
	 * Get how much room is on the disk.
	 * @param folder A folder on it.
	 * @return The room in bytes.
	 */
	virtual uint64_t GetRoom(const std::filesystem::path &folder) const;

	/** Is called again and again while something is fetched. */
	virtual void Loop() {}
};

std::unique_ptr<PartNetwork> MakePartNetwork();

/** Fetches parts of the game and takes the wanted files out of them. */
class GameFilesFetcher {
public:
	/** What it does. */
	enum class State : uint8_t {
		Fetching,  ///< It fetches.
		Paused,    ///< The player has stopped it for a while.
		Offline,   ///< Nobody answers. It tries again by itself.
		NoAnswer,  ///< One of the two servers does not answer, and everything else is here. It tries again by itself.
		DiskFull,  ///< There is no room on the disk.
		NotWritten, ///< Something could not be written, although there is room.
		Missing,   ///< It has tried everything, and some parts did not come.
		Finished,  ///< All wanted files are here.
	};

	GameFilesFetcher(PartNetwork &network, std::filesystem::path game, const GameFileList &list, std::span<const uint32_t> wanted, bool into_place);
	~GameFilesFetcher();

	void Loop();
	void Pause();
	void GoOn();

	State GetState() const { return this->state; }
	uint64_t GetTotal() const { return this->total; }
	uint64_t GetDone() const;
	std::string_view GetPresentName() const;
	size_t GetPresentNumber() const;
	size_t GetCount() const { return this->work.size(); }
	std::optional<std::string_view> GetSkippedName() const;
	std::vector<std::string_view> GetMissingNames() const;
	std::optional<std::chrono::seconds> GetTimeLeft() const;
	std::chrono::seconds GetTimeToNextTry() const;
	PartServer GetSilentServer() const { return this->silent_server; }
	uint64_t GetMissingRoom() const { return this->missing_room; }
	uint64_t GetMissingBytes() const;
	uint GetRounds() const { return this->rounds; }

private:
	/** How far a part is. */
	enum class Step : uint8_t {
		Waiting,   ///< It is still to be fetched.
		Fetching,  ///< It comes now.
		Fetched,   ///< It is here and right.
		Unpacking, ///< Its files are being taken out.
		Ready,     ///< Its files are here.
	};

	/** What became of the files of a part. */
	enum class Unpacked : uint8_t {
		Working,    ///< They are being taken out of it.
		Right,      ///< All of them are there.
		Wrong,      ///< Something in it is not what it should be.
		NotWritten, ///< They could not be written, or not be put in their places.
	};

	/** One part to be fetched. */
	struct Work {
		const FilePart *part;                 ///< The part.
		std::vector<const GameFile *> files;  ///< The files of it that are wanted.
		std::string address;                  ///< Where it is.
		Step step = Step::Waiting;            ///< How far it is.
		uint64_t here = 0;                    ///< How much of it is here.
		std::pair<uint64_t, FileChecksummer> sum{}; ///< The checksum of so many bytes of it, so that they need not be read again when it goes on.
		bool compared = false;                ///< Whether it came since the program has started, and was compared as it came.
		uint tries = 0;                       ///< How often it did not come, or came wrong.
		uint silences = 0;                    ///< How often nothing came at all. Among those that were tried equally often, the one with the fewest is next.
		uint breaks = 0;                      ///< How often the connection broke in the middle of it.

		PartServer GetServer() const { return this->part->IsFromContentServer() ? PartServer::Content : PartServer::GitHub; }
	};

	class Download;
	class Probe;

	PartNetwork &network;                ///< The way to the internet.
	const std::filesystem::path game;    ///< The folder of the game.
	const GameFileList list;             ///< All files of the version.
	const bool into_place;               ///< Whether the files go to their places at once, because there is nothing yet. Otherwise they wait in update/new.

	std::vector<Work> work{};            ///< All parts that are needed, in the order of the list.
	uint64_t total = 0;                  ///< Their size.
	State state = State::Fetching;       ///< What it does.
	std::shared_ptr<Download> download{}; ///< What comes now.
	size_t present = 0;                  ///< The part that is fetched, or was fetched last.
	std::array<bool, to_underlying(PartServer::End)> silent{}; ///< Which servers did not answer when they were asked last. Nothing more is asked of them until it is known whether they are there.
	std::optional<size_t> silent_part{}; ///< The part that did not come when a server was silent, if it is known.
	PartServer silent_server = PartServer::GitHub; ///< The one that does not, for #State::NoAnswer.
	uint find_tries = 0;                 ///< How often in a row the content server was there, but did not say where it has its parts.
	std::shared_ptr<bool> finding{};     ///< There while the content server is being asked for addresses. It is false when nobody waits for the answer any more.
	std::array<std::shared_ptr<Probe>, to_underlying(PartServer::End)> probes{}; ///< There while it is tried whether the servers are there at all.
	uint rounds = 0;                     ///< How often it has waited because nobody answers.
	std::chrono::steady_clock::time_point next_try{}; ///< When it tries again.
	uint64_t missing_room = 0;           ///< How much room is missing on the disk.
	std::deque<std::pair<std::chrono::steady_clock::time_point, uint64_t>> speed{}; ///< How much came in the last seconds.
	uint64_t received = 0;               ///< How much came since the start.

	std::thread unpacker{};              ///< Takes files out of a part.
	size_t unpacked = 0;                 ///< The part that it works on.
	std::atomic<Unpacked> unpack_result = Unpacked::Working; ///< What became of it.
	std::atomic<bool> unpack_stop = false; ///< Ends its work.

	std::filesystem::path GetFetchedPath(const Work &w, bool whole) const;
	std::filesystem::path GetPlace(const GameFile &file) const;
	void SetState(State state);
	bool HasRoom(size_t index);
	void StartNext();
	void UnpackNext();
	void StartDownload(size_t index);
	void HandleDownload();
	void CountTry(Work &w);
	void StartUnpacking(size_t index);
	Unpacked Unpack(const Work &w) const;
	void HandleUnpacking();
	void FindAddresses();
	void StartProbes();
	void HandleProbes();
	void StopDownload();
};

#endif /* GAME_FILES_FETCH_H */

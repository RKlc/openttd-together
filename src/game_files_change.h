/*
 * This file is part of OpenTTD.
 * OpenTTD is free software; you can redistribute it and/or modify it under the terms of the GNU General Public License as published by the Free Software Foundation, version 2.
 * OpenTTD is distributed in the hope that it will be useful, but WITHOUT ANY WARRANTY; without even the implied warranty of MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.
 * See the GNU General Public License for more details. You should have received a copy of the GNU General Public License along with OpenTTD. If not, see <https://www.gnu.org/licenses/old-licenses/gpl-2.0>.
 */

/** @file game_files_change.h Puts new files of the game in the place of the old ones, also when the power goes in the middle of it. */

#ifndef GAME_FILES_CHANGE_H
#define GAME_FILES_CHANGE_H

#include <atomic>
#include <chrono>
#include <filesystem>
#include <functional>
#include <span>
#include <string_view>

/** The folder for everything that belongs to a change of files, below the folder of the game. */
static constexpr std::string_view UPDATE_FOLDER = "update";

/** The folder in it for new files, each under its path. */
static constexpr std::string_view NEW_FILES_FOLDER = "update/new";

/** The folder in it for what is fetched. */
static constexpr std::string_view FETCHED_FOLDER = "update/parts";

/** The list of all files that belong to the present version. Without it the program does not look after its files. */
static constexpr std::string_view GAME_FILE_LIST = "files.txt";

/** Is held by every copy of the program that runs. */
static constexpr std::string_view RUNNING_LOCK = "running.lock";

/** Is held by the one copy of the program that fetches files. */
static constexpr std::string_view FETCHING_LOCK = "update/fetching.lock";

/**
 * A change of files of the game. What was done is always read from what lies where, so it can be cut off at any moment and goes on, or back, at the next start.
 *
 * A new file that still lies in update/new is not in its place yet. The old one, if there was one, lies in update/old from the moment on that the new one takes its place.
 */
class GameFilesChange {
public:
	/** How far the change is. The name of a small file in update/ says it. */
	enum class State : uint8_t {
		None,  ///< There is none, or its files are not all here yet.
		Ready, ///< All new files are here. From now on it is decided.
		Made,  ///< The files are in their places. The new version was not started yet.
		Tried, ///< The new version was started, and has not said yet that all is well.
		Done,  ///< All is well: what is left over can go.
	};

	explicit GameFilesChange(std::filesystem::path game) : game(std::move(game)) {}
	virtual ~GameFilesChange() = default;

	State GetState() const;
	bool Begin();
	bool Decide(std::span<const std::string> files, std::span<const std::string> gone);
	bool Make();
	bool TakeBack();
	bool Try();
	bool Confirm();
	bool HandleStart();
	void TidyUp();

	std::filesystem::path GetPath(std::string_view path) const;
	virtual bool Write(const std::filesystem::path &path, std::string_view text);

protected:
	virtual bool Move(const std::filesystem::path &from, const std::filesystem::path &to);
	virtual bool Remove(const std::filesystem::path &path, bool patient = true);

private:
	const std::filesystem::path game; ///< The folder of the game.

	bool SetState(State from, State to);
	bool Clear(bool patient);
	std::optional<std::pair<std::vector<std::string>, std::vector<std::string>>> ReadPaths(State state) const;
	bool MoveBack(State state);
};

/** Tells other copies of the program what this one does with the files of the game. */
class GameFilesInUse {
	const std::string_view name; ///< The file that says it.
	bool busy = false;           ///< Whether it was not possible the last time because of another copy.
#ifdef _WIN32
	void *handle = nullptr; ///< The file that is held open.
#else
	int handle = -1; ///< The file that is held open.
#endif

public:
	explicit GameFilesInUse(std::string_view name = RUNNING_LOCK) : name(name) {}
	GameFilesInUse(const GameFilesInUse &) = delete;
	GameFilesInUse &operator=(const GameFilesInUse &) = delete;
	~GameFilesInUse() { this->Release(); }

	bool Hold(const std::filesystem::path &game, bool alone, std::chrono::milliseconds patience = {});
	void Release();

	/** When it was not possible: was that because of another copy? Otherwise the folder cannot be written. */
	bool IsBusy() const { return this->busy; }
};

bool WriteToDisk(const std::filesystem::path &path, const std::atomic<bool> *stop = nullptr);
bool MoveWithPatience(const std::filesystem::path &from, const std::filesystem::path &to, const std::atomic<bool> *stop = nullptr);
void KeepAwake(bool awake);
void TellSystemAboutGame(const std::filesystem::path &game, std::string_view version);
std::filesystem::path GetPathOfProgram();
bool WasStartedByItself();
bool StartProgram(const std::filesystem::path &program, std::span<char * const> arguments, const std::function<bool()> &arrived = {});

#endif /* GAME_FILES_CHANGE_H */

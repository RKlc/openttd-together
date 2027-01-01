/*
 * This file is part of OpenTTD.
 * OpenTTD is free software; you can redistribute it and/or modify it under the terms of the GNU General Public License as published by the Free Software Foundation, version 2.
 * OpenTTD is distributed in the hope that it will be useful, but WITHOUT ANY WARRANTY; without even the implied warranty of MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.
 * See the GNU General Public License for more details. You should have received a copy of the GNU General Public License along with OpenTTD. If not, see <https://www.gnu.org/licenses/old-licenses/gpl-2.0>.
 */

/** @file game_files_change.cpp Puts new files of the game in the place of the old ones, also when the power goes in the middle of it. */

#include "stdafx.h"
#include "game_files_change.h"
#include "core/format.hpp"
#include "core/string_consumer.hpp"
#include "string_func.h"

#include <fstream>
#include <thread>

#ifdef _WIN32
#	include "os/windows/win32.h"
#	include <windows.h>
#	include <io.h>
#else
#	include <fcntl.h>
#	include <sys/file.h>
#	include <unistd.h>
#endif

#include "safeguards.h"

/** How long a file may be held by somebody else, such as a program that looks for viruses, before the change is given up. */
static constexpr std::chrono::seconds PATIENCE{10};

/** The names of the states, as files in update/. */
static constexpr std::array<std::string_view, 5> STATE_NAMES = {"", "ready", "made", "tried", "done"};

/**
 * Get the place of a file of the game.
 * @param path Its path below the folder of the game, with slashes.
 * @return Its place on the disk.
 */
std::filesystem::path GameFilesChange::GetPath(std::string_view path) const
{
	return this->game / std::filesystem::path(OTTD2FS(std::string{path}));
}

/** Get the file that says that the change is in a state. */
static std::string GetStateFile(GameFilesChange::State state)
{
	return fmt::format("{}/{}", UPDATE_FOLDER, STATE_NAMES[to_underlying(state)]);
}

/** Does something with this name lie on the disk? */
static bool IsThere(const std::filesystem::path &path)
{
	std::error_code error;
	return std::filesystem::exists(std::filesystem::symlink_status(path, error));
}

/**
 * Do something with a file, and try again for a while when somebody else holds it.
 * @param action What to do. It says whether it worked.
 * @param patience How long to try.
 * @param stop Ends the patience early. May be nullptr.
 * @return Whether it worked in the end.
 */
template <typename F>
static bool DoWithPatience(F action, std::chrono::seconds patience = PATIENCE, [[maybe_unused]] const std::atomic<bool> *stop = nullptr)
{
	const auto end = std::chrono::steady_clock::now() + patience;
	for (;;) {
		if (action()) return true;
#ifndef _WIN32
		return false; // Nobody can hold a file here.
#endif
		if (std::chrono::steady_clock::now() >= end || (stop != nullptr && *stop)) return false;
		std::this_thread::sleep_for(std::chrono::milliseconds(100));
	}
}

/**
 * Move a file. What has its name at the other place is lost. When somebody else holds it, it is tried again for a while.
 * @param from Where it is.
 * @param to Where it goes. Folders are made as needed.
 * @param stop Ends the patience early. May be nullptr.
 * @return Whether it is there.
 */
bool MoveWithPatience(const std::filesystem::path &from, const std::filesystem::path &to, const std::atomic<bool> *stop)
{
	std::error_code error;
	std::filesystem::create_directories(to.parent_path(), error);
	return DoWithPatience([&]() {
		std::error_code error;
		std::filesystem::rename(from, to, error);
		return !error;
	}, PATIENCE, stop);
}

/**
 * Move a file. What has its name at the other place is lost.
 * @param from Where it is.
 * @param to Where it goes. Folders are made as needed.
 * @return Whether it is there.
 */
bool GameFilesChange::Move(const std::filesystem::path &from, const std::filesystem::path &to)
{
	return MoveWithPatience(from, to);
}

/**
 * Remove a file, or a folder with all that is in it.
 * @param path What to remove. It need not be there.
 * @param patient Whether to try again for a while when somebody else holds it.
 * @return Whether it is gone.
 */
bool GameFilesChange::Remove(const std::filesystem::path &path, bool patient)
{
	return DoWithPatience([&]() {
		std::error_code error;
		std::filesystem::remove_all(path, error);
		return !error;
	}, patient ? PATIENCE : std::chrono::seconds{});
}

/**
 * Wait until a file is on the disk and not only on the way there. When somebody else holds it, such as a program that looks for viruses in every new file, it is tried again for a while.
 * @param path The file.
 * @param stop Ends the patience early. May be nullptr.
 * @return Whether it is.
 */
bool WriteToDisk(const std::filesystem::path &path, [[maybe_unused]] const std::atomic<bool> *stop)
{
#ifdef _WIN32
	bool result = false;
	DoWithPatience([&]() {
		const HANDLE file = CreateFileW(path.c_str(), GENERIC_WRITE, FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE, nullptr, OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, nullptr);
		if (file == INVALID_HANDLE_VALUE) return GetLastError() == ERROR_FILE_NOT_FOUND || GetLastError() == ERROR_PATH_NOT_FOUND; // Nobody holds what is not there.
		result = FlushFileBuffers(file) != 0;
		CloseHandle(file);
		return true;
	}, PATIENCE, stop);
#else
	const int file = open(path.c_str(), O_RDONLY | O_CLOEXEC);
	if (file == -1) return false;
	const bool result = fsync(file) == 0;
	close(file);
#endif
	return result;
}

/**
 * Write a small file. It is there whole or not at all.
 * @param path The file.
 * @param text What is in it.
 * @return Whether it is on the disk.
 */
bool GameFilesChange::Write(const std::filesystem::path &path, std::string_view text)
{
	std::filesystem::path part = path;
	part += ".part";
	{
		std::ofstream file(part, std::ios::binary | std::ios::trunc);
		file.write(text.data(), text.size());
		file.close();
		if (!file) return false;
	}
	return WriteToDisk(part) && this->Move(part, path);
}

/** Get how far the change is. */
GameFilesChange::State GameFilesChange::GetState() const
{
	/* In the order in which they follow each other: another copy may be at it, and a state that goes on meanwhile is not missed then. */
	for (State state : {State::Ready, State::Made, State::Tried, State::Done}) {
		if (IsThere(this->GetPath(GetStateFile(state)))) return state;
	}
	return State::None;
}

/**
 * Go from one state to the next.
 * @param from The present state.
 * @param to The next one.
 * @return Whether that is written down.
 */
bool GameFilesChange::SetState(State from, State to)
{
	return this->Move(this->GetPath(GetStateFile(from)), this->GetPath(GetStateFile(to)));
}

/**
 * Remove what is left of a change that is over. What was fetched for it goes as well.
 * @param patient Whether to try again for a while when somebody else holds a part of it.
 * @return Whether it is gone.
 */
bool GameFilesChange::Clear(bool patient)
{
	bool result = true;
	for (std::string_view folder : {NEW_FILES_FOLDER, FETCHED_FOLDER, std::string_view{"update/old"}}) result &= this->Remove(this->GetPath(folder), patient);
	return result;
}

/**
 * Remove what could not be removed so far. Windows does not let go of a program while it runs, and it still runs when it puts another one in its place.
 * No other copy of the program may run.
 */
void GameFilesChange::TidyUp()
{
	const State state = this->GetState();
	if (state == State::Done) this->Confirm();
	if (state != State::None) return;
	for (std::string_view folder : {NEW_FILES_FOLDER, std::string_view{"update/old"}}) this->Remove(this->GetPath(folder), false);
}

/**
 * Make room for the files of a new change.
 * @return Whether files can be written there.
 */
bool GameFilesChange::Begin()
{
	if (this->GetState() != State::None) return false;
	if (!this->Remove(this->GetPath(NEW_FILES_FOLDER)) || !this->Remove(this->GetPath("update/old"))) return false;
	std::error_code error;
	std::filesystem::create_directories(this->GetPath(NEW_FILES_FOLDER), error);
	if (!error) std::filesystem::create_directories(this->GetPath(FETCHED_FOLDER), error);
	return !error && this->Write(this->GetPath("update/try"), "x") && this->Remove(this->GetPath("update/try"));
}

/**
 * All new files are here and on the disk. From now on they belong to the game, and the next start puts them in their places.
 * @param files The paths of the new files, the program last.
 * @param gone The paths of files that have to go.
 * @return Whether that is written down.
 */
bool GameFilesChange::Decide(std::span<const std::string> files, std::span<const std::string> gone)
{
	std::string text;
	for (const std::string &path : files) {
		if (!IsThere(this->GetPath(fmt::format("{}/{}", NEW_FILES_FOLDER, path)))) return false;
		text += fmt::format("new {}\n", path);
	}
	for (const std::string &path : gone) text += fmt::format("gone {}\n", path);
	text += "end\n";
	return this->Write(this->GetPath(GetStateFile(State::Ready)), text);
}

/**
 * Read what the change is about.
 * @param state The state it is in.
 * @return The paths of the new files and of those that have to go, or nothing if that cannot be read.
 */
std::optional<std::pair<std::vector<std::string>, std::vector<std::string>>> GameFilesChange::ReadPaths(State state) const
{
	std::ifstream file(this->GetPath(GetStateFile(state)), std::ios::binary);
	const std::string text{std::istreambuf_iterator<char>(file), {}};
	if (!file.good() && !file.eof()) return std::nullopt;

	std::pair<std::vector<std::string>, std::vector<std::string>> paths;
	StringConsumer all{text};
	while (all.AnyBytesLeft()) {
		StringConsumer line{all.ReadUntilChar('\n', StringConsumer::SKIP_ONE_SEPARATOR)};
		const std::string_view word = line.ReadUntilChar(' ', StringConsumer::SKIP_ONE_SEPARATOR);
		if (word == "new") paths.first.emplace_back(line.GetLeftData());
		if (word == "gone") paths.second.emplace_back(line.GetLeftData());
		if (word == "end") return paths;
	}
	return std::nullopt;
}

/**
 * Put the new files in their places. No other copy of the program may run.
 * @return Whether all are there. If not, everything is as it was before, and there is no change any more.
 */
bool GameFilesChange::Make()
{
	const auto paths = this->ReadPaths(State::Ready);
	bool result = paths.has_value();
	if (result) {
		for (const std::string &path : paths->first) {
			const std::filesystem::path place = this->GetPath(path);
			const std::filesystem::path fresh = this->GetPath(fmt::format("{}/{}", NEW_FILES_FOLDER, path));
			const std::filesystem::path old = this->GetPath(fmt::format("update/old/{}", path));
			if (!IsThere(fresh)) continue; // It is in its place already.
			if (IsThere(place) && !IsThere(old) && !this->Move(place, old)) { result = false; break; }
			if (!this->Move(fresh, place)) { result = false; break; }
		}
	}
	if (result) {
		for (const std::string &path : paths->second) {
			const std::filesystem::path place = this->GetPath(path);
			if (IsThere(place) && !this->Move(place, this->GetPath(fmt::format("update/old/{}", path)))) { result = false; break; }
		}
	}
	if (result && this->SetState(State::Ready, State::Made)) return true;

	if (paths.has_value() && !this->MoveBack(State::Ready)) return false; // It stays decided, and the next start tries it again.
	this->Remove(this->GetPath(GetStateFile(State::Ready)));
	return false;
}

/**
 * Put the old files back.
 * @param state The state the change is in.
 * @return Whether all is as before.
 */
bool GameFilesChange::MoveBack(State state)
{
	const auto paths = this->ReadPaths(state);
	if (!paths.has_value()) return false;
	for (const std::string &path : paths->first) {
		const std::filesystem::path place = this->GetPath(path);
		const std::filesystem::path fresh = this->GetPath(fmt::format("{}/{}", NEW_FILES_FOLDER, path));
		const std::filesystem::path old = this->GetPath(fmt::format("update/old/{}", path));
		/* The new file goes back first. A program that runs can be moved, but not written over. */
		if (IsThere(place) && !IsThere(fresh) && !this->Move(place, fresh)) return false;
		if (IsThere(old) && !this->Move(old, place)) return false;
	}
	for (const std::string &path : paths->second) {
		const std::filesystem::path old = this->GetPath(fmt::format("update/old/{}", path));
		if (IsThere(old) && !this->Move(old, this->GetPath(path))) return false;
	}
	return true;
}

/**
 * The new version did not start: put the old files back.
 * @return Whether all is as before.
 */
bool GameFilesChange::TakeBack()
{
	const State state = this->GetState();
	if (state == State::None || state == State::Done || !this->MoveBack(state)) return false;
	if (!this->Remove(this->GetPath(GetStateFile(state)))) return false;
	this->Clear(false); // Not the program that runs, which is the one of the new version. The old one tidies up.
	return true;
}

/** The new version starts for the first time. */
bool GameFilesChange::Try()
{
	return this->GetState() == State::Made && this->SetState(State::Made, State::Tried);
}

/**
 * The new version runs, so nobody needs the old files any more.
 * @return Whether it has taken its place just now.
 */
bool GameFilesChange::Confirm()
{
	const State state = this->GetState();
	if (state != State::Tried && state != State::Done) return false;
	/* First it is written down. Whoever finds only some of the old files must not put them back. */
	if (state == State::Tried && !this->SetState(State::Tried, State::Done)) return false;
	/* The program that was replaced can still be about to end. Then this goes on the next time. */
	if (this->Clear(false)) this->Remove(this->GetPath(GetStateFile(State::Done)));
	return state == State::Tried;
}

/**
 * The program starts: do what the change is waiting for. No other copy of the program may run.
 * @return Whether files were changed, the program among them, so that it has to start once more.
 */
bool GameFilesChange::HandleStart()
{
	switch (this->GetState()) {
		case State::None: return false;
		case State::Ready: return this->Make();
		case State::Made: this->Try(); return false;
		case State::Tried: return this->TakeBack(); // The last start did not come far.
		case State::Done: this->Confirm(); return false;
	}
	NOT_REACHED();
}

/**
 * Say that this copy of the program uses the files of the game.
 * @param game The folder of the game.
 * @param alone Whether nobody else may use them meanwhile.
 * @param patience How long to wait for others.
 * @return Whether it was possible.
 */
bool GameFilesInUse::Hold(const std::filesystem::path &game, bool alone, std::chrono::milliseconds patience)
{
	this->Release();
	this->busy = false;
	const std::filesystem::path path = game / std::filesystem::path(this->name);
	const auto end = std::chrono::steady_clock::now() + patience;
	for (;;) {
#ifdef _WIN32
		const HANDLE file = CreateFileW(path.c_str(), GENERIC_READ, alone ? 0 : FILE_SHARE_READ, nullptr, OPEN_ALWAYS, FILE_ATTRIBUTE_NORMAL, nullptr);
		if (file != INVALID_HANDLE_VALUE) {
			this->handle = file;
			return true;
		}
		if (GetLastError() != ERROR_SHARING_VIOLATION) return false;
#else
		if (this->handle == -1) this->handle = open(path.c_str(), O_RDWR | O_CREAT | O_CLOEXEC, 0666);
		if (this->handle == -1) return false;
		if (flock(this->handle, (alone ? LOCK_EX : LOCK_SH) | LOCK_NB) == 0) return true;
#endif
		if (std::chrono::steady_clock::now() >= end) {
			this->Release();
			this->busy = true;
			return false;
		}
		std::this_thread::sleep_for(std::chrono::milliseconds(50));
	}
}

/** This copy of the program does not use the files of the game any more. */
void GameFilesInUse::Release()
{
#ifdef _WIN32
	if (this->handle != nullptr) CloseHandle(this->handle);
	this->handle = nullptr;
#else
	if (this->handle != -1) close(this->handle);
	this->handle = -1;
#endif
}

/**
 * Keep the computer from falling asleep while something is fetched, or let it sleep again. Whoever closes a notebook sends it to sleep all the same.
 * @param awake Whether it has to stay awake.
 */
void KeepAwake([[maybe_unused]] bool awake)
{
#ifdef _WIN32
	static bool kept = false;
	if (awake == kept) return;
	kept = awake;
	SetThreadExecutionState(awake ? ES_CONTINUOUS | ES_SYSTEM_REQUIRED : ES_CONTINUOUS);
#endif
}

/**
 * Windows has the game in its list of programs, with its version and with the place where it was laid down. Both change without the setup file: when the game fetches a new version, and when somebody
 * moves its folder. Only an entry that is there already is changed.
 * @param game The folder of the game.
 * @param version Its version.
 */
void TellSystemAboutGame([[maybe_unused]] const std::filesystem::path &game, [[maybe_unused]] std::string_view version)
{
#ifdef _WIN32
	HKEY key;
	if (RegOpenKeyExW(HKEY_CURRENT_USER, L"Software\\Microsoft\\Windows\\CurrentVersion\\Uninstall\\OpenTTD-Together", 0, KEY_QUERY_VALUE | KEY_SET_VALUE, &key) != ERROR_SUCCESS) return;
	const auto read = [&](const wchar_t *name) {
		std::wstring text(1024, L'\0');
		DWORD bytes = static_cast<DWORD>(text.size() * sizeof(wchar_t));
		if (RegGetValueW(key, nullptr, name, RRF_RT_REG_SZ, nullptr, text.data(), &bytes) != ERROR_SUCCESS) return std::wstring{};
		return std::wstring{text.c_str()};
	};
	const auto write = [&](const wchar_t *name, const std::wstring &text) {
		if (read(name) != text) RegSetValueExW(key, name, 0, REG_SZ, reinterpret_cast<const BYTE *>(text.c_str()), static_cast<DWORD>((text.size() + 1) * sizeof(wchar_t)));
	};

	std::error_code error;
	const std::filesystem::path place = read(L"InstallLocation");
	const std::filesystem::path program = GetPathOfProgram();
	bool here = std::filesystem::equivalent(place, game, error);
	if (!here && !place.empty() && !std::filesystem::exists(place / program.filename(), error)) {
		write(L"InstallLocation", game.wstring());
		write(L"DisplayIcon", program.wstring());
		write(L"UninstallString", L"\"" + (game / L"remove-the-game.exe").wstring() + L"\"");
		here = true;
	}
	if (here) write(L"DisplayVersion", OTTD2FS(version));
	RegCloseKey(key);
#endif
}

/** Get the place of the program that runs. */
std::filesystem::path GetPathOfProgram()
{
#ifdef _WIN32
	std::wstring path(1024, L'\0');
	path.resize(GetModuleFileNameW(nullptr, path.data(), static_cast<DWORD>(path.size())));
	return path;
#else
	std::error_code error;
	return std::filesystem::read_symlink("/proc/self/exe", error);
#endif
}

/** Is set for a program that another copy of it has started. */
static constexpr const char *STARTED_BY_ITSELF = "OPENTTD_TOGETHER_STARTED_BY_ITSELF";

/** Was this program started by another copy of it, and not by a person? That is known only once. */
bool WasStartedByItself()
{
#ifdef _WIN32
	const bool result = GetEnvironmentVariableA(STARTED_BY_ITSELF, nullptr, 0) != 0;
	SetEnvironmentVariableA(STARTED_BY_ITSELF, nullptr);
#else
	const bool result = getenv(STARTED_BY_ITSELF) != nullptr;
	unsetenv(STARTED_BY_ITSELF);
#endif
	return result;
}

/**
 * Start the program anew, beside this one or in its place. Whoever calls this ends afterwards.
 * @param program The program.
 * @param arguments What this one was started with, its own name first.
 * @param arrived Says whether it has come so far that nobody needs to look after it any more. Without it, nobody does.
 * @return Whether it was started, and did not end before it came that far. Where it takes the place of this one, there is no return.
 */
bool StartProgram(const std::filesystem::path &program, std::span<char * const> arguments, [[maybe_unused]] const std::function<bool()> &arrived)
{
#ifdef _WIN32
	/* Windows takes one line. What has a space in it, or nothing, stands in quotes, and a quote has a backslash before it. */
	std::wstring line = L"\"" + program.wstring() + L"\"";
	for (const char *argument : arguments.subspan(arguments.empty() ? 0 : 1)) {
		line += L" \"";
		size_t backslashes = 0;
		for (wchar_t c : OTTD2FS(argument)) {
			if (c == L'\\') {
				backslashes++;
				continue;
			}
			line.append(c == L'"' ? backslashes * 2 + 1 : backslashes, L'\\');
			backslashes = 0;
			line += c;
		}
		line.append(backslashes * 2, L'\\');
		line += L'"';
	}
	STARTUPINFOW startup{};
	startup.cb = sizeof(startup);
	PROCESS_INFORMATION process{};
	if (!SetEnvironmentVariableA(STARTED_BY_ITSELF, "1")) return false; // It could start itself for ever.
	const bool started = CreateProcessW(program.c_str(), line.data(), nullptr, nullptr, FALSE, 0, nullptr, nullptr, &startup, &process) != 0;
	SetEnvironmentVariableA(STARTED_BY_ITSELF, nullptr);
	if (!started) return false;
	/* The new window may come to the front, although this one has not closed yet. */
	AllowSetForegroundWindow(process.dwProcessId);
	CloseHandle(process.hThread);
	bool result = true;
	if (arrived) {
		/* A program that looks for viruses may let it start, and end it at once. */
		const auto end = std::chrono::steady_clock::now() + std::chrono::minutes(2);
		while (!arrived() && std::chrono::steady_clock::now() < end) {
			if (WaitForSingleObject(process.hProcess, 50) == WAIT_TIMEOUT) continue;
			result = arrived();
			break;
		}
	}
	CloseHandle(process.hProcess);
	return result;
#else
	std::vector<char *> list(arguments.begin(), arguments.end());
	std::string name = program.string();
	if (list.empty()) list.push_back(name.data());
	list.push_back(nullptr);
	if (setenv(STARTED_BY_ITSELF, "1", 1) != 0) return false; // It could start itself for ever.
	execv(program.c_str(), list.data());
	unsetenv(STARTED_BY_ITSELF);
	return false;
#endif
}

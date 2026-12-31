/*
 * This file is part of OpenTTD.
 * OpenTTD is free software; you can redistribute it and/or modify it under the terms of the GNU General Public License as published by the Free Software Foundation, version 2.
 * OpenTTD is distributed in the hope that it will be useful, but WITHOUT ANY WARRANTY; without even the implied warranty of MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.
 * See the GNU General Public License for more details. You should have received a copy of the GNU General Public License along with OpenTTD. If not, see <https://www.gnu.org/licenses/old-licenses/gpl-2.0>.
 */

/** @file game_updates.cpp The program looks after its own files: it fetches what is missing, looks for a new version, puts it in place, and checks every file. */

#include "stdafx.h"
#include "game_updates.h"
#include "base_media_base.h"
#include "base_media_graphics.h"
#include "blitter/factory.hpp"
#include "core/format.hpp"
#include "core/string_consumer.hpp"
#include "fileio_func.h"
#include "loading_screen.h"
#include "network/network_func.h"
#include "openttd.h"
#include "session_log.h"
#include "string_func.h"
#include "thread.h"
#include "together.h"

#include "3rdparty/fmt/ranges.h"

#include <fstream>

#include "safeguards.h"

GameUpdates _game_updates; ///< What the program does about its own files.

/** No list of files is longer. */
static constexpr uint64_t MAX_LIST_BYTES = 4 * 1024 * 1024;

/** The file that says which version did not start. */
static constexpr std::string_view FAILED_VERSION_FILE = "update/failed";

/** The file that says which game is joined after the program has started again. */
static constexpr std::string_view JOIN_FILE = "update/join";

/**
 * Read a small file.
 * @param path Where it is.
 * @return What is in it, or nothing if it is not there.
 */
static std::optional<std::string> ReadText(const std::filesystem::path &path)
{
	std::ifstream file(path, std::ios::binary);
	if (!file.is_open()) return std::nullopt;
	return std::string{std::istreambuf_iterator<char>(file), {}};
}

/** Write a small file. */
static void WriteText(const std::filesystem::path &path, std::string_view text)
{
	std::ofstream(path, std::ios::binary | std::ios::trunc).write(text.data(), text.size());
}

/** A text that is fetched. */
class GameUpdates::Text : public HTTPCallback {
public:
	const uint64_t max_bytes; ///< It may not be longer.
	std::string text{};       ///< What came.
	bool ended = false;       ///< Whether there is no more to come.
	bool failed = false;      ///< Whether it did not come.
	bool dropped = false;     ///< Whether nobody waits for it any more.

	Text(uint64_t max_bytes) : max_bytes(max_bytes) {}

	bool IsCancelled() const override { return this->dropped || this->ended; }
	void OnFailure() override { this->ended = this->failed = true; }

	void OnReceiveData(UniqueBuffer<char> data) override
	{
		if (this->ended) return;
		if (data == nullptr) {
			this->ended = true;
		} else if (this->text.size() + data.size() > this->max_bytes) {
			this->ended = this->failed = true;
		} else {
			this->text.append(data.get(), data.size());
		}
	}
};

/** The program ends. When it does so because of a fault, nothing else may be asked any more. */
GameUpdates::~GameUpdates()
{
	this->Cancel();
	static_cast<void>(this->network.release()); // What it would sign off from may be gone already.
}

/**
 * The program starts. Before it opens any of its files, new ones go to their places.
 * @param arguments What it was started with, its own name first.
 * @return Whether it was started once more and has to end.
 */
bool GameUpdates::HandleStart(std::span<char * const> arguments)
{
	this->program = GetPathOfProgram();
	this->game = this->program.parent_path();
	const std::filesystem::path list = this->game / std::filesystem::path(GAME_FILE_LIST);
	std::error_code error;
	if (this->program.empty() || !std::filesystem::exists(list, error)) return false;

	GameFilesChange change(this->game);
	const auto state = change.GetState();
	if (state == GameFilesChange::State::Ready || state == GameFilesChange::State::Tried) {
		/* The copy that has started this one may still end. When another one runs, all stays as it is until the next start. */
		const auto end = std::chrono::steady_clock::now() + std::chrono::seconds(5);
		bool alone;
		do {
			alone = this->in_use.Hold(this->game, true, std::chrono::milliseconds(100));
		} while (!alone && change.GetState() == state && std::chrono::steady_clock::now() < end);

		if (alone && change.GetState() == state) {
			if (state == GameFilesChange::State::Tried) {
				const auto text = ReadText(list);
				const auto files = text.has_value() ? ReadGameFileList(*text) : std::nullopt;
				if (files.has_value()) WriteText(this->game / std::filesystem::path(FAILED_VERSION_FILE), fmt::format("{} {}\n", files->version.serial, files->version.name));
			}
			const bool changed = change.HandleStart();
			this->in_use.Release();
			if (changed && StartProgram(this->program, arguments)) return true;
		}
		this->in_use.Release();
	} else {
		this->was_updated = state == GameFilesChange::State::Made;
		change.HandleStart();
	}
	this->in_use.Hold(this->game, false, std::chrono::seconds(5));

	const auto text = ReadText(list);
	if (text.has_value()) this->own = ReadGameFileList(*text);
	if (!this->own.has_value()) return false;
	this->ReadFailure();
	for (size_t i = 0; i < this->own->files.size(); i++) {
		const GameFile &file = this->own->files[i];
		if (std::filesystem::file_size(change.GetPath(file.path), error) != file.bytes || error) this->missing.push_back(static_cast<uint32_t>(i));
	}
	return false;
}

/** Read which version did not start, if there was one. */
void GameUpdates::ReadFailure()
{
	const auto text = ReadText(this->game / std::filesystem::path(FAILED_VERSION_FILE));
	if (!text.has_value()) return;
	StringConsumer words{*text};
	this->failed_serial = words.ReadIntegerBase<uint32_t>(10, 0);
	words.SkipUntilCharNotIn(" ");
	this->failed_name = words.ReadUntilCharIn("\n");
	/* A later version, or the same one after all, has come since. */
	if (this->failed_serial <= this->own->version.serial) {
		this->failed_serial = 0;
		this->failed_name.clear();
		std::error_code error;
		std::filesystem::remove(this->game / std::filesystem::path(FAILED_VERSION_FILE), error);
	}
}

/** The program has everything it needs and runs: the version before it is not needed any more. */
void GameUpdates::HandleRunning()
{
	this->runs = true;
	if (!this->IsActive()) return;
	if (GameFilesChange(this->game).Confirm()) SessionLog(fmt::format("version {} has taken its place", this->own->version.name));
	if (!this->failed_name.empty()) SessionLog(fmt::format("version {} did not start, so version {} is back", this->failed_name, this->own->version.name));
	const std::filesystem::path file = this->game / std::filesystem::path(JOIN_FILE);
	if (const auto text = ReadText(file); text.has_value()) {
		if (this->was_updated) this->join = *text;
		std::error_code error;
		std::filesystem::remove(file, error);
	}
}

/**
 * The program ends.
 * @param arguments What it was started with, its own name first.
 */
void GameUpdates::HandleEnd(std::span<char * const> arguments)
{
	this->Cancel();
	/* It ends as it should, also if it only had to say which version it is: nothing is wrong with it. */
	if (!this->runs) this->HandleRunning();
	if (this->IsActive() && this->in_use.Hold(this->game, true)) GameFilesChange(this->game).TidyUp();
	this->in_use.Release();
	if (this->start_again) StartProgram(this->program, arguments);
}

/** Some files are not there. */
void GameUpdates::HandleMissingFiles()
{
	SessionLog(fmt::format("{} of {} files are not there", this->missing.size(), this->own->files.size()));
	if (BlitterFactory::GetCurrentBlitter()->GetScreenDepth() == 0) this->FetchWithoutWindow();
}

/** Fetch the files that are not there where nobody looks at a window, such as on a server. */
void GameUpdates::FetchWithoutWindow()
{
	const auto say = [](const std::string &text) {
		fmt_print_no_system_error("{}\n", text);
		fflush(stdout);
		SessionLog(text);
	};

	this->BeginFirstStart();
	std::string last;
	GameFilesFetcher::State state = GameFilesFetcher::State::Fetching;
	while (this->fetcher != nullptr && state != GameFilesFetcher::State::Finished) {
		NetworkBackgroundLoop();
		this->Loop();
		state = this->fetcher->GetState();
		std::string text;
		switch (state) {
			case GameFilesFetcher::State::Fetching: text = fmt::format("Fetching {} of {}: {}", this->fetcher->GetPresentNumber(), this->fetcher->GetCount(), this->fetcher->GetPresentName()); break;
			case GameFilesFetcher::State::Offline: text = "There is no connection to the internet. It is tried again."; break;
			case GameFilesFetcher::State::NoAnswer: text = fmt::format("The server of {} does not answer. It is tried again.", this->fetcher->GetSilentServer() == PartServer::GitHub ? "GitHub" : "OpenTTD"); break;
			case GameFilesFetcher::State::DiskFull: text = fmt::format("The disk is full: {} MB more are needed.", this->fetcher->GetMissingRoom() / 1000000 + 1); break;
			case GameFilesFetcher::State::NotWritten: text = "The files cannot be written."; break;
			case GameFilesFetcher::State::Missing: text = fmt::format("These files did not come: {}", fmt::join(this->fetcher->GetMissingNames(), ", ")); break;
			case GameFilesFetcher::State::Finished: text = "All files are here."; break;
			case GameFilesFetcher::State::Paused: break;
		}
		if (text != last) say(text);
		last = std::move(text);
		if (state == GameFilesFetcher::State::DiskFull || state == GameFilesFetcher::State::NotWritten || state == GameFilesFetcher::State::Missing) break;
		CSleep(20);
	}
	if (this->step == Step::NotWritable) say("The folder of the game cannot be written.");
	this->EndFirstStart();
}

/** The files are there, or as many of them as could be fetched. */
void GameUpdates::EndFirstStart()
{
	this->Cancel();
	this->missing.clear();
	TarScanner::DoScan(TarScanner::Mode::Baseset);
	BaseGraphics::FindSets();
	if (BaseGraphics::GetUsedSet() == nullptr) BaseGraphics::SetSet(nullptr);
}

/** Fetch the files that are not there. */
void GameUpdates::BeginFirstStart()
{
	this->Cancel();
	this->next = this->own;
	this->wanted = this->missing;
	this->BeginFetching(Reason::FirstStart);
}

/**
 * Ask which version is the newest.
 * @param asked Whether the player wants to know. A version that did not start is only offered then.
 */
void GameUpdates::Look(bool asked)
{
	if (!this->IsActive() || this->own->newest_address.empty() || (this->step != Step::Idle && !asked)) return;
	this->Cancel();
	if (asked) this->failed_serial = 0;
	this->step = Step::Looking;
	this->text = std::make_shared<Text>(64 * 1024);
	if (this->network == nullptr) this->network = MakePartNetwork();
	this->network->Connect(this->own->newest_address, this->text, 0);
}

/** Is there a newer version that the player should hear of without having asked? */
bool GameUpdates::IsOfferNews() const
{
	return this->offer.has_value() && this->offer->version.serial != this->failed_serial;
}

/** Fetch the version that is offered. */
void GameUpdates::BeginUpdate()
{
	if (!this->offer.has_value() || this->offer->needs > this->own->version.serial) return;
	this->Cancel();
	this->reason = Reason::Update;
	this->step = Step::Fetching;
	this->text = std::make_shared<Text>(std::min(this->offer->list_bytes, MAX_LIST_BYTES));
	this->network->Connect(this->offer->list_address, this->text, 0);
}

/** Look what became of a text that is fetched. */
void GameUpdates::HandleText()
{
	if (this->text == nullptr || !this->text->ended) return;
	const std::shared_ptr<Text> came = std::exchange(this->text, nullptr);

	if (this->step == Step::Looking) {
		auto newest = came->failed ? std::nullopt : ReadNewestVersion(came->text, RELEASE_KEYS);
		const uint32_t serial = this->own->version.serial;
		this->offer.reset();
		if (!newest.has_value()) {
			this->step = Step::NoAnswer;
		} else if (newest->version.serial <= serial || newest->list_address.empty()) {
			this->step = Step::UpToDate;
		} else {
			this->step = newest->needs > serial ? Step::TooOld : Step::Offer;
			this->offer = std::move(newest);
		}
		return;
	}

	if (!came->failed && GetChecksum(came->text) == this->offer->list_checksum) this->next = ReadGameFileList(came->text);
	if (!this->next.has_value() || this->next->version.serial != this->offer->version.serial) {
		this->next.reset();
		this->step = Step::NoAnswer;
		return;
	}

	/* Only what is not here already is fetched. */
	this->next_text = std::move(came->text);
	this->wanted.clear();
	std::error_code error;
	for (size_t i = 0; i < this->next->files.size(); i++) {
		const GameFile &file = this->next->files[i];
		const GameFile *present = this->own->FindFile(file.path);
		const bool here = present != nullptr && present->checksum == file.checksum && std::filesystem::file_size(GameFilesChange(this->game).GetPath(file.path), error) == file.bytes && !error;
		if (!here) this->wanted.push_back(static_cast<uint32_t>(i));
	}
	this->BeginFetching(Reason::Update);
}

/**
 * Fetch the files that are wanted.
 * @param reason What for.
 */
void GameUpdates::BeginFetching(Reason reason)
{
	this->reason = reason;
	GameFilesChange change(this->game);
	if (!change.Begin()) {
		this->step = change.GetState() == GameFilesChange::State::None ? Step::NotWritable : Step::InUse;
		return;
	}
	if (this->network == nullptr) this->network = MakePartNetwork();
	this->fetcher = std::make_unique<GameFilesFetcher>(*this->network, this->game, *this->next, this->wanted, reason == Reason::FirstStart);
	this->step = Step::Fetching;
}

/** Everything is here: from now on it belongs to the game. */
void GameUpdates::Decide()
{
	GameFilesChange change(this->game);
	std::vector<std::string> files, gone;
	if (this->reason == Reason::Update) {
		/* The list goes with the files, and the program comes last. */
		const std::filesystem::path list = change.GetPath(fmt::format("{}/{}", NEW_FILES_FOLDER, GAME_FILE_LIST));
		WriteText(list, this->next_text);
		WriteToDisk(list);
		files.emplace_back(GAME_FILE_LIST);

		std::error_code error;
		const auto add_gone = [&](const std::string &path) {
			if (this->next->FindFile(path) == nullptr && std::filesystem::exists(change.GetPath(path), error) && std::ranges::find(gone, path) == gone.end()) gone.push_back(path);
		};
		for (const GameFile &file : this->own->files) add_gone(file.path);
		for (const std::string &path : this->next->gone) add_gone(path);
	}
	for (bool runs : {false, true}) {
		for (uint32_t index : this->wanted) if (this->next->files[index].runs == runs) files.push_back(this->next->files[index].path);
	}
	this->step = change.Decide(files, gone) ? Step::Decided : Step::NotWritable;
}

/** May the program end now? A game that is played would be lost, so then the new files wait for the next start. */
bool GameUpdates::CanStartAgain() const
{
	return _game_mode == GameMode::Menu || _game_mode == GameMode::Bootstrap;
}

/**
 * End this program and start it once more, with the new files.
 * @return Whether it ends. If another copy of it runs, nothing can be changed.
 */
bool GameUpdates::StartAgain()
{
	if ((this->step != Step::Decided && this->step != Step::InUse) || !this->CanStartAgain()) return false;
	/* Nobody else may use the files. This copy does not count. */
	const bool alone = this->in_use.Hold(this->game, true);
	this->in_use.Hold(this->game, false);
	if (!alone) {
		this->step = Step::InUse;
		return false;
	}
	if (!this->join.empty()) WriteText(this->game / std::filesystem::path(JOIN_FILE), this->join);
	SessionLog("the program starts again with new files");
	this->start_again = true;
	_exit_game = true;
	return true;
}

/** Read every file and compare it. */
void GameUpdates::BeginCheck()
{
	if (!this->IsActive()) return;
	this->Cancel();
	this->step = Step::Reading;
	this->read = 0;
	this->read_ended = this->read_stop = false;
	this->read_result.clear();
	const auto run = [this]() {
		const GameFilesChange change(this->game);
		for (size_t i = 0; i < this->own->files.size() && !this->read_stop; i++) {
			const GameFile &file = this->own->files[i];
			if (GetChecksumOfFile(FS2OTTD(change.GetPath(file.path).native()), &this->read_stop, &this->read) != file.checksum) this->read_result.push_back(static_cast<uint32_t>(i));
		}
		this->read_ended = true;
	};
	if (!StartNewThread(&this->reader, "ottd:check", [run]() { run(); })) run();
}

/** Look whether every file was read. */
void GameUpdates::HandleReader()
{
	if (this->step != Step::Reading || !this->read_ended) return;
	if (this->reader.joinable()) this->reader.join();
	if (this->read_result.empty()) {
		this->step = Step::AllRight;
		return;
	}
	this->wrong.clear();
	for (uint32_t index : this->read_result) {
		this->wrong.push_back(this->own->files[index].path);
		SessionLog(fmt::format("not what it should be: {}", this->wrong.back()));
	}
	this->next = this->own;
	this->wanted = this->read_result;
	this->BeginFetching(Reason::Repair);
}

/** Stop what it is busy with. What was fetched stays for the next time. */
void GameUpdates::Cancel()
{
	if (this->text != nullptr) this->text->dropped = true;
	this->text.reset();
	this->read_stop = true;
	if (this->reader.joinable()) this->reader.join();
	this->fetcher.reset();
	if (this->step == Step::Decided) return; // That cannot be taken back: the next start does it.
	this->next.reset();
	if (this->offer.has_value()) {
		this->step = this->offer->needs > this->own->version.serial ? Step::TooOld : Step::Offer;
	} else {
		this->step = Step::Idle;
	}
}

/** Look what there is to do. Is called again and again. */
void GameUpdates::Loop()
{
	if (!this->runs && _game_mode != GameMode::Bootstrap && _switch_mode == SwitchMode::None && this->missing.empty()) this->HandleRunning();
	this->HandleText();
	this->HandleReader();
	if (this->fetcher == nullptr) return;
	this->fetcher->Loop();
	if (this->step == Step::Fetching && this->reason != Reason::FirstStart && this->fetcher->GetState() == GameFilesFetcher::State::Finished) {
		this->fetcher.reset();
		this->Decide();
	}
}

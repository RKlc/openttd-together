/*
 * This file is part of OpenTTD.
 * OpenTTD is free software; you can redistribute it and/or modify it under the terms of the GNU General Public License as published by the Free Software Foundation, version 2.
 * OpenTTD is distributed in the hope that it will be useful, but WITHOUT ANY WARRANTY; without even the implied warranty of MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.
 * See the GNU General Public License for more details. You should have received a copy of the GNU General Public License along with OpenTTD. If not, see <https://www.gnu.org/licenses/old-licenses/gpl-2.0>.
 */

/** @file game_updates.h The program looks after its own files: it fetches what is missing, looks for a new version, puts it in place, and checks every file. */

#ifndef GAME_UPDATES_H
#define GAME_UPDATES_H

#include "game_files.h"
#include "game_files_change.h"
#include "game_files_fetch.h"

/** What the program does about its own files. */
class GameUpdates {
public:
	/** What it is busy with. */
	enum class Step : uint8_t {
		Idle,        ///< Nothing.
		Looking,     ///< It asks which version is the newest.
		NoAnswer,    ///< GitHub did not say it, or does not have the list of files.
		UpToDate,    ///< This is the newest version.
		Offer,       ///< There is a newer one.
		TooOld,      ///< There is a newer one that this program cannot put in by itself: it takes the setup file.
		Reading,     ///< Every file is read.
		AllRight,    ///< Every file is what it should be.
		Fetching,    ///< Files are fetched. The fetcher knows how far it is, as soon as there is one.
		NotWritable, ///< The folder of the game cannot be written.
		InUse,       ///< Another copy of the program runs, so nothing can be changed.
		Decided,     ///< All is here, and the program has to start again.
	};

	/** What the files are fetched for. */
	enum class Reason : uint8_t {
		FirstStart, ///< Some are not there.
		Update,     ///< There is a new version.
		Repair,     ///< Some are not what they should be.
	};

	/** A file that was not what it should be. */
	struct WrongFile {
		std::string name{};   ///< What the player calls it: the graphics set, or the file.
		bool missing = false; ///< Whether it was not there at all.
	};

	~GameUpdates();

	bool HandleStart(std::span<char * const> arguments);
	bool HandleMissingFiles();
	void HandleEnd(std::span<char * const> arguments);

	/** Does the program look after its files at all? A program that somebody has built does not. */
	bool IsActive() const { return this->own.has_value(); }
	const GameFileList &GetOwnFiles() const { return *this->own; }
	const std::filesystem::path &GetFolder() const { return this->game; }
	bool HasMissingFiles() const { return !this->missing.empty(); }
	size_t GetMissingCount() const { return this->missing.size(); }
	bool HasBaseGraphics() const;

	void BeginFirstStart();
	void EndFirstStart();
	void Look(bool asked);
	void BeginUpdate();
	void BeginCheck(bool quiet = false);
	void Cancel();
	void Loop();
	bool CanStartAgain() const;
	bool StartAgain();

	Step GetStep() const { return this->step; }
	Reason GetReason() const { return this->reason; }
	GameFilesFetcher *GetFetcher() const { return this->fetcher.get(); }
	const NewestVersion *GetOffer() const { return this->offer.has_value() ? &*this->offer : nullptr; }
	uint64_t GetOfferBytes() const { return this->offer_bytes; }
	uint64_t GetOfferGoneBytes() const { return this->offer_gone_bytes; }
	bool IsOfferNews() const;
	bool WasUpdated() const { return this->was_updated; }
	const std::string &GetFailedVersion() const { return this->failed_name; }
	uint64_t GetRead() const { return this->read; }
	const std::vector<WrongFile> &GetWrongFiles() const { return this->wrong; }
	size_t GetWrongCount() const { return this->read_result.size(); }

	std::string join{};      ///< The game that is joined now, because the player wanted that before the program has started again. Empty for none.
	std::string join_next{}; ///< The game that is joined after the program has started again. Empty for none.

private:
	class Text;

	std::filesystem::path program{};        ///< The program.
	std::filesystem::path game{};           ///< The folder it lies in.
	std::optional<GameFileList> own{};      ///< All files of this version.
	std::vector<uint32_t> missing{};        ///< Those of them that are not there.
	GameFilesInUse in_use{};                ///< Tells other copies that this one runs.
	GameFilesInUse fetching{FETCHING_LOCK}; ///< Tells them that this one fetches files.

	Step step = Step::Idle;                 ///< What it is busy with.
	Reason reason = Reason::FirstStart;     ///< What the files are fetched for.
	std::unique_ptr<PartNetwork> network{}; ///< The way to the internet.
	std::shared_ptr<Text> text{};           ///< A text that is being fetched.
	std::optional<NewestVersion> newest{};  ///< A newer version of which the list of files is still to come.
	std::optional<NewestVersion> offer{};   ///< A newer version.
	std::optional<GameFileList> offer_files{}; ///< All its files. There are none if this program cannot put it in.
	std::string offer_text{};               ///< The list of them as it came.
	std::vector<uint32_t> offer_wanted{};   ///< Those of them that are not here.
	uint64_t offer_bytes = 0;               ///< How much there is to fetch for them.
	uint64_t offer_gone_bytes = 0;          ///< How much goes from the disk, because that version does not need it any more.
	std::optional<GameFileList> next{};     ///< All files of the version that is being fetched.
	std::string next_text{};                ///< The list of them as it came.
	std::vector<uint32_t> wanted{};         ///< Those of them that are fetched.
	std::unique_ptr<GameFilesFetcher> fetcher{}; ///< Fetches them.
	std::vector<WrongFile> wrong{};         ///< The files that were not what they should be, a graphics set only once.
	bool runs = false;                      ///< Whether the program has come as far as the main menu, or a game.
	bool was_updated = false;               ///< Whether this is the first start of this version.
	bool is_mixed = false;                  ///< Whether this may be another program than the one of the files, or some of them are of another version. Then it does not show that the new version works, and the next start sees to it.
	bool start_again = false;               ///< Whether the program starts again after its end.
	uint32_t failed_serial = 0;             ///< The number of a version that did not start.
	std::string failed_name{};              ///< Its name, if that has just happened. Empty otherwise.

	std::thread reader{};                   ///< Reads every file.
	std::vector<uint32_t> read_result{};    ///< The files that it found to be wrong.
	bool quiet = false;                     ///< Whether nobody has asked for the check, so nothing is said when all is right.
	std::atomic<bool> read_ended = false;   ///< Whether it has finished.
	std::atomic<bool> read_stop = false;    ///< Ends its work.
	std::atomic<uint64_t> read = 0;         ///< How much it has read.

	void HandleRunning();
	void HandleText();
	void HandleReader();
	void FetchWithoutWindow();
	void BeginFetching(Reason reason);
	void Decide();
	void ForgetCheck();
	void NoteFailure();
	void ReadFailure();
};

extern GameUpdates _game_updates;

#endif /* GAME_UPDATES_H */

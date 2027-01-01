/*
 * This file is part of OpenTTD.
 * OpenTTD is free software; you can redistribute it and/or modify it under the terms of the GNU General Public License as published by the Free Software Foundation, version 2.
 * OpenTTD is distributed in the hope that it will be useful, but WITHOUT ANY WARRANTY; without even the implied warranty of MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.
 * See the GNU General Public License for more details. You should have received a copy of the GNU General Public License along with OpenTTD. If not, see <https://www.gnu.org/licenses/old-licenses/gpl-2.0>.
 */

/**
 * @file game_files_fetch.cpp Fetches parts of the game from the internet, one after the other, and goes on where it stopped.
 *
 * What is fetched lies in update/parts under its checksum, with ".part" behind it until it is whole and right. So a later start finds how far an earlier one came. While one
 * part is unpacked the next one is fetched already.
 */

#include "stdafx.h"
#include "game_files_fetch.h"
#include "core/format.hpp"
#include "core/string_consumer.hpp"
#include "debug.h"
#include "fileio_type.h"
#include "game_files_change.h"
#include "game_files_unpack.h"
#include "network/core/config.h"
#include "network/network.h"
#include "network/network_content.h"
#include "string_func.h"
#include "thread.h"

#include <numeric>
#include <tuple>

#include "safeguards.h"

static constexpr uint MAX_TRIES = 3;    ///< How often a part is tried before the player is asked.
static constexpr uint MAX_BREAKS = 20;  ///< How often a connection may break within one part before that counts as a try.
static constexpr uint64_t SPARE_ROOM = 200 * 1000 * 1000; ///< What stays free on the disk, for saved games and for Windows.
static constexpr std::chrono::seconds TIMES_TO_NEXT_TRY[] = {std::chrono::seconds(15), std::chrono::seconds(30), std::chrono::seconds(60)}; ///< How long it waits when nobody answers.
static constexpr std::chrono::seconds SPEED_TIME{30}; ///< The speed is that of so many seconds.

/** Something small that each server always has, to see whether it is there at all. An address that the server does not know counts as no answer. */
static constexpr std::array<std::string_view, to_underlying(PartServer::End)> PROBE_ADDRESSES = {"https://github.com/robots.txt", "https://www.openttd.org/"};

/** @copydoc PartNetwork::GetRoom */
uint64_t PartNetwork::GetRoom(const std::filesystem::path &folder) const
{
	std::error_code error;
	const std::filesystem::space_info space = std::filesystem::space(folder, error);
	return error ? UINT64_MAX : space.available; // Who does not know must not stand in the way.
}

/** A part that comes. What it has to say is kept until somebody asks: it is called while others are being called. */
class GameFilesFetcher::Download : public HTTPCallback {
public:
	/** What became of it. */
	enum class Result : uint8_t {
		Running,    ///< It still comes.
		Broken,     ///< The connection ended before its end.
		NotWritten, ///< It could not be written.
		TooLong,    ///< More came than there should be.
		Whole,      ///< All of it is here.
	};

	const size_t index;               ///< Which part it is.
	const uint64_t bytes;             ///< Its size.
	const bool may_differ;            ///< Whether it may have another size: the content server of OpenTTD packs its files as it likes, and only what comes out of them counts.
	uint64_t here = 0;                ///< How much of it is here.
	uint64_t received = 0;            ///< How much of that came now.
	Result result = Result::Running;  ///< What became of it.
	bool dropped = false;             ///< Whether nobody waits for it any more.
	FileChecksum checksum{};          ///< Its checksum, when it is whole.

	Download(size_t index, uint64_t bytes, bool may_differ) : index(index), bytes(bytes), may_differ(may_differ) {}

	/**
	 * Go on with what is on the disk already.
	 * @param path The file.
	 * @param known The checksum of so many bytes of it, when that is known.
	 * @return Whether it can be written.
	 */
	bool Open(const std::filesystem::path &path, const std::pair<uint64_t, FileChecksummer> &known)
	{
		std::error_code error;
		const auto size = std::filesystem::file_size(path, error);
		if (!error && size > this->GetMaxBytes()) std::filesystem::remove(path, error);

		const std::string name = FS2OTTD(path.native());
		if (!error && size == known.first) {
			this->here = known.first;
			this->sum = known.second;
		} else if (auto file = FileHandle::Open(name, "rb"); file.has_value()) {
			std::vector<uint8_t> buffer(256 * 1024);
			while (const size_t read = fread(buffer.data(), 1, buffer.size(), *file)) {
				this->sum.Add(std::span{buffer}.first(read));
				this->here += read;
			}
		}
		/* A program that looks for viruses may still hold what was closed a moment ago. */
		this->file = FileHandle::Open(name, "ab");
		for (int i = 0; i < 10 && !this->file.has_value(); i++) {
			CSleep(50);
			this->file = FileHandle::Open(name, "ab");
		}
		if (this->file.has_value() && this->here == this->bytes) this->Finish();
		return this->file.has_value() || this->result == Result::Whole;
	}

	/** Get the checksum of what is here, as long as it is not whole. */
	std::pair<uint64_t, FileChecksummer> GetSum() const { return {this->here, this->sum}; }

	/** Nobody waits for it any more. What came stays on the disk. */
	void Drop()
	{
		this->dropped = true;
		this->file.reset();
	}

	bool IsCancelled() const override { return this->dropped || this->result != Result::Running; }

	void OnFailure() override
	{
		if (!this->IsCancelled()) this->End(Result::Broken);
	}

	void OnReceiveData(UniqueBuffer<char> data) override
	{
		if (this->IsCancelled()) return;
		if (data == nullptr) {
			if (this->here == this->bytes || this->may_differ) this->Finish(); else this->End(Result::Broken);
		} else if (this->here + data.size() > this->GetMaxBytes()) {
			this->End(Result::TooLong);
		} else if (fwrite(data.get(), 1, data.size(), *this->file) != data.size()) {
			this->End(Result::NotWritten);
		} else {
			this->sum.Add({reinterpret_cast<const uint8_t *>(data.get()), data.size()});
			this->here += data.size();
			this->received += data.size();
		}
	}

private:
	std::optional<FileHandle> file{}; ///< The file it goes into.
	FileChecksummer sum{};            ///< The checksum so far.

	uint64_t GetMaxBytes() const { return this->may_differ ? this->bytes * 2 : this->bytes; }

	void End(Result result)
	{
		this->result = result;
		this->file.reset();
	}

	void Finish()
	{
		const bool closed = this->file->Close() == 0;
		this->End(closed ? Result::Whole : Result::NotWritten);
		this->checksum = this->sum.Finish();
	}
};

/** Tries whether a server is there at all. */
class GameFilesFetcher::Probe : public HTTPCallback {
public:
	std::optional<bool> answers{}; ///< Whether it is, as soon as that is known.
	bool dropped = false;          ///< Whether nobody waits for it any more.

	bool IsCancelled() const override { return this->dropped || this->answers.has_value(); }
	void OnFailure() override { if (!this->answers.has_value()) this->answers = false; }
	void OnReceiveData(UniqueBuffer<char>) override { this->answers = true; }
};

/**
 * Begin to fetch.
 * @param network The way to the internet.
 * @param game The folder of the game.
 * @param list All files of the version.
 * @param wanted Which of them are wanted.
 * @param into_place Whether the files go to their places at once, because there is nothing yet. Otherwise they wait in update/new.
 */
GameFilesFetcher::GameFilesFetcher(PartNetwork &network, std::filesystem::path game, const GameFileList &list, std::span<const uint32_t> wanted, bool into_place) :
	network(network), game(std::move(game)), list(list), into_place(into_place)
{
	for (const FilePart &part : this->list.parts) {
		Work w{&part, {}, part.address};
		for (uint32_t index : wanted) {
			const GameFile &file = this->list.files[index];
			if (&this->list.parts[file.part] == &part) w.files.push_back(&file);
		}
		if (w.files.empty()) continue;

		std::error_code error;
		if (std::filesystem::exists(this->GetFetchedPath(w, true), error)) {
			std::filesystem::remove(this->GetFetchedPath(w, false), error); // What is whole counts.
			w.step = Step::Fetched;
			w.here = part.bytes;
		} else if (const auto size = std::filesystem::file_size(this->GetFetchedPath(w, false), error); !error) {
			w.here = size;
		}
		this->total += part.bytes;
		this->work.push_back(std::move(w));
	}
	std::error_code error;
	std::filesystem::create_directories(this->game / std::filesystem::path(FETCHED_FOLDER), error);
}

/** Stop everything. What is on the disk stays there for the next time. */
GameFilesFetcher::~GameFilesFetcher()
{
	this->StopDownload();
	this->unpack_stop = true;
	if (this->unpacker.joinable()) this->unpacker.join();
}

/** Get where a part lies. @param w The part. @param whole Whether all of it is here and right. */
std::filesystem::path GameFilesFetcher::GetFetchedPath(const Work &w, bool whole) const
{
	return this->game / std::filesystem::path(fmt::format("{}/{}{}", FETCHED_FOLDER, FormatArrayAsHex(w.part->checksum, false), whole ? "" : ".part"));
}

/** Get where a file waits for its place. */
std::filesystem::path GameFilesFetcher::GetPlace(const GameFile &file) const
{
	return this->game / std::filesystem::path(OTTD2FS(fmt::format("{}/{}", NEW_FILES_FOLDER, file.path)));
}

/** Go to another state. */
void GameFilesFetcher::SetState(State state)
{
	this->state = state;
	this->speed.clear();
}

/** Stop what comes from the internet. */
void GameFilesFetcher::StopDownload()
{
	if (this->download != nullptr) {
		Work &w = this->work[this->download->index];
		w.step = Step::Waiting;
		w.here = this->download->here;
		if (this->download->result == Download::Result::Running) w.sum = this->download->GetSum();
		this->download->Drop();
		this->download.reset();
	}
	if (this->finding != nullptr) *this->finding = false;
	this->finding.reset();
	for (auto &probe : this->probes) {
		if (probe != nullptr) probe->dropped = true;
		probe.reset();
	}
}

/** The player wants a pause. */
void GameFilesFetcher::Pause()
{
	if (this->state == State::Finished) return;
	this->StopDownload();
	this->SetState(State::Paused);
}

/** The player wants to go on, or to try again. */
void GameFilesFetcher::GoOn()
{
	if (this->state == State::Fetching || this->state == State::Finished) return;
	for (Work &w : this->work) w.tries = w.breaks = 0;
	this->silent.fill(false);
	this->SetState(State::Fetching);
}

/**
 * Is there room on the disk for a part and for what comes out of it? Otherwise work out how much is missing for all that is still to come.
 * @param index The part.
 */
bool GameFilesFetcher::HasRoom(size_t index)
{
	const auto get_files = [](const Work &w) {
		return std::accumulate(w.files.begin(), w.files.end(), uint64_t{0}, [](uint64_t bytes, const GameFile *file) { return bytes + file->bytes; });
	};
	const uint64_t room = this->network.GetRoom(this->game);
	const Work &w = this->work[index];
	const auto get_rest = [](const Work &w) { return w.part->bytes - std::min(w.here, w.part->bytes); };
	if (room == UINT64_MAX || room >= get_rest(w) + get_files(w) + SPARE_ROOM) return true;

	uint64_t files = 0, parts = 0, largest = 0;
	for (const Work &other : this->work) {
		if (other.step == Step::Ready) continue;
		files += get_files(other);
		parts += get_rest(other);
		largest = std::max(largest, get_rest(other));
	}
	/* When the files go to their places at once, a part goes as soon as it is unpacked. */
	const uint64_t needed = files + (this->into_place ? largest : parts) + SPARE_ROOM;
	this->missing_room = needed > room ? needed - room : SPARE_ROOM;
	return false;
}

/** Look what there is to do. Has to be called again and again. */
void GameFilesFetcher::Loop()
{
	this->network.Loop();
	this->HandleUnpacking();
	this->HandleDownload();
	this->HandleProbes();

	const auto now = this->network.GetTime();
	if ((this->state == State::Offline || this->state == State::NoAnswer) && now >= this->next_try) {
		this->silent.fill(false);
		this->SetState(State::Fetching);
	}
	/* What is here goes to its place also while a server does not answer. */
	if (this->state == State::Fetching || this->state == State::Offline || this->state == State::NoAnswer) this->UnpackNext();
	if (this->state != State::Fetching) return;

	if (this->speed.empty() || now >= this->speed.back().first + std::chrono::milliseconds(500)) this->speed.emplace_back(now, this->received);
	while (this->speed.size() > 2 && this->speed.front().first < now - SPEED_TIME) this->speed.pop_front();
	this->StartNext();
}

/** Begin to unpack a part that is here, if none is being unpacked. */
void GameFilesFetcher::UnpackNext()
{
	if (this->unpacker.joinable()) return;
	const auto it = std::ranges::find(this->work, Step::Fetched, &Work::step);
	if (it != this->work.end()) this->StartUnpacking(it - this->work.begin());
}

/** Fetch what can be fetched now. */
void GameFilesFetcher::StartNext()
{
	if (this->download != nullptr || this->finding != nullptr || this->probes[0] != nullptr) return;

	/* What did not come waits until all others were tried. */
	const Work *next = nullptr;
	bool silence = false;
	bool waiting = false;
	for (const Work &w : this->work) {
		if (w.step != Step::Waiting) continue;
		waiting = true;
		if (w.tries >= MAX_TRIES) continue;
		if (this->silent[to_underlying(w.GetServer())]) {
			silence = true;
		} else if (next == nullptr || std::tie(w.tries, w.silences) < std::tie(next->tries, next->silences)) {
			next = &w;
		}
	}

	if (next != nullptr) {
		const size_t index = next - this->work.data();
		if (!this->HasRoom(index)) {
			this->SetState(State::DiskFull);
		} else if (next->address.empty()) {
			this->FindAddresses();
		} else {
			this->StartDownload(index);
		}
	} else if (this->unpacker.joinable() || std::ranges::find(this->work, Step::Fetched, &Work::step) != this->work.end()) {
		return; // First all that is here goes to its place.
	} else if (silence) {
		this->StartProbes();
	} else {
		this->SetState(waiting ? State::Missing : State::Finished);
	}
}

/** Fetch a part, or what is missing of it. */
void GameFilesFetcher::StartDownload(size_t index)
{
	Work &w = this->work[index];
	this->present = index;
	w.step = Step::Fetching;
	this->download = std::make_shared<Download>(index, w.part->bytes, w.part->IsFromContentServer());
	if (!this->download->Open(this->GetFetchedPath(w, false), w.sum)) {
		this->StopDownload();
		this->SetState(State::NotWritten);
		return;
	}
	w.here = this->download->here;
	if (this->download->result != Download::Result::Whole) this->network.Connect(w.address, this->download, w.here);
}

/** Look what became of the part that comes. */
void GameFilesFetcher::HandleDownload()
{
	if (this->download == nullptr) return;

	const size_t index = this->download->index;
	Work &w = this->work[index];
	this->received += this->download->here - w.here;
	w.here = this->download->here;
	if (this->download->received > 0) this->rounds = 0;
	if (this->download->result == Download::Result::Running) return;

	const std::shared_ptr<Download> finished = std::exchange(this->download, nullptr);
	w.step = Step::Waiting;
	w.sum = finished->result == Download::Result::Broken ? finished->GetSum() : std::pair<uint64_t, FileChecksummer>{};
	std::error_code error;
	switch (finished->result) {
		case Download::Result::Running: NOT_REACHED();

		case Download::Result::Broken:
			if (finished->received == 0) {
				/* Nothing came at all. It is seen at once whether the server is there. */
				this->silent[to_underlying(w.GetServer())] = true;
				this->silent_part = index;
				w.silences++;
				this->StartProbes();
			} else if (++w.breaks > MAX_BREAKS) {
				w.breaks = 0;
				w.tries++;
			}
			break;

		case Download::Result::NotWritten:
			this->SetState(this->HasRoom(index) ? State::NotWritten : State::DiskFull);
			break;

		case Download::Result::TooLong:
		case Download::Result::Whole:
			if (finished->result == Download::Result::Whole && (finished->checksum == w.part->checksum || finished->may_differ)) {
				/* With this name it need not be read again when the program ends now. If somebody holds it at the moment, the name has to wait. */
				std::filesystem::rename(this->GetFetchedPath(w, false), this->GetFetchedPath(w, true), error);
				w.compared = true;
				w.step = Step::Fetched;
				break;
			}
			Debug(net, 0, "{} came, but it is not what it should be", w.part->name);
			std::filesystem::remove(this->GetFetchedPath(w, false), error);
			w.here = 0;
			w.tries++;
			break;
	}
}

/**
 * A part did not come, although its server is there.
 * @param w The part.
 */
void GameFilesFetcher::CountTry(Work &w)
{
	w.tries++;
	if (w.tries < MAX_TRIES || w.here == 0) return;

	/* It may be that the server cannot begin in the middle. So the last try begins at the front. */
	std::error_code error;
	std::filesystem::remove(this->GetFetchedPath(w, false), error);
	w.here = 0;
	w.tries--;
}

/** Ask the content server where it has its parts. */
void GameFilesFetcher::FindAddresses()
{
	std::vector<const FilePart *> parts;
	std::vector<size_t> indices;
	for (size_t i = 0; i < this->work.size(); i++) {
		if (this->work[i].step != Step::Waiting || !this->work[i].address.empty()) continue;
		parts.push_back(this->work[i].part);
		indices.push_back(i);
	}
	this->present = indices.front();
	this->finding = std::make_shared<bool>(true);
	this->network.FindAddresses(parts, [this, finding = this->finding, indices](const std::vector<std::string> &addresses) {
		if (!*finding) return;
		this->finding.reset();
		if (addresses.size() != indices.size()) {
			this->silent[to_underlying(PartServer::Content)] = true;
			this->silent_part.reset();
			this->StartProbes();
			return;
		}
		for (size_t i = 0; i < indices.size(); i++) {
			Work &w = this->work[indices[i]];
			w.address = addresses[i];
			this->find_tries = 0;
			if (w.address.empty()) w.tries = MAX_TRIES; // The server does not have it any more.
		}
	});
}

/** Parts do not come. See whether that is because of the servers, or of the way to them. */
void GameFilesFetcher::StartProbes()
{
	for (size_t i = 0; i < this->probes.size(); i++) {
		this->probes[i] = std::make_shared<Probe>();
		this->network.Connect(std::string{PROBE_ADDRESSES[i]}, this->probes[i], 0);
	}
}

/** Look which servers are there. */
void GameFilesFetcher::HandleProbes()
{
	if (this->probes[0] == nullptr || !std::ranges::all_of(this->probes, [](const auto &probe) { return probe->answers.has_value(); })) return;

	uint away = 0;
	std::array<bool, to_underlying(PartServer::End)> answers{};
	for (size_t i = 0; i < this->probes.size(); i++) {
		answers[i] = *this->probes[i]->answers;
		this->probes[i].reset();
		if (!answers[i]) away++;
	}

	const bool finds = this->silent[to_underlying(PartServer::Content)] && !this->silent_part.has_value();
	if (finds && answers[to_underlying(PartServer::Content)]) this->find_tries++;

	bool waits = false;  // Whether something is needed from a server that is away.
	bool others = false; // Whether something else can be fetched meanwhile.
	for (size_t i = 0; i < this->work.size(); i++) {
		Work &w = this->work[i];
		if (w.step != Step::Waiting) continue;
		const size_t server = to_underlying(w.GetServer());
		if (this->silent[server] && !answers[server]) {
			w.tries = 0;
			waits = true;
			this->silent_server = w.GetServer();
			continue;
		}
		/* The server is there and does not give it. */
		if (this->silent[server] && i == this->silent_part) this->CountTry(w);
		if (w.address.empty() && this->find_tries >= MAX_TRIES) w.tries = MAX_TRIES;
		if (w.tries < MAX_TRIES) others = true;
	}
	for (size_t i = 0; i < answers.size(); i++) if (answers[i]) this->silent[i] = false;
	if (!waits || (others && away < answers.size())) return;

	this->next_try = this->network.GetTime() + TIMES_TO_NEXT_TRY[std::min<size_t>(this->rounds++, std::size(TIMES_TO_NEXT_TRY) - 1)];
	this->SetState(away == answers.size() ? State::Offline : State::NoAnswer);
}

/** Take the wanted files out of a part, in a thread of its own. */
void GameFilesFetcher::StartUnpacking(size_t index)
{
	Work &w = this->work[index];
	w.step = Step::Unpacking;
	this->unpacked = index;
	this->unpack_result = Unpacked::Working;

	const auto run = [this, &w]() { this->unpack_result = this->Unpack(w); };
	if (!StartNewThread(&this->unpacker, "ottd:unpack", [run]() { run(); })) {
		run();
		this->HandleUnpacking();
	}
}

/**
 * Take the wanted files out of a part. Everything that waits for the disk, or for a program that looks for viruses in every new file, is done here, so that the window does not stand still.
 * @param w The part.
 * @return What became of them.
 */
GameFilesFetcher::Unpacked GameFilesFetcher::Unpack(const Work &w) const
{
	const std::filesystem::path fetched = this->GetFetchedPath(w, true);
	const std::filesystem::path fresh = this->GetFetchedPath(w, false);
	std::error_code error;
	if (std::filesystem::exists(fresh, error) && !MoveWithPatience(fresh, fetched, &this->unpack_stop)) return Unpacked::NotWritten;
	if (!std::filesystem::exists(fetched, error)) return Unpacked::Wrong; // Somebody has taken it away.
	if (!WriteToDisk(fetched, &this->unpack_stop)) return Unpacked::NotWritten;

	const auto get_place = [this](const GameFile &file) { return this->game / std::filesystem::path(OTTD2FS(file.path)); };
	if (w.part->kind == PartKind::File && this->into_place && !w.part->IsFromContentServer()) {
		/* It is the file already, and nobody needs it twice. What lies here from an earlier start may have lost something when the power went. */
		if (!w.compared && GetChecksumOfFile(FS2OTTD(fetched.native()), &this->unpack_stop) != w.part->checksum) return Unpacked::Wrong;
		return MoveWithPatience(fetched, get_place(*w.files.front()), &this->unpack_stop) ? Unpacked::Right : Unpacked::NotWritten;
	}

	if (!UnpackGameFiles(w.part->kind, fetched, w.files, [this](const GameFile &file) { return this->GetPlace(file); }, this->unpack_stop)) return Unpacked::Wrong;
	if (this->into_place) {
		for (const GameFile *file : w.files) {
			if (!MoveWithPatience(this->GetPlace(*file), get_place(*file), &this->unpack_stop)) return Unpacked::NotWritten;
		}
		std::filesystem::remove(fetched, error);
	}
	return Unpacked::Right;
}

/** Look whether the files are out of the part. */
void GameFilesFetcher::HandleUnpacking()
{
	if (this->unpacked >= this->work.size() || this->work[this->unpacked].step != Step::Unpacking || this->unpack_result == Unpacked::Working) return;
	if (this->unpacker.joinable()) this->unpacker.join();

	Work &w = this->work[this->unpacked];
	if (this->unpack_result == Unpacked::Right) {
		w.step = Step::Ready;
		return;
	}

	w.step = Step::Fetched;
	if (!this->HasRoom(this->unpacked)) {
		if (this->state != State::Paused) this->SetState(State::DiskFull);
		return;
	}
	if (this->unpack_result == Unpacked::NotWritten) {
		this->SetState(State::NotWritten);
		return;
	}
	/* Its checksum was right, and yet it is not what it should be: the disk has lost something, or the list is wrong. */
	Debug(net, 0, "{} cannot be unpacked", w.part->name);
	std::error_code error;
	std::filesystem::remove(this->GetFetchedPath(w, true), error);
	w.step = Step::Waiting;
	w.here = 0;
	w.tries++;
}

/** Get how much is here. */
uint64_t GameFilesFetcher::GetDone() const
{
	uint64_t done = 0;
	for (const Work &w : this->work) {
		const uint64_t here = w.step == Step::Fetching && this->download != nullptr ? this->download->here : w.here;
		done += w.step == Step::Waiting || w.step == Step::Fetching ? std::min(here, w.part->bytes) : w.part->bytes;
	}
	return done;
}

/** Get how much of the parts that did not come is missing. */
uint64_t GameFilesFetcher::GetMissingBytes() const
{
	uint64_t bytes = 0;
	for (const Work &w : this->work) bytes += w.step == Step::Waiting ? w.part->bytes : 0;
	return bytes;
}

/** Get the name of what is fetched now. */
std::string_view GameFilesFetcher::GetPresentName() const
{
	return this->present < this->work.size() ? std::string_view{this->work[this->present].part->name} : std::string_view{};
}

/** Get the number of what is fetched now, from one on. */
size_t GameFilesFetcher::GetPresentNumber() const
{
	return this->present + 1;
}

/** Get the name of a part that did not come at first and is tried again later, while others come. */
std::optional<std::string_view> GameFilesFetcher::GetSkippedName() const
{
	if (this->download == nullptr) return std::nullopt;
	for (size_t i = 0; i < this->work.size(); i++) {
		const Work &w = this->work[i];
		if (w.step == Step::Waiting && i != this->present && (w.tries > 0 || this->silent[to_underlying(w.GetServer())])) return w.part->name;
	}
	return std::nullopt;
}

/** Get the names of the parts that did not come. */
std::vector<std::string_view> GameFilesFetcher::GetMissingNames() const
{
	std::vector<std::string_view> names;
	for (const Work &w : this->work) {
		if (w.step == Step::Waiting) names.push_back(w.part->name);
	}
	return names;
}

/** Get how long the rest takes, as soon as that can be said. */
std::optional<std::chrono::seconds> GameFilesFetcher::GetTimeLeft() const
{
	if (this->state != State::Fetching || this->speed.size() < 2) return std::nullopt;
	const auto time = std::chrono::duration_cast<std::chrono::milliseconds>(this->speed.back().first - this->speed.front().first);
	const uint64_t bytes = this->speed.back().second - this->speed.front().second;
	if (time < std::chrono::seconds(10) || bytes == 0) return std::nullopt;
	const uint64_t left = this->total - std::min(this->total, this->GetDone());
	return std::chrono::seconds(left / 1000 * time.count() / bytes);
}

/** Get how long it still waits before it tries again. */
std::chrono::seconds GameFilesFetcher::GetTimeToNextTry() const
{
	return std::max(std::chrono::seconds(0), std::chrono::ceil<std::chrono::seconds>(this->next_try - this->network.GetTime()));
}

/** The way to the internet that the game has. */
class GamePartNetwork : public PartNetwork, public ContentCallback {
	static constexpr std::chrono::seconds PATIENCE{15}; ///< How long the content server may take for its next word.

	/** What the content server is asked for. */
	struct Search {
		std::vector<const FilePart *> parts;                     ///< The parts.
		std::vector<ContentID> ids;                              ///< Their numbers there, as far as they are known.
		std::function<void(std::vector<std::string>)> answer;    ///< Waits for the addresses.
		std::chrono::steady_clock::time_point last_word;         ///< When the server said something the last time.
		bool asks_addresses = false;                             ///< Whether the numbers are known, and it is asked for the addresses.
	};
	std::shared_ptr<Search> search{}; ///< What it is asked for now.

	/** Gets the addresses. */
	class AddressList : public HTTPCallback {
		std::string text{}; ///< What came.
	public:
		GamePartNetwork *owner;               ///< Who waits for it.
		const std::shared_ptr<Search> search; ///< What was asked for.

		AddressList(GamePartNetwork *owner, std::shared_ptr<Search> search) : owner(owner), search(std::move(search)) {}
		bool IsCancelled() const override { return this->search->answer == nullptr; }
		void OnFailure() override { if (!this->IsCancelled()) this->owner->Answer({}); }
		void OnReceiveData(UniqueBuffer<char> data) override
		{
			if (this->IsCancelled()) return;
			if (data != nullptr) {
				this->text.append(data.get(), data.size());
			} else {
				this->owner->Answer(this->owner->ReadAddresses(this->text));
			}
		}
	};

	/** Say what was found. */
	void Answer(std::vector<std::string> addresses)
	{
		const std::shared_ptr<Search> found = std::exchange(this->search, nullptr);
		if (found == nullptr) return;
		std::exchange(found->answer, nullptr)(std::move(addresses));
	}

	/** Read the lines with number, kind, size and address of each thing. */
	std::vector<std::string> ReadAddresses(std::string_view text) const
	{
		std::vector<std::string> addresses(this->search->parts.size());
		StringConsumer all{text};
		while (all.AnyBytesLeft()) {
			StringConsumer line{all.ReadUntilChar('\n', StringConsumer::SKIP_ONE_SEPARATOR)};
			const ContentID id = line.ReadIntegerBase<uint32_t>(10, INVALID_CONTENT_ID);
			for (int i = 0; i < 3; i++) line.SkipUntilChar(',', StringConsumer::SKIP_ONE_SEPARATOR);
			const auto it = std::ranges::find(this->search->ids, id);
			if (id != INVALID_CONTENT_ID && it != this->search->ids.end() && line.PeekIf("http")) addresses[it - this->search->ids.begin()] = line.GetLeftData();
		}
		return addresses;
	}

	/** Ask for the addresses of what is known by now. */
	void AskAddresses()
	{
		format_buffer request;
		for (ContentID id : this->search->ids) {
			if (id != INVALID_CONTENT_ID) request.format("{}\n", id);
		}
		if (request.empty()) {
			this->Answer({});
			return;
		}
		this->search->asks_addresses = true;
		NetworkHTTPSocketHandler::Connect(NetworkContentMirrorUriString(), std::make_shared<AddressList>(this, this->search), request.to_string());
	}

public:
	GamePartNetwork() { _network_content_client.AddCallback(this); }

	~GamePartNetwork() override
	{
		if (this->search != nullptr) this->search->answer = nullptr;
		_network_content_client.RemoveCallback(this);
	}

	void Connect(const std::string &address, std::shared_ptr<HTTPCallback> callback, uint64_t from) override
	{
		if (_network_available) {
			NetworkHTTPSocketHandler::Connect(address, std::move(callback), {}, from);
		} else {
			callback->OnFailure();
		}
	}

	void FindAddresses(const std::vector<const FilePart *> &parts, std::function<void(std::vector<std::string>)> answer) override
	{
		if (this->search != nullptr) this->search->answer = nullptr;
		this->search.reset();
		if (!_network_available) {
			answer({});
			return;
		}
		this->search = std::make_shared<Search>(Search{parts, std::vector<ContentID>(parts.size(), INVALID_CONTENT_ID), std::move(answer), this->GetTime()});
		ContentVector wanted;
		for (const FilePart *part : parts) {
			auto ci = std::make_unique<ContentInfo>();
			ci->type = part->type;
			ci->unique_id = part->unique_id;
			ci->md5sum = part->md5sum;
			wanted.push_back(std::move(ci));
		}
		_network_content_client.RequestContentList(&wanted, true);
	}

	void OnConnect(bool success) override
	{
		if (!success && this->search != nullptr && !this->search->asks_addresses) this->Answer({});
	}

	void OnDisconnect() override { this->OnConnect(false); }

	void OnReceiveContentInfo(const ContentInfo &ci) override
	{
		if (this->search == nullptr || this->search->asks_addresses) return;
		for (size_t i = 0; i < this->search->parts.size(); i++) {
			const FilePart &part = *this->search->parts[i];
			if (part.type == ci.type && part.unique_id == ci.unique_id && part.md5sum == ci.md5sum) this->search->ids[i] = ci.id;
		}
		this->search->last_word = this->GetTime();
		if (std::ranges::none_of(this->search->ids, [](ContentID id) { return id == INVALID_CONTENT_ID; })) this->AskAddresses();
	}

	void Loop() override
	{
		/* The server says nothing about what it does not have. */
		if (this->search != nullptr && !this->search->asks_addresses && this->GetTime() > this->search->last_word + PATIENCE) this->AskAddresses();
	}
};

/** Get the way to the internet. */
std::unique_ptr<PartNetwork> MakePartNetwork()
{
	return std::make_unique<GamePartNetwork>();
}

/*
 * This file is part of OpenTTD.
 * OpenTTD is free software; you can redistribute it and/or modify it under the terms of the GNU General Public License as published by the Free Software Foundation, version 2.
 * OpenTTD is distributed in the hope that it will be useful, but WITHOUT ANY WARRANTY; without even the implied warranty of MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.
 * See the GNU General Public License for more details. You should have received a copy of the GNU General Public License along with OpenTTD. If not, see <https://www.gnu.org/licenses/old-licenses/gpl-2.0>.
 */

/** @file game_files_unpack.cpp Takes the files of the game out of what was fetched. Nothing counts before its size and its checksum are right. */

#include "stdafx.h"
#include "game_files_unpack.h"
#include "core/format.hpp"
#include "fileio_type.h"
#include "game_files_change.h"
#include "string_func.h"

#include <utility>

#ifdef WITH_LIBLZMA
#	include <lzma.h>
#endif
#ifdef WITH_ZLIB
#	include <zlib.h>
#endif

#include "safeguards.h"

/** Takes bytes, one piece after the other. */
class ByteSink {
public:
	virtual ~ByteSink() = default;

	/**
	 * Take the next bytes.
	 * @param data The bytes.
	 * @return Whether it can go on.
	 */
	virtual bool Take(std::span<const uint8_t> data) = 0;

	/**
	 * There is no more to come.
	 * @return Whether all is right.
	 */
	virtual bool End() = 0;
};

/** Writes one file of the game, and compares it with what the list says. */
class GameFileWriter {
	const GameFile &file;            ///< What it has to be.
	const std::filesystem::path path; ///< Where it goes.
	std::optional<FileHandle> handle; ///< The open file.
	const std::atomic<bool> &stop;   ///< Ends the work.
	FileChecksummer sum{};           ///< The checksum so far.
	uint64_t bytes = 0;              ///< The size so far.

public:
	GameFileWriter(const GameFile &file, std::filesystem::path path, const std::atomic<bool> &stop) : file(file), path(std::move(path)), stop(stop)
	{
		std::error_code error;
		std::filesystem::create_directories(this->path.parent_path(), error);
		this->handle = FileHandle::Open(FS2OTTD(this->path.native()), "wb");
	}

	bool Take(std::span<const uint8_t> data)
	{
		this->bytes += data.size();
		if (!this->handle.has_value() || this->bytes > this->file.bytes) return false;
		this->sum.Add(data);
		return fwrite(data.data(), 1, data.size(), *this->handle) == data.size();
	}

	bool End()
	{
		if (!this->handle.has_value() || this->bytes != this->file.bytes || this->sum.Finish() != this->file.checksum) return false;
		const bool closed = this->handle->Close() == 0;
		this->handle.reset();
#ifndef _WIN32
		if (this->file.runs) {
			std::error_code error;
			std::filesystem::permissions(this->path, std::filesystem::perms::owner_exec | std::filesystem::perms::group_exec | std::filesystem::perms::others_exec, std::filesystem::perm_options::add, error);
			if (error) return false;
		}
#endif
		return closed && WriteToDisk(this->path, &this->stop);
	}
};

/** What comes is one file. */
class SingleFileSink : public ByteSink {
	GameFileWriter writer; ///< Writes it.

public:
	SingleFileSink(const GameFile &file, const PlaceOfFile &place, const std::atomic<bool> &stop) : writer(file, place(file), stop) {}

	bool Take(std::span<const uint8_t> data) override { return this->writer.Take(data); }
	bool End() override { return this->writer.End(); }
};

/** What comes is a tar with files. Those that nobody wants are skipped. */
class TarSink : public ByteSink {
	static constexpr size_t BLOCK = 512; ///< Everything in a tar begins at a multiple of this.

	const std::span<const GameFile * const> files; ///< The files that are wanted.
	const PlaceOfFile &place;                      ///< Where each goes.
	const bool own_folder;                         ///< Whether all files lie in a folder that has the name of the tar, and not under the path they have in the game.
	const std::atomic<bool> &stop;                 ///< Ends the work.

	std::array<uint8_t, BLOCK> header{};    ///< The header that is being read.
	size_t header_bytes = 0;                ///< How much of it is here.
	std::string long_name{};                ///< The name of the next file, when it is too long for its header.
	bool reads_long_name = false;           ///< Whether what comes now is such a name.
	std::optional<GameFileWriter> writer{}; ///< Writes the present file, if it is wanted.
	uint64_t left = 0;                      ///< What is still to come of the present file.
	size_t padding = 0;                     ///< What is still to be skipped after it.
	size_t written = 0;                     ///< How many files are finished.
	bool ended = false;                     ///< Whether the end of the tar was seen.

	/** Read a number of the header: octal digits, or for very large ones bytes behind a mark. */
	uint64_t ReadSize() const
	{
		const auto field = std::span{this->header}.subspan(124, 12);
		uint64_t size = 0;
		if ((field[0] & 0x80) != 0) {
			for (uint8_t b : field.subspan(4)) size = size << 8 | b;
			return size;
		}
		for (uint8_t b : field) {
			if (b >= '0' && b <= '7') size = size * 8 + (b - '0');
		}
		return size;
	}

	/** Read a text of the header. */
	std::string_view ReadText(size_t offset, size_t length) const
	{
		const std::string_view text{reinterpret_cast<const char *>(this->header.data()) + offset, length};
		return text.substr(0, text.find('\0'));
	}

	/** Find the file of the game that a name in the tar stands for. */
	const GameFile *FindFile(std::string_view name) const
	{
		if (name.starts_with("./")) name.remove_prefix(2);
		if (this->own_folder) {
			const size_t slash = name.find('/');
			if (slash == std::string_view::npos) return nullptr;
			name.remove_prefix(slash);
			const auto it = std::ranges::find_if(this->files, [&](const GameFile *file) { return file->path.ends_with(name); });
			return it == std::end(this->files) ? nullptr : *it;
		}
		const auto it = std::ranges::find(this->files, name, [](const GameFile *file) -> std::string_view { return file->path; });
		return it == std::end(this->files) ? nullptr : *it;
	}

	/** A header is here. */
	bool BeginFile()
	{
		if (std::ranges::all_of(this->header, [](uint8_t b) { return b == 0; })) {
			this->ended = true;
			return true;
		}
		this->left = this->ReadSize();
		this->padding = (BLOCK - this->left % BLOCK) % BLOCK;
		const char type = static_cast<char>(this->header[156]);
		this->reads_long_name = type == 'L';
		if (this->reads_long_name) {
			this->long_name.clear();
			return this->left < 4096;
		}

		std::string name = std::exchange(this->long_name, {});
		if (name.empty()) {
			const std::string_view folder = this->ReadText(257, 5) == "ustar" ? this->ReadText(345, 155) : std::string_view{};
			name = folder.empty() ? std::string{this->ReadText(0, 100)} : fmt::format("{}/{}", folder, this->ReadText(0, 100));
		}
		const GameFile *file = type == '0' || type == '\0' ? this->FindFile(name) : nullptr;
		if (file != nullptr) this->writer.emplace(*file, this->place(*file), this->stop);
		return this->left > 0 || this->EndFile();
	}

	/** All of the present file is here. */
	bool EndFile()
	{
		if (this->reads_long_name) {
			this->long_name.resize(std::min(this->long_name.size(), this->long_name.find('\0')));
			this->reads_long_name = false;
		}
		if (!this->writer.has_value()) return true;
		const bool right = this->writer->End();
		this->writer.reset();
		this->written++;
		return right;
	}

public:
	TarSink(std::span<const GameFile * const> files, const PlaceOfFile &place, bool own_folder, const std::atomic<bool> &stop) : files(files), place(place), own_folder(own_folder), stop(stop) {}

	bool Take(std::span<const uint8_t> data) override
	{
		while (!data.empty() && !this->ended) {
			if (this->left > 0) {
				const auto part = data.first(static_cast<size_t>(std::min<uint64_t>(data.size(), this->left)));
				if (this->reads_long_name) {
					this->long_name.append(reinterpret_cast<const char *>(part.data()), part.size());
				} else if (this->writer.has_value() && !this->writer->Take(part)) {
					return false;
				}
				this->left -= part.size();
				data = data.subspan(part.size());
				if (this->left == 0 && !this->EndFile()) return false;
			} else if (this->padding > 0) {
				const size_t skipped = std::min(data.size(), this->padding);
				this->padding -= skipped;
				data = data.subspan(skipped);
			} else {
				const size_t taken = std::min(data.size(), BLOCK - this->header_bytes);
				std::copy_n(data.begin(), taken, this->header.begin() + this->header_bytes);
				this->header_bytes += taken;
				data = data.subspan(taken);
				if (this->header_bytes < BLOCK) continue;
				this->header_bytes = 0;
				if (!this->BeginFile()) return false;
			}
		}
		return true;
	}

	bool End() override { return this->left == 0 && !this->writer.has_value() && this->written == this->files.size(); }
};

/** Something that is packed is unpacked and handed on. */
class Unpacker {
public:
	virtual ~Unpacker() = default;

	/**
	 * Unpack the next bytes.
	 * @param data The packed bytes. Empty at the end.
	 * @param sink Takes what comes out.
	 * @return Whether it can go on.
	 */
	virtual bool Unpack(std::span<const uint8_t> data, ByteSink &sink) = 0;
};

/** Nothing is packed. */
class PlainUnpacker : public Unpacker {
public:
	bool Unpack(std::span<const uint8_t> data, ByteSink &sink) override { return data.empty() || sink.Take(data); }
};

#ifdef WITH_LIBLZMA
/** Unpacks what xz has packed. */
class XzUnpacker : public Unpacker {
	lzma_stream stream = LZMA_STREAM_INIT; ///< The state of the library.
	std::vector<uint8_t> out;              ///< What came out last.
	bool ended = false;                    ///< Whether the end was seen, with its checksum.

public:
	XzUnpacker() : out(256 * 1024) { this->ended = lzma_stream_decoder(&this->stream, UINT64_MAX, 0) != LZMA_OK; }
	~XzUnpacker() override { lzma_end(&this->stream); }

	bool Unpack(std::span<const uint8_t> data, ByteSink &sink) override
	{
		if (data.empty()) return this->ended;
		this->stream.next_in = data.data();
		this->stream.avail_in = data.size();
		while (this->stream.avail_in > 0) {
			if (this->ended) return false; // Something stands behind the end.
			this->stream.next_out = this->out.data();
			this->stream.avail_out = this->out.size();
			const lzma_ret result = lzma_code(&this->stream, LZMA_RUN);
			if (result != LZMA_OK && result != LZMA_STREAM_END) return false;
			const size_t made = this->out.size() - this->stream.avail_out;
			if (made > 0 && !sink.Take(std::span{this->out}.first(made))) return false;
			this->ended = result == LZMA_STREAM_END;
		}
		return true;
	}
};
#endif /* WITH_LIBLZMA */

#ifdef WITH_ZLIB
/** Unpacks what gzip has packed. */
class GzUnpacker : public Unpacker {
	z_stream stream{};        ///< The state of the library.
	std::vector<uint8_t> out; ///< What came out last.
	bool ended = false;       ///< Whether the end was seen, with its checksum.

public:
	GzUnpacker() : out(256 * 1024) { inflateInit2(&this->stream, 15 + 16); }
	~GzUnpacker() override { inflateEnd(&this->stream); }

	bool Unpack(std::span<const uint8_t> data, ByteSink &sink) override
	{
		if (data.empty()) return this->ended;
		this->stream.next_in = const_cast<Bytef *>(data.data());
		this->stream.avail_in = static_cast<uInt>(data.size());
		while (this->stream.avail_in > 0) {
			if (this->ended) {
				/* Several packed pieces may stand one behind the other. */
				if (inflateReset(&this->stream) != Z_OK) return false;
				this->ended = false;
			}
			this->stream.next_out = this->out.data();
			this->stream.avail_out = static_cast<uInt>(this->out.size());
			const int result = inflate(&this->stream, Z_NO_FLUSH);
			if (result != Z_OK && result != Z_STREAM_END) return false;
			const size_t made = this->out.size() - this->stream.avail_out;
			if (made > 0 && !sink.Take(std::span{this->out}.first(made))) return false;
			this->ended = result == Z_STREAM_END;
		}
		return true;
	}
};
#endif /* WITH_ZLIB */

/** Get what unpacks a part, or nothing if this program cannot. */
static std::unique_ptr<Unpacker> MakeUnpacker(PartKind kind)
{
	switch (kind) {
		case PartKind::File: return std::make_unique<PlainUnpacker>();
#ifdef WITH_LIBLZMA
		case PartKind::Xz:
		case PartKind::TarXz: return std::make_unique<XzUnpacker>();
#endif
#ifdef WITH_ZLIB
		case PartKind::Gz:
		case PartKind::TarGz: return std::make_unique<GzUnpacker>();
#endif
		default: return nullptr;
	}
}

/**
 * Take files of the game out of a part. Each is written to the disk and compared with the list.
 * @param kind How the part is packed.
 * @param packed Where it lies. It was compared already.
 * @param files The files of this part that are wanted.
 * @param place Says where a file goes.
 * @param stop Ends the work when it becomes true.
 * @return Whether all files are there and right. If not, what was written is worth nothing.
 */
bool UnpackGameFiles(PartKind kind, const std::filesystem::path &packed, std::span<const GameFile * const> files, const PlaceOfFile &place, const std::atomic<bool> &stop)
{
	const std::unique_ptr<Unpacker> unpacker = MakeUnpacker(kind);
	auto file = FileHandle::Open(FS2OTTD(packed.native()), "rb");
	if (unpacker == nullptr || !file.has_value() || files.empty()) return false;

	std::unique_ptr<ByteSink> sink;
	if (kind == PartKind::TarXz || kind == PartKind::TarGz) {
		sink = std::make_unique<TarSink>(files, place, kind == PartKind::TarGz, stop);
	} else {
		sink = std::make_unique<SingleFileSink>(*files.front(), place, stop);
	}

	std::vector<uint8_t> buffer(256 * 1024);
	for (;;) {
		if (stop) return false;
		const size_t read = fread(buffer.data(), 1, buffer.size(), *file);
		if (read == 0) break;
		if (!unpacker->Unpack(std::span{buffer}.first(read), *sink)) return false;
	}
	return ferror(*file) == 0 && unpacker->Unpack({}, *sink) && sink->End();
}

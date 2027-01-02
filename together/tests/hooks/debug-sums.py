#!/usr/bin/env python3
"""For tests only, never in a program that is handed out. Usage: <this> <source folder> [undo]

PX_SUMS=<file>      whenever graphics sets have been loaded, the program writes a line for each picture and each sound of the world: its number, and a checksum of what lies in the file where the game would read it. Two programs, or two
                    folders with other files of the same sets, draw the same when these files are the same.
"""
import sys
undo = "undo" in sys.argv; root = sys.argv[1]
def sub(path, a, b):
    p = root + "/" + path; s = open(p, encoding="utf-8").read()
    if undo: a, b = b, a
    assert s.count(a) == 1, (path, s.count(a), a[:70]); open(p, "w", encoding="utf-8").write(s.replace(a, b))
sub("src/spritecache.cpp", '''static size_t GetSpriteCacheUsage()
{
''', '''#include "3rdparty/md5/md5.h"
#include "newgrf_sound.h"
#include "sound_type.h"
void WriteSums(const char *name)
{
	auto out = FileHandle::Open(std::string(name), "wb");
	if (!out.has_value()) return;
	auto sum = [](RandomAccessFile &file, size_t pos, uint count) {
		Md5 checksum;
		file.SeekTo(pos, SEEK_SET);
		for (uint i = 0; i < count; i++) {
			file.ReadDword();
			std::vector<uint8_t> data(file.ReadDword());
			file.ReadBlock(data.data(), data.size());
			const uint32_t size = static_cast<uint32_t>(data.size());
			checksum.Append(&size, 4);
			checksum.Append(data.data(), data.size());
		}
		MD5Hash result;
		checksum.Finish(result);
		return result;
	};
	for (uint i = 0; i < _spritecache.size(); i++) {
		SpriteCache *sc = GetSpriteCache(i);
		if (sc->file == nullptr) continue;
		const bool there = sc->GetType() == SpriteType::Normal && sc->file_pos != SIZE_MAX && sc->file->GetContainerVersion() >= 2;
		fmt::print(*out, "picture {} {} {} {} {}\\n", i, sc->id, sc->count, sc->flags, there ? fmt::format("{}", sum(*sc->file, sc->file_pos, sc->count)) : "-");
	}
	for (uint i = 0; i < GetNumSounds(); i++) {
		const SoundEntry *sound = GetSound(SoundID(i));
		const bool there = sound->file != nullptr && sound->source == SoundSource::NewGRF && sound->grf_container_ver >= 2;
		fmt::print(*out, "sound {} {}\\n", i, there ? fmt::format("{}", sum(*sound->file, sound->file_offset, 1)) : "-");
	}
}

static size_t GetSpriteCacheUsage()
{
''')
sub("src/newgrf.cpp", '''	StorePicturePlaces();
''', '''	StorePicturePlaces();
	extern void WriteSums(const char *name);
	if (const char *name = getenv("PX_SUMS"); name != nullptr) WriteSums(name);
''')

#!/usr/bin/env python3
"""For tests only, never in a program that is handed out. Usage: <this> <source folder> [undo]

A player who joins compares with the host what both have worked out about the world and what is not in the saved game. The comparison says only in which of ten groups the two are different. This one says in which value:
PX_DIGEST=1   every value that is compared is remembered with its line in cachecheck.cpp. When the two are different, the host writes digest-server-<client>.bin into its folder and the player digest-client.bin,
              and the host compares all that it keeps ready with a fresh count (CheckCaches) and writes what is wrong into its log. digest-diff.py names the values: digest-diff.py <folder of the host> <folder of the player>
"""
import sys
undo = "undo" in sys.argv; root = sys.argv[1]
def sub(path, a, b, n=1):
    p = root + "/" + path; s = open(p, encoding="utf-8").read()
    if undo: a, b = b, a
    assert s.count(a) == n, (path, s.count(a), a[:70]); open(p, "w", encoding="utf-8").write(s.replace(a, b))
sub("src/cachecheck.cpp", '''struct DigestAccumulator {
	uint64_t state;

	explicit DigestAccumulator(uint64_t seed) : state(seed) {}

	void Add(uint64_t value)
	{
''', '''} // namespace
#include <deque>
#include <source_location>
struct DigestNote {
	uint32_t line;
	uint32_t group;
	uint64_t value;
};
static std::vector<DigestNote> _digest_notes;
static std::deque<std::pair<std::array<uint64_t, DerivedStateDigest::FIELD_COUNT>, std::vector<DigestNote>>> _digest_kept;
static const bool _digest_on = std::getenv("PX_DIGEST") != nullptr;
void WriteDigestNotes(const std::string &name, const DerivedStateDigest *digest)
{
	if (!_digest_on) return;
	for (auto it = _digest_kept.rbegin(); it != _digest_kept.rend(); ++it) {
		if (digest != nullptr && it->first != digest->ToArray()) continue;
		auto f = FileHandle::Open(name, "wb");
		if (f.has_value()) fwrite(it->second.data(), sizeof(DigestNote), it->second.size(), *f);
		Debug(misc, 0, "DIGEST {}: {} values", name, it->second.size());
		return;
	}
	Debug(misc, 0, "DIGEST {}: not kept any more", name);
}
void CheckCachesAfterDigest()
{
	if (_digest_on) CheckCaches(true, [](std::string_view text) { Debug(misc, 0, "DIGEST wrong here: {}", text); }, CHECK_CACHE_ALL | CHECK_CACHE_EMIT_LOG);
}
namespace {
struct DigestAccumulator {
	uint64_t state;
	uint32_t group;

	explicit DigestAccumulator(uint64_t seed) : state(seed), group(static_cast<uint32_t>(seed)) {}

	void Add(uint64_t value, std::source_location where = std::source_location::current())
	{
		if (_digest_on) _digest_notes.push_back({static_cast<uint32_t>(where.line()), this->group, value});
''')
sub("src/cachecheck.cpp", '''	void Add(TileIndex tile) { this->Add(static_cast<uint64_t>(tile.base())); }

	void AddSigned(int64_t value) { this->Add(static_cast<uint64_t>(value)); }
''', '''	void Add(TileIndex tile, std::source_location where = std::source_location::current()) { this->Add(static_cast<uint64_t>(tile.base()), where); }

	void AddSigned(int64_t value, std::source_location where = std::source_location::current()) { this->Add(static_cast<uint64_t>(value), where); }
''')
sub("src/cachecheck.cpp", '''	digest.tile_order = ComputeVehicleTileHashOrderDigest();
	return digest;
''', '''	digest.tile_order = ComputeVehicleTileHashOrderDigest();
	if (_digest_on) {
		_digest_kept.emplace_back(digest.ToArray(), std::move(_digest_notes));
		_digest_notes.clear();
		if (_digest_kept.size() > 6) _digest_kept.pop_front();
	}
	return digest;
''')
sub("src/network/network_client.cpp", '''	NetworkErrorCode error = static_cast<NetworkErrorCode>(p.Recv_uint8());

	/* The host has another version''', '''	NetworkErrorCode error = static_cast<NetworkErrorCode>(p.Recv_uint8());
	extern void WriteDigestNotes(const std::string &name, const DerivedStateDigest *digest);
	if (error == NetworkErrorCode::Desync) WriteDigestNotes("digest-client.bin", nullptr);

	/* The host has another version''')
sub("src/network/network_server.cpp", '''				const std::string diff = this->join_state_digest.DifferenceSummary(client_digest);
''', '''				const std::string diff = this->join_state_digest.DifferenceSummary(client_digest);
				extern void WriteDigestNotes(const std::string &name, const DerivedStateDigest *digest);
				Debug(misc, 0, "DIGEST of client {}: {}", this->client_id, diff);
				WriteDigestNotes(fmt::format("digest-server-{}.bin", this->client_id), &this->join_state_digest);
				extern void CheckCachesAfterDigest();
				CheckCachesAfterDigest();
''')

#!/usr/bin/env python3
"""For tests only, never in a program that is handed out. Usage: <this> <source folder> [undo]

A player who joins compares with the host what both have worked out about the world and what is not in the saved game. The comparison says only in which of ten groups the two are different. This one says in which value:
PX_DIGEST=1   every value that is compared is remembered with its line in cachecheck.cpp. When the two are different, the host writes digest-server-<client>.bin into its folder and the player digest-client.bin,
              and the host compares all that it keeps ready with a fresh count (CheckCaches) and writes what is wrong into its log. digest-diff.py names the values: digest-diff.py <file of the host> <file of the player>
PX_KEPT=1     after every order that is carried out, whoever gave it, what every vehicle keeps for its graphics set (its company's colours, its place in the train, its cargo) is worked out anew, and the colours of every
              group and kind of vehicle as well. What is not right is written into the log once, with the order that forgot it: "KEPT after <order>: ..."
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
void TestKept(std::string_view after)
{
	static const bool on = std::getenv("PX_KEPT") != nullptr;
	static std::set<std::pair<uint32_t, uint>> known;
	if (!on) return;
	const auto say = [&](bool wrong, uint32_t which, uint what, std::string text) {
		if (!wrong) {
			known.erase({which, what});
		} else if (known.emplace(which, what).second) {
			Debug(misc, 0, "KEPT after {}: {}", after, text);
		}
	};
	for (Vehicle *v : Vehicle::Iterate()) {
		if (!IsCompanyBuildableVehicleType(v)) continue;
		const NewGRFCache old = v->grf_cache;
		v->InvalidateNewGRFCache();
		FillNewGRFVehicleCache(v);
		const NewGRFCache fresh = v->grf_cache;
		v->grf_cache = old;
		const uint32_t mask = (HasBit(old.cache_valid, NCVV_CONSIST_CARGO_INFORMATION) ? 0xFFFFFF : 0) | (HasBit(old.cache_valid, NCVV_CONSIST_CARGO_INFORMATION_UD) ? 0xFF000000 : 0);
		const struct { uint what; const char *name; uint32_t kept, right; bool valid; } values[] = {
			{0, "place in the train", old.position_consist_length, fresh.position_consist_length, HasBit(old.cache_valid, NCVV_POSITION_CONSIST_LENGTH)},
			{1, "place among its kind", old.position_same_id_length, fresh.position_same_id_length, HasBit(old.cache_valid, NCVV_POSITION_SAME_ID_LENGTH)},
			{2, "cargo", old.consist_cargo_information & mask, fresh.consist_cargo_information & mask, mask != 0},
			{3, "company and colours", old.company_information, fresh.company_information, HasBit(old.cache_valid, NCVV_COMPANY_INFORMATION)},
			{4, "place in the vehicle", old.position_in_vehicle, fresh.position_in_vehicle, HasBit(old.cache_valid, NCVV_POSITION_IN_VEHICLE)},
		};
		for (const auto &x : values) {
			say(x.valid && x.kept != x.right, v->index.base(), x.what, fmt::format("vehicle {}, kind {}, first {}, leads {}, of company {}, group {} (the leading one {}), engine {}: {} 0x{:X}, right is 0x{:X}", v->index, v->type, v->First()->index, v->Primary()->index,
					v->owner, v->group_id, v->Primary()->group_id, v->engine_type, x.name, x.kept, x.right));
		}
	}
	for (Company *c : Company::Iterate()) {
		std::map<GroupID, Livery> groups;
		for (const Group *g : Group::Iterate()) if (g->owner == c->index) groups[g->index] = g->livery;
		const auto schemes = c->livery;
		UpdateCompanyLiveries(c);
		for (LiveryScheme i : EnumRange(LiveryScheme::End)) {
			const Livery &a = schemes[i], &b = c->livery[i];
			say(a.colour1 != b.colour1 || a.colour2 != b.colour2, 100000 + c->index.base() * 100 + to_underlying(i), 5, fmt::format("company {}, kind {} of vehicles: colours {} {}, right are {} {}", c->index, i, a.colour1, a.colour2, b.colour1, b.colour2));
		}
		for (auto &[id, a] : groups) {
			Group *g = Group::Get(id);
			say(a.colour1 != g->livery.colour1 || a.colour2 != g->livery.colour2, 200000 + id.base(), 6, fmt::format("company {}, group {} with parent {}, set itself {}: colours {} {}, right are {} {}", c->index, id, g->parent, a.in_use.base(), a.colour1, a.colour2, g->livery.colour1, g->livery.colour2));
			g->livery = a;
		}
		c->livery = schemes;
	}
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
sub("src/command.cpp", '''	EndBlueprintUndoGroup(res2.Succeeded());
	/* Only real, executed route edits affect journey choices on all peers.
''', '''	EndBlueprintUndoGroup(res2.Succeeded());
	{ extern void TestKept(std::string_view after); TestKept(GetCommandName(cmd)); }
	/* Only real, executed route edits affect journey choices on all peers.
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

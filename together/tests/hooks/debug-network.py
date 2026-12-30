#!/usr/bin/env python3
"""For tests only, never in a program that is handed out. Usage: <this> <source folder> [undo]

A server for sync tests. Three things sleep in it until the environment asks for them:
PX_FAST=1        the dedicated server does not wait between two frames. Its setting network.adaptive_speed keeps it at the
                 pace of the slowest player.
PX_REV=<text>    the version it gives itself, so that the unchanged programs may join. They say theirs with -d net=3.
PX_PLAY=<n>      about every n frames it sends one random airport command through the network in the name of a company,
                 the way that company's player would: build, change, extend, turn, copy, demolish. Every program carries
                 it out in the same frame, so a difference between them shows as a sync error.
PX_PLAY_ALL=<n>  the same with every other kind of command: terrain, rails, signals, stations, depots, bridges, tunnels,
                 roads, railways and roads under the ground, trees, towns, copied areas, undo; buying, copying, selling, refitting and
                 replacing vehicles; orders, timetables, groups. About every n frames one that its own test allows.
PX_PLAY_KINDS=<list>  only these orders of the above, by their numbers in TestSendAnyCommand(), such as 47,48,49: to find the one at fault.
PX_COSTS=1       writes costs.txt into the folder it runs in: frame, command, place, price and answer of every command that
                 came through the network. Two such files, of a server and a player, name the command that went apart.
PX_TRACE=1       writes trace.txt: after every frame each aircraft whose state changed, with all its fields.
PX_TABLES=1      after every frame builds the tables about airports again that are not part of a saved game, and says on
                 the console when one in use differs: a player who joins would have the new one, the others the old one.
PX_FRESH=<byte>  finds start values that were forgotten. Start the program with MALLOC_PERTURB_=<255 minus byte>, which
                 fills all new memory with that byte. After every frame each new thing (vehicle, station, town ...) is
                 searched for it, and trace of it is reported once: FRESH <pool> size, offset, length. fresh.py names the
                 fields. With different bytes for server and player every forgotten start value becomes a sync error.
PX_FRESH_TYPES=1 with PX_FRESH: at the first frame builds one bare thing of every kind the game has, says the same about
                 each, and ends the program.
"""
import sys
undo = "undo" in sys.argv; root = sys.argv[1]
repaired = "no_rail_on_this_side" in open(root + "/src/signal.cpp", encoding="utf-8").read()   # else the release as it was published
def sub(path, a, b):
    if path == "src/signal.cpp" and not repaired: return
    p = root + "/" + path; s = open(p, encoding="utf-8").read()
    if undo: a, b = b, a
    assert s.count(a) == 1, (path, s.count(a), a[:70]); open(p, "w", encoding="utf-8").write(s.replace(a, b))
sub("src/video/video_driver.hpp", '''		/* If we are paused, run on normal speed. */
''', '''		static const bool fast = std::getenv("PX_FAST") != nullptr;
		if (fast) return std::chrono::microseconds(0);

		/* If we are paused, run on normal speed. */
''')
sub("src/network/core/network_game_info.cpp", '''	static std::string network_revision;
''', '''	static std::string network_revision;
	if (const char *rev = std::getenv("PX_REV"); rev != nullptr && network_revision.empty()) network_revision = rev;
''')
sub("src/command.cpp", '''	/* Make sure we're not messing things up here. */
	assert(exec_as_spectator ? _current_company == COMPANY_SPECTATOR : cur_company.Verify());

	auto log_desync_cmd''', '''	static FILE *px_costs = std::getenv("PX_COSTS") != nullptr ? fopen("costs.txt", "w") : nullptr;
	const auto px_cost = [&](const char *when, const CommandCost &c) {
		extern uint32_t _frame_counter;
		if (px_costs == nullptr || (intl_flags & DCIF_NETWORK_COMMAND) == 0) return;
		format_buffer b; payload.fmt_format_value(b);
		fmt::print(px_costs, "{:08X} {} c{} {}x{} {} | {} | {} {} {}\\n", _frame_counter, when, _current_company, TileX(tile), TileY(tile), GetCommandName(cmd), b.to_string(), c.GetCost(), c.Failed() ? "FAILED" : "ok", c.Failed() ? c.SummaryMessage(error_msg) : std::string{});
		fflush(px_costs);
	};
	px_cost("test", res);
	/* Make sure we're not messing things up here. */
	assert(exec_as_spectator ? _current_company == COMPANY_SPECTATOR : cur_company.Verify());

	auto log_desync_cmd''')
sub("src/command.cpp", '''	CommandCost res2 = command.exec({ tile, flags | DoCommandFlag::Execute, payload });
	BasePersistentStorageArray::SwitchMode(PSM_LEAVE_COMMAND);

	/* Blueprint patch: close''', '''	CommandCost res2 = command.exec({ tile, flags | DoCommandFlag::Execute, payload });
	BasePersistentStorageArray::SwitchMode(PSM_LEAVE_COMMAND);
	px_cost("exec", res2);

	/* Blueprint patch: close''')
sub("src/network/network.cpp", '''				CheckMinActiveClients();
				NetworkDistributeCommands();
''', '''				CheckMinActiveClients();
				extern void TestSendAirportCommand(), TestSendAnyCommand();
				TestSendAirportCommand(); TestSendAnyCommand();
				NetworkDistributeCommands();
''')
sub("src/core/pool_func.hpp", '''	this->data[index] = Tops::PutPtr(item, param);
	SetBit(this->free_bitmap''', '''	extern void TestFresh(std::string_view name, size_t index, const void *p, size_t size);
	TestFresh(this->name, index, item, size);
	this->data[index] = Tops::PutPtr(item, param);
	SetBit(this->free_bitmap''')
sub("src/core/pool_func.hpp", '''DEFINE_POOL_METHOD(void)::FreeItem(size_t index)
{''', '''DEFINE_POOL_METHOD(void)::FreeItem(size_t index)
{
	extern void TestFresh(std::string_view name, size_t index, const void *p, size_t size);
	TestFresh(this->name, index, nullptr, 0);''')
sub("src/core/pool_func.cpp", '''#include "../safeguards.h"
''', '''#include <map>
#include <set>
#include <string>
#include "format.hpp"
#include "../debug.h"

#include "../safeguards.h"

static int TestFreshByte()
{
	static const int byte = [] { const char *c = std::getenv("PX_FRESH"); int n = c == nullptr ? -1 : 0; for (; c != nullptr && *c >= '0' && *c <= '9'; c++) n = n * 10 + *c - '0'; return n; }();
	return byte;
}
static std::map<std::pair<std::string, size_t>, std::pair<const uint8_t *, size_t>> _test_fresh;
void TestFresh(std::string_view name, size_t index, const void *p, size_t size)
{
	if (TestFreshByte() < 0) return;
	if (p == nullptr) { _test_fresh.erase({std::string(name), index}); return; }
	_test_fresh[{std::string(name), index}] = {static_cast<const uint8_t *>(p), size};
}
void TestScanFresh()
{
	static std::set<std::string> said;
	const int byte = TestFreshByte();
	for (const auto &[key, item] : _test_fresh) {
		for (size_t i = 0; i < item.second; i++) {
			if (item.first[i] != byte) continue;
			const size_t from = i;
			while (i < item.second && item.first[i] == byte) i++;
			std::string line = fmt::format("FRESH {} {} {} {}", key.first, item.second, from, i - from);
			if (said.insert(line).second) Debug(misc, 0, "{} first {}", line, key.second);
		}
	}
	_test_fresh.clear();
}
''')
# Who put a place on the list of signals to update, and is the list empty at the end of every frame? It is not saved.
sub("src/signal.cpp", '''static Owner _last_owner = INVALID_OWNER; ///< last owner whose track was put into _globset
''', '''static Owner _last_owner = INVALID_OWNER; ///< last owner whose track was put into _globset
void TestSignalList()
{
	extern uint32_t _frame_counter;
	static uint said = 0;
	if (!_globset.IsEmpty() && said++ < 20) { std::string l; for (const auto &[t, who] : _test_signal_from) l += fmt::format(" {}@{:X}/{}", t, who.first, who.second); Debug(misc, 0, "SIGNALS left on the list at the end of frame {:08X}:{}", _frame_counter, l); }
	_test_signal_from.clear();
}
''')
sub("src/signal.cpp", '''static SigSegState UpdateSignalsInBuffer(Owner owner)
{
''', '''static std::map<TileIndex, std::pair<uint32_t, std::string>> _test_signal_from;
static void TestSignalFrom(TileIndex tile, void *caller)
{
	extern uint32_t _frame_counter;
	Dl_info info{};
	dladdr(caller, &info);
	_test_signal_from[tile] = {_frame_counter, fmt::format("{:X}", reinterpret_cast<uintptr_t>(caller) - reinterpret_cast<uintptr_t>(info.dli_fbase))};
}
static SigSegState UpdateSignalsInBuffer(Owner owner)
{
''')
for f in ("void AddTrackToSignalBuffer(TileIndex tile, Track track, Owner owner)\n{\n", "void AddSideToSignalBuffer(TileIndex tile, DiagDirection side, Owner owner)\n{\n"): sub("src/signal.cpp", f, f + "	TestSignalFrom(tile, __builtin_return_address(0));\n")
sub("src/signal.cpp", "				if (GetTunnelBridgeTransportType(tile) != TransportType::Rail) goto no_rail_on_this_side;\n", '''				if (GetTunnelBridgeTransportType(tile) != TransportType::Rail) { extern uint32_t _frame_counter; Debug(misc, 0, "SIGNALS of a road bridge at {} in frame {:08X}, put there in {:08X} by {}", tile, _frame_counter, _test_signal_from[tile].first, _test_signal_from[tile].second); goto no_rail_on_this_side; }
''')
sub("src/signal.cpp", '#include "safeguards.h"\n', '#include "core/format.hpp"\n#include <dlfcn.h>\n#include <map>\n#include "safeguards.h"\n')
PLAY_ALL = r'''
void TestSendAnyCommand()
{
	const auto number = [](const char *c) { int n = 0; for (; c != nullptr && *c >= '0' && *c <= '9'; c++) n = n * 10 + *c - '0'; return n; };
	static const int every = number(std::getenv("PX_PLAY_ALL"));
	static uint32_t seed = 7 + 1000 * number(std::getenv("PX_SEED")); // Of its own: the game's random numbers stay as they would be.
	static uint calls = 0;
	static std::map<uint, std::pair<uint, uint>> counts; // sent, tried
	const auto rnd = [&](uint n) -> uint { seed = seed * 1664525 + 1013904223; return n == 0 ? 0 : (seed >> 8) % n; };
	if (every == 0 || ++calls % every != 0) return;
	std::vector<Company *> companies;
	for (Company *c : Company::Iterate()) companies.push_back(c);
	if (companies.empty()) return;
	const Company *c = companies[rnd(static_cast<uint>(companies.size()))];
	AutoRestoreBackup company(_current_company, c->index);
	AutoRestoreBackup local(_local_company, c->index);

	const auto any = [&]() { return TileXY(2 + rnd(Map::MaxX() - 4), 2 + rnd(Map::MaxY() - 4)); };
	const auto near = [&](TileIndex t, int r) { return TileXY(Clamp<int>(int(TileX(t)) + int(rnd(2 * r + 1)) - r, 2, Map::MaxX() - 3), Clamp<int>(int(TileY(t)) + int(rnd(2 * r + 1)) - r, 2, Map::MaxY() - 3)); };
	const auto along = [&](TileIndex t, Axis axis, int n) { return axis == Axis::X ? TileXY(Clamp<int>(int(TileX(t)) + n, 2, Map::MaxX() - 3), TileY(t)) : TileXY(TileX(t), Clamp<int>(int(TileY(t)) + n, 2, Map::MaxY() - 3)); };
	const auto find = [&](auto pred) { for (uint i = 0; i < 600; i++) { const TileIndex t = any(); if (pred(t)) return t; } return INVALID_TILE; };
	std::vector<const Vehicle *> own; std::vector<const Depot *> depots; std::vector<const Station *> stations; std::vector<const Town *> towns;
	for (const Vehicle *v : Vehicle::Iterate()) if (v->owner == c->index && v->IsPrimaryVehicle() && !(v->type == VehicleType::Train && Train::From(v)->IsVirtual())) own.push_back(v);
	for (const Depot *d : Depot::Iterate()) if (IsValidTile(d->xy) && IsDepotTile(d->xy) && IsTileOwner(d->xy, c->index)) depots.push_back(d);
	for (const Station *st : Station::Iterate()) if (st->owner == c->index) stations.push_back(st);
	for (const Town *t : Town::Iterate()) towns.push_back(t);
	std::vector<RailType> rails; for (RailType r{}; r < RAILTYPE_END; r = static_cast<RailType>(to_underlying(r) + 1)) if (ValParamRailType(r)) rails.push_back(r);
	std::vector<RoadType> roads; for (RoadType r{}; r < ROADTYPE_END; r = static_cast<RoadType>(to_underlying(r) + 1)) if (ValParamRoadType(r)) roads.push_back(r);
	if (rails.empty() || roads.empty()) return;
	const RailType rt = rails[rnd(static_cast<uint>(rails.size()))];
	const RoadType road = roads[rnd(static_cast<uint>(roads.size()))];
	const Axis axis = static_cast<Axis>(rnd(2));
	const DiagDirection dir = static_cast<DiagDirection>(rnd(4));
	const Vehicle *v = own.empty() ? nullptr : own[rnd(static_cast<uint>(own.size()))];
	const Depot *d = depots.empty() ? nullptr : depots[rnd(static_cast<uint>(depots.size()))];
	const Station *st = stations.empty() ? nullptr : stations[rnd(static_cast<uint>(stations.size()))];
	const auto own_rail = [&]() { return find([&](TileIndex t) { return IsPlainRailTile(t) && IsTileOwner(t, c->index); }); };
	const TileIndex home = st != nullptr && rnd(3) != 0 ? near(st->xy, 14) : any();

	const auto own_mouth = [&]() { std::vector<TileIndex> mouths; for (const auto &[tile, type] : _unfinished_road_portals) if (IsTileOwner(tile, c->index)) mouths.push_back(tile); return mouths.empty() ? INVALID_TILE : mouths[rnd(static_cast<uint>(mouths.size()))]; };

	uint what = rnd(PX_PLAY_LAST);
	static const std::vector<uint> kinds = [&]() { std::vector<uint> l; const char *c = std::getenv("PX_PLAY_KINDS"); while (c != nullptr && *c != 0) { l.push_back(number(c)); while (*c >= '0' && *c <= '9') c++; while (*c == ',') c++; } return l; }();
	if (!kinds.empty()) what = kinds[what % kinds.size()];
	bool sent = false;
	for (uint round = 0; round < 12 && !sent; round++) {
		const TileIndex t = near(home, 10);
		switch (what) {
			case 0: sent = Command<Commands::LevelLand>::Post(near(t, 4), t, false, static_cast<LevelMode>(rnd(3))); break;
			case 1: case 2: { const TileIndex r = rnd(2) == 0 ? own_rail() : t; if (r != INVALID_TILE) sent = Command<Commands::BuildRailLong>::Post(along(r, axis, 3 + rnd(16)), r, rt, axis == Axis::X ? TRACK_X : TRACK_Y, BuildRailTrackFlags::None, false); break; }
			case 3: case 4: { const TileIndex r = own_rail(); if (r != INVALID_TILE) sent = Command<Commands::BuildRail>::Post(near(r, 1), rt, static_cast<Track>(rnd(6)), BuildRailTrackFlags::None); break; }
			case 5: sent = Command<Commands::BuildRailStation>::Post(t, rt, axis, 1 + rnd(3), 2 + rnd(6), StationClassID{}, 0, StationID::Invalid(), true); break;
			case 6: { // What a click on a track, or beside one, builds: a depot at its side or at its end, two back to back in its middle.
				const TileIndex r = own_rail();
				if (r == INVALID_TILE) break;
				const RailDepotPlan p = PlanRailDepot(rnd(2) == 0 ? r : near(r, 1), {static_cast<int>(rnd(16)), static_cast<int>(rnd(16))}, {rt, dir, static_cast<DepotDesign>(rnd(to_underlying(DepotDesign::End))), rnd(4) == 0});
				sent = Command<Commands::BuildRailDepot>::Post(p.tile, p.railtype, p.dir, p.design, p.flags);
				break;
			}
			case 7: case 8: { const TileIndex r = own_rail(); if (r != INVALID_TILE) { TrackBits b = GetTrackBits(r); const Track track = RemoveFirstTrack(&b); sent = Command<Commands::BuildSignalLong>::Post(r, track == TRACK_X ? along(r, Axis::X, 1 + rnd(20)) : track == TRACK_Y ? along(r, Axis::Y, 1 + rnd(20)) : r, track, static_cast<SignalType>(rnd(6)), static_cast<SignalVariant>(rnd(2)), 0, false, SignalDragFlags::Autofill, 2 + rnd(5)); } break; }
			case 9: { const TileIndex r = own_rail(); if (r != INVALID_TILE) sent = Command<Commands::ConvertRail>::Post(near(r, 4), r, rt, false); break; }
			case 10: case 11: sent = Command<Commands::BuildBridge>::Post(along(t, axis, 2 + rnd(9)), t, TransportType::Rail, static_cast<BridgeType>(rnd(MAX_BRIDGES)), to_underlying(rt), BuildBridgeFlags::None); break;
			case 12: sent = Command<Commands::BuildBridge>::Post(along(t, axis, 2 + rnd(9)), t, TransportType::Road, static_cast<BridgeType>(rnd(MAX_BRIDGES)), to_underlying(road), BuildBridgeFlags::None); break;
			case 13: for (uint i = 0; i < 40 && !sent; i++) sent = Command<Commands::BuildTunnel>::Post(any(), TransportType::Rail, to_underlying(rt)); break;
			case 14: case 15: sent = Command<Commands::BuildRoadLong>::Post(along(t, axis, 2 + rnd(12)), t, road, axis, DisallowedRoadDirections{}, false, false, false); break;
			case 16: { const TileIndex r = find([](TileIndex x) { return IsNormalRoadTile(x); }); if (r != INVALID_TILE) sent = Command<Commands::BuildRoadStop>::Post(rnd(2) == 0 ? r : near(r, 1), 1, 1, static_cast<RoadStopType>(rnd(2)), rnd(2) == 0, dir, road, RoadStopClassID{}, 0, StationID::Invalid(), true); break; }
			case 17: { const TileIndex r = find([](TileIndex x) { return IsNormalRoadTile(x); }); if (r != INVALID_TILE) sent = Command<Commands::BuildRoadDepot>::Post(near(r, 1), road, dir); break; }
			case 18: sent = Command<Commands::ClearArea>::Post(near(t, 2), t, false); break;
			case 19: sent = Command<Commands::PlantTree>::Post(near(t, 5), t, TreeTypes{}, 1, false); break;
			case 20: if (!towns.empty()) { const Town *w = towns[rnd(static_cast<uint>(towns.size()))]; sent = Command<Commands::TownAction>::Post(w->xy, w->index, static_cast<TownAction>(rnd(8))); } break;
			case 21: case 22: case 23: { // Copy what stands around a station or some rails and put it somewhere else, turned.
				const TileIndex r = st != nullptr && rnd(3) != 0 ? st->xy : own_rail();
				if (r == INVALID_TILE) break;
				Blueprint copied;
				const TileIndex a = near(r, 3), b = TileXY(std::min<uint>(TileX(a) + 3 + rnd(14), Map::MaxX() - 3), std::min<uint>(TileY(a) + 3 + rnd(14), Map::MaxY() - 3));
				if (CopyAreaToBlueprint(TileArea(a, b), copied) == 0) break;
				BlueprintPasteData paste;
				paste.blueprint = TransformBlueprint(copied, rnd(4), rnd(4) == 0);
				paste.terraform_mode = static_cast<BlueprintTerraformMode>(rnd(3));
				for (uint i = 0; i < 8 && !sent; i++) sent = Command<Commands::PasteBlueprint>::Post(any(), paste);
				break;
			}
			case 24: case 25: case 26: if (v != nullptr && d != nullptr) sent = Command<Commands::CloneVehicle>::Post(depots[rnd(static_cast<uint>(depots.size()))]->xy, v->index, rnd(2) == 0); break;
			case 27: case 28: if (v != nullptr) { const Vehicle *w = own[rnd(static_cast<uint>(own.size()))]; sent = Command<Commands::StartStopVehicle>::Post(w->tile, w->index, false); } break;
			case 29: if (v != nullptr) sent = Command<Commands::SendVehicleToDepot>::Post(v->index, DepotCommandFlags{}, INVALID_TILE); break;
			case 30: for (const Vehicle *w : own) if (!sent && w->IsStoppedInDepot() && rnd(3) == 0) sent = Command<Commands::SellVehicle>::Post(w->tile, w->index, SellVehicleFlags::SellChain, ClientID{}); break;
			case 31: if (v != nullptr && v->type == VehicleType::Train) sent = Command<Commands::ReverseTrainDirection>::Post(v->tile, v->index, false); break;
			case 32: if (v != nullptr && v->GetNumOrders() > 0) sent = Command<Commands::SkipToOrder>::Post(v->tile, v->index, static_cast<VehicleOrderID>(rnd(v->GetNumOrders()))); break;
			case 33: if (v != nullptr && v->GetNumOrders() > 0) { const auto o = static_cast<VehicleOrderID>(rnd(v->GetNumOrders())); sent = rnd(3) == 0 ? Command<Commands::DeleteOrder>::Post(v->tile, OrderTargetType::Vehicle, v->index.base(), o) : rnd(2) == 0 ? Command<Commands::DuplicateOrder>::Post(v->tile, v->index, o) : Command<Commands::ReverseOrderList>::Post(v->tile, v->index, ReverseOrderOperation::Reverse); } break;
			case 34: if (rnd(6) == 0) { const bool on = rnd(2) == 0; sent = Command<Commands::FollowTimetableDefault>::Post(rnd(2) == 0, on, !on && rnd(2) == 0); break; } if (v != nullptr) sent = rnd(2) == 0 ? Command<Commands::AutomateTimetable>::Post(v->index, rnd(3) != 0) : Command<Commands::TimetableSeparation>::Post(OrderTargetType::Vehicle, v->index.base(), rnd(2) == 0); break;
			case 35: if (v != nullptr && v->type == VehicleType::Road) sent = Command<Commands::TurnRoadVehicle>::Post(v->tile, v->index); else if (v != nullptr && v->type == VehicleType::Train) sent = rnd(2) == 0 ? Command<Commands::SetTrainSpeedRestriction>::Post(v->tile, v->index, static_cast<uint16_t>(rnd(2) * (40 + rnd(100)))) : Command<Commands::ForceTrainProceed>::Post(v->tile, v->index); break;
			case 36: case 37: if (d != nullptr) { // A new vehicle, bought in one of the own depots.
				const VehicleType type = GetDepotVehicleType(d->xy);
				std::vector<EngineID> engines; for (const Engine *e : Engine::IterateType(type)) if (e->IsEnabled() && IsEngineBuildable(e->index, type, c->index)) engines.push_back(e->index);
				if (!engines.empty()) sent = Command<Commands::BuildVehicle>::Post(d->xy, engines[rnd(static_cast<uint>(engines.size()))], true, INVALID_CARGO, ClientID{});
			} break;
			case 38: if (v != nullptr && v->type == VehicleType::Train) sent = Command<Commands::CloneTemplateFromTrain>::Post(v->index); break;
			case 39: if (v != nullptr) { std::vector<EngineID> engines; for (const Engine *e : Engine::IterateType(v->type)) if (e->IsEnabled() && IsEngineBuildable(e->index, v->type, c->index)) engines.push_back(e->index); if (!engines.empty()) sent = Command<Commands::SetAutoreplace>::Post(ALL_GROUP, v->engine_type, engines[rnd(static_cast<uint>(engines.size()))], false); } break;
			case 40: for (const Vehicle *w : own) if (!sent && w->IsStoppedInDepot()) sent = Command<Commands::RefitVehicle>::Post(w->tile, w->index, static_cast<CargoType>(rnd(NUM_CARGO)), 0, false, false, 0); break;
			case 41: sent = Command<Commands::UndergroundRail>::Post(t, along(t, axis, 4 + rnd(14)), to_underlying(rt)); break;
			case 42: sent = Command<Commands::BuriedTrack>::Post(t, along(t, axis, 2 + rnd(9)), to_underlying(rt), rnd(6), static_cast<int16_t>(int(TileHeight(t)) - 1 - int(rnd(4))), rnd(5) == 0); break;
			case 43: for (uint i = 0; i < 40 && !sent; i++) { const TileIndex x = any(); sent = Command<Commands::UndergroundPortal>::Post(x, to_underlying(rt), static_cast<int16_t>(int(TileHeight(x)) - int(rnd(3)))); } break;
			case 44: sent = Command<Commands::CreateGroup>::Post(v == nullptr ? VehicleType::Train : v->type, GroupID::Invalid()); break;
			case 45: for (uint i = 0; i < 40 && !sent; i++) { const TileIndex x = any(); sent = rnd(2) == 0 ? Command<Commands::BuildDock>::Post(x, StationID::Invalid(), true) : Command<Commands::BuildShipDepot>::Post(x, axis, false); } break;
			case 46: { const TileIndex r = own_rail(); if (r != INVALID_TILE) sent = Command<Commands::BuildRailWaypoint>::Post(r, GetTrackBits(r) == TRACK_BIT_X ? Axis::X : Axis::Y, 1, 1, STAT_CLASS_WAYP, 0, StationID::Invalid(), true); break; }
			case 47: case 48: for (uint i = 0; i < 40 && !sent; i++) sent = Command<Commands::RoadUndergroundPortal>::Post(any(), to_underlying(road), INT16_MIN); break;
			case 49: case 50: { // A road into the ground from one of the mouths, or a road outside that leads up to it.
				const TileIndex m = own_mouth();
				if (m == INVALID_TILE) break;
				const DiagDirection in = GetRoadPortalDirection(m);
				const Axis a = DiagDirToAxis(in);
				const int n = (in == AxisToDiagDir(a) ? 1 : -1) * (1 + int(rnd(9)));
				const auto one_way = rnd(3) == 0 ? DisallowedRoadDirections{DisallowedRoadDirection::Northbound} : DisallowedRoadDirections{};
				const uint8_t type = _unfinished_road_portals.at(m);
				if (what == 49) sent = Command<Commands::BuildLongBuriedRoad>::Post(along(m, a, n), rnd(3) == 0 ? along(m, a, n > 0 ? 1 : -1) : m, type, to_underlying(a), false, true, rnd(8) == 0, static_cast<int16_t>(GetTileZ(m)), one_way);
				else sent = Command<Commands::BuildRoadLong>::Post(rnd(2) == 0 ? m : along(m, a, n > 0 ? -1 : 1), along(m, a, -n), static_cast<RoadType>(type), a, one_way, false, false, false);
				break;
			}
			case 51: { const TileIndex m = own_mouth(); if (m != INVALID_TILE) sent = Command<Commands::LandscapeClear>::Post(m); break; }
			case 52: case 56: { // A stop or a depot below the ground.
				if (_buried_roads.empty()) break;
				const BuriedRoad &r = std::next(_buried_roads.begin(), rnd(static_cast<uint>(_buried_roads.size())))->second;
				if (what == 52) sent = Command<Commands::BuriedRoadStation>::Post(r.tile, r.tile, r.level, 1 + rnd(2), r.roadtype, rnd(2), to_underlying(dir), rnd(6) == 0, ROADSTOP_CLASS_DFLT, 0, StationID::Invalid());
				else sent = Command<Commands::BuildBuriedRoadDepot>::Post(near(r.tile, 1), r.level, static_cast<RoadType>(r.roadtype), dir);
				break;
			}
			case 53: case 54: { // Copy a tunnel with what stands around it, mostly with its hill.
				const TileIndex m = own_mouth();
				if (m == INVALID_TILE) break;
				Blueprint copied;
				if (CopyAreaToBlueprint(TileArea(near(m, 9), near(m, 9)), copied) == 0 || !copied.HasTunnels()) break;
				BlueprintPasteData paste;
				paste.blueprint = TransformBlueprint(copied, rnd(4), rnd(3) == 0);
				paste.terraform_mode = rnd(4) == 0 ? BlueprintTerraformMode::Minimal : BlueprintTerraformMode::Full;
				paste.height_offset = static_cast<int8_t>(rnd(3));
				for (uint i = 0; i < 8 && !sent; i++) sent = Command<Commands::PasteBlueprint>::Post(any(), paste);
				break;
			}
			case 55: { // Take back one of the last actions of this company.
				const auto &stack = GetBlueprintUndoStack();
				if (stack.empty()) break;
				const BlueprintUndoRecord record = stack[rnd(static_cast<uint>(stack.size()))];
				BlueprintUndoData undo;
				undo.built = record.built;
				undo.restore_terrain = rnd(2) == 0;
				undo.underground_level = record.underground_level;
				undo.portals = record.portals;
				sent = Command<Commands::UndoBlueprintPaste>::Post(record.origin, undo);
				break;
			}
			case 57: { // A platform below the ground, mostly on a track that lies there, or one taken away.
				if (_buried_tracks.empty()) break;
				const BuriedTrack &r = std::next(_buried_tracks.begin(), rnd(static_cast<uint>(_buried_tracks.size())))->second;
				const Axis along_track = (r.bits & static_cast<uint8_t>(TRACK_BIT_Y)) != 0 ? Axis::Y : Axis::X;
				const TileIndex last = along(r.tile, along_track, rnd(4));
				if (rnd(5) == 0) sent = Command<Commands::BuriedFacility>::Post(r.tile, r.tile, r.level, along_track, STAT_CLASS_DFLT, 0, rt, StationID::Invalid(), false, static_cast<Track>(to_underlying(TRACK_UPPER) + rnd(4))); // One half of the square.
				else if (rnd(4) == 0) sent = Command<Commands::RemoveBuriedFacility>::Post(r.tile, r.level, false, last, rnd(2) == 0, INVALID_TRACK);
				else sent = Command<Commands::BuriedFacility>::Post(r.tile, last, r.level, along_track, STAT_CLASS_DFLT, 0, rt, StationID::Invalid(), false, INVALID_TRACK);
				break;
			}
			//@HIDE
		}
	}
	counts[what].second++;
	if (sent) counts[what].first++;
	static CalTime::Year year{0};
	static uint orders = 0;
	if (year != CalTime::CurYear() || ++orders % 500 == 0) {
		year = CalTime::CurYear();
		std::string line; uint sum = 0;
		for (const auto &[key, n] : counts) { line += fmt::format(" {}:{}/{}", key, n.first, n.second); sum += n.first; }
		Debug(misc, 0, "PLAYALL {}: {} commands sent;{}", year, sum, line);
	}
}
'''
# The order to hide many vehicles at once is younger than the rest of the random player.
hide = "SetVehiclesVisibility" in open(root + "/src/engine_cmd.h", encoding="utf-8").read()
PLAY_ALL = PLAY_ALL.replace("PX_PLAY_LAST", "59" if hide else "58").replace("			//@HIDE\n", '''			case 58: { // Hide many vehicles of one kind at once, or show them again.
				SetVehiclesVisibilityCmdData many;
				many.hide = rnd(3) != 0;
				for (const Engine *e : Engine::IterateType(static_cast<VehicleType>(rnd(4)))) if (rnd(3) == 0) many.engines.push_back(e->index);
				if (!many.engines.empty()) sent = DoCommandP<Commands::SetVehiclesVisibility>(many, static_cast<StringID>(0));
				break;
			}
''' if hide else "")
# Railways below the ground can be copied, and one drag of the bulldozer takes a whole tunnel: younger still.
if "HasRailTunnels" in open(root + "/src/blueprint.h", encoding="utf-8").read():
	assert PLAY_ALL.count("uint what = rnd(59);") == 1
	PLAY_ALL = PLAY_ALL.replace("uint what = rnd(59);", """uint what = rnd(67);
	const auto own_rail_mouth = [&]() { std::vector<TileIndex> mouths; for (const auto &[tile, type] : _unfinished_portals) if (IsTileOwner(tile, c->index)) mouths.push_back(tile); return mouths.empty() ? INVALID_TILE : mouths[rnd(static_cast<uint>(mouths.size()))]; };""")
	end = "				if (!many.engines.empty()) sent = DoCommandP<Commands::SetVehiclesVisibility>(many, static_cast<StringID>(0));\n				break;\n			}\n"
	assert PLAY_ALL.count(end) == 1
	PLAY_ALL = PLAY_ALL.replace(end, end + """			case 59: case 60: { // A signal or a depot on a track below the ground.
				if (_buried_tracks.empty()) break;
				const BuriedTrack &r = std::next(_buried_tracks.begin(), rnd(static_cast<uint>(_buried_tracks.size())))->second;
				if (r.bits == 0) break;
				if (what == 59) sent = Command<Commands::BuriedSignal>::Post(r.tile, r.tile, static_cast<int16_t>(r.level + (r.uphill != DiagDirection::Invalid ? rnd(2) : 0)), static_cast<uint8_t>(FindFirstBit(r.bits)), to_underlying(rnd(2) == 0 ? SignalType::Path : SignalType::PathOneWay), static_cast<uint8_t>(rnd(2)), 1, rnd(5) == 0, 0, false, SignalDragFlags{});
				else sent = Command<Commands::BuildBuriedRailDepot>::Post(near(r.tile, 1), r.level, rt, dir, static_cast<DepotDesign>(rnd(4)));
				break;
			}
			case 61: case 62: { // Copy a railway tunnel, from the surface or from below, with what stands around it.
				static TileIndex last_place = INVALID_TILE;
				static BlueprintPasteData last_paste;
				if (last_place != INVALID_TILE && rnd(5) == 0) { // The same once more: most of it stands there already.
					sent = Command<Commands::PasteBlueprint>::Post(last_place, last_paste);
					break;
				}
				const TileIndex m = own_rail_mouth();
				if (m == INVALID_TILE) break;
				Blueprint copied;
				const bool below = rnd(3) == 0;
				{
					AutoRestoreBackup<bool> view(_underground_rail_view, below);
					AutoRestoreBackup<int> slice(_rail_slice_level, GetTileZ(m));
					if (CopyAreaToBlueprint(TileArea(near(m, 9), near(m, 9)), copied) == 0 || !copied.HasRailTunnels()) break;
				}
				BlueprintPasteData paste;
				paste.blueprint = TransformBlueprint(copied, rnd(4), rnd(3) == 0);
				paste.terraform_mode = below ? BlueprintTerraformMode::None : static_cast<BlueprintTerraformMode>(rnd(3));
				paste.height_offset = static_cast<int8_t>(rnd(3));
				if (below) paste.underground_level = static_cast<int16_t>(rnd(4));
				for (uint i = 0; i < 8 && !sent; i++) {
					last_place = rnd(4) == 0 ? near(m, 9) : any();
					sent = Command<Commands::PasteBlueprint>::Post(last_place, paste);
				}
				last_paste = paste;
				break;
			}
			case 63: case 64: { // One drag of the bulldozer over a hill with a tunnel in it.
				const TileIndex m = rnd(2) == 0 ? own_rail_mouth() : own_mouth();
				if (m != INVALID_TILE) sent = Command<Commands::ClearArea>::Post(near(m, 9), near(m, 9), false);
				break;
			}
			case 65: case 66: { // One more stop of a station at the place of another one: on the surface, below the ground or on a bridge over it. Or one of them is taken away.
				std::vector<std::pair<const Station *, const RoadStop *>> stops;
				for (const Station *s : stations) for (const RoadStop *first : {s->bus_stops, s->truck_stops}) for (const RoadStop *rs = first; rs != nullptr; rs = rs->next) stops.emplace_back(s, rs);
				if (stops.empty()) break;
				const auto [s, rs] = stops[rnd(static_cast<uint>(stops.size()))];
				const TileIndex x = rs->xy;
				const RoadStopType type = static_cast<RoadStopType>(rnd(2));
				const int16_t level = rs->IsBuried() ? rs->level : static_cast<int16_t>(int(TileHeight(x)) - 1 - int(rnd(2)));
				switch (rnd(9)) {
					case 0: case 1: sent = Command<Commands::BuildRoadStop>::Post(x, 1, 1, type, rnd(2) == 0, dir, road, RoadStopClassID{}, 0, s->index, true); break;
					case 2: case 3: sent = Command<Commands::BuriedRoadStation>::Post(x, x, level, 1 + rnd(2), to_underlying(road), to_underlying(type), to_underlying(dir), false, ROADSTOP_CLASS_DFLT, 0, s->index); break;
					case 4: sent = Command<Commands::BuildBridge>::Post(along(x, axis, 2 + rnd(3)), along(x, axis, -2 - int(rnd(3))), TransportType::Road, static_cast<BridgeType>(rnd(MAX_BRIDGES)), to_underlying(road), BuildBridgeFlags::None); break;
					case 5: if (IsBridgeAbove(x)) sent = Command<Commands::BridgeRoadStop>::Post(x, 1, false, type, s->index, true, ROADSTOP_CLASS_DFLT, 0); break;
					case 6: if (!rs->IsBuried() && !rs->IsDeckStop()) sent = Command<Commands::LandscapeClear>::Post(x); break;
					case 7: sent = Command<Commands::BuriedRoadStation>::Post(x, x, level, 1, to_underlying(road), to_underlying(type), to_underlying(dir), true, ROADSTOP_CLASS_DFLT, 0, StationID::Invalid()); break;
					case 8: if (rs->IsDeckStop()) sent = Command<Commands::BridgeRoadStop>::Post(x, 1, true, static_cast<RoadStopType>(rs->deck_stop_type), StationID::Invalid(), false, ROADSTOP_CLASS_DFLT, 0); break;
				}
				if (const RoadStop *other = s->bus_stops; sent && other != nullptr) { // How often do they really stand above each other?
					static uint pairs = 0;
					for (const RoadStop *a = other; a != nullptr; a = a->next) for (const RoadStop *b = a->next; b != nullptr; b = b->next) if (a->xy == b->xy && ++pairs % 50 == 1) Debug(misc, 0, "ABOVE {} times two stops at one place", pairs);
				}
				break;
			}
""")
sub("src/misc.cpp", '#include "safeguards.h"\n', "".join('#include "%s"\n' % h for h in "depot_plan.h engine_cmd.h autoreplace_base.h signs_base.h external_city.h tunnel_base.h cargopacket.h linkgraph/linkgraph.h tracerestrict.h story_base.h roadstop_base.h order_backup.h group.h subsidy_base.h league_base.h industry.h tbtr_template_vehicle.h economy_base.h company_base.h plans_base.h town.h goal_base.h order_base.h object_base.h depot_base.h station_base.h waypoint_base.h train.h roadveh.h ship.h aircraft.h effectvehicle_base.h disaster_vehicle.h debug.h".split()) + "".join('#include "%s"\n' % h for h in "rail_cmd.h road_cmd.h station_cmd.h tunnelbridge_cmd.h terraform_cmd.h landscape_cmd.h tree_cmd.h town_cmd.h vehicle_cmd.h train_cmd.h order_cmd.h timetable_cmd.h autoreplace_cmd.h group_cmd.h tbtr_template_vehicle_cmd.h water_cmd.h waypoint_cmd.h blueprint_cmd.h airport_cmd.h underground_rail.h underground_road.h underground_road_cmd.h bridge.h engine_base.h engine_func.h rail.h rail_map.h road_func.h road_map.h road.h depot_map.h station_map.h tunnelbridge_map.h newgrf_station.h newgrf_roadstop.h core/backup_type.hpp".split()).replace("%", "%") + '''#include <map>
#include "safeguards.h"

template <typename T> static void TestFreshType(const char *name, int byte)
{
	uint8_t *p = new uint8_t[sizeof(T) + 16];
	for (size_t i = 0; i < sizeof(T); i++) static_cast<volatile uint8_t *>(p)[i] = byte;
	::new (static_cast<void *>(p)) T(std::remove_cv_t<decltype(T::index)>{});
	const volatile uint8_t *q = p;
	for (size_t i = 0; i < sizeof(T); i++) {
		if (q[i] != byte) continue;
		const size_t from = i;
		while (i < sizeof(T) && q[i] == byte) i++;
		Debug(misc, 0, "FRESH {} {} {} {}", name, sizeof(T), from, i - from);
	}
}
void TestFreshTypes(int byte)
{
''' + "".join('	TestFreshType<%s>("%s", byte);\n' % (t, t) for t in "EngineRenew Sign ExternalCity ExternalBoundary Tunnel CargoPacket LinkGraph TraceRestrictProgram TraceRestrictSlot TraceRestrictSlotGroup TraceRestrictCounter StoryPageElement StoryPage RoadStop Group Subsidy LeagueTableElement LeagueTable Industry TemplateVehicle CargoPayment Company Plan Town Goal OrderPoolItem OrderList Object Depot Station Waypoint Train RoadVehicle Ship Aircraft EffectVehicle DisasterVehicle".split()) + "}\n" + PLAY_ALL)
for f, a in (("src/network/network.cpp", "			_sync_seed_1 = _random.state[0];\n			_sync_state_checksum"), ("src/network/network_client.cpp", "	_network_sync_records.push_back({ NSRE_FRAME_DONE")):
    sub(f, "StateGameLoop();\n\n" + a, "StateGameLoop();\n			extern void TestAircraftFrame(); TestAircraftFrame();\n\n" + a)
sub("src/pbs_air.cpp", '#include "date_func.h"\n\n#include "safeguards.h"', '#include "date_func.h"\n#include "debug.h"\n#include "core/format.hpp"\n\n#include "safeguards.h"')
sub("src/pbs_air.cpp", '''bool IsAircraftTerminalAvailable(const Aircraft *v, TileIndex tile)
{''', '''void TestAircraftFrame()
{
	extern uint32_t _frame_counter;
	extern void TestScanFresh(); TestScanFresh(); PX_SIGNAL_LIST
	if (std::getenv("PX_FRESH_TYPES") != nullptr) { extern void TestFreshTypes(int byte); TestFreshTypes(90); TestFreshTypes(195); _exit(0); }
	static FILE *trace = std::getenv("PX_TRACE") != nullptr ? fopen("trace.txt", "w") : nullptr;
	static const bool tables = std::getenv("PX_TABLES") != nullptr;
	if (trace != nullptr) {
		static std::map<VehicleID, std::string> last;
		for (const Aircraft *v : Aircraft::Iterate()) {
			if (!v->IsNormalAircraft()) continue;
			format_buffer b;
			b.format("tile={} x={} y={} z={} dir={} state={} td={} ntd={} np={}/{}/{} next={} spd={} sub={} prog={} taxi={} push={} fl={} hid={} term={} rrw={} blk={}/{}/{} ign={} last={} turns={}/{} ord={}/{} lut={} crash={} target={} vf={} rng={}/{} maxs={} load={} brk={}/{}/{} jrt={} jleg={} jent={} rel={} bdc={}/{}",
				v->tile, v->x_pos, v->y_pos, v->z_pos, to_underlying(v->direction), to_underlying(v->state), to_underlying(v->trackdir), to_underlying(v->next_trackdir), to_underlying(v->next_pos.pos), v->next_pos.x, v->next_pos.y,
				v->GetNextTile(), v->cur_speed, v->subspeed, v->progress, v->taxi_progress, v->pushback_progress, v->flags, v->vehstatus.base(), v->allocated_terminal, v->reserved_runway, v->taxi_blocked_ticks, v->taxi_jam_ticks, to_underlying(v->taxi_block_reason), v->ignore_airport_reservations, to_underlying(v->last_cached_state),
				v->number_consecutive_turns, v->turn_counter, to_underlying(v->current_order.GetType()), v->current_order.GetDestination().base(), v->load_unload_ticks, v->crashed_counter, v->targetairport, v->vehicle_flags.base(), v->acache.cached_max_range, v->acache.cached_max_range_sqr, v->vcache.cached_max_speed, v->cargo.StoredCount(),
				v->landing_brake_speed, v->landing_brake_distance, v->landing_roll_start_available, v->junction_request_tick.base(), v->junction_legacy, v->junction_entered, v->reliability, v->breakdown_ctr, v->breakdown_delay);
			b.append(" plan="); for (const auto &n : v->planned_path) b.format("{}:{}{} ", n.tile, to_underlying(n.td), n.choice ? "c" : "");
			b.append(" virt="); for (const auto &n : v->virtual_path) b.format("{}:{} ", n.tile, to_underlying(n.trackdirs));
			b.append(" res="); for (const auto &n : v->reserved_path) b.format("{}:{} ", n.tile, to_underlying(n.tracks));
			b.append(" trw="); for (TileIndex t : v->taxi_runways) b.format("{} ", t);
			b.append(" jt="); for (TileIndex t : v->junction_tiles) b.format("{} ", t);
			b.append(" jr="); for (TileIndex t : v->junction_regions) b.format("{} ", t);
			b.append(" jrr="); for (TileIndex t : v->junction_request_regions) b.format("{} ", t);
			b.append(" jrt="); for (TileIndex t : v->junction_request_tiles) b.format("{} ", t);
			b.append(" jl="); for (TileIndex t : v->junction_legacy_tiles) b.format("{} ", t);
			for (const auto *l : {&v->junction_actions, &v->junction_requests}) { b.append(" act="); for (const auto &a : *l) { b.format("[{} {} {} {} {} {}:", a.junction, a.entry_tile, a.exit_tile, to_underlying(a.entry_td), to_underlying(a.exit_td), a.entered); for (size_t i = 0; i < a.tiles.size(); i++) b.format("{}/{}/{} ", a.tiles[i], to_underlying(a.tracks[i]), to_underlying(a.swept[i])); b.append("]"); } }
			b.append(" path="); for (size_t i = 0; i < v->path.td.size(); i++) b.format("{}:{} ", v->path.tile[i], to_underlying(v->path.td[i]));
			std::string now = b.to_string();
			auto &old = last[v->index];
			if (old == now) continue;
			fmt::print(trace, "{:08X} {} {}\\n", _frame_counter, v->index, now);
			old = std::move(now);
		}
		fflush(trace);
	}
	if (!tables) return;
	static std::map<std::string, uint> said;
	const auto say = [&](std::string what, const std::string &more) { if (said[what]++ == 0) Debug(misc, 0, "TABLE {} frame {:08X} {}", what, _frame_counter, more); };
	/* Junctions of the airports. */
	std::vector<StationID> known;
	for (const auto &[id, g] : _aircraft_junction_geometry) known.push_back(id);
	for (StationID id : known) {
		const AircraftJunctionGeometry used = _aircraft_junction_geometry[id];
		_aircraft_junction_geometry.erase(id);
		const AircraftJunctionGeometry fresh = GetAircraftJunctionGeometry(id);
		if (used.regions != fresh.regions || used.tiles != fresh.tiles) say(fmt::format("junctions of station {}", id), fmt::format("{} in use, {} when built again", used.regions.size(), fresh.regions.size()));
		_aircraft_junction_geometry[id] = used;
	}
	/* Who has booked what. */
	std::map<TileIndex, AircraftTileOwners> tile_owners;
	std::map<TileIndex, VehicleID> terminals, runways;
	std::map<TileIndex, std::map<VehicleID, TrackdirBits>> booked;
	std::set<VehicleID> legacy, owners, requests;
	for (const Aircraft *v : Aircraft::Iterate()) {
		if (!v->IsNormalAircraft()) continue;
		if (v->junction_legacy) legacy.insert(v->index);
		if (!v->junction_actions.empty()) owners.insert(v->index);
		if (!v->junction_requests.empty()) requests.insert(v->index);
		if (v->ignore_airport_reservations) continue;
		for (const auto &r : v->reserved_path) tile_owners[r.tile][v->index] |= r.tracks;
		if (v->allocated_terminal != INVALID_TILE) terminals.emplace(v->allocated_terminal, v->index);
		if (v->reserved_runway != INVALID_TILE) for (TileIndex t : RunwayTiles(v->reserved_runway)) runways.emplace(t, v->index);
		for (TileIndex e : v->taxi_runways) for (TileIndex t : RunwayTiles(e)) runways.emplace(t, v->index);
		for (const auto &r : v->virtual_path) booked[r.tile].emplace(v->index, r.trackdirs);
	}
	const auto text = [](const auto &m) { std::string r; for (const auto &e : m) r += fmt::format("{} ", e.first); return r; };
	if (tile_owners != _aircraft_tile_owners) say("tile owners", text(_aircraft_tile_owners) + "| " + text(tile_owners));
	if (terminals != _aircraft_terminal_owners) say("terminals", text(_aircraft_terminal_owners) + "| " + text(terminals));
	if (runways != _aircraft_runway_owners) say("runways", text(_aircraft_runway_owners) + "| " + text(runways));
	if (booked != _aircraft_virtual_bookings) say("bookings", text(_aircraft_virtual_bookings) + "| " + text(booked));
	std::set<VehicleID> used_requests; for (const auto &[id, a] : _aircraft_junction_requests) used_requests.insert(id);
	if (legacy != _aircraft_junction_legacy) say("legacy", "");
	if (owners != _aircraft_junction_owners) say("junction owners", fmt::format("{} in use, {} by the aircraft", _aircraft_junction_owners.size(), owners.size()));
	if (requests != used_requests) say("junction requests", fmt::format("{} in use, {} by the aircraft", used_requests.size(), requests.size()));
}

bool IsAircraftTerminalAvailable(const Aircraft *v, TileIndex tile)
{'''.replace("PX_SIGNAL_LIST", "extern void TestSignalList(); TestSignalList();" if repaired else ""))
sub("src/station_cmd.cpp", '#include "station_cmd.h"\n', '#include "station_cmd.h"\n#include "airport_cmd.h"\n#include "blueprint_cmd.h"\n#include "core/backup_type.hpp"\n#include "network/network_internal.h"\n#include <map>\n')
sub("src/station_cmd.cpp", '''void OnTick_Station()
{
''', '''void TestSendAirportCommand()
{
	const auto number = [](const char *c) { int n = 0; for (; c != nullptr && *c >= '0' && *c <= '9'; c++) n = n * 10 + *c - '0'; return n; };
	static const int every = number(std::getenv("PX_PLAY"));
	static uint32_t seed = 1; // Of its own: the game's random numbers stay as they would be.
	static std::map<uint, uint> counts;
	static uint calls = 0;
	const auto rnd = [&](uint n) { seed = seed * 1664525 + 1013904223; return (seed >> 8) % n; };
	if (every == 0 || ++calls % every != 0) return;

	std::vector<Company *> companies;
	for (Company *c : Company::Iterate()) companies.push_back(c);
	if (companies.empty()) return;
	const CompanyID owner = companies[rnd(static_cast<uint>(companies.size()))]->index;
	std::vector<Station *> airports;
	for (Station *st : Station::Iterate()) {
		if (st->airport.type == AT_CUSTOM && st->airport.tile != INVALID_TILE && st->owner == owner) airports.push_back(st);
	}
	AutoRestoreBackup company(_current_company, owner);
	AutoRestoreBackup local(_local_company, owner);
	const auto send = [&]<Commands Tcmd>(uint kind, TileIndex tile, const CommandCost &test, const auto &payload) {
		if (test.Failed()) return;
		counts[kind]++;
		extern void NetworkSendCommandImplementation(Commands cmd, TileIndex tile, const CommandPayloadBase &payload, StringID error_msg, CommandCallback callback, CallbackParameter callback_param, CompanyID company);
		NetworkSendCommandImplementation(Tcmd, tile, payload, StringID{0}, CommandCallback::None, 0, owner);
	};

	const uint what = airports.size() < 6 ? 20 : rnd(23);
	if (what >= 19) { // A new airport of any kind, turned in any direction, on any surface it may have.
		std::vector<uint8_t> kinds;
		for (uint i = 0; i < NUM_AIRPORTS; i++) if (AirportSpec::GetWithoutOverride(i)->enabled && AirportSpec::GetWithoutOverride(i)->IsAvailable()) kinds.push_back(i);
		if (kinds.empty()) return;
		const uint8_t kind = kinds[rnd(static_cast<uint>(kinds.size()))];
		const DiagDirection turn = static_cast<DiagDirection>(rnd(4));
		for (uint i = 0; i < 40; i++) {
			const TileIndex t = TileXY(1 + rnd(Map::MaxX() - 20), 1 + rnd(Map::MaxY() - 20));
			const auto test = CmdBuildAirport({}, t, kind, 0, INVALID_AIRTYPE, turn, StationID::Invalid(), false);
			if (test.Failed()) continue;
			send.template operator()<Commands::BuildAirport>(what, t, test, CmdPayload<Commands::BuildAirport>::Make(kind, 0, INVALID_AIRTYPE, turn, StationID::Invalid(), false));
			break;
		}
	} else {
		Station *st = airports[rnd(static_cast<uint>(airports.size()))];
		const AirType at = st->airport.air_type;
		TileIndex t = TileXY(Clamp<int>(TileX(st->airport.tile) + rnd(st->airport.w + 2) - 1, 1, Map::MaxX() - 2), Clamp<int>(TileY(st->airport.tile) + rnd(st->airport.h + 2) - 1, 1, Map::MaxY() - 2));
		static const AirportTileType types[] = {ATT_APRON_NORMAL, ATT_APRON_HELIPAD, ATT_APRON_HELIPORT, ATT_HANGAR_STANDARD, ATT_INFRASTRUCTURE_WITH_CATCH, ATT_INFRASTRUCTURE_NO_CATCH};
		const AirportTileType type = types[rnd(6)];
		const AirportTiles look = static_cast<AirportTiles>(type == ATT_INFRASTRUCTURE_WITH_CATCH ? rnd(5) : type == ATT_INFRASTRUCTURE_NO_CATCH ? ATTG_NO_CATCH_FLAG + rnd(6) : 0);
		const DiagDirection dir = static_cast<DiagDirection>(rnd(4));
		const bool on = rnd(2) != 0;
		const bool here = IsAirportTile(t) && GetStationIndex(t) == st->index;
		if (what <= 14 && !here) return;
		switch (what) {
			case 0: case 1: { const Track track = static_cast<Track>(rnd(6)); send.template operator()<Commands::AddRemoveTracksAirport>(what, t, CmdAddRemoveTracksToAirport({}, t, t, at, on, track), CmdPayload<Commands::AddRemoveTracksAirport>::Make(t, at, on, track)); break; }
			case 2: send.template operator()<Commands::AirportToggleGround>(what, t, CmdAirportToggleGround({}, t, t, at, false), CmdPayload<Commands::AirportToggleGround>::Make(t, at, false)); break;
			case 3: { const uint8_t gfx = rnd(21); send.template operator()<Commands::AirportChangeTrackGfx>(what, t, CmdAirportChangeTrackGFX({}, t, t, at, gfx, false), CmdPayload<Commands::AirportChangeTrackGfx>::Make(t, at, gfx, false)); break; }
			case 4: case 5: case 6: send.template operator()<Commands::ChangeAirport>(what, t, CmdChangeAirportTiles({}, t, t, at, type, look, dir, true, false), CmdPayload<Commands::ChangeAirport>::Make(t, at, type, look, dir, true, false)); break;
			case 7: case 8: send.template operator()<Commands::ChangeAirport>(what, t, CmdChangeAirportTiles({}, t, t, at, type, look, dir, false, false), CmdPayload<Commands::ChangeAirport>::Make(t, at, type, look, dir, false, false)); break;
			case 9: {
				if (st->airport.runways.empty()) break;
				t = st->airport.runways[rnd(static_cast<uint>(st->airport.runways.size()))];
				const TileIndex end = GetRunwayExtreme(t, GetRunwayExtremeDirection(t));
				if (end == INVALID_TILE) break;
				send.template operator()<Commands::ChangeAirport>(what, t, CmdChangeAirportTiles({}, t, end, at, ATT_RUNWAY_START_ALLOW_LANDING, ATTG_DEFAULT_GFX, DiagDirection::NE, false, false), CmdPayload<Commands::ChangeAirport>::Make(end, at, ATT_RUNWAY_START_ALLOW_LANDING, ATTG_DEFAULT_GFX, DiagDirection::NE, false, false));
				break;
			}
			case 10: case 11: case 12:
				for (uint i = 0; i < 60; i++) {
					const TileIndex from = TileXY(Clamp<int>(TileX(st->airport.tile) + rnd(st->airport.w), 1, Map::MaxX() - 2), Clamp<int>(TileY(st->airport.tile) + rnd(st->airport.h), 1, Map::MaxY() - 2));
					if (!st->TileBelongsToAirport(from)) continue;
					const TileIndexDiffC step = TileIndexDiffCByDiagDir(static_cast<DiagDirection>(rnd(4)));
					const int length = 4 + rnd(4);
					const TileIndex end = TileAddWrap(from, step.x * length, step.y * length);
					if (end == INVALID_TILE) continue;
					const auto test = CmdChangeAirportTiles({}, from, end, at, ATT_RUNWAY_START_ALLOW_LANDING, ATTG_DEFAULT_GFX, DiagDirection::NE, true, false);
					if (test.Failed()) continue;
					send.template operator()<Commands::ChangeAirport>(what, from, test, CmdPayload<Commands::ChangeAirport>::Make(end, at, ATT_RUNWAY_START_ALLOW_LANDING, ATTG_DEFAULT_GFX, DiagDirection::NE, true, false));
					break;
				}
				break;
			case 13: { // A building of the airport set, as chosen in the window for buildings.
				std::vector<AirportTileGfxSet> candidates;
				GetGRFAirportTileCandidates(ATT_INFRASTRUCTURE_WITH_CATCH, candidates);
				if (candidates.empty()) break;
				const auto &g = candidates[rnd(static_cast<uint>(candidates.size()))].variants[rnd(4)];
				if (!g.has_value()) break;
				send.template operator()<Commands::SetAirportTileGfx>(what, t, CmdSetAirportTileGfx({}, t, ATT_INFRASTRUCTURE_WITH_CATCH, g->source_grfid, g->source_airport, g->source_layout, g->source_pos, g->source_rotation),
						CmdPayload<Commands::SetAirportTileGfx>::Make(ATT_INFRASTRUCTURE_WITH_CATCH, g->source_grfid, g->source_airport, g->source_layout, g->source_pos, g->source_rotation));
				break;
			}
			case 14: if (rnd(4) == 0) send.template operator()<Commands::AddRemoveAirportTiles>(what, t, CmdAddRemoveAirportTiles({}, t, t, false, at, StationID::Invalid(), false), CmdPayload<Commands::AddRemoveAirportTiles>::Make(t, false, at, StationID::Invalid(), false)); break;
			case 15: case 16: if (!IsAirportTile(t)) send.template operator()<Commands::AddRemoveAirportTiles>(what, t, CmdAddRemoveAirportTiles({}, t, t, true, at, st->index, false), CmdPayload<Commands::AddRemoveAirportTiles>::Make(t, true, at, st->index, false)); break;
			case 17: { // Copy the airport, turn it and put it somewhere else.
				if (rnd(3) != 0) break;
				Blueprint copied;
				if (CopyAreaToBlueprint(st->airport, copied) == 0) break;
				BlueprintPasteData paste;
				paste.blueprint = TransformBlueprint(copied, rnd(4), rnd(4) == 0);
				for (uint i = 0; i < 20; i++) {
					const TileIndex to = TileXY(1 + rnd(Map::MaxX() - 20), 1 + rnd(Map::MaxY() - 20));
					const auto test = CmdPasteBlueprint({}, to, paste);
					if (test.Failed()) continue;
					send.template operator()<Commands::PasteBlueprint>(what, to, test, CmdPayload<Commands::PasteBlueprint>::Make(paste));
					break;
				}
				break;
			}
			case 18: {
				if (rnd(6) == 0) { const AirType other = rnd(2) == 0 ? AIRTYPE_ASPHALT : AIRTYPE_DARK; send.template operator()<Commands::ChangeAirType>(what, st->airport.tile, CmdChangeAirType({}, st->airport.tile, other), CmdPayload<Commands::ChangeAirType>::Make(other)); }
				else if (rnd(8) == 0 && airports.size() > 12) { t = st->airport.tile; for (TileIndex a : st->airport) if (st->TileBelongsToAirport(a)) { t = a; break; } send.template operator()<Commands::LandscapeClear>(100, t, Command<Commands::LandscapeClear>::Do(DoCommandFlags{}, t), CmdPayload<Commands::LandscapeClear>::Make()); }
				break;
			}
		}
	}
	static CalTime::Year year{0};
	if (year != CalTime::CurYear()) {
		year = CalTime::CurYear();
		std::string line; uint sum = 0;
		for (const auto &[key, n] : counts) { line += fmt::format(" {}:{}", key, n); sum += n; }
		Debug(misc, 0, "PLAY {}: {} commands sent;{}", year, sum, line);
	}
}

void OnTick_Station()
{
''')
print("undone" if undo else "done")

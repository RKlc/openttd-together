#!/usr/bin/env python3
"""For tests only, never in a program that is handed out. Usage: <this> <source folder> [undo]

Signals that are dragged along a track are first tried out and then built. Where the two differ, a train that stands still has booked a way from the land into a tunnel: what is done first
makes that way shorter or longer, and the track below the ground is free or booked for what comes next. Anything else that differs is a fault.

PX_SIGNAL_LINES=<n>     in each step n such orders, on any track of any company of the world: to build and to take away, with every kind of signal, filled up or not, with and without the smallest gaps.
                        An order whose trial and whose work differ is written to the log, "SIGNALS differ: ...", with every square that it touched in the one and in the other.
PX_SIGNAL_CONVERT=<n>   every n-th order gives an area of track another kind instead, most of them around a mouth of a tunnel.
PX_SIGNAL_EVERY=<n>     only in every n-th step, so that the trains get somewhere meanwhile.
PX_SIGNAL_END=<n>       after so many orders the game says how many there were, how many differed and why some were refused, and ends.
PX_SEED=<n>             another series of orders.
PX_SIGNAL_ROBOT=1       the random player of debug-network.py and debug-any.py gives its orders (PX_PLAY_ALL, PX_ANY) in a game without a network, too. When such an order for signals differs, the log has the
                        same lines.
Not in a network game: the orders do not go through the network.
"""
import sys
undo = "undo" in sys.argv; root = sys.argv[1]
def sub(path, a, b):
    p = root + "/" + path; s = open(p, encoding="utf-8").read()
    if undo: a, b = b, a
    assert s.count(a) == 1, (path, s.count(a), a[:70]); open(p, "w", encoding="utf-8").write(s.replace(a, b))
def append(path, text):
    p = root + "/" + path; s = open(p, encoding="utf-8").read()
    if undo: assert s.endswith(text), path; s = s[:-len(text)]
    else: s += text
    open(p, "w", encoding="utf-8").write(s)

sub("src/rail_cmd.cpp", "struct SignalTrackHelperParamsBase {};\n", '''struct SignalTrackHelperParamsBase {};
struct SignalStep { TileIndex tile; Trackdir td; int16_t level; bool only_looks; int place; bool good; Money cost; StringID why; std::string on; }; // PXSIGNALS
static std::vector<SignalStep> _signal_trial, _signal_work; static bool _signal_works = false;
static void NoteSignalStep(TileIndex tile, Trackdir td, int16_t level, bool only_looks, int place, const CommandCost &ret, std::string on)
{
	(_signal_works ? _signal_work : _signal_trial).push_back({tile, td, level, only_looks, place, ret.Succeeded(), ret.GetCost(), ret.Failed() ? ret.GetErrorMessage() : INVALID_STRING_ID, std::move(on)});
}
static std::string WhatLiesThere(TileIndex tile, Trackdir td, int16_t level)
{
	if (level != INT16_MIN) return "below";
	const Track t = TrackdirToTrack(td); std::string s = fmt::format("type {}", to_underlying(GetTileType(tile)));
	if (IsPlainRailTile(tile)) s += fmt::format(" tracks {:X} signals {:X} kind {} booked {:X}", to_underlying(GetTrackBits(tile)), HasSignals(tile) ? GetPresentSignals(tile) : 0, HasSignals(tile) && HasSignalOnTrack(tile, t) ? static_cast<int>(GetSignalType(tile, t)) : -1, to_underlying(GetRailReservationTrackBits(tile)));
	if (IsTileType(tile, TileType::TunnelBridge)) s += fmt::format(" {} to {} direction {} simulated {} in {} out {} half {}", IsTunnel(tile) ? "tunnel" : "bridge", GetOtherTunnelBridgeEnd(tile), to_underlying(GetTunnelBridgeDirection(tile)), IsTunnelBridgeWithSignalSimulation(tile), IsTunnelBridgeSignalSimulationEntrance(tile), IsTunnelBridgeSignalSimulationExit(tile), IsTunnelBridgeWithSignalSimulation(tile) && IsTunnelBridgeSemaphore(tile));
	if (IsPlainRailTile(tile) && HasReservedTracks(tile, TrackToTrackBits(t))) { const Train *v = GetTrainForReservation(tile, t); s += v == nullptr ? " nobody's" : fmt::format(" by {} speed {} stopped {} realistic {}", v->index, v->cur_speed, v->vehstatus.Test(VehState::Stopped), v->UsingRealisticBraking()); }
	return s;
}
''')
sub("src/rail_cmd.cpp", "	CommandCost total_cost(ExpensesType::Construction);\n\n	if (end_tile >= Map::Size() || !ValParamTrackOrientation(track)) return CMD_ERROR;\n	if (signal_density == 0", "	CommandCost total_cost(ExpensesType::Construction);\n	_signal_works = flags.Test(DoCommandFlag::Execute); (_signal_works ? _signal_work : _signal_trial).clear(); // PXSIGNALS\n\n	if (end_tile >= Map::Size() || !ValParamTrackOrientation(track)) return CMD_ERROR;\n	if (signal_density == 0")
sub("src/rail_cmd.cpp", "			CommandCost ret = build_signal(tile, trackdir, level, test_only, signal_ctr == 0);\n", "			std::string on_it = WhatLiesThere(tile, trackdir, level); // PXSIGNALS\n			CommandCost ret = build_signal(tile, trackdir, level, test_only, signal_ctr == 0);\n			NoteSignalStep(tile, trackdir, level, test_only, signal_ctr, ret, std::move(on_it));\n")
sub("src/rail_cmd.cpp", "				ret = build_signal(last_suitable_tile, last_suitable_trackdir, last_suitable_level, false, false);\n", "				on_it = WhatLiesThere(last_suitable_tile, last_suitable_trackdir, last_suitable_level); // PXSIGNALS\n				ret = build_signal(last_suitable_tile, last_suitable_trackdir, last_suitable_level, false, false);\n				NoteSignalStep(last_suitable_tile, last_suitable_trackdir, last_suitable_level, false, -last_suitable_ctr - 1, ret, std::move(on_it));\n")
append("src/rail_cmd.cpp", '''
/*PXSIGNALS*/
#include <map>
void SaySignalSteps()
{
	const auto &before = _signal_trial, &after = _signal_work;
	auto say = [](const SignalStep &s) { return fmt::format("place {} ({}x{}) td {} level {} {} -> {} {} why {} | {}", s.place, TileX(s.tile), TileY(s.tile), to_underlying(s.td), s.level, s.only_looks ? "looks" : "works", s.good, s.cost, s.why, s.on); };
	for (size_t i = 0, shown = 0; i < std::max(before.size(), after.size()) && shown < 40; i++) {
		const std::string x = i < before.size() ? say(before[i]) : "-", y = i < after.size() ? say(after[i]) : "-";
		if (x == y && i > 3) continue;
		shown++; Debug(misc, 0, "SIGNALS   {} trial: {}", x == y ? "=" : "#", x); if (x != y) Debug(misc, 0, "SIGNALS   # work:  {}", y);
	}
}
void TestSignalLines()
{
	auto number = [](const char *name) { uint n = 0; for (const char *c = std::getenv(name); c != nullptr && *c != 0; c++) n = n * 10 + (*c - '0'); return n; };
	static const uint orders = number("PX_SIGNAL_LINES"), every = std::max(1U, number("PX_SIGNAL_EVERY")), end = number("PX_SIGNAL_END");
	static uint64_t seed = 88172645463325252ULL + number("PX_SEED") * 2654435761ULL;
	static uint step = 0, given = 0, built = 0, differ = 0, refused = 0; static std::map<StringID, uint> why;
	if (orders == 0 || ++step % every != 0) return;
	auto rnd = [](uint n) { seed ^= seed << 13; seed ^= seed >> 7; seed ^= seed << 17; return static_cast<uint>((seed >> 11) % n); };
	for (uint o = 0; o < orders; o++) {
		static std::vector<TileIndex> rails; static uint looked = 0; // all tracks of the world, looked for anew now and then
		if (looked++ % 20000 == 0) { rails.clear(); for (uint i = 0; i < Map::Size(); i++) { const TileIndex t{i}; if (IsPlainRailTile(t) && Company::IsValidID(GetTileOwner(t))) rails.push_back(t); } }
		if (rails.empty()) return;
		const TileIndex tile = rails[rnd(static_cast<uint>(rails.size()))];
		if (!IsPlainRailTile(tile) || !Company::IsValidID(GetTileOwner(tile))) continue;
		static const uint convert = number("PX_SIGNAL_CONVERT"); static uint asked = 0;
		if (convert != 0 && ++asked % convert == 0) {
			TileIndex middle = tile; if (rnd(4) != 0 && !_unfinished_portals.empty()) { auto it = _unfinished_portals.begin(); std::advance(it, rnd(static_cast<uint>(_unfinished_portals.size()))); if (Company::IsValidID(GetTileOwner(it->first))) middle = it->first; }
			auto beside = [&](uint r) { return TileXY(Clamp<int>(TileX(middle) + rnd(2 * r + 1) - r, 1, Map::MaxX() - 1), Clamp<int>(TileY(middle) + rnd(2 * r + 1) - r, 1, Map::MaxY() - 1)); };
			const uint r = 1 + rnd(8); const TileIndex from = beside(r), to = beside(r); const RailType kind = static_cast<RailType>(rnd(RAILTYPE_END));
			if (!ValParamRailType(kind)) continue;
			Backup<CompanyID> owner(_current_company, static_cast<CompanyID>(GetTileOwner(middle)), FILE_LINE);
			Company::Get(_current_company)->money = 1000000000000LL;
			const CommandCost x = Command<Commands::ConvertRail>::Do({}, from, to, kind, false), y = x.Succeeded() ? Command<Commands::ConvertRail>::Do({DoCommandFlag::Execute}, from, to, kind, false) : x;
			UpdateSignalsInBuffer(); if (_extra_aspects > 0) FlushDeferredAspectUpdates();
			owner.Restore(); given++; if (x.Failed()) { refused++; why[x.GetErrorMessage()]++; } else { built++; }
			if (x.Failed() == y.Failed() && x.GetCost() == y.GetCost()) continue;
			if (++differ > 12) continue;
			Debug(misc, 0, "SIGNALS differ: order {} convert ({}x{}) to ({}x{}) kind {}: trial {} {}, work {} {}", given, TileX(from), TileY(from), TileX(to), TileY(to), kind, x.Succeeded(), x.GetCost(), y.Succeeded(), y.GetCost());
			continue;
		}
		TrackBits bits = GetTrackBits(tile); Track track = FindFirstTrack(bits); for (uint skip = rnd(3); skip > 0 && bits != TRACK_BIT_NONE; skip--) { track = RemoveFirstTrack(&bits); }
		Trackdir td = TrackToTrackdir(track); if (rnd(2) != 0) td = ReverseTrackdir(td);
		TileIndex last = tile; Trackdir walk = td;
		for (uint n = rnd(26); n > 0; n--) { const TileIndex next = AddTileIndexDiffCWrap(last, _trackdelta[walk]); if (next == INVALID_TILE || !IsValidTile(next)) break; last = next; if (!IsDiagonalTrackdir(walk)) walk = GetOtherTrackdir(walk); }
		const auto drag = static_cast<SignalDragFlags>(rnd(8)); const bool take = rnd(3) == 0, ctrl = rnd(8) == 0; const auto type = static_cast<SignalType>(std::array<uint8_t, 8>{5, 5, 5, 4, 4, 0, 0, 3}[rnd(8)]); const auto variant = static_cast<SignalVariant>(rnd(2)); const uint8_t gap = 1 + rnd(10);
		Backup<CompanyID> company(_current_company, static_cast<CompanyID>(GetTileOwner(tile)), FILE_LINE);
		Company::Get(_current_company)->money = 1000000000000LL;
		auto order = [&](DoCommandFlags flags) { return take ? Command<Commands::RemoveSignalLong>::Do(flags, tile, last, track, drag, {}) : Command<Commands::BuildSignalLong>::Do(flags, tile, last, track, type, variant, 0, ctrl, drag, gap); };
		const CommandCost a = order({});
		const CommandCost b = a.Succeeded() ? order({DoCommandFlag::Execute}) : a;
		UpdateSignalsInBuffer(); if (_extra_aspects > 0) FlushDeferredAspectUpdates();
		company.Restore(); given++; if (a.Failed()) { refused++; why[a.GetErrorMessage()]++; } else { built++; }
		if (a.Failed() == b.Failed() && a.GetCost() == b.GetCost()) continue;
		if (++differ > 12) continue;
		Debug(misc, 0, "SIGNALS differ: order {} {} ({}x{}) to ({}x{}) track {} type {} variant {} ctrl {} drag {} gap {}: trial {} {}, work {} {}", given, take ? "take" : "build", TileX(tile), TileY(tile), TileX(last), TileY(last), track, to_underlying(type), to_underlying(variant), ctrl, to_underlying(drag), gap, a.Succeeded(), a.GetCost(), b.Succeeded(), b.GetCost());
		SaySignalSteps();
	}
	if (end != 0 && given >= end) {
		Debug(misc, 0, "SIGNALS end: {} orders, {} carried out, {} refused, {} differ; a signal costs {}", given, built, refused, differ, _price[Price::BuildSignals]);
		for (const auto &[text, n] : why) Debug(misc, 0, "SIGNALS refused {} x text {}", n, text);
		_exit(0);
	}
}
''')
sub("src/command.cpp", "	const bool can_change_booked_way = cmd == Commands::BuildSignalLong", """	if (extern void SaySignalSteps(); res.GetCost() != res2.GetCost() && (cmd == Commands::BuildSignalLong || cmd == Commands::RemoveSignalLong)) { Debug(misc, 0, "SIGNALS differ: an order of the robot, trial {}, work {}", res.GetCost(), res2.GetCost()); SaySignalSteps(); } // PXSIGNALS
	const bool can_change_booked_way = cmd == Commands::BuildSignalLong""")
sub("src/openttd.cpp", '''	/* What is played back has these pauses in it. */
''', '''	{ extern void TestSignalLines(); extern void TestSendAnyCommand() __attribute__((weak)); if (!HasModalProgress()) { TestSignalLines(); if (std::getenv("PX_SIGNAL_ROBOT") != nullptr && TestSendAnyCommand != nullptr) TestSendAnyCommand(); } } // PXSIGNALS
	/* What is played back has these pauses in it. */
''')
print("undone" if undo else "done")

#!/usr/bin/env python3
"""For tests only, never in a program that is handed out. Usage: <this> <source folder> [undo]

How every train of every company runs: how often it came to a station, how long it waited there without a way to the next stop, how long for a free track, how long it was lost. Plays without a screen:
PX_ARRIVALS=<file> PX_DAYS=<days> [PX_SET="pf.wait_in_station_without_way=1"] openttd -v null:ticks=2000000000 -s null -m null -g <world>      and ends by itself. The file gets one line of JSON.
PX_CUT="<x>,<y>,<day>,<day>;..." takes the track of that square away on the first day and puts it back on the second one (0: never), as its owner would. PX_DO="<day>:<what>;...": gone-<number of a station> takes all its platforms away for good, noorders deletes the orders of every train that waits for a way at that moment, jump puts a conditional order at the end of every list, signs writes how many trains wait.
PX_LIMIT=<days> lets a train go after it has waited so long for a way, as if the player had told it to.
PX_SAVE=<name> saves the world at the end.   PX_ARRIVALS marks the places.
"""
import sys
undo = "undo" in sys.argv; p = sys.argv[1] + "/src/openttd.cpp"; s = open(p, encoding="utf-8").read()
CODE = r'''
#include "train.h" // PX_ARRIVALS
#include "station_base.h"
#include "rail_map.h"
#include "rail_cmd.h"
#include "strings_func.h"
#include "table/strings.h"
#include "settings_func.h"
#include "order_cmd.h"
#include "station_cmd.h"
#include "news_func.h"
struct PxTrain { uint32_t arrivals = 0, early = 0, noway = 0, noway_now = 0, noway_most = 0, stuck = 0, lost = 0, still = 0, still_now = 0, still_most = 0, queue = 0; StationID at = StationID::Invalid(); bool loading = false; TileIndex tile{}; };
struct PxCut { uint x = 0, y = 0; int from = 0, to = 0; int state = 0; int done = -1, back = -1; TrackBits tracks{}; RailType type{}; Owner owner{}; std::string why; };
static void PxArrivals()
{
	static const char *const file = std::getenv("PX_ARRIVALS");
	if (file == nullptr || _game_mode != GameMode::Normal || HasModalProgress()) return;
	static std::map<VehicleID, PxTrain> trains; static std::map<TileIndex, uint32_t> passed; static std::vector<PxCut> cuts; static std::set<std::string> news;
	static int first = -1, last_day = -1; static uint64_t ticks = 0; static auto begun = std::chrono::steady_clock::now(); static int64_t money = 0;
	static uint32_t most_queue = 0; static std::string queue_at;
	const int today = EconTime::CurDate().base();
	const auto total = [] { int64_t m = 0; for (const Company *c : Company::Iterate()) m += static_cast<int64_t>(c->money) - static_cast<int64_t>(c->current_loan); return m; };
	if (first < 0) {
		first = last_day = today; _pause_mode = {}; money = total();
		if (const char *c = std::getenv("PX_SET"); c != nullptr) { std::string all = c; size_t i = 0; while (i < all.size()) { size_t e = all.find(';', i); if (e == std::string::npos) e = all.size(); const std::string one = all.substr(i, e - i); const size_t q = one.find('='); IConsoleSetSetting(one.substr(0, q), one.substr(q + 1)); i = e + 1; } }
		if (const char *c = std::getenv("PX_CUT"); c != nullptr) { std::stringstream in(c); std::string one; while (std::getline(in, one, ';')) { std::stringstream f(one); PxCut k; char comma; f >> k.x >> comma >> k.y >> comma >> k.from >> comma >> k.to; cuts.push_back(k); } }
		fprintf(stderr, "PX_ARRIVALS begins, switch %d\n", _settings_game.pf.wait_in_station_without_way);
	}
	ticks++; const int day = today - first; static const int days = [] { int n = 0; for (const char *c = std::getenv("PX_DAYS"); c != nullptr && *c != 0; c++) n = n * 10 + *c - '0'; return n; }();
	for (PxCut &k : cuts) {
		const TileIndex tile = TileXY(k.x, k.y);
		if (k.state == 0 && day >= k.from) {
			if (!IsPlainRailTile(tile)) { k.why = "no plain track"; k.state = 9; continue; }
			k.tracks = GetTrackBits(tile); k.type = GetRailType(tile); k.owner = GetTileOwner(tile);
			AutoRestoreBackup company(_current_company, k.owner); bool all = true;
			for (Track t : SetTrackBitIterator(k.tracks)) all &= Command<Commands::RemoveRail>::Do(DoCommandFlag::Auto, tile, t).Succeeded();
			if (!all) continue; // A train stands there.
			for (Track t : SetTrackBitIterator(k.tracks)) Command<Commands::RemoveRail>::Do(DoCommandFlags{DoCommandFlag::Execute, DoCommandFlag::Auto}, tile, t);
			k.state = 1; k.done = day;
		} else if (k.state == 1 && k.to > 0 && day >= k.to) {
			AutoRestoreBackup company(_current_company, k.owner); bool all = true;
			for (Track t : SetTrackBitIterator(k.tracks)) { auto r = Command<Commands::BuildRail>::Do(DoCommandFlags{DoCommandFlag::Execute, DoCommandFlag::Auto}, tile, k.type, t, BuildRailTrackFlags{}); if (r.Failed()) { all = false; k.why = GetString(r.GetErrorMessage()); } }
			if (all) { k.state = 2; k.back = day; }
		}
	}
	static const uint32_t limit = [] { uint32_t n = 0; for (const char *c = std::getenv("PX_LIMIT"); c != nullptr && *c != 0; c++) n = n * 10 + *c - '0'; return n; }();
	static std::vector<std::pair<int, std::string>> todo = [] { std::vector<std::pair<int, std::string>> r; const char *c = std::getenv("PX_DO"); if (c == nullptr) return r; std::stringstream in(c); std::string one; while (std::getline(in, one, ';')) { std::stringstream f(one); int d; char colon; std::string w; f >> d >> colon >> w; r.emplace_back(d, w); } return r; }();
	for (auto &[at, what] : todo) {
		if (day < at || what.empty()) continue;
		const DoCommandFlags now{DoCommandFlag::Execute};
		if (what.starts_with("gone-")) {
			int n = 0; for (size_t i = 5; i < what.size(); i++) n = n * 10 + what[i] - '0';
			const StationID id{static_cast<uint16_t>(n)}; int gone = 0, left = 0;
			for (TileIndex tile{}; tile < Map::Size(); ++tile) {
				if (!IsTileType(tile, TileType::Station) || GetStationIndex(tile) != id || !IsRailStationTile(tile)) continue;
				AutoRestoreBackup company(_current_company, GetTileOwner(tile));
				if (Command<Commands::RemoveFromRailStation>::Do(now, tile, tile, false).Succeeded()) gone++; else left++;
			}
			if (left == 0) { fprintf(stderr, "day %d: %s, the last %d squares\n", day, what.c_str(), gone); what.clear(); }
			continue;
		}
		int n = 0;
		for (Train *v : Train::Iterate()) {
			if (!v->IsPrimaryVehicle() || v->IsVirtual()) continue;
			const bool held = v->flags.Test(VehicleRailFlag::WaitsForWay) && v->current_order.IsType(OT_LEAVESTATION);
			AutoRestoreBackup company(_current_company, v->owner);
			if (what == "signs") n += held;
			if (what == "noorders" && held) { n++; fprintf(stderr, "train %u has no orders now\n", v->unitnumber); while (v->GetNumOrders() > 0 && CmdDeleteOrder(now, OrderTargetType::Vehicle, v->index.base(), 0).Succeeded()) {} }
			if (what == "jump" && v->orders != nullptr && v->FirstShared() == v) { Order o; o.MakeConditional(0); n += CmdInsertOrder(now, InsertOrderCmdData(v->index, v->GetNumOrders(), o)).Succeeded(); }
		}
		fprintf(stderr, "day %d: %s %d\n", day, what.c_str(), n); what.clear();
	}
	for (const Train *v : Train::Iterate()) {
		if (!v->IsPrimaryVehicle() || v->IsVirtual()) continue;
		PxTrain &t = trains[v->index];
		const bool loading = v->current_order.IsType(OT_LOADING);
		if (loading && (!t.loading || v->last_station_visited != t.at)) { t.arrivals++; if (day < days / 2) t.early++; t.at = v->last_station_visited; }
		t.loading = loading;
		if (v->tile != t.tile) { t.tile = v->tile; if (IsPlainRailTile(v->tile) && !HasSignals(v->tile)) passed[v->tile]++; }
		if (v->IsInDepot() || v->vehstatus.Test(VehState::Stopped)) { t.still_now = t.noway_now = 0; continue; }
		if (v->flags.Test(VehicleRailFlag::WaitsForWay) && v->current_order.IsType(OT_LEAVESTATION)) { t.noway++; t.noway_most = std::max(t.noway_most, ++t.noway_now); if (limit != 0 && t.noway_now > limit * 74) { const_cast<Train *>(v)->force_proceed = TFP_STUCK; t.noway_now = 0; } } else t.noway_now = 0;
		if (v->flags.Test(VehicleRailFlag::Stuck)) t.stuck++;
		if (v->vehicle_flags.Test(VehicleFlag::PathfinderLost)) t.lost++;
		if (v->cur_speed == 0 && !loading) { t.still++; t.still_most = std::max(t.still_most, ++t.still_now); } else t.still_now = 0;
	}
	if (today != last_day) {
		last_day = today; std::map<StationID, uint32_t> held, behind;
		for (const Train *v : Train::Iterate()) {
			if (!v->IsPrimaryVehicle() || v->IsVirtual()) continue;
			if (v->flags.Test(VehicleRailFlag::WaitsForWay) && v->current_order.IsType(OT_LEAVESTATION)) held[v->last_station_visited]++;
			else if (v->cur_speed == 0 && v->current_order.IsType(OT_GOTO_STATION) && v->flags.Test(VehicleRailFlag::Stuck)) behind[v->current_order.GetDestination().ToStationID()]++;
		}
		for (const auto &[st, n] : held) if (const auto it = behind.find(st); it != behind.end() && it->second > most_queue) { most_queue = it->second; queue_at = fmt::format("{} on day {}: {} trains held there, {} waiting to come in", Station::IsValidID(st) ? GetString(STR_STATION_NAME, st) : "?", day, n, it->second); }
	}
	if (day < days) return;
	const auto seconds = std::chrono::duration<double>(std::chrono::steady_clock::now() - begun).count();
	std::string out = fmt::format("{{\"switch\":{},\"days\":{},\"ticks\":{},\"seconds\":{:.1f},\"gain\":{},\"queue\":{},\"queue_at\":\"{}\",\"cuts\":[", _settings_game.pf.wait_in_station_without_way ? 1 : 0, day, ticks, seconds, total() - money, most_queue, queue_at); bool comma = false;
	for (const PxCut &k : cuts) { out += fmt::format("{}[{},{},{},{},\"{}\"]", comma ? "," : "", k.x, k.y, k.done, k.back, k.why); comma = true; }
	std::vector<std::pair<uint32_t, TileIndex>> busy; for (const auto &[tile, n] : passed) busy.emplace_back(n, tile); std::ranges::sort(busy, std::greater{}); out += "],\"busy\":["; comma = false;
	for (size_t i = 0; i < busy.size() && i < 400; i += i < 20 ? 1 : 20) { const TileIndex b = busy[i].second; out += fmt::format("{}[{},{},{},{}]", comma ? "," : "", TileX(b), TileY(b), busy[i].first, GetTileOwner(b).base()); comma = true; }
	out += "],\"trains\":{"; comma = false;
	for (const auto &[id, t] : trains) {
		const Train *v = Train::GetIfValid(id); uint conditional = 0, depot = 0, n = 0, timetabled = 0;
		if (v != nullptr && v->orders != nullptr) for (const Order *o : v->Orders()) { n++; conditional += o->IsType(OT_CONDITIONAL); depot += o->IsType(OT_GOTO_DEPOT); timetabled += o->IsWaitTimetabled(); }
		out += fmt::format("{}\"{}\":{{\"n\":{},\"owner\":{},\"there\":{},\"arrivals\":{},\"early\":{},\"noway\":{},\"noway_most\":{},\"stuck\":{},\"lost\":{},\"still\":{},\"still_most\":{},\"type\":{},\"to\":{},\"last\":{},\"speed\":{},\"waits\":{},\"x\":{},\"y\":{},\"orders\":{},\"conditional\":{},\"depots\":{},\"timetabled\":{}}}", comma ? "," : "", id, v == nullptr ? 0 : v->unitnumber, v == nullptr ? -1 : v->owner.base(), v != nullptr ? 1 : 0, t.arrivals, t.early, t.noway, t.noway_most, t.stuck, t.lost, t.still, t.still_most, v == nullptr ? -1 : static_cast<int>(v->current_order.GetType()), v == nullptr ? 0 : v->current_order.GetDestination().base(), v == nullptr ? 0 : v->last_station_visited.base(), v == nullptr ? 0 : v->cur_speed, v != nullptr && v->flags.Test(VehicleRailFlag::WaitsForWay) && v->current_order.IsType(OT_LEAVESTATION) ? 1 : 0, v == nullptr ? 0 : TileX(v->tile), v == nullptr ? 0 : TileY(v->tile), n, conditional, depot, timetabled); comma = true;
	}
	out += "}}\n"; if (FILE *f = fopen(file, "w"); f != nullptr) { fputs(out.c_str(), f); fclose(f); }
	if (const char *name = std::getenv("PX_SAVE"); name != nullptr) SaveOrLoad(name, SaveLoadOperation::Save, DetailedFileType::GameFile, Subdirectory::Save, false);
	fprintf(stderr, "PX_ARRIVALS done\n"); std::_Exit(0);
}
/* PX_ARRIVALS end */
'''
A = "void StateGameLoop()\n{\n"; CALL = "	PxArrivals(); // PX_ARRIVALS\n"
if undo: s = s.replace(CODE, "").replace(CALL, "")
else:
    assert s.count(A) == 1, "openttd.cpp has changed"
    i = s.index(A); j = s.rfind("\n\n", 0, i) + 1; s = s[:j] + CODE + s[j:].replace(A, A + CALL, 1)
open(p, "w", encoding="utf-8").write(s); print("undone" if undo else "done")

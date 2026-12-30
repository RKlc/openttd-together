#!/usr/bin/env python3
"""For tests only, never in a program that is handed out. Usage: <this> <source folder> [undo]

Watches how the trains and road vehicles of a saved game follow their orders, and says which of them stand still, wander or never come to an order.
  PX_WATCH=<steps>             after so many steps of the game the summary is written, and the program ends. With PX_WATCH_FROM=<steps> it begins later, for a playback for example
  PX_WATCH_UNTIL=<step>        while a recording is played back: ends at this step of its steps.log
  PX_WATCH_STILL=<steps>       to stand so long counts as standing still, when it is neither loading nor in a depot nor stopped by the player: 1500 without it
  PX_WATCH_ONE=<n>[,<n>...]    everything that happens to these vehicles, by the number that commands and saved games know them by, is written as well
  PX_WATCH_PATH=<n>[,<n>...]   and every tile on which they are
  Every trip, from one order to the next, is a line in trips.csv: step, kind, number for commands, number, company, place in the list, what, goal, goal before, steps, tiles, and of these steps lost, loading, held by the
  timetable, waiting for a free way, in a depot, stopped by the player, standing, broken down; the lateness and the flags at its end
  PX_WATCH_DO='<step>:<command>;<step>:<command>'   commands of the console at these steps. While a recording is played back, the steps are those of its steps.log
Console commands: roads-below <x1> <y1> <x2> <y2>   every piece of road below the ground there;   watch-orders <n>   the orders of a vehicle and what it does
  watch-depots                 every depot: number, place, owner, below the ground or not
  watch-order <n> <place> depot <d> <always|needed|stop>    the vehicle gets an order to this depot at this place of its list;  <n> <place> nearest <always|needed>  to the nearest one;  <n> <place> station <s>;  <n> <place> remove
  watch-timetable <n|all> <automatic|by-hand|separation|no-separation|clear>    the switches of its timetable, for all that share its orders; "clear", with "all" only, takes the times out of all orders
  watch-timetable follow <automatic|by-hand|separation|no-separation> [own]  as if every player had changed the setting for new vehicles and said yes to the question that comes then; own: also to the second one, about times without an automatic timetable
  watch-start <n>              starts a vehicle that the player has stopped, or stops one that drives
  watch-give-depots <needed|always> <nearest|fixed> [road|train]       every list of orders with two stations or more gets a depot before each station
  watch-companies              the companies' settings for new vehicles, and the orders of every vehicle with their times
Every line begins with WATCH."""
import sys
undo = "undo" in sys.argv; root = sys.argv[1]
def sub(path, a, b):
    p = root + "/" + path; s = open(p, encoding="utf-8").read()
    if undo: a, b = b, a
    assert s.count(a) == 1, (path, s.count(a), a[:70]); open(p, "w", encoding="utf-8").write(s.replace(a, b))
sub("src/openttd.cpp", '''/**
 * State controlling game loop.
''', '''#include "train.h"
#include "roadveh.h"
#include "order_base.h"
#include "depot_base.h"
#include "station_base.h"
#include "underground_road.h"
#include "underground_rail.h"
#include "console_func.h"
#include "road_func.h"
#include <algorithm>
#include <sstream>
struct TestWatched {
	bool begun = false;
	uint now_lost = 0, now_loading = 0, now_held = 0, now_stuck = 0, now_depot = 0, now_stopped = 0, now_still = 0, now_broken = 0; int before = -1; // Steps since the present order began: lost, loading, held by the timetable, waiting for a free way, in a depot, stopped by the player, standing, broken down. And the goal before this one.
	uint64_t held = 0, held_in_one = 0, held_longest = 0, standing_time = 0, driving_time = 0; int early = 0; // Steps in stations after all is loaded, only because of the timetable; the longest of them; the earliest it ever was.
	uint cargo = 0, turns = 0; bool turning = false, told_waiting = false; uint64_t loaded = 0, longest_wait = 0; std::string wait_where; // What it carries, since when nothing was loaded or unloaded in this station, and the longest of these times.
	int order = -1, x = 0, y = 0, z = 0;
	uint8_t kind = 0xFF;
	TileIndex tile{};
	uint64_t since = 0, moved = 0, lost = 0, way = 0;   // The step at which the present order began, and the last one with a movement; steps on which it did not find its way; tiles since the order began.
	bool told = false;
	std::map<int, std::pair<uint, uint64_t>> orders;    // How often each was finished, and the longest time it took.
	std::map<int, uint64_t> tiles;                      // The most tiles that were driven for it.
	uint64_t longest = 0; std::string where;            // The longest time that it stood still.
	uint stood = 0, depots = 0, reversed = 0;
};
std::string TestWatchPlace(const Vehicle *v)
{
	const Vehicle *f = v->GetMovingFront();
	std::string s = fmt::format("{}x{}", TileX(f->tile), TileY(f->tile));
	if (v->type == VehicleType::Road && RoadVehicle::From(v)->buried_level != INT16_MIN) s += fmt::format(" below {}", RoadVehicle::From(v)->buried_level);
	if (v->type == VehicleType::Train && IsTrainInUndergroundLayer(Train::From(f))) s += " below";
	if (IsTileType(f->tile, TileType::Station)) s += fmt::format(" station {}", GetStationIndex(f->tile).base());
	return s;
}
std::string TestWatchState(const Vehicle *v)
{
	std::string s = fmt::format("order {} of {}: kind {} to {}, goal {}x{}, speed {}, ", v->cur_real_order_index, v->GetNumOrders(), to_underlying(v->current_order.GetType()), v->current_order.GetDestination().base(),
			v->dest_tile == INVALID_TILE ? 0 : TileX(v->dest_tile), v->dest_tile == INVALID_TILE ? 0 : TileY(v->dest_tile), v->cur_speed);
	if (v->current_order.IsType(OT_GOTO_DEPOT)) s += fmt::format("type {} action {}, ", v->current_order.GetDepotOrderType().base(), to_underlying(v->current_order.GetDepotActionType()));
	if (v->vehstatus.Test(VehState::Stopped)) s += "stopped, ";
	if (v->breakdown_ctr != 0) s += "broken down, ";
	if (v->vehicle_flags.Test(VehicleFlag::PathfinderLost)) s += "lost, ";
	if (v->type == VehicleType::Road) {
		const RoadVehicle *r = RoadVehicle::From(v);
		s += fmt::format("state {:#x} frame {} blocked {} reverse {} overtaking {}", r->state, r->frame, r->blocked_ctr, r->reverse_ctr, r->overtaking);
	} else {
		const Train *t = Train::From(v);
		s += fmt::format("track {:#x} flags {:#x} wait {} force {}", to_underlying(t->GetMovingFront()->track), t->flags.base(), t->wait_counter, to_underlying(t->force_proceed));
	}
	return s;
}
static void TestWatchVehicles()
{
	const auto number = [](const char *name, uint64_t without) { const char *c = std::getenv(name); if (c == nullptr) return without; uint64_t n = 0; for (; *c >= '0' && *c <= '9'; c++) n = n * 10 + *c - '0'; return n; };
	const auto list = [](const char *name) { std::set<uint> l; const char *c = std::getenv(name); uint n = 0; bool any = false; for (; c != nullptr; c++) { if (*c >= '0' && *c <= '9') { n = n * 10 + *c - '0'; any = true; } else { if (any) l.insert(n); n = 0; any = false; if (*c == 0) break; } } return l; };
	static const uint64_t end = number("PX_WATCH", 0), from = number("PX_WATCH_FROM", 0), still = number("PX_WATCH_STILL", 1500);
	static const std::set<uint> ones = list("PX_WATCH_ONE"), paths = list("PX_WATCH_PATH");
	static uint64_t step = 0;
	static std::map<uint, TestWatched> all;
	extern uint64_t _recording_step;
	static std::vector<std::pair<uint64_t, std::string>> later = [] {
		std::vector<std::pair<uint64_t, std::string>> l; const char *c = std::getenv("PX_WATCH_DO"); std::string all_of_it = c == nullptr ? "" : c, one;
		std::istringstream in(all_of_it); while (std::getline(in, one, ';')) { uint64_t n = 0; size_t i = 0; for (; i < one.size() && one[i] >= '0' && one[i] <= '9'; i++) n = n * 10 + one[i] - '0'; l.emplace_back(n, one.substr(std::min(i + 1, one.size()))); }
		return l;
	}();
	if (_game_mode != GameMode::Normal) return;
	const uint64_t now = std::max(_recording_step, step + 1);
	for (auto &[when, what] : later) if (when != 0 && now >= when) { when = 0; Debug(misc, 0, "WATCH {} {}", now, what); IConsoleCmdExec(what); }
	if (end == 0) return;
	if (++step <= from) return;
	for (const Vehicle *v : Vehicle::Iterate()) {
		if ((v->type != VehicleType::Train && v->type != VehicleType::Road) || !v->IsPrimaryVehicle() || v->owner >= MAX_COMPANIES || (v->type == VehicleType::Train && Train::From(v)->IsVirtual())) continue;
		const uint id = v->index.base();
		TestWatched &w = all[id];
		const Vehicle *f = v->GetMovingFront();
		const bool one = ones.contains(id);
		if (!w.begun) {
			w.begun = true; w.order = v->cur_real_order_index; w.since = w.moved = step; w.x = f->x_pos; w.y = f->y_pos; w.z = f->z_pos; w.tile = f->tile; w.kind = to_underlying(v->current_order.GetType());
		}
		const uint8_t kind = to_underlying(v->current_order.GetType());
		if (one && (kind != w.kind || v->cur_real_order_index != w.order)) Debug(misc, 0, "WATCH {} vehicle {} number {} at {}: {}", now, id, v->unitnumber, TestWatchPlace(v), TestWatchState(v));
		if (kind != w.kind && kind == OT_GOTO_DEPOT) w.depots++;
		if (f->tile != w.tile) {
			w.way++;
			if (paths.contains(id)) Debug(misc, 0, "WATCH {} vehicle {} on {}", now, id, TestWatchPlace(v));
			w.tile = f->tile;
		}
		if (v->vehicle_flags.Test(VehicleFlag::PathfinderLost)) w.now_lost++;
		if (v->current_order.IsType(OT_LOADING)) { w.now_loading++; if (v->vehicle_flags.Test(VehicleFlag::LoadingFinished)) w.now_held++; }
		if (v->type == VehicleType::Train && Train::From(v)->flags.Test(VehicleRailFlag::Stuck)) w.now_stuck++;
		if (v->vehstatus.Test(VehState::Stopped)) w.now_stopped++; else if (v->IsInDepot()) w.now_depot++; else if (v->breakdown_ctr == 1) w.now_broken++; else if (v->cur_speed == 0) w.now_still++;
		if (v->cur_real_order_index != w.order) {
			static FILE *trips = fopen("trips.csv", "w");
			const Order *d = v->GetOrder(w.order);
			const int goal = d == nullptr ? -1 : d->GetDestination().base();
			if (trips != nullptr) fmt::print(trips, "{},{},{},{},{},{},{},{},{},{},{},{},{},{},{},{},{},{},{},{},{}\\n", now, v->type == VehicleType::Train ? "train" : "road", id, v->unitnumber, v->owner, w.order, d == nullptr ? "gone" : d->IsType(OT_GOTO_DEPOT) ? (d->GetDepotOrderType().Test(OrderDepotTypeFlag::Service) ? "needed" : "depot") : d->IsType(OT_GOTO_STATION) ? "station" : "other",
					goal, w.before, step - w.since, w.way, w.now_lost, w.now_loading, w.now_held, w.now_stuck, w.now_depot, w.now_stopped, w.now_still, w.now_broken, v->lateness_counter, v->vehicle_flags.base());
			w.before = goal; w.now_lost = w.now_loading = w.now_held = w.now_stuck = w.now_depot = w.now_stopped = w.now_still = w.now_broken = 0;
			auto &o = w.orders[w.order]; o.first++; o.second = std::max(o.second, step - w.since); w.tiles[w.order] = std::max(w.tiles[w.order], w.way);
			w.order = v->cur_real_order_index; w.since = step; w.way = 0;
		}
		w.kind = kind;
		if (v->vehicle_flags.Test(VehicleFlag::PathfinderLost)) w.lost++;
		if (v->type == VehicleType::Road) {
			const bool turning = RoadVehicle::From(v)->state <= RVSB_TRACKDIR_MASK && IsReversingRoadTrackdir(static_cast<Trackdir>(RoadVehicle::From(v)->state));
			if (turning && !w.turning) w.turns++;
			w.turning = turning;
		}
		if (v->current_order.IsType(OT_LOADING)) {
			w.standing_time++;
			if (v->vehicle_flags.Test(VehicleFlag::LoadingFinished) && !v->vehstatus.Test(VehState::Stopped)) { w.held++; w.held_longest = std::max(w.held_longest, ++w.held_in_one); w.early = std::min(w.early, v->lateness_counter); }
		} else {
			w.held_in_one = 0;
			if (!v->IsInDepot()) w.driving_time++;
		}
		if (v->current_order.IsAnyLoadingType()) {
			uint cargo = 0, room = 0;
			for (const Vehicle *u = v->First(); u != nullptr; u = u->Next()) { cargo += u->cargo.StoredCount(); room += u->cargo_cap; }
			if (cargo != w.cargo || kind != OT_LOADING || w.loaded == 0) { w.cargo = cargo; w.loaded = step; w.told_waiting = false; }
			if (step - w.loaded > w.longest_wait) { w.longest_wait = step - w.loaded; w.wait_where = TestWatchPlace(v); }
			if (step - w.loaded == still && !w.told_waiting) {
				w.told_waiting = true;
				Debug(misc, 0, "WATCH {} {} {} number {} of company {} waits at {}: carries {} of {}, loads {} unloads {}, flags {:#x}, late {}, order time {}, waits {} by timetable, load ticks {}: {}", now, v->type == VehicleType::Train ? "train" : "road vehicle", id, v->unitnumber, v->owner, TestWatchPlace(v), cargo, room,
						to_underlying(v->current_order.GetLoadType()), to_underlying(v->current_order.GetUnloadType()), v->vehicle_flags.base(), v->lateness_counter, v->current_order_time, v->current_order.GetWaitTime(), v->load_unload_ticks, TestWatchState(v));
			}
		} else {
			w.loaded = 0;
		}
		const bool rests = v->current_order.IsAnyLoadingType() || v->current_order.IsType(OT_WAITING) || v->IsInDepot() || v->vehstatus.Any({VehState::Stopped, VehState::Crashed});
		if (rests || f->x_pos != w.x || f->y_pos != w.y || f->z_pos != w.z) {
			if (w.told) Debug(misc, 0, "WATCH {} vehicle {} number {} goes on after {} steps: {}", now, id, v->unitnumber, step - w.moved, TestWatchState(v));
			w.told = false; w.moved = step; w.x = f->x_pos; w.y = f->y_pos; w.z = f->z_pos;
		} else {
			if (step - w.moved > w.longest) { w.longest = step - w.moved; w.where = TestWatchPlace(v); }
			if (step - w.moved == still) { w.told = true; w.stood++; Debug(misc, 0, "WATCH {} {} {} number {} of company {} stands still at {}: {}", now, v->type == VehicleType::Train ? "train" : "road vehicle", id, v->unitnumber, v->owner, TestWatchPlace(v), TestWatchState(v)); }
		}
	}
	static const uint64_t until = number("PX_WATCH_UNTIL", 0);
	if (step < from + end && (until == 0 || _recording_step < until)) return;
	for (auto &[id, w] : all) {
		const Vehicle *v = Vehicle::GetIfValid(VehicleID{id});
		if (v == nullptr || !v->IsPrimaryVehicle()) continue;
		std::string s;
		uint least = UINT_MAX, most = 0;
		for (uint i = 0; i < v->GetNumOrders(); i++) {
			const Order *o = v->GetOrder(i); const auto &d = w.orders[i];
			if (!o->IsType(OT_IMPLICIT)) { least = std::min(least, d.first); most = std::max(most, d.first); }
			s += fmt::format(" | {}{} {}{}: {}x, {} steps, {} tiles", i, i == v->cur_real_order_index ? "*" : "", o->IsType(OT_GOTO_DEPOT) ? (o->GetDepotOrderType().Test(OrderDepotTypeFlag::Service) ? "depot if needed " : "depot ") : o->IsType(OT_GOTO_STATION) ? "station " : o->IsType(OT_IMPLICIT) ? "(on the way) " : "kind ",
					o->IsType(OT_GOTO_DEPOT) || o->IsType(OT_GOTO_STATION) || o->IsType(OT_IMPLICIT) ? o->GetDestination().base() : to_underlying(o->GetType()), d.first, d.second, w.tiles[i]);
		}
		Debug(misc, 0, "WATCH END {} {} number {} company {} {}: stood {}x, at most {} steps{}{}; waited at most {} steps{}{}; drove {} steps, in stations {}, of these {} with all loaded, at most {} at once, early {} and now {}, {} with these orders{}{}; turned {}x; {} steps lost; {} times to a depot; rounds {} to {}; now for {} steps and {} tiles with order {}: {} at {}{}", v->type == VehicleType::Train ? "train" : "road", id, v->unitnumber, v->owner, v->HasDepotOrder() ? "DEPOT" : "plain",
				w.stood, w.longest, w.where.empty() ? "" : " at ", w.where, w.longest_wait, w.wait_where.empty() ? "" : " at ", w.wait_where, w.driving_time, w.standing_time, w.held, w.held_longest, w.early, v->lateness_counter, v->orders == nullptr ? 1 : v->orders->GetNumVehicles(),
				v->vehicle_flags.Test(VehicleFlag::AutomateTimetable) ? ", automatic timetable" : "", v->vehicle_flags.Test(VehicleFlag::TimetableSeparation) ? ", separation" : "", w.turns, w.lost, w.depots, least == UINT_MAX ? 0 : least, most, step - w.since, w.way, v->cur_real_order_index, TestWatchState(v), TestWatchPlace(v), s);
	}
	Debug(misc, 0, "WATCH END of {} steps", step - from);
	_exit(0);
}

/**
 * State controlling game loop.
''')
sub("src/game_recording.cpp", "static uint64_t _recording_step = 0;", "uint64_t _recording_step = 0;")
sub("src/console_cmds.cpp", '''static bool ConZoomToLevel(std::span<std::string_view> argv)
{
''', '''#include "underground_road.h"
#include "roadstop_base.h"
#include "depot_base.h"
#include "depot_map.h"
#include "road_map.h"
#include "rail_map.h"
#include "order_cmd.h"
#include "timetable_cmd.h"
#include "vehicle_cmd.h"
#include "buried_rail_depot.h"
#include "underground_rail.h"
static bool ConTestRoadsBelow(std::span<std::string_view> argv)
{
	int n[4] = {};
	for (size_t i = 0; i < 4 && i + 1 < argv.size(); i++) for (char c : argv[i + 1]) if (c >= '0' && c <= '9') n[i] = n[i] * 10 + c - '0';
	for (const auto &[key, road] : _buried_roads) {
		const int x = TileX(road.tile), y = TileY(road.tile);
		if (x < n[0] || y < n[1] || x > n[2] || y > n[3]) continue;
		Debug(misc, 0, "WATCH road {}x{} level {} bits {:#x} owner {} type {} uphill {} station {} stop {} kind {} for {} spec {} axis {} bay {} mouth {} oneway {} depot {} facing {}; the ground is at {}", x, y, road.level, road.bits, road.owner, road.roadtype, to_underlying(road.uphill), road.facility, road.stop, road.stop_kind, road.stop_type,
				road.stop_specindex, road.stop_axis, to_underlying(road.bay_dir), road.portal_mouth, road.one_way.base(), road.depot, to_underlying(road.depot_facing), GetTileZ(road.tile));
	}
	return true;
}
static bool ConTestWatchOrders(std::span<std::string_view> argv)
{
	uint id = 0;
	if (argv.size() > 1) for (char c : argv[1]) if (c >= '0' && c <= '9') id = id * 10 + c - '0';
	const Vehicle *v = Vehicle::GetIfValid(VehicleID{static_cast<uint32_t>(id)});
	if (v == nullptr) return true;
	extern std::string TestWatchPlace(const Vehicle *v);
	extern std::string TestWatchState(const Vehicle *v);
	Debug(misc, 0, "WATCH vehicle {} number {} at {}: {}; last station {}, serviced {}, needs a service {}, flags {:#x}", id, v->unitnumber, TestWatchPlace(v), TestWatchState(v), v->last_station_visited.base(), v->date_of_last_service.base(), v->NeedsServicing(), v->vehicle_flags.base());
	for (uint i = 0; i < v->GetNumOrders(); i++) { const Order *o = v->GetOrder(i); Debug(misc, 0, "WATCH    order {}: kind {} to {}, depot type {} action {}, load {} unload {} nonstop {}, wait {} travel {}", i, to_underlying(o->GetType()), o->GetDestination().base(), o->IsType(OT_GOTO_DEPOT) ? o->GetDepotOrderType().base() : 0,
				o->IsType(OT_GOTO_DEPOT) ? to_underlying(o->GetDepotActionType()) : 0, o->IsType(OT_GOTO_STATION) ? to_underlying(o->GetLoadType()) : 0, o->IsType(OT_GOTO_STATION) ? to_underlying(o->GetUnloadType()) : 0, to_underlying(o->GetNonStopType()), o->GetWaitTime(), o->GetTravelTime()); }
	return true;
}
static bool ConTestWatchDepots(std::span<std::string_view>)
{
	for (const Depot *d : Depot::Iterate()) {
		const bool below = d->IsBuried();
		std::string door = "";
		if (below) {
			if (const auto it = _buried_roads.find({d->buried_level, d->xy}); it != _buried_roads.end() && it->second.IsDepot() && it->second.depot == d->index.base()) {
				const DiagDirection dir = it->second.depot_facing; const TileIndex front = TileAddByDiagDir(d->xy, dir);
				const auto at = _buried_roads.find({d->buried_level, front});
				door = fmt::format(" road, door to {} at {}x{}: {}", to_underlying(dir), TileX(front), TileY(front), at == _buried_roads.end() ? "nothing below there" : (at->second.bits & DiagDirToRoadBits(ReverseDiagDir(dir)).base()) != 0 ? "joined" : "NOT JOINED");
			}
		} else if (IsRoadDepotTile(d->xy)) {
			const DiagDirection dir = GetRoadDepotDirection(d->xy); const TileIndex front = TileAddByDiagDir(d->xy, dir);
			const RoadType own = HasTileRoadType(d->xy, RoadTramType::Road) ? GetRoadTypeRoad(d->xy) : GetRoadTypeTram(d->xy);
			const RoadTramType rtt = HasTileRoadType(d->xy, RoadTramType::Road) ? RoadTramType::Road : RoadTramType::Tram;
			door = fmt::format(" road type {}{}, door to {} at {}x{}: ", to_underlying(own), rtt == RoadTramType::Tram ? " (tram)" : "", to_underlying(dir), TileX(front), TileY(front));
			if (!IsNormalRoadTile(front)) door += IsTileType(front, TileType::Road) ? "a crossing or a depot" : fmt::format("no road, kind {}", to_underlying(GetTileType(front)));
			else door += fmt::format("{}, bits {}, its road type {}, owner {}, town {}", GetRoadBits(front, rtt).Any(DiagDirToRoadBits(ReverseDiagDir(dir))) ? "joined" : "NOT JOINED", GetRoadBits(front, rtt).base(), to_underlying(rtt == RoadTramType::Road ? GetRoadTypeRoad(front) : GetRoadTypeTram(front)), GetRoadOwner(front, rtt).base(), GetTownIndex(front).base());
		} else if (IsRailDepotTile(d->xy)) {
			const DiagDirection dir = GetRailDepotDirection(d->xy); const TileIndex front = TileAddByDiagDir(d->xy, dir);
			door = fmt::format(" door to {} at {}x{}: {}", to_underlying(dir), TileX(front), TileY(front), !IsPlainRailTile(front) ? fmt::format("no plain track, kind {}", to_underlying(GetTileType(front))) : TrackBits(GetTrackBits(front) & DiagdirReachesTracks(dir)) != TRACK_BIT_NONE ? "joined" : "NOT JOINED");
		}
		Debug(misc, 0, "WATCH depot {} at {}x{}{} owner {} kind {}{}{}", d->index.base(), TileX(d->xy), TileY(d->xy), below ? fmt::format(" below {}", d->buried_level) : "", below ? 255 : GetTileOwner(d->xy).base(), below ? "below" : IsRoadDepotTile(d->xy) ? "road" : IsRailDepotTile(d->xy) ? "rail" : "ship", d->is_external_connection ? ", the edge of the map" : "", door);
	}
	return true;
}
static bool ConTestWatchOrder(std::span<std::string_view> argv)
{
	const auto number = [](std::string_view t) { uint n = 0; for (char c : t) if (c >= '0' && c <= '9') n = n * 10 + c - '0'; return n; };
	if (argv.size() < 4) return true;
	const Vehicle *v = Vehicle::GetIfValid(VehicleID{number(argv[1])});
	if (v == nullptr) return true;
	AutoRestoreBackup company(_current_company, v->owner);
	const VehicleOrderID place = static_cast<VehicleOrderID>(number(argv[2]));
	const std::string_view what = argv[3], how = argv.size() > 5 ? argv[5] : argv.size() > 4 ? argv[4] : std::string_view{};
	CommandCost done;
	if (what == "remove") {
		done = Command<Commands::DeleteOrder>::Do(DoCommandFlag::Execute, OrderTargetType::Vehicle, v->index.base(), place);
	} else {
		Order o;
		if (what == "station") {
			o.MakeGoToStation(StationID{static_cast<uint16_t>(number(argv[4]))});
			o.SetNonStopType(ONSF_NO_STOP_AT_INTERMEDIATE_STATIONS);
		} else {
			OrderDepotTypeFlags type{OrderDepotTypeFlag::PartOfOrders};
			if (how == "needed") type.Set(OrderDepotTypeFlag::Service);
			o.MakeGoToDepot(what == "nearest" ? DepotID::Invalid() : DepotID{static_cast<uint16_t>(number(argv[4]))}, type, ONSF_NO_STOP_AT_INTERMEDIATE_STATIONS, what == "nearest" ? ODATFB_NEAREST_DEPOT : how == "stop" ? ODATFB_HALT : ODATF_SERVICE_ONLY);
		}
		done = CmdInsertOrder(DoCommandFlag::Execute, InsertOrderCmdData(v->index, place, o));
	}
	Debug(misc, 0, "WATCH vehicle {} place {} {} {}: {}", v->index.base(), place, what, argv.size() > 4 ? argv[4] : std::string_view{}, done.Succeeded() ? "done" : "refused");
	return true;
}

/** Every list of orders with at least two stations gets an order to a depot before each of them: to the nearest one, or to the one that lies nearest to that station. */
static bool ConTestWatchGiveDepots(std::span<std::string_view> argv)
{
	if (argv.size() < 3) return true;
	const bool needed = argv[1] == "needed", nearest = argv[2] == "nearest"; uint lists = 0, orders = 0, refused = 0;
	const std::string_view only = argv.size() > 3 ? argv[3] : std::string_view{};
	for (Vehicle *v : Vehicle::Iterate()) {
		if (!v->IsPrimaryVehicle() || v->FirstShared() != v || (v->type != VehicleType::Train && v->type != VehicleType::Road)) continue;
		if ((only == "road" && v->type != VehicleType::Road) || (only == "train" && v->type != VehicleType::Train)) continue;
		uint stations = 0; for (const Order *o : v->Orders()) if (o->IsType(OT_GOTO_STATION)) stations++;
		if (stations < 2) continue;
		AutoRestoreBackup company(_current_company, v->owner);
		lists++;
		for (int i = v->GetNumOrders() - 1; i >= 0; i--) {
			const Order *at = v->GetOrder(i);
			if (!at->IsType(OT_GOTO_STATION)) continue;
			DepotID goal = DepotID::Invalid();
			if (!nearest) {
				const BaseStation *st = BaseStation::GetIfValid(at->GetDestination().ToStationID()); uint best = UINT_MAX;
				if (st == nullptr) continue;
				for (const Depot *d : Depot::Iterate()) {
					const bool below = d->IsBuried();
					const Owner owner = below ? (FindBuriedRailDepot(d->xy, d->buried_level) == d ? static_cast<Owner>(_buried_tracks.at({d->buried_level, d->xy}).owner) : static_cast<Owner>(_buried_roads.at({d->buried_level, d->xy}).owner)) : GetTileOwner(d->xy);
					const bool rail = below ? FindBuriedRailDepot(d->xy, d->buried_level) == d : IsRailDepotTile(d->xy), road = below ? !rail : IsRoadDepotTile(d->xy);
					if (owner != v->owner || (v->type == VehicleType::Train ? !rail : !road)) continue;
					if (d->is_external_connection) continue;
					if (const uint far = DistanceManhattan(d->xy, st->xy); far < best) { best = far; goal = d->index; }
				}
				if (goal == DepotID::Invalid()) continue;
			}
			Order o; OrderDepotTypeFlags type{OrderDepotTypeFlag::PartOfOrders};
			if (needed) type.Set(OrderDepotTypeFlag::Service);
			o.MakeGoToDepot(goal, type, ONSF_NO_STOP_AT_INTERMEDIATE_STATIONS, nearest ? ODATFB_NEAREST_DEPOT : OrderDepotActionFlags{});
			if (CmdInsertOrder(DoCommandFlag::Execute, InsertOrderCmdData(v->index, static_cast<VehicleOrderID>(i), o)).Succeeded()) orders++; else refused++;
		}
	}
	Debug(misc, 0, "WATCH {} depot orders in {} lists, {} refused", orders, lists, refused);
	return true;
}
static bool ConTestWatchCompanies(std::span<std::string_view>)
{
	for (const Company *c : Company::Iterate()) {
		const auto &s = c->settings.vehicle;
		Debug(misc, 0, "WATCH company {}: automatic timetable for new vehicles {}, separation {}, rate {}, interval in percent {}, of trains {}, road vehicles {}, ships {}, aircraft {}", c->index.base(), s.auto_timetable_by_default, s.auto_separation_by_default,
				c->settings.auto_timetable_separation_rate, s.servint_ispercent, s.servint_trains, s.servint_roadveh, s.servint_ships, s.servint_aircraft);
	}
	for (const Vehicle *v : Vehicle::Iterate()) if (v->IsPrimaryVehicle() && (v->type == VehicleType::Train || v->type == VehicleType::Road)) {
		std::string text;
		for (const Order *o : v->Orders()) text += fmt::format(" | {} {}{}: wait {}{}, travel {}{}{}", o->IsType(OT_GOTO_DEPOT) ? (o->GetDepotOrderType().Test(OrderDepotTypeFlag::Service) ? "depot if needed" : "depot") : o->IsType(OT_GOTO_STATION) ? "station" : "other", o->GetDestination().base(),
				o->IsType(OT_GOTO_DEPOT) && Depot::GetIfValid(o->GetDestination().ToDepotID()) != nullptr ? (Depot::Get(o->GetDestination().ToDepotID())->IsBuried() ? " below" : " above") : "", o->GetWaitTime(), o->IsWaitTimetabled() ? "" : "?", o->GetTravelTime(), o->IsTravelTimetabled() ? "" : "?", o->IsType(OT_GOTO_STATION) && o->GetLeaveType() != OLT_NORMAL ? " leaves early" : "");
		Debug(misc, 0, "WATCH vehicle {} {} #{} of company {}: interval {}{}, reliability {} of {}, early {}{}{}{}", v->type == VehicleType::Train ? "train" : "road", v->index.base(), v->unitnumber, v->owner.base(), v->GetServiceInterval(), v->ServiceIntervalIsPercent() ? " percent" : "", v->reliability, v->GetEngine()->reliability, v->lateness_counter,
				v->vehicle_flags.Test(VehicleFlag::AutomateTimetable) ? ", automatic timetable" : "", v->vehicle_flags.Test(VehicleFlag::TimetableSeparation) ? ", separation" : "", text);
	}
	return true;
}
static bool ConTestWatchStart(std::span<std::string_view> argv)
{
	uint n = 0; if (argv.size() < 2) return true;
	for (char c : argv[1]) if (c >= '0' && c <= '9') n = n * 10 + c - '0';
	const Vehicle *v = Vehicle::GetIfValid(VehicleID{n});
	if (v == nullptr) return true;
	AutoRestoreBackup company(_current_company, v->owner);
	const CommandCost done = CmdStartStopVehicle(DoCommandFlag::Execute, v->index, false);
	Debug(misc, 0, "WATCH vehicle {} {}: {}", n, v->vehstatus.Test(VehState::Stopped) ? "stopped" : "started", done.Succeeded() ? "done" : "refused");
	return true;
}

static bool ConTestWatchTimetable(std::span<std::string_view> argv)
{
	uint n = 0; if (argv.size() < 3) return true;
	if (argv[1] == "all") {
		for (Vehicle *v : Vehicle::Iterate()) if (v->IsPrimaryVehicle() && v->FirstShared() == v && v->GetNumOrders() > 0) {
			AutoRestoreBackup company(_current_company, v->owner);
			if (argv[2] == "clear") {
				CmdBulkChangeTimetable(DoCommandFlag::Execute, OrderTargetType::Vehicle, v->index.base(), MTF_WAIT_TIME, 0, ModifyTimetableCtrlFlag::ClearField); CmdBulkChangeTimetable(DoCommandFlag::Execute, OrderTargetType::Vehicle, v->index.base(), MTF_TRAVEL_TIME, 0, ModifyTimetableCtrlFlag::ClearField);
				CmdSetVehicleOnTime(DoCommandFlag::Execute, v->index, true);
			} else if (argv[2] == "separation" || argv[2] == "no-separation") {
				CmdTimetableSeparation(DoCommandFlag::Execute, OrderTargetType::Vehicle, v->index.base(), argv[2] == "separation");
			} else {
				CmdAutomateTimetable(DoCommandFlag::Execute, v->index, argv[2] == "automatic");
			}
		}
		Debug(misc, 0, "WATCH all {}", argv[2]);
		return true;
	}
	if (argv[1] == "follow") {
		const bool separation = argv[2] == "separation" || argv[2] == "no-separation";
		for (const Company *c : Company::Iterate()) {
			AutoRestoreBackup company(_current_company, c->index);
			CmdFollowTimetableDefault(DoCommandFlag::Execute, separation, argv[2] == "separation" || argv[2] == "automatic", argv.size() > 3 && argv[3] == "own");
		}
		Debug(misc, 0, "WATCH follow {}", argv[2]);
		return true;
	}
	for (char c : argv[1]) if (c >= '0' && c <= '9') n = n * 10 + c - '0';
	const Vehicle *v = Vehicle::GetIfValid(VehicleID{n});
	if (v == nullptr) return true;
	AutoRestoreBackup company(_current_company, v->owner);
	const std::string_view what = argv[2];
	const CommandCost done = what == "separation" || what == "no-separation" ? CmdTimetableSeparation(DoCommandFlag::Execute, OrderTargetType::Vehicle, v->index.base(), what == "separation") :
			CmdAutomateTimetable(DoCommandFlag::Execute, v->index, what == "automatic");
	Debug(misc, 0, "WATCH vehicle {} {}: {}", n, what, done.Succeeded() ? "done" : "refused");
	return true;
}

static bool ConZoomToLevel(std::span<std::string_view> argv)
{
''')
sub("src/console_cmds.cpp", '''	IConsole::CmdRegister("zoomto",                  ConZoomToLevel);
''', '''	IConsole::CmdRegister("zoomto",                  ConZoomToLevel);
	IConsole::CmdRegister("roads-below",             ConTestRoadsBelow);
	IConsole::CmdRegister("watch-orders",            ConTestWatchOrders);
	IConsole::CmdRegister("watch-depots",            ConTestWatchDepots);
	IConsole::CmdRegister("watch-order",             ConTestWatchOrder);
	IConsole::CmdRegister("watch-timetable",         ConTestWatchTimetable);
	IConsole::CmdRegister("watch-start",             ConTestWatchStart);
	IConsole::CmdRegister("watch-give-depots",       ConTestWatchGiveDepots);
	IConsole::CmdRegister("watch-companies",         ConTestWatchCompanies);
''')
s = open(root + "/src/openttd.cpp", encoding="utf-8").read()
a, b = '''			CallVehicleTicks();
''', '''			CallVehicleTicks();
			TestWatchVehicles();
'''
if undo: a, b = b, a
assert s.count(a) in (1, 2), s.count(a); open(root + "/src/openttd.cpp", "w", encoding="utf-8").write(s.replace(a, b))

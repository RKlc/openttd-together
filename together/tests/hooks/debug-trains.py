#!/usr/bin/env python3
"""For tests only, never in a program that is handed out. Usage: <this> <source folder> [undo]

PX_TRAINS=1   after every order that is carried out, whoever gave it, every train of the world is looked at. What is not right is written to the log once, "TRAINS after <order>: ...":
              a chain in which two neighbours do not know each other, that goes round in a ring, or whose parts name another first, last or leading vehicle; parts that drive in different
              directions; a unit or a dual head spread over two trains; a part that belongs to nothing; a number that two trains have, or one that a mere part has; orders of a part that does not lead; a payment for a
              vehicle that is gone; a train that stands twice in the window of its depot.
PX_TRAINS=2   does the same, and lets the game compare all that it keeps ready with a fresh count (CheckCaches). Slow.
PX_TRAINS_TICK=<n>   looks after every n-th step as well.
PX_TRAINS_KEPT=1     writes down, whenever they change, the orders that the game keeps from a sold vehicle for the next one bought there.
With the first fault of an order come the parts of that train, before and after: the number of each, with E for an engine, a for a part of an articulated one, r for a rear half, < if it drives backwards,
* for the one that leads, ~ for the first of a row that nobody leads,
and in brackets the unit it belongs to, if that is another one.

PX_DEPOTS=<n>        a player who does nothing but work in the train depots of the world, on the surface and below the ground, with n orders in each step: buys engines and wagons, drags one wagon or a
                     wagon with all behind it to any place, sells one, a part of a train or everything, turns a train, turns one wagon, starts, stops, copies, refits and replaces trains, sends them
                     to the depot, and makes templates out of them. After a drag and after a sale exactly the clicked wagons must have gone where they were dropped, and nothing else may have moved.
                     Every sixth order goes to a depot for road vehicles or trams, above or below the ground: buy, sell, copy, refit, replace, start, stop, turn, send there, all of them.
PX_DEPOTS_WINDOWS=<n> every n-th order is somebody at the windows instead, while the trains change under them: opens windows of trains and depots, clicks and drags in any window that is open, with and
                     without Ctrl, now and then holds what is dragged while others give their orders, closes windows. For a program without a screen too: -v null:until_exit lets the windows work.
PX_DEPOTS_ROUGH=<n>  every n-th order is something that nobody does every day: a depot is taken away with trains in it or on their way there, and is built again; the track or road under it gets another
                     kind; a train crashes; once, late in the run, a company is gone. Vehicles break down and need service. Not in a network game.
PX_DEPOTS_EVERY=<n>  gives its orders in every n-th step only, so that the vehicles get somewhere meanwhile.
PX_DEPOTS_LOOPS=<n>  before anything else, n rings of road are laid below the ground, each with a depot, with stops behind its bends and in rows, and a side road into a stop; vehicles drive round in them,
                     from stop to stop, as long as the game runs. Not in a network game: save such a world first.
PX_TRIALS=<n>        around every n-th order the game is compared before and after it only tried it out: a trial must not change the world, for it runs on one computer alone. Now and then somebody asks what a
                     vehicle with another cargo would cost, in any depot. What is compared is what a joining player compares with the host.
PX_SEED=<n>          another series of orders.
PX_DEPOT_KINDS=<list> only these orders, by their numbers in TestDepots(), such as 6,7,8.
PX_DEPOTS_END=<n>    after so many orders the game says how many of each kind there were and ends.
PX_DEPOTS_SAVE=<name> then saves the world under this name into its folder save, for a network game that goes on from there.
PX_DEPOTS_RICH=1     gives no orders and only keeps the companies rich, as that player does in a network game: to play the recording of such a game again. Together with PX_DEPOTS=1.
Whoever joins a game compares more with the host than a player does: also the ways that road vehicles keep and those that trains have booked and planned below the ground.
In a network game the server gives the orders, in the name of every company in turn. Every program of that game needs the same PX_DEPOTS: each keeps the companies rich, in the same step.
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

sub("src/command.cpp", '''	EndBlueprintUndoGroup(res2.Succeeded());
	/* Only real, executed route edits affect journey choices on all peers.
''', '''	EndBlueprintUndoGroup(res2.Succeeded());
	{ extern void TestTrains(std::string_view after); TestTrains(GetCommandName(cmd)); } // PXTRAINS
	/* Only real, executed route edits affect journey choices on all peers.
''')

sub("src/command.cpp", '''	CommandCost res = command.exec({ tile, flags, payload });
	BasePersistentStorageArray::SwitchMode(PSM_LEAVE_TESTMODE);
	SetTownRatingTestMode(false);

	if (!random_state.Check()) {
''', '''	extern void TestTrial(std::string_view what, bool after, bool always); // PXTRAINS
	TestTrial(GetCommandName(cmd), false, false);
	CommandCost res = command.exec({ tile, flags, payload });
	BasePersistentStorageArray::SwitchMode(PSM_LEAVE_TESTMODE);
	SetTownRatingTestMode(false);
	TestTrial(GetCommandName(cmd), true, false);

	if (!random_state.Check()) {
''')

sub("src/order_backup.h", '''	friend NamedSaveLoadTable GetOrderBackupDescription();''', '''	friend void TestTrains(std::string_view after); // PXTRAINS
	friend NamedSaveLoadTable GetOrderBackupDescription();''')

append("src/train_cmd.cpp", '''
/*PXTRAINS*/
#include "debug_desync.h"
#include "order_backup.h"
#include "road_map.h"
#include "road_func.h"
#include "sl/saveload_func.h"
#include "roadstop_base.h"
#include "underground_road.h"
#include "underground_road_cmd.h"
#include <functional>
#include "economy_base.h"
#include "vehiclelist.h"
#include "group.h"
#include "group_cmd.h"
#include "widgets/group_widget.h"
void TestTrains(std::string_view after)
{
	static const int on = std::getenv("PX_TRAINS") == nullptr ? 0 : *std::getenv("PX_TRAINS") - '0';
	if (on == 0) return;
	static std::set<std::string> known;
	static uint looked = 0, faults = 0;
	if (++looked % 500 == 0) Debug(misc, 0, "TRAINS looked at {} times, {} faults", looked, faults);
	static std::map<VehicleID, std::string> before;
	std::map<VehicleID, std::string> now;
	for (const Train *f : Train::Iterate()) {
		if (f->IsVirtual() || f->Previous() != nullptr) continue;
		std::string parts;
		uint n = 0;
		for (const Train *u = f; u != nullptr && ++n < 4000; u = u->Next()) {
			parts += fmt::format(" {}{}{}{}{}{}", u->index, u->IsEngine() ? "E" : "", u->IsArticulatedPart() ? "a" : "", u->IsRearDualheaded() ? "r" : "", u->IsDrivingBackwards() ? "<" : "", u == u->Primary() ? u->IsPrimaryVehicle() ? "*" : "~" : "");
			if (u->HasUnitMain() && u->GetUnitMain() != u) parts += fmt::format("({})", u->GetUnitMain()->index);
		}
		n = 0;
		for (const Train *u = f; u != nullptr && ++n < 4000; u = u->Next()) now[u->index] = parts;
	}
	uint shown = UINT32_MAX;
	extern std::string _test_depot_action;
	auto tell = [&](const Vehicle *v, std::string what) {
		if (faults > 200 || !known.insert(fmt::format("{} {}", v == nullptr ? 0 : v->index.base(), what)).second) return;
		faults++;
		if (v == nullptr) Debug(misc, 0, "TRAINS after {} (order {}): {}", after, looked, what);
		else Debug(misc, 0, "TRAINS after {} (order {}): vehicle {} of train {}: {}", after, looked, v->index, v->Primary()->unitnumber, what);
		if (v == nullptr || v->type != VehicleType::Train || shown == looked) return;
		shown = looked;
		if (!_test_depot_action.empty()) Debug(misc, 0, "TRAINS   the order was: {}", _test_depot_action);
		Debug(misc, 0, "TRAINS   before:{}", before[v->Primary()->index]);
		Debug(misc, 0, "TRAINS   now:   {}", now[v->Primary()->index]);
		if (now[v->index] != now[v->Primary()->index]) Debug(misc, 0, "TRAINS   and:   {}", now[v->index]);
	};
	std::map<std::pair<Owner, uint>, const Train *> numbers;
	for (const Train *v : Train::Iterate()) {
		if (v->IsVirtual()) continue;
		if (v->Next() != nullptr && v->Next()->Previous() != v) tell(v, fmt::format("the next one, {}, does not know it", v->Next()->index));
		if (v->Previous() != nullptr && v->Previous()->Next() != v) tell(v, fmt::format("the one before, {}, does not know it", v->Previous()->index));
		uint steps = 0;
		const Train *front = v, *back = v;
		while (front->Previous() != nullptr && ++steps < 4000) front = front->Previous();
		while (back->Next() != nullptr && ++steps < 8000) back = back->Next();
		if (steps >= 4000) { tell(v, "goes round in a ring"); continue; }
		if (v->First() != front) tell(v, fmt::format("says that {} is the first, and it is {}", v->First()->index, front->index));
		if (v->Last() != back) tell(v, fmt::format("says that {} is the last, and it is {}", v->Last()->index, back->index));
		if (!Company::IsValidID(v->owner)) tell(v, fmt::format("belongs to company {}, which is gone", v->owner));
		const Train *leader = v->Primary();
		if (leader != front->Primary()) tell(v, fmt::format("says that {} leads, and the first says {}", leader->index, front->Primary()->index));
		if (leader->First() != front) tell(v, fmt::format("is led by {}, which is in another train", leader->index));
		if (v->IsDrivingBackwards() != front->IsDrivingBackwards()) tell(v, "drives the other way than the first of its train");
		if (v->IsArticulatedPart() && !v->HasUnitMain() && !leader->vehstatus.Test(VehState::Crashed)) tell(v, "is a part and belongs to nothing");
		if (v == front && !leader->vehstatus.Test(VehState::Crashed) && v->tcache.cached_max_curve_speed != v->GetCurveSpeedLimit()) { // The wagons of a crashed train turn at random.
			std::string ways;
			for (const Train *u = v; u != nullptr; u = u->Next()) ways += fmt::format(" {}{}", to_underlying(u->direction), u->track == TRACK_BIT_DEPOT ? "" : "!");
			tell(v, fmt::format("has stored {} as its speed in curves, and that is {}; they face{}, ! is outside a depot; at {} x {}{}", v->tcache.cached_max_curve_speed, v->GetCurveSpeedLimit(), ways, TileX(v->tile), TileY(v->tile), v->flags.Test(VehicleRailFlag::ShelteredInBuriedDepot) ? ", below the ground" : ""));
		}
		if (v->track == TRACK_BIT_DEPOT && front->track == TRACK_BIT_DEPOT && v->tile == front->tile && v->direction != front->direction) tell(v, "faces another way than the first of its train, in the same depot");
		if (v->HasUnitMain() && v->GetUnitMain()->First() != front) tell(v, fmt::format("belongs to {}, which is in another train", v->GetUnitMain()->index));
		if (v->HasUnitMain() && !v->IsMultiheaded() && v->GetUnitMain()->First() == front && v->GetUnitMain() != v->GetUnitChainFront() && v->GetUnitMain() != v->GetUnitChainLast()) tell(v, fmt::format("does not stand beside {}, which it belongs to", v->GetUnitMain()->index));
		if (v->IsMultiheaded()) {
			const Train *other = v->other_multiheaded_part;
			if (other == nullptr || other->other_multiheaded_part != v || other->First() != front) tell(v, "its other half is in another train");
		}
		if (v == leader && v->IsPrimaryVehicle()) {
			if (v->unitnumber == 0) tell(v, "leads and has no number");
			auto [it, only] = numbers.emplace(std::pair{v->owner, uint(v->unitnumber)}, v);
			if (!only) tell(v, fmt::format("has the number of {}", it->second->index));
		} else {
			if (v->unitnumber != 0) tell(v, fmt::format("has the number {} and does not lead", v->unitnumber));
			if (v->orders != nullptr) tell(v, fmt::format("has orders and does not lead: {} does, {}, with {}; {}{}{}{}, at {} x {}, it drives {}", leader->index, leader->IsPrimaryVehicle() ? "a real leader" : "no real leader", leader->orders == v->orders ? "the same orders" : leader->orders == nullptr ? "no orders" : "other orders",
				v->IsOrderListShared() ? "shared with others" : "not shared", v->vehstatus.Test(VehState::Crashed) ? ", crashed" : "", v->IsFrontEngine() ? ", marked as front engine" : "", v->IsFrontWagon() ? ", marked as front wagon" : "", TileX(v->tile), TileY(v->tile), v->track == TRACK_BIT_DEPOT ? "not, it stands in a depot" : "outside"));
		}
		if (v->cargo_payment != nullptr && v->cargo_payment->front != v) tell(v, "holds a payment for another vehicle");
	}
	std::map<std::pair<Owner, uint>, const RoadVehicle *> road_numbers;
	for (const RoadVehicle *v : RoadVehicle::Iterate()) {
		if (v->Next() != nullptr && v->Next()->Previous() != v) tell(v, "the next part does not know it");
		if (!Company::IsValidID(v->owner)) tell(v, fmt::format("belongs to company {}, which is gone", v->owner));
		const RoadVehicle *front = v, *back = v;
		uint steps = 0;
		while (front->Previous() != nullptr && ++steps < 4000) front = front->Previous();
		while (back->Next() != nullptr && ++steps < 8000) back = back->Next();
		if (steps >= 4000) { tell(v, "goes round in a ring"); continue; }
		if (v->First() != front || v->Last() != back) tell(v, "names another first or last part");
		if (v == front) {
			if (v->unitnumber == 0) tell(v, "has no number");
			auto [it, only] = road_numbers.emplace(std::pair{v->owner, uint(v->unitnumber)}, v);
			if (!only) tell(v, fmt::format("has the number of {}", it->second->index));
		} else {
			if (v->unitnumber != 0) tell(v, "is a part and has a number");
			if (v->state != front->state && (v->IsInDepot() && v->vehstatus.Test(VehState::Hidden)) && front->IsStoppedInDepot()) tell(v, "is not where its first part is");
		}
	}
	{ // What is counted in a stop below the ground or on a bridge is what stands in it. Whoever joins a network game counts in this way.
		std::map<const RoadStop *, std::array<int, 2>> inside;
		for (const RoadVehicle *v : RoadVehicle::Iterate()) {
			if (!v->IsPrimaryVehicle() || v->vehstatus.Test(VehState::Crashed)) continue;
			if (v->buried_level != INT16_MIN ? !IsInsideMM(v->state, RVSB_IN_DT_ROAD_STOP, RVSB_IN_DT_ROAD_STOP_END) : v->state != RVSB_WORMHOLE || (!v->current_order.IsAnyLoadingType() && !v->current_order.IsType(OT_LEAVESTATION))) continue;
			const RoadStop *rs = GetRoadStopForVehicle(v);
			if (rs == nullptr || (!rs->IsBuried() && !rs->IsDeckStop()) || !rs->IsDriveThroughStop()) continue;
			inside[rs][&rs->GetEntry(v) == &rs->GetEntry(DiagDirection::NE) ? 0 : 1] += v->gcache.cached_total_length;
		}
		for (const RoadStop *rs : RoadStop::Iterate()) {
			if ((!rs->IsBuried() && !rs->IsDeckStop()) || !rs->IsDriveThroughStop() || !rs->status.Test(RoadStop::RoadStopStatusFlag::BaseEntry)) continue;
			const auto &there = inside[rs];
			const int east = rs->GetEntry(DiagDirection::NE).GetOccupied(), west = rs->GetEntry(DiagDirection::NW).GetOccupied();
			if (east != there[0] || west != there[1]) tell(nullptr, fmt::format("the stop at {} x {} level {} counts {} and {}, and {} and {} stand in it", TileX(rs->xy), TileY(rs->xy), rs->level, east, west, there[0], there[1]));
		}
	}
	for (const Train *v : Train::Iterate()) {
		if (v->Previous() != nullptr || !v->flags.Test(VehicleRailFlag::ShelteredInBuriedDepot) || !v->Primary()->IsPrimaryVehicle() || v->compatible_railtypes.None()) continue;
		/* Between kinds that go together, such as rails with and without wires, a depot may change with everything in it, step by step. */
		RailTypes near = v->compatible_railtypes;
		for (RailTypes before{}; before != near;) {
			before = near;
			for (RailType rt : before) near.Set(GetRailTypeInfo(rt)->compatible_railtypes);
		}
		if (!near.Test(v->GetUndergroundRunningRailType())) tell(v, "stands in a depot on track that it cannot use");
	}
	std::set<const Vehicle *> alive;
	for (const Vehicle *v : Vehicle::Iterate()) alive.insert(v);
	if (static const bool kept = std::getenv("PX_TRAINS_KEPT") != nullptr; kept) {
		static std::string last;
		std::string all;
		for (const OrderBackup *ob : OrderBackup::Iterate()) {
			all += fmt::format(" [{} for {} at {} x {}: {} orders", ob->index, ob->user, TileX(ob->tile), TileY(ob->tile), ob->orders.size());
			if (ob->clone != nullptr) all += alive.count(ob->clone) == 0 ? std::string(", shared with one that is gone") : fmt::format(", shared with {}, {}, first {}, next {}", ob->clone->index, ob->clone->IsPrimaryVehicle() && ob->clone == ob->clone->Primary() ? "which leads" : "which does not lead", ob->clone->FirstShared()->index, ob->clone->NextShared() == nullptr ? VehicleID::Invalid() : ob->clone->NextShared()->index);
			all += "]";
		}
		if (all != last) Debug(misc, 0, "KEPT after {} (order {}):{}", after, looked, all);
		last = all;
	}
	for (const OrderBackup *ob : OrderBackup::Iterate()) {
		if (ob->clone == nullptr) continue;
		if (alive.count(ob->clone) == 0) tell(nullptr, "the orders kept from a sold vehicle are shared with one that is gone");
		else if (!ob->clone->IsPrimaryVehicle() || ob->clone->Primary() != ob->clone) tell(ob->clone, fmt::format("shares the orders kept from a sold vehicle and does not lead: {} does{}", ob->clone->Primary()->index, ob->clone->orders == nullptr ? "; it has no orders any more" : ""));
	}
	for (const CargoPayment *p : CargoPayment::Iterate()) {
		if (alive.count(p->front) == 0) tell(nullptr, fmt::format("payment {} is for a vehicle that is gone", p->index));
		else if (p->front->cargo_payment != p) tell(p->front, fmt::format("does not know its payment {}", p->index));
	}
	for (const Depot *d : Depot::Iterate()) {
		VehicleList engines, wagons;
		if (d->IsBuried()) {
			if (FindBuriedRailDepot(d->xy, d->buried_level) != d && FindBuriedRoadDepot(d->xy, d->buried_level) != d) continue;
			BuildBuriedDepotVehicleList(*d, &engines, &wagons);
		} else {
			if (!IsRailDepotTile(d->xy) && !IsRoadDepotTile(d->xy)) continue;
			BuildDepotVehicleList(IsRailDepotTile(d->xy) ? VehicleType::Train : VehicleType::Road, d->xy, &engines, &wagons);
		}
		std::map<const Vehicle *, uint> rows;
		for (const VehicleList *list : {&engines, &wagons}) for (const Vehicle *v : *list) if (++rows[v->First()] == 2) tell(v, fmt::format("stands twice in the window of depot {}", d->index));
	}
	if (on > 1) CheckCaches(true, [&](std::string_view s) { tell(nullptr, std::string(s)); });
	before = std::move(now);
}

#include "vehicle_cmd.h"
#include "autoreplace_cmd.h"
#include "tbtr_template_vehicle_cmd.h"
#include "tbtr_template_vehicle.h"
#include "company_base.h"
#include "engine_base.h"
#include "engine_func.h"
#include "group.h"
#include <numeric>
std::string _test_depot_action;
#include "derived_state_digest.h"
#include "depot_cmd.h"
#include "order_cmd.h"
#include "newgrf_roadstop.h"
#include "underground_road_cmd.h"
static uint _trials = 0, _trials_wrong = 0;
/** Whoever only asks must not change the world. */
void TestTrial(std::string_view what, bool after, bool always)
{
	static const uint every = [] { uint n = 0; for (const char *c = std::getenv("PX_TRIALS"); c != nullptr && *c != 0; c++) n = n * 10 + (*c - '0'); return n; }();
	static uint n = 0;
	static bool looks = false;
	static DerivedStateDigest before;
	if (every == 0) return;
	if (!after) {
		looks = always || ++n % every == 0;
		if (looks) before = ComputeDerivedStateDigest();
		return;
	}
	if (!looks) return;
	looks = false;
	_trials++;
	const DerivedStateDigest now = ComputeDerivedStateDigest();
	if (now == before) return;
	if (++_trials_wrong <= 40) Debug(misc, 0, "TRAINS after a trial of {}: it changed the world: {}; {}", what, before.DifferenceSummary(now), _test_depot_action);
}
/** Somebody looks at a vehicle in the window for buying, with a cargo chosen for which it has to be refitted. */
static void TestAsking(const std::function<uint(uint)> &rnd)
{
	std::vector<const Depot *> depots;
	for (const Depot *d : Depot::Iterate()) if (!d->is_external_connection && GetDepotVehicleType(*d) != VehicleType::Invalid && Company::IsValidID(GetDepotOwner(*d))) depots.push_back(d);
	if (depots.empty()) return;
	const Depot *d = depots[rnd(static_cast<uint>(depots.size()))];
	const VehicleType type = GetDepotVehicleType(*d);
	AutoRestoreBackup company(_current_company, GetDepotOwner(*d));
	AutoRestoreBackup local(_local_company, GetDepotOwner(*d));
	std::vector<EngineID> engines;
	for (const Engine *e : Engine::IterateType(type)) if (e->IsEnabled() && IsEngineBuildable(e->index, type, _current_company)) engines.push_back(e->index);
	if (engines.empty()) return;
	for (uint i = 0; i < 4; i++) {
		const EngineID engine = engines[rnd(static_cast<uint>(engines.size()))];
		const CargoType cargo = static_cast<CargoType>(rnd(NUM_CARGO));
		_test_depot_action = fmt::format("what does engine {} cost with cargo {} in a depot of kind {}", engine, cargo, to_underlying(type));
		TestTrial("a purchase", false, true);
		if (!d->IsBuried()) Command<Commands::BuildVehicle>::Do(DoCommandFlag::QueryCost, d->xy, engine, true, cargo, ClientID::Invalid);
		else if (type == VehicleType::Road) Command<Commands::BuildBuriedRoadVehicle>::Do(DoCommandFlag::QueryCost, d->xy, d->buried_level, d->index, engine, true, cargo, ClientID::Invalid);
		else Command<Commands::BuildBuriedRailVehicle>::Do(DoCommandFlag::QueryCost, d->xy, d->buried_level, d->index, engine, true, cargo, ClientID::Invalid);
		TestTrial("a purchase", true, true);
	}
}
/** Rings of road below the ground, each with a depot, and vehicles that drive round in them from stop to stop. */
static void TestBusLoops(const std::function<uint(uint)> &rnd, uint wanted)
{
	uint built = 0, stops = 0, vehicles = 0;
	std::vector<CompanyID> companies;
	for (const Company *c : Company::Iterate()) companies.push_back(c->index);
	for (uint tries = 0; tries < 20000 && built < wanted; tries++) {
		const uint w = 3 + rnd(5), h = 3 + rnd(5);
		const TileIndex at = TileXY(12 + rnd(Map::MaxX() - 26 - w), 12 + rnd(Map::MaxY() - 26 - h));
		int low = INT_MAX;
		for (uint y = 0; y <= h + 2; y++) for (uint x = 0; x <= w + 2; x++) low = std::min<int>(low, TileHeight(TileAddXY(at, int(x) - 1, int(y) - 1)));
		const int16_t level = static_cast<int16_t>(low - 2 - int(rnd(2)));
		if (level < -16) continue;
		bool free = true;
		for (uint y = 0; y <= h + 2; y++) for (uint x = 0; x <= w + 2; x++) { const TileIndex t = TileAddXY(at, int(x) - 1, int(y) - 1); for (int z = -1; z < 2; z++) if (_buried_roads.contains({static_cast<int16_t>(level + z), t}) || _buried_tracks.contains({static_cast<int16_t>(level + z), t})) free = false; }
		if (!free) continue;
		const CompanyID company = companies[rnd(static_cast<uint>(companies.size()))];
		AutoRestoreBackup current(_current_company, company);
		AutoRestoreBackup local(_local_company, company);
		if (Company::Get(company)->money < 100000000) Company::Get(company)->money = 1000000000;
		std::vector<EngineID> engines;
		for (const Engine *e : Engine::IterateType(VehicleType::Road)) if (e->IsEnabled() && IsEngineBuildable(e->index, VehicleType::Road, company) && !RoadTypeIsTram(e->VehInfo<RoadVehicleInfo>().roadtype)) engines.push_back(e->index);
		if (engines.empty()) continue;
		const RoadType road = Engine::Get(engines[rnd(static_cast<uint>(engines.size()))])->VehInfo<RoadVehicleInfo>().roadtype;
		/* The ring, one tile after the other. */
		std::vector<TileIndex> ring;
		for (uint x = 0; x < w; x++) ring.push_back(TileAddXY(at, x, 0));
		for (uint y = 0; y < h; y++) ring.push_back(TileAddXY(at, w, y));
		for (uint x = w; x > 0; x--) ring.push_back(TileAddXY(at, x, h));
		for (uint y = h; y > 0; y--) ring.push_back(TileAddXY(at, 0, y));
		const auto bits_of = [&](TileIndex t) { RoadBits bits{}; for (DiagDirection d = DiagDirection::Begin; d < DiagDirection::End; d++) if (std::ranges::find(ring, TileAddByDiagDir(t, d)) != ring.end()) bits |= DiagDirToRoadBits(d); return bits; };
		const TileIndex depot_tile = TileAddXY(at, 1 + rnd(w - 1), -1), door = TileAddByDiagDir(depot_tile, DiagDirection::SE);
		const TileIndex side = TileAddXY(at, 1 + rnd(w - 1), h + 1), beside = TileAddByDiagDir(side, DiagDirection::NW); // a road that ends in the side of a stop
		bool good = true;
		for (TileIndex t : ring) {
			RoadBits bits = bits_of(t);
			if (t == door) bits |= DiagDirToRoadBits(DiagDirection::NW);
			if (t == beside) bits |= DiagDirToRoadBits(DiagDirection::SE);
			good = good && Command<Commands::BuriedRoad>::Post(t, t, to_underlying(road), bits.base(), level, false, DisallowedRoadDirections{});
		}
		good = good && Command<Commands::BuildBuriedRoadDepot>::Post(depot_tile, level, road, DiagDirection::SE);
		if (!good) continue;
		Command<Commands::BuriedRoad>::Post(side, side, to_underlying(road), AxisToRoadBits(Axis::Y).base(), level, false, DisallowedRoadDirections{});
		const RoadStopType kind = rnd(3) == 0 ? RoadStopType::Truck : RoadStopType::Bus;
		std::set<StationID> stations;
		for (size_t i = 0; i < ring.size(); i++) {
			const TileIndex t = ring[i];
			const RoadBits bits = bits_of(t);
			if (t == door || (bits != AxisToRoadBits(Axis::X) && bits != AxisToRoadBits(Axis::Y)) || rnd(3) == 0) continue;
			const DiagDirection along = bits == AxisToRoadBits(Axis::X) ? DiagDirection::SW : DiagDirection::SE;
			if (!Command<Commands::BuriedRoadStation>::Post(t, t, level, 1, to_underlying(road), to_underlying(kind), to_underlying(rnd(2) == 0 ? along : ReverseDiagDir(along)), false, ROADSTOP_CLASS_DFLT, 0, NEW_STATION)) continue;
			stops++;
			stations.insert(StationID{_buried_roads.at({level, t}).facility});
		}
		const Depot *depot = FindBuriedRoadDepot(depot_tile, level);
		if (depot == nullptr || stations.size() < 2) continue;
		built++;
		const std::vector<StationID> to(stations.begin(), stations.end());
		for (uint i = 0, n = 3 + rnd(6); i < n; i++) {
			for (uint j = 0; j < 40; j++) {
				const Engine *e = Engine::Get(engines[rnd(static_cast<uint>(engines.size()))]);
				if (!HasPowerOnRoad(e->VehInfo<RoadVehicleInfo>().roadtype, road) || !Command<Commands::BuildBuriedRoadVehicle>::Post(depot_tile, level, depot->index, e->index, true, INVALID_CARGO, ClientID::Invalid)) continue;
				RoadVehicle *bus = nullptr;
				for (RoadVehicle *v : RoadVehicle::Iterate()) if (v->IsPrimaryVehicle() && v->IsStoppedInDepot() && GetShelteredBuriedRoadDepot(*v) == depot && v->GetNumOrders() == 0) bus = v;
				if (bus == nullptr) break;
				if (bus->IsBus() != (kind == RoadStopType::Bus)) { Command<Commands::SellVehicle>::Post(depot_tile, bus->index, SellVehicleFlags::SellChain, ClientID::Invalid); continue; }
				for (uint k = 0, orders = 2 + rnd(4); k < orders; k++) {
					Order order;
					order.MakeGoToStation(to[rnd(static_cast<uint>(to.size()))]);
					if (rnd(2) == 0) order.SetNonStopType(ONSF_NO_STOP_AT_INTERMEDIATE_STATIONS);
					DoCommandP<Commands::InsertOrder>(depot_tile, InsertOrderCmdData(bus->index, bus->GetNumOrders(), order), STR_ERROR_CAN_T_INSERT_NEW_ORDER);
				}
				Command<Commands::StartStopVehicle>::Post(depot_tile, bus->index, false);
				vehicles++;
				break;
			}
		}
	}
	Debug(misc, 0, "LOOPS {} rings below the ground, {} stops, {} vehicles that drive round in them", built, stops, vehicles);
}
/** A player who works in the depots for road vehicles and trams. */
static void TestRoadDepots(const std::function<uint(uint)> &rnd, bool last)
{
	static const char *names[] = {"buy", "sell", "copy", "refit", "start or stop", "turn", "send to the depot", "replace", "sell all", "start or stop all"};
	static std::array<std::pair<uint, uint>, std::size(names)> counts{}; // done, refused
	static std::array<uint, 2> places{}; // the orders above and below the ground
	static std::pair<TileIndex, int16_t> place{INVALID_TILE, INT16_MIN};
	static Owner owner = INVALID_OWNER;
	if (last) {
		std::string t;
		for (uint i = 0; i < std::size(names); i++) if (counts[i].first + counts[i].second != 0) t += fmt::format("{}{} {} ({})", t.empty() ? "" : ", ", names[i], counts[i].first, counts[i].second);
		Debug(misc, 0, "DEPOTS road vehicles: {} orders above the ground, {} below. Done (refused): {}", places[0], places[1], t);
		return;
	}
	if (rnd(60) == 0 || place.first == INVALID_TILE) {
		std::vector<const Depot *> depots, buried;
		for (const Depot *d : Depot::Iterate()) {
			if (d->is_external_connection || (d->IsBuried() ? FindBuriedRoadDepot(d->xy, d->buried_level) != d : !IsRoadDepotTile(d->xy))) continue;
			if (Company::IsValidID(GetDepotOwner(*d))) (d->IsBuried() ? buried : depots).push_back(d);
		}
		/* Few worlds have any below the ground: then two of them are built, with a road between them. */
		if (buried.size() < 4 && !_networking) {
			std::vector<CompanyID> companies;
			for (const Company *c : Company::Iterate()) companies.push_back(c->index);
			AutoRestoreBackup company(_current_company, companies[rnd(static_cast<uint>(companies.size()))]);
			AutoRestoreBackup local(_local_company, _current_company);
			if (Company::Get(_current_company)->money < 100000000) Company::Get(_current_company)->money = 1000000000;
			std::vector<RoadType> roads;
			for (RoadType r{}; r < ROADTYPE_END; r = static_cast<RoadType>(to_underlying(r) + 1)) if (ValParamRoadType(r) && !RoadTypeIsTram(r)) roads.push_back(r);
			for (uint i = 0; i < 60 && !roads.empty(); i++) {
				const TileIndex t = TileXY(12 + rnd(Map::MaxX() - 24), 12 + rnd(Map::MaxY() - 24));
				const int16_t level = static_cast<int16_t>(int(TileHeight(t)) - 2 - int(rnd(2)));
				const DiagDirection dir = static_cast<DiagDirection>(rnd(4));
				const RoadType road = roads[rnd(static_cast<uint>(roads.size()))];
				const uint length = 3 + rnd(5);
				if (!Command<Commands::BuildBuriedRoadDepot>::Post(t, level, road, dir)) continue;
				const TileIndex begin = t + TileOffsByDiagDir(dir), end = t + TileOffsByDiagDir(dir) * length;
				Command<Commands::BuildLongBuriedRoad>::Post(end, begin, to_underlying(road), to_underlying(DiagDirToAxis(dir)), false, true, false, level, DisallowedRoadDirections{});
				const bool second = Command<Commands::BuildBuriedRoadDepot>::Post(end + TileOffsByDiagDir(dir), level, road, ReverseDiagDir(dir));
				Debug(misc, 0, "DEPOTS a depot for road vehicles is built below the ground at {} x {} level {}{}", TileX(t), TileY(t), level, second ? ", and one opposite" : "");
				if (const Depot *d = FindBuriedRoadDepot(t, level); d != nullptr) buried.push_back(d);
				break;
			}
		}
		if (!buried.empty() && (depots.empty() || rnd(3) != 0)) depots = buried;
		if (depots.empty()) return;
		const Depot *d = depots[rnd(static_cast<uint>(depots.size()))];
		place = {d->xy, d->buried_level};
		owner = GetDepotOwner(*d);
	}
	const Depot *depot = nullptr;
	for (const Depot *d : Depot::Iterate()) if (d->xy == place.first && d->buried_level == place.second && (d->IsBuried() ? FindBuriedRoadDepot(d->xy, d->buried_level) == d : IsRoadDepotTile(d->xy))) depot = d;
	if (depot == nullptr || !Company::IsValidID(owner)) { place.first = INVALID_TILE; return; }
	const TileIndex tile = depot->xy;
	const int16_t level = depot->buried_level;
	const bool below = depot->IsBuried();
	AutoRestoreBackup company(_current_company, owner);
	AutoRestoreBackup local(_local_company, owner);
	std::vector<const RoadVehicle *> here, away;
	for (const RoadVehicle *v : RoadVehicle::Iterate()) {
		if (v->owner != owner || v->Previous() != nullptr || v->vehstatus.Test(VehState::Crashed)) continue;
		const bool in = v->tile == tile && v->IsStoppedInDepot() && (below ? GetShelteredBuriedRoadDepot(*v) == depot : v->buried_level == INT16_MIN);
		(in ? here : away).push_back(v);
	}
	uint what = rnd(100);
	what = what < 34 ? (here.size() > 40 ? 8 : 0) : what < 44 ? 1 : what < 54 ? 2 : what < 66 ? 3 : what < 78 ? 4 : what < 82 ? 5 : what < 90 ? 6 : what < 95 ? 7 : what < 97 ? 8 : 9;
	const RoadVehicle *v = here.empty() ? nullptr : here[rnd(static_cast<uint>(here.size()))];
	_test_depot_action = fmt::format("{} a road vehicle at {} x {} level {}: {}", names[what], TileX(tile), TileY(tile), below ? level : -9999, v == nullptr ? -1 : int(v->index.base()));
	const auto any_engine = [&]() {
		std::vector<EngineID> l;
		for (const Engine *e : Engine::IterateType(VehicleType::Road)) if (e->IsEnabled() && IsEngineBuildable(e->index, VehicleType::Road, owner)) l.push_back(e->index);
		return l.empty() ? EngineID::Invalid() : l[rnd(static_cast<uint>(l.size()))];
	};
	bool done = false;
	switch (what) {
		case 0: for (uint i = 0; i < 8 && !done; i++) {
			const EngineID engine = any_engine();
			const CargoType cargo = rnd(3) == 0 ? static_cast<CargoType>(rnd(NUM_CARGO)) : INVALID_CARGO;
			if (engine == EngineID::Invalid()) break;
			done = below ? Command<Commands::BuildBuriedRoadVehicle>::Post(tile, level, depot->index, engine, true, cargo, ClientID::Invalid) : Command<Commands::BuildVehicle>::Post(tile, engine, true, cargo, ClientID::Invalid);
		} break;
		case 1: if (v != nullptr) done = Command<Commands::SellVehicle>::Post(tile, v->index, rnd(2) == 0 ? SellVehicleFlags::SellChain : SellVehicleFlags::BackupOrder, ClientID::Invalid); break;
		case 2: {
			const RoadVehicle *w = v != nullptr && rnd(2) == 0 ? v : away.empty() ? v : away[rnd(static_cast<uint>(away.size()))];
			if (w != nullptr) done = below ? Command<Commands::CloneBuriedRoadVehicle>::Post(tile, level, depot->index, w->index, rnd(2) == 0) : Command<Commands::CloneVehicle>::Post(tile, w->index, rnd(2) == 0);
		} break;
		case 3: if (v != nullptr) done = Command<Commands::RefitVehicle>::Post(tile, v->index, static_cast<CargoType>(rnd(NUM_CARGO)), 0, false, false, 0); break;
		case 4: if (v != nullptr) done = Command<Commands::StartStopVehicle>::Post(tile, v->index, false); break;
		case 5: if (!away.empty()) { const RoadVehicle *w = away[rnd(static_cast<uint>(away.size()))]; done = Command<Commands::TurnRoadVehicle>::Post(w->tile, w->index); } break;
		case 6: if (!away.empty()) {
			const RoadVehicle *w = away[rnd(static_cast<uint>(away.size()))];
			done = below ? Command<Commands::SendRoadVehicleToBuriedDepot>::Post(tile, level, depot->index, w->index, false) : Command<Commands::SendVehicleToDepot>::Post(w->index, DepotCommandFlags{}, INVALID_TILE);
		} break;
		case 7: if (v != nullptr) {
			const EngineID old = v->engine_type;
			for (uint i = 0; i < 8 && !done; i++) { const EngineID engine = any_engine(); if (engine != EngineID::Invalid()) done = Command<Commands::SetAutoreplace>::Post(ALL_GROUP, old, engine, false); }
			if (!done) break;
			done = below ? Command<Commands::BuriedRoadDepotMassAutoreplace>::Post(tile, level, depot->index) : Command<Commands::DepotMassAutoreplace>::Post(tile, VehicleType::Road);
			Command<Commands::SetAutoreplace>::Post(ALL_GROUP, old, EngineID::Invalid(), false);
		} break;
		case 8: done = below ? Command<Commands::BuriedRoadDepotSellAll>::Post(tile, level, depot->index) : Command<Commands::DepotMassSell>::Post(tile, VehicleType::Road); break;
		case 9: done = below ? Command<Commands::BuriedRoadDepotStartStop>::Post(tile, level, depot->index, rnd(2) == 0) : Command<Commands::MassStartStop>::Post(tile, rnd(2) == 0, false, VehicleListIdentifier(VehicleListType::Depot, VehicleType::Road, owner), INVALID_CARGO); break;
	}
	(done ? counts[what].first : counts[what].second)++;
	places[below ? 1 : 0]++;
}
#include "company_cmd.h"
#include "landscape_cmd.h"
#include "station_cmd.h"
#include "rail_cmd.h"
#include "road_cmd.h"
#include "tunnelbridge_cmd.h"
#include "underground_rail.h"
/** What nobody does every day to a depot and to those who stand in it or are on their way. Without a depot it only says at the end how often. */
static void TestRoughly(const std::function<uint(uint)> &rnd, const Depot *depot, Owner owner, uint order, uint last)
{
	static const char *names[] = {"take the depot away", "take the depot away after everything in it is sold", "build it again", "another kind of track or road", "a crash", "a company goes"};
	static std::array<std::pair<uint, uint>, std::size(names)> counts{}; // done, refused
	if (depot == nullptr) {
		std::string t;
		for (uint i = 0; i < std::size(names); i++) t += fmt::format("{}{} {} ({})", t.empty() ? "" : ", ", names[i], counts[i].first, counts[i].second);
		Debug(misc, 0, "DEPOTS rough: {}", t);
		return;
	}
	const auto count = [&](uint which, bool done) { (done ? counts[which].first : counts[which].second)++; return done; };
	_settings_game.difficulty.vehicle_breakdowns = VehicleBreakdowns::Normal;
	const TileIndex tile = depot->xy;
	const int16_t level = depot->buried_level;
	const bool below = depot->IsBuried(), rail = below ? FindBuriedRailDepot(tile, level) == depot : IsRailDepotTile(tile);
	const DepotID id = depot->index;
	const DepotDesign design = depot->design;
	const std::string where = fmt::format(" at {} x {} level {}", TileX(tile), TileY(tile), below ? level : -9999);
	uint what = rnd(20);
	if (static bool gone = false; !gone && last != 0 && order > last / 2) {
		gone = true;
		if (Company::GetNumItems() > 1) {
			for (const Company *c : Company::Iterate()) {
				if (c->index == (*Company::Iterate().begin())->index) continue;
				_test_depot_action = fmt::format("company {} goes", c->index);
				count(5, Command<Commands::CompanyControl>::Post(CompanyCtrlAction::Delete, c->index, CompanyRemoveReason::Bankrupt, ClientID::Invalid, CompanyID::Invalid()));
				return;
			}
		}
	}
	uint left = 0;
	for (const Depot *d : Depot::Iterate()) if (d->IsBuried() ? FindBuriedRailDepot(d->xy, d->buried_level) == d : IsRailDepotTile(d->xy) && !d->is_external_connection) left++;
	if (what < 10 && rail && left <= 4) what = 10;
	if (what < 10) {
		const bool sell = what >= 5;
		if (sell) {
			_test_depot_action = "sell all, before the depot goes" + where;
			if (rail) below ? Command<Commands::BuriedDepotSellAll>::Post(tile, level, id) : Command<Commands::DepotMassSell>::Post(tile, VehicleType::Train);
			else below ? Command<Commands::BuriedRoadDepotSellAll>::Post(tile, level, id) : Command<Commands::DepotMassSell>::Post(tile, VehicleType::Road);
		}
		DiagDirection dir = DiagDirection::Invalid;
		RailType rt = INVALID_RAILTYPE;
		if (rail && below) {
			const auto it = _buried_tracks.find({level, tile});
			dir = it->second.depot_facing;
			for (RailType r{}; r < RAILTYPE_END; r = static_cast<RailType>(to_underlying(r) + 1)) if (FlattenNewGRFLabel(GetRailTypeInfo(r)->label) == it->second.label) { rt = r; break; }
		} else if (rail) {
			dir = GetRailDepotDirection(tile);
			rt = GetRailType(tile);
		}
		_test_depot_action = names[sell ? 1 : 0] + where;
		bool done;
		if (below) done = rail ? Command<Commands::RemoveBuriedRailDepot>::Post(tile, level, rnd(2) == 0) : Command<Commands::RemoveBuriedRoadDepot>::Post(tile, level, rnd(2) == 0);
		else done = Command<Commands::LandscapeClear>::Post(tile);
		if (!count(sell ? 1 : 0, done) || !rail || rnd(4) == 0) return;
		_test_depot_action = names[2] + where;
		count(2, below ? Command<Commands::BuildBuriedRailDepot>::Post(tile, level, rt, dir, design) : Command<Commands::BuildRailDepot>::Post(tile, rt, dir, design, BuildRailDepotFlags{}));
		return;
	}
	if (what < 17) {
		_test_depot_action = names[3] + where;
		const TileIndex from = TileXY(std::max<int>(1, TileX(tile) - int(rnd(6))), std::max<int>(1, TileY(tile) - int(rnd(6)))), to = TileXY(std::min<uint>(Map::MaxX() - 1, TileX(tile) + rnd(6)), std::min<uint>(Map::MaxY() - 1, TileY(tile) + rnd(6)));
		bool done = false;
		if (rail) {
			std::vector<RailType> types;
			for (RailType r{}; r < RAILTYPE_END; r = static_cast<RailType>(to_underlying(r) + 1)) if (HasRailTypeAvail(owner, r)) types.push_back(r);
			if (types.empty()) return;
			const RailType r = types[rnd(static_cast<uint>(types.size()))];
			done = below ? Command<Commands::ConvertBuriedRail>::Post(to, from, to_underlying(r), level, INVALID_TRACK, false) : Command<Commands::ConvertRail>::Post(to, from, r, false);
		} else {
			std::vector<RoadType> types;
			for (RoadType r{}; r < ROADTYPE_END; r = static_cast<RoadType>(to_underlying(r) + 1)) if (HasRoadTypeAvail(owner, r)) types.push_back(r);
			if (types.empty()) return;
			const RoadType r = types[rnd(static_cast<uint>(types.size()))];
			done = below ? Command<Commands::ConvertRoadAtLevel>::Post(to, from, r, false, level) : Command<Commands::ConvertRoad>::Post(to, from, r, false);
		}
		count(3, done);
		return;
	}
	if (rnd(6) != 0) return; // Else there would soon be no train left.
	std::vector<Train *> running;
	for (Train *t : Train::Iterate()) if (t->Previous() == nullptr && !t->IsVirtual() && !t->vehstatus.Test(VehState::Crashed) && !t->IsStoppedInDepot() && t->Primary()->IsPrimaryVehicle()) running.push_back(t);
	if (running.empty()) return;
	Train *t = running[rnd(static_cast<uint>(running.size()))];
	_test_depot_action = fmt::format("train {} crashes at {} x {}", t->Primary()->unitnumber, TileX(t->tile), TileY(t->tile));
	t->Crash();
	count(4, true);
	TestTrains("a crash");
}
#include "window_gui.h"
#include "window_func.h"
#include "gfx_func.h"
extern void ShowVehicleViewWindow(const Vehicle *v);
extern void ShowOrdersWindow(const Vehicle *v);
extern void ShowTimetableWindow(const Vehicle *v);
extern void ShowSchdispatchWindow(const Vehicle *v);
extern void ShowVehicleRefitWindow(const Vehicle *v, VehicleOrderID order, Window *parent, bool auto_refit, bool is_virtual_train);
extern void ShowDepotWindow(TileIndex tile, VehicleType type);
extern void ShowBuriedDepotWindow(const Depot &depot);
extern void ShowVehicleListWindow(const Vehicle *v);
extern void ShowVehicleListWindow(CompanyID company, VehicleType vehicle_type);
extern void ShowVehicleListWindow(CompanyID company, VehicleType vehicle_type, TileIndex depot_tile);
extern void ShowBuriedDepotVehicleList(const Depot &depot);
extern void ShowCompanyGroup(CompanyID company, VehicleType vehicle_type, GroupID group);
extern void ShowBuildVehicleWindow(const TileIndex tile, const VehicleType type);
extern void ShowTemplateReplaceWindow();
extern void ShowReplaceGroupVehicleWindow(GroupID id_g, VehicleType vehicletype);
/** Somebody at the windows, while the trains change under them. An empty depot only says at the end how often. */
static void TestDepotWindows(const std::function<uint(uint)> &rnd, const Depot *depot, const std::vector<Train *> &heads, Owner owner)
{
	static uint opened = 0, clicked = 0, dragged = 0, held = 0, closed = 0;
	static bool holding = false;
	if (depot == nullptr) { Debug(misc, 0, "DEPOTS windows: {} opened, {} clicks, {} drags, {} of them held for a while, {} closed", opened, clicked, dragged, held, closed); return; }
	const auto mouse = [](Point to, bool down) {
		_cursor.delta = {to.x - _cursor.pos.x, to.y - _cursor.pos.y};
		_cursor.pos = to;
		_cursor.in_window = true;
		_left_button_down = down;
		if (!down) _left_button_clicked = false;
		HandleMouseEvents();
	};
	std::vector<Window *> open;
	for (Window *w : Window::Iterate()) {
		if (w->window_class == WindowClass::SaveLoad) { w->Close(); return; }
		if (w->window_class == WindowClass::MainWindow || w->window_class == WindowClass::MainToolbar || w->window_class == WindowClass::Statusbar || w->window_class == WindowClass::Console || w->window_class == WindowClass::News) continue;
		open.push_back(w);
	}
	/* Somewhere in a window, where no other one lies above it. In a depot mostly among the trains. */
	const auto anywhere = [&]() -> Point {
		for (uint i = 0; i < 20 && !open.empty(); i++) {
			const Window *w = open[rnd(static_cast<uint>(open.size()))];
			Rect r{w->left, w->top, w->left + w->width - 1, w->top + w->height - 1};
			if (w->window_class == WindowClass::VehicleDepot && rnd(4) != 0) {
				if (const NWidgetBase *matrix = w->GetWidget<NWidgetBase>(6); matrix != nullptr) r = {w->left + matrix->pos_x, w->top + matrix->pos_y, w->left + matrix->pos_x + int(matrix->current_x) - 1, w->top + matrix->pos_y + int(matrix->current_y) - 1};
			}
			if (w->window_class == WindowClass::TrainList && rnd(2) == 0) {
				if (const NWidgetBase *list = w->GetWidget<NWidgetBase>(WID_GL_LIST_GROUP); list != nullptr) r = {w->left + list->pos_x, w->top + list->pos_y, w->left + list->pos_x + int(list->current_x) - 1, w->top + list->pos_y + int(list->current_y) - 1};
			}
			if (r.right <= r.left || r.bottom <= r.top) continue;
			const Point pt{r.left + int(rnd(r.right - r.left + 1)), r.top + int(rnd(r.bottom - r.top + 1))};
			if (FindWindowFromPt(pt.x, pt.y) == w) return pt;
		}
		return {-1, -1};
	};
	/* Another player of the company makes groups, and deletes them while somebody drags something over them. */
	if (rnd(5) == 0) {
		std::vector<GroupID> groups;
		for (const Group *g : Group::Iterate()) if (g->owner == owner && g->vehicle_type == VehicleType::Train) groups.push_back(g->index);
		if (groups.size() < 6) Command<Commands::CreateGroup>::Post(VehicleType::Train, groups.empty() || rnd(2) == 0 ? GroupID::Invalid() : groups[rnd(static_cast<uint>(groups.size()))]);
		else Command<Commands::DeleteGroup>::Post(groups[rnd(static_cast<uint>(groups.size()))]);
	}
	AutoRestoreBackup ctrl(_ctrl_pressed, rnd(4) == 0);
	if (holding) {
		if (rnd(3) != 0) {
			_test_depot_action = "somebody drags on what is held";
			if (const Point over = anywhere(); over.x >= 0 && rnd(2) == 0) mouse(over, true);
			return;
		}
		_test_depot_action = "somebody lets go at the windows what was held";
		const Point to = anywhere();
		mouse(to.x < 0 ? _cursor.pos : to, false);
		holding = false;
		return;
	}
	const uint what = open.size() < 5 ? 0 : rnd(12);
	if (what < 3) {
		Train *t = heads.empty() ? nullptr : Train::From(heads[rnd(static_cast<uint>(heads.size()))]->Primary());
		const uint which = rnd(14);
		_test_depot_action = fmt::format("somebody opens window {}", which);
		opened++;
		if (which < 7 && (t == nullptr || !t->IsPrimaryVehicle())) return;
		switch (which) {
			case 0: case 1: ShowVehicleViewWindow(t); break;
			case 2: ShowOrdersWindow(t); break;
			case 3: ShowTimetableWindow(t); break;
			case 4: ShowSchdispatchWindow(t); break;
			case 5: ShowVehicleRefitWindow(t, INVALID_VEH_ORDER_ID, FindWindowById(WindowClass::VehicleView, t->index), false, false); break;
			case 6: ShowVehicleListWindow(t); break;
			case 7: case 8: case 9: if (depot->IsBuried()) ShowBuriedDepotWindow(*depot); else ShowDepotWindow(depot->xy, VehicleType::Train); break;
			case 10: if (depot->IsBuried()) ShowBuriedDepotVehicleList(*depot); else ShowVehicleListWindow(owner, VehicleType::Train, depot->xy); break;
			case 11: if (rnd(2) == 0) ShowVehicleListWindow(owner, VehicleType::Train); else ShowCompanyGroup(owner, VehicleType::Train, t == nullptr ? ALL_GROUP : t->group_id); break;
			case 12: if (!depot->IsBuried()) ShowBuildVehicleWindow(depot->xy, VehicleType::Train); break;
			case 13: if (rnd(2) == 0) ShowTemplateReplaceWindow(); else ShowReplaceGroupVehicleWindow(ALL_GROUP, VehicleType::Train); break;
		}
		return;
	}
	if (what == 3 && open.size() > 12) { closed++; open[rnd(static_cast<uint>(open.size()))]->Close(); return; }
	const Point from = anywhere();
	if (from.x < 0) return;
	const Window *w = FindWindowFromPt(from.x, from.y);
	const Point to = what < 8 ? from : anywhere();
	_test_depot_action = fmt::format("somebody {} in window {} at {} x {}{}", what < 8 ? "clicks" : "drags", to_underlying(w->window_class), from.x - w->left, from.y - w->top, _ctrl_pressed ? " with Ctrl" : "");
	(what < 8 ? clicked : dragged)++;
	mouse(from, false);
	mouse(from, true);
	if (what < 8 || to.x < 0) { mouse(from, false); return; }
	if (rnd(4) == 0) { held++; holding = true; return; }
	mouse(to, true);
	mouse(to, false);
}
/** A player who works in depots. */
void TestDepots()
{
	auto number = [](const char *name) { uint n = 0; for (const char *c = std::getenv(name); c != nullptr && *c >= '0' && *c <= '9'; c++) n = n * 10 + (*c - '0'); return n; };
	static const uint each_step = number("PX_DEPOTS"), last = number("PX_DEPOTS_END"), windows = number("PX_DEPOTS_WINDOWS"), rough = number("PX_DEPOTS_ROUGH");
	if (each_step == 0 || _game_mode != GameMode::Normal) return;
	if (static const bool rich = std::getenv("PX_DEPOTS_RICH") != nullptr; rich) {
		for (Company *c : Company::Iterate()) if (c->money < 100000000) c->money = 1000000000;
		return;
	}
	if (!_networking) _pause_mode = {}; // in a paused world every order is refused
	/* A player whose company has gone would no longer play. */
	if (!_networking && !Company::IsValidID(_local_company)) for (const Company *c : Company::Iterate()) { SetLocalCompany(c->index); break; }
	if (_networking) for (Company *c : Company::Iterate()) if (c->money < 100000000) c->money = 1000000000;
	if (_networking && !_network_server) return;
	static const uint loops = number("PX_DEPOTS_LOOPS");
	static const bool trials = number("PX_TRIALS") != 0;
	static uint32_t seed = 11 + 1000 * number("PX_SEED"); // Of its own: the game's random numbers stay as they would be.
	const auto rnd = [&](uint n) -> uint { seed = seed * 1664525 + 1013904223; return n == 0 ? 0 : (seed >> 8) % n; };
	if (static bool laid = false; loops != 0 && !laid && !_networking) { laid = true; TestBusLoops(rnd, loops); }
	static const uint every = number("PX_DEPOTS_EVERY");
	if (static uint step = 0; every > 1 && ++step % every != 0) return;
	static const std::vector<uint> kinds = [&]() { std::vector<uint> l; const char *c = std::getenv("PX_DEPOT_KINDS"); while (c != nullptr && *c != 0) { uint n = 0; while (*c >= '0' && *c <= '9') n = n * 10 + (*c++ - '0'); l.push_back(n); while (*c == ',') c++; } return l; }();
	static const char *names[] = {"buy a wagon", "buy an engine", "drag one", "drag with all behind", "sell one", "sell with all behind", "turn a train", "turn one wagon", "start or stop", "copy", "refit", "send to the depot",
			"replace", "template", "sell all", "start or stop all", "a train as a template would build it"};
	static std::array<std::pair<uint, uint>, std::size(names)> counts{}; // done, refused
	static uint orders = 0, strict = 0, faults = 0;
	static std::pair<TileIndex, int16_t> place{INVALID_TILE, INT16_MIN};
	static Owner owner = INVALID_OWNER;

	for (uint n = 0; n < each_step; n++) {
		if (kinds.empty() && rnd(6) == 0) { TestRoadDepots(rnd, false); continue; }
		if (trials && !_networking && rnd(60) == 0) { TestAsking(rnd); continue; }
		if (rnd(300) == 0 || place.first == INVALID_TILE) {
			std::vector<const Depot *> depots, buried;
			for (const Depot *d : Depot::Iterate()) {
				if (d->IsBuried() ? FindBuriedRailDepot(d->xy, d->buried_level) != d : !IsRailDepotTile(d->xy) || d->is_external_connection) continue;
				if (Company::IsValidID(GetDepotOwner(*d))) (d->IsBuried() ? buried : depots).push_back(d);
			}
			if (!buried.empty() && (depots.empty() || rnd(2) == 0)) depots = buried;
			if (depots.empty()) return;
			const Depot *d = depots[rnd(static_cast<uint>(depots.size()))];
			place = {d->xy, d->buried_level};
			owner = GetDepotOwner(*d);
			if (windows != 0 && !_networking && _local_company != owner) SetLocalCompany(owner);
		}
		const Depot *depot = nullptr;
		for (const Depot *d : Depot::Iterate()) if (d->xy == place.first && d->buried_level == place.second) depot = d;
		if (depot == nullptr || !Company::IsValidID(owner) || (!depot->IsBuried() && !IsRailDepotTile(depot->xy))) { place.first = INVALID_TILE; continue; }
		const TileIndex tile = depot->xy;
		const int16_t level = depot->buried_level;
		const bool below = depot->IsBuried();
		AutoRestoreBackup company(_current_company, owner);
		AutoRestoreBackup local(_local_company, owner);
		if (!_networking && Company::Get(owner)->money < 100000000) Company::Get(owner)->money = 1000000000;

		/* What stands here. */
		std::vector<Train *> parts, heads;
		for (Train *t : Train::Iterate()) {
			if (t->owner != owner || t->Previous() != nullptr || t->IsVirtual() || t->tile != tile || !t->IsStoppedInDepot() || t->flags.Test(VehicleRailFlag::ShelteredInBuriedDepot) != below) continue;
			if (below && GetShelteredBuriedRailDepot(*t) != depot) continue;
			heads.push_back(t);
			for (Train *u = t; u != nullptr; u = u->Next()) parts.push_back(u);
		}
		if (windows != 0 && rnd(windows) == 0) { TestDepotWindows(rnd, depot, heads, owner); continue; }
		if (rough != 0 && !_networking && rnd(rough) == 0) {
			const Depot *which = depot;
			if (rnd(3) == 0) { // one for road vehicles
				std::vector<const Depot *> roads;
				for (const Depot *d : Depot::Iterate()) if (!d->is_external_connection && GetDepotOwner(*d) == owner && (d->IsBuried() ? FindBuriedRoadDepot(d->xy, d->buried_level) == d : IsRoadDepotTile(d->xy))) roads.push_back(d);
				if (!roads.empty()) which = roads[rnd(static_cast<uint>(roads.size()))];
			}
			TestRoughly(rnd, which, owner, orders, last);
			continue;
		}
		uint what = kinds.empty() ? rnd(100) : 0;
		if (!kinds.empty()) what = kinds[rnd(static_cast<uint>(kinds.size()))];
		else if (what < 18) what = parts.size() > 160 ? 14 : 0;
		else if (what < 24) what = 1;
		else if (what < 50) what = 2;
		else if (what < 62) what = 3;
		else if (what < 68) what = 4;
		else if (what < 71) what = 5;
		else if (what < 77) what = 6;
		else if (what < 81) what = 7;
		else if (what < 86) what = 8;
		else if (what < 88) what = 9;
		else if (what < 91) what = 10;
		else if (what < 93) what = 11;
		else if (what < 95) what = 12;
		else if (what < 97) what = 13;
		else if (what < 98) what = rnd(4) == 0 ? 14 : 2;
		else if (what < 99) what = 15;
		else what = 16;

		Train *v = parts.empty() ? nullptr : parts[rnd(static_cast<uint>(parts.size()))];
		Train *head = heads.empty() ? nullptr : heads[rnd(static_cast<uint>(heads.size()))];
		const auto chain = [](const Train *t) { std::vector<VehicleID> l; if (t != nullptr) for (const Train *u = t->First(); u != nullptr && l.size() < 4000; u = u->Next()) l.push_back(u->index); return l; };
		const auto text = [](const std::vector<VehicleID> &l) {
			std::string t;
			for (VehicleID id : l) {
				const Train *u = Train::GetIfValid(id);
				t += u == nullptr ? fmt::format(" {}!", id) : fmt::format(" {}{}{}{}", id, u->IsEngine() ? "E" : "", u->IsArticulatedPart() ? "a" : "", u->IsRearDualheaded() ? "r" : "");
				if (u != nullptr && u->HasUnitMain() && u->GetUnitMain() != u) t += fmt::format("({})", u->GetUnitMain()->index);
			}
			return t;
		};
		const auto wrong = [&](std::string t) { if (++faults <= 60) Debug(misc, 0, "DEPOTS order {}: {} {}", orders, _test_depot_action, t); };
		/* The wagon that somebody clicks: all its parts, wherever its base stands. */
		const auto block = [](const Train *u, bool with_all_behind) {
			std::vector<VehicleID> all, l;
			const Train *front = u;
			while (!u->IsMultiheaded() && front->Previous() != nullptr && front->Previous()->GetUnitMain() == u->GetUnitMain()) front = Train::From(front->Previous());
			for (const Train *w = front; w != nullptr && (with_all_behind || w->GetUnitMain() == u->GetUnitMain()); w = w->Next()) { l.push_back(w->index); if (!with_all_behind && u->IsMultiheaded()) break; }
			return l;
		};
		const auto has_dual = [&](const std::vector<VehicleID> &l) { for (VehicleID id : l) if (Train::Get(id)->IsMultiheaded()) return true; return false; };
		const auto without = [](std::vector<VehicleID> from, const std::vector<VehicleID> &gone) { std::erase_if(from, [&](VehicleID id) { return std::find(gone.begin(), gone.end(), id) != gone.end(); }); return from; };

		bool done = false;
		_test_depot_action = fmt::format("{} at {} x {} level {}", names[what], TileX(tile), TileY(tile), below ? level : -9999);
		std::vector<std::pair<std::vector<VehicleID>, const char *>> expected; // trains as they have to look afterwards
		std::vector<std::pair<std::vector<VehicleID>, const char *>> unchanged; // and if the order is refused
		std::vector<VehicleID> sold;
		switch (what) {
			case 0: case 1: {
				static std::array<std::vector<EngineID>, 2> engines[MAX_COMPANIES];
				static std::array<uint, MAX_COMPANIES> refreshed{};
				auto &mine = engines[owner.base()];
				if (refreshed[owner.base()]++ % 2000 == 0) {
					for (auto &l : mine) l.clear();
					for (const Engine *e : Engine::IterateType(VehicleType::Train)) if (e->IsEnabled() && IsEngineBuildable(e->index, VehicleType::Train, owner)) mine[e->VehInfo<RailVehicleInfo>().railveh_type == RailVehicleType::Wagon ? 0 : 1].push_back(e->index);
				}
				auto &list = mine[what];
				/* A few kinds at a time, as somebody buys who puts a train together. */
				static uint favourite[2] = {0, 0};
				if (list.empty()) break;
				for (uint i = 0; i < 6 && !done; i++) {
					if (rnd(4) == 0 || i > 1) favourite[what] = rnd(static_cast<uint>(list.size()));
					const EngineID engine = list[favourite[what] % list.size()];
					const CargoType cargo = rnd(5) == 0 ? static_cast<CargoType>(rnd(NUM_CARGO)) : INVALID_CARGO;
					const bool free_wagons = rnd(3) == 0;
					done = below ? Command<Commands::BuildBuriedRailVehicle>::Post(tile, level, depot->index, engine, free_wagons, cargo, ClientID::Invalid) : Command<Commands::BuildVehicle>::Post(tile, engine, free_wagons, cargo, ClientID::Invalid);
				}
			} break;
			case 2: case 3: if (v != nullptr) {
				const bool all = what == 3;
				Train *to = rnd(6) == 0 ? nullptr : parts[rnd(static_cast<uint>(parts.size()))];
				if (rnd(3) == 0) to = head->Last(); // to the end of a train, as it is done most
				const auto from = chain(v), onto = to == nullptr ? std::vector<VehicleID>{} : chain(to), moved = block(v, all);
				_test_depot_action += fmt::format(": {} behind {}; from{}; onto{}", v->index, to == nullptr ? -1 : int(to->index.base()), text(from), text(onto));
				unchanged.push_back({from, "the train it stood in"});
				if (to != nullptr) unchanged.push_back({onto, "the train it was to go to"});
				if (!has_dual(from) && (to == nullptr || !has_dual(onto))) {
					const bool same = to != nullptr && to->First() == v->First();
					const auto rest = without(from, moved);
					if (to == nullptr) {
						/* As in the original game, a wagon that is dropped on an empty row joins a row of loose wagons of its kind, and that can be its own. */
						bool one_kind = !v->IsEngine();
						for (VehicleID id : from) if (Train::Get(id)->engine_type != v->engine_type) one_kind = false;
						if (!rest.empty() && !one_kind) expected.push_back({rest, "what stays"});
					} else if (same && (all || std::find(moved.begin(), moved.end(), to->index) != moved.end())) {
						expected.push_back({from, "a train within which nothing can move"});
					} else {
						std::vector<VehicleID> l = same ? rest : onto;
						const auto at = block(to, false);
						l.insert(std::find(l.begin(), l.end(), at.back()) + 1, moved.begin(), moved.end());
						expected.push_back({l, "the train it went to"});
						if (!same && !rest.empty()) expected.push_back({rest, "what stays"});
					}
				}
				done = Command<Commands::MoveRailVehicle>::Post(tile, v->index, to == nullptr ? VehicleID::Invalid() : to->index, all ? MoveRailVehicleFlags::MoveChain : MoveRailVehicleFlags::None);
			} break;
			case 4: case 5: if (v != nullptr) {
				const bool all = what == 5;
				const auto from = chain(v);
				_test_depot_action += fmt::format(": {}; from{}", v->index, text(from));
				unchanged.push_back({from, "the train it stood in"});
				if (!has_dual(from)) {
					sold = block(v, all);
					const auto rest = without(from, sold);
					if (!rest.empty()) expected.push_back({rest, "what stays"});
				}
				done = Command<Commands::SellVehicle>::Post(tile, v->index, all ? SellVehicleFlags::SellChain : rnd(3) == 0 ? SellVehicleFlags::BackupOrder : SellVehicleFlags::None, ClientID::Invalid);
			} break;
			case 6: if (rnd(2) == 0) {
				std::vector<const Train *> away;
				for (const Train *t : Train::Iterate()) if (t->owner == owner && t == t->Primary() && t->IsPrimaryVehicle() && !t->IsVirtual() && !t->IsStoppedInDepot() && !t->vehstatus.Test(VehState::Crashed)) for (uint k = t->current_order.IsType(OT_GOTO_DEPOT) ? 6 : 1; k > 0; k--) away.push_back(t);
				if (away.empty()) break;
				const Train *t = away[rnd(static_cast<uint>(away.size()))];
				_test_depot_action += fmt::format(": train on its way{}", text(chain(t)));
				done = Command<Commands::ReverseTrainDirection>::Post(t->tile, t->index, false);
			} else if (head != nullptr) {
				_test_depot_action += fmt::format(": train{}", text(chain(head)));
				done = Command<Commands::ReverseTrainDirection>::Post(tile, head->Primary()->index, false);
			} break;
			case 7: if (v != nullptr) {
				_test_depot_action += fmt::format(": {}; in{}", v->index, text(chain(v)));
				unchanged.push_back({chain(v), "its train"});
				expected = unchanged;
				done = Command<Commands::ReverseTrainDirection>::Post(tile, v->index, true);
			} break;
			case 8: if (head != nullptr) {
				_test_depot_action += fmt::format(": train{}", text(chain(head)));
				done = Command<Commands::StartStopVehicle>::Post(tile, head->Primary()->index, false);
			} break;
			case 9: if (head != nullptr) {
				_test_depot_action += fmt::format(": train{}", text(chain(head)));
				done = below ? Command<Commands::CloneBuriedRailVehicle>::Post(tile, level, depot->index, head->Primary()->index, rnd(2) == 0) : Command<Commands::CloneVehicle>::Post(tile, head->Primary()->index, rnd(2) == 0);
			} break;
			case 10: if (v != nullptr) {
				_test_depot_action += fmt::format(": {}; in{}", v->index, text(chain(v)));
				done = Command<Commands::RefitVehicle>::Post(tile, v->index, static_cast<CargoType>(rnd(NUM_CARGO)), 0, false, rnd(2) == 0, rnd(3) == 0 ? 0 : 1 + rnd(4));
			} break;
			case 11: {
				std::vector<const Train *> away;
				for (const Train *t : Train::Iterate()) if (t->owner == owner && t->IsPrimaryVehicle() && !t->IsVirtual() && !t->IsStoppedInDepot() && !t->vehstatus.Test(VehState::Crashed)) away.push_back(t);
				if (away.empty()) break;
				const Train *t = away[rnd(static_cast<uint>(away.size()))];
				_test_depot_action += fmt::format(": train {}", t->index);
				done = below ? Command<Commands::SendTrainToBuriedDepot>::Post(tile, level, depot->index, t->index, false) : Command<Commands::SendVehicleToDepot>::Post(t->index, DepotCommandFlags{}, INVALID_TILE);
			} break;
			case 12: if (v != nullptr) {
				std::vector<EngineID> engines;
				for (const Engine *e : Engine::IterateType(VehicleType::Train)) if (e->IsEnabled() && IsEngineBuildable(e->index, VehicleType::Train, owner)) engines.push_back(e->index);
				if (engines.empty()) break;
				for (uint i = 0; i < 12 && !done; i++) done = Command<Commands::SetAutoreplace>::Post(ALL_GROUP, v->engine_type, engines[rnd(static_cast<uint>(engines.size()))], false);
				if (!done) break;
				_test_depot_action += fmt::format(": engine {}; in{}", v->engine_type, text(chain(v)));
				const EngineID old = v->engine_type;
				done = below ? Command<Commands::BuriedDepotMassAutoreplace>::Post(tile, level, depot->index) : Command<Commands::DepotMassAutoreplace>::Post(tile, VehicleType::Train);
				Command<Commands::SetAutoreplace>::Post(ALL_GROUP, old, EngineID::Invalid(), false);
			} break;
			case 13: if (head != nullptr) {
				_test_depot_action += fmt::format(": train{}", text(chain(head)));
				std::vector<const TemplateVehicle *> templates;
				for (const TemplateVehicle *t : TemplateVehicle::Iterate()) if (t->Prev() == nullptr && t->owner == owner) templates.push_back(t);
				if (templates.size() < 6) { done = Command<Commands::CloneTemplateFromTrain>::Post(head->Primary()->index); break; }
				const TemplateVehicle *t = templates[rnd(static_cast<uint>(templates.size()))];
				if (rnd(5) == 0) { done = Command<Commands::DeleteTemplateVehicle>::Post(t->index); break; }
				if (!head->Primary()->IsPrimaryVehicle()) break;
				const GroupID group = head->Primary()->group_id;
				if (rnd(2) == 0) Command<Commands::ChangeTemplateFlag>::Post(t->index, static_cast<TemplateReplacementFlag>(rnd(4)), rnd(2) == 0);
				if (!Command<Commands::IssueTemplateReplacement>::Post(group, t->index)) break;
				done = Command<Commands::TemplateReplaceVehicle>::Post(head->Primary()->index);
				Command<Commands::DeleteTemplateReplacement>::Post(group);
			} break;
			case 14: done = below ? Command<Commands::BuriedDepotSellAll>::Post(tile, level, depot->index) : Command<Commands::DepotMassSell>::Post(tile, VehicleType::Train); break;
			case 15: done = below ? Command<Commands::BuriedDepotStartStop>::Post(tile, level, depot->index, rnd(3) == 0) : Command<Commands::MassStartStop>::Post(tile, rnd(3) == 0, false, VehicleListIdentifier(VehicleListType::Depot, VehicleType::Train, owner), INVALID_CARGO); break;
			case 16: {
				std::vector<const TemplateVehicle *> templates;
				for (const TemplateVehicle *t : TemplateVehicle::Iterate()) if (t->Prev() == nullptr && t->owner == owner) templates.push_back(t);
				if (!below && !templates.empty()) done = Command<Commands::CloneVehicleFromTemplate>::Post(tile, templates[rnd(static_cast<uint>(templates.size()))]->index);
			} break;
		}
		if (_networking) {
			(done ? counts[what].first : counts[what].second)++;
			if (++orders % 500 == 0) Debug(misc, 0, "DEPOTS {} orders sent, {} sorted out before", orders, std::accumulate(counts.begin(), counts.end(), 0U, [](uint sum, const auto &c) { return sum + c.second; }));
			continue;
		}

		/* The clicked wagons moved, and nothing else. */
		if (what >= 2 && what <= 7) {
			const auto &look = done ? expected : unchanged;
			if (!look.empty()) strict++;
			for (const auto &[l, which] : look) {
				const Train *t = Train::GetIfValid(l.front());
				const auto now = chain(t);
				if (now != l) { wrong(fmt::format("| {}, but {} is{}, and has to be{}", done ? "done" : "refused", which, text(now), text(l))); break; }
			}
			if (done) for (VehicleID id : sold) if (Vehicle::GetIfValid(id) != nullptr) { wrong(fmt::format("| {} is still there", id)); break; }
		}
		orders++;
		(done ? counts[what].first : counts[what].second)++;
	}
	if (last != 0 && orders >= last) {
		std::string t;
		for (uint i = 0; i < std::size(names); i++) if (counts[i].first + counts[i].second != 0) t += fmt::format("{} {}{}", t.empty() ? "" : ", ", names[i], counts[i].first) + fmt::format(" ({})", counts[i].second);
		Debug(misc, 0, "DEPOTS the end: {} orders, {} of them compared part by part, {} times something else moved. Done (refused): {}", orders, strict, faults, t);
		TestRoadDepots(rnd, true);
		if (trials) Debug(misc, 0, "TRIALS {} looked at, {} changed the world; {} answers of ticket offices were kept in it", _trials, _trials_wrong, [] { size_t n = 0; for (const Station *st : Station::Iterate()) n += st->passenger_misses.size(); return n; }());
		if (windows != 0) TestDepotWindows(rnd, nullptr, {}, owner);
		if (rough != 0) TestRoughly(rnd, nullptr, owner, orders, last);
		if (const char *name = std::getenv("PX_DEPOTS_SAVE"); name != nullptr) {
			SaveOrLoad(name, SaveLoadOperation::Save, DetailedFileType::GameFile, Subdirectory::Save, false);
			Debug(misc, 0, "DEPOTS the world is saved as {}", name);
		}
		_exit_game = true;
	}
}
''')
sub("src/cachecheck.cpp", '''		cargo.Add(v->index.base());
		cargo.Add(v->cargo.TotalCount());
''', '''		if (v->type == VehicleType::Road) { // PXTRAINS
			const RoadVehPathCache *path = RoadVehicle::From(v)->cached_path.get();
			const uint steps = path == nullptr ? 0 : path->size();
			vehicles.Add(steps);
			if (steps != 0) vehicles.Add(path->layout_ctr);
			for (uint i = 0; i < steps; i++) {
				const uint at = (path->start + i) & RV_PATH_CACHE_SEGMENT_MASK;
				vehicles.Add(path->tile[at]);
				vehicles.Add(path->td[at]);
				vehicles.AddSigned(path->level[at]);
			}
		}
		cargo.Add(v->index.base());
		cargo.Add(v->cargo.TotalCount());
''')
sub("src/cachecheck.cpp", '''	DerivedStateDigest digest;
	digest.triggers = triggers.Finish();
''', '''	for (const auto &[owner, claim] : _underground_reservations.Claims()) { // PXTRAINS
		vehicles.Add(owner.base());
		vehicles.Add(claim.end - claim.first);
		vehicles.Add(claim.suffix_discarded);
		vehicles.Add(claim.joined_exit);
		for (size_t i = claim.first; i < claim.route.size(); i++) {
			vehicles.Add(claim.route[i].tile);
			vehicles.Add(claim.route[i].direction);
			vehicles.AddSigned(claim.route[i].entry_level);
			vehicles.AddSigned(claim.route[i].exit_level);
		}
	}
	DerivedStateDigest digest;
	digest.triggers = triggers.Finish();
''')
sub("src/cachecheck.cpp", '''#include "tunnelbridge.h"
#include "vehicle_base.h"
''', '''#include "tunnelbridge.h"
#include "underground_reservation.h" // PXTRAINS
#include "vehicle_base.h"
''')
sub("src/openttd.cpp", '''	/* What is played back has these pauses in it. */
''', '''	{ // PXTRAINS
		static const uint every = [] { uint n = 0; for (const char *c = std::getenv("PX_TRAINS_TICK"); c != nullptr && *c != 0; c++) n = n * 10 + (*c - '0'); return n; }();
		static uint step = 0;
		if (every != 0 && ++step % every == 0) { extern void TestTrains(std::string_view after); TestTrains("a step"); }
		extern void TestDepots();
		if (!HasModalProgress()) TestDepots();
	}
	/* What is played back has these pauses in it. */
''')
print("undone" if undo else "done")

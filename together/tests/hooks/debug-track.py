#!/usr/bin/env python3
"""Trials of booked track for version 5.4, never in a program that is handed out. After debug-windows.py, debug-network.py or alone. Usage: <this> <source folder> [undo]
Console commands:
  held                 every booked piece of track in the world that no train holds
  line <track> <x> <y> <tiles> <what> <engine> <wagon> <number of wagons>
                       two stations far apart, one line, one train, no signals. what is a sum of 1 tunnel, 2 bridge, 4 passage below ground, 8 a second track beside a part of it, 16 depots along the line, 32 a second train,
                       256 two passages below ground, mouth to mouth, 512 path signals in the passages
  rob <every> <what> [<seed>]
                       about every so many steps something happens to one of the lines. what is a sum of
                       1 stop or start, 2 turn round, 4 to the depot, 8 next order, 16 drive on without waiting, 32 take out a piece of track, 64 another kind of track, 128 path signals, 256 a point and a dead end, 512 tunnel and bridge away, 1024 a piece of platform away, 2048 a depot away, 4096 sold in the depot and another one bought, 8192 a piece of the track below ground away
  world <every> <what> [<seed>]     the same robot on all trains of a saved game: 1 stop or start, 2 turn, 4 to the depot, 8 next order, 16 drive on, 32 take a piece of its way out, 64 another kind of track, 128 path signals
  robstat              what was done and found
  at <step> <command>  a command of the console later, at this step of the robot;    act <line> <what>      one such thing now, for a precise script
  who, around <x1> <y1> <x2> <y2>       every train with its way; the rail there, booked pieces in brackets, also below ground
  calm                 the robot stops, all is repaired, the trains are started: from now on every train has to come round"""
import sys
undo = "undo" in sys.argv; root = sys.argv[1]
OLD = "GetBookedWayAboveGround" not in open(root + "/src/pbs.h", encoding="utf-8").read()      # the source of version 5.3, to compare: it lacks this function
WAY = """struct BookedRailPiece { TileIndex tile; Trackdir trackdir; int end; };
static std::vector<BookedRailPiece> GetBookedWayAboveGround(const Train *v)
{
	std::vector<BookedRailPiece> way; const Train *f = v->GetMovingFront(); if (IsTrainInUndergroundLayer(f) || !IsValidTrackdir(f->GetVehicleTrackdir())) return way;
	CFollowTrackRail ft(v->owner, v->GetIndirectCompatibleRailTypes()); TileIndex tile = f->tile; Trackdir td = f->GetVehicleTrackdir(); int end = 8;
	for (int i = 0; i < 4096; i++) { way.push_back({tile, td, end}); if (!ft.FollowReservationStep(tile, td, v)) break; const TrackdirBits b = ft.new_td_bits & TrackBitsToTrackdirBits(GetReservedTrackbits(ft.new_tile)); if (!HasExactlyOneBit(b)) break; tile = ft.new_tile; td = FindFirstTrackdir(b); end += 16; }
	return way;
}
"""
def sub(path, a, b, n=1):
    b = b.replace("@WAY@", WAY if OLD else "")
    p = root + "/" + path; s = open(p, encoding="utf-8").read()
    if undo: a, b = b, a
    assert s.count(a) == n, (path, s.count(a), a[:70]); open(p, "w", encoding="utf-8").write(s.replace(a, b))
sub("src/vehicle.cpp", '''	if (!_vehicles_to_pay_repair.empty()) RecordSyncEvent(NSRE_VEH_REPAIR);
	RVTransportSetVehicleTick(false);
	_vehicles_to_pay_repair.clear();
''', '''	if (!_vehicles_to_pay_repair.empty()) RecordSyncEvent(NSRE_VEH_REPAIR);
	RVTransportSetVehicleTick(false);
	_vehicles_to_pay_repair.clear();
	extern void PxTrackStep();
	PxTrackStep();
''')
sub("src/console_cmds.cpp", '''static bool ConDumpRoadTypes(std::span<std::string_view> argv)
''', '''#include "newgrf_railtype.h"
#include "newgrf_station.h"
#include "train.h"
#include "train_cmd.h"
#include "vehicle_cmd.h"
#include "order_cmd.h"
#include "order_base.h"
#include "terraform_cmd.h"
#include "landscape_cmd.h"
#include "clear_map.h"
#include "rail_cmd.h"
#include "rail_map.h"
#include "station_cmd.h"
#include "station_map.h"
#include "tunnelbridge_cmd.h"
#include "tunnelbridge_map.h"
#include "bridge.h"
#include "underground_rail.h"
#include "underground_reservation.h"
#include "company_base.h"
#include "industry.h"
#include "town.h"
#include "town_cmd.h"
#include "genworld.h"
#include "console_internal.h"
#include "company_func.h"
#include "depot_base.h"
#include "depot_map.h"
#include "engine_base.h"
#include "pbs.h"
#include "date_func.h"
#include "ai/ai.hpp"
#include "signal_func.h"
#include "vehicle_func.h"
#include "pathfinder/follow_track.hpp"
#include <deque>
@WAY@static uint PxTrackNumber(std::string_view s) { uint n = 0; for (char c : s) n = n * 10 + (c - '0'); return n; }
using PxPiece = std::pair<uint32_t, uint8_t>;
struct PxTrackHeld {
	std::map<PxPiece, uint32_t> by; // which train holds a piece, the first one found

	void Hold(TileIndex t, Track tr, const Train *v) { this->by.try_emplace({t.base(), (uint8_t)tr}, v->Primary()->index.base()); }

	/* A platform, a tunnel and a bridge are held as a whole. */
	void Whole(TileIndex t, Track tr, const Train *v)
	{
		this->Hold(t, tr, v);
		if (HasStationTileRail(t)) {
			for (Trackdir td : {TrackToTrackdir(tr), ReverseTrackdir(TrackToTrackdir(tr))}) {
				const RailPlatformPosition from{t, td};
				for (auto p = from.Next(); IsValidTile(p.tile) && p.IsContinuationOf(from); p = p.Next()) this->Hold(p.tile, p.GetTrack(), v);
			}
		}
		if (IsRailTunnelBridgeTile(t) && IsTrackAcrossTunnelBridge(t, tr)) this->Crossing(t, v);
	}

	void Crossing(TileIndex t, const Train *v)
	{
		for (TileIndex e : {t, GetOtherTunnelBridgeEnd(t)}) for (Track a : SetTrackBitIterator(GetAcrossTunnelBridgeTrackBits(e))) this->Hold(e, a, v);
	}

	void Ahead(const Train *v, TileIndex tile, Trackdir td, bool from_below)
	{
		CFollowTrackRail ft(v->owner, v->GetIndirectCompatibleRailTypes());
		std::set<std::pair<uint32_t, uint8_t>> seen;
		if (!from_below && (GetReservedTrackbits(tile) & TrackToTrackBits(TrackdirToTrack(td))) == TRACK_BIT_NONE && !IsRailDepotTile(tile)) return;
		while (seen.insert({tile.base(), (uint8_t)td}).second) {
			if (!(from_below ? ft.FollowFromUndergroundExit(tile, TrackdirToExitdir(td)) : ft.FollowReservationStep(tile, td, v))) break;
			from_below = false;
			const TrackdirBits bits = ft.new_td_bits & TrackBitsToTrackdirBits(GetReservedTrackbits(ft.new_tile));
			if (ft.is_station) {
				auto p = RailPlatformPosition{ft.new_tile, FindFirstTrackdir(ft.new_td_bits)}.Reverse();
				for (int i = 0; i < ft.tiles_skipped; ++i) { p = p.Next(); if (HasReservedTracks(p.tile, TrackToTrackBits(p.GetTrack()))) this->Whole(p.tile, p.GetTrack(), v); }
			}
			if (bits == TRACKDIR_BIT_NONE) break;
			for (Trackdir b : SetTrackdirBitIterator(bits)) this->Whole(ft.new_tile, TrackdirToTrack(b), v);
			tile = ft.new_tile;
			td = FindFirstTrackdir(bits);
			if (IsRailDepotTile(tile)) break;
			if (IsPlainRailTile(tile) && HasSignalOnTrackdir(tile, td) && !IsPbsSignal(GetSignalType(tile, TrackdirToTrack(td)))) break;
		}
	}

	void Train_(const Train *v)
	{
		for (const Train *u = v->First(); u != nullptr; u = u->Next()) {
			if (u->IsVirtualOrCarried() || !IsValidTile(u->tile)) continue;
			if (u->track == TRACK_BIT_DEPOT) { if (IsRailDepotTile(u->tile)) for (Track t : SetTrackBitIterator(GetTrackBits(u->tile))) this->Hold(u->tile, t, v); continue; }
			if (IsTrainInUndergroundLayer(u)) continue;
			if (u->track & TRACK_BIT_WORMHOLE) { if (IsRailTunnelBridgeTile(u->tile)) this->Crossing(u->tile, v); continue; }
			for (Track t : SetTrackBitIterator(u->track & TRACK_BIT_MASK)) this->Whole(u->tile, t, v);
		}
		const Train *f = v->GetMovingFront();
		if (IsValidTile(f->tile) && IsValidTrackdir(f->GetVehicleTrackdir())) this->Ahead(v, f->tile, f->GetVehicleTrackdir(), false);
		const auto claim = _underground_reservations.Claims().find(v->index);
		if (claim != _underground_reservations.Claims().end()) {
			for (size_t i = claim->second.first; i < claim->second.end; i++) {
				const auto &step = claim->second.route[i];
				if (IsBuriedPortalExit(step) && claim->second.HasJoinedExit(step.tile)) this->Ahead(v, step.tile, step.direction, true);
			}
		}
	}
};
static std::string PxTrackWhere(TileIndex t) { return fmt::format("{},{}{}", TileX(t), TileY(t), IsRailDepotTile(t) ? " depot" : HasStationTileRail(t) ? " platform" : IsTileType(t, TileType::TunnelBridge) ? (IsTunnel(t) ? " tunnel" : " bridge") : ""); }
static bool ConPxHeld(std::span<std::string_view>)
{
	PxTrackHeld h;
	uint trains = 0, booked = 0, left = 0;
	for (const Train *t : Train::Iterate()) if (t->IsPrimaryVehicle() && !t->IsVirtualOrCarried() && !t->vehstatus.Test(VehState::Crashed)) { trains++; h.Train_(t); }
	for (const Train *t : Train::Iterate()) if (t->vehstatus.Test(VehState::Crashed) && t->First() == t) h.Train_(t);
	std::map<uint32_t, uint> row;
	for (TileIndex t(0); t < Map::Size(); ++t) {
		for (Track tr : SetTrackBitIterator(GetReservedTrackbits(t))) {
			booked++;
			if (h.by.contains({t.base(), (uint8_t)tr})) continue;
			const Train *who = GetTrainForReservation(t, tr);
			if (left++ < 400) Debug(misc, 0, "LEFT {} track {} owner {} kind {} the program finds {}", PxTrackWhere(t), (uint)tr, (uint)GetTileOwner(t).base(), (uint)GetTileRailTypeByTrack(t, tr), who == nullptr ? std::string("nobody") : fmt::format("train {} at {},{}", who->index, who->x_pos / 16, who->y_pos / 16));
		}
	}
	Debug(misc, 0, "HELD trains {} booked pieces {} held by nobody {} | braking {} signals and settings: reserve_paths {} drive through depots {}", trains, booked, left, (uint)_settings_game.vehicle.train_braking_model, _settings_game.pf.reserve_paths, _settings_game.vehicle.drive_through_train_depot);
	return true;
}

static bool ConPxAround(std::span<std::string_view> argv) // around <x1> <y1> <x2> <y2>: rail above and below ground, booked track in brackets
{
	if (argv.size() < 5) return false;
	for (uint y = PxTrackNumber(argv[2]); y <= PxTrackNumber(argv[4]); y++) {
		std::string s;
		for (uint x = PxTrackNumber(argv[1]); x <= PxTrackNumber(argv[3]); x++) {
			const TileIndex t = TileXY(x, y); std::string e; const TrackBits booked = GetReservedTrackbits(t);
			if (IsRailDepotTile(t)) e = fmt::format("DEPOT-gate{}", (uint)to_underlying(GetRailDepotDirection(t)));
			else if (IsPlainRailTile(t)) { e = fmt::format("t{}", (uint)GetTrackBits(t)); if (HasSignals(t)) e += fmt::format("signal{:x}", (uint)GetPresentSignals(t)); }
			else if (HasStationTileRail(t)) e = fmt::format("P{}", GetStationIndex(t));
			else if (IsRailTunnelBridgeTile(t)) e = fmt::format("{}-to-{},{}{}", IsTunnel(t) ? "TUNNEL" : "BRIDGE", TileX(GetOtherTunnelBridgeEnd(t)), TileY(GetOtherTunnelBridgeEnd(t)), IsTunnelBridgeWithSignalSimulation(t) ? "signals" : "");
			else if (IsLevelCrossingTile(t)) e = "crossing";
			if (_unfinished_portals.contains(t)) e += "PORTAL";
			for (int z = -40; z < 40; z++) if (const auto b = _buried_tracks.find({z, t}); b != _buried_tracks.end()) e += fmt::format("below{}:{}", z, (uint)b->second.bits);
			if (e.empty()) continue;
			s += fmt::format(" {}:{}{}{}/k{}o{}", x, booked == TRACK_BIT_NONE ? "" : "[", e, booked == TRACK_BIT_NONE ? "" : fmt::format("={}]", (uint)booked), IsPlainRailTile(t) || IsRailDepotTile(t) || HasStationTileRail(t) ? (uint)GetRailType(t) : 99, (uint)GetTileOwner(t).base());
		}
		if (!s.empty()) Debug(misc, 0, "ROW {}:{}", y, s);
	}
	return true;
}
static bool ConPxWho(std::span<std::string_view>) // every train: where, what it wants, how far its way is booked, above and below ground
{
	for (const Train *t : Train::Iterate()) {
		if (!t->IsPrimaryVehicle()) continue;
		const Train *f = t->GetMovingFront(), *b = t->GetMovingBack(); std::string s; uint n = 0, len = 0; for (const Train *u = t->First(); u != nullptr; u = u->Next()) { n++; len += u->gcache.cached_veh_length; }
		for (const Order *o : t->Orders()) s += fmt::format(" {}:{}", (uint)o->GetType(), o->GetDestination().base());
		s += fmt::format(" | now {}:{} to tile {},{}", (uint)t->current_order.GetType(), t->current_order.GetDestination().base(), IsValidTile(t->dest_tile) ? TileX(t->dest_tile) : 0, IsValidTile(t->dest_tile) ? TileY(t->dest_tile) : 0);
		s += fmt::format(" | front {},{},{} tile {},{} track {:x} dir {} back {},{} speed {}{}{}{}", f->x_pos / 16, f->y_pos / 16, f->z_pos, TileX(f->tile), TileY(f->tile), (uint)f->track, (uint)to_underlying(f->GetMovingDirection()), b->x_pos / 16, b->y_pos / 16, t->cur_speed, t->vehstatus.Test(VehState::Stopped) ? " stopped" : "", t->flags.Test(VehicleRailFlag::Stuck) ? " waits" : "", t->flags.Test(VehicleRailFlag::Reversed) ? " reversed" : "");
		if (t->lookahead != nullptr) s += fmt::format(" | way to {},{} td {} pos {} of {}", TileX(t->lookahead->reservation_end_tile), TileY(t->lookahead->reservation_end_tile), (uint)t->lookahead->reservation_end_trackdir, t->lookahead->current_position, t->lookahead->reservation_end_position);
		const auto c = _underground_reservations.Claims().find(t->index);
		if (c != _underground_reservations.Claims().end()) { s += fmt::format(" | below {} to {} of {} joined {}", c->second.first, c->second.end, c->second.route.size(), c->second.joined_exit == INVALID_TILE ? std::string("-") : fmt::format("{},{}", TileX(c->second.joined_exit), TileY(c->second.joined_exit))); for (const auto &step : c->second.route) s += fmt::format(" {},{}@{}/{}", TileX(step.tile), TileY(step.tile), step.entry_level, step.exit_level); }
		Debug(misc, 0, "WHO train {} owner {} parts {} length {}/16 kind of drive {} | orders{}", t->index, (uint)t->owner.base(), n, len, (uint)t->railtypes.base(), s);
	}
	return true;
}

static bool ConPxDepots(std::span<std::string_view>) // every rail depot above ground: where, whose, kind of track, and whether its gate is joined to a track
{
	for (const Depot *d : Depot::Iterate()) {
		if (d->IsBuried()) { Debug(misc, 0, "SHED {} below ground at {},{} level {}", d->index, TileX(d->xy), TileY(d->xy), d->buried_level); continue; }
		if (!IsRailDepotTile(d->xy)) continue;
		const DiagDirection gate = GetRailDepotDirection(d->xy); const TileIndex front = TileAddByDiagDir(d->xy, gate);
		Debug(misc, 0, "SHED {} at {},{} owner {} kind {} gate {} in front: {} tracks {} that reach it {}", d->index, TileX(d->xy), TileY(d->xy), (uint)GetTileOwner(d->xy).base(), (uint)GetRailType(d->xy), (uint)to_underlying(gate), IsPlainRailTile(front) ? "track" : IsRailDepotTile(front) ? "depot" : "other",
				IsPlainRailTile(front) ? (uint)GetTrackBits(front) : 0, IsPlainRailTile(front) ? (uint)(GetTrackBits(front) & DiagdirReachesTracks(gate)) : 0);
	}
	return true;
}
static bool ConPxSend(std::span<std::string_view> argv) // send <train>: the button "to the depot"; send <train> turn | stop
{
	if (argv.size() < 2) return false;
	Train *t = Train::GetIfValid(VehicleID{(uint32_t)PxTrackNumber(argv[1])}); if (t == nullptr) return false;
	AutoRestoreBackup cur_company(_current_company, CompanyID{t->owner});
	const DoCommandFlags go{DoCommandFlag::Execute};
	const std::string_view what = argv.size() > 2 ? argv[2] : "depot";
	const CommandCost r = what == "turn" ? Command<Commands::ReverseTrainDirection>::Do(go, t->index, false) : what == "stop" ? Command<Commands::StartStopVehicle>::Do(go, t->index, false) : Command<Commands::SendVehicleToDepot>::Do(go, t->index, DepotCommandFlags{}, INVALID_TILE);
	const Train *f = t->GetMovingFront();
	Debug(misc, 0, "SEND train {} {}: {} | is at {},{} with {} km/h, goes to {}, way booked to {}", t->index, what, r.Succeeded() ? "done" : GetString(r.GetErrorMessage()), f->x_pos / 16, f->y_pos / 16, t->cur_speed, IsValidTile(t->dest_tile) ? PxTrackWhere(t->dest_tile) : "nowhere",
			t->lookahead == nullptr ? std::string("-") : PxTrackWhere(t->lookahead->reservation_end_tile));
	return true;
}

struct PxLine {
	uint x, y, end; RailType rt; VehicleID train = VehicleID::Invalid();
	StationID near_id = StationID::Invalid(), far_id = StationID::Invalid();
	std::vector<uint> plain;                                       // where there is plain track on the line
	std::vector<TileIndex> depots;
	std::vector<uint> below; int level = 0;                        // the track of the passages below ground
	std::vector<std::pair<std::string, std::function<bool()>>> broken; // what was taken away, and how it is built again
	std::vector<std::pair<TileIndex, std::function<bool()>>> works; // tunnels and bridges: a head, and how it is built again
	std::map<VehicleID, std::pair<uint32_t, uint64_t>> still; // where a train stands, and since when
	uint engine = 0, wagon = 0, wagons = 0; // what its trains are made of
	std::vector<VehicleID> trains; // all of them; train is the one that something happens to now
	uint64_t asked_at = 0; TileIndex asked_for = INVALID_TILE; int asked_x = 0, asked_dir = 0, asked_speed = 0; // the button to the depot was pressed
	std::deque<std::string> log; uint64_t clean_at = 0; uint left_for = 0; uint64_t visits[2]{}; StationID last = StationID::Invalid(); uint64_t moved_at = 0; uint32_t was = 0;
};
static Train *PxTrackBuy(TileIndex depot, uint engine);
static std::vector<PxLine> _px_lines;
static uint _px_rob = 0, _px_rob_what = 0; static uint32_t _px_rob_dice = 1; static uint64_t _px_rob_step = 0, _px_rob_next = 0, _px_rob_found = 0, _px_rob_acts = 0;
static std::map<std::string, std::pair<uint64_t, uint64_t>> _px_rob_count; // done, refused
static std::multimap<uint64_t, std::string> _px_at;
static uint64_t _px_mixed = 0, _px_idle = 0, _px_holes = 0, _px_depot_asked = 0, _px_depot_came = 0, _px_depot_passed = 0, _px_depot_none = 0;
static uint PxRob(uint n) { _px_rob_dice = _px_rob_dice * 1103515245 + 12345; return (_px_rob_dice >> 16) % n; }
static const DoCommandFlags _px_go{DoCommandFlag::Execute};
static std::string PxTrainNow(const Train *t)
{
	const Train *f = t->GetMovingFront(), *b = t->GetMovingBack();
	return fmt::format("front {},{} back {},{} speed {} {}{}{}{}order {} way {}", f->x_pos / 16, f->y_pos / 16, b->x_pos / 16, b->y_pos / 16, t->cur_speed, t->vehstatus.Test(VehState::Stopped) ? "stopped " : "", t->flags.Test(VehicleRailFlag::Stuck) ? "waits " : "", (f->track & TRACK_BIT_WORMHOLE) ? "in the tunnel or on the bridge " : "",
			f->track == TRACK_BIT_DEPOT ? "in the depot " : "", (uint)t->current_order.GetType(), t->lookahead == nullptr ? std::string("-") : fmt::format("to {},{}", TileX(t->lookahead->reservation_end_tile), TileY(t->lookahead->reservation_end_tile)));
}
static void PxNote(PxLine &l, std::string_view what, const CommandCost &r)
{
	auto &c = _px_rob_count[std::string(what.substr(0, what.find(' ')))]; if (r.Succeeded()) c.first++; else c.second++;
	const Train *t = Train::GetIfValid(l.train);
	l.log.push_back(fmt::format("{}: {}{} [{}]", _px_rob_step, what, r.Succeeded() ? "" : fmt::format(" REFUSED {}", GetString(r.GetErrorMessage())), t == nullptr ? "" : PxTrainNow(t)));
	if (l.log.size() > 14) l.log.pop_front();
}
static uint PxCheckLine(PxLine &l, bool tell)
{
	PxTrackHeld h; const Train *t = Train::GetIfValid(l.train);
	if (t == nullptr) return 0;
	for (VehicleID id : l.trains) if (const Train *u = Train::GetIfValid(id); u != nullptr) h.Train_(u);
	/* The way of each train has to be booked in one piece, up to where its look-ahead ends. */
	for (VehicleID id : l.trains) {
		const Train *u = Train::GetIfValid(id); if (u == nullptr || u->lookahead == nullptr || u->vehstatus.Test(VehState::Crashed)) continue;
		const Train *f = u->GetMovingFront(); if (IsTrainInUndergroundLayer(f) || (f->track & (TRACK_BIT_WORMHOLE | TRACK_BIT_DEPOT)) || u->lookahead->flags.Test(TrainReservationLookAheadFlag::BuriedExitApproach)) continue;
		const PBSTileInfo e = FollowTrainReservation(u, nullptr, {FollowTrainReservationFlag::IgnoreLookahead, FollowTrainReservationFlag::OkayUnused});
		if (e.tile == u->lookahead->reservation_end_tile) continue;
		{ PxTrackHeld own; own.Train_(u); if (own.by.contains({u->lookahead->reservation_end_tile.base(), (uint8_t)TrackdirToTrack(u->lookahead->reservation_end_trackdir)})) continue; } // it goes on further, as after a platform has got longer
		_px_holes++; if (_px_holes <= 12 && tell == false) { Debug(misc, 0, "HOLE step {} line {}: the way of train {} is booked to {}, its look-ahead goes to {} | {}", _px_rob_step, l.y, id, PxTrackWhere(e.tile), PxTrackWhere(u->lookahead->reservation_end_tile), PxTrainNow(u)); for (const auto &x : l.log) Debug(misc, 0, "HOLE    {}", x); }
	}
	std::vector<TileIndex> left;
	for (uint y = l.y - 2; y <= l.y + 3; y++) for (uint x = l.x - 1; x <= l.end + 2; x++) {
		const TileIndex tile = TileXY(x, y);
		for (Track tr : SetTrackBitIterator(GetReservedTrackbits(tile))) if (!h.by.contains({tile.base(), (uint8_t)tr})) left.push_back(tile);
	}
	/* A passage below ground that is booked: the train is in it, or its way leads to it. */
	std::string below;
	for (VehicleID id : l.trains) if (const Train *t = Train::GetIfValid(id); t == nullptr) { continue; } else if (const auto c = _underground_reservations.Claims().find(t->index); c != _underground_reservations.Claims().end()) {
		const auto &path = c->second; bool inside = false; for (const Train *u = t->First(); u != nullptr; u = u->Next()) inside |= IsTrainOnBuriedRail(u);
		bool first_passage = true;
		for (size_t i = path.first; i < path.end; i++) {
			const auto &step = path.route[i]; if (IsBuriedPortalExit(step)) { first_passage = false; continue; } if (!IsBuriedPortal(step)) continue;
			if (inside && first_passage) continue;
			const TileIndex approach = TileAddByDiagDir(step.tile, ReverseDiagDir(TrackdirToExitdir(step.direction)));
			if (i > path.first && path.route[i - 1].tile == approach && IsBuriedPortalExit(path.route[i - 1])) continue; // out of one mouth and into the next
			if (!h.by.contains({approach.base(), (uint8_t)TrackdirToTrack(step.direction)})) { left.push_back(step.tile); below += fmt::format(" passage at {} booked, but not the way to it", PxTrackWhere(step.tile)); }
		}
	}
	if (left.empty()) return 0;
	if (tell) {
		std::string s; uint from = 0;
		for (size_t i = 1; i <= left.size(); i++) if (i == left.size() || TileX(left[i]) != TileX(left[i - 1]) + 1 || TileY(left[i]) != TileY(left[i - 1])) { s += from + 1 == i ? fmt::format(" {}", PxTrackWhere(left[from])) : fmt::format(" {}-{}", PxTrackWhere(left[from]), PxTrackWhere(left[i - 1])); from = (uint)i; }
		Debug(misc, 0, "STUCK step {} line {} train {}: {} pieces:{}{} | {}", _px_rob_step, l.y, l.train, left.size(), s, below, PxTrainNow(t));
		for (const auto &e : l.log) Debug(misc, 0, "STUCK    {}", e);
	}
	return (uint)left.size();
}
static void PxFreeLine(PxLine &l)
{
	PxTrackHeld h; for (VehicleID id : l.trains) if (const Train *u = Train::GetIfValid(id); u != nullptr) h.Train_(u);
	for (uint y = l.y - 2; y <= l.y + 3; y++) for (uint x = l.x - 1; x <= l.end + 2; x++) {
		const TileIndex tile = TileXY(x, y);
		for (Track tr : SetTrackBitIterator(GetReservedTrackbits(tile))) if (!h.by.contains({tile.base(), (uint8_t)tr}) && HasBit(GetReservedTrackbits(tile), tr)) UnreserveRailTrack(tile, tr);
	}
}
static void PxRepair(PxLine &l, bool all)
{
	while (!l.broken.empty()) {
		const size_t i = all ? 0 : PxRob((uint)l.broken.size());
		auto [what, how] = l.broken[i];
		const bool ok = how();
		PxNote(l, "repair " + what, ok ? CommandCost() : CMD_ERROR);
		if (!ok) return;
		l.broken.erase(l.broken.begin() + i);
		if (!all) return;
	}
}
static void PxAct(PxLine &l)
{
	if (l.trains.size() > 1) { const VehicleID next = l.trains[PxRob((uint)l.trains.size())]; if (next != l.train) l.asked_at = 0; l.train = next; }
	Train *t = Train::GetIfValid(l.train);
	if (t == nullptr || t->vehstatus.Test(VehState::Crashed)) return;
	AutoRestoreBackup cur_company(_current_company, CompanyID{t->owner});
	Company::Get(t->owner)->money = 100000000000LL;
	std::vector<uint> acts; for (uint i = 0; i < 14; i++) if (HasBit(_px_rob_what, i)) acts.push_back(i);
	if (acts.empty()) return;
	_px_rob_acts++;
	const uint act = acts[PxRob((uint)acts.size())];
	const Train *f = t->GetMovingFront();
	/* most of what is built happens near the train, where it hurts */
	auto spot = [&]() -> uint {
		if (PxRob(2) == 0) { const int near = f->x_pos / 16 + (int)PxRob(41) - 20; std::vector<uint> c; for (uint x : l.plain) if (abs((int)x - near) < 6) c.push_back(x); if (!c.empty()) return c[PxRob((uint)c.size())]; }
		return l.plain[PxRob((uint)l.plain.size())];
	};
	if (act != 0 && act != 7) l.asked_at = 0;
	switch (act) {
		case 0: PxNote(l, t->vehstatus.Test(VehState::Stopped) ? "start" : "stop", Command<Commands::StartStopVehicle>::Do(_px_go, t->index, false)); break;
		case 1: PxNote(l, "turn", Command<Commands::ReverseTrainDirection>::Do(_px_go, t->index, false)); break;
		case 2: {
			/* Is a depot ahead of it, not further than forty tiles? */
			const int dir = f->GetMovingDirection() == Direction::SW ? 1 : f->GetMovingDirection() == Direction::NE ? -1 : 0;
			bool ahead = false; for (TileIndex d : l.depots) { const int away = ((int)TileX(d) - f->x_pos / 16) * dir; if (away > 12 && away < 40 && IsRailDepotTile(d)) ahead = true; }
			const bool on_the_way = t->current_order.IsType(OT_GOTO_STATION) && f->track != TRACK_BIT_DEPOT && t->cur_speed > 0;
			const CommandCost r = Command<Commands::SendVehicleToDepot>::Do(_px_go, t->index, DepotCommandFlags{}, INVALID_TILE);
			PxNote(l, on_the_way && ahead ? "depot-ahead" : on_the_way ? "depot-under-way" : "depot-else", r);
			l.asked_at = 0;
			if (on_the_way && r.Succeeded() && t->current_order.IsType(OT_GOTO_DEPOT)) { l.asked_at = _px_rob_step; l.asked_for = t->dest_tile; l.asked_x = f->x_pos / 16; l.asked_dir = dir; l.asked_speed = t->cur_speed; _px_depot_asked++; }
			if (on_the_way && ahead && r.Failed()) { _px_depot_none++; Debug(misc, 0, "DEPOT step {} line {}: {}", _px_rob_step, l.y, l.log.back()); }
			break;
		}
		case 3: if (t->GetNumOrders() > 0) PxNote(l, "skip", Command<Commands::SkipToOrder>::Do(_px_go, t->index, VehicleOrderID(PxRob(t->GetNumOrders())))); break;
		case 4: PxNote(l, "proceed", Command<Commands::ForceTrainProceed>::Do(_px_go, t->index)); break;
		case 5: {
			if (l.broken.size() > 3) { PxRepair(l, true); break; }
			const uint x = spot(); const TileIndex tile = TileXY(x, l.y); if (!IsPlainRailTile(tile)) break;
			const RailType rt = GetRailTypeByTrack(tile, TRACK_X); const CommandCost r = Command<Commands::RemoveRail>::Do(_px_go, tile, TRACK_X);
			PxNote(l, fmt::format("remove {}", x), r);
			if (r.Succeeded()) l.broken.emplace_back(fmt::format("track {}", x), [tile, rt] { return (IsPlainRailTile(tile) && HasTrack(GetTrackBits(tile), TRACK_X)) || Command<Commands::BuildRail>::Do(_px_go, tile, rt, TRACK_X, BuildRailTrackFlags::None).Succeeded(); });
			break;
		}
		case 6: {
			std::vector<RailType> kinds; for (RailType r : EnumRange(RAILTYPE_END)) if (ValParamRailType(r) && t->compatible_railtypes.Test(r)) kinds.push_back(r);
			if (kinds.empty()) break;
			uint a = spot(), b = PxRob(3) == 0 ? spot() : a + PxRob(12); if (PxRob(6) == 0) { a = l.x; b = l.end; } if (a > b) std::swap(a, b); b = std::min(b, l.end);
			if (a <= l.x + 4) a = l.x; if (b <= l.x + 4) b = l.x + 5; if (b >= l.end - 4) b = l.end; if (a >= l.end - 4) a = l.end - 5; // a platform stays of one kind
			const RailType to = kinds[PxRob((uint)kinds.size())];
			PxNote(l, fmt::format("convert {} to {} into {}", a, b, (uint)to), PxRob(2) == 0 ? Command<Commands::ConvertRail>::Do(_px_go, TileXY(b, l.y), TileXY(a, l.y), to, false) : Command<Commands::ConvertRailTrack>::Do(_px_go, TileXY(b, l.y), TileXY(a, l.y), TRACK_X, to));
			/* A tunnel is of one kind from mouth to mouth. */
			for (uint x = l.x; x <= l.end; x++) {
				const auto in = _unfinished_portals.find(TileXY(x, l.y)); if (in == _unfinished_portals.end() || GetInclinedSlopeDirection(GetTileSlope(in->first)) != DiagDirection::SW) continue;
				uint e = x + 1; std::string s; while (e < l.end && !_unfinished_portals.contains(TileXY(e, l.y))) { const auto t = _buried_tracks.find({GetTileZ(in->first), TileXY(e, l.y)}); if (t == _buried_tracks.end() || t->second.label != in->second) s += fmt::format(" {}", e); e++; }
				if (const auto out = _unfinished_portals.find(TileXY(e, l.y)); out != _unfinished_portals.end() && out->second != in->second) s += fmt::format(" {}", e);
				if (!s.empty() && _px_mixed++ < 8) { Debug(misc, 0, "MIXED step {} line {}: the tunnel from {} to {} is of another kind at{}", _px_rob_step, l.y, x, e, s); for (const auto &n : l.log) Debug(misc, 0, "MIXED    {}", n); }
				x = e;
			}
			break;
		}
		case 7: {
			const uint x = spot(); const TileIndex tile = TileXY(x, l.y); if (!IsPlainRailTile(tile)) break;
			if (HasSignals(tile) || PxRob(3) == 0) {
				uint n = 0; for (uint i : l.plain) { const TileIndex s = TileXY(i, l.y); if (IsPlainRailTile(s) && HasSignals(s) && Command<Commands::RemoveSignal>::Do(_px_go, s, TRACK_X, RemoveSignalFlags{}).Succeeded()) n++; }
				if (n != 0) PxNote(l, fmt::format("signals-away {}", n), CommandCost());
				break;
			}
			PxNote(l, fmt::format("signal {}", x), Command<Commands::BuildSignal>::Do(_px_go, tile, TRACK_X, SignalType::Path, SignalVariant::Electric, 0, 0, BuildSignalFlags::None, SignalCycleGroups{}, 0, SignalAlongTrackdir(PxRob(2) == 0 ? TRACKDIR_X_SW : TRACKDIR_X_NE)));
			break;
		}
		case 8: {
			const uint x = spot(); const TileIndex tile = TileXY(x, l.y), side = TileXY(x, l.y + 1); if (!IsPlainRailTile(tile)) break;
			const Track curve = PxRob(2) == 0 ? TRACK_RIGHT : TRACK_LOWER; const RailType rt = GetRailTypeByTrack(tile, FindFirstTrack(GetTrackBits(tile)));
			if (HasTrack(GetTrackBits(tile), curve)) { PxNote(l, fmt::format("point-away {}", x), Command<Commands::RemoveRail>::Do(_px_go, tile, curve)); break; }
			PxNote(l, fmt::format("point {}", x), Command<Commands::BuildRail>::Do(_px_go, tile, rt, curve, BuildRailTrackFlags::None));
			Command<Commands::BuildRail>::Do(_px_go, side, rt, curve == TRACK_RIGHT ? TRACK_LEFT : TRACK_UPPER, BuildRailTrackFlags::None);
			break;
		}
		case 9: {
			if (l.works.empty()) break;
			if (l.broken.size() > 3) { PxRepair(l, true); break; }
			const auto &w = l.works[PxRob((uint)l.works.size())]; if (!IsTileType(w.first, TileType::TunnelBridge)) break;
			const bool tunnel = IsTunnel(w.first); const CommandCost r = Command<Commands::LandscapeClear>::Do(_px_go, w.first);
			PxNote(l, tunnel ? "tunnel-away" : "bridge-away", r);
			if (r.Succeeded()) l.broken.emplace_back(tunnel ? "tunnel" : "bridge", w.second);
			break;
		}
		case 10: {
			if (l.broken.size() > 3) { PxRepair(l, true); break; }
			const bool far = PxRob(2) == 0; const TileIndex tile = TileXY(far ? l.end : l.x, l.y); if (!IsRailStationTile(tile)) break;
			const StationID id = GetStationIndex(tile); const RailType rt = GetRailType(tile); const CommandCost r = Command<Commands::RemoveFromRailStation>::Do(_px_go, tile, tile, false);
			PxNote(l, far ? "platform-away far" : "platform-away near", r);
			if (r.Succeeded()) l.broken.emplace_back("platform", [tile, rt, id, beside = TileXY(far ? l.end - 1 : l.x + 1, l.y)] { return Command<Commands::BuildRailStation>::Do(_px_go, tile, IsRailStationTile(beside) ? GetRailType(beside) : rt, Axis::X, 1, 1, STAT_CLASS_DFLT, 0, id, true).Succeeded(); }); // of the kind of the rest: the game books only a part of a platform that is made of two
			break;
		}
		case 12: { // sold in the depot, and another one bought there
			if (!t->IsStoppedInDepot()) { if (t->IsChainInDepot() && !t->vehstatus.Test(VehState::Stopped)) PxNote(l, "stop-in-depot", Command<Commands::StartStopVehicle>::Do(_px_go, t->index, false)); break; }
			const TileIndex d = t->tile; const VehicleID old = t->index; const std::string now = PxTrainNow(t);
			std::vector<Order> orders; for (const Order *o : t->Orders()) orders.push_back(*o);
			const CommandCost r = Command<Commands::SellVehicle>::Do(_px_go, t->tile, t->First()->index, SellVehicleFlags::SellChain, ClientID::Invalid);
			PxNote(l, fmt::format("sell in the depot {}", now), r);
			if (r.Failed() || Train::GetIfValid(old) != nullptr) break;
			std::erase(l.trains, old);
			Train *n = PxTrackBuy(d, l.engine); if (n == nullptr) break;
			for (uint i = l.wagons; i > 0; i--) { Train *w = PxTrackBuy(d, l.wagon); if (w == nullptr) break; Command<Commands::MoveRailVehicle>::Do(_px_go, w->index, n->First()->Last()->index, MoveRailVehicleFlags::MoveChain); }
			VehicleOrderID at{0}; for (Order &o : orders) if (CmdInsertOrder(_px_go, InsertOrderCmdData(n->index, at, o)).Succeeded()) ++at;
			Command<Commands::StartStopVehicle>::Do(_px_go, n->index, false);
			l.trains.push_back(n->index); l.train = n->index;
			break;
		}
		case 13: { // a piece of the track below ground away
			if (l.below.empty()) break;
			if (l.broken.size() > 3) { PxRepair(l, true); break; }
			const TileIndex tile = TileXY(l.below[PxRob((uint)l.below.size())], l.y); const RailType rt = l.rt; const int16_t level = (int16_t)l.level;
			const CommandCost r = Command<Commands::BuriedTrack>::Do(_px_go, tile, tile, (uint8_t)rt, (uint8_t)TRACK_X, level, true);
			PxNote(l, fmt::format("below-away {}", TileX(tile)), r);
			if (r.Succeeded()) l.broken.emplace_back("below", [tile, rt, level] { return Command<Commands::BuriedTrack>::Do(_px_go, tile, tile, (uint8_t)rt, (uint8_t)TRACK_X, level, false).Succeeded(); });
			break;
		}
		case 11: { // a depot beside the line away or back
			if (l.depots.empty()) break;
			const TileIndex d = l.depots[PxRob((uint)l.depots.size())]; if (!IsRailDepotTile(d)) break;
			const RailType rt = GetRailType(d); const CommandCost r = Command<Commands::LandscapeClear>::Do(_px_go, d);
			PxNote(l, "depot-away", r);
			if (r.Succeeded()) l.broken.emplace_back("depot", [d, rt] { return Command<Commands::BuildRailDepot>::Do(_px_go, d, rt, DiagDirection::SE, DepotDesign::Track, BuildRailDepotFlags::None).Succeeded(); });
			break;
		}
	}
	if (!l.broken.empty() && PxRob(3) == 0) PxRepair(l, PxRob(2) == 0);
}
static void PxRobStat()
{
	std::string s; for (const auto &[what, n] : _px_rob_count) s += fmt::format(" {} {}/{}", what, n.first, n.first + n.second);
	uint64_t near = 0, far = 0; uint standing = 0; std::string who;
	for (const PxLine &l : _px_lines) { near += l.visits[0]; far += l.visits[1]; const Train *t = Train::GetIfValid(l.train); if (t != nullptr && !t->vehstatus.Test(VehState::Stopped) && _px_rob_step - l.moved_at > 8000) { standing++; if (standing < 5) who += fmt::format(" [line {} {}]", l.y, PxTrainNow(t)); } }
	Debug(misc, 0, "ROBOT step {} acts {} | track left behind {} times, holes {}, does not go {}, half converted {} | stations reached {} {} | standing for long {}{} | depot under way: asked {} came {} of them past another {} refused {} |{}", _px_rob_step, _px_rob_acts, _px_rob_found, _px_holes, _px_idle, _px_mixed, near, far, standing, who, _px_depot_asked, _px_depot_came, _px_depot_passed, _px_depot_none, s);
}
/* The robot in a world as players have built it: any train, and the track ahead of it. */
static uint _px_world = 0, _px_world_what = 0; static uint64_t _px_world_next = 0, _px_world_left = 0;
static std::deque<std::string> _px_world_log;
static std::vector<std::pair<std::string, std::function<bool()>>> _px_world_broken;
static std::set<PxPiece> _px_world_seen;
static void PxWorldNote(std::string_view what, const Train *t, const CommandCost &r)
{
	auto &c = _px_rob_count[std::string(what.substr(0, what.find(' ')))]; if (r.Succeeded()) c.first++; else c.second++;
	_px_world_log.push_back(fmt::format("{}: train {} {}{} [{}]", _px_rob_step, t == nullptr ? 0 : t->index.base(), what, r.Succeeded() ? "" : fmt::format(" REFUSED {}", GetString(r.GetErrorMessage())), t == nullptr ? "" : PxTrainNow(t)));
	if (_px_world_log.size() > 16) _px_world_log.pop_front();
}
static void PxWorldRepair(bool all)
{
	for (size_t i = 0; i < _px_world_broken.size();) { if (!all && PxRob(2) != 0) { i++; continue; } const bool ok = _px_world_broken[i].second(); PxWorldNote("repair " + _px_world_broken[i].first, nullptr, ok ? CommandCost() : CMD_ERROR); if (ok) _px_world_broken.erase(_px_world_broken.begin() + i); else i++; }
}
static void PxWorldAct()
{
	std::vector<Train *> all; for (Train *t : Train::Iterate()) if (t->IsPrimaryVehicle() && !t->IsVirtualOrCarried() && !t->vehstatus.Test(VehState::Crashed)) all.push_back(t);
	if (all.empty()) return;
	if ((_px_world_what & 0xFF) == 0) return;
	Train *t = all[PxRob((uint)all.size())];
	AutoRestoreBackup cur_company(_current_company, CompanyID{t->owner});
	Company::Get(t->owner)->money = 100000000000LL;
	std::vector<uint> acts; for (uint i = 0; i < 8; i++) if (HasBit(_px_world_what, i)) acts.push_back(i);
	if (acts.empty()) return;
	const auto way = GetBookedWayAboveGround(t);
	std::vector<BookedRailPiece> plain; for (const auto &p : way) if (p.end > 16 && IsPlainRailTile(p.tile)) plain.push_back(p);
	const BookedRailPiece *p = plain.empty() ? nullptr : &plain[PxRob(std::min<uint>((uint)plain.size(), PxRob(2) == 0 ? 12 : 4096))];
	_px_rob_acts++;
	switch (acts[PxRob((uint)acts.size())]) {
		case 0: PxWorldNote(t->vehstatus.Test(VehState::Stopped) ? "start" : "stop", t, Command<Commands::StartStopVehicle>::Do(_px_go, t->index, false)); break;
		case 1: PxWorldNote("turn", t, Command<Commands::ReverseTrainDirection>::Do(_px_go, t->index, false)); break;
		case 2: PxWorldNote("depot", t, Command<Commands::SendVehicleToDepot>::Do(_px_go, t->index, DepotCommandFlags{}, INVALID_TILE)); break;
		case 3: if (t->GetNumOrders() > 0) PxWorldNote("skip", t, Command<Commands::SkipToOrder>::Do(_px_go, t->index, VehicleOrderID(PxRob(t->GetNumOrders())))); break;
		case 4: PxWorldNote("proceed", t, Command<Commands::ForceTrainProceed>::Do(_px_go, t->index)); break;
		case 5: if (p != nullptr) {
			const TileIndex tile = p->tile; const Track track = TrackdirToTrack(p->trackdir); const RailType rt = GetRailTypeByTrack(tile, track); const CompanyID owner{t->owner};
			const CommandCost r = Command<Commands::RemoveRail>::Do(_px_go, tile, track); PxWorldNote(fmt::format("remove {}", PxTrackWhere(tile)), t, r);
			if (r.Succeeded()) _px_world_broken.emplace_back(fmt::format("track {},{}", TileX(tile), TileY(tile)), [=] { AutoRestoreBackup c(_current_company, owner); return Command<Commands::BuildRail>::Do(_px_go, tile, rt, track, BuildRailTrackFlags::None).Succeeded(); });
		} break;
		case 6: if (p != nullptr) {
			std::vector<RailType> kinds; for (RailType r : EnumRange(RAILTYPE_END)) if (ValParamRailType(r) && t->compatible_railtypes.Test(r)) kinds.push_back(r);
			const TileIndex other = TileXY(std::min<uint>(TileX(p->tile) + PxRob(8), Map::MaxX() - 1), std::min<uint>(TileY(p->tile) + PxRob(8), Map::MaxY() - 1));
			if (!kinds.empty()) PxWorldNote(fmt::format("convert {}", PxTrackWhere(p->tile)), t, Command<Commands::ConvertRail>::Do(_px_go, other, p->tile, kinds[PxRob((uint)kinds.size())], false));
		} break;
		case 7: if (p != nullptr) {
			const TileIndex tile = p->tile; const Track track = TrackdirToTrack(p->trackdir); const CompanyID owner{t->owner};
			static const SignalType types[] = {SignalType::Path, SignalType::Path, SignalType::PathOneWay, SignalType::Block, SignalType::Entry, SignalType::Exit};
			if ((track == TRACK_X || track == TRACK_Y) && PxRob(2) == 0) { // drawn in a row, as with the mouse
				const uint n = 4 + PxRob(30), kind = PxRob((uint)std::size(types)); const TileIndex end = track == TRACK_X ? TileXY(std::min<uint>(TileX(tile) + n, Map::MaxX() - 1), TileY(tile)) : TileXY(TileX(tile), std::min<uint>(TileY(tile) + n, Map::MaxY() - 1));
				const TileIndex a = PxRob(2) == 0 ? tile : end, b = a == tile ? end : tile;
				PxWorldNote(fmt::format("signals from {} to {} kind {}", PxTrackWhere(a), PxTrackWhere(b), kind), t, Command<Commands::BuildSignalLong>::Do(_px_go, a, b, track, types[kind], SignalVariant::Electric, 0, false, SignalDragFlags{}, 2 + PxRob(6)));
				_px_world_broken.emplace_back(fmt::format("signals-away {},{}", TileX(a), TileY(a)), [=] { AutoRestoreBackup c(_current_company, owner); return Command<Commands::RemoveSignalLong>::Do(_px_go, a, b, track, SignalDragFlags{}, RemoveSignalFlags{}).Succeeded() || true; });
				break;
			}
			const CommandCost r = Command<Commands::BuildSignal>::Do(_px_go, tile, track, types[PxRob((uint)std::size(types))], SignalVariant::Electric, 0, 0, BuildSignalFlags::None, SignalCycleGroups{}, 0, SignalAlongTrackdir(PxRob(4) == 0 ? ReverseTrackdir(p->trackdir) : p->trackdir)); PxWorldNote(fmt::format("signal {}", PxTrackWhere(tile)), t, r);
			if (r.Succeeded()) _px_world_broken.emplace_back(fmt::format("signal-away {},{}", TileX(tile), TileY(tile)), [=] { AutoRestoreBackup c(_current_company, owner); return Command<Commands::RemoveSignal>::Do(_px_go, tile, track, RemoveSignalFlags{}).Succeeded(); });
		} break;
	}
	if (_px_world_broken.size() > 4 || (!_px_world_broken.empty() && PxRob(3) == 0)) PxWorldRepair(_px_world_broken.size() > 4);
	UpdateSignalsInBuffer();
}
static void PxWorldCheck()
{
	PxTrackHeld h; for (const Train *t : Train::Iterate()) if (t->First() == t && !t->IsVirtualOrCarried()) h.Train_(t);
	std::set<PxPiece> left; for (TileIndex t(0); t < Map::Size(); ++t) if (IsTileType(t, TileType::Railway) || IsTileType(t, TileType::Station) || IsTileType(t, TileType::TunnelBridge) || IsTileType(t, TileType::Road)) for (Track tr : SetTrackBitIterator(GetReservedTrackbits(t))) if (!h.by.contains({t.base(), (uint8_t)tr})) left.insert({t.base(), (uint8_t)tr});
	uint fresh = 0; std::string s; for (const auto &x : left) if (_px_world_seen.contains(x)) { if (fresh++ < 12) s += " " + PxTrackWhere(TileIndex{x.first}); }
	if (_networking) { // only look, else the players get out of step; and who held it last?
		static std::map<PxPiece, uint32_t> last; static std::set<PxPiece> told; uint n = 0; std::string who;
		for (const auto &x : left) if (_px_world_seen.contains(x) && told.insert(x).second) { n++; if (const auto l = last.find(x); l == last.end()) { if (who.size() < 400) who += fmt::format(" {} by nobody", PxTrackWhere(TileIndex{x.first})); } else if (who.size() < 400) { const Train *t = Train::GetIfValid(VehicleID{l->second}); who += fmt::format(" {} by {}", PxTrackWhere(TileIndex{x.first}), t == nullptr ? fmt::format("train {}, gone", l->second) : fmt::format("train {} {}", l->second, PxTrainNow(t))); } }
		if (n != 0) Debug(misc, 0, "STUCK {} step {}: {} pieces, held before:{}", debug_date_dumper().HexDate(), _px_rob_step, n, who);
		std::erase_if(told, [&](const PxPiece &x) { return !left.contains(x); }); for (const auto &[x, id] : h.by) last[x] = id;
		_px_world_seen = std::move(left); return;
	}
	if (fresh != 0 && _px_world_left++ < 12) { Debug(misc, 0, "STUCK step {} in the world: {} pieces:{}", _px_rob_step, fresh, s); for (const auto &e : _px_world_log) Debug(misc, 0, "STUCK    {}", e); }
	if (fresh != 0) { for (const auto &x : left) if (HasBit(GetReservedTrackbits(TileIndex{x.first}), x.second)) UnreserveRailTrack(TileIndex{x.first}, (Track)x.second); left.clear(); }
	_px_world_seen = std::move(left);
}
static bool ConPxWorld(std::span<std::string_view> argv) { if (argv.size() < 3) return false; if (!_networking) for (Company *c : Company::Iterate()) if (c->is_ai) { AI::Stop(c->index); c->is_ai = false; } // the computer player of a test world would sell its trains
	_px_world = PxTrackNumber(argv[1]); _px_world_what = PxTrackNumber(argv[2]); if (argv.size() > 3) _px_rob_dice = PxTrackNumber(argv[3]); return true; }
void PxTrackStep()
{
	if (_px_world != 0) {
		if (_px_rob_step + 1 >= _px_world_next) { _px_world_next = _px_rob_step + 2 + PxRob(2 * _px_world); PxWorldAct(); }
		if (_px_rob_step % (_networking ? 12 : 40) == 0) PxWorldCheck();
		if (_px_rob_step % 2500 == 0 && !_networking) for (Train *t : Train::Iterate()) if (t->IsPrimaryVehicle() && !t->IsVirtualOrCarried() && t->vehstatus.Test(VehState::Stopped) && !t->vehstatus.Test(VehState::Crashed)) { AutoRestoreBackup c(_current_company, CompanyID{t->owner}); Command<Commands::StartStopVehicle>::Do(_px_go, t->index, false); }
		if (_px_rob_step % 10000 == 0) { uint n = 0, crashed = 0, waits = 0; for (const Train *t : Train::Iterate()) if (t->IsPrimaryVehicle()) { n++; if (t->vehstatus.Test(VehState::Crashed)) crashed++; if (t->flags.Test(VehicleRailFlag::Stuck)) waits++; }
			std::string s; for (const auto &[what, c] : _px_rob_count) s += fmt::format(" {} {}/{}", what, c.first, c.first + c.second);
			Debug(misc, 0, "WORLD step {} acts {} trains {} crashed {} waiting {} | track left behind {} times |{}", _px_rob_step, _px_rob_acts, n, crashed, waits, _px_world_left, s); }
	}
	_px_rob_step++;
	for (PxLine &l : _px_lines) {
		const Train *t = Train::GetIfValid(l.train);
		if (t == nullptr) continue;
		const uint32_t at = (uint32_t)(t->x_pos * 8191 + t->y_pos); if (at != l.was) { l.was = at; l.moved_at = _px_rob_step; }
		if (l.asked_at != 0 && t->IsChainInDepot()) {
			/* how many depots that lay ahead has it gone by? */
			uint passed = 0; const int to = (int)TileX(t->tile); std::string s;
			for (TileIndex d : l.depots) { const int away = ((int)TileX(d) - l.asked_x) * l.asked_dir; if (away <= 0) continue; if (((int)TileX(d) - to) * l.asked_dir < 0 || (to - l.asked_x) * l.asked_dir <= 0) { passed++; s += fmt::format(" {}", away); } }
			_px_depot_came++; if (passed != 0) _px_depot_passed++;
			Debug(misc, 0, "CAME step {} line {}: asked at x {} going {} with {} km/h, came to the depot at {} after {} steps, {} depots passed by{}", _px_rob_step, l.y, l.asked_x, l.asked_dir > 0 ? "up" : "down", l.asked_speed, to, _px_rob_step - l.asked_at, passed, passed == 0 ? "" : " at a distance of" + s);
			l.asked_at = 0;
		}
		/* A train whose way is booked, and nobody holds it: does it go? */
		for (VehicleID id : l.trains) {
			const Train *u = Train::GetIfValid(id); if (u == nullptr || u->lookahead == nullptr || u->vehstatus.Any({VehState::Stopped, VehState::Crashed}) || u->current_order.IsAnyLoadingType() || u->GetMovingFront()->track == TRACK_BIT_DEPOT) { l.still.erase(id); continue; }
			auto &m = l.still[id]; const uint32_t place = (uint32_t)(u->x_pos * 8191 + u->y_pos); if (m.first != place || u->lookahead->reservation_end_position <= u->lookahead->current_position + 32) { m = {place, _px_rob_step}; continue; }
			if (_px_rob_step - m.second == 1500) { _px_idle++; if (_px_idle <= 6) { Debug(misc, 0, "IDLE step {} line {}: train {} has its way booked and does not go | {}", _px_rob_step, l.y, id, PxTrainNow(u)); for (const auto &x : l.log) Debug(misc, 0, "IDLE    {}", x); } }
		}
		if (l.asked_at != 0 && !t->current_order.IsType(OT_GOTO_DEPOT)) { Debug(misc, 0, "LOST step {} line {}: asked at x {}, {} steps ago, and the order is gone | {}", _px_rob_step, l.y, l.asked_x, _px_rob_step - l.asked_at, PxTrainNow(t)); l.asked_at = 0; }
		if (t->current_order.IsAnyLoadingType() && t->last_station_visited != l.last) { l.last = t->last_station_visited; l.visits[l.last == l.far_id ? 1 : 0]++; }
		if (PxCheckLine(l, false) == 0) { l.left_for = 0; l.clean_at = _px_rob_step; continue; }
		if (++l.left_for != 3) continue;
		_px_rob_found++;
		if (_px_rob_found <= 40) PxCheckLine(l, true);
		if (std::getenv("PX_KEEP") == nullptr) { PxFreeLine(l); l.left_for = 0; }
	}
	while (!_px_at.empty() && _px_at.begin()->first <= _px_rob_step) { const std::string c = _px_at.begin()->second; _px_at.erase(_px_at.begin()); Debug(misc, 0, "AT {}: {}", _px_rob_step, c); IConsoleCmdExec(c); }
	if (_px_rob != 0 && !_px_lines.empty() && _px_rob_step >= _px_rob_next) { _px_rob_next = _px_rob_step + 1 + PxRob(2 * _px_rob); PxAct(_px_lines[PxRob((uint)_px_lines.size())]); UpdateSignalsInBuffer(); } // as after an order of a player
	if (_px_rob_step % 20000 == 0 && !_px_lines.empty()) PxRobStat();
}
static bool ConPxRobStat(std::span<std::string_view>) { PxRobStat(); return true; }
static bool ConPxAt(std::span<std::string_view> argv) // at <step> <command>...
{
	if (argv.size() < 3) return false;
	std::string c; for (size_t i = 2; i < argv.size(); i++) { if (!c.empty()) c += ' '; c += argv[i]; }
	_px_at.emplace(PxTrackNumber(argv[1]), c);
	return true;
}
static bool ConPxAct(std::span<std::string_view> argv) // act <number of the line, from 0> <what, as for rob>
{
	if (argv.size() < 3 || PxTrackNumber(argv[1]) >= _px_lines.size()) return false;
	AutoRestoreBackup what(_px_rob_what, PxTrackNumber(argv[2]));
	PxAct(_px_lines[PxTrackNumber(argv[1])]);
	UpdateSignalsInBuffer();
	Debug(misc, 0, "ACT {}", _px_lines[PxTrackNumber(argv[1])].log.back());
	return true;
}
static bool ConPxRob(std::span<std::string_view> argv) { if (argv.size() < 3) return false; _px_rob = PxTrackNumber(argv[1]); _px_rob_what = PxTrackNumber(argv[2]); if (argv.size() > 3) _px_rob_dice = PxTrackNumber(argv[3]); return true; }
static bool ConPxCalm(std::span<std::string_view>)
{
	_px_rob = 0;
	for (PxLine &l : _px_lines) {
		Train *t = Train::GetIfValid(l.train); if (t == nullptr) continue;
		AutoRestoreBackup cur_company(_current_company, CompanyID{t->owner});
		PxRepair(l, true);
		UpdateSignalsInBuffer();
		if (t->vehstatus.Test(VehState::Stopped)) Command<Commands::StartStopVehicle>::Do(_px_go, t->index, false);
		l.visits[0] = l.visits[1] = 0;
	}
	return true;
}
static Train *PxTrackBuy(TileIndex depot, uint engine)
{
	std::set<VehicleID> had; for (const Train *t : Train::Iterate()) had.insert(t->index);
	if (Command<Commands::BuildVehicle>::Do(_px_go, depot, EngineID{(uint16_t)engine}, false, INVALID_CARGO, ClientID{}).Failed()) return nullptr;
	for (Train *t : Train::Iterate()) if (t->First() == t && t->tile == depot && !had.contains(t->index)) return t;
	return nullptr;
}
static bool ConPxFlat(std::span<std::string_view>)
{
	/* The whole world becomes one meadow: nothing is in the way of a long line. */
	{
		AutoRestoreBackup making(_generating_world, true);
		AutoRestoreBackup cur_company(_current_company, OWNER_NONE);
		std::vector<TownID> towns; for (const Town *t : Town::Iterate()) towns.push_back(t->index);
		std::vector<Industry *> works; for (Industry *i : Industry::Iterate()) works.push_back(i);
		for (Industry *i : works) delete i;
		for (TownID id : towns) { const CommandCost r = Command<Commands::DeleteTown>::Do(_px_go, id);  }
		std::map<uint, uint> kinds;
		for (TileIndex t(0); t < Map::Size(); ++t) if (IsTileType(t, TileType::Road) || IsTileType(t, TileType::House) || IsTileType(t, TileType::Object) || IsTileType(t, TileType::TunnelBridge)) { kinds[(uint)to_underlying(GetTileType(t))]++; Command<Commands::LandscapeClear>::Do(DoCommandFlags{DoCommandFlag::Execute, DoCommandFlag::Bankrupt}, t); }
		std::map<uint, uint> now;
		for (TileIndex t(0); t < Map::Size(); ++t) now[(uint)to_underlying(GetTileType(t))]++;
		std::string k; for (const auto &[a, n] : kinds) k += fmt::format(" {}:{}", a, n); k += " | now"; for (const auto &[a, n] : now) k += fmt::format(" {}:{}", a, n);
		Debug(misc, 0, "FLAT cleared{}", k);
	}
	for (TileIndex t(0); t < Map::Size(); ++t) if (IsTileType(t, TileType::Void) || IsTileType(t, TileType::Clear) || IsTileType(t, TileType::Trees) || IsTileType(t, TileType::Water)) { SetTileHeight(t, 2); if (!IsTileType(t, TileType::Void)) MakeClear(t, ClearGround::Grass, 3); } else { SetTileHeight(t, 2); }
	if (!Company::IsValidID(_local_company)) { Company *c = DoStartupNewCompany(DSNC_NONE); SetLocalCompany(c->index); }
	MarkWholeScreenDirty();
	return true;
}
static bool ConPxLine(std::span<std::string_view> argv)
{
	if (argv.size() < 9) return false;
	AutoRestoreBackup cur_company(_current_company, _local_company);
	Company::Get(_local_company)->money = 100000000000LL;
	Company::Get(_local_company)->terraform_limit = Company::Get(_local_company)->clear_limit = 0x7FFFFFFF;
	PxLine l; l.rt = static_cast<RailType>(PxTrackNumber(argv[1])); l.x = PxTrackNumber(argv[2]); l.y = PxTrackNumber(argv[3]); l.end = l.x + PxTrackNumber(argv[4]) - 1;
	l.engine = PxTrackNumber(argv[6]); l.wagon = PxTrackNumber(argv[7]); l.wagons = PxTrackNumber(argv[8]);
	const uint what = PxTrackNumber(argv[5]); const RailType rt = l.rt; const uint y = l.y;
	std::string s; uint bad = 0;
	auto done = [&](std::string_view w, const CommandCost &r) { if (r.Failed()) { bad++; s += fmt::format(" {}:{}", w, GetString(r.GetErrorMessage())); } return r.Succeeded(); };
	auto rail = [&](uint tx, uint ty, Track t) { done(fmt::format("rail {},{},{}", tx, ty, (uint)t), Command<Commands::BuildRail>::Do(_px_go, TileXY(tx, ty), rt, t, BuildRailTrackFlags::None)); };
	const uint len = 5;
	done("near", Command<Commands::BuildRailStation>::Do(_px_go, TileXY(l.x, y), rt, Axis::X, 1, len, STAT_CLASS_DFLT, 0, NEW_STATION, true));
	l.near_id = GetStationIndex(TileXY(l.x, y));
	done("far", Command<Commands::BuildRailStation>::Do(_px_go, TileXY(l.end - len + 1, y), rt, Axis::X, 1, len, STAT_CLASS_DFLT, 0, NEW_STATION, true));
	l.far_id = GetStationIndex(TileXY(l.end, y));
	const uint first = l.x + len, last = l.end - len, middle = (first + last) / 2;
	std::set<uint> gone; // no plain track there
	if (what & 1) {
		const uint a = first + 40, b = a + 9;
		done("hill", Command<Commands::LevelLand>::Do(_px_go, TileXY(b, y + 1), TileXY(a + 1, y), false, LevelMode::Raise));
		auto make = [a, y, rt] { return Command<Commands::BuildTunnel>::Do(_px_go, TileXY(a, y), TransportType::Rail, (uint8_t)rt).Succeeded(); };
		if (!make()) { bad++; s += " tunnel"; }
		l.works.emplace_back(TileXY(a, y), make);
		for (uint i = a; i <= b; i++) gone.insert(i);
	}
	if (what & 2) {
		const uint a = middle, b = a + 12;
		auto make = [a, b, y, rt] {
			for (BridgeType type = 0; type < MAX_BRIDGES; type++) if (CheckBridgeAvailability(type, b - a - 1).Succeeded() && Command<Commands::BuildBridge>::Do(_px_go, TileXY(b, y), TileXY(a, y), TransportType::Rail, type, (uint8_t)rt, BuildBridgeFlags{}).Succeeded()) return true;
			return false;
		};
		if (!make()) { bad++; s += " bridge"; }
		l.works.emplace_back(TileXY(a, y), make);
		for (uint i = a; i <= b; i++) gone.insert(i);
	}
	for (uint passage = 0; passage < ((what & 256) != 0 ? 2u : (what & 4) != 0 ? 1u : 0u); passage++) {
		const uint a = last - 50 + 15 * passage, b = a + 14; const int level = l.level = GetTileZ(TileXY(a, y));
		done("hill2", Command<Commands::LevelLand>::Do(_px_go, TileXY(b, y + 1), TileXY(a + 1, y), false, LevelMode::Raise));
		done("portal", Command<Commands::UndergroundPortal>::Do(_px_go, TileXY(a, y), (uint8_t)rt, INT16_MIN));
		done("portal2", Command<Commands::UndergroundPortal>::Do(_px_go, TileXY(b, y), (uint8_t)rt, INT16_MIN));
		done("below", Command<Commands::BuriedTrack>::Do(_px_go, TileXY(b - 1, y), TileXY(a + 1, y), (uint8_t)rt, (uint8_t)TRACK_X, (int16_t)level, false));
		if (what & 512) for (uint i = a + 2, n = 0; i < b - 1; i += 3, n++) for (uint click = 0; click <= n % 2; click++) {
			done("signal", Command<Commands::BuriedSignal>::Do(_px_go, TileXY(i, y), TileXY(i, y), (int16_t)level, TRACK_X, to_underlying(SignalType::Path), to_underlying(SignalVariant::Electric), 1, false, 0, false, SignalDragFlags{}));
		}
		for (uint i = a; i <= b; i++) { gone.insert(i); if (i != a && i != b) l.below.push_back(i); }
	}
	for (uint i = first; i <= last; i++) if (!gone.contains(i)) { rail(i, y, TRACK_X); l.plain.push_back(i); }
	if (what & 8) {
		const uint a = first + 12, b = a + 16;
		rail(a, y, TRACK_RIGHT); rail(a, y + 1, TRACK_LEFT); for (uint i = a + 1; i < b; i++) rail(i, y + 1, TRACK_X); rail(b, y + 1, TRACK_UPPER); rail(b, y, TRACK_LOWER);
	}
	auto depot = [&](uint x) {
		if (gone.contains(x) || x <= first || x >= last) return;
		if (!done("depot", Command<Commands::BuildRailDepot>::Do(_px_go, TileXY(x, y - 1), rt, DiagDirection::SE, DepotDesign::Track, BuildRailDepotFlags::None))) return;
		for (Track t : {TRACK_LEFT, TRACK_UPPER}) if (!HasTrack(GetTrackBits(TileXY(x, y)), t)) rail(x, y, t);
		l.depots.push_back(TileXY(x, y - 1));
	};
	depot(first + 3); depot(last - 3);
	if (what & 16) for (uint x = first + 33; x < last - 20; x += 30) depot(x);
	Train *t = nullptr;
	for (uint more = 0; more <= ((what >> 5) & 7); more++) { // what & 32: a second train, 64 a third and fourth
	t = PxTrackBuy(TileXY(more % 2 == 0 ? first + 3 : last - 3, y - 1), PxTrackNumber(argv[6]));
	if (t == nullptr) { Debug(misc, 0, "LINE {} no engine |{}", y, s); return true; }
	for (uint i = PxTrackNumber(argv[8]); i > 0; i--) { Train *w = PxTrackBuy(TileXY(more % 2 == 0 ? first + 3 : last - 3, y - 1), PxTrackNumber(argv[7])); if (w == nullptr) { s += " no wagon"; break; } done("wagon", Command<Commands::MoveRailVehicle>::Do(_px_go, w->index, t->First()->Last()->index, MoveRailVehicleFlags::MoveChain)); }
	VehicleOrderID n{0};
	for (StationID id : {l.far_id, l.near_id}) { Order o; o.MakeGoToStation(id); if (CmdInsertOrder(_px_go, InsertOrderCmdData(t->index, n, o)).Failed()) s += " order"; ++n; }
	done("start", Command<Commands::StartStopVehicle>::Do(_px_go, t->index, false));
	l.trains.push_back(t->index);
	}
	l.train = t->index; l.moved_at = _px_rob_step;
	uint length = 0; for (const Train *u = t->First(); u != nullptr; u = u->Next()) length += u->gcache.cached_veh_length;
	Debug(misc, 0, "LINE {} from {} to {} train {} of {}/16 tiles, {} plain pieces, {} depots, faults in building {} |{}", y, l.x, l.end, t->index, length, l.plain.size(), l.depots.size(), bad, s);
	_px_lines.push_back(std::move(l));
	return true;
}

static bool ConDumpRoadTypes(std::span<std::string_view> argv)
''')
sub("src/console_cmds.cpp", '''	IConsole::CmdRegister("scrollto",                ConScrollToTile);
''', '''	IConsole::CmdRegister("scrollto",                ConScrollToTile);
	IConsole::CmdRegister("held", ConPxHeld);
	IConsole::CmdRegister("flat", ConPxFlat);
	IConsole::CmdRegister("around", ConPxAround);
	IConsole::CmdRegister("who", ConPxWho);
	IConsole::CmdRegister("sheds", ConPxDepots);
	IConsole::CmdRegister("send", ConPxSend);
	IConsole::CmdRegister("line", ConPxLine);
	IConsole::CmdRegister("rob", ConPxRob);
	IConsole::CmdRegister("world", ConPxWorld);
	IConsole::CmdRegister("robstat", ConPxRobStat);
	IConsole::CmdRegister("at", ConPxAt);
	IConsole::CmdRegister("act", ConPxAct);
	IConsole::CmdRegister("calm", ConPxCalm);
''')

#!/usr/bin/env python3
"""For tests only, never in a program that is handed out. Usage: <this> <source folder> [undo]

Writes how the question "is there a way for this train at all" was answered: what the pathfinder says from both ends of the train, how many pieces of track the walk came to, and whether it arrived.
PX_WAY=<number that commands know the train by>, or 0 for every train.
PX_WAY_ASK=<steps>: so often the question is asked for every train that drives, wherever it is, and nothing is done with the answer: "WAY ASK <step> <train> <goal> no way" is a line in the log, so
that it can be held against what becomes of the train (ask-worlds.sh does that).   PX_WAY marks the places.
"""
import sys
undo = "undo" in sys.argv; p = sys.argv[1] + "/src/train_way.cpp"; s = open(p, encoding="utf-8").read()
T = [("/**\n * Goes over every track that a train can come to,", "#include \"debug.h\" // PX_WAY\nstatic bool TellsWay(const Train *t) { const char *c = std::getenv(\"PX_WAY\"); return c != nullptr && (std::string_view(c) == \"0\" || std::string_view(c) == fmt::format(\"{}\", t->First()->index.base())); } // PX_WAY\n"),
     ("		while (!this->arrived && (!this->open.empty()", "		struct Told { TrackWalk *w; ~Told() { if (TellsWay(w->train)) Debug(misc, 0, \"WAY {}: {} pieces of track, {}\", w->train->index, w->seen.size(), w->arrived ? \"arrived\" : \"NOT ARRIVED\"); } } told{this}; // PX_WAY\n"),
     ("	if (MayFindWay(consist, consist->GetMovingFront(), false)", "	if (TellsWay(consist)) Debug(misc, 0, \"WAY {}: to {} from {}x{} {}, from {}x{} {}\", consist->index, consist->current_order.GetDestination().base(), TileX(consist->GetMovingFront()->tile), TileY(consist->GetMovingFront()->tile), MayFindWay(consist, consist->GetMovingFront(), false) ? \"maybe\" : \"no way\", TileX(consist->GetMovingBack()->tile), TileY(consist->GetMovingBack()->tile), MayFindWay(consist, consist->GetMovingBack(), true) ? \"maybe\" : \"no way\"); // PX_WAY\n")]
new = s
if undo:
    new = "\n".join(l for l in s.split("\n") if "PX_WAY" not in l)
else:
    for a, b in T: assert new.count(a) == 1, "train_way.cpp has changed: " + a; new = new.replace(a, b + a)
open(p, "w", encoding="utf-8").write(new)
p = sys.argv[1] + "/src/train_cmd.cpp"; s = open(p, encoding="utf-8").read(); a = "	/* One that is only put together in the window for templates stands nowhere, so there is nothing to drive. */\n	if (this->IsVirtual()) return true;\n"
b = """	static const uint64_t px_way_ask = []() { uint64_t n = 0; for (const char *c = std::getenv("PX_WAY_ASK"); c != nullptr && *c >= '0' && *c <= '9'; c++) n = n * 10 + (*c - '0'); return n; }(), px_way_first = _scaled_tick_counter; // PX_WAY
	if (const Train *v = this->Primary(); px_way_ask != 0 && (_scaled_tick_counter - px_way_first) % px_way_ask == 0 && (v->current_order.IsBaseStationOrder() || v->current_order.IsType(OT_GOTO_DEPOT)) && !v->IsInDepot() && !v->vehstatus.Test(VehState::Crashed) && HasNoWay(v)) { // PX_WAY
		const Train *f = v->GetMovingFront(); // PX_WAY
		Debug(misc, 0, "WAY ASK {} {} {} no way, front on {}x{} track {} way {} {}, back on {}x{} track {}, length {}, speed {}", _scaled_tick_counter - px_way_first, v->index, v->current_order.GetDestination().base(), TileX(f->tile), TileY(f->tile), to_underlying(f->track), f->GetVehicleTrackdir(), IsTrainOnBuriedRail(f) ? "below" : (f->track & TRACK_BIT_WORMHOLE) != 0 ? "wormhole" : IsTileType(f->tile, TileType::TunnelBridge) ? "ramp" : IsTileType(f->tile, TileType::Station) ? "station" : "plain", TileX(v->GetMovingBack()->tile), TileY(v->GetMovingBack()->tile), to_underlying(v->GetMovingBack()->track), v->gcache.cached_total_length, v->cur_speed); } // PX_WAY
"""
if undo: s = s.replace(b, "")
else: assert s.count(a) == 1, "train_cmd.cpp has changed"; s = s.replace(a, a + b)
open(p, "w", encoding="utf-8").write(s); print("undone" if undo else "done")

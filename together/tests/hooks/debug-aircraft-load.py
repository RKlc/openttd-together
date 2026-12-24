#!/usr/bin/env python3
"""Diagnosis only: makes the loader say which aircraft it refuses and why. Usage: debug-aircraft-load.py <source folder>"""
import sys
p = sys.argv[1] + "/src/pbs_air.cpp"; s = open(p, encoding="utf-8").read()
a = '''				SlErrorCorrupt("Aircraft real reservation lies outside its virtual route");
'''
assert s.count(a) == 1
if "DIAG aircraft" not in s:
    s = s.replace(a, '''				std::string diag;
				for (const auto &r : v->reserved_path) diag += fmt::format(" R({}x{} tracks {:x} type {})", TileX(r.tile), TileY(r.tile), (uint)r.tracks, (uint)GetAirportTileType(r.tile));
				for (const auto &r : v->virtual_path) diag += fmt::format(" V({}x{} {:x})", TileX(r.tile), TileY(r.tile), (uint)r.trackdirs);
				for (const auto &r : v->planned_path) diag += fmt::format(" P({}x{} {})", TileX(r.tile), TileY(r.tile), (uint)r.td);
				Debug(sl, 0, "DIAG aircraft {} state {} goal {} tile {}x{} type {} pos {}.{}.{} speed {} trackdir {} next_trackdir {} flags {:x} status {:x} runway {} taxi_runways {} legacy {} entered {} taxi {} push {} order {}{}",
						v->index, (uint)v->state, (uint)v->Next()->state, TileX(v->tile), TileY(v->tile), IsTaxiTile(v->tile) ? (int)GetAirportTileType(v->tile) : -1, v->x_pos, v->y_pos, v->z_pos, v->cur_speed,
						(uint)v->trackdir, (uint)v->next_trackdir, (uint)v->flags, (uint)v->vehstatus.base(), v->reserved_runway == INVALID_TILE ? -1 : (int)v->reserved_runway.base(), v->taxi_runways.size(),
						v->junction_legacy, v->junction_entered, v->taxi_progress, v->pushback_progress, (uint)v->current_order.GetType(), diag);
''' + a)
    if '#include "debug.h"' not in s: s = s.replace('#include "stdafx.h"\n', '#include "stdafx.h"\n#include "debug.h"\n', 1)
    open(p, "w", encoding="utf-8").write(s)
print("the loader now names the aircraft it refuses")

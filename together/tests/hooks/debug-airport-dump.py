#!/usr/bin/env python3
"""For tests only, never in a program that is handed out. Usage: <this> <source folder> [undo]

With PX_AIRDUMP=1 the program says once, when a game starts, what each airport of the NewGRF sets is made of: for every
tile its place, kind, tracks, direction, and which picture of the set it shows in each of the four directions.
"""
import sys
undo = "undo" in sys.argv; root = sys.argv[1]
def sub(path, a, b):
    p = root + "/" + path; s = open(p, encoding="utf-8").read()
    if undo: a, b = b, a
    assert s.count(a) == 1, (path, s.count(a), a[:70]); open(p, "w", encoding="utf-8").write(s.replace(a, b))
sub("src/station_cmd.cpp", '#include "station_cmd.h"\n', '#include "station_cmd.h"\n#include "newgrf_airporttiles.h"\n#include "strings_func.h"\n')
sub("src/station_cmd.cpp", '''void OnTick_Station()
{
''', '''void OnTick_Station()
{
	static bool dumped = std::getenv("PX_AIRDUMP") == nullptr;
	if (!dumped) {
		dumped = true;
		for (uint i = 0; i < NUM_AIRPORTS; i++) {
			const AirportSpec *as = AirportSpec::GetWithoutOverride(i);
			if (!as->enabled || as->grf_prop.grffile == nullptr) continue;
			for (uint l = 0; l < as->layouts.size(); l++) {
				const auto &lay = as->layouts[l];
				Debug(misc, 0, "AIR {} local {} name '{}' air type {} layout {} size {}x{} tiles {}", i, as->grf_prop.local_id, GetString(as->name), as->airtype, l, lay.size_x, lay.size_y, lay.tiles.size());
				for (uint pos = 0; pos < lay.tiles.size(); pos++) {
					const auto &t = lay.tiles[pos];
					std::string g;
					for (DiagDirection d = DiagDirection::Begin; d < DiagDirection::End; d++) { const auto v = MakeAirportTileGraphics(static_cast<uint8_t>(i), l, pos, d); g += v.has_value() ? fmt::format(" {}", v->tile_id) : " -"; }
					Debug(misc, 0, "TILE {} {} {} {} type {} apron {} dir {} tracks {} runways {} coarse {} pictures{}", i, l, pos % std::max<uint>(1, lay.size_x), pos / std::max<uint>(1, lay.size_x), to_underlying(t.type), to_underlying(t.apron_type), to_underlying(t.dir), to_underlying(t.trackbits), to_underlying(t.runway_directions), to_underlying(t.at_gfx), g);
				}
			}
		}
	}
''')
print("undone" if undo else "done")

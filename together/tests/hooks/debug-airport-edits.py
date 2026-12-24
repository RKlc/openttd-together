#!/usr/bin/env python3
"""For tests only, never in a program that is handed out. Usage: <this> <source folder> [undo]

Adds two things that are asleep until the environment asks for them:
PX_EDITS=<n>     every n ticks one airport of a company is changed at random, the way a player would change it: tracks,
                 ground, looks, aprons, hangars, buildings, runways, tiles added and removed, the surface. Each command is
                 tried first and then done; both must agree. Afterwards every tile that still has the look of the airport
                 it was built with must still be the kind of tile that look shows. Faults are logged as "EDITS FAULT",
                 once a year the counts as "EDITS".
PX_EDITS_FROM=<year>   not before that year, so that a script can first buy its aircraft.
PX_ROTATION=<0 to 3>, PX_AIRTYPE=<0 to 4>   how the airports of scripts are turned and which surface they get.
"""
import sys
undo = "undo" in sys.argv; root = sys.argv[1]
def sub(path, a, b):
    p = root + "/" + path; s = open(p, encoding="utf-8").read()
    if undo: a, b = b, a
    assert s.count(a) == 1, (path, s.count(a), a[:70]); open(p, "w", encoding="utf-8").write(s.replace(a, b))
sub("src/script/api/script_airport.cpp", "Do(tile, type, 0, INVALID_AIRTYPE, DiagDirection::NE, ",
    'Do(tile, type, 0, getenv("PX_AIRTYPE") != nullptr ? static_cast<AirType>(getenv("PX_AIRTYPE")[0] - \'0\') : INVALID_AIRTYPE, getenv("PX_ROTATION") != nullptr ? static_cast<DiagDirection>(getenv("PX_ROTATION")[0] - \'0\') : DiagDirection::NE, ')
sub("src/station_cmd.cpp", '#include "station_cmd.h"\n', '#include "station_cmd.h"\n#include "airport_cmd.h"\n#include "core/backup_type.hpp"\n#include <map>\n')
sub("src/station_cmd.cpp", '''void OnTick_Station()
{
''', '''static void TestAirportEdits()
{
	const auto number = [](const char *c) { int n = 0; for (; c != nullptr && *c >= '0' && *c <= '9'; c++) n = n * 10 + *c - '0'; return n; };
	static const int every = number(getenv("PX_EDITS"));
	static const int from = number(getenv("PX_EDITS_FROM"));
	if (every == 0 || _tick_counter % every != 0 || CalTime::CurYear() < from) return;
	static std::map<std::pair<uint, bool>, uint> counts;
	static uint32_t seed = 1; // Of its own: the game's random numbers stay as they would be.
	const auto rnd = [&](uint n) { seed = seed * 1664525 + 1013904223; return (seed >> 8) % n; };

	std::vector<Station *> airports;
	for (Station *st : Station::Iterate()) {
		if (st->airport.type == AT_CUSTOM && st->airport.tile != INVALID_TILE && Company::IsValidID(st->owner)) airports.push_back(st);
	}
	if (airports.empty()) return;
	Station *st = airports[rnd(static_cast<uint>(airports.size()))];
	const AirType at = st->airport.air_type;
	const StationID id = st->index;
	const auto near_tile = [&] { return TileXY(Clamp<int>(TileX(st->airport.tile) + rnd(st->airport.w + 2) - 1, 1, Map::MaxX() - 2), Clamp<int>(TileY(st->airport.tile) + rnd(st->airport.h + 2) - 1, 1, Map::MaxY() - 2)); };
	TileIndex t = near_tile();
	const DiagDirection dir = static_cast<DiagDirection>(rnd(4));
	static const AirportTileType types[] = {ATT_APRON_NORMAL, ATT_APRON_HELIPAD, ATT_APRON_HELIPORT, ATT_HANGAR_STANDARD, ATT_INFRASTRUCTURE_WITH_CATCH, ATT_INFRASTRUCTURE_NO_CATCH};
	const AirportTileType type = types[rnd(6)];
	const AirportTiles look = static_cast<AirportTiles>(type == ATT_INFRASTRUCTURE_WITH_CATCH ? rnd(5) : type == ATT_INFRASTRUCTURE_NO_CATCH ? ATTG_NO_CATCH_FLAG + rnd(6) : 0);
	const bool on = rnd(2) != 0;
	const Track track = static_cast<Track>(rnd(6));
	const uint8_t gfx = rnd(22);
	const AirType other = static_cast<AirType>(rnd(4) == 0 ? AIRTYPE_GRAVEL : rnd(2) == 0 ? AIRTYPE_ASPHALT : AIRTYPE_DARK);
	const uint what = rnd(1500) == 0 ? 9 : rnd(9);
	TileIndex far_end = INVALID_TILE;
	if (what == 5) {
		/* A row of taxiway long enough for a runway is rare, so look for one. */
		for (uint n = 0; n < 60 && far_end == INVALID_TILE; n++) {
			const TileIndex from = near_tile();
			const TileIndexDiffC step = TileIndexDiffCByDiagDir(static_cast<DiagDirection>(rnd(4)));
			const int length = 4 + rnd(4);
			bool free = true;
			for (int i = 0; i <= length && free; i++) {
				const TileIndex next = TileAddWrap(from, step.x * i, step.y * i);
				free = next != INVALID_TILE && st->TileBelongsToAirport(next) && IsSimpleTrack(next);
			}
			if (free) { t = from; far_end = TileAddWrap(from, step.x * length, step.y * length); }
		}
	}
	if (what == 6 && !st->airport.runways.empty()) t = st->airport.runways[rnd(static_cast<uint>(st->airport.runways.size()))];

	AutoRestoreBackup company(_current_company, st->owner);
	const auto run = [&](DoCommandFlags flags) -> CommandCost {
		switch (what) {
			case 0: return CmdAddRemoveTracksToAirport(flags, t, t, at, on, track);
			case 1: return CmdAirportToggleGround(flags, t, t, at, false);
			case 2: return CmdAirportChangeTrackGFX(flags, t, t, at, gfx, false);
			case 3: return CmdChangeAirportTiles(flags, t, t, at, type, look, dir, true, false);
			case 4: return CmdChangeAirportTiles(flags, t, t, at, type, look, dir, false, false);
			case 5: return far_end == INVALID_TILE ? CMD_ERROR : CmdChangeAirportTiles(flags, t, far_end, at, on ? ATT_RUNWAY_START_ALLOW_LANDING : ATT_RUNWAY_START_NO_LANDING, ATTG_DEFAULT_GFX, DiagDirection::NE, true, false);
			case 6: {
				if (!IsAirportTile(t) || !IsRunwayExtreme(t)) return CMD_ERROR;
				const DiagDirection along = GetRunwayExtremeDirection(t);
				const TileIndex end = GetRunwayExtreme(t, IsRunwayEnd(t) ? ReverseDiagDir(along) : along);
				return end == INVALID_TILE ? CMD_ERROR : CmdChangeAirportTiles(flags, t, end, at, ATT_RUNWAY_START_ALLOW_LANDING, ATTG_DEFAULT_GFX, DiagDirection::NE, false, false);
			}
			case 7: return IsAirportTile(t) ? CMD_ERROR : CmdAddRemoveAirportTiles(flags, t, t, true, at, id, false);
			case 8: return rnd(5) != 0 && flags.None() ? CMD_ERROR : CmdAddRemoveAirportTiles(flags, t, t, false, at, StationID::Invalid(), false);
			default: return CmdChangeAirType(flags, st->airport.tile, other);
		}
	};
	const bool possible = IsAirportTile(t) ? GetStationIndex(t) == id && run({}).Succeeded() : what >= 7 && run({}).Succeeded();
	if (possible && run(DoCommandFlag::Execute).Failed()) Debug(misc, 0, "EDITS FAULT: command {} at {} was possible and then failed", what, t);
	counts[{what, possible}]++;

	for (const Station *s : Station::Iterate()) {
		for (const auto &[tile, appearance] : s->airport.tile_graphics) {
			const char *fault = nullptr;
			if (!IsValidTile(tile) || !s->TileBelongsToAirport(tile)) { fault = "is no tile of the airport"; Debug(misc, 0, "EDITS FAULT: after command {} tile {} {}", what, tile, fault); continue; }
			const AirportTileTable *source = GetAirportTileGraphicsSource(appearance.graphics);
			if (source == nullptr) continue;
			const DiagDirection rotation = appearance.graphics.source_rotation;
			if (!HasAirtypeGfx(tile)) fault = "has two looks";
			if (source->type != GetAirportTileType(tile)) fault = "is of another kind than its look";
			else if (IsPlainRunway(tile) && GetPlainRunwayDirections(tile) != static_cast<Direction>((to_underlying(source->runway_directions) + 2 * to_underlying(rotation)) % 8)) fault = "is a runway in another direction than its look";
			else if (IsRunwayExtreme(tile) && GetRunwayExtremeDirection(tile) != RotateDiagDir(source->dir, rotation)) fault = "is a runway end in another direction than its look";
			else if (IsHangar(tile) && GetHangarDirection(tile) != RotateDiagDir(source->dir, rotation)) fault = "is a hangar in another direction than its look";
			if (fault != nullptr) Debug(misc, 0, "EDITS FAULT: after command {} tile {} {}", what, tile, fault);
		}
	}
	static CalTime::Year year = CalTime::CurYear();
	if (year != CalTime::CurYear()) {
		year = CalTime::CurYear();
		std::string line; uint looks = 0;
		for (const auto &[key, n] : counts) if (key.second) line += fmt::format(" {}:{}", key.first, n);
		for (const Station *s : Station::Iterate()) looks += static_cast<uint>(s->airport.tile_graphics.size());
		Debug(misc, 0, "EDITS {}: {} airports, {} tiles with the look they were built with, done{}", year, airports.size(), looks, line);
	}
}

void OnTick_Station()
{
	TestAirportEdits();
''')
print("undone" if undo else "done")

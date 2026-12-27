#!/usr/bin/env python3
"""For tests only, never in a program that is handed out. Usage: <this> <source folder> [undo]

pictures-check [<words>]    buys every vehicle of all graphics sets, or those whose names hold these words, once with each load that it can carry, and asks every part of it for its pictures: on the map in all eight directions, in the
                            depot, in the details and in the lists, empty and full, with 32 different random numbers. Each part that has none with some load is a line "PICTURES no picture": there the game takes its picture with
                            another load. The last line counts them, and how often no other load had one either, for then a vehicle of the original game is drawn: it has to say 0. It needs a map with some flat land and a lake, and it leaves its depots there.
"""
import sys
undo = "undo" in sys.argv; root = sys.argv[1]
def sub(path, a, b):
    p = root + "/" + path; s = open(p, encoding="utf-8").read()
    if undo: a, b = b, a
    assert s.count(a) == 1, (path, s.count(a), a[:70]); open(p, "w", encoding="utf-8").write(s.replace(a, b))
sub("src/console_cmds.cpp", '''static bool ConZoomToLevel(std::span<std::string_view> argv)
{
''', '''#include "vehicle_cmd.h"
#include "rail_cmd.h"
#include "road_cmd.h"
#include "water_cmd.h"
#include "airport_cmd.h"
#include "depot_map.h"
#include "station_map.h"
#include "rail_map.h"
#include "road_map.h"
#include "cargopacket.h"
#include "cargotype.h"
#include "articulated_vehicles.h"
#include "newgrf_engine.h"
#include "roadveh.h"
#include "vehicle_func.h"
#include <map>
static bool ConPicturesCheck(std::span<std::string_view> argv)
{
	const std::string words = argv.size() > 1 ? std::string(argv[1]) : std::string();
	const DoCommandFlags go{DoCommandFlag::Execute};
	const CompanyID owner = _local_company < MAX_COMPANIES ? _local_company : CompanyID(0);
	AutoRestoreBackup cur_company(_current_company, owner);
	_settings_game.difficulty.infinite_money = true;
	std::array<TileIndex, to_underlying(VehicleType::CompanyEnd)> depots;
	depots.fill(INVALID_TILE);
	for (TileIndex t(0); t < Map::Size(); ++t) {
		if (depots[0] == INVALID_TILE && Command<Commands::BuildRailDepot>::Do(go, t, RAILTYPE_RAIL, DiagDirection::SE, DepotDesign::Track, {}).Succeeded()) { depots[0] = t; continue; }
		if (depots[1] == INVALID_TILE && Command<Commands::BuildRoadDepot>::Do(go, t, ROADTYPE_ROAD, DiagDirection::SE).Succeeded()) { depots[1] = t; continue; }
		if (depots[2] == INVALID_TILE && Command<Commands::BuildShipDepot>::Do(go, t, Axis::X, false).Succeeded()) { depots[2] = t; continue; }
		if (depots[3] == INVALID_TILE) for (uint8_t kind : {AT_INTERCON, AT_INTERNATIONAL, AT_LARGE, AT_METROPOLITAN, AT_COMMUTER, AT_SMALL}) {
			if (depots[3] != INVALID_TILE || Command<Commands::BuildAirport>::Do(go, t, kind, 0, INVALID_AIRTYPE, DiagDirection::NE, StationID::Invalid(), false).Failed()) continue;
			for (TileIndex h : Station::GetByTile(t)->airport) if (depots[3] == INVALID_TILE && IsHangarTile(h)) depots[3] = h;
		}
	}
	Debug(misc, 0, "PICTURES depots at {} {} {} {}", depots[0], depots[1], depots[2], depots[3]);
	uint engines = 0, bought = 0, asked = 0, gaps = 0, not_bought = 0, vehicles = 0, none = 0;
	std::map<std::string, uint> refusals;
	for (Engine *e : Engine::Iterate()) {
		if (!e->IsEnabled() || e->GetGRF() == nullptr) continue;
		const std::string name = GetString(STR_ENGINE_NAME, PackEngineNameDParam(e->index, EngineNameContext::Generic));
		if (!words.empty() && name.find(words) == std::string::npos) continue;
		const TileIndex depot = depots[to_underlying(e->type)];
		if (depot == INVALID_TILE) continue;
		e->company_avail.Set(owner);
		if (e->type == VehicleType::Train) {
			for (uint i = 0; i < to_underlying(RAILTYPE_END); i++) if (e->VehInfo<RailVehicleInfo>().railtypes.Test(static_cast<RailType>(i))) { SetRailType(depot, static_cast<RailType>(i)); break; }
		} else if (e->type == VehicleType::Road) {
			const RoadType rt = e->VehInfo<RoadVehicleInfo>().roadtype;
			SetRoadTypes(depot, RoadTypeIsRoad(rt) ? rt : INVALID_ROADTYPE, RoadTypeIsTram(rt) ? rt : INVALID_ROADTYPE);
		}
		engines++;
		struct Part { std::string with, without, where; uint16_t local; bool custom; };
		std::map<uint, Part> parts;
		CargoTypes loads = GetUnionOfArticulatedRefitMasks(e->index, true);
		if (IsValidCargoType(e->GetDefaultCargoType())) loads.Set(e->GetDefaultCargoType());
		if (loads == CargoTypes{}) loads.Set(CargoType{});
		bool once = false;
		for (CargoType c : loads) {
			if (!CargoSpec::Get(c)->IsValid()) continue;
			CommandCost r = Command<Commands::BuildVehicle>::Do(go, depot, e->index, false, c, ClientID{});
			if (r.Failed()) { if (!once) refusals[r.GetErrorMessage() == INVALID_STRING_ID ? std::string("no reason given") : GetString(r.GetErrorMessage())]++; continue; }
			once = true; bought++;
			Vehicle *front = Vehicle::Get(r.GetResultData<VehicleID>().value());
			uint n = 0;
			for (Vehicle *u = front; u != nullptr; u = u->Next(), n++) {
				if (e->type == VehicleType::Aircraft && n > 0) break;
				auto &part = parts[n];
				part.local = u->GetEngine()->grf_prop.local_id;
				uint8_t spritenum = 0;
				switch (u->type) {
					case VehicleType::Train: spritenum = Train::From(u)->spritenum; break;
					case VehicleType::Road: spritenum = RoadVehicle::From(u)->spritenum; break;
					default: spritenum = u->spritenum; break;
				}
				part.custom = IsCustomVehicleSpriteNum(spritenum);
				if (!part.custom) continue;
				std::string where;
				for (bool full : {false, true}) {
					if (full) { if (u->cargo_cap == 0) break; u->cargo.Append(CargoPacket::Create(StationID(0), u->cargo_cap, Source{})); }
					const auto bits = u->random_bits;
					for (uint i = 0; i < 32; i++) {
						u->random_bits = static_cast<decltype(u->random_bits)>(i * 0x2011 + (i << 5));
						for (const auto &[kind, letter] : {std::pair{EngineImageType::OnMap, 'm'}, std::pair{EngineImageType::InDepot, 'd'}, std::pair{EngineImageType::InDetails, 'i'}, std::pair{EngineImageType::InList, 'l'}}) {
							for (Direction dir : {Direction::W, Direction::E, Direction::N, Direction::NE, Direction::SE, Direction::S, Direction::SW, Direction::NW}) {
								if (kind != EngineImageType::OnMap && dir != Direction::W && dir != Direction::E) continue;
								VehicleSpriteSeq seq;
								GetCustomVehicleSprite(u, dir, kind, &seq); asked++;
								if (seq.IsValid()) continue;
								if (!GetCustomVehicleSpriteOfOtherLoad(u, dir, kind, &seq)) none++;
								if (where.find(full ? static_cast<char>(letter - 32) : letter) == std::string::npos) where += full ? static_cast<char>(letter - 32) : letter;
							}
						}
					}
					u->random_bits = bits;
				}
				std::string load = GetString(CargoSpec::Get(c)->name);
				if (where.empty()) { part.with += (part.with.empty() ? "" : ", ") + load; } else { part.without += (part.without.empty() ? "" : ", ") + load; if (part.where.size() < where.size()) part.where = where; }
			}
			Command<Commands::SellVehicle>::Do(go, front->tile, front->index, SellVehicleFlags::SellChain, ClientID{});
		}
		if (!once) { not_bought++; Debug(misc, 0, "PICTURES cannot be bought: {} | {:X} | {}", name, e->grf_prop.local_id, GetGRFConfig(e->GetGRFID())->GetName()); }
		VehicleSpriteSeq icon;
		if (IsCustomVehicleSpriteNum(e->type == VehicleType::Train ? e->VehInfo<RailVehicleInfo>().image_index : e->type == VehicleType::Road ? e->VehInfo<RoadVehicleInfo>().image_index : e->type == VehicleType::Ship ? e->VehInfo<ShipVehicleInfo>().image_index : e->VehInfo<AircraftVehicleInfo>().image_index)) {
			GetCustomVehicleIcon(e->index, Direction::W, EngineImageType::Purchase, &icon);
			if (!icon.IsValid()) Debug(misc, 0, "PICTURES none for buying: {} | {:X} | {}", name, e->grf_prop.local_id, GetGRFConfig(e->GetGRFID())->GetName());
		}
		bool gap = false;
		for (const auto &[n, part] : parts) {
			if (part.without.empty()) continue;
			gaps++; gap = true;
			Debug(misc, 0, "PICTURES no picture: {} | part {} | {:X} | {} | {} | without: {} | with: {}", name, n, part.local, GetGRFConfig(e->GetGRFID())->GetName(), part.where, part.without, part.with);
		}
		if (gap) vehicles++;
	}
	for (const auto &[why, n] : refusals) Debug(misc, 0, "PICTURES {} loads refused: {}", n, why);
	Debug(misc, 0, "PICTURES over: {} vehicles, {} bought, {} could not be bought at all, asked {} times; {} parts of {} vehicles have no picture with some load, and {} times another load gave none either", engines, bought, not_bought, asked, gaps, vehicles, none);
	return true;
}

static bool ConZoomToLevel(std::span<std::string_view> argv)
{
''')
sub("src/console_cmds.cpp", '''	IConsole::CmdRegister("zoomto",                  ConZoomToLevel);
''', '''	IConsole::CmdRegister("zoomto",                  ConZoomToLevel);
	IConsole::CmdRegister("pictures-check",          ConPicturesCheck);
''')
print("undone" if undo else "done")

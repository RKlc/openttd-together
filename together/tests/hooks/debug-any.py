#!/usr/bin/env python3
"""For tests only, never in a program that is handed out. Usage: <this> <source folder> [undo]        after debug-network.py, whose random player it teaches the rest

Any order of the game at all. The random player of debug-network.py gives about sixty kinds of orders, each written by hand. Here every order of the list is
given, with parameters that are made up by their types: a tile where something stands, the height of what lies there, a vehicle, station or depot that there is.
Most are refused, which costs little; the others are what a player could have clicked. It is the kinds 67 and up of PX_PLAY_KINDS.
PX_ANY=<names>    only orders whose name has one of these in it, such as Buried,Bridge
PX_NOT=<names>    not those
Every 2000 orders the log has a line ANY for each kind of order: how many were given, and how many tries that took.
Left out: what only a host, a script or a cheat can do, and the pause.
"""
import sys
undo = "undo" in sys.argv; root = sys.argv[1]
def sub(path, a, b):
    p = root + "/" + path; s = open(p, encoding="utf-8").read()
    if undo: a, b = b, a
    assert s.count(a) == 1, (path, s.count(a), a[:70]); open(p, "w", encoding="utf-8").write(s.replace(a, b))
sub("src/misc.cpp", "	uint what = rnd(67);\n", "	uint what = rnd(90);\n")
sub("src/misc.cpp", "			case 65: case 66: { // One more stop of a station", """			case 67: case 68: case 69: case 70: case 71: case 72: case 73: case 74: case 75: case 76: case 77: case 78: case 79: case 80: case 81: case 82: case 83: case 84: case 85: case 86: case 87: case 88: case 89: {
				extern bool TestGiveAnyOrder(uint32_t);
				sent = TestGiveAnyOrder(rnd(UINT32_MAX));
				break;
			}
			case 65: case 66: { // One more stop of a station""")
end = "const CommandPayloadBase::Operations CommandPayloadSerialisable<TraceRestrictFollowUpCmdData>::operations = PayloadOpsBuilder::Build<TraceRestrictFollowUpCmdData>();\n"
sub("src/command_table.cpp", end, end + r'''
#include "autoreplace_base.h"
#include "bridge_map.h"
#include "company_base.h"
#include "company_func.h"
#include "core/backup_type.hpp"
#include "debug.h"
#include "depot_base.h"
#include "engine_base.h"
#include "engine_func.h"
#include "external_city.h"
#include "goal_base.h"
#include "group.h"
#include "industry.h"
#include "league_base.h"
#include "newgrf_object.h"
#include "newgrf_roadstop.h"
#include "newgrf_station.h"
#include "object_base.h"
#include "order_base.h"
#include "plans_base.h"
#include "rail_map.h"
#include "road_map.h"
#include "road_func.h"
#include "rail.h"
#include "road.h"
#include "roadstop_base.h"
#include "roadveh.h"
#include "ship.h"
#include "signs_base.h"
#include "station_base.h"
#include "story_base.h"
#include "tbtr_template_vehicle.h"
#include "town.h"
#include "tracerestrict.h"
#include "train.h"
#include "tunnelbridge_map.h"
#include "underground_rail.h"
#include "underground_road.h"
#include "waypoint_base.h"

/** Makes up the parameters of an order. */
struct AnyOrder {
	static inline uint32_t seed = 1;
	static inline TileIndex place{};      ///< Where the order is given.
	static inline int16_t level = 0;      ///< How high what lies there is.
	static inline DepotID depot{};        ///< The depot there.
	static inline StationID station{};    ///< The station there.
	static inline uint32_t target = UINT32_MAX; ///< The vehicle or schedule whose orders are meant, if the next number is that.
	static inline bool templates = false; ///< Whether the order is one of the window for templates.

	static uint Rnd(uint n) { seed = seed * 1664525 + 1013904223; return n == 0 ? 0 : (seed >> 8) % n; }

	static TileIndex Near(TileIndex t, int r)
	{
		return TileXY(Clamp<int>(int(TileX(t)) + int(Rnd(2 * r + 1)) - r, 1, Map::MaxX() - 1), Clamp<int>(int(TileY(t)) + int(Rnd(2 * r + 1)) - r, 1, Map::MaxY() - 1));
	}

	static bool IsVirtual(const Vehicle *v) { return v->type == VehicleType::Train && Train::From(v)->IsVirtual(); }

	template <typename Titem, typename Tpred>
	static const Titem *Pick(Tpred pred)
	{
		std::vector<const Titem *> l;
		for (const Titem *i : Titem::Iterate()) if (pred(i)) l.push_back(i);
		return l.empty() ? nullptr : l[Rnd(static_cast<uint>(l.size()))];
	}

	template <typename Titem, typename Tid>
	static void PickID(Tid &id)
	{
		id = Tid::Invalid();
		if (Rnd(12) == 0) return;
		const Titem *i = nullptr;
		if constexpr (requires(const Titem *x) { x->owner; }) { if (Rnd(8) != 0) i = Pick<Titem>([](const Titem *x) { return x->owner == _current_company; }); }
		if (i == nullptr) i = Pick<Titem>([](const Titem *) { return true; });
		if (i != nullptr) id = i->index;
	}

	/** Choose a place where there is something to do, mostly something of the company's own. */
	static void NewPlace()
	{
		place = TileXY(1 + Rnd(Map::MaxX() - 1), 1 + Rnd(Map::MaxY() - 1));
		depot = DepotID::Invalid();
		station = StationID::Invalid();
		auto own_tile = [&](auto pred) { for (uint i = 0; i < 400; i++) { const TileIndex t = TileXY(1 + Rnd(Map::MaxX() - 1), 1 + Rnd(Map::MaxY() - 1)); if (pred(t)) { place = t; return; } } };
		bool have_level = false;
		switch (Rnd(16)) {
			case 0: case 1: if (!_buried_tracks.empty()) { const auto &r = std::next(_buried_tracks.begin(), Rnd(static_cast<uint>(_buried_tracks.size())))->second; place = r.tile; level = r.level; have_level = true; if (r.facility != UINT16_MAX) station = StationID{r.facility}; } break;
			case 2: case 3: if (!_buried_roads.empty()) { const auto &r = std::next(_buried_roads.begin(), Rnd(static_cast<uint>(_buried_roads.size())))->second; place = r.tile; level = r.level; have_level = true; if (r.facility != UINT16_MAX) station = StationID{r.facility}; if (r.depot != UINT16_MAX) depot = DepotID{r.depot}; } break;
			case 4: case 5: if (const Depot *d = Pick<Depot>([](const Depot *d) { return IsValidTile(d->xy); }); d != nullptr) { place = d->xy; depot = d->index; if (d->IsBuried()) { level = d->buried_level; have_level = true; } } break;
			case 6: case 7: if (const Station *st = Pick<Station>([](const Station *st) { return st->owner == _current_company; }); st != nullptr) { place = Near(st->xy, 2); station = st->index; } break;
			case 15: own_tile([](TileIndex t) { return IsTileType(t, TileType::Railway) && HasSignals(t) && IsTileOwner(t, _current_company); }); break;
			case 8: own_tile([](TileIndex t) { return IsTileType(t, TileType::Railway) && IsTileOwner(t, _current_company); }); break;
			case 9: own_tile([](TileIndex t) { return IsTileType(t, TileType::Road); }); break;
			case 10: own_tile([](TileIndex t) { return IsTileType(t, TileType::TunnelBridge); }); break;
			case 11: own_tile([](TileIndex t) { return IsBridgeAbove(t); }); break;
			case 12: if (!_unfinished_portals.empty()) place = std::next(_unfinished_portals.begin(), Rnd(static_cast<uint>(_unfinished_portals.size())))->first; break;
			case 13: if (!_unfinished_road_portals.empty()) place = std::next(_unfinished_road_portals.begin(), Rnd(static_cast<uint>(_unfinished_road_portals.size())))->first; break;
			case 14: if (const Vehicle *v = Pick<Vehicle>([](const Vehicle *v) { return v->owner == _current_company && v->IsPrimaryVehicle() && !IsVirtual(v) && IsValidTile(v->tile); }); v != nullptr) place = v->tile; break;
			default: break;
		}
		if (!have_level) level = static_cast<int16_t>(int(TileHeight(place)) - int(Rnd(4)));
	}

	template <typename T>
	static void Number(T &v)
	{
		static constexpr int64_t LARGE[] = {15, 31, 63, 100, 255, 1000, 65535, -1};
		v = static_cast<T>(Rnd(12) == 0 ? LARGE[Rnd(lengthof(LARGE))] : Rnd(Rnd(3) == 0 ? 20 : 4));
	}

	static std::string Text()
	{
		static constexpr std::string_view TEXTS[] = {"", "Abc", "North Junction", "\u00dcber \u017dilina", "x", "A name that is as long as names are allowed to b"};
		std::string s{TEXTS[Rnd(lengthof(TEXTS))]};
		if (!s.empty() && s.size() < 20 && Rnd(3) != 0) s += fmt::format(" {}", Rnd(1000));
		return s;
	}

	template <typename T>
	static void Fill(T &v)
	{
		if constexpr (std::is_same_v<T, uint32_t>) {
			if (target != UINT32_MAX) { v = std::exchange(target, UINT32_MAX); return; }
		}
		if constexpr (std::is_same_v<T, bool>) {
			v = Rnd(2) == 0;
		} else if constexpr (std::is_same_v<T, TileIndex>) {
			v = Rnd(5) < 2 ? place : Rnd(3) == 0 ? Near(place, 12) : Near(place, 2);
			if (Rnd(4) == 0) v = Rnd(2) == 0 ? TileXY(TileX(v), TileY(place)) : TileXY(TileX(place), TileY(v));
		} else if constexpr (std::is_same_v<T, int16_t>) {
			v = static_cast<int16_t>(level + (Rnd(6) == 0 ? int(Rnd(3)) - 1 : 0));
			if (Rnd(30) == 0) v = INT16_MIN;
		} else if constexpr (std::is_same_v<T, VehicleID>) {
			/* The trains of the window for templates stand nowhere on the map, and only that window gives orders to them. */
			auto fits = [](const Vehicle *x) { return IsVirtual(x) == templates; };
			const Vehicle *w = nullptr;
			if (Rnd(10) != 0) w = Pick<Vehicle>([&](const Vehicle *x) { return fits(x) && x->owner == _current_company && x->IsPrimaryVehicle(); });
			if (w == nullptr) w = Pick<Vehicle>(fits);
			v = w == nullptr ? VehicleID::Invalid() : w->index;
		} else if constexpr (std::is_same_v<T, StationID>) {
			if (station != StationID::Invalid() && Rnd(4) != 0) v = station; else PickID<BaseStation>(v);
			if (Rnd(5) == 0) v = NEW_STATION;
		} else if constexpr (std::is_same_v<T, DepotID>) {
			if (depot != DepotID::Invalid() && Rnd(6) != 0) v = depot; else PickID<Depot>(v);
		} else if constexpr (std::is_same_v<T, EngineID>) {
			const VehicleType type = static_cast<VehicleType>(Rnd(4));
			const Engine *e = Pick<Engine>([&](const Engine *x) { return x->type == type && IsEngineBuildable(x->index, type, _current_company); });
			v = e == nullptr ? EngineID::Invalid() : e->index;
		} else if constexpr (std::is_same_v<T, RailType>) {
			std::vector<RailType> l; for (RailType r{}; r < RAILTYPE_END; r = static_cast<RailType>(to_underlying(r) + 1)) if (ValParamRailType(r)) l.push_back(r);
			v = l.empty() ? RAILTYPE_RAIL : l[Rnd(static_cast<uint>(l.size()))];
		} else if constexpr (std::is_same_v<T, RoadType>) {
			std::vector<RoadType> l; for (RoadType r{}; r < ROADTYPE_END; r = static_cast<RoadType>(to_underlying(r) + 1)) if (ValParamRoadType(r)) l.push_back(r);
			v = l.empty() ? ROADTYPE_ROAD : l[Rnd(static_cast<uint>(l.size()))];
		} else if constexpr (std::is_same_v<T, CompanyID> || std::is_same_v<T, Owner>) {
			const Company *c = Pick<Company>([](const Company *) { return true; });
			v = c == nullptr ? OWNER_NONE : static_cast<T>(c->index);
		} else if constexpr (std::is_same_v<T, TownID>) { PickID<Town>(v);
		} else if constexpr (std::is_same_v<T, IndustryID>) { PickID<Industry>(v);
		} else if constexpr (std::is_same_v<T, GroupID>) { PickID<Group>(v); if (Rnd(8) == 0) v = DEFAULT_GROUP;
		} else if constexpr (std::is_same_v<T, SignID>) { PickID<Sign>(v);
		} else if constexpr (std::is_same_v<T, PlanID>) { PickID<Plan>(v);
		} else if constexpr (std::is_same_v<T, TemplateID>) {
			const TemplateVehicle *t = Pick<TemplateVehicle>([](const TemplateVehicle *x) { return x->Prev() == nullptr && (x->owner == _current_company || Rnd(10) == 0); });
			v = t == nullptr ? TemplateID::Invalid() : t->index;
		} else if constexpr (std::is_same_v<T, OrderListID>) { PickID<OrderList>(v);
		} else if constexpr (std::is_same_v<T, TraceRestrictSlotID>) { PickID<TraceRestrictSlot>(v);
		} else if constexpr (std::is_same_v<T, TraceRestrictSlotGroupID>) { PickID<TraceRestrictSlotGroup>(v);
		} else if constexpr (std::is_same_v<T, TraceRestrictCounterID>) { PickID<TraceRestrictCounter>(v);
		} else if constexpr (std::is_same_v<T, StationClassID>) { v = static_cast<T>(Rnd(StationClass::GetClassCount()));
		} else if constexpr (std::is_same_v<T, RoadStopClassID>) { v = static_cast<T>(Rnd(RoadStopClass::GetClassCount()));
		} else if constexpr (std::is_same_v<T, ClientID>) { v = ClientID{};
		} else if constexpr (std::is_same_v<T, CargoType>) { v = Rnd(4) == 0 ? INVALID_CARGO : static_cast<CargoType>(Rnd(NUM_CARGO));
		} else if constexpr (std::is_same_v<T, std::string>) { v = Text();
		} else if constexpr (std::is_same_v<T, EncodedString>) {
		} else if constexpr (requires { T::MASK; typename T::ValueType; typename T::BaseType; }) {
			v = T(static_cast<typename T::BaseType>(Rnd(3) == 0 ? 0 : Rnd(2) == 0 ? 1U << Rnd(sizeof(typename T::BaseType) * 8) : Rnd(UINT32_MAX)));
		} else if constexpr (std::is_same_v<T, OrderTargetType>) {
			/* The number after it is that of a vehicle, or that of a schedule. */
			v = Rnd(2) == 0 ? OrderTargetType::Vehicle : OrderTargetType::OrderList;
			if (v == OrderTargetType::Vehicle) {
				VehicleID id; Fill(id); target = id.base();
			} else {
				const OrderList *ol = Pick<OrderList>([](const OrderList *x) { return x->IsPlayerCreated() && (x->GetCompany() == _current_company || Rnd(10) == 0); });
				target = ol == nullptr ? UINT32_MAX - 1 : ol->index.base();
			}
		} else if constexpr (std::is_enum_v<T>) {
			uint n = 6;
			if constexpr (requires { T::End; }) n = static_cast<uint>(to_underlying(T::End));
			v = static_cast<T>(Rnd(n == 0 || n > 255 ? 6 : n));
		} else if constexpr (std::is_integral_v<T>) {
			Number(v);
		} else if constexpr (requires { typename T::BaseType; v.base(); }) {
			typename T::BaseType n{}; Number(n); v = T(n);
		} else if constexpr (std::is_same_v<T, ScheduledDispatchSlotSet>) {
			for (uint i = Rnd(3), step = 1 + Rnd(20), n = 1 + Rnd(3); n > 0; n--, i += step) v.slots.push_back(i);
		} else {
			/* Something with a shape of its own keeps what it begins with. */
		}
	}

	struct Count { uint given = 0, tries = 0; };
	static inline std::map<std::string, Count> counts;

	/** Try to give this order once. */
	template <Commands Tcmd>
	static bool Give()
	{
		using Payload = CmdPayload<Tcmd>;
		if constexpr (PayloadHasTupleCmdDataTag<Payload>) {
			typename Payload::Tuple values{};
			std::apply([](auto &... value) { (Fill(value), ...); }, values);
			const Payload payload = std::apply([](auto &... value) { return Payload::Make(value...); }, values);
			if constexpr (CommandTraits<Tcmd>::input_no_tile) return DoCommandP<Tcmd>(payload, static_cast<StringID>(0));
			else return DoCommandP<Tcmd>(place, payload, static_cast<StringID>(0));
		} else if constexpr (Tcmd == Commands::InsertOrder) {
			const Vehicle *v = Pick<Vehicle>([](const Vehicle *x) { return x->owner == _current_company && x->IsPrimaryVehicle() && !IsVirtual(x); });
			if (v == nullptr) return false;
			Order order;
			switch (Rnd(6)) {
				default: { StationID id; PickID<Station>(id); order.MakeGoToStation(id); break; }
				case 0: { DepotID id; PickID<Depot>(id); order.MakeGoToDepot(id, OrderDepotTypeFlag::PartOfOrders, {}, {}, INVALID_CARGO); break; }
				case 1: { StationID id; PickID<Waypoint>(id); order.MakeGoToWaypoint(id); break; }
				case 2: order.MakeConditional(static_cast<VehicleOrderID>(Rnd(4))); break;
			}
			return DoCommandP<Tcmd>(v->tile, InsertOrderCmdData(v->index, Rnd(2) == 0 ? INVALID_VEH_ORDER_ID : static_cast<VehicleOrderID>(Rnd(4)), order), static_cast<StringID>(0));
		} else if constexpr (Tcmd == Commands::CreateTracerestrictSlot) {
			TraceRestrictCreateSlotCmdData data;
			Fill(data.vehtype); Fill(data.parent); data.name = Text(); if (data.name.empty()) data.name = fmt::format("Slot {}", Rnd(1000)); data.max_occupancy = Rnd(5);
			if (Rnd(2) == 0) data.vehtype = VehicleType::Train;
			if (Rnd(3) != 0) data.parent = INVALID_TRACE_RESTRICT_SLOT_GROUP;
			return DoCommandP<Tcmd>(data, static_cast<StringID>(0));
		} else if constexpr (Tcmd == Commands::CreateTracerestrictCounter) {
			TraceRestrictCreateCounterCmdData data;
			data.name = fmt::format("Counter {}", Rnd(1000));
			return DoCommandP<Tcmd>(data, static_cast<StringID>(0));
		} else if constexpr (Tcmd == Commands::AddPlanLine) {
			PlanLineCmdData data;
			PickID<Plan>(data.plan);
			for (uint i = Rnd(8); i > 0; i--) data.tiles.push_back(Near(place, 20));
			return DoCommandP<Tcmd>(data, static_cast<StringID>(0));
		} else if constexpr (Tcmd == Commands::BulkTree) {
			BulkTreeCmdData data;
			std::map<TileIndex, TreePlacerData> trees; // The window names each tile once.
			for (uint i = 1 + Rnd(8); i > 0; i--) trees[Near(place, 6)] = TreePlacerData{static_cast<TreeType>(Rnd(12)), static_cast<uint8_t>(1 + Rnd(4))};
			data.plant_tree_data.assign(trees.begin(), trees.end());
			return DoCommandP<Tcmd>(place, data, static_cast<StringID>(0));
		} else {
			return false;
		}
	}

	template <Commands Tcmd>
	static constexpr bool IsForPlayers()
	{
		constexpr CommandFlags flags = CommandTraits<Tcmd>::flags;
		if constexpr (flags.Any({CommandFlag::Server, CommandFlag::Spectator, CommandFlag::Offline})) return false;
		if constexpr (CommandTraits<Tcmd>::type == CommandType::Cheat || CommandTraits<Tcmd>::type == CommandType::ServerSetting) return false;
		return Tcmd != Commands::CompanyControl && Tcmd != Commands::Pause && Tcmd != Commands::MoneyCheat && Tcmd != Commands::DesyncCheck && Tcmd != Commands::SyncJoinCaches && Tcmd != Commands::ChangeSetting && Tcmd != Commands::PasteBlueprint;
	}

	using Giver = bool (*)();
	template <typename T, T... i>
	static std::vector<std::pair<std::string, Giver>> All(std::integer_sequence<T, i...>)
	{
		std::vector<std::pair<std::string, Giver>> l;
		([&]() { constexpr Commands cmd = static_cast<Commands>(i); if constexpr (IsForPlayers<cmd>()) l.emplace_back(std::string{GetCommandName(cmd)}, &Give<cmd>); }(), ...);
		return l;
	}
};

bool TestGiveAnyOrder(uint32_t number)
{
	static const auto orders = []() {
		auto l = AnyOrder::All(std::make_integer_sequence<std::underlying_type_t<Commands>, to_underlying(Commands::End)>{});
		auto named = [](const std::string &name, const char *list) { std::string_view rest = list; while (!rest.empty()) { const auto n = rest.substr(0, rest.find(',')); if (!n.empty() && name.find(n) != std::string::npos) return true; rest.remove_prefix(std::min(rest.size(), n.size() + 1)); } return false; };
		const char *any = std::getenv("PX_ANY"), *but = std::getenv("PX_NOT");
		std::erase_if(l, [&](const auto &o) { return (any != nullptr && !named(o.first, any)) || (but != nullptr && named(o.first, but)); });
		Debug(misc, 0, "ANY {} kinds of orders", l.size());
		return l;
	}();
	if (orders.empty()) return false;
	AnyOrder::seed ^= number;
	const auto &[name, give] = orders[AnyOrder::Rnd(static_cast<uint>(orders.size()))];
	auto &count = AnyOrder::counts[name];
	AnyOrder::templates = name.find("Virtual") != std::string::npos && name.find("FromTrain") == std::string::npos;
	if (name.find("Virtual") != std::string::npos || name == "CmdReplaceTemplate") AnyOrder::templates = AnyOrder::templates || AnyOrder::Rnd(2) == 0;
	bool sent = false;
	for (uint i = 0; i < 40 && !sent; i++) { AnyOrder::NewPlace(); count.tries++; sent = give(); }
	if (sent) count.given++;
	static uint all = 0;
	if (++all % 2000 == 0) for (const auto &[n, c] : AnyOrder::counts) Debug(misc, 0, "ANY {}: {} of {} tries", n, c.given, c.tries);
	return sent;
}
''')

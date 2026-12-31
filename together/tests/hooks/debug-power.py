#!/usr/bin/env python3
"""Says in the log when a train loses all its power or gets it back, and on which track each of its parts stands, never in a program that is handed out. Usage: <this> <source folder> [undo]
Console command:   parts <number of the vehicle in the program>      the same now, for one train
PX_SAVE_POWER=<number of the vehicle>      saves the world as power-lost.sav right after this train has lost its power, in a playback without a screen too"""
import sys
undo = "undo" in sys.argv; root = sys.argv[1]
def sub(path, a, b, n=1):
    p = root + "/" + path; s = open(p, encoding="utf-8").read()
    if undo: a, b = b, a
    assert s.count(a) == n, (path, s.count(a), a[:70]); open(p, "w", encoding="utf-8").write(s.replace(a, b))
sub("src/ground_vehicle.cpp", '''	if (this->gcache.cached_power != total_power || this->gcache.cached_max_te != max_te) {
''', '''	extern void SayTrainParts(const char *what, const Vehicle *front);
	if (Type == VehicleType::Train && (total_power == 0) != (this->gcache.cached_power == 0) && v->GetEngine() != nullptr) SayTrainParts(total_power == 0 ? "loses its power" : "has power", this);
	if (this->gcache.cached_power != total_power || this->gcache.cached_max_te != max_te) {
''')
sub("src/extraplanar_rail_routing.cpp", '''RailType Train::GetUndergroundRunningRailType() const
''', '''#include "date_func.h"
#include "core/string_consumer.hpp"
static uint32_t WantedPowerSave() { auto s = GetEnv("PX_SAVE_POWER"); return s.has_value() ? ParseInteger<uint32_t>(*s).value_or(UINT32_MAX) : UINT32_MAX; }
uint32_t _save_power = WantedPowerSave(); bool _save_power_now = false;
void SayTrainParts(const char *what, const Vehicle *front)
{
	if (what[0] == 'l' && Train::From(front)->Primary()->index.base() == _save_power) { _save_power_now = true; _save_power = UINT32_MAX; }
	const Train *t = Train::From(front)->First(); const Train *p = t->Primary();
	Debug(misc, 0, "POWER {} vehicle {} number {} company {} {}: power {} speed {} stopped {} depth {}", CalTime::CurDate().base(), p->index.base(), p->unitnumber, t->owner.base(), what, t->gcache.cached_power, p->cur_speed, p->vehstatus.Test(VehState::Stopped), t->index.base());
	int n = 0;
	for (const Train *u = t; u != nullptr; u = u->Next(), n++) {
		if (n > 3 && u->Next() != nullptr && RailVehInfo(u->engine_type)->power == 0) continue;
		const RailType rt = u->GetRunningRailType(); const auto portal = _unfinished_portals.find(u->tile);
		auto label = [](uint32_t l) { std::string s; for (int i = 24; i >= 0; i -= 8) s += static_cast<char>((l >> i) & 0xFF); return s; };
		Debug(misc, 0, "POWER   part {} vehicle {} tile {} x {} type {} at {} {} {} track {:X} hidden {} buried {} sheltered {} flag {} portal {} | counts as track {} {} | engine power {} on it {}", n, u->index.base(), TileX(u->tile), TileY(u->tile), static_cast<int>(GetTileType(u->tile)),
			u->x_pos / 16, u->y_pos / 16, u->z_pos, static_cast<uint>(u->track), u->vehstatus.Test(VehState::Hidden), IsTrainOnBuriedRail(u), u->flags.Test(VehicleRailFlag::ShelteredInBuriedDepot), u->flags.Test(VehicleRailFlag::OnBuriedTrack),
			portal == _unfinished_portals.end() ? std::string("-") : label(portal->second), static_cast<int>(rt), rt < RAILTYPE_END ? label(UnflattenNewGRFLabel<RailTypeLabel>(0) == GetRailTypeInfo(rt)->label ? 0 : FlattenNewGRFLabel(GetRailTypeInfo(rt)->label)) : std::string("none"),
			RailVehInfo(u->engine_type)->power, u->GetDisplayPower());
	}
}

RailType Train::GetUndergroundRunningRailType() const
''')
sub("src/console_cmds.cpp", '''static bool ConZoomToLevel(std::span<std::string_view> argv)
{
''', '''static bool ConParts(std::span<std::string_view> argv)
{
	if (argv.size() != 2) return false;
	auto id = ParseInteger<uint32_t>(argv[1]); if (!id.has_value()) return false;
	const Train *t = Train::GetIfValid(VehicleID(*id)); if (t == nullptr) { IConsolePrint(CC_ERROR, "no such train"); return true; }
	extern void SayTrainParts(const char *what, const Vehicle *front); SayTrainParts("asked", t->First());
	return true;
}

static bool ConZoomToLevel(std::span<std::string_view> argv)
{
''')
sub("src/console_cmds.cpp", '''	IConsole::CmdRegister("zoomto",                  ConZoomToLevel);
''', '''	IConsole::CmdRegister("zoomto",                  ConZoomToLevel);
	IConsole::CmdRegister("parts",                   ConParts);
''')
sub("src/openttd.cpp", """void StateGameLoop()
{
""", """extern bool _save_power_now;
void StateGameLoop()
{
	if (_save_power_now) {
		_save_power_now = false;
		Debug(misc, 0, "POWER the world is saved: {}", SaveOrLoad("power-lost.sav", SaveLoadOperation::Save, DetailedFileType::GameFile, Subdirectory::Save) == SaveLoadResult::Ok);
	}
""")
print("undone" if undo else "done")

#!/usr/bin/env python3
"""For tests only, never in a program that is handed out. Usage: <this> <source folder> [undo]

What the parts of a long road vehicle did before one of them was lost. It remembers the last 90 steps of every part and writes lines into the log:
  PARTS    when the game ends with "Disconnecting road vehicle": all parts of that vehicle, their last steps, and the roads below the ground around it
  JOINS    when a part below the ground cannot follow any more and is put to the one before it. In a new game that never happens.
  LOST     when a part has turned round below the ground and does not know its way
  MERGED   when two parts of the full length come to stand in the same place
"""
import sys
undo = "undo" in sys.argv; root = sys.argv[1]
def sub(path, a, b):
    p = root + "/" + path; s = open(p, encoding="utf-8").read()
    if undo: a, b = b, a
    assert s.count(a) == 1, (path, s.count(a), a[:70]); open(p, "w", encoding="utf-8").write(s.replace(a, b))
sub("src/roadveh_cmd.cpp", "bool IndividualRoadVehicleController(RoadVehicle *v, const RoadVehicle *prev)\n{", '''#include "underground_road.h"
#include <deque>
#include <map>
struct TestPart { uint64_t n; std::string what; };
static std::map<uint, std::deque<TestPart>> _test_parts;
static uint64_t _test_part_step = 0;
static std::string TestPartState(const RoadVehicle *v)
{
	return fmt::format("{}x{} level {} state {} frame {} at {},{},{} direction {}{}{}", TileX(v->tile), TileY(v->tile), v->buried_level == INT16_MIN ? -99 : v->buried_level, v->state, v->frame, v->x_pos, v->y_pos, v->z_pos, to_underlying(v->direction),
			v->rv_transport_flags != 0 ? fmt::format(" flags {:#x}", v->rv_transport_flags) : "", v->overtaking ? " overtaking" : "");
}
static void TestPartsMerged(const RoadVehicle *v)
{
	/* Once for each time that two parts come to stand in the same place outside of a depot: the last 25 steps of both. */
	static std::map<uint, bool> merged;
	const RoadVehicle *prev = v->Previous();
	if (prev == nullptr) return;
	const bool depot = v->state == RVSB_IN_DEPOT || prev->state == RVSB_IN_DEPOT;
	const bool now = !depot && prev->gcache.cached_veh_length > 5 && abs(v->x_pos - prev->x_pos) < 2 && abs(v->y_pos - prev->y_pos) < 2 && v->tile == prev->tile;
	bool &was = merged[v->index.base()];
	if (now && !was) {
		Debug(misc, 0, "MERGED step {}: vehicle {} part {} in part {} of vehicle {}, lengths {} and {}", _test_part_step, v->First()->index, v->index, prev->index, prev->First()->index, prev->gcache.cached_veh_length, v->gcache.cached_veh_length);
		std::vector<std::pair<uint64_t, std::string>> all;
		for (const RoadVehicle *u : {prev, v}) { const auto &l = _test_parts[u->index.base()]; for (size_t i = l.size() > 25 ? l.size() - 25 : 0; i < l.size(); i++) all.emplace_back(l[i].n, fmt::format("part {}: {}", u->index, l[i].what)); }
		std::ranges::stable_sort(all, {}, &std::pair<uint64_t, std::string>::first);
		for (const auto &[n, t] : all) Debug(misc, 0, "MERGED {} {}", n, t);
	}
	was = now;
}
static void TestPartJoins(const RoadVehicle *v, const RoadVehicle *prev)
{
	Debug(misc, 0, "JOINS step {} vehicle {} part {}: it is {}; the one before it is {}", _test_part_step, v->First()->index, v->index, TestPartState(v), TestPartState(prev));
	for (const RoadVehicle *u : {prev, v}) { const auto &q = _test_parts[u->index.base()]; for (size_t i = q.size() > 25 ? q.size() - 25 : 0; i < q.size(); i++) Debug(misc, 0, "JOINS   {} part {}: {}", q[i].n, u->index, q[i].what); }
}
static void TestPartLost(const RoadVehicle *v, const RoadVehicle *prev, DiagDirection entry)
{
	static std::map<uint, std::string> last;
	std::string s = fmt::format("vehicle {} part {} has turned and does not know where to go: entry {}, ways {:#x}; it is {}; the one before it is {}", v->First()->index, v->index, to_underlying(entry), GetBuriedRoadTrackdirs(v, v->tile, v->buried_level), TestPartState(v), TestPartState(prev));
	if (std::string &l = last[v->index.base()]; l != s) { l = s; Debug(misc, 0, "LOST step {} {}", _test_part_step, s);
		for (const RoadVehicle *u : {prev, v}) { const auto &q = _test_parts[u->index.base()]; for (size_t i = q.size() > 14 ? q.size() - 14 : 0; i < q.size(); i++) Debug(misc, 0, "LOST   {} part {}: {}", q[i].n, u->index, q[i].what); }
	}
}
static void TestPartMoved(const RoadVehicle *v, bool moved)
{
	auto &l = _test_parts[v->index.base()];
	std::string s = TestPartState(v) + (moved ? "" : "   STOPPED");
	if (!l.empty() && l.back().what == s) return;
	l.push_back({_test_part_step, std::move(s)});
	if (l.size() > 90) l.pop_front();
	TestPartsMerged(v);
}
static void TestPartsDump(const RoadVehicle *v)
{
	const RoadVehicle *f = v->First();
	std::vector<std::pair<uint64_t, std::string>> all;
	int nr = 0;
	for (const RoadVehicle *u = f; u != nullptr; u = u->Next(), nr++) {
		Debug(misc, 0, "PARTS part {} = vehicle {} length {} now {}{}", nr, u->index, u->gcache.cached_veh_length, TestPartState(u), u == v ? "   <= this one" : "");
		for (const auto &p : _test_parts[u->index.base()]) all.emplace_back(p.n, fmt::format("part {}: {}", nr, p.what));
	}
	std::ranges::stable_sort(all, {}, &std::pair<uint64_t, std::string>::first);
	for (const auto &[n, s] : all) Debug(misc, 0, "PARTS {} {}", n, s);
	for (const auto &[key, road] : _buried_roads) {
		if (DistanceManhattan(road.tile, v->tile) > 4) continue;
		Debug(misc, 0, "PARTS road {}x{} level {} bits {:#x} type {} uphill {} stop {} bay {} mouth {} oneway {} depot {} facing {}; the ground is at {}", TileX(road.tile), TileY(road.tile), road.level, road.bits, road.roadtype, to_underlying(road.uphill), road.stop_kind,
				to_underlying(road.bay_dir), road.portal_mouth, road.one_way.base(), road.depot, to_underlying(road.depot_facing), GetTileZ(road.tile));
	}
	Debug(misc, 0, "PARTS step {} orders until now", _test_part_step);
}
static bool IndividualRoadVehicleControllerReal(RoadVehicle *v, const RoadVehicle *prev);
bool IndividualRoadVehicleController(RoadVehicle *v, const RoadVehicle *prev)
{
	if (v->IsFrontEngine()) _test_part_step++;
	const bool moved = IndividualRoadVehicleControllerReal(v, prev);
	if (v->First()->Next() != nullptr) TestPartMoved(v, moved);
	return moved;
}
static bool IndividualRoadVehicleControllerReal(RoadVehicle *v, const RoadVehicle *prev)
{''')
sub("src/roadveh_cmd.cpp", '''		if (dir == INVALID_TRACKDIR) {
			v->cur_speed = 0;
			return false;
		}

		const RoadDriveEntry *rdp''', '''		if (dir == INVALID_TRACKDIR) {
			if (!v->IsFrontEngine() && v->buried_level != INT16_MIN) TestPartLost(v, prev, static_cast<DiagDirection>(rd.x & 3));
			v->cur_speed = 0;
			return false;
		}

		const RoadDriveEntry *rdp''')
sub("src/roadveh_cmd.cpp", '''	v->InvalidateImageCache();
	v->tile = prev->tile;
	v->buried_level = prev->buried_level;
''', '''	TestPartJoins(v, prev);
	v->InvalidateImageCache();
	v->tile = prev->tile;
	v->buried_level = prev->buried_level;
''')
sub("src/roadveh_cmd.cpp", "static void RejoinRoadVehiclePart(RoadVehicle *v, const RoadVehicle *prev)\n{", "static void TestPartJoins(const RoadVehicle *v, const RoadVehicle *prev);\nstatic void RejoinRoadVehiclePart(RoadVehicle *v, const RoadVehicle *prev)\n{")
sub("src/roadveh_cmd.cpp", '''			if (!v->IsFrontEngine()) FatalError("Disconnecting road vehicle.");
''', '''			if (!v->IsFrontEngine()) { TestPartsDump(v); FatalError("Disconnecting road vehicle."); }
''')

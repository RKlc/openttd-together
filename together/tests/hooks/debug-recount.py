#!/usr/bin/env python3
"""For tests only, never in a program that is handed out. Usage: <this> <source folder> [undo]. Goes on top of debug-network.py.

PX_RECOUNT=1 with PX_PLAY_ALL=<n>, in a game without a network: after every order of the random player, and before the next one,
every company's infrastructure is counted anew on the map. The first difference is logged with the last orders: "RECOUNT".
A host with a wrong count and a player who joins and counts right are out of step at once.
"""
import sys
undo = "undo" in sys.argv; root = sys.argv[1]
def sub(path, a, b):
    p = root + "/" + path; s = open(p, encoding="utf-8").read()
    if undo: a, b = b, a
    assert s.count(a) == 1, (path, s.count(a), a[:70]); open(p, "w", encoding="utf-8").write(s.replace(a, b))
sub("src/misc.cpp", '''
void TestSendAnyCommand()
{
''', '''
static void TestRecount(const char *when, uint what)
{
	static const bool on = std::getenv("PX_RECOUNT") != nullptr;
	static uint faults = 0;
	if (!on || faults > 40) return;
	static uint counted = 0;
	if (++counted % 250 == 0) Debug(misc, 0, "COUNTED {} times, {} different", counted, faults);
	extern void AfterLoadCompanyStats();
	extern void DumpCommandLog(format_target &buffer);
	std::vector<CompanyInfrastructure> old;
	for (const Company *c : Company::Iterate()) old.push_back(c->infrastructure);
	AfterLoadCompanyStats();
	size_t i = 0;
	for (const Company *c : Company::Iterate()) {
		const CompanyInfrastructure &was = old[i++], &is = c->infrastructure;
		if (was == is) continue;
		faults++;
		std::string line;
		for (size_t r = 0; r < was.rail.size(); r++) if (was.rail[r] != is.rail[r]) line += fmt::format(" rail type {}: {} instead of {},", r, was.rail[r], is.rail[r]);
		for (size_t r = 0; r < was.road.size(); r++) if (was.road[r] != is.road[r]) line += fmt::format(" road type {}: {} instead of {},", r, was.road[r], is.road[r]);
		if (was.signal != is.signal) line += fmt::format(" signals: {} instead of {},", was.signal, is.signal);
		if (was.water != is.water) line += fmt::format(" canals: {} instead of {},", was.water, is.water);
		if (was.station != is.station) line += fmt::format(" stations: {} instead of {},", was.station, is.station);
		if (was.airport != is.airport) line += fmt::format(" airports: {} instead of {},", was.airport, is.airport);
		format_buffer log;
		DumpCommandLog(log);
		std::string_view text = log;
		size_t end = 0;
		for (int n = 0; n < 5 && end != std::string_view::npos; n++) end = text.find('\\n', end + 1);
		Debug(misc, 0, "RECOUNT {} order {} company {}:{}\\n{}", when, what, c->index, line, text.substr(0, end));
	}
}

std::string TestTileText(TileIndex tile)
{
	if (std::getenv("PX_RECOUNT") == nullptr || !IsValidTile(tile)) return {};
	std::string s = fmt::format("{}x{} kind {}", TileX(tile), TileY(tile), to_underlying(GetTileType(tile)));
	if (IsTileType(tile, TileType::Railway)) s += fmt::format(" rail type {} tracks {}", to_underlying(GetRailType(tile)), IsPlainRail(tile) ? to_underlying(GetTrackBits(tile)) : 99);
	if (IsTileType(tile, TileType::Station)) s += fmt::format(" station type {} rail {} blocked {}", to_underlying(GetStationType(tile)), HasStationTileRail(tile) ? to_underlying(GetRailType(tile)) : 99, HasStationTileRail(tile) && IsStationTileBlocked(tile));
	return s;
}
void TestRecountPart(uint cmd, const std::string &was, TileIndex tile)
{
	static const bool on = std::getenv("PX_RECOUNT") != nullptr;
	if (!on) return;
	TestRecount(fmt::format("in a paste after part {} on a tile that was [{}] and is [{}],", cmd, was, TestTileText(tile)).c_str(), 0);
}

void TestSendAnyCommand()
{
	TestRecount("before", 0);
''')
sub("src/misc.cpp", '''	counts[what].second++;
''', '''	TestRecount("after", what);
	counts[what].second++;
''')
sub("src/openttd.cpp", '''void StateGameLoop()
{
''', '''void StateGameLoop()
{
	extern void TestSendAnyCommand();
	if (!_networking && _game_mode == GameMode::Normal && std::getenv("PX_RECOUNT") != nullptr) TestSendAnyCommand();
''')
# and inside a paste after each of its parts
sub("src/blueprint.cpp", """	return BlueprintDoPart(state, flags, [&](DoCommandFlags child_flags) { return Command<Tcmd>::Do(child_flags, args...); });
""", """	const TileIndex part_tile = [&]() { if constexpr (std::is_same_v<std::tuple_element_t<0, std::tuple<Targs...>>, TileIndex>) return std::get<0>(std::make_tuple(args...)); else return TileIndex{}; }();
	extern std::string TestTileText(TileIndex tile);
	extern void TestRecountPart(uint cmd, const std::string &was, TileIndex tile);
	const std::string was = flags.Test(DoCommandFlag::Execute) ? TestTileText(part_tile) : std::string{};
	const bool ok = BlueprintDoPart(state, flags, [&](DoCommandFlags child_flags) { return Command<Tcmd>::Do(child_flags, args...); });
	if (flags.Test(DoCommandFlag::Execute)) TestRecountPart(to_underlying(Tcmd), was, part_tile);
	return ok;
""")
print("undone" if undo else "done")

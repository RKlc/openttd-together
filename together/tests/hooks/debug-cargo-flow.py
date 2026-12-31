#!/usr/bin/env python3
"""For pictures and tests of the cargo flow only, never in a program that is handed out. Usage: <this> <source folder> [undo]
Console command:   tryflow <0, 1 or 2> [<cargoes>]     1: every flow on the map has another load, so that all colours of the scale are there; with a number of cargoes each flow carries so many
                                                       2: beside those there is a flow from every station to fifteen others, which is more than anybody will ever have. 0: as it is
With PX_CARGOES=64 before the program its window has buttons for so many cargoes: those of the world again and again.
"""
import sys
undo = "undo" in sys.argv; root = sys.argv[1]
def sub(path, a, b):
    p = root + "/" + path; s = open(p, encoding="utf-8").read()
    if undo: a, b = b, a
    assert s.count(a) == 1, (path, s.count(a), a[:70]); open(p, "w", encoding="utf-8").write(s.replace(a, b))
sub("src/console_cmds.cpp", '''static bool ConDumpCargoTypes(''', '''extern int _try_flow; extern int _try_flow_cargoes; extern uint64_t _try_flow_state;
static bool ConTryFlow(std::span<std::string_view> argv)
{
	if (argv.size() < 2) return false;
	_try_flow = argv[1][0] - '0';
	_try_flow_cargoes = argv.size() > 2 ? argv[2][0] - '0' : 0;
	_try_flow_state++;
	MarkWholeScreenDirty();
	return true;
}

static bool ConDumpCargoTypes(''')
sub("src/console_cmds.cpp", '''	IConsole::CmdRegister("dump_cargo_types", ''', '''	IConsole::CmdRegister("tryflow", ConTryFlow);
	IConsole::CmdRegister("dump_cargo_types", ''')
sub("src/cargo_flow.cpp", '''static CargoFlowMap &GetCargoFlowMap(CargoFlowPlace place) { return _cargo_flows[to_underlying(place)]; }
''', '''static CargoFlowMap &GetCargoFlowMap(CargoFlowPlace place) { return _cargo_flows[to_underlying(place)]; }
int _try_flow = 0; int _try_flow_cargoes = 0; uint64_t _try_flow_state = 0;
''')
sub("src/cargo_flow.cpp", '''const CargoFlowState state{overlay.GetRebuildCounter(), zoom,''', '''const CargoFlowState state{overlay.GetRebuildCounter() + (_try_flow_state << 32), zoom,''')
sub("src/cargo_flow.cpp", '''	std::map<std::pair<StationID, StationID>, CargoFlowRoute> routes;
''', '''	std::map<std::pair<StationID, StationID>, CargoFlowRoute> routes;
	uint seen = 0;
	std::vector<LinkGraphOverlay::LinkInfo> all_links = overlay.GetLinks();
	if (_try_flow == 2) {
		const auto &list = overlay.GetStations();
		for (size_t i = 0; i < list.size(); i++) for (size_t j = i + 1; j < std::min(i + 16, list.size()); j++) {
			LinkGraphOverlay::LinkInfo link{};
			link.from_id = list[i].id; link.to_id = list[j].id; link.loads.push_back({_sorted_cargo_specs[(i + j) % _sorted_cargo_specs.size()]->Index(), 100, 10, false});
			all_links.push_back(link);
			std::swap(link.from_id, link.to_id);
			all_links.push_back(link);
		}
		Debug(misc, 0, "{} links", all_links.size());
	}
''')
sub("src/cargo_flow.cpp", '''	for (const LinkGraphOverlay::LinkInfo &link : overlay.GetLinks()) {
''', '''	for (const LinkGraphOverlay::LinkInfo &link : all_links) {
''')
sub("src/cargo_flow_gui.cpp", '''static constexpr Colour CARGO_FLOW_OFF{''', '''static const std::vector<const CargoSpec *> &GetTryCargoes()
{
	static const char *many = getenv("PX_CARGOES");
	static std::vector<const CargoSpec *> list;
	list.assign(_sorted_cargo_specs.begin(), _sorted_cargo_specs.end());
	if (many != nullptr) for (size_t i = 0; list.size() < 64; i++) list.push_back(list[i]);
	return list;
}
#define _sorted_cargo_specs GetTryCargoes()

static constexpr Colour CARGO_FLOW_OFF{''')
sub("src/cargo_flow.cpp", '''		side.loads = link.loads;
''', '''		side.loads = link.loads;
		if (_try_flow != 0) {
			static constexpr uint STEPS[] = {6, 3, 11, 8, 2, 9, 5, 0, 10, 4, 7, 1};
			const uint step = STEPS[(link.from_id.base() * 7 + link.to_id.base() * 5 + seen / 40) % 12]; seen++;
			for (uint n = 0; static_cast<int>(side.loads.size()) < _try_flow_cargoes && n < _sorted_cargo_specs.size(); n++) {
				const CargoType c = _sorted_cargo_specs[(link.from_id.base() + link.to_id.base() + n * 5) % _sorted_cargo_specs.size()]->Index();
				if (std::ranges::find(side.loads, c, &CargoLoad::cargo) == side.loads.end()) side.loads.push_back({c, 60 + (n * 37 + link.from_id.base() * 11) % 180, 0, false});
			}
			for (uint n = 0; n < side.loads.size(); n++) side.loads[n].usage = side.loads[n].capacity * (2 * step + (step > 0 ? 1 : 0)) * (100 - std::min(80U, n * 23)) / 1200;
		}
''')

#!/usr/bin/env python3
"""For tests only, never in a program that is handed out. After debug-windows.py and debug-orders.py. Usage: <this> <source folder> [undo]

The markers on the map at the stops of a vehicle. Console commands:
stops-all <0|1>            markers of every kind stand around the middle of the map: a station, a waypoint, a depot, a station that is only passed, a stop without an order, a place outside the map,
                           three orders at one stop, ten, and more than ten
stops-scene <train|bus>    the windows of two such vehicles with other orders, whose stops lie close together, at the bottom left, and the map between their stops. The log says where the windows are.
stops-ways <colour> <colour> [fixed]   the colours of the ways of these two vehicles, from 0 to 15, 14 is the usual white. "fixed": both are shown without a chosen window
stops-route                a route for a passenger from one stop of the first vehicle to the next one, with a long text at its end; "stops-route off" takes it away
stops-tall <n>             every order counts n times more, so that the markers are as high as they can be: with 9, ten lines
stops-narrow <0|1>         only the middle of a marker is drawn anew, to see that a test finds what stays behind
repaint                    draws the whole screen anew
"""
import sys
undo = "undo" in sys.argv; root = sys.argv[1]
def sub(path, a, b):
    p = root + "/" + path; s = open(p, encoding="utf-8").read()
    if undo: a, b = b, a
    assert s.count(a) == 1, (path, s.count(a), a[:70]); open(p, "w", encoding="utf-8").write(s.replace(a, b))
v = "src/viewport.cpp"
sub(v, '''void ViewportRouteOverlay::DrawVehicleRouteSteps(const Viewport *vp)
{
	if (this->route_steps.empty()) return;
''', '''bool _test_stops_narrow = false;
bool _test_stops_all = false;
TileIndex _test_stops_middle{};
void ViewportRouteOverlay::DrawVehicleRouteSteps(const Viewport *vp)
{
	AutoRestoreBackup steps_backup(this->route_steps, _test_stops_all ? RouteStepsMap{} : this->route_steps);
	if (_test_stops_all && this == &_vp_focused_window_route_overlay) {
		static const RankOrderTypeList few[] = {{{1, RSOT_GOTO_STATION}}, {{2, RSOT_WAYPOINT}}, {{3, RSOT_DEPOT}}, {{4, RSOT_VIA_STATION}}, {{5, RSOT_IMPLICIT}}, {{6, RSOT_EXTERNAL}}, {{7, RSOT_GOTO_STATION}, {12, RSOT_DEPOT}, {128, RSOT_GOTO_STATION}}};
		const int mx = TileX(_test_stops_middle), my = TileY(_test_stops_middle);
		for (int n = 0; n < 7; n++) this->route_steps[TileXY(mx - 6 + 2 * n, my + 6 - 2 * n)] = few[n];
		RankOrderTypeList many;
		for (int n = 0; n < 11; n++) {
			if (n == 10) this->route_steps[TileXY(mx + 5, my + 1)] = many;
			many.emplace_back(95 + n, static_cast<RouteStepOrderType>(RSOT_GOTO_STATION + n % 6));
		}
		this->route_steps[TileXY(mx + 1, my + 5)] = many;
	}
	if (this->route_steps.empty()) return;
''')
sub(v, '''			this->route_steps[tile].push_back(std::pair<uint16_t, RouteStepOrderType>(order_rank, type));
''', '''			this->route_steps[tile].push_back(std::pair<uint16_t, RouteStepOrderType>(order_rank, type));
			extern int _test_stops_tall;
			for (int i = 0; i < _test_stops_tall; i++) this->route_steps[tile].emplace_back(order_rank + 100 + i, type);
''')
sub(v, '''	return _vp_focused_window_route_overlay.HasVehicleRouteSteps() || !_vp_fixed_route_overlays.empty();
''', '''	return _test_stops_all || _vp_focused_window_route_overlay.HasVehicleRouteSteps() || !_vp_fixed_route_overlays.empty();
''')
sub(v, '''			const Rect r = GetStopMarkerArea(marker, GetStopMarkerTip(tile, vp->zoom)).Expand(1); // A view may begin between two pixels.
''', '''			Rect r = GetStopMarkerArea(marker, GetStopMarkerTip(tile, vp->zoom)).Expand(1); // A view may begin between two pixels.
			extern bool _test_stops_narrow;
			if (_test_stops_narrow) r = {(r.left + r.right) / 2, (r.top + r.bottom) / 2, (r.left + r.right) / 2, (r.top + r.bottom) / 2};
''')
sub("src/console_cmds.cpp", '''static bool ConPlaceTestWindow(''', '''static const Vehicle *_test_stops_vehicles[2] = {};
int _test_stops_tall = 0;
static bool ConTestStops(std::span<std::string_view> argv)
{
	extern bool _test_stops_narrow, _test_stops_all;
	extern TileIndex _test_stops_middle;
	auto number = [&argv](size_t i) { return i < argv.size() ? ParseInteger<int>(argv[i]).value_or(0) : 0; };
	if (argv[0] == "stops-narrow") {
		_test_stops_narrow = number(1) != 0;
	} else if (argv[0] == "stops-tall") {
		_test_stops_tall = number(1);
	} else if (argv[0] == "stops-all") {
		const Viewport &vp = *GetMainWindow()->viewport;
		const Point p = InverseRemapCoords(vp.virtual_left + vp.virtual_width / 2, vp.virtual_top + vp.virtual_height / 2);
		_test_stops_middle = TileXY(Clamp<int>(p.x / (int)TILE_SIZE, 10, Map::MaxX() - 10), Clamp<int>(p.y / (int)TILE_SIZE, 10, Map::MaxY() - 10));
		_test_stops_all = number(1) != 0;
		MarkWholeScreenDirty();
	} else if (argv[0] == "stops-scene") {
		const VehicleType type = argv.size() > 1 && argv[1] == "bus" ? VehicleType::Road : VehicleType::Train;
		struct Found { const Vehicle *v; TileIndex a, b; };
		std::vector<Found> all;
		for (const Vehicle *v : Vehicle::IterateFrontOnly()) {
			if (v->type != type || v->orders == nullptr || v->FirstShared() != v) continue;
			std::vector<TileIndex> stops;
			for (const Order *o : v->Orders()) if (o->IsType(OT_GOTO_STATION)) stops.push_back(Station::Get(o->GetDestination().ToStationID())->xy);
			if (stops.size() >= 2 && stops[0] != stops[1]) all.push_back({v, stops[0], stops[1]});
		}
		uint least = UINT_MAX;
		TileIndex middle{};
		for (const Found &f : all) for (const Found &g : all) {
			if (f.v->index >= g.v->index || f.a == g.a || f.b == g.b || f.a == g.b || f.b == g.a || DistanceManhattan(f.a, f.b) < 8) continue;
			const uint d = std::max({DistanceManhattan(f.a, f.b), DistanceManhattan(f.a, g.a), DistanceManhattan(f.a, g.b), DistanceManhattan(f.b, g.a), DistanceManhattan(f.b, g.b)});
			if (d >= least) continue;
			least = d;
			_test_stops_vehicles[0] = f.v;
			_test_stops_vehicles[1] = g.v;
			middle = TileXY((TileX(f.a) + TileX(f.b) + TileX(g.a) + TileX(g.b)) / 4, (TileY(f.a) + TileY(f.b) + TileY(g.a) + TileY(g.b)) / 4);
		}
		if (least == UINT_MAX) { Debug(misc, 0, "STOPS no two vehicles"); return true; }
		ScrollMainWindowToTile(middle, true);
		int left = 0;
		for (const Vehicle *v : _test_stops_vehicles) {
			ShowVehicleViewWindow(v);
			Window *w = FindWindowById(WindowClass::VehicleView, v->index);
			const int top = _screen.height - w->height - 120;
			w->viewport->left += left - w->left;
			w->viewport->top += top - w->top;
			w->left = left;
			w->top = top;
			Debug(misc, 0, "STOPS vehicle {} window {} {} {} {} far {}", v->unitnumber, w->left, w->top, w->width, w->height, least);
			left += w->width + 10;
		}
		MarkWholeScreenDirty();
	} else if (argv[0] == "stops-ways") {
		for (int i = 0; i < 2; i++) {
			if (_test_stops_vehicles[i] == nullptr) continue;
			_test_stops_vehicles[i]->orders->SetRouteOverlayColour(static_cast<Colours>(number(i + 1) & 15));
			RemoveFixedViewportRoutePath(_test_stops_vehicles[i]->index);
			if (argv.size() > 3) AddFixedViewportRoutePath(_test_stops_vehicles[i]->index);
		}
	} else if (argv[0] == "stops-route") {
		if (argv.size() > 1 || _test_stops_vehicles[0] == nullptr) { RemoveViewportClientRoute(); return true; }
		std::vector<StationID> stations;
		for (const Order *o : _test_stops_vehicles[0]->Orders()) if (o->IsType(OT_GOTO_STATION) && stations.size() < 2) stations.push_back(o->GetDestination().ToStationID());
		SetViewportClientRoute(stations, {{stations[0], {GetString(STR_TQ_MAP_STEP, "17")}, Colours::Red}, {stations[1], {GetString(STR_TQ_MAP_STEP, "17"), GetString(STR_TQ_MAP_WAIT, GetString(STR_TQ_DURATION, 12)), GetString(STR_TQ_MAP_STEP, "IC 204")}, Colours::Green}});
	} else {
		MarkWholeScreenDirty();
	}
	return true;
}

static bool ConPlaceTestWindow(''')
sub("src/console_cmds.cpp", '''	IConsole::CmdRegister("place",                   ConPlaceTestWindow);
''', '''	IConsole::CmdRegister("place",                   ConPlaceTestWindow);
	for (const char *name : {"stops-all", "stops-scene", "stops-ways", "stops-route", "stops-tall", "stops-narrow", "repaint"}) IConsole::CmdRegister(name, ConTestStops);
''')

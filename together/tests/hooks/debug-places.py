#!/usr/bin/env python3
"""For places.sh only, never in a program that is handed out. After debug-windows.py. Usage: <this> <source folder> [undo]
Console commands:  windows                   writes every open window to the log: its class and number, where it stands, how large it is, and whether the player put it there
                   tryplaces <x> <y>         opens every window of the game by its name, one after the other, as if the player had left all of them at that place, and writes to the log where it is
                   tryvehicle <train|bus|ship|plane> [first]   puts the window of a vehicle at many places of the screen, clicks on orders and details (or the other way round, with "first"), and writes to the log whether any of the three covers another one
"""
import sys
undo = "undo" in sys.argv; root = sys.argv[1]
def sub(path, a, b):
    p = root + "/" + path; s = open(p, encoding="utf-8").read()
    if undo: a, b = b, a
    assert s.count(a) == 1, (path, s.count(a), a[:70]); open(p, "w", encoding="utf-8").write(s.replace(a, b))
sub("src/console_cmds.cpp", '''static bool ConStorm(std::span<std::string_view> argv)
{
''', '''#include "window_place.h"
extern std::vector<WindowDesc*> *_window_descs;
static void SayWindows(std::string_view when)
{
	for (const Window *w : Window::IterateFromBack()) {
		if (w->window_class == WindowClass::MainWindow || w->window_class == WindowClass::MainToolbar || w->window_class == WindowClass::Statusbar || w->window_class == WindowClass::Console) continue;
		const bool inside = w->left >= 0 && w->top >= 0 && w->left + w->width <= _screen.width && w->top + w->height <= _screen.height;
		Debug(misc, 0, "WINDOW {} class {} number {} at {} {} size {} {} placed {} single {} {} key {}", when, to_underlying(w->window_class), w->window_number.base(), w->left, w->top, w->width, w->height, w->flags.Test(WindowFlag::Placed), IsSingleWindow(w->window_desc.cls), inside ? "inside" : "OUTSIDE",
				w->window_desc.ini_key == nullptr ? "-" : w->window_desc.ini_key);
	}
}
static uint _places_next = UINT_MAX;
static uint _places_phase = 0;
static const IntervalTimer<TimerWindow> _places_timer(TimeType::Milliseconds{45}, [](auto) {
	if (_places_next == UINT_MAX) return;
	if (_places_next >= _test_window_names.size()) { Debug(misc, 0, "PLACES over"); _places_next = UINT_MAX; return; }
	static const std::set<std::string_view> not_these{"content", "network", "progress", "scores", "end-chart", "newgrf", "newgrf-edit"};
	const std::string &name = _test_window_names[_places_next];
	if (not_these.contains(name)) { _places_next++; return; }
	if (_places_phase == 0) OpenTestWindow(name, UINT_MAX);
	if (_places_phase == 3) SayWindows(name);
	if (_places_phase == 4) { for (Window *w : Window::Iterate()) if (w->window_class != WindowClass::MainWindow && w->window_class != WindowClass::MainToolbar && w->window_class != WindowClass::Statusbar) w->Close(); }
	if (++_places_phase == 6) { _places_phase = 0; _places_next++; }
});
static bool ConTryPlaces(std::span<std::string_view> argv)
{
	if (argv.size() < 3) return false;
	for (WindowDesc *wd : *_window_descs) if (IsSingleWindow(wd->cls)) { WindowDescPreferences &p = wd->GetPreferences(); p.pref_placed = true; p.pref_left = ParseInteger<int>(argv[1]).value_or(0); p.pref_top = ParseInteger<int>(argv[2]).value_or(0); }
	if (_test_window_names.empty()) OpenTestWindow({}, UINT_MAX);
	IConsoleClose();
	_places_next = 0; _places_phase = 0;
	return true;
}
#include "widgets/vehicle_widget.h"
static int _try_x = -1, _try_y = 0; static uint _try_phase = 0, _try_count = 0, _try_bad = 0; static bool _try_details_first = false; static std::string _try_kind;
static const IntervalTimer<TimerWindow> _try_timer(TimeType::Milliseconds{45}, [](auto) {
	if (_try_x < 0) return;
	const VehicleType type = _try_kind == "bus" ? VehicleType::Road : _try_kind == "ship" ? VehicleType::Ship : _try_kind == "plane" ? VehicleType::Aircraft : VehicleType::Train;
	const Vehicle *v = OpenTestVehicle(type, UINT_MAX);
	if (v == nullptr) { Debug(misc, 0, "VEHICLE none"); _try_x = -1; return; }
	Window *w = FindWindowById(WindowClass::VehicleView, v->index);
	auto click = [&](bool details) { if (w != nullptr) w->OnClick(Point{}, details ? WID_VV_SHOW_DETAILS : WID_VV_SHOW_ORDERS, 1); };
	switch (_try_phase++) {
		case 0: ShowVehicleViewWindow(v); break;
		case 1: if (w != nullptr) { if (_try_y + w->height > GetMainViewBottom()) _try_y = GetMainViewBottom() - w->height; if (_try_x + w->width > _screen.width) _try_x = _screen.width - w->width; w->viewport->left += _try_x - w->left; w->viewport->top += _try_y - w->top; w->left = _try_x; w->top = _try_y; } break;
		case 2: click(_try_details_first); break;
		case 5: click(!_try_details_first); break;
		case 8: {
			std::vector<Rect> r; std::string all; bool bad = false;
			for (const Window *o : Window::IterateFromBack()) {
				if (o->window_number != v->index || (o->window_class != WindowClass::VehicleView && o->window_desc.parent_cls != WindowClass::VehicleView)) continue;
				const Rect c{o->left, o->top, o->left + o->width - 1, o->top + o->height - 1};
				if (c.left < 0 || c.right >= _screen.width || c.bottom >= GetMainViewBottom() || (o->window_class != WindowClass::VehicleView && c.top < GetMainViewTop())) bad = true;
				for (const Rect &q : r) if (c.left <= q.right && q.left <= c.right && c.top <= q.bottom && q.top <= c.bottom) bad = true;
				r.push_back(c); all += fmt::format(" [{} at {} {} size {} {}]", to_underlying(o->window_class), o->left, o->top, o->width, o->height);
			}
			_try_count++; if (bad || r.size() != 3) _try_bad++;
			Debug(misc, 0, "VEHICLE {}{}{}", bad ? "COVERED" : "fine", r.size() != 3 ? " NOT THREE" : "", all);
			for (Window *o : Window::Iterate()) if (o->window_class != WindowClass::MainWindow && o->window_class != WindowClass::MainToolbar && o->window_class != WindowClass::Statusbar) o->Close();
			break;
		}
		case 9: {
			_try_phase = 0;
			const bool last_x = _try_x + 700 * _gui_scale / 150 >= _screen.width, last_y = _try_y + 400 * _gui_scale / 150 >= _screen.height;
			_try_x += 250 * std::max(1, _gui_scale / 150); if (last_x) { _try_x = 0; _try_y += 130 * std::max(1, _gui_scale / 150); if (last_y) { _try_x = -1; Debug(misc, 0, "VEHICLES over: {} places, {} bad", _try_count, _try_bad); } }
			break;
		}
	}
});
static bool ConTryVehicle(std::span<std::string_view> argv)
{
	_try_kind = argv.size() > 1 ? argv[1] : "train"; _try_details_first = argv.size() > 2; _try_x = 0; _try_y = GetMainViewTop(); _try_phase = 0; _try_count = _try_bad = 0;
	IConsoleClose();
	return true;
}
static bool ConWindows(std::span<std::string_view>)
{
	SayWindows("open");
	return true;
}

static bool ConStorm(std::span<std::string_view> argv)
{
''')
sub("src/console_cmds.cpp", '''	IConsole::CmdRegister("storm",                   ConStorm);
''', '''	IConsole::CmdRegister("storm",                   ConStorm);
	IConsole::CmdRegister("windows",                 ConWindows);
	IConsole::CmdRegister("tryplaces",               ConTryPlaces);
	IConsole::CmdRegister("tryvehicle",              ConTryVehicle);
''')
print("undone" if undo else "done")

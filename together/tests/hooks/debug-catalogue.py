#!/usr/bin/env python3
"""For tests only, never in a program that is handed out. Usage: <this> <source folder> [undo]      After debug-windows.py.

  open <window> [number]   opens the rest of the windows too: those for building, orders, news, joining and the editor. "open" alone lists all names.
  PX_WINDOWS=<file>        the program writes down every window that it has, "is <file>:<line> <class> <key>", and each one that has been opened, "opened <file>:<line>". What is missing: catalogue.py beside this folder.
"""
import sys
undo = "undo" in sys.argv; root = sys.argv[1]
def sub(path, a, b):
    p = root + "/" + path; s = open(p, encoding="utf-8").read()
    if undo: a, b = b, a
    assert s.count(a) == 1, (path, s.count(a), a[:70]); open(p, "w", encoding="utf-8").write(s.replace(a, b))
def append(path, text):
    p = root + "/" + path; s = open(p, encoding="utf-8").read()
    if undo: assert s.endswith(text), path; s = s[:-len(text)]
    else: s += text
    open(p, "w", encoding="utf-8").write(s)

# What the program has, and what has been opened
sub("src/window.cpp", "Window::Window(WindowDesc &desc) : window_token(NextWindowToken()), window_desc(desc), scale(_gui_scale), mouse_capture_widget(INVALID_WIDGET) {}\n", '''#include <fstream> /*PXCATALOGUE*/
static void NoteWindow(const WindowDesc &desc)
{
	static const char *file = std::getenv("PX_WINDOWS");
	static bool first = true;
	if (file == nullptr) return;
	std::ofstream f(file, std::ios::app);
	auto place = [&](const WindowDesc &d) { std::string_view s{d.file}; const size_t p = s.rfind("/src/"); f << (p == std::string_view::npos ? s : s.substr(p + 5)) << ":" << d.line; };
	if (first) for (const WindowDesc *d : *_window_descs) { f << "is "; place(*d); f << " " << to_underlying(d->cls) << " " << (d->ini_key == nullptr ? "-" : d->ini_key) << "\\n"; }
	first = false;
	f << "opened "; place(desc); f << "\\n";
}
Window::Window(WindowDesc &desc) : window_token(NextWindowToken()), window_desc(desc), scale(_gui_scale), mouse_capture_widget(INVALID_WIDGET) { NoteWindow(desc); }
''')

# What only the file itself can open
append("src/order_gui.cpp", '''/*PXCATALOGUE*/
void OpenTestOrderWindow(const Vehicle *v, int what)
{
	ShowOrdersWindow(v);
	Window *w = FindWindowById(WindowClass::VehicleOrders, v->index);
	if (w == nullptr) return;
	OrdersWindow *orders = dynamic_cast<OrdersWindow *>(w);
	const OrderCriteriaTarget target{v, OrderListID::Invalid(), v->owner, v->type, WindowClass::VehicleOrders, v->index};
	switch (what) {
		case 0: ShowCargoTypeOrdersWindow(v, w, 0, CTOWV_LOAD); break;
		case 1: ShowCargoTypeOrdersWindow(v, w, 0, CTOWV_UNLOAD); break;
		case 2: ShowRVTransportWindow(w, target, 0); break;
		case 3: ShowCoupleOptionsWindow(w, target, 0); break;
		case 4: ShowWaitCoupleOptionsWindow(w, target, 0); break;
		case 5: if (orders != nullptr) ShowDecoupleSchedulePicker(*orders, true, OrderDecoupleOrdersFlags{}, SchedulePickerMode::Own); break;
	}
}
''')
append("src/town_gui.cpp", '''/*PXCATALOGUE*/
void OpenTestSelectTown(TileIndex tile)
{
	ShowSelectTownWindow(CommandContainer<Commands::PlaceHouse>(STR_ERROR_CAN_T_BUILD_HOUSE, tile, CmdPayload<Commands::PlaceHouse>::Make(HouseID{0}, false, TownID::Invalid(), false)));
}
''')
append("src/station_gui.cpp", '''/*PXCATALOGUE*/
void OpenTestStationWindow(const Station *st, int what)
{
	if (what == 0) {
		for (const CargoSpec *cs : _sorted_standard_cargo_specs) if (st->goods[cs->Index()].HasRating()) { new StationRatingTooltipWindow(GetMainWindow(), st, cs); return; }
	} else {
		FindStationsNearby<StationTypeFilter>(TileArea(st->xy, 1, 1), false, INT16_MIN, INVALID_TILE, {});
		new SelectStationWindow<StationTypeFilter>(_select_station_desc, TileArea(st->xy, 1, 1), [](bool, StationID) { return true; }, INT16_MIN, INVALID_TILE, {});
	}
}
''')
append("src/blueprint_gui.cpp", '''/*PXCATALOGUE*/
void OpenTestBlueprintWindow(int what)
{
	Window *w = ShowBlueprintToolbar();
	if (w == nullptr) w = FindWindowByClass(WindowClass::BlueprintToolbar);
	switch (what) {
		case 0: ShowBlueprintInfo(BlueprintInfoSubject::Blueprint); break;
		case 1: ShowBlueprintTextWindow(w, "together-blueprint", false); break;
		case 2: ShowBlueprintFileWindow(w, false); break;
		case 3: ShowBlueprintFileWindow(w, true); break;
		case 4: ShowBlueprintPreview(w, ActiveBlueprint(), TooltipCloseCondition::None); break;
	}
}
''')
append("src/schdispatch_gui.cpp", '''/*PXCATALOGUE*/
void OpenTestDispatchAdd(const Vehicle *v)
{
	ShowSchdispatchWindow(v);
	if (SchdispatchWindow *w = dynamic_cast<SchdispatchWindow *>(FindWindowById(WindowClass::ScheduledDispatchSlots, v->index)); w != nullptr) ShowScheduledDispatchAddSlotsWindow(w, v->index.base(), true);
}
''')

sub("src/console_cmds.cpp", '''static bool ConOpenTestWindow(std::span<std::string_view> argv)
{
''', '''/*PXCATALOGUE*/
#include "bridge.h"
#include "company_cmd.h"
#include "currency_type.h"
#include "date_gui.h"
#include "dock_gui.h"
#include "engine_base.h"
#include "engine_func.h"
#include "engine_gui.h"
#include "league_base.h"
#include "network/network_gui.h"
#include "newgrf_debug.h"
#include "news_func.h"
#include "order_serialisation.h"
#include "orderlist_edit.h"
#include "programmable_signals.h"
#include "querystring_gui.h"
#include "rail_gui.h"
#include "rail_map.h"
#include "road_gui.h"
#include "settings_func.h"
#include "signs_base.h"
#include "strings_func.h"
#include "tbtr_template_gui_create.h"
#include "terraform_gui.h"
#include "textfile_gui.h"
#include "toolbar_gui.h"
#include "tracerestrict.h"
#include "widgets/airport_widget.h"
#include "widgets/company_widget.h"
#include "widgets/dock_widget.h"
#include "widgets/graph_widget.h"
#include "widgets/misc_widget.h"
#include "widgets/music_widget.h"
#include "widgets/network_widget.h"
#include "widgets/newgrf_widget.h"
#include "widgets/rail_widget.h"
#include "widgets/road_widget.h"
#include "widgets/settings_widget.h"
#include "widgets/toolbar_widget.h"
#include "widgets/vehicle_widget.h"
extern void OpenTestOrderWindow(const Vehicle *v, int what);
extern void OpenTestSelectTown(TileIndex tile);
extern void OpenTestStationWindow(const Station *st, int what);
extern void OpenTestBlueprintWindow(int what);
extern void OpenTestDispatchAdd(const Vehicle *v);
extern Window *ShowBuildAirToolbar(AirType airtype);
extern void ShowNewGRFTextfileWindow(Window *parent, TextfileType file_type, const GRFConfig *c);
extern void ShowFrametimeGraphWindow(PerformanceElement elem);
extern void ShowSelectGameWindow();
extern void ShowTemplateTrainBuildVehicleWindow(Train **virtual_train);

static bool OpenMoreTestWindow(std::string_view wanted, uint number)
{
	const CompanyID company = _local_company;
	if (!Company::IsValidID(company) && _game_mode != GameMode::Editor) return false;
	auto press = [](Window *w, WidgetID button) { if (w != nullptr) w->OnClick({}, button, 1); };
	auto rail = [&](WidgetID button) { press(ShowBuildRailToolbar(_last_built_railtype), button); };
	auto road = [&](WidgetID button) { press(ShowBuildRoadToolbar(_last_built_roadtype), button); };
	auto tram = [&](WidgetID button) { press(ShowBuildRoadToolbar(_last_built_tramtype), button); };
	auto docks = [&](WidgetID button) { press(ShowBuildDocksToolbar(), button); };
	auto air_toolbar = [&]() { extern AirType _last_built_airtype; return ShowBuildAirToolbar(_settings_game.station.allow_modify_airports ? _last_built_airtype : INVALID_AIRTYPE); };
	auto air = [&](WidgetID button) { press(air_toolbar(), button); };
	auto with = [&](VehicleType type, auto function) { if (const Vehicle *v = OpenTestVehicle(type, number); v != nullptr) function(v); else IConsolePrint(CC_ERROR, "no such vehicle"); };
	auto view = [&](VehicleType type, WidgetID button) { with(type, [&](const Vehicle *v) { ShowVehicleViewWindow(v); press(FindWindowById(WindowClass::VehicleView, v->index), button); }); };
	auto station = [&]() -> const Station * { for (const Station *st : Station::Iterate()) if (st->owner == company) for (const CargoSpec *cs : _sorted_standard_cargo_specs) if (st->goods[cs->Index()].HasRating()) return st; return nullptr; };
	auto other = [&]() { for (const Company *c : Company::Iterate()) if (c->index != company) return c->index; return company; };
	auto news = [&](NewsStyle style, NewsType type, NewsReference ref) { AddNewsItem(GetEncodedString(STR_NEWS_PLANE_CRASH_OUT_OF_FUEL, 34), type, style, {}, ref); ShowLastNewsMessage(); };
	auto question = [&](GoalQuestionType type) { ShowGoalQuestion(1, type, GoalQuestionButtons{GoalQuestionButton::Yes, GoalQuestionButton::No}, GetEncodedString(STR_ABANDON_GAME_QUERY)); };
	auto list = [&](auto function) { with(VehicleType::Train, [&](const Vehicle *v) { if (v->orders != nullptr) function(v->orders->index); }); };
	auto config = [&]() -> const GRFConfig * { for (const auto &c : _grfconfig) if (!c->param_info.empty()) return c.get(); return _grfconfig.empty() ? nullptr : _grfconfig.front().get(); };
	auto signal = [&]() { for (TileIndex t(0); t < Map::Size(); ++t) if (IsTileType(t, TileType::Railway) && HasSignals(t)) return t; return INVALID_TILE; };
	const std::pair<std::string_view, std::function<void()>> windows[] = {
		{"rail", [&]() { ShowBuildRailToolbar(_last_built_railtype); }}, {"rail-station", [&]() { rail(WID_RAT_BUILD_STATION); }}, {"rail-signals", [&]() { rail(WID_RAT_BUILD_SIGNALS); }}, {"rail-depot", [&]() { rail(WID_RAT_BUILD_DEPOT); }}, {"rail-waypoint", [&]() { rail(WID_RAT_BUILD_WAYPOINT); }},
		{"underground", [&]() { ShowUndergroundView(true, false); }}, {"road", [&]() { ShowBuildRoadToolbar(_last_built_roadtype); }}, {"road-depot", [&]() { road(WID_ROT_DEPOT); }}, {"road-bus", [&]() { road(WID_ROT_BUS_STATION); }}, {"road-truck", [&]() { road(WID_ROT_TRUCK_STATION); }}, {"road-waypoint", [&]() { road(WID_ROT_BUILD_WAYPOINT); }},
		{"tram", [&]() { ShowBuildRoadToolbar(_last_built_tramtype); }}, {"tram-bus", [&]() { tram(WID_ROT_BUS_STATION); }}, {"tram-truck", [&]() { tram(WID_ROT_TRUCK_STATION); }}, {"tram-depot", [&]() { tram(WID_ROT_DEPOT); }},
		{"road-editor", [&]() { ShowBuildRoadScenToolbar(_last_built_roadtype); }}, {"tram-editor", [&]() { ShowBuildRoadScenToolbar(_last_built_tramtype); }}, {"docks-editor", [&]() { ShowBuildDocksScenToolbar(); }}, {"landscape-editor", [&]() { ShowEditorTerraformToolbar(); }},
		{"docks", [&]() { ShowBuildDocksToolbar(); }}, {"docks-station", [&]() { docks(WID_DT_STATION); }}, {"docks-depot", [&]() { docks(WID_DT_DEPOT); }}, {"landscape", [&]() { ShowTerraformToolbar(); }},
		{"airport", [&]() { air_toolbar(); }}, {"airport-pick", [&]() { air(WID_AT_AIRPORT); }}, {"airport-hangar", [&]() { air(WID_AT_HANGAR_STANDARD); }}, {"airport-heliport", [&]() { air(WID_AT_HELIPORT); }}, {"airport-tracks", [&]() { air(WID_AT_CHANGE_GRAPHICS); }}, {"airport-infra", [&]() { air(WID_AT_INFRASTRUCTURE_CATCH); }},
		{"bridge", [&]() { for (TileIndex t(0); t < Map::Size(); ++t) { if (TileX(t) + 6 >= Map::MaxX() || TileY(t) < 2 || TileY(t) + 2 >= Map::MaxY()) continue; bool good = true; for (int i = 0; i < 6 && good; i++) { TileIndex u = TileAddXY(t, i, 0); good = IsTileType(u, TileType::Clear) && GetTileSlope(u) == SLOPE_FLAT; } if (good) { ShowBuildBridgeWindow(t, TileAddXY(t, 5, 0), TransportType::Rail, _last_built_railtype); return; } } }},
		{"blueprint-info", [&]() { OpenTestBlueprintWindow(0); }}, {"blueprint-text", [&]() { OpenTestBlueprintWindow(1); }}, {"blueprint-save", [&]() { OpenTestBlueprintWindow(2); }}, {"blueprint-load", [&]() { OpenTestBlueprintWindow(3); }}, {"blueprint-preview", [&]() { OpenTestBlueprintWindow(4); }}, {"undo", [&]() { ShowBlueprintUndoToolbar(); }},
		{"face", [&]() { ShowCompany(company); press(FindWindowById(WindowClass::Company, company), WID_C_NEW_FACE); }}, {"infrastructure", [&]() { ShowCompany(company); press(FindWindowById(WindowClass::Company, company), WID_C_VIEW_INFRASTRUCTURE); }}, {"buy-company", [&]() { ShowBuyCompanyDialog(other(), false); }}, {"other-company", [&]() { ShowCompany(other()); }},
		{"date", [&]() { ShowSetDateWindow(GetMainWindow(), 0, _state_ticks, EconTime::CurYear(), EconTime::CurYear() + 15, [](const Window *, StateTicks, void *) {}); }}, {"error-face", [&]() { ShowErrorMessage(GetEncodedString(STR_ERROR_CAN_T_CLEAR_THIS_AREA), GetEncodedString(STR_ERROR_SHIP_IN_THE_WAY), WarningLevel::Error, 0, 0, {}, other()); }},
		{"load-orders", [&]() { with(VehicleType::Train, [](const Vehicle *v) { ShowSaveLoadDialog(AbstractFileType::Orderlist, SaveLoadOperation::Load, FiosOrderListInfo{v}); }); }}, {"save-orders", [&]() { with(VehicleType::Train, [](const Vehicle *v) { ShowSaveLoadDialog(AbstractFileType::Orderlist, SaveLoadOperation::Save, FiosOrderListInfo{v}); }); }}, {"load-towns", [&]() { ShowSaveLoadDialog(AbstractFileType::TownData, SaveLoadOperation::Load); }},
		{"frame-graph", [&]() { ShowFrametimeGraphWindow(PerformanceElement::GameLoop); }}, {"heightmap-make", [&]() { ShowHeightmapLoad(); }}, {"graph-key", [&]() { ShowOperatingProfitGraph(); press(FindWindowByClass(WindowClass::OperatingProfitGraph), WID_GRAPH_KEY_BUTTON); }},
		{"league-script", [&]() { if (LeagueTable::GetNumItems() == 0) LeagueTable::Create(GetEncodedString(STR_ABANDON_GAME_CAPTION), GetEncodedString(STR_ABANDON_GAME_CAPTION), GetEncodedString(STR_ABANDON_GAME_CAPTION)); for (const LeagueTable *t : LeagueTable::Iterate()) { ShowScriptLeagueTable(t->index); return; } }},
		{"tooltip", [&]() { GuiShowTooltips(GetMainWindow(), GetEncodedString(STR_TOOLBAR_TOOLTIP_PAUSE_GAME), TooltipCloseCondition::None); }}, {"music-list", [&]() { ShowMusicWindow(); press(FindWindowByClass(WindowClass::Music), WID_M_PROGRAMME); }},
		{"chat", [&]() { ShowNetworkChatQueryWindow(NetworkChatDestinationType::Broadcast, 0); }}, {"server", [&]() { ShowNetworkGameWindow(); press(FindWindowByClass(WindowClass::Network), WID_NG_START); }}, {"join", [&]() { ShowJoinStatusWindow(); }}, {"password", [&]() { ShowNetworkCompanyPasswordWindow(GetMainWindow()); }}, {"relay", [&]() { ShowNetworkAskRelay("203.0.113.5:3979", "203.0.113.9:3974", ""); }}, {"survey", [&]() { ShowNetworkAskSurvey(); }}, {"survey-text", [&]() { ShowSurveyResultTextfileWindow(GetMainWindow()); }},
		{"newgrf-parameters", [&]() { if (const GRFConfig *c = config(); c != nullptr) OpenGRFParameterWindow(false, const_cast<GRFConfig &>(*c), true); }}, {"newgrf-text", [&]() { for (const auto &c : _grfconfig) if (c->GetTextfile(TextfileType::Readme).has_value()) { ShowNewGRFTextfileWindow(GetMainWindow(), TextfileType::Readme, c.get()); return; } }}, {"newgrf-preset", [&]() { ShowNewGRFSettings(true, true, false, _grfconfig_newgame); press(FindWindowByClass(WindowClass::GameOptions), WID_NS_PRESET_SAVE); }}, {"newgrf-scan", [&]() { UpdateNewGRFScanStatus(20, "CZTR Efects 1.0.0"); }},
		{"inspect", [&]() { with(VehicleType::Train, [](const Vehicle *v) { ShowNewGRFInspectWindow(GrfSpecFeature::Trains, v->index.base()); }); }}, {"inspect-station", [&]() { if (const Station *st = station(); st != nullptr) ShowNewGRFInspectWindow(GrfSpecFeature::Cargoes, 0); }},
		{"news-thin", [&]() { news(NewsStyle::Thin, NewsType::Accident, Town::Get(TownID{0})->xy); }}, {"news-small", [&]() { with(VehicleType::Train, [&](const Vehicle *v) { AddNewsItem(GetEncodedString(STR_NEWS_TRAIN_IS_WAITING, v->index), NewsType::Advice, NewsStyle::Small, {}, v->index); ShowLastNewsMessage(); }); }}, {"news-normal", [&]() { news(NewsStyle::Normal, NewsType::General, {}); }},
		{"news-vehicle", [&]() { for (const Engine *e : Engine::Iterate()) if (e->company_avail.Test(company) && e->type == VehicleType::Train) { AddNewsItem(GetEncodedString(STR_NEWS_NEW_VEHICLE_NOW_AVAILABLE_WITH_TYPE, GetEngineCategoryName(e->index), PackEngineNameDParam(e->index, EngineNameContext::PreviewNews)), NewsType::NewVehicles, NewsStyle::Vehicle, {}, e->index); ShowLastNewsMessage(); return; } }},
		{"news-company", [&]() { auto cni = std::make_unique<CompanyNewsInformation>(STR_NEWS_COMPANY_IN_TROUBLE_TITLE, Company::Get(company)); EncodedString headline = GetEncodedString(STR_NEWS_COMPANY_IN_TROUBLE_DESCRIPTION, cni->company_name); AddCompanyNewsItem(std::move(headline), std::move(cni)); ShowLastNewsMessage(); }},
		{"orders-other", [&]() { for (const Vehicle *v : Vehicle::Iterate()) if (v->IsPrimaryVehicle() && v->owner != company) { ShowOrdersWindow(v); return; } }}, {"orders-plane", [&]() { with(VehicleType::Aircraft, [](const Vehicle *v) { ShowOrdersWindow(v); }); }},
		{"orders-load", [&]() { with(VehicleType::Train, [](const Vehicle *v) { OpenTestOrderWindow(v, 0); }); }}, {"orders-unload", [&]() { with(VehicleType::Train, [](const Vehicle *v) { OpenTestOrderWindow(v, 1); }); }}, {"orders-carry", [&]() { with(VehicleType::Train, [](const Vehicle *v) { OpenTestOrderWindow(v, 2); }); }}, {"orders-couple", [&]() { with(VehicleType::Train, [](const Vehicle *v) { OpenTestOrderWindow(v, 3); }); }}, {"orders-wait", [&]() { with(VehicleType::Train, [](const Vehicle *v) { OpenTestOrderWindow(v, 4); }); }}, {"orders-uncouple", [&]() { with(VehicleType::Train, [](const Vehicle *v) { OpenTestOrderWindow(v, 5); }); }},
		{"orders-errors", [&]() { with(VehicleType::Train, [](const Vehicle *v) { OrderImportErrors e; e.global.push_back({"The file was made by a later version.", JsonOrderImportErrorType{}}); ShowOrderListImportErrorsWindow(v, std::move(e)); }); }}, {"list-orders", [&]() { list([](OrderListID id) { ShowOrderListEditor(id); }); }}, {"list-timetable", [&]() { list([](OrderListID id) { ShowOrderListTimetable(id); }); }}, {"list-dispatch", [&]() { list([](OrderListID id) { ShowSchdispatchWindowForList(id); }); }},
		{"dispatch-add", [&]() { with(VehicleType::Train, [](const Vehicle *v) { OpenTestDispatchAdd(v); }); }}, {"keyboard", [&]() { ShowQueryString("Together", STR_SIGN_LIST_MATCH_CASE_TOOLTIP, 30, GetMainWindow(), CS_ALPHANUMERAL, {}); if (Window *w = FindWindowByClass(WindowClass::QueryString); w != nullptr) ShowOnScreenKeyboard(w, WID_QS_TEXT); }},
		{"routing", [&]() { if (TileIndex t = signal(); t != INVALID_TILE) for (Track track : SetTrackBitIterator(GetTrackBits(t))) if (HasSignalOnTrack(t, track)) { ShowTraceRestrictProgramWindow(t, track); return; } }}, {"signal-program", [&]() { if (TileIndex t = signal(); t != INVALID_TILE) for (Track track : SetTrackBitIterator(GetTrackBits(t))) if (HasSignalOnTrack(t, track)) { GetSignalProgram(SignalReference{t, track}); ShowSignalProgramWindow(SignalReference{t, track}); return; } }},
		{"script-list", [&]() { ShowScriptListWindow(CompanyID{1}, true); }}, {"script-settings", [&]() { ShowScriptSettingsWindow(CompanyID{1}); }}, {"currency", [&]() { ShowGameOptions(); if (Window *w = FindWindowByClass(WindowClass::GameOptions); w != nullptr) w->OnDropdownSelect(WID_GO_CURRENCY_DROPDOWN, to_underlying(Currency::Custom), 0); }},
		{"sign", [&]() { for (const Sign *s : Sign::Iterate()) { ShowRenameSignWindow(s); return; } IConsolePrint(CC_ERROR, "no such sign"); }}, {"station-join", [&]() { if (const Station *st = station(); st != nullptr) OpenTestStationWindow(st, 1); }}, {"station-rating", [&]() { if (const Station *st = station(); st != nullptr) OpenTestStationWindow(st, 0); }}, {"waypoint", [&]() { for (const Waypoint *wp : Waypoint::Iterate()) { ShowWaypointWindow(wp); return; } IConsolePrint(CC_ERROR, "no such waypoint"); }},
		{"template-new", [&]() { static bool open = false; ShowTemplateCreateWindow(nullptr, &open); }}, {"buy-template", [&]() { static Train *train = nullptr; ShowTemplateTrainBuildVehicleWindow(&train); }}, {"town-select", [&]() { OpenTestSelectTown(Town::Get(TownID{0})->xy); }}, {"cargo-types", [&]() { with(VehicleType::Train, [](const Vehicle *v) { ShowVehicleCargoTypesWindow(v, 0, nullptr); }); }},
		{"details-train", [&]() { view(VehicleType::Train, WID_VV_SHOW_DETAILS); }}, {"details-road", [&]() { view(VehicleType::Road, WID_VV_SHOW_DETAILS); }}, {"goal-question", [&]() { question(GoalQuestionType::Question); }}, {"goal-information", [&]() { question(GoalQuestionType::Information); }}, {"goal-warning", [&]() { question(GoalQuestionType::Warning); }}, {"goal-error", [&]() { question(GoalQuestionType::Error); }},
		{"main-menu", [&]() { ShowSelectGameWindow(); }}, {"menu", [&]() { press(FindWindowByClass(WindowClass::MainToolbar), WID_TN_SETTINGS); }},
	};
	static bool named = false;
	if (!named) for (const auto &[name, open] : windows) _test_window_names.emplace_back(name);
	named = true;
	for (const auto &[name, open] : windows) if (name == wanted) { IConsoleClose(); open(); return true; }
	return false;
}

static bool ConOpenTestWindow(std::span<std::string_view> argv)
{
	if (argv.size() > 1 && OpenMoreTestWindow(argv[1], argv.size() > 2 ? ParseInteger<uint>(argv[2]).value_or(UINT_MAX) : UINT_MAX)) return true; /*PXCATALOGUE*/
''')

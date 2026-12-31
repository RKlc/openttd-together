#!/usr/bin/env python3
"""For tests only, never in a program that is handed out. Usage: <this> <source folder> [undo]

Adds two things that are asleep until they are asked for:
the console command  open <window> [number]   opens any window of the game by its name, "open" alone lists the names. The number is that of a vehicle, station, town, industry or company;
                     without one the first that there is.
the console command  place <x> <y> [<width> <height>]   moves the window that was opened last, and gives it a size, to arrange a picture.
the console command  scale <percent>   changes the size of the interface, as Game Options does.
the console command  storm <steps>   fourteen times a second something happens to the windows: one opens, moves, changes its size or closes; now and then the look, the size of the interface or
                     the language change. storm.sh beside it adds a mouse that clicks everywhere. Each step is written to the log before it is done.
PX_CONTRAST=<file>   writes down every line of text that is hard to read on what lies behind it: the class of the window, the contrast after the rules of WCAG 2 (1 to 21), both colours and
                     the text, each once. PX_CONTRAST_MIN=<ratio>  how much contrast is enough, 4.5 if nothing is said.
PX_CUT=<file>        writes down every text that has too little room, each once: the class of the window, the size of the interface, the pixels it needs and those it has, and the text. A text in one
                     line loses its end, one in several lines loses the lines that do not fit, and nobody hears of either.
"""
import sys
undo = "undo" in sys.argv; root = sys.argv[1]
def sub(path, a, b):
    p = root + "/" + path; s = open(p, encoding="utf-8").read()
    if undo: a, b = b, a
    assert s.count(a) == 1, (path, s.count(a), a[:70]); open(p, "w", encoding="utf-8").write(s.replace(a, b))
sub("src/console_cmds.cpp", '''static bool ConZoomToLevel(std::span<std::string_view> argv)
{
''', '''#include "gui.h"
#include "game_files_gui.h"
#include "session_log.h"
#include "ai/ai_gui.hpp"
#include "aircraft.h"
#include "blueprint_gui.h"
#include "company_gui.h"
#include "depot_base.h"
#include "depot_func.h"
#include "departures_gui.h"
#include "error.h"
#include "external_city.h"
#include "goal_gui.h"
#include "graph_gui.h"
#include "group_gui.h"
#include "highscore.h"
#include "league_gui.h"
#include "linkgraph/linkgraph_gui.h"
#include "network/network_gui.h"
#include "newgrf_config.h"
#include "news_gui.h"
#include "object.h"
#include "orderlist_gui.h"
#include "plans_func.h"
#include "schdispatch.h"
#include "script/script_gui.h"
#include "signs_func.h"
#include "smallmap_gui.h"
#include "station_gui.h"
#include "tbtr_template_gui_main.h"
#include "textbuf_gui.h"
#include "timetable.h"
#include "transparency_gui.h"
#include "vehicle_gui.h"
#include "autoreplace_gui.h"
#include "zoning.h"
#include "language.h"
#include "light_look.h"
#include "town.h"
#include "waypoint_base.h"
#include "timer/timer_window.h"
#include "core/random_func.hpp"
#include <set>
#include "framerate_type.h"
#include "widgets/build_vehicle_widget.h"
#include "table/strings.h"
extern Window *ShowBuildAirToolbar();
extern void ShowTraceRestrictSlotWindow(CompanyID company, VehicleType vehtype);
extern void ShowTraceRestrictCounterWindow(CompanyID company);
extern void ShowScreenshotWindow();
extern void ShowBuildVehicleWindow(TileIndex tile, VehicleType type);
extern void ShowGenerateWorldProgress();
extern void ShowSpriteAlignerWindow();
extern void ShowNetworkGameWindow();
extern void ShowPerformanceRatingDetail();
extern void ShowEndGameChart();
extern void ShowHelpWindow();
extern void ShowMessageHistory();
extern void ShowLastNewsMessage();
extern void ShowAIConfigWindow();
extern void ShowGSConfigWindow();
extern void ShowCreateScenario();
extern void ShowIndustryViewWindow(IndustryID industry);
extern void ShowEnginePreviewWindow(EngineID engine);
extern void ShowStationCargo(StationID station_id);
extern void ShowIndustryProductionGraph(WindowNumber window_number);
extern void ShowTownCargoGraph(WindowNumber window_number);
extern void ShowTemplateReplaceWindow();
extern void ShowFramerateWindow();
extern void ShowNetworkContentListWindow(ContentVector *cv, ContentType type1, ContentType type2);
extern void ShowWaypointWindow(const Waypoint *wp);
extern void ShowScheduleTariff(const OrderList &plan);

static const Vehicle *OpenTestVehicle(VehicleType type, uint number)
{
	if (const Vehicle *v = Vehicle::GetIfValid(number); v != nullptr && v->type == type && v->IsPrimaryVehicle()) return v;
	for (const Vehicle *v : Vehicle::Iterate()) if (v->type == type && v->IsPrimaryVehicle() && v->owner == _local_company) return v;
	for (const Vehicle *v : Vehicle::Iterate()) if (v->type == type && v->IsPrimaryVehicle()) return v;
	return nullptr;
}

static std::vector<std::string> _test_window_names;

static bool OpenTestWindow(std::string_view wanted, uint number)
{
	const CompanyID company = Company::IsValidID(number) ? static_cast<CompanyID>(number) : _local_company;
	if (!Company::IsValidID(company)) return false; // A spectator, or the start screen.
	auto station = [&]() { if (Station::IsValidID(number)) return static_cast<StationID>(number); for (const Station *st : Station::Iterate()) if (st->owner == company) return st->index; return StationID::Invalid(); };
	auto town = [&]() { if (Town::IsValidID(number)) return static_cast<TownID>(number); for (const Town *t : Town::Iterate()) return t->index; return TownID::Invalid(); };
	auto industry = [&]() { if (Industry::IsValidID(number)) return static_cast<IndustryID>(number); for (const Industry *i : Industry::Iterate()) return i->index; return IndustryID::Invalid(); };
	auto with = [&](VehicleType type, auto function) { if (const Vehicle *v = OpenTestVehicle(type, number); v != nullptr) function(v); else IConsolePrint(CC_ERROR, "no such vehicle"); };
	auto depot_tile = [&](VehicleType type) -> TileIndex {
		if (type == VehicleType::Aircraft) { for (const Station *st : Station::Iterate()) if (st->airport.hangar != nullptr) return st->airport.hangar->xy; }
		for (const Vehicle *v : Vehicle::Iterate()) if (v->type == type && v->IsPrimaryVehicle() && v->IsInDepot()) return v->tile;
		for (const Depot *d : Depot::Iterate()) if (IsDepotTile(d->xy) && GetDepotVehicleType(d->xy) == type) return d->xy;
		IConsolePrint(CC_ERROR, "no such depot");
		return INVALID_TILE;
	};
	auto depot = [&](VehicleType type) { if (TileIndex tile = depot_tile(type); tile != INVALID_TILE) ShowDepotWindow(tile, type); };
	auto buy = [&](VehicleType type) { if (TileIndex tile = depot_tile(type); tile != INVALID_TILE) ShowBuildVehicleWindow(tile, type); };
	auto filter = [&](VehicleType type, WidgetID button) { ShowBuildVehicleWindow(INVALID_TILE, type); if (Window *w = FindWindowById(WindowClass::BuildVehicle, to_underlying(type)); w != nullptr) w->OnClick({}, button, 1); };
	const std::pair<std::string_view, std::function<void()>> windows[] = {
		{"company", [&]() { ShowCompany(company); }}, {"finances", [&]() { ShowCompanyFinances(company); }}, {"livery", [&]() { ShowCompanyLiveryWindow(company, GroupID::Invalid()); }},
		{"stations", [&]() { ShowCompanyStations(company); }}, {"trains", [&]() { ShowVehicleListWindow(company, VehicleType::Train); }}, {"vehicles", [&]() { ShowVehicleListWindow(company, VehicleType::Road); }},
		{"ships", [&]() { ShowVehicleListWindow(company, VehicleType::Ship); }}, {"aircraft", [&]() { ShowVehicleListWindow(company, VehicleType::Aircraft); }},
		{"groups", [&]() { ShowCompanyGroup(company, VehicleType::Train); }}, {"group-road", [&]() { ShowCompanyGroup(company, VehicleType::Road); }},
		{"train", [&]() { with(VehicleType::Train, [](const Vehicle *v) { ShowVehicleViewWindow(v); }); }}, {"bus", [&]() { with(VehicleType::Road, [](const Vehicle *v) { ShowVehicleViewWindow(v); }); }},
		{"ship", [&]() { with(VehicleType::Ship, [](const Vehicle *v) { ShowVehicleViewWindow(v); }); }}, {"plane", [&]() { with(VehicleType::Aircraft, [](const Vehicle *v) { ShowVehicleViewWindow(v); }); }},
		{"orders", [&]() { with(VehicleType::Train, [](const Vehicle *v) { ShowOrdersWindow(v); }); }}, {"orders-road", [&]() { with(VehicleType::Road, [](const Vehicle *v) { ShowOrdersWindow(v); }); }},
		{"timetable", [&]() { with(VehicleType::Train, [](const Vehicle *v) { ShowTimetableWindow(v); }); }}, {"dispatch", [&]() { with(VehicleType::Train, [](const Vehicle *v) { ShowSchdispatchWindow(v); }); }},
		{"refit", [&]() { with(VehicleType::Train, [](const Vehicle *v) { ShowVehicleRefitWindow(v, INVALID_VEH_ORDER_ID, nullptr); }); }}, {"tariff-company", [&]() { ShowPassengerTariff(company, VehicleID::Invalid()); }}, {"tariff", [&]() { with(VehicleType::Train, [](const Vehicle *v) { if (v->orders != nullptr) ShowScheduleTariff(*v->orders); }); }},
		{"depot-train", [&]() { depot(VehicleType::Train); }}, {"depot-road", [&]() { depot(VehicleType::Road); }}, {"depot-ship", [&]() { depot(VehicleType::Ship); }}, {"depot-air", [&]() { depot(VehicleType::Aircraft); }},
		{"buy-train", [&]() { ShowBuildVehicleWindow(INVALID_TILE, VehicleType::Train); }}, {"buy-road", [&]() { ShowBuildVehicleWindow(INVALID_TILE, VehicleType::Road); }},
		{"buy-ship", [&]() { ShowBuildVehicleWindow(INVALID_TILE, VehicleType::Ship); }}, {"buy-air", [&]() { ShowBuildVehicleWindow(INVALID_TILE, VehicleType::Aircraft); }},
		{"filter-train", [&]() { filter(VehicleType::Train, WID_BV_VEHICLE_FILTER_LOCO); }}, {"filter-road", [&]() { filter(VehicleType::Road, WID_BV_VEHICLE_FILTER); }},
		{"filter-ship", [&]() { filter(VehicleType::Ship, WID_BV_VEHICLE_FILTER); }}, {"filter-air", [&]() { filter(VehicleType::Aircraft, WID_BV_VEHICLE_FILTER); }},
		{"depot-buy-train", [&]() { buy(VehicleType::Train); }}, {"depot-buy-road", [&]() { buy(VehicleType::Road); }}, {"depot-buy-ship", [&]() { buy(VehicleType::Ship); }}, {"depot-buy-air", [&]() { buy(VehicleType::Aircraft); }},
		{"replace", [&]() { ShowReplaceGroupVehicleWindow(DEFAULT_GROUP, VehicleType::Train); }}, {"replace-road", [&]() { ShowReplaceGroupVehicleWindow(ALL_GROUP, VehicleType::Road); }}, {"replace-ship", [&]() { ShowReplaceGroupVehicleWindow(ALL_GROUP, VehicleType::Ship); }}, {"replace-air", [&]() { ShowReplaceGroupVehicleWindow(ALL_GROUP, VehicleType::Aircraft); }}, {"templates", [&]() { ShowTemplateReplaceWindow(); }}, {"slots", [&]() { ShowTraceRestrictSlotWindow(company, VehicleType::Train); }},
		{"counters", [&]() { ShowTraceRestrictCounterWindow(company); }}, {"order-lists", [&]() { ShowOrderListManager(); }},
		{"station", [&]() { if (Station::IsValidID(station())) ShowStationViewWindow(station()); }}, {"departures", [&]() { if (Station::IsValidID(station())) ShowDeparturesWindow(station()); }}, {"tickets", [&]() { ShowPassengerTicketQuery(station()); }}, {"station-cargo", [&]() { if (Station::IsValidID(station())) ShowStationCargo(station()); }},
		{"towns", [&]() { ShowTownDirectory(); }}, {"town", [&]() { ShowTownViewWindow(town()); }}, {"authority", [&]() { extern void ShowTownAuthorityWindow(uint town); ShowTownAuthorityWindow(town().base()); }}, {"found-town", [&]() { ShowFoundTownWindow(); }}, {"town-graph", [&]() { ShowTownCargoGraph(town()); }},
		{"industries", [&]() { ShowIndustryDirectory(); }}, {"industry", [&]() { if (Industry::IsValidID(industry())) ShowIndustryViewWindow(industry()); }}, {"chain", [&]() { ShowIndustryCargoesWindow(); }}, {"found-industry", [&]() { ShowBuildIndustryWindow(); }},
		{"industry-graph", [&]() { if (Industry::IsValidID(industry())) ShowIndustryProductionGraph(industry()); }}, {"subsidies", [&]() { ShowSubsidiesList(); }},
		{"graph-profit", [&]() { ShowOperatingProfitGraph(); }}, {"graph-income", [&]() { ShowIncomeGraph(); }}, {"graph-cargo", [&]() { ShowDeliveredCargoGraph(); }}, {"graph-rating", [&]() { ShowPerformanceHistoryGraph(); }},
		{"graph-value", [&]() { ShowCompanyValueGraph(); }}, {"graph-rates", [&]() { ShowCargoPaymentRates(); }}, {"league", [&]() { ShowPerformanceLeagueTable(); }}, {"rating", [&]() { ShowPerformanceRatingDetail(); }},
		{"version-news", [&]() { ShowWhatIsNew(); }}, {"version-look", [&]() { ShowLookForNewVersion(); }}, {"version-check", [&]() { ShowCheckFiles(); }},
		{"version-other", [&]() { static constexpr std::string_view HOSTS[] = {"together-1.0", "together-99.0", ""}; ShowOtherVersion("127.0.0.1:3979", "Trestown and the long way", HOSTS[number < 3 ? number : 0]); }},
		{"news", [&]() { ShowMessageHistory(); }}, {"last-news", [&]() { ShowLastNewsMessage(); }}, {"about", [&]() { ShowAboutWindow(); }}, {"help", [&]() { ShowHelpWindow(); }}, {"land", [&]() { ShowLandInfo(TileXY(TileX(Town::Get(town())->xy) + 1, TileY(Town::Get(town())->xy))); }},
		{"cheats", [&]() { ShowCheatWindow(); }}, {"players", [&]() { ShowClientList(); }}, {"music", [&]() { ShowMusicWindow(); }}, {"save", [&]() { ShowSaveLoadDialog(AbstractFileType::Savegame, SaveLoadOperation::Save); }},
		{"load", [&]() { ShowSaveLoadDialog(AbstractFileType::Savegame, SaveLoadOperation::Load); }}, {"options", [&]() { ShowGameOptions(); }}, {"newgrf", [&]() { ShowNewGRFSettings(false, true, false, _grfconfig); }},
		{"newgrf-edit", [&]() { ShowNewGRFSettings(true, true, false, _grfconfig_newgame); }}, {"new-game", [&]() { ShowGenerateLandscape(); }}, {"heightmap", [&]() { ShowSaveLoadDialog(AbstractFileType::Heightmap, SaveLoadOperation::Load); }}, {"scenario", [&]() { ShowCreateScenario(); }},
		{"ai", [&]() { ShowAIConfigWindow(); }}, {"game-script", [&]() { ShowGSConfigWindow(); }}, {"script-debug", [&]() { ShowScriptDebugWindow(); }}, {"content", [&]() { ShowNetworkContentListWindow(nullptr, ContentType::End, ContentType::End); }},
		{"network", [&]() { ShowNetworkGameWindow(); }}, {"map", [&]() { ShowSmallMap(); }}, {"legend", [&]() { ShowLinkGraphLegend(); }}, {"view", [&]() { ShowExtraViewportWindow(); }}, {"signs", [&]() { ShowSignList(); }},
		{"transparency", [&]() { ShowTransparencyToolbar(); }}, {"zoning", [&]() { ShowZoningToolbar(); }}, {"plans", [&]() { ShowPlansWindow(); }}, {"screenshot", [&]() { ShowScreenshotWindow(); }}, {"trees", [&]() { ShowBuildTreesToolbar(); }},
		{"objects", [&]() { ShowBuildObjectPicker(); }}, {"houses", [&]() { ShowBuildHousePicker(nullptr); }}, {"modifiers", [&]() { ShowModifierKeyToggleWindow(); }}, {"story", [&]() { ShowStoryBook(company); }}, {"goals", [&]() { ShowGoalsList(company); }},
		{"cities", [&]() { ShowExternalCityWindow(); }}, {"entrance", [&]() { ShowExternalEntranceWindow(INVALID_TILE); }}, {"economy", [&]() { for (const ExternalCity *city : ExternalCity::Iterate()) { ShowExternalCityEconomyWindow(city->index); break; } }},
		{"blueprints", [&]() { ShowBlueprintToolbar(); }}, {"undo-list", [&]() { ShowBlueprintUndoList(); }}, {"frames", [&]() { ShowFramerateWindow(); }}, {"sprites", [&]() { ShowSpriteAlignerWindow(); }}, {"preview", [&]() { ShowEnginePreviewWindow(EngineID(0)); }},
		{"end-chart", [&]() { ShowEndGameChart(); }}, {"scores", [&]() { ShowHighscoreTable(); }}, {"progress", [&]() { ShowGenerateWorldProgress(); }},
		{"error", [&]() { ShowErrorMessage(GetEncodedString(STR_ERROR_CAN_T_CLEAR_THIS_AREA), GetEncodedString(STR_ERROR_SHIP_IN_THE_WAY), WarningLevel::Error); }},
		{"error-critical", [&]() { ShowErrorMessage(GetEncodedString(STR_CONFIG_ERROR), GetEncodedString(STR_ERROR_SHIP_IN_THE_WAY), WarningLevel::Critical); }}, {"warning", [&]() { ShowErrorMessage(GetEncodedString(STR_ERROR_CAN_T_CLEAR_THIS_AREA), GetEncodedString(STR_ERROR_SHIP_IN_THE_WAY), WarningLevel::Warning); }},
		{"question", [&]() { ShowQuery(GetEncodedString(STR_ABANDON_GAME_CAPTION), GetEncodedString(STR_ABANDON_GAME_QUERY), nullptr, nullptr); }},
		{"enter", [&]() { ShowQueryString("Together", STR_SIGN_LIST_CAPTION, 30, GetMainWindow(), CS_ALPHANUMERAL, {}); }}, {"money", [&]() { ShowEstimatedCostOrIncome(123456, _screen.width / 2, _screen.height / 2); }},
	};
	if (_test_window_names.empty()) for (const auto &[name, open] : windows) _test_window_names.emplace_back(name);
	for (const auto &[name, open] : windows) if (name == wanted) { IConsoleClose(); open(); return true; }      // Closed first, for some windows take the keyboard.
	return false;
}

/** What a window depends on, for photographs: seven companies that every town has an opinion of, or a player who only watches. */
static bool PrepareTestWindow(std::string_view what)
{
	if (what == "seven-companies") {
		static constexpr int ratings[] = {950, 850, 500, 150, -300, -900};
		for (int rating : ratings) {
			Company *c = DoStartupNewCompany(DSNC_NONE);
			if (c == nullptr) break;
			c->name = fmt::format("Test Railways {}", c->index.base() + 1); c->money = 40000;
			for (Town *t : Town::Iterate()) { t->ratings[c->index] = rating; t->have_ratings.Set(c->index); }
		}
		for (Town *t : Town::Iterate()) { t->exclusivity = CompanyID(1); t->exclusive_counter = 5; }
	} else if (what == "no-company") {
		for (Town *t : Town::Iterate()) { t->have_ratings = {}; t->exclusivity = CompanyID::Invalid(); t->exclusive_counter = 0; }
	} else if (what == "spectator") {
		SetLocalCompany(COMPANY_SPECTATOR);
	} else if (what == "own-company") {
		SetLocalCompany(CompanyID(0));
	} else if (what == "second-company") {
		SetLocalCompany(CompanyID(1));
	} else {
		return false;
	}
	MarkWholeScreenDirty();
	return true;
}

static bool ConOpenTestWindow(std::span<std::string_view> argv)
{
	if (argv.size() > 1 && PrepareTestWindow(argv[1])) return true;
	const uint number = argv.size() > 2 ? ParseInteger<uint>(argv[2]).value_or(UINT_MAX) : UINT_MAX;
	if (OpenTestWindow(argv.size() > 1 ? argv[1] : std::string_view{}, number)) return true;
	std::string names;
	for (const std::string &name : _test_window_names) names += name + " ";
	IConsolePrint(CC_DEFAULT, "{}", names);
	return true;
}

static uint _storm_steps = 0;

#ifdef __GLIBC__
/* As in malloc.h, which cannot be read any more after safeguards.h. */
struct PxMallInfo { size_t arena, ordblks, smblks, hblks, hblkhd, usmblks, fsmblks, uordblks, fordblks, keepcost; };
extern "C" PxMallInfo mallinfo2();
static size_t PxMemoryInUse() { const PxMallInfo m = mallinfo2(); return m.uordblks + m.hblkhd; }
#endif

/** One step of the storm: something happens to the windows, as if a player did it. */
static void StormStep()
{
	if (_game_mode != GameMode::Normal || !Company::IsValidID(_local_company)) return; // A guest of a network game has no company in the first moment.
	if (_storm_steps % 50 == 0) {
		/* What the game holds: the pictures, which may take up to a limit, and everything together. */
		extern size_t _spritecache_bytes_used;
		size_t all = 0;
#ifdef __GLIBC__
		all = PxMemoryInUse();
#endif
		SessionLog(fmt::format("MEMORY {} {}", _spritecache_bytes_used >> 20, all >> 20));
	}
	auto pick = [](uint n) { return InteractiveRandomRange(n); };
	auto movable = [](const Window *w) { return w->window_class != WindowClass::MainWindow && w->window_class != WindowClass::MainToolbar && w->window_class != WindowClass::Statusbar && w->window_class != WindowClass::Console && w->window_class != WindowClass::ToolTips; };
	auto some_window = [&]() -> Window * { uint n = pick(8); Window *found = nullptr; for (Window *w : Window::IterateFromFront()) if (movable(w)) { found = w; if (n-- == 0) break; } return found; };
	auto say = [](std::string what) { SessionLog(fmt::format("STORM {} {}", _storm_steps, what)); };
	const uint what = pick(1000);
	if (what < 600) {
		static const std::set<std::string_view> not_these{"content", "version-look", "version-other", "version-check", "network", "progress", "scores", "end-chart", "newgrf", "newgrf-edit"};      // They ask the internet, fill the screen, or change the sets of a running game, which may end it.
		if (_test_window_names.empty()) OpenTestWindow({}, UINT_MAX);
		const std::string &name = _test_window_names[pick(static_cast<uint>(_test_window_names.size()))];
		if (not_these.contains(name)) return;
		say("open " + name);
		OpenTestWindow(name, pick(2) == 0 ? UINT_MAX : pick(12));
	} else if (what < 820) {
		Window *w = some_window();
		if (w == nullptr) return;
		int dx = w->resize.step_width == 0 ? 0 : (static_cast<int>(pick(41)) - 20) * static_cast<int>(w->resize.step_width);
		int dy = w->resize.step_height == 0 ? 0 : (static_cast<int>(pick(21)) - 10) * static_cast<int>(w->resize.step_height);
		if (w->width + dx < static_cast<int>(w->nested_root->smallest_x) || w->width + dx > 3 * _screen.width) dx = 0;
		if (w->height + dy < static_cast<int>(w->nested_root->smallest_y) || w->height + dy > 3 * _screen.height) dy = 0;
		say(fmt::format("size class {} by {} {}", to_underlying(w->window_class), dx, dy));
		if (dx != 0 || dy != 0) ResizeWindow(w, dx, dy);
		w->left = static_cast<int>(pick(_screen.width)) - w->width / 2;
		w->top = pick(std::max(1, _screen.height - 40));
		MarkWholeScreenDirty();
	} else if (what < 960) {
		if (Window *w = some_window(); w != nullptr) { say(fmt::format("close class {}", to_underlying(w->window_class))); w->Close(); }
	} else if (what < 970) {
		say("close all");
		CloseNonVitalWindows();
	} else if (what < 980) {
		_settings_client.gui.light_windows = !_settings_client.gui.light_windows;
		say(fmt::format("light {}", _settings_client.gui.light_windows));
		ApplyWindowLook();
	} else if (what < 990) {
		_gui_scale_cfg = 75 + 25 * pick(11);
		say(fmt::format("scale {}", _gui_scale_cfg));
		if (AdjustGUIZoom(AGZM_MANUAL)) ReInitAllWindows(true);
	} else {
		static const std::vector<std::string_view> isos{"en_GB", "sk_SK", "ar_EG", "he_IL", "de_DE", "en_GB", "sk_SK"};
		const std::string_view iso = isos[pick(static_cast<uint>(isos.size()))];
		for (const LanguageMetadata &lang : _languages) {
			if (iso != StrMakeValid(lang.isocode)) continue;
			say(fmt::format("language {}", iso));
			ReadLanguagePack(&lang);
			CheckForMissingGlyphs();
			ClearAllCachedNames();
			UpdateAllVirtCoords();
			ReInitAllWindows(false);
			break;
		}
	}
}

static const IntervalTimer<TimerWindow> _storm_timer(TimeType::Milliseconds{70}, [](auto) {
	if (_storm_steps == 0) return;
	StormStep();
	if (--_storm_steps == 0) SessionLog("STORM over");
});

static bool ConStorm(std::span<std::string_view> argv)
{
	_storm_steps = argv.size() > 1 ? ParseInteger<uint>(argv[1]).value_or(1000) : 1000;
	return true;
}

static bool ConScaleInterface(std::span<std::string_view> argv)
{
	if (argv.size() < 2) return false;
	_gui_scale_cfg = ParseInteger<int>(argv[1]).value_or(100);
	if (AdjustGUIZoom(AGZM_MANUAL)) ReInitAllWindows(true);
	return true;
}

static bool ConPlaceTestWindow(std::span<std::string_view> argv)
{
	if (argv.size() < 3) return false;
	auto number = [&](size_t i) { return i < argv.size() ? ParseInteger<int>(argv[i]).value_or(-1) : -1; };
	for (Window *w : Window::IterateFromFront()) {
		if (w->window_class == WindowClass::Console || w->window_class == WindowClass::MainWindow || w->window_class == WindowClass::MainToolbar || w->window_class == WindowClass::Statusbar || w->window_class == WindowClass::ToolTips || w->window_class == WindowClass::SelectGame) continue;
		if (number(3) > 0) ResizeWindow(w, number(3) - w->width, number(4) - w->height, false, false);
		if (w->viewport != nullptr) { // The view of a train or a town goes with its window.
			w->viewport->left += number(1) - w->left;
			w->viewport->top += number(2) - w->top;
		}
		w->left = number(1);
		w->top = number(2);
		MarkWholeScreenDirty();
		return true;
	}
	return true;
}

static bool ConZoomToLevel(std::span<std::string_view> argv)
{
''')
sub("src/console_cmds.cpp", '''	IConsole::CmdRegister("zoomto",                  ConZoomToLevel);
''', '''	IConsole::CmdRegister("zoomto",                  ConZoomToLevel);
	IConsole::CmdRegister("open",                    ConOpenTestWindow);
	IConsole::CmdRegister("place",                   ConPlaceTestWindow);
	IConsole::CmdRegister("storm",                   ConStorm);
	IConsole::CmdRegister("scale",                   ConScaleInterface);
''')
sub("src/window.cpp", '''		if (light) LookBehindRoundCorners(w, area, (flags & DOWF_ALL_WINDOWS) != 0);
''', '''		if (light) LookBehindRoundCorners(w, area, (flags & DOWF_ALL_WINDOWS) != 0);
		extern int _contrast_window; // PX_CONTRAST
		_contrast_window = to_underlying(w->window_class);
''')
sub("src/gfx.cpp", '''static int DrawLayoutLine(const ParagraphLayouter::Line &line, int y, int left, int right, Alignment align, bool underline, bool truncation, ExtendedTextColour default_colour)
{
''', '''#include <map>
#include <set>
int _contrast_window = -1; // PX_CONTRAST

/** Writes down a line of text that is hard to read. */
struct ContrastTest {
	static double Brightness(Colour c)
	{
		auto linear = [](uint8_t v) { const double x = v / 255.0; return x <= 0.04045 ? x / 12.92 : std::pow((x + 0.055) / 1.055, 2.4); };
		return 0.2126 * linear(c.r) + 0.7152 * linear(c.g) + 0.0722 * linear(c.b);
	}
	static double Ratio(Colour a, Colour b) { const double x = Brightness(a), y = Brightness(b); return (std::max(x, y) + 0.05) / (std::min(x, y) + 0.05); }
	std::vector<Colour> before{};
	Rect r{};
	void Look(std::vector<Colour> &pixels) const
	{
		Blitter *blitter = BlitterFactory::GetCurrentBlitter();
		pixels.clear();
		for (int y = r.top; y <= r.bottom; y++) for (int x = r.left; x <= r.right; x++) pixels.push_back(blitter->GetPixel32(_cur_dpi->dst_ptr, x - _cur_dpi->left, y - _cur_dpi->top));
	}
	ContrastTest(int left, int top, int right, int bottom)
	{
		static const char *file = std::getenv("PX_CONTRAST");
		if (file == nullptr || BlitterFactory::GetCurrentBlitter()->GetScreenDepth() != 32 || _cur_dpi->zoom != ZoomLevel::Min) return;
		r = {std::max(left, _cur_dpi->left), std::max(top, _cur_dpi->top), std::min(right, _cur_dpi->left + _cur_dpi->width - 1), std::min(bottom, _cur_dpi->top + _cur_dpi->height - 1)};
		if (r.left <= r.right && r.top <= r.bottom) Look(before);
	}
	void Compare(const ParagraphLayouter::Line &line)
	{
		if (before.empty()) return;
		std::vector<Colour> after; Look(after);
		double best = 0; Colour fg{}, bg{}; uint changed = 0; uint64_t sr = 0, sg = 0, sb = 0;
		for (size_t i = 0; i < after.size(); i++) if (after[i].r != before[i].r || after[i].g != before[i].g || after[i].b != before[i].b) { changed++; sr += before[i].r; sg += before[i].g; sb += before[i].b; }
		if (changed < 12) return;
		bg = Colour(sr / changed, sg / changed, sb / changed);
		for (size_t i = 0; i < after.size(); i++) if (after[i].r != before[i].r || after[i].g != before[i].g || after[i].b != before[i].b) if (const double ratio = Ratio(after[i], bg); ratio > best) { best = ratio; fg = after[i]; }
		static const double enough = std::getenv("PX_CONTRAST_MIN") != nullptr ? std::atof(std::getenv("PX_CONTRAST_MIN")) : 4.5;
		if (best >= enough) return;
		std::string text;
		for (size_t run = 0; run < line.CountRuns(); run++) for (GlyphID g : line.GetVisualRun(run).GetGlyphs()) { const char32_t c = _contrast_letters[g & 0xFFFF]; text += c >= 32 && c < 127 ? static_cast<char>(c) : '?'; }
		static std::set<std::string> known;
		std::string entry = fmt::format("class {} contrast {:.1f} letters {},{},{} ground {},{},{} size {} text {}", _contrast_window, best, fg.r, fg.g, fg.b, bg.r, bg.g, bg.b, r.bottom - r.top + 1, text);
		if (!known.insert(entry).second) return;
		if (FILE *f = fopen(std::getenv("PX_CONTRAST"), "a"); f != nullptr) { fmt::print(f, "{}\\n", entry); fclose(f); }
	}
	static inline std::map<uint32_t, char32_t> _contrast_letters{};
};

static int DrawLayoutLine(const ParagraphLayouter::Line &line, int y, int left, int right, Alignment align, bool underline, bool truncation, ExtendedTextColour default_colour)
{
	if (static bool once = true; once && std::getenv("PX_CONTRAST") != nullptr) { once = false; for (char32_t c = 32; c < 127; c++) for (FontSize fs : {FontSize::Normal, FontSize::Small, FontSize::Large}) ContrastTest::_contrast_letters.try_emplace(FontCache::Get(fs)->MapCharToGlyph(c) & 0xFFFF, c); }
''')
sub("src/gfx.cpp", '''	GfxBlitterCtx ctx(_cur_dpi);
	ctx.light_ground = _light_ground;

	const uint shadow_offset = ScaleGUITrad(1);
''', '''	GfxBlitterCtx ctx(_cur_dpi);
	ctx.light_ground = _light_ground;
	ContrastTest contrast_test(left, y, right, y + h - 1);
	struct ContrastEnd { ContrastTest &test; const ParagraphLayouter::Line &line; ~ContrastEnd() { test.Compare(line); } } contrast_end{contrast_test, line};

	const uint shadow_offset = ScaleGUITrad(1);
''')
sub("src/gfx.cpp", '''int DrawString(int left, int right, int top, std::string_view str, ExtendedTextColour colour, Alignment align, bool underline, FontSize fontsize)
{
''', '''/** PX_CUT: writes down a text that has too little room. */
static void NoteCutText(std::string_view str, int needs, int has, std::string_view what)
{
	static const char *file = std::getenv("PX_CUT");
	if (file == nullptr || needs <= has || _cur_dpi->zoom != ZoomLevel::Min) return;
	std::string text;
	for (size_t i = 0; i < str.size();) { // Without the codes for colours and the like.
		const uint8_t a = str[i];
		const size_t bytes = a < 0x80 ? 1 : a < 0xE0 ? 2 : a < 0xF0 ? 3 : 4;
		const bool code = a < 32 || (bytes == 3 && i + 1 < str.size() && (a == 0xEE || (a == 0xEF && static_cast<uint8_t>(str[i + 1]) < 0xA4)));
		text += code ? std::string_view{" "} : str.substr(i, bytes);
		i += bytes;
	}
	static std::set<std::string> known;
	if (!known.insert(fmt::format("{} {} {}", _contrast_window, _gui_scale, text)).second) return;
	if (FILE *f = fopen(file, "a"); f != nullptr) { fmt::print(f, "class {} at {} {} {} of {} text {}\\n", _contrast_window, _gui_scale, what, has, needs, text); fclose(f); }
}

int DrawString(int left, int right, int top, std::string_view str, ExtendedTextColour colour, Alignment align, bool underline, FontSize fontsize)
{
''')
sub("src/gfx.cpp", '''	Layouter layout(str, INT32_MAX, fontsize);
	if (layout.empty()) return 0;

	return DrawLayoutLine(*layout.front(), top, left, right, align, underline, true, colour);
''', '''	Layouter layout(str, INT32_MAX, fontsize);
	if (!layout.empty()) NoteCutText(str, layout.front()->GetWidth(), right - left + 1, "wide");
	if (layout.empty()) return 0;

	return DrawLayoutLine(*layout.front(), top, left, right, align, underline, true, colour);
''') # debug-play.py waits at the last three of these lines.
sub("src/gfx.cpp", '''	int total_height = layout.GetBounds().height;
''', '''	int total_height = layout.GetBounds().height;
	NoteCutText(str, total_height, maxh, "high");
''')
print("undone" if undo else "done")

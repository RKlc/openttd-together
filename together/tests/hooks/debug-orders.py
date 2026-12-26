#!/usr/bin/env python3
"""For tests only, never in a program that is handed out. After debug-windows.py. Usage: <this> <source folder> [undo]

The window with the orders of a vehicle. Console commands:
orders-fill <train|bus|ship|plane|list> [other]   gives the first such vehicle one order of every kind that there is, all conditions of a jump included, and opens its window. "list": a list of orders without a vehicle. "other": as another company sees it.
orders-select <n>                                 selects an order, as a click on it does; -1 none
orders-size <width> [<height>]                    makes the window as wide and high as a player would who drags its corner; it stops at its smallest size
orders-say, close-orders                          writes the size of the window into the log; closes it
orders-names <n>                                  slots, groups, counters and lists in these orders get names of n letters
open-details                                      the details of the vehicle whose window is open
orders-check [all]                                selects every order at every width and looks at every button: is its text whole, do the rows fill the window, does the window keep its width and get its height back?
                                                  "all": in every language at 100, 150 and 200 %. Each fault is a line with FAULT ORDERS in the log, and the last line says how much was looked at.
PX_COMMANDS=<file>                                what stands in this file is done as if it was typed into the console, and the file is removed
"""
import sys
undo = "undo" in sys.argv; root = sys.argv[1]
def sub(path, a, b):
    p = root + "/" + path; s = open(p, encoding="utf-8").read()
    if undo: a, b = b, a
    assert s.count(a) == 1, (path, s.count(a), a[:70]); open(p, "w", encoding="utf-8").write(s.replace(a, b))
sub("src/console_cmds.cpp", '''static bool ConZoomToLevel(std::span<std::string_view> argv)
{
''', '''#include <filesystem>
#include <fstream>
static bool ConTestOrders(std::span<std::string_view> argv)
{
	extern void TestOrdersWindow(std::span<std::string_view> argv);
	IConsoleClose();
	TestOrdersWindow(argv);
	return true;
}

/* PX_COMMANDS=<file>: what stands in this file is done as if it was typed into the console, and then the file is removed. Typing by xdotool goes wrong on a busy machine. */
static const IntervalTimer<TimerWindow> _test_commands_timer(TimeType::Milliseconds{40}, [](auto) {
	static const char *file = std::getenv("PX_COMMANDS");
	if (file == nullptr) return;
	std::ifstream in(file);
	if (!in.is_open()) return;
	std::vector<std::string> lines;
	for (std::string line; std::getline(in, line);) lines.push_back(line);
	in.close();
	for (const std::string &line : lines) IConsoleCmdExec(line);
	std::filesystem::remove(file);
});

static bool ConZoomToLevel(std::span<std::string_view> argv)
{
''')
sub("src/console_cmds.cpp", '''	IConsole::CmdRegister("zoomto",                  ConZoomToLevel);
''', '''	IConsole::CmdRegister("zoomto",                  ConZoomToLevel);
	for (const char *name : {"orders-fill", "orders-select", "orders-size", "orders-check", "orders-say", "close-orders", "open-details", "orders-names"}) IConsole::CmdRegister(name, ConTestOrders);
''')
sub("src/order_gui.cpp", '''void ShowOrdersWindow(const Vehicle *v)
{
''', '''#include "language.h"
#include "gui.h"
#include "train_cmd.h"
#include "widgets/vehicle_widget.h"

void ShowOrderListEditor(OrderListID id);

struct OrdersWindowTester {
	OrdersWindow &w;
	static inline uint layouts = 0, buttons = 0, faults = 0;
	static inline std::set<std::string> said{};

	static void Say(std::string what)
	{
		faults++;
		if (said.insert(what).second) Debug(misc, 0, "FAULT ORDERS {}", what);
	}

	/** Look at all buttons as they stand now. */
	void Look(int width, int wanted_height, std::string_view where)
	{
		layouts++;
		if (this->w.width != width) Say(fmt::format("{}: the window was {} wide and is {}", where, width, this->w.width));
		const int smallest = this->w.nested_root->smallest_y;
		if (this->w.height != std::max(wanted_height, smallest)) Say(fmt::format("{}: height {}, wanted {}, smallest {}", where, this->w.height, wanted_height, smallest));
		std::map<int, int> rows;
		int bottom = 0;
		for (WidgetID widget = 0; widget <= WID_O_LAST_ROW; widget++) {
			const NWidgetLeaf *leaf = dynamic_cast<const NWidgetLeaf *>(this->w.GetWidget<NWidgetBase>(widget));
			if (leaf == nullptr) continue;
			const NWidgetBase *area = nullptr;
			bool shown = true;
			const NWidgetBase *child = leaf;
			for (const NWidgetBase *p = leaf->parent; p != nullptr; child = p, p = p->parent) {
				if (const auto *stack = dynamic_cast<const NWidgetStacked *>(p); stack != nullptr && !stack->IsChildSelected(child)) shown = false;
				if (p == this->w.GetWidget<NWidgetBase>(WID_O_BUTTONS)) area = p;
			}
			if (!shown) continue;
			const bool title = dynamic_cast<const NWidgetContainer *>(leaf->parent) == this->w.GetWidget<NWidgetContainer>(WID_O_TITLE_BUTTONS);
			if (area == nullptr && !title) continue;
			buttons++;
			bottom = std::max<int>(bottom, leaf->pos_y + leaf->current_y);
			if (leaf->pos_x < 0 || leaf->pos_x + static_cast<int>(leaf->current_x) > this->w.width || leaf->pos_y + static_cast<int>(leaf->current_y) > this->w.height) Say(fmt::format("{}: button {} at {},{} size {}x{} is outside of {}x{}", where, widget, leaf->pos_x, leaf->pos_y, leaf->current_x, leaf->current_y, this->w.width, this->w.height));
			if (area != nullptr) rows[leaf->pos_y] += leaf->current_x;

			int extra;
			switch (leaf->type) {
				case WWT_DROPDOWN: case NWID_BUTTON_DROPDOWN: extra = NWidgetLeaf::GetDropdownBoxDimension().width + WidgetDimensions::scaled.dropdowntext.Horizontal(); break;
				case WWT_TEXTBTN: case WWT_PUSHTXTBTN: extra = WidgetDimensions::scaled.framerect.Horizontal(); break;
				case WWT_PUSHBTN: extra = 0; break;
				default: continue;
			}
			const std::string text = widget == WID_O_TIMETABLE_VIEW ? GetString(STR_ORDERS_TIMETABLE_VIEW) : this->w.GetWidgetString(widget, leaf->GetString());
			const int needed = GetStringBoundingBox(text).width + extra;
			if (static_cast<int>(leaf->current_x) < needed) Say(fmt::format("{}: \\"{}\\" needs {} and has {}, window {}", where, text, needed, leaf->current_x, this->w.width));
		}
		if (bottom != this->w.height && this->w.IsLocalTarget()) Say(fmt::format("{}: the lowest button ends at {}, the window at {}", where, bottom, this->w.height));
		/* Rows with an empty place have a panel without a number there. */
		for (const auto &[y, sum] : rows) if (sum > this->w.width) Say(fmt::format("{}: the row at {} is {} wide in a window of {}", where, y, sum, this->w.width));
		const int list = this->w.GetWidget<NWidgetBase>(WID_O_ORDER_LIST)->current_y;
		if (list < 3 * GetCharacterHeight(FontSize::Normal)) Say(fmt::format("{}: the list is only {} high", where, list));
	}

	/** Make the window as wide and high as asked, as a hand would. */
	void Resize(int width, int height)
	{
		ResizeWindow(&this->w, std::max<int>(width, this->w.nested_root->smallest_x) - this->w.width, 0, false, false);
		if (height > 0) ResizeWindow(&this->w, 0, std::max<int>(height, this->w.nested_root->smallest_y) - this->w.height, false, false);
	}

	void Select(int order)
	{
		this->w.CloseChildWindows();
		this->w.selected_order = order;
		this->w.UpdateButtonState();
	}

	void Check(std::string_view language, int steps)
	{
		const std::string where = fmt::format("{} {} %", language, _gui_scale);
		this->w.left = this->w.top = 0;
		this->Select(-1);
		const Dimension usual = this->w.GetDefaultSize();
		this->Resize(1, 1);
		const int smallest = this->w.width;
		this->Select(0);
		const int rows = this->w.GetWidget<NWidgetBase>(WID_O_BUTTONS)->current_y / std::max(1U, this->w.GetWidget<NWidgetBase>(WID_O_RESIZE)->current_y);
		this->Select(-1);
		this->Resize(usual.width, usual.height);
		if (this->w.width != static_cast<int>(usual.width) || this->w.height != static_cast<int>(usual.height)) Say(fmt::format("{}: the usual size is {}x{}, but it got {}x{}", where, usual.width, usual.height, this->w.width, this->w.height));
		Debug(misc, 0, "ORDERS {}: usual {}x{}, smallest width {}, {} rows then, orders {}", where, usual.width, usual.height, smallest, rows, this->w.NumOrders());
		if (this->w.GetWidget<NWidgetStacked>(WID_O_SEL_TOP_ROW) != nullptr || this->w.GetWidget<NWidgetStacked>(WID_O_SEL_TOP_ROW_GROUNDVEHICLE) != nullptr) {
			const uint row = this->w.GetWidget<NWidgetBase>(WID_O_SKIP)->current_y;
			for (int order = 0; order < 2; order++) {
				this->Select(order);
				if (this->w.GetWidget<NWidgetBase>(WID_O_BUTTONS)->current_y != 2 * row || this->w.GetWidget<NWidgetContainer>(WID_O_TITLE_BUTTONS)->IsEmpty()) Say(fmt::format("{}: the window opens {} wide, and that is too narrow for two rows of buttons", where, usual.width));
			}
			this->Select(-1);
		}
		std::vector<int> widths{static_cast<int>(usual.width), smallest};
		for (int i = 1; i < steps; i++) widths.push_back(smallest + (ScaleGUITrad(700) - smallest) * i / steps);
		for (int height : {static_cast<int>(usual.height), static_cast<int>(usual.height) * 2, 1}) {
			for (int width : widths) {
				this->Select(-1);
				this->Resize(width, height);
				if (this->w.width != width) Say(fmt::format("{}: asked for a width of {}, got {}", where, width, this->w.width));
				const int wanted = this->w.wanted_height;
				for (int order = -1; order <= static_cast<int>(this->w.NumOrders()); order++) {
					this->Select(order);
					this->Look(width, wanted, fmt::format("{}, order {}", where, order));
				}
			}
		}
		this->Select(-1);
		this->Resize(usual.width, usual.height);
	}
};

static Vehicle *GetOrderTestVehicle(VehicleType type)
{
	for (Vehicle *v : Vehicle::Iterate()) if (v->type == type && v->IsPrimaryVehicle() && v->owner == _local_company && v->GetNumOrders() > 0) return v;
	return nullptr;
}

static void FillTestOrders(Vehicle *v)
{
	auto add = [v](Order &&order) { InsertOrder(v, std::move(order), v->GetNumOrders()); return v->GetNumOrders() - 1; };
	const VehicleType type = v->type;
	StationID station = StationID::Invalid();
	for (const Order *order : v->Orders()) if (order->IsType(OT_GOTO_STATION)) station = order->GetDestination().ToStationID();
	for (const Depot *d : Depot::Iterate()) {
		if (type == VehicleType::Aircraft || GetDepotVehicleType(*d) != type) continue;
		for (OrderDepotActionFlags action : {OrderDepotActionFlags{}, OrderDepotActionFlags{ODATFB_HALT}, OrderDepotActionFlags{ODATFB_UNBUNCH}}) { Order o; o.MakeGoToDepot(d->index, OrderDepotTypeFlag::PartOfOrders, ONSF_NO_STOP_AT_INTERMEDIATE_STATIONS, action); add(std::move(o)); }
		{ Order o; o.MakeGoToDepot(d->index, {OrderDepotTypeFlag::PartOfOrders, OrderDepotTypeFlag::Service}); add(std::move(o)); }
		break;
	}
	if (type == VehicleType::Aircraft) { Order o; o.MakeGoToDepot(station, OrderDepotTypeFlag::PartOfOrders); add(std::move(o)); }
	for (const Waypoint *wp : Waypoint::Iterate()) if (type == VehicleType::Train && wp->facilities.Test(StationFacility::Train)) { Order o; o.MakeGoToWaypoint(wp->index); add(std::move(o)); break; }
	for (OrderConditionVariable ocv : _order_conditional_variable) {
		Order o; o.MakeConditional(0);
		const VehicleOrderID n = add(std::move(o));
		if (Command<Commands::ModifyOrder>::Do(DoCommandFlag::Execute, OrderTargetType::Vehicle, v->index.base(), n, MOF_COND_VARIABLE, to_underlying(ocv), {}, {}).Failed()) { DeleteOrder(v, n); continue; }
		/* The longest thing to compare with. */
		for (uint16_t occ = 7; occ > 0; occ--) if (Command<Commands::ModifyOrder>::Do(DoCommandFlag::Execute, OrderTargetType::Vehicle, v->index.base(), n, MOF_COND_COMPARATOR, occ, {}, {}).Succeeded()) break;
	}
	{ Order o; o.MakeReleaseSlot(); add(std::move(o)); }
	{ Order o; o.MakeTryAcquireSlot(); add(std::move(o)); }
	{ Order o; o.MakeReleaseSlotGroup(); add(std::move(o)); }
	{ Order o; o.MakeChangeCounter(); add(std::move(o)); }
	{ Order o; o.MakeLabel(OLST_TEXT); add(std::move(o)); }
	{ Order o; o.MakeLabel(OLST_DEPARTURES_VIA); add(std::move(o)); }
	{ Order o; o.MakeExecuteSchedule(); add(std::move(o)); }
	if (type == VehicleType::Train) {
		{ Order o; o.MakeWaitCouple(); add(std::move(o)); }
		{ Order o; o.MakeGoToCouple(); add(std::move(o)); }
		{ Order o; o.MakeDecouple(); add(std::move(o)); }
	}
}

void TestOrdersWindow(std::span<std::string_view> argv)
{
	auto number = [&](size_t i, int otherwise) { return i < argv.size() ? ParseInteger<int>(argv[i]).value_or(otherwise) : otherwise; };
	if (argv[0] == "orders-fill") {
		const std::string_view what = argv.size() > 1 ? argv[1] : "train";
		const VehicleType type = what == "bus" ? VehicleType::Road : what == "ship" ? VehicleType::Ship : what == "plane" ? VehicleType::Aircraft : VehicleType::Train;
		/* Another company's window is what somebody sees who only looks on. */
		static const CompanyID home = _local_company;
		SetLocalCompany(home);
		Vehicle *v = GetOrderTestVehicle(type);
		if (v == nullptr) { Debug(misc, 0, "ORDERS there is no {} with orders", what); return; }
		if (v->GetNumOrders() < 25) FillTestOrders(v);
		OrderList *list = nullptr;
		if (what == "list") {
			for (OrderList *ol : OrderList::Iterate()) if (ol->IsPlayerCreated() && !ol->IsScheduleGroup()) list = ol;
			if (list == nullptr) {
				Command<Commands::CreateOrderList>::Do(DoCommandFlag::Execute, "Test list", OrderListID::Invalid(), false);
				for (OrderList *ol : OrderList::Iterate()) if (ol->IsPlayerCreated() && !ol->IsScheduleGroup()) list = ol;
				list->SetPublic(true);
				for (const Order *order : v->Orders()) list->InsertOrderAt(Order(*order), list->GetNumOrders());
			}
		}
		Debug(misc, 0, "ORDERS {} {} has {}", what, v->index.base(), list != nullptr ? list->GetNumOrders() : v->GetNumOrders());
		if (argv.size() > 2 && argv[2] == "other") SetLocalCompany(COMPANY_SPECTATOR);
		if (list != nullptr) {
			ShowOrderListEditor(list->index);
		} else {
			ShowOrdersWindow(v);
		}
		return;
	}
	if (argv[0] == "open-details") {
		for (Window *x : Window::IterateFromFront()) if (x->window_class == WindowClass::VehicleView) { x->OnClick({}, WID_VV_SHOW_DETAILS, 1); return; }
		return;
	}
	OrdersWindow *w = nullptr;
	for (Window *x : Window::IterateFromFront()) if (w == nullptr) w = dynamic_cast<OrdersWindow *>(x);
	if (w == nullptr) { Debug(misc, 0, "ORDERS no window is open"); return; }
	OrdersWindowTester tester{*w};
	if (argv[0] == "close-orders") {
		w->Close();
		return;
	} else if (argv[0] == "orders-names") {
		const Vehicle *v = w->vehicle;
		const std::string name = std::string("Platforms of the main line to Hefingley North, for all trains that come from the harbour and from the two mines in the hills beyond").substr(0, number(1, 20));
		static TraceRestrictSlot *slot = nullptr;
		static TraceRestrictSlotGroup *group = nullptr;
		static TraceRestrictCounter *counter = nullptr;
		if (slot == nullptr) {
			slot = TraceRestrictSlot::Create(_local_company, v->type);
			group = TraceRestrictSlotGroup::Create(_local_company, v->type);
			counter = TraceRestrictCounter::Create(_local_company);
		}
		slot->name = group->name = counter->name = name;
		int changed = 0;
		for (VehicleOrderID n = 0; n < v->GetNumOrders(); n++) {
			auto modify = [&](ModifyOrderFlags what, uint16_t value) { if (Command<Commands::ModifyOrder>::Do(DoCommandFlag::Execute, OrderTargetType::Vehicle, v->index.base(), n, what, value, {}, {}).Succeeded()) changed++; };
			const Order *o = v->GetOrder(n);
			if (o->IsType(OT_SLOT)) modify(MOF_SLOT, slot->index.base());
			if (o->IsType(OT_SLOT_GROUP)) modify(MOF_SLOT_GROUP, group->index.base());
			if (o->IsType(OT_COUNTER)) modify(MOF_COUNTER_ID, counter->index.base());
			if (o->IsType(OT_GOTO_COUPLE)) modify(MOF_COUPLE_SLOT, slot->index.base());
			if (!o->IsType(OT_CONDITIONAL)) continue;
			switch (o->GetConditionVariable()) {
				case OrderConditionVariable::SlotOccupancy: case OrderConditionVariable::VehicleInSlot: modify(MOF_COND_VALUE, slot->index.base()); break;
				case OrderConditionVariable::VehicleInSlotGroup: modify(MOF_COND_VALUE, group->index.base()); break;
				case OrderConditionVariable::CounterValue: modify(MOF_COND_VALUE_2, counter->index.base()); break;
				default: break;
			}
		}
		Debug(misc, 0, "ORDERS {} orders have the name {}", changed, name);
		tester.Select(w->selected_order);
	} else if (argv[0] == "orders-say") {
	} else if (argv[0] == "orders-select") {
		tester.Select(number(1, -1));
	} else if (argv[0] == "orders-size") {
		tester.Resize(number(1, 1), number(2, 0));
	} else if (argv.size() > 1 && argv[1] == "all") {
		for (const LanguageMetadata &lang : _languages) {
			ReadLanguagePack(&lang);
			CheckForMissingGlyphs();
			for (int scale : {100, 150, 200}) {
				_gui_scale_cfg = scale;
				AdjustGUIZoom(AGZM_MANUAL);
				ReInitAllWindows(true);
				/* It opens with a size for its language. */
				const Vehicle *v = w->vehicle;
				w->Close();
				ShowOrdersWindow(v);
				w = dynamic_cast<OrdersWindow *>(FindWindowById(WindowClass::VehicleOrders, v->index));
				OrdersWindowTester{*w}.Check(lang.name, 6);
			}
		}
	} else {
		tester.Check(_current_language->name, number(1, 40));
	}
	if (argv[0] == "orders-check") Debug(misc, 0, "ORDERS looked at {} buttons in {} layouts, {} faults", OrdersWindowTester::buttons, OrdersWindowTester::layouts, OrdersWindowTester::faults);
	if (const Window *view = w->HasVehicle() ? FindWindowById(WindowClass::VehicleView, w->vehicle->index) : nullptr; view != nullptr) Debug(misc, 0, "ORDERS at {} % the window of the vehicle is {} wide, that of its orders at least {}", _gui_scale, view->width, w->nested_root->smallest_x);
	if (argv[0] != "orders-check") Debug(misc, 0, "ORDERS the window is {}x{} at {},{}, the smallest {}x{}, wanted height {}", w->width, w->height, w->left, w->top, w->nested_root->smallest_x, w->nested_root->smallest_y, w->wanted_height);
}

void ShowOrdersWindow(const Vehicle *v)
{
''')
sub("src/order_gui.cpp", '''struct OrdersWindow : public GeneralVehicleWindow {
private:
''', '''struct OrdersWindow : public GeneralVehicleWindow {
friend struct OrdersWindowTester;
friend void TestOrdersWindow(std::span<std::string_view> argv);
private:
''')

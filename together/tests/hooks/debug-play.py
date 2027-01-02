#!/usr/bin/env python3
"""For tests only, never in a program that is handed out. Usage: <this> <source folder> [undo]

Lets play.py see what a player sees. It only looks, it never does anything in the game. Alone or after debug-windows.py and others.
Twenty times a second the game looks for the file play.in in its working folder. Its first line is a number, every other line a command of the console. The answers go to play.out,
behind the same number; nothing appears on the screen. New commands, each answers with one line of JSON:
  ui                   every open window from the front to the back: class, number, rectangle, whether it has the keyboard; its buttons: kind, rectangle, tooltip, disabled, pressed;
                       every text that can really be seen, with its place. So the lines of a list and of a dropdown need nothing of their own.
  tileat <x> <y> [<right> <down>]   where this point of a tile (0 to 15 along both axes of the map, 8 is the middle) is on the screen, and which window lies over it
  tileunder <sx> <sy>  the tile there
  pit                  what the view below the ground has opened: whether the player looks there, the level, the squares, and where the poles (top, left, right, bottom) and the digger stand on the screen
  news                 errors, news and chat since the last question
  state                company, money, date, my vehicles, my stations with the squares of their railway platforms above and below the ground, the trees, whether the grid lies on the ground
  land <x1> <y1> <x2> <y2>   the map as letters, to find a place for a case: . flat, / a slope, t trees, ~ water, H house, + road, = rail, S station, I industry, o object, B bridge or tunnel
  below <x> <y>        the track on this tile below the ground, level by level: its pieces, its kind, and whether it belongs to a station
  wagons               every wagon and engine in the open windows of train depots: row by row, where it is on the screen, its engine's name and all its parts
  wagons <words>       the wagons on sale whose name has these words, with the number of their parts; "" for all that have more than one
  pace <n>             the clock runs n times as fast; in a network game every player has to be told
"""
import re, sys
undo = "undo" in sys.argv; root = sys.argv[1]
def sub(path, a, b):
    p = root + "/" + path; s = open(p, encoding="utf-8").read()
    if undo: a, b = b, a
    assert s.count(a) == 1, (path, s.count(a), a[:70]); open(p, "w", encoding="utf-8").write(s.replace(a, b))
enum = re.search(r"enum class WindowClass : uint16_t \{(.*?)\n\};", open(root + "/src/window_type.h", encoding="utf-8").read(), re.S).group(1)
names = [n for n in re.findall(r"^\t([A-Z]\w*)(?:,| = [^W\n]*,)", re.sub(r"/\*.*?\*/", "", enum, flags=re.S), re.M) if n not in ("Invalid", "End")]; names[names.index("None")] = "MainWindow"

sub("src/gfx.cpp", '''int DrawString(int left, int right, int top, std::string_view str, ExtendedTextColour colour, Alignment align, bool underline, FontSize fontsize)
{
''', '''#include <mutex>
struct PxPlText { int l, t, r, b; std::string s; };
std::vector<PxPlText> *_px_pl_texts = nullptr; // Takes down every text while the screen is drawn. The world is drawn by several threads.
static std::mutex _px_pl_lock;
static void PxPlWrite(int left, int top, int width, int height, std::string_view str)
{
	std::lock_guard guard(_px_pl_lock);
	const int bytes = BlitterFactory::GetCurrentBlitter()->GetScreenDepth() / 8;
	if (_px_pl_texts == nullptr || bytes == 0 || _screen.pitch == 0) return;
	const ptrdiff_t off = (static_cast<uint8_t *>(_cur_dpi->dst_ptr) - static_cast<uint8_t *>(_screen.dst_ptr)) / bytes;
	if (off < 0 || off >= static_cast<ptrdiff_t>(_screen.pitch) * _screen.height) return;
	const int x = static_cast<int>(off % _screen.pitch), y = static_cast<int>(off / _screen.pitch);
	/* Only the part that can be seen: a window is drawn in pieces, around those that lie over it. */
	const int l = std::max(left, _cur_dpi->left), r = std::min(left + width - 1, _cur_dpi->left + _cur_dpi->width - 1), t = std::max(top, _cur_dpi->top), b = std::min(top + height - 1, _cur_dpi->top + _cur_dpi->height - 1);
	if (l > r || t > b) return;
	_px_pl_texts->push_back({l - _cur_dpi->left + x, t - _cur_dpi->top + y, r - _cur_dpi->left + x, b - _cur_dpi->top + y, std::string(str)});
}
static int PxPlLeft(int left, int right, int width, Alignment align)
{
	if (width >= right - left) return left;
	const bool rtl = _current_text_dir == TD_RTL;
	if (align.h == AlignmentH::Centre) return (left + right - width) / 2;
	return (align.h == AlignmentH::End) != rtl ? right - width + 1 : left;
}

int DrawString(int left, int right, int top, std::string_view str, ExtendedTextColour colour, Alignment align, bool underline, FontSize fontsize)
{
''')
sub("src/gfx.cpp", '''	if (layout.empty()) return 0;

	return DrawLayoutLine(*layout.front(), top, left, right, align, underline, true, colour);
''', '''	if (layout.empty()) return 0;

	if (_px_pl_texts != nullptr) { const int w = std::min<int>(layout.GetBounds().width, right - left + 1); PxPlWrite(PxPlLeft(left, right, w, align), top, w, layout.GetBounds().height, str); }
	return DrawLayoutLine(*layout.front(), top, left, right, align, underline, true, colour);
''')
sub("src/gfx.cpp", '''	int last_line = top;
	int first_line = bottom;

	for (const auto &line : layout) {
''', '''	int last_line = top;
	int first_line = bottom;
	if (_px_pl_texts != nullptr) { const int w = std::min<int>(layout.GetBounds().width, maxw); PxPlWrite(PxPlLeft(left, right, w, align), y, w, std::min(total_height, maxh), str); }

	for (const auto &line : layout) {
''')
sub("src/misc_gui.cpp", '''void GuiShowTooltips(Window *parent, EncodedString &&text, TooltipCloseCondition close_tooltip)
{
''', '''std::string *_px_pl_tip = nullptr; // Somebody only wants to know what the tooltip would say.
/** The keys that the tooltip names, behind a mark. */
std::string PxPlKeys()
{
	std::string all;
	for (uint16_t code : _tooltip_keys) {
		std::string one;
		for (const std::string &label : GetKeyLabels(code)) one += (one.empty() ? "" : " + ") + label;
		if (!one.empty()) all += (all.empty() ? "‖" : ", ") + one;
	}
	return all;
}
void GuiShowTooltips(Window *parent, EncodedString &&text, TooltipCloseCondition close_tooltip)
{
	if (_px_pl_tip != nullptr) { *_px_pl_tip = text.GetDecodedString() + PxPlKeys(); return; }
''')
sub("src/misc_gui.cpp", '''void GuiShowTooltips(Window *parent, EncodedString &&text, TooltipCloseCondition close_tooltip, const Rect &about, bool beside)
{
''', '''void GuiShowTooltips(Window *parent, EncodedString &&text, TooltipCloseCondition close_tooltip, const Rect &about, bool beside)
{
	if (_px_pl_tip != nullptr) { *_px_pl_tip = text.GetDecodedString() + PxPlKeys(); return; }
''')
sub("src/blueprint_gui.cpp", '''static void ShowBlueprintPreview(Window *parent, const Blueprint &blueprint, TooltipCloseCondition close_cond)
{
''', '''extern std::string *_px_pl_tip;
static void ShowBlueprintPreview(Window *parent, const Blueprint &blueprint, TooltipCloseCondition close_cond)
{
	if (_px_pl_tip != nullptr) { *_px_pl_tip = blueprint.name; return; } // The picture would take the place of the label at the mouse.
''')
sub("src/error_gui.cpp", '''void ShowErrorMessage(EncodedString &&summary_msg, EncodedString &&detailed_msg, WarningLevel wl, int x, int y, EncodedString &&extra_msg, CompanyID company)
{
''', '''void PxPlSay(std::string_view kind, std::string text);
void ShowErrorMessage(EncodedString &&summary_msg, EncodedString &&detailed_msg, WarningLevel wl, int x, int y, EncodedString &&extra_msg, CompanyID company)
{
	PxPlSay("error", summary_msg.GetDecodedString() + (detailed_msg.empty() ? "" : " / " + detailed_msg.GetDecodedString()) + (extra_msg.empty() ? "" : " / " + extra_msg.GetDecodedString()));
''')
sub("src/news_gui.cpp", '''	/* Create new news item node */
	_news.emplace_front(''', '''	extern void PxPlSay(std::string_view kind, std::string text);
	PxPlSay("news", headline.GetDecodedString());
	/* Create new news item node */
	_news.emplace_front(''')
sub("src/network/network_chat_gui.cpp", '''void NetworkAddChatMessage(ExtendedTextColour colour, uint duration, const std::string_view message)
{
''', '''void PxPlSay(std::string_view kind, std::string text);
void NetworkAddChatMessage(ExtendedTextColour colour, uint duration, const std::string_view message)
{
	PxPlSay("chat", std::string(message));
''')
sub("src/console.cpp", '''void IConsolePrint(ExtendedTextColour colour_code, std::string string)
{
''', '''std::string *_px_pl_answer = nullptr;
void IConsolePrint(ExtendedTextColour colour_code, std::string string)
{
	if (_px_pl_answer != nullptr) { *_px_pl_answer += string + "\\n"; return; }
''')
sub("src/window.cpp", '''	NetworkDrawChatMessage();
	/* Redraw mouse cursor in case it was hidden */
''', '''	extern void PxPlPoll();
	PxPlPoll();
	NetworkDrawChatMessage();
	/* Redraw mouse cursor in case it was hidden */
''')
sub("src/console_cmds.cpp", '''static bool ConScrollToTile(std::span<std::string_view> argv)
{
''', '''#include "window_gui.h"
#include "viewport_type.h"
#include "order_base.h"
#include "redrawn_pictures.h"
#include "depot_base.h"
#include "timer/timer_window.h"
#include "zoom_func.h"
#include "gfx_func.h"
#include "error.h"
#include "cargotype.h"
#include "table/control_codes.h"
#include "strings_func.h"
#include "station_map.h"
#include "underground_rail.h"
#include "excavation.h"
#include "excavation_gui.h"
#include "ground_grid.h"
#include "rail.h"
#include "engine_base.h"
#include "engine_func.h"
#include "articulated_vehicles.h"
#include <chrono>
struct PxPlText { int l, t, r, b; std::string s; };
extern std::vector<PxPlText> *_px_pl_texts;
extern std::string *_px_pl_tip, *_px_pl_answer;
static std::vector<std::pair<std::string, std::string>> _px_pl_said;
void PxPlSay(std::string_view kind, std::string text) { if (_px_pl_said.size() < 1000) _px_pl_said.emplace_back(kind, std::move(text)); }

/** A text as JSON. The signs for colours and sizes go, pictures in the text as well, but for the tick in a menu. */
std::string PxPlJson(std::string_view s)
{
	std::string out = "\\"";
	for (char32_t c : Utf8View(s)) {
		if (c == SCC_CHECKMARK) { out += "✓"; continue; }
		if (c >= 0xE000 && c < 0xF900) continue;
		if (c == '\\n') { out += "\\\\n"; continue; }
		if (c < 32) continue;
		if (c == '"' || c == '\\\\') out += '\\\\';
		const auto [bytes, length] = EncodeUtf8(c);
		out.append(bytes, length);
	}
	return out + "\\"";
}

static const char * const _px_pl_classes[] = {''' + ", ".join('"%s"' % n for n in names) + '''};

std::string PxPlKeys();
/** Every widget of a window that can be hit by the pointer, each once. A widget that lies behind another, or in a part that is not shown, is not among them. */
static void PxPlWidgets(Window *w, std::string &out)
{
	std::vector<const NWidgetCore *> seen;
	auto add = [&](NWidgetCore *n) {
		if (n == nullptr || std::ranges::find(seen, n) != seen.end()) return;
		seen.push_back(n);
		std::string tip;
		if (n->GetIndex() >= 0 || n->GetToolTip() != STR_NULL) {
			_px_pl_tip = &tip;
			const auto keys = std::exchange(_tooltip_keys, w->GetWidgetKeys(n->GetIndex()));
			const Point pt{n->pos_x + static_cast<int>(n->current_x) / 2, n->pos_y + static_cast<int>(n->current_y) / 2};
			if ((n->GetIndex() < 0 || w->window_class == WindowClass::DropdownMenu || !w->OnTooltip(pt, n->GetIndex(), TooltipCloseCondition::Hover)) && n->GetToolTip() != STR_NULL) tip = GetString(n->GetToolTip()) + PxPlKeys();
			_tooltip_keys = keys;
			_px_pl_tip = nullptr;
		}
		out += fmt::format("{}{{\\"i\\":{},\\"type\\":{},\\"r\\":[{},{},{},{}],\\"tip\\":{},\\"off\\":{},\\"on\\":{}}}", seen.size() == 1 ? "" : ",", n->GetIndex(), static_cast<uint>(n->type) & 0x7F,
			w->left + n->pos_x, w->top + n->pos_y, w->left + n->pos_x + static_cast<int>(n->current_x) - 1, w->top + n->pos_y + static_cast<int>(n->current_y) - 1, PxPlJson(tip), n->IsDisabled() ? 1 : 0, n->IsLowered() ? 1 : 0);
	};
	/* The tree has containers of many kinds, so ask as the mouse does: what is there? No button is smaller than this grid. */
	if (w->nested_root == nullptr) return;
	for (int y = 2; y < w->height; y += 5) for (int x = 2; x < w->width; x += 5) add(w->nested_root->GetWidgetFromPos(x, y));
	if (w->window_class != WindowClass::DropdownMenu) return;

	/* A row of a menu can hold several small pictures, each with a tooltip of its own. They are told as buttons with a picture (3), without a number. */
	std::vector<std::pair<std::string, Rect>> parts;
	for (int y = 2; y < w->height; y += 5) for (int x = 2; x < w->width; x += 5) {
		const NWidgetCore *n = w->nested_root->GetWidgetFromPos(x, y);
		std::string tip;
		_px_pl_tip = &tip;
		if (n != nullptr && n->GetIndex() >= 0) w->OnTooltip({x, y}, n->GetIndex(), TooltipCloseCondition::Hover);
		_px_pl_tip = nullptr;
		if (tip.empty()) continue;
		auto it = std::ranges::find(parts, tip, &std::pair<std::string, Rect>::first);
		if (it == parts.end()) { parts.emplace_back(tip, Rect{x, y, x, y}); continue; }
		it->second = {std::min(it->second.left, x), std::min(it->second.top, y), std::max(it->second.right, x), std::max(it->second.bottom, y)};
	}
	for (const auto &[tip, r] : parts) out += fmt::format(",{{\\"i\\":-1,\\"type\\":3,\\"r\\":[{},{},{},{}],\\"tip\\":{},\\"off\\":0,\\"on\\":0}}", w->left + r.left, w->top + r.top, w->left + r.right, w->top + r.bottom, PxPlJson(tip));
}

static bool ConPxPlUi(std::span<std::string_view>)
{
	std::vector<PxPlText> texts;
	_px_pl_texts = &texts;
	MarkWholeScreenDirty();
	DrawDirtyBlocks();
	extern void ViewportDoDrawProcessAllPending();
	ViewportDoDrawProcessAllPending();
	_px_pl_texts = nullptr;
	std::string out = fmt::format("{{\\"mode\\":{},\\"mouse\\":[{},{}],\\"windows\\":[", to_underlying(_game_mode), _cursor.pos.x, _cursor.pos.y);
	std::map<const Window *, std::string> by;
	for (const PxPlText &t : texts) {
		const Window *w = FindWindowFromPt((t.l + t.r) / 2, (t.t + t.b) / 2);
		if (w == nullptr) continue;
		std::string &list = by[w];
		list += fmt::format("{}[{},{},{},{},{}]", list.empty() ? "" : ",", t.l, t.t, t.r, t.b, PxPlJson(t.s));
	}
	bool first = true;
	for (Window *w : Window::IterateFromFront()) {
		const uint cls = to_underlying(w->window_class);
		out += fmt::format("{}{{\\"class\\":\\"{}\\",\\"number\\":{},\\"r\\":[{},{},{},{}],\\"focus\\":{},\\"widgets\\":[", first ? "" : ",", cls < std::size(_px_pl_classes) ? _px_pl_classes[cls] : "?", static_cast<int>(w->window_number), w->left, w->top, w->left + w->width - 1, w->top + w->height - 1, w == _focused_window ? 1 : 0);
		first = false;
		if (w->window_class != WindowClass::MainWindow || _game_mode == GameMode::Menu) PxPlWidgets(w, out);
		out += "],\\"texts\\":[" + by[w] + "]}";
	}
	IConsolePrint(CC_DEFAULT, "{}", out + "]}");
	return true;
}

static int PxPlNumber(std::span<std::string_view> argv, size_t i, int otherwise) { return i < argv.size() ? ParseInteger<int>(argv[i]).value_or(otherwise) : otherwise; }

static bool ConPxPlTileAt(std::span<std::string_view> argv)
{
	const Window *w = GetMainWindow();
	const uint tx = PxPlNumber(argv, 1, 0), ty = PxPlNumber(argv, 2, 0);
	if (w == nullptr || w->viewport == nullptr || tx >= Map::MaxX() || ty >= Map::MaxY()) { IConsolePrint(CC_DEFAULT, "{{\\"error\\":\\"no such tile\\"}}"); return true; }
	const Viewport *vp = w->viewport;
	const int wx = tx * TILE_SIZE + PxPlNumber(argv, 3, 8), wy = ty * TILE_SIZE + PxPlNumber(argv, 4, 8);
	const Point p = RemapCoords(wx, wy, GetSlopePixelZ(wx, wy));
	const int sx = UnScaleByZoom(p.x - vp->virtual_left, vp->zoom) + vp->left;
	int sy = UnScaleByZoom(p.y - vp->virtual_top, vp->zoom) + vp->top;
	/* In the view below ground a hill is cut off, so the place that a player sees lies lower on the screen, or higher in a pit. */
	for (int dz = 0; dz <= 80; dz = dz > 0 ? -dz : 2 - dz) {
		const int y = UnScaleByZoom(p.y + dz * static_cast<int>(ZOOM_BASE) - vp->virtual_top, vp->zoom) + vp->top;
		const Point hit = TranslateXYToTileCoord(vp, sx, y);
		if (hit.x >= 0 && hit.x / static_cast<int>(TILE_SIZE) == static_cast<int>(tx) && hit.y / static_cast<int>(TILE_SIZE) == static_cast<int>(ty) && (dz == 0 || (std::abs(hit.x - wx) < 3 && std::abs(hit.y - wy) < 3))) { sy = y; break; }
	}
	const bool in = IsInsideBS(sx, vp->left, vp->width) && IsInsideBS(sy, vp->top, vp->height);
	const Window *over = in ? FindWindowFromPt(sx, sy) : nullptr;
	const Point back = in ? TranslateXYToTileCoord(vp, sx, sy) : Point{-1, -1};
	IConsolePrint(CC_DEFAULT, "{{\\"x\\":{},\\"y\\":{},\\"in\\":{},\\"over\\":\\"{}\\",\\"hits\\":[{},{}],\\"height\\":{},\\"zoom\\":{},\\"view\\":[{},{},{},{}]}}", sx, sy, in ? 1 : 0, over == nullptr || over == w ? "" : _px_pl_classes[std::min<size_t>(to_underlying(over->window_class), std::size(_px_pl_classes) - 1)],
		back.x < 0 ? -1 : back.x / static_cast<int>(TILE_SIZE), back.y < 0 ? -1 : back.y / static_cast<int>(TILE_SIZE), TileHeight(TileXY(tx, ty)), to_underlying(vp->zoom), vp->left, vp->top, vp->left + vp->width - 1, vp->top + vp->height - 1);
	return true;
}

static bool ConPxPlPit(std::span<std::string_view>)
{
	const Viewport &vp = *GetMainWindow()->viewport;
	const ExcavationArea &e = _excavation_plan.shown ? _excavation_plan.area : _excavation;
	std::string handles;
	if (HasExcavation() && _excavation.opened) {
		for (const ExcavationHandlePicture &handle : GetExcavationHandles()) {
			fmt::format_to(std::back_inserter(handles), "{}[{},{}]", handles.empty() ? "" : ",", UnScaleByZoom(handle.foot.x - vp.virtual_left, vp.zoom) + vp.left, UnScaleByZoom(handle.foot.y - vp.virtual_top, vp.zoom) + vp.top);
		}
	}
	IConsolePrint(CC_DEFAULT, "{{\\"below\\":{},\\"level\\":{},\\"area\\":[{},{},{},{}],\\"dragged\\":{},\\"zoom\\":{},\\"handles\\":[{}]}}", _underground_rail_view ? 1 : 0, _rail_slice_level, e.left, e.top, e.right, e.bottom, _excavation_plan.shown ? 1 : 0, to_underlying(vp.zoom), handles);
	return true;
}

static bool ConPxPlTileUnder(std::span<std::string_view> argv)
{
	const Window *w = GetMainWindow();
	const Point p = w == nullptr || w->viewport == nullptr ? Point{-1, -1} : TranslateXYToTileCoord(w->viewport, PxPlNumber(argv, 1, 0), PxPlNumber(argv, 2, 0));
	IConsolePrint(CC_DEFAULT, "[{},{}]", p.x < 0 ? -1 : p.x / static_cast<int>(TILE_SIZE), p.y < 0 ? -1 : p.y / static_cast<int>(TILE_SIZE));
	return true;
}

static bool ConPxPlBelow(std::span<std::string_view> argv)
{
	static constexpr const char *names[] = {"X", "Y", "upper", "lower", "left", "right"};
	const TileIndex t = TileXY(PxPlNumber(argv, 1, 0), PxPlNumber(argv, 2, 0));
	std::string out = "{";
	for (const auto &[key, rail] : _buried_tracks) {
		if (key.second != t) continue;
		std::string pieces;
		for (uint i = 0; i < 6; i++) if (HasBit(rail.bits, i)) pieces += (pieces.empty() ? "" : " ") + std::string(names[i]);
		out += fmt::format("{}\\"{}\\":{{\\"pieces\\":\\"{}\\",\\"kind\\":{},\\"station\\":{}}}", out.size() == 1 ? "" : ",", key.first, pieces, to_underlying(GetRailTypeByLabel(UnflattenNewGRFLabel<RailTypeLabel>(rail.label))), rail.facility == UINT16_MAX ? -1 : rail.facility);
	}
	IConsolePrint(CC_DEFAULT, "{}", out + "}");
	return true;
}

static bool ConPxPlNews(std::span<std::string_view>)
{
	std::string out = "[";
	for (const auto &[kind, text] : _px_pl_said) out += fmt::format("{}[\\"{}\\",{}]", out.size() == 1 ? "" : ",", kind, PxPlJson(text));
	_px_pl_said.clear();
	IConsolePrint(CC_DEFAULT, "{}", out + "]");
	return true;
}

static bool ConPxPlState(std::span<std::string_view>)
{
	const Company *c = Company::GetIfValid(_local_company);
	const CalTime::YearMonthDay ymd = CalTime::ConvertDateToYMD(CalTime::CurDate());
	std::string out = fmt::format("{{\\"mode\\":{},\\"network\\":{},\\"server\\":{},\\"paused\\":{},\\"date\\":\\"{:04}-{:02}-{:02}\\",\\"tick\\":{},\\"map\\":[{},{}],\\"company\\":{},\\"name\\":{},\\"money\\":{},\\"loan\\":{},\\"income\\":{},\\"vehicles\\":[",
		to_underlying(_game_mode), _networking ? 1 : 0, _network_server ? 1 : 0, _pause_mode.None() ? 0 : 1, ymd.year.base(), ymd.month + 1, ymd.day, _scaled_tick_counter, Map::SizeX(), Map::SizeY(),
		c == nullptr ? -1 : static_cast<int>(_local_company.base()), c == nullptr ? "\\"\\"" : PxPlJson(GetString(STR_COMPANY_NAME, c->index)), c == nullptr ? 0 : static_cast<int64_t>(c->money), c == nullptr ? 0 : static_cast<int64_t>(c->current_loan), c == nullptr ? 0 : [&]() { int64_t sum = static_cast<int64_t>(c->cur_economy.income); for (const auto &q : c->old_economy) sum += static_cast<int64_t>(q.income); return sum; }());      // of all quarters that are remembered
	static constexpr const char *kinds[] = {"train", "road", "ship", "aircraft"};
	bool first = true;
	for (const Vehicle *v : Vehicle::Iterate()) {
		if (v->owner != _local_company || !v->IsPrimaryVehicle() || to_underlying(v->type) > 3 || (v->type == VehicleType::Train && Train::From(v)->IsVirtual())) continue;
		out += fmt::format("{}{{\\"id\\":{},\\"kind\\":\\"{}\\",\\"number\\":{},\\"name\\":{},\\"tile\\":[{},{}],\\"speed\\":{},\\"stopped\\":{},\\"crashed\\":{},\\"depot\\":{},\\"at\\":{},\\"last\\":{},\\"heading\\":{},\\"profit\\":{},\\"parts\\":{},\\"way\\":{},\\"orders\\":[", first ? "" : ",", v->index.base(), kinds[to_underlying(v->type)], v->unitnumber, PxPlJson(GetString(STR_VEHICLE_NAME, v->index)),
			TileX(v->tile), TileY(v->tile), v->GetDisplaySpeed(), v->vehstatus.Test(VehState::Stopped) ? 1 : 0, v->vehstatus.Test(VehState::Crashed) ? 1 : 0, v->IsInDepot() ? 1 : 0,
			v->current_order.IsType(OT_LOADING) && Station::IsValidID(v->last_station_visited) ? PxPlJson(GetString(STR_STATION_NAME, v->last_station_visited)) : "\\"\\"", Station::IsValidID(v->last_station_visited) ? PxPlJson(GetString(STR_STATION_NAME, v->last_station_visited)) : "\\"\\"",
			PxPlJson(v->current_order.IsType(OT_GOTO_DEPOT) ? "depot" : v->current_order.IsType(OT_GOTO_STATION) && Station::IsValidID(v->current_order.GetDestination().ToStationID()) ? GetString(STR_STATION_NAME, v->current_order.GetDestination().ToStationID()) : std::string{}),
			static_cast<int64_t>(v->GetDisplayProfitThisYear()), [&]() { uint n = 0; for (const Vehicle *u = v; u != nullptr; u = u->Next()) n++; return n; }(), v->type == VehicleType::Train && Train::From(v)->flags.Test(VehicleRailFlag::Stuck) ? "\\"waiting for free track\\"" : "\\"\\"");
		first = false;
		bool f = true;
		if (v->orders != nullptr) for (const Order *o : v->Orders()) {
			std::string what = fmt::format("order of type {}", static_cast<uint>(o->GetType()));
			if (o->IsType(OT_GOTO_STATION) && Station::IsValidID(o->GetDestination().ToStationID())) what = GetString(STR_STATION_NAME, o->GetDestination().ToStationID());
			if (o->IsType(OT_GOTO_DEPOT)) what = "depot";
			if (o->IsType(OT_IMPLICIT)) what = "implicit";
			out += (f ? "" : ",") + PxPlJson(what); f = false;
		}
		out += "],\\"cargo\\":{";
		std::map<uint, std::pair<uint, uint>> cargo;
		for (const Vehicle *u = v; u != nullptr; u = u->Next()) if (u->cargo_cap > 0) { auto &n = cargo[to_underlying(u->cargo_type)]; n.first += u->cargo.StoredCount(); n.second += u->cargo_cap; }
		f = true;
		for (const auto &[k, n] : cargo) { out += fmt::format("{}{}:[{},{}]", f ? "" : ",", PxPlJson(GetString(CargoSpec::Get(static_cast<CargoType>(k))->name)), n.first, n.second); f = false; }
		out += "}}";
	}
	uint joined = 0;
	for (const Depot *d : Depot::Iterate()) {
		if (d->IsBuried() || !IsRoadDepotTile(d->xy) || !IsTileOwner(d->xy, _local_company)) continue;
		const DiagDirection door = GetRoadDepotDirection(d->xy);
		const TileIndex before = TileAddByDiagDir(d->xy, door);
		if (IsValidTile(before) && GetAnyRoadBits(before, HasTileRoadType(d->xy, RoadTramType::Road) ? RoadTramType::Road : RoadTramType::Tram).All(DiagDirToRoadBits(ReverseDiagDir(door)))) joined++;
	}
	out += fmt::format("],\\"joined\\":{},\\"faces\\":{{", joined);
	first = true;
	for (const Company *other : Company::Iterate()) { out += fmt::format("{}\\"{}\\":{}", first ? "" : ",", other->index.base(), PxPlJson(other->face.painted)); first = false; }
	const SpriteID tree = _settings_game.game_creation.landscape == LandscapeType::Tropic ? 0x71D : _settings_game.game_creation.landscape == LandscapeType::Arctic ? 0x6B4 : 0x652;
	out += fmt::format("}},\\"trees\\":\\"{}\\",\\"grid\\":{}", GetTreePicture(tree) == tree ? "old" : "new", IsGridShown() ? 1 : 0);
	out += ",\\"stations\\":[";
	first = true;
	for (const Station *st : Station::Iterate()) {
		if (st->owner != _local_company || !st->IsInUse()) continue; // The sign of one that was removed stays for a while.
		/* How many squares of railway platform it has above and below the ground. */
		uint above = 0, below = 0;
		for (TileIndex t : st->train_station) above += st->TileBelongsToRailStation(t);
		for (const auto &[key, rail] : _buried_tracks) below += rail.facility == st->index.base();
		out += fmt::format("{}{{\\"id\\":{},\\"name\\":{},\\"tile\\":[{},{}],\\"above\\":{},\\"below\\":{},\\"waiting\\":{{", first ? "" : ",", st->index.base(), PxPlJson(GetString(STR_STATION_NAME, st->index)), TileX(st->xy), TileY(st->xy), above, below);
		first = false;
		bool f = true;
		for (const CargoSpec *cs : CargoSpec::Iterate()) if (const uint n = st->goods[cs->Index()].CargoTotalCount(); n > 0) { out += fmt::format("{}{}:{}", f ? "" : ",", PxPlJson(GetString(cs->name)), n); f = false; }
		out += "}}";
	}
	out += "],\\"towns\\":[";
	first = true;
	for (const Town *t : Town::Iterate()) { out += fmt::format("{}[{},{},{},{}]", first ? "" : ",", PxPlJson(GetString(STR_TOWN_NAME, t->index)), TileX(t->xy), TileY(t->xy), t->cache.population); first = false; }
	IConsolePrint(CC_DEFAULT, "{}", out + "]}");
	return true;
}

static bool ConPxPlLand(std::span<std::string_view> argv)
{
	for (int y = PxPlNumber(argv, 2, 1); y <= PxPlNumber(argv, 4, Map::MaxY() - 1); y++) {
		std::string row = fmt::format("{:4} ", y);
		for (int x = PxPlNumber(argv, 1, 1); x <= PxPlNumber(argv, 3, Map::MaxX() - 1); x++) {
			const TileIndex t = TileXY(x, y);
			switch (GetTileType(t)) {
				case TileType::Clear: row += GetTileSlope(t) == SLOPE_FLAT ? '.' : '/'; break;
				case TileType::Trees: row += 't'; break;
				case TileType::Water: row += '~'; break;
				case TileType::House: row += 'H'; break;
				case TileType::Road: row += '+'; break;
				case TileType::Railway: row += '='; break;
				case TileType::Station: row += 'S'; break;
				case TileType::Industry: row += 'I'; break;
				case TileType::Object: row += 'o'; break;
				case TileType::TunnelBridge: row += 'B'; break;
				default: row += ' '; break;
			}
		}
		IConsolePrint(CC_DEFAULT, "{}", row);
	}
	return true;
}

static bool ConPxPlWagons(std::span<std::string_view> argv)
{
	std::string out;
	if (argv.size() < 2) {
		extern void PxPlWagons(std::string &out);
		PxPlWagons(out);
	} else {
		for (const Engine *e : Engine::IterateType(VehicleType::Train)) {
			if (e->VehInfo<RailVehicleInfo>().railveh_type != RailVehicleType::Wagon || !IsEngineBuildable(e->index, VehicleType::Train, _local_company)) continue;
			const std::string name = GetString(STR_ENGINE_NAME, e->index);
			const uint parts = 1 + CountArticulatedParts(e->index);
			if (argv[1].empty() ? parts > 1 : name.find(argv[1]) != std::string::npos) out += fmt::format("{}[{},{}]", out.empty() ? "[" : ",", PxPlJson(name), parts);
		}
		out += out.empty() ? "[]" : "]";
	}
	IConsolePrint(CC_DEFAULT, "{}", out);
	return true;
}

static bool ConPxPlPace(std::span<std::string_view> argv)
{
	extern uint16_t _game_speed;
	_game_speed = static_cast<uint16_t>(std::clamp(PxPlNumber(argv, 1, 1), 1, 100) * 100);
	return true;
}

/** Is there a question? The file is taken away before it is answered. */
void PxPlPoll()
{
	static auto next = std::chrono::steady_clock::now();
	if (const auto now = std::chrono::steady_clock::now(); now < next) return; else next = now + std::chrono::milliseconds(50);
	FILE *f = fopen("play.in", "rb");
	if (f == nullptr) return;
	std::string all; char buffer[4096];
	for (size_t n; (n = fread(buffer, 1, sizeof(buffer), f)) > 0;) all.append(buffer, n);
	fclose(f); remove("play.in");
	std::string answer;
	bool number = true;
	for (size_t at = 0; at < all.size();) {
		const size_t end = std::min(all.find('\\n', at), all.size());
		const std::string line = all.substr(at, end - at);
		at = end + 1;
		if (number) { answer = line + "\\n"; number = false; continue; }
		_px_pl_answer = &answer;
		IConsoleCmdExec(line);
		_px_pl_answer = nullptr;
	}
	f = fopen("play.new", "wb");
	if (f == nullptr) return;
	fwrite(answer.data(), 1, answer.size(), f); fclose(f); rename("play.new", "play.out");
}

static bool ConScrollToTile(std::span<std::string_view> argv)
{
''')
sub("src/console_cmds.cpp", '''	IConsole::CmdRegister("screenshot",              ConScreenShot);
''', '''	IConsole::CmdRegister("screenshot",              ConScreenShot);
	IConsole::CmdRegister("ui",                      ConPxPlUi);
	IConsole::CmdRegister("tileat",                  ConPxPlTileAt);
	IConsole::CmdRegister("tileunder",               ConPxPlTileUnder);
	IConsole::CmdRegister("pit",                     ConPxPlPit);
	IConsole::CmdRegister("below",                   ConPxPlBelow);
	IConsole::CmdRegister("news",                    ConPxPlNews);
	IConsole::CmdRegister("state",                   ConPxPlState);
	IConsole::CmdRegister("land",                    ConPxPlLand);
	IConsole::CmdRegister("pace",                    ConPxPlPace);
	IConsole::CmdRegister("wagons",                  ConPxPlWagons);
''')
sub("src/depot_gui.cpp", '''/**
 * Opens a depot window
 * @param tile The tile where the depot/hangar is located
''', '''std::string PxPlJson(std::string_view s);
/** For play.py: the trains in the open windows of depots, as they are drawn there. */
void PxPlWagons(std::string &out)
{
	out += "[";
	bool first_row = true;
	for (Window *w : Window::IterateFromFront()) {
		DepotWindow *d = dynamic_cast<DepotWindow *>(w);
		if (d == nullptr || d->type != VehicleType::Train) continue;
		const NWidgetCore *m = w->GetWidget<NWidgetCore>(WID_D_MATRIX);
		for (int y = m->pos_y + static_cast<int>(w->resize.step_height) / 2; y < m->pos_y + static_cast<int>(m->current_y); y += w->resize.step_height) {
			struct Unit { const Train *base; int left, right; };
			std::vector<Unit> units;
			uint number = 0;
			for (int x = m->pos_x + 1; x < m->pos_x + static_cast<int>(m->current_x); x++) {
				const auto got = d->GetVehicleFromDepotWndPt(x, y);
				if (got.vehicle != nullptr) number = got.vehicle->Primary()->unitnumber;
				if (got.action != DepotWindow::DepotGUIAction::DragVehicle || got.wagon == nullptr) continue;
				const Train *base = Train::From(got.wagon)->GetUnitChainFront();
				if (units.empty() || units.back().base != base) units.push_back({base, x, x});
				units.back().right = x;
			}
			out += fmt::format("{}{{\\"window\\":{},\\"y\\":{},\\"right\\":{},\\"train\\":{},\\"wagons\\":[", first_row ? "" : ",", static_cast<int>(w->window_number), w->top + y, w->left + m->pos_x + static_cast<int>(m->current_x) - 1, number);
			first_row = false;
			for (size_t i = 0; i < units.size(); i++) {
				const auto &[base, left, right] = units[i];
				const Train *last = base->GetUnitChainLast();
				std::string parts;
				const Vehicle *main = base;
				for (const Train *t = base; t != nullptr; t = t == last ? nullptr : t->Next()) { parts += fmt::format("{}{}", parts.empty() ? "" : ",", t->index.base()); if (!t->IsArticulatedPart()) main = t; }
				out += fmt::format("{}{{\\"id\\":{},\\"l\\":{},\\"r\\":{},\\"name\\":{},\\"parts\\":[{}]}}", i == 0 ? "" : ",", main->index.base(), w->left + left, w->left + right, PxPlJson(GetString(STR_ENGINE_NAME, main->engine_type)), parts);
			}
			out += "]}";
		}
	}
	out += "]";
}

/**
 * Opens a depot window
 * @param tile The tile where the depot/hangar is located
''')
print("undone" if undo else "done")

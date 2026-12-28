#!/usr/bin/env python3
"""For pictures and measurements only, never in a program that is handed out. Usage: <this> <source folder> [undo]
Console commands:
  moods [<n>]              the towns around the middle of the map view get the five ratings in turn, from appalling to outstanding, beginning with the n-th
  mood <town> <0..4> [1]   one town gets one of them, and with the 1 the view goes there
  signs <0|1|2>            the names on the map are normal, see-through or invisible
  oldnames <0|1>           1: the names of towns are drawn as with the traditional letters, so without their own colours, to compare
  crowd <n>                puts the names of the first n towns in rows over the map view, until the next change of a town
  namestime <n>            draws the whole screen n times and writes to the log how long the processor worked on all names on the map for each: "NAMES ..."
  stuck <train>            a train waits for a free path, as far as its window knows
  closing <industry>       an industry has announced that it will close
"""
import sys
undo = "undo" in sys.argv; root = sys.argv[1]
def sub(path, a, b):
    p = root + "/" + path; s = open(p, encoding="utf-8").read()
    if undo: a, b = b, a
    assert s.count(a) == 1, (path, s.count(a), a[:70]); open(p, "w", encoding="utf-8").write(s.replace(a, b))
sub("src/viewport.cpp", '''static bool HasTownColours(bool small)
{
''', '''bool _px_old_names = false; std::chrono::nanoseconds _px_names_time{}; uint _px_names_drawn = 0; /* PX_PLAY */
static bool HasTownColours(bool small)
{
	if (_px_old_names) return false;
''')
sub("src/viewport.cpp", '''static void ViewportDrawStrings(ViewportDrawerDynamic *vdd, ZoomLevel zoom, const StringSpriteToDrawVector *sstdv)
{
''', '''static void ViewportDrawStrings(ViewportDrawerDynamic *vdd, ZoomLevel zoom, const StringSpriteToDrawVector *sstdv)
{
	struct Clock { static std::chrono::nanoseconds Now() { timespec t; clock_gettime(CLOCK_THREAD_CPUTIME_ID, &t); return std::chrono::seconds(t.tv_sec) + std::chrono::nanoseconds(t.tv_nsec); } std::chrono::nanoseconds start = Now(); ~Clock() { _px_names_time += Now() - this->start; } } px_clock; // only the time of this thread, so that other programs do not count
	_px_names_drawn += static_cast<uint>(sstdv->size());
''')
sub("src/console_cmds.cpp", '''void IConsoleStdLibRegister()
{
''', '''/* PXSIGNS */
#include "town.h"
#include "transparency.h"
#include "light_look.h"
#include "viewport_kdtree.h"
#include "train.h"
#include "industry.h"
#include <chrono>
extern bool _px_old_names; extern std::chrono::nanoseconds _px_names_time; extern uint _px_names_drawn;
static int PxNumber(std::string_view text) { int n = 0; for (char c : text) n = n * 10 + c - '0'; return n; }
static void PxMood(Town *t, int n)
{
	static const int16_t ratings[] = {-300, 100, 300, 500, 900};
	t->ratings[_local_company] = ratings[n]; t->have_ratings.Set(_local_company); t->UpdateVirtCoord();
}
static bool ConPxMoods(std::span<std::string_view> argv)
{
	int n = argv.size() > 1 ? PxNumber(argv[1]) : 0;
	const Viewport &vp = *GetMainWindow()->viewport;
	const Point pt = TranslateXYToTileCoord(&vp, vp.left + vp.width / 2, vp.top + vp.height / 2);
	const TileIndex middle = TileVirtXY(pt.x, pt.y);
	std::vector<Town *> towns; for (Town *t : Town::Iterate()) towns.push_back(t);
	std::sort(towns.begin(), towns.end(), [&](const Town *a, const Town *b) { return DistanceManhattan(a->xy, middle) < DistanceManhattan(b->xy, middle); });
	for (Town *t : towns) PxMood(t, n++ % 5);
	MarkWholeScreenDirty(); return true;
}
static bool ConPxMood(std::span<std::string_view> argv)
{
	if (argv.size() < 3) return false;
	Town *t = Town::GetIfValid(PxNumber(argv[1])); if (t != nullptr) { PxMood(t, PxNumber(argv[2]) % 5); if (argv.size() > 3) ScrollMainWindowToTile(t->xy, true); }
	MarkWholeScreenDirty(); return true;
}
static bool ConPxSigns(std::span<std::string_view> argv)
{
	if (argv.size() < 2) return false;
	const int n = PxNumber(argv[1]);
	_transparency_opt.Set(TransparencyOption::Signs, n != 0); _invisibility_opt.Set(TransparencyOption::Signs, n == 2);
	MarkWholeScreenDirty(); return true;
}
static bool ConPxCrowd(std::span<std::string_view> argv)
{
	if (argv.size() < 2) return false;
	const Viewport &vp = *GetMainWindow()->viewport;
	const int n = PxNumber(argv[1]), columns = 9, rows = std::max(1, (n + columns - 1) / columns);
	int i = 0;
	for (Town *t : Town::Iterate()) {
		if (i == n) break;
		t->cache.sign.center = vp.virtual_left + vp.virtual_width * (2 * (i % columns) + 1) / (2 * columns);
		t->cache.sign.top = vp.virtual_top + vp.virtual_height * (i / columns + 1) / (rows + 1);
		i++;
	}
	RebuildViewportKdtree(); IConsolePrint(CC_INFO, "{} names", i);
	MarkWholeScreenDirty(); return true;
}
static bool ConPxStuck(std::span<std::string_view> argv)
{
	if (argv.size() < 2) return false;
	for (Train *t : Train::IterateFrontOnly()) if (t->unitnumber == PxNumber(argv[1])) t->flags.Set(VehicleRailFlag::Stuck);
	MarkWholeScreenDirty(); return true;
}
static bool ConPxClosing(std::span<std::string_view> argv)
{
	if (argv.size() < 2) return false;
	Industry *i = Industry::GetIfValid(PxNumber(argv[1])); if (i != nullptr) i->prod_level = PRODLEVEL_CLOSURE;
	MarkWholeScreenDirty(); return true;
}
static bool ConPxOldNames(std::span<std::string_view> argv)
{
	if (argv.size() < 2) return false;
	_px_old_names = PxNumber(argv[1]) != 0; MarkWholeScreenDirty(); return true;
}
static int _px_rounds = -1, _px_all_rounds = 0;
static const IntervalTimer<TimerWindow> _px_names_timer(TimeType::Milliseconds{60}, [](auto) {
	if (_px_rounds < 0) return;
	if (_px_rounds == _px_all_rounds - 2) { Debug(misc, 0, "NAMES first time {} us, {} names", std::chrono::duration_cast<std::chrono::microseconds>(_px_names_time).count(), _px_names_drawn); }
	if (_px_rounds == _px_all_rounds || _px_rounds == _px_all_rounds - 2) { _px_names_time = {}; _px_names_drawn = 0; }
	if (_px_rounds == 0) Debug(misc, 0, "NAMES each time {} us, {} names", std::chrono::duration_cast<std::chrono::microseconds>(_px_names_time).count() / (_px_all_rounds - 2), _px_names_drawn / (_px_all_rounds - 2));
	else if (_px_rounds != _px_all_rounds - 1) MarkWholeScreenDirty();
	_px_rounds--;
});
static bool ConPxNamesTime(std::span<std::string_view> argv)
{
	if (argv.size() < 2) return false;
	_px_rounds = _px_all_rounds = std::max(4, PxNumber(argv[1])); return true;
}

void IConsoleStdLibRegister()
{
	IConsole::CmdRegister("moods", ConPxMoods);
	IConsole::CmdRegister("mood", ConPxMood);
	IConsole::CmdRegister("signs", ConPxSigns);
	IConsole::CmdRegister("crowd", ConPxCrowd);
	IConsole::CmdRegister("stuck", ConPxStuck);
	IConsole::CmdRegister("closing", ConPxClosing);
	IConsole::CmdRegister("oldnames", ConPxOldNames);
	IConsole::CmdRegister("namestime", ConPxNamesTime);
''')
print("undone" if undo else "done")

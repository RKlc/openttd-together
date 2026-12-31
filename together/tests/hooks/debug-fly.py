#!/usr/bin/env python3
"""For tests only, never in a program that is handed out. Usage: <this> <source folder> [undo]

PX_FLY=1 for a program without a screen (-v null:until_exit): its view flies over the map all the time. It goes to every place where an order has just changed
something, and to others by chance, near and far, above the ground and below it. Everything is drawn as on a screen; only the last step, the pixels, is left
out. A dedicated server never draws, so a fault that only shows while something is drawn is found by nobody else in a game of robots: tests/README.md, net.py
with --linux <program with this hook>. In the log, every 500 flights: "FLOWN".
PX_FLY=proof does the same, but on the first bare square after 100 flights it puts the mark of a bridge that is not there. The program must end there at once;
if it does not, the view draws nothing, and a run without a fault says nothing.
"""
import sys
undo = "undo" in sys.argv; root = sys.argv[1]
def sub(path, a, b):
    p = root + "/" + path; s = open(p, encoding="utf-8").read()
    if undo: a, b = b, a
    assert s.count(a) == 1, (path, s.count(a), a[:70]); open(p, "w", encoding="utf-8").write(s.replace(a, b))
sub("src/video/null_v.cpp", '''		while (!_exit_game) {
			::GameLoop();
''', '''		extern void TestFly();
		while (!_exit_game) {
			::GameLoop();
			TestFly();
''')
sub("src/main_gui.cpp", '''/**
 * Zooms a viewport in a window in or out.
''', '''#include "bridge_map.h"
#include <thread>
static uint TestFlyDice(uint n)
{
	static uint32_t seed = 4711; // Of its own: the game's random numbers stay as they would be.
	seed = seed * 1664525 + 1013904223;
	return (seed >> 8) % n;
}

void TestFly()
{
	static const bool on = std::getenv("PX_FLY") != nullptr;
	if (!on || _game_mode != GameMode::Normal || HasModalProgress()) return;
	Window *w = GetMainWindow();
	if (w == nullptr || w->viewport == nullptr) return;

	/* A picture costs more than a step of the game. The guest must keep up with its server, so it looks for at most a third of its time. */
	using Clock = std::chrono::steady_clock;
	static Clock::time_point began, ended;
	if (Clock::now() < ended + 2 * (ended - began)) return;

	static std::map<uint, TileIndex> last;
	static uint flights = 0, again = 0;
	static TileIndex place = INVALID_TILE;
	bool news = false;
	for (const Company *c : Company::Iterate()) {
		TileIndex &known = last[c->index.base()];
		if (known == c->last_build_coordinate || !IsValidTile(c->last_build_coordinate)) continue;
		known = place = c->last_build_coordinate;
		news = true;
	}
	if (news) {
		again = 2; // Once more from another distance.
	} else if (again > 0 && IsValidTile(place)) {
		again--;
	} else {
		if (TestFlyDice(3) != 0) return;
		place = TileXY(1 + TestFlyDice(Map::SizeX() - 2), 1 + TestFlyDice(Map::SizeY() - 2));
	}
	SetUndergroundRailView(TestFlyDice(4) == 0, static_cast<int>(GetTileZ(place)) - 1 + static_cast<int>(TestFlyDice(3)));
	for (uint i = TestFlyDice(4); i > 0; i--) DoZoomInOutWindow(TestFlyDice(2) == 0 ? ZOOM_IN : ZOOM_OUT, w);
	ScrollMainWindowToTile(place, true);
	static const bool proof = std::string_view{std::getenv("PX_FLY")} == "proof";
	if (proof && flights >= 100 && news && IsTileType(place, TileType::Clear)) SetBridgeMiddle(place, Axis::X);
	began = Clock::now();
	for (int i = 0; i < 2; i++) { // The view takes its new place with the first picture and shows it with the second one. Within one millisecond nothing is drawn.
		MarkWholeScreenDirty();
		std::this_thread::sleep_for(std::chrono::milliseconds(2));
		UpdateWindows();
	}
	ended = Clock::now();
	if (++flights % 500 == 0) Debug(misc, 0, "FLOWN {} times, now to {}x{}, zoom {}", flights, TileX(place), TileY(place), to_underlying(w->viewport->zoom));
}

/**
 * Zooms a viewport in a window in or out.
''')
print("undone" if undo else "done")

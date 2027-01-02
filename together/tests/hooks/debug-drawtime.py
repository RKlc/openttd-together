#!/usr/bin/env python3
"""For tests only, never in a program that is handed out. Usage: <this> <source folder> [undo]

How long a whole picture of the map takes. Console command:
  drawtime <how often>        from the nearest to the farthest distance: draws everything anew so many times, after three pictures that do not count, and says in the log DRAWTIME <distance>: the fastest, the middle one
                              and the slowest, in milliseconds. At the end it says DRAWTIME over
"""
import sys
undo = "undo" in sys.argv; root = sys.argv[1]
def sub(path, a, b):
    p = root + "/" + path; s = open(p, encoding="utf-8").read()
    if undo: a, b = b, a
    assert s.count(a) == 1, (path, s.count(a), a[:70]); open(p, "w", encoding="utf-8").write(s.replace(a, b))

sub("src/console_cmds.cpp", '''static bool ConGamelogPrint(''', '''/* PX_PARTS debug-drawtime */
#include <chrono>
extern void DrawDirtyBlocks();
static bool ConDrawTime(std::span<std::string_view> argv)
{
	const auto times = argv.size() > 1 ? ParseInteger(argv[1]) : std::nullopt;
	if (!times.has_value() || *times == 0) return false;
	for (int zoom = 0; zoom < 9; zoom++) {
		IConsoleCmdExec(fmt::format("zoomto {}", zoom));
		std::vector<double> took;
		for (int i = -3; i < static_cast<int>(*times); i++) {
			MarkWholeScreenDirty();
			const auto start = std::chrono::steady_clock::now();
			DrawDirtyBlocks();
			if (i >= 0) took.push_back(std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - start).count());
		}
		std::ranges::sort(took);
		Debug(misc, 0, "DRAWTIME {}: {:.1f} {:.1f} {:.1f}", zoom, took.front(), took[took.size() / 2], took.back());
	}
	Debug(misc, 0, "DRAWTIME over");
	return true;
}
static bool ConGamelogPrint(''')
sub("src/console_cmds.cpp", '''	IConsole::CmdRegister("gamelog",''', '''	IConsole::CmdRegister("drawtime", ConDrawTime); /*PX_PARTS*/
	IConsole::CmdRegister("gamelog",''')

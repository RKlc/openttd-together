#!/usr/bin/env python3
"""For tests only, never in a program that is handed out. Usage: <this> <source folder> [undo]
The program writes down how long after its start each part of the start was done: "mark <milliseconds> <what>", to the standard error output, or into the file PX_MARKS.
"""
import sys
undo = "undo" in sys.argv; root = sys.argv[1]
def sub(path, a, b, optional=False):
    p = root + "/" + path; s = open(p, encoding="utf-8").read()
    if undo: a, b = b, a
    if optional and s.count(a) == 0: return
    assert s.count(a) == 1, (path, s.count(a), a[:70]); open(p, "w", encoding="utf-8").write(s.replace(a, b))
o = "src/openttd.cpp"
sub(o, '#include "safeguards.h"\n', '''/*PXMARKS*/
#include <chrono>
#include <fstream>
void PxMark(const char *what)
{
	static const auto begin = std::chrono::steady_clock::now();
	static const char *file = std::getenv("PX_MARKS");
	const std::string line = fmt::format("mark {} {}\\n", std::chrono::duration_cast<std::chrono::milliseconds>(std::chrono::steady_clock::now() - begin).count(), what);
	if (file != nullptr) { std::ofstream(file, std::ios::app) << line; } else { fputs(line.c_str(), stderr); }
}
#include "safeguards.h"
''')
def after(line, what): sub(o, line, line + f'\tPxMark("{what}");\n')
def before(line, what): sub(o, line, f'\tPxMark("{what}");\n' + line)
before("	StartSessionLog();\n	_go_on_after_interface_errors = true;\n", "the program has begun")
after("	_go_on_after_interface_errors = true;\n	TarScanner::DoScan(TarScanner::Mode::Baseset);\n", "looked for the files of the program")
after("	LoadFromConfig(true);\n", "options")
after("	FontCache::LoadFontCaches(FONTSIZES_REQUIRED);\n", "languages and letters")
before("	/* Initialize game palette */\n	GfxInitPalettes();\n", "found the base graphics")
after("	DriverFactoryBase::SelectDriver(videodriver, Driver::Type::Video);\n", "the window is open")
after("	VideoDriver::GetInstance()->ClaimMousePointer();\n", "network and first graphics looked at")
before("	if (sounddriver.empty() && !_ini_sounddriver.empty()) sounddriver = _ini_sounddriver;\n", "found sounds and music")
before("	GenerateWorld(GWM_EMPTY, 64, 64); // Make the viewport initialization happy\n", "sound and music play")
after("	GenerateWorld(GWM_EMPTY, 64, 64); // Make the viewport initialization happy\n", "base graphics and an empty world")
after("	LoadIntroGame(false);\n", "windows of the main menu")
before("	VideoDriver::GetInstance()->MainLoop();\n	EndGameRecording();\n", "main loop")
sub("src/loading_screen.cpp", "		VideoDriver::GetInstance()->MakeDirty(0, 0, _screen.width, _screen.height);\n		UnmarkWholeScreenDirty();", '''		{ /*PXMARKS*/ extern void PxMark(const char *what); static uint px_last = UINT_MAX; if (px_last == UINT_MAX || _loading_progress / 100 != px_last / 100) PxMark(px_last == UINT_MAX ? "THE FIRST PICTURE" : fmt::format("picture at {} %", _loading_progress / 10).c_str()); px_last = _loading_progress; }
		VideoDriver::GetInstance()->MakeDirty(0, 0, _screen.width, _screen.height);
		UnmarkWholeScreenDirty();''')
sub("src/loading_screen.cpp", "	_loading_screen = false;\n	SetMouseCursorBusy(false);\n", "	_loading_screen = false;\n	{ /*PXMARKS*/ extern void PxMark(const char *what); PxMark(\"the loading screen ends\"); }\n	SetMouseCursorBusy(false);\n")

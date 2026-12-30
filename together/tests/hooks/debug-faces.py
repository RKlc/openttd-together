#!/usr/bin/env python3
"""For tests and photographs only, never in a program that is handed out. Usage: <this> <source folder> [undo]
Adds the console command  faces <list> <folder>:  puts painted faces together and writes them as <folder>/<name>.ppm, and says how long each took. Every line of the list:
    <name> <code of the face> <width> <height> [<left> <top> <width of the view>] [<colour 0-15>]
A code is what the settings file keeps as player_painted_face. After a line that says  forget  everything is unpacked anew, as when the window has been closed. A name that begins with  quick  is made as while a player moves a size."""
import sys
undo = "undo" in sys.argv; root = sys.argv[1]
def sub(path, a, b):
    p = root + "/" + path; s = open(p, encoding="utf-8").read()
    if undo: a, b = b, a
    assert s.count(a) == 1, (path, s.count(a), a[:70]); open(p, "w", encoding="utf-8").write(s.replace(a, b))
sub("src/painted_face_drawing.cpp", '''/** Let go of everything that only the window for choosing a face needs. */
''', '''const std::vector<Colour> &TestGetFacePixels(const FacePicture &picture)
{
	return _face_pictures[picture].pixels;
}

/** Let go of everything that only the window for choosing a face needs. */
''')
sub("src/console_cmds.cpp", '''static bool ConScrollToTile(std::span<std::string_view> argv)
''', '''#include "painted_face_drawing.h"
#include <chrono>
#include <fstream>
#include <sstream>
extern const std::vector<Colour> &TestGetFacePixels(const FacePicture &picture);
static bool ConPxFaces(std::span<std::string_view> argv)
{
	if (argv.size() < 3) return false;
	std::ifstream list{std::string{argv[1]}};
	double sum = 0;
	int count = 0;
	for (std::string line; std::getline(list, line);) {
		if (line == "forget") { ForgetFacePictures(); continue; }
		std::istringstream words{line};
		std::string name, code;
		FacePicture picture{};
		int colour = 0;
		if (!(words >> name >> code >> picture.width >> picture.height)) continue;
		if (words >> picture.view.left) words >> picture.view.top >> picture.view.width; else picture.view = WHOLE_FACE;
		if (words >> colour) picture.colour = static_cast<Colours>(colour);
		auto face = ParsePaintedFaceCode(code);
		if (!face.has_value()) { Debug(misc, 0, "FACE {} has a wrong code", name); continue; }
		picture.face = *face;
		const auto start = std::chrono::steady_clock::now();
		MakeFacePicture(picture, name.starts_with("quick"));
		const double took = std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - start).count();
		sum += took;
		count++;
		Debug(misc, 0, "FACE {} {}x{}: {:.1f} ms", name, picture.width, picture.height, took);
		std::ofstream out{fmt::format("{}/{}.ppm", argv[2], name), std::ios::binary};
		out << "P6 " << picture.width << " " << picture.height << " 255\\n";
		for (const Colour &c : TestGetFacePixels(picture)) out.put(c.r).put(c.g).put(c.b);
	}
	Debug(misc, 0, "FACES {} in {:.0f} ms", count, sum);
	return true;
}

static bool ConScrollToTile(std::span<std::string_view> argv)
''')
sub("src/console_cmds.cpp", '''	IConsole::CmdRegister("scrollto",                ConScrollToTile);
''', '''	IConsole::CmdRegister("scrollto",                ConScrollToTile);
	IConsole::CmdRegister("faces",                   ConPxFaces);
''')

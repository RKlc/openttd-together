#!/usr/bin/env python3
"""For tests only, never in a program that is handed out. Usage: <this> <source folder> [undo]

Writes into the log how many milliseconds after its start the program does what: lines with START. PX_SLOW_START=<ms> makes it wait so long at every graphics set, as on a slow computer.
"""
import sys
undo = "undo" in sys.argv; root = sys.argv[1]
def sub(path, a, b):
    p = root + "/" + path; s = open(p, encoding="utf-8").read()
    if undo: a, b = b, a
    assert s.count(a) == 1, (path, s.count(a), a[:70]); open(p, "w", encoding="utf-8").write(s.replace(a, b))
SAY = 'extern void SayStart(const char *what); SayStart("%s");\n'
sub("src/openttd.cpp", '''/**
 * Main entry point for this lovely game.
''', '''/** Say how long the program has been running. */
void SayStart(const char *what)
{
	static const auto start = std::chrono::steady_clock::now();
	static const char *slow = std::getenv("PX_SLOW_START");
	if (slow != nullptr && std::string_view(what).starts_with("set ")) std::this_thread::sleep_for(std::chrono::milliseconds(ParseInteger<int>(slow).value_or(0)));
	Debug(misc, 0, "START {:6} ms  {}", std::chrono::duration_cast<std::chrono::milliseconds>(std::chrono::steady_clock::now() - start).count(), what);
}

/**
 * Main entry point for this lovely game.
''')
sub("src/openttd.cpp", '''	SlXvSetStaticCurrentVersions();

	_game_session_stats.start_time''', '''	SlXvSetStaticCurrentVersions();
	''' + SAY % "the program begins" + '''
	_game_session_stats.start_time''')
sub("src/openttd.cpp", '''	DriverFactoryBase::SelectDriver(videodriver, Driver::Type::Video);
''', '''	''' + SAY % "opens its window" + '''	DriverFactoryBase::SelectDriver(videodriver, Driver::Type::Video);
	''' + SAY % "the window is open")
sub("src/openttd.cpp", '''	GenerateWorld(GWM_EMPTY, 64, 64); // Make the viewport initialization happy
	LoadIntroGame(false);
''', '''	''' + SAY % "sounds and music are found" + '''	GenerateWorld(GWM_EMPTY, 64, 64); // Make the viewport initialization happy
	''' + SAY % "an empty world is made, with the base set" + '''	LoadIntroGame(false);
	''' + SAY % "the main menu is made")
sub("src/openttd.cpp", '''		ResetGRFConfig(false);

		TarScanner::DoScan(TarScanner::Mode::Scenario);
''', '''		''' + SAY % "all sets are searched" + '''		ResetGRFConfig(false);

		TarScanner::DoScan(TarScanner::Mode::Scenario);
''')
sub("src/openttd.cpp", '''		/* After the scan we're not used anymore. */
''', '''		''' + SAY % "the settings are read" + '''		/* After the scan we're not used anymore. */
''')
sub("src/openttd.cpp", '''	FixTitleGameZoom();
	_pause_mode = {};
''', '''	''' + SAY % "a world is behind the main menu" + '''	FixTitleGameZoom();
	_pause_mode = {};
''')
sub("src/openttd.cpp", '''	AutoRestoreBackup may_use_newgrfs(_intro_game_may_use_newgrfs, true);
''', '''	''' + SAY % "the city can be used" + '''	AutoRestoreBackup may_use_newgrfs(_intro_game_may_use_newgrfs, true);
''')
sub("src/newgrf_config.cpp", '''	Debug(grf, 1, "Scanning for NewGRFs");
''', '''	''' + SAY % "searches for sets" + '''	Debug(grf, 1, "Scanning for NewGRFs");
''')
sub("src/newgrf_config.cpp", '''	std::string name{grfconfig->GetName()};
	UpdateNewGRFScanStatus''', '''	std::string name{grfconfig->GetName()};
	''' + SAY.replace('"%s"', '("set " + std::to_string(this->num_scanned) + " " + filename.substr(filename.find_last_of("/\\\\") + 1)).c_str()') + '''	UpdateNewGRFScanStatus''')
sub("src/newgrf.cpp", '''		_cur_gps.stage = stage;
		for (const auto &c : _grfconfig) {
''', '''		_cur_gps.stage = stage;
		''' + SAY.replace('"%s"', '("stage " + std::to_string(to_underlying(stage))).c_str()') + '''		for (const auto &c : _grfconfig) {
''')
sub("src/newgrf.cpp", '''	/* We've finished reading files. */
''', '''	''' + SAY % "all stages are done" + '''	/* We've finished reading files. */
''')
sub("src/video/video_driver.cpp", '''		/* Wait till the first successful drawing tick before marking the driver as operational. */
''', '''		static uint painted = 0;
		if (painted++ < 40) { extern void SayStart(const char *what); SayStart("painted"); }
		/* Wait till the first successful drawing tick before marking the driver as operational. */
''')

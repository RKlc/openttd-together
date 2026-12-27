#!/usr/bin/env python3
"""A game alone that is played by nobody, to try the recording of the game (playback.md), never in a program that is handed out. After debug-network.py, for its random orders. Usage: <this> <source folder> [undo]
PX_ALONE=1           in a game alone the random orders of PX_PLAY_ALL=<n> are given between two steps, as a player does; now and then also an undo, a pause, a changed setting, a cheat and another year.
PX_RECORD_AT=<n>     switches the recording on, or off again, at every n-th step of the game, in every kind of game.
PX_RECORD_MAX=<n>    a new recording begins after so many bytes.
At the end of a recording a line COST says how much time went into it."""
import sys
undo = "undo" in sys.argv; root = sys.argv[1]
def sub(path, a, b):
    p = root + "/" + path; s = open(p, encoding="utf-8").read()
    if undo: a, b = b, a
    assert s.count(a) == 1, (path, s.count(a), a[:70]); open(p, "w", encoding="utf-8").write(s.replace(a, b))
sub("src/openttd.cpp", '''	if (IsGamePlaybackActive()) {
		if (!HasModalProgress()) RunGamePlayback();
''', '''	extern void TestPlayAlone(); TestPlayAlone();
	if (IsGamePlaybackActive()) {
		if (!HasModalProgress()) RunGamePlayback();
''')
sub("src/openttd.cpp", '''/**
 * State controlling game loop.
''', '''#include "settings_internal.h"
#include "misc_cmd.h"
void TestPlayAlone()
{
	static const bool alone = std::getenv("PX_ALONE") != nullptr;
	static const int record_at = [] { const char *c = std::getenv("PX_RECORD_AT"); int n = 0; for (; c != nullptr && *c >= '0' && *c <= '9'; c++) n = n * 10 + *c - '0'; return n; }();
	static int steps = 0;
	if (record_at != 0 && _game_mode == GameMode::Normal && !HasModalProgress() && !IsGamePlaybackWorld() && ++steps % record_at == 0) _settings_client.gui.record_game = !_settings_client.gui.record_game;
	if (_networking) return;
	if (!alone || _game_mode != GameMode::Normal || IsGamePlaybackActive() || HasModalProgress()) return;
	extern void TestSendAnyCommand(), PlayRecordedCheat(uint32_t number, int64_t value);
	extern bool TestUndo();
	static uint calls = 0, undone = 0, settings = 0; calls++;
	TestSendAnyCommand();
	if (calls % 331 == 0 && TestUndo()) undone++;
	if (calls % 3001 == 0) Command<Commands::Pause>::Post(PauseMode::Normal, true);
	if (calls % 3001 == 70) Command<Commands::Pause>::Post(PauseMode::Normal, false);
	const auto set = [&](const char *name, int value) { if (SetSettingValue(GetSettingFromName(name)->AsIntSetting(), value)) settings++; };
	if (calls % 5003 == 0) set("difficulty.vehicle_breakdowns", calls / 5003 % 3);
	if (calls % 7001 == 0) set("economy.town_growth_rate", calls / 7001 % 5);
	if (calls % 9001 == 0) set("vehicle.train_slope_steepness", 1 + calls / 9001 % 6);
	const auto cheat = [&](uint32_t number, int64_t value) { PlayRecordedCheat(number, value); RecordGameCheat(number, value); };
	if (calls % 11003 == 0) cheat(2, calls / 11003 % 2);
	if (calls == 30011) cheat(7, CalTime::CurYear().base() + 3);
	if (calls % 20011 == 0) Debug(misc, 0, "ALONE {} steps, {} undone, {} settings", calls, undone, settings);
}

/**
 * State controlling game loop.
''')
sub("src/blueprint_gui.cpp", '''static bool PostBlueprintUndo(const BlueprintUndoRecord record)
{''', '''static bool PostBlueprintUndo(const BlueprintUndoRecord record);
bool TestUndo() { const BlueprintUndoRecord *r = GetBlueprintUndoRecord(); return r != nullptr && PostBlueprintUndo(*r); }
static bool PostBlueprintUndo(const BlueprintUndoRecord record)
{''')

# What the recording costs, measured in the program itself: the time of a whole run differs by more than that from one run to the next.
sub("src/game_recording.cpp", '''/** Write something into the recording. It is''', '''static uint64_t _cost_ns[3], _cost_n[3];
struct TestCost {
	int what; std::chrono::steady_clock::time_point begin = std::chrono::steady_clock::now();
	~TestCost() { _cost_n[what]++; _cost_ns[what] += std::chrono::duration_cast<std::chrono::nanoseconds>(std::chrono::steady_clock::now() - begin).count(); }
};
/** Write something into the recording. It is''')
sub("src/game_recording.cpp", '''	RecordedGameLine line = LineForThisMoment(kind);
''', '''	TestCost cost{0};
	RecordedGameLine line = LineForThisMoment(kind);
''')
sub("src/game_recording.cpp", '''	RecordedGameLine line = LineForThisMoment(RecordedGameLine::Kind::Command);
''', '''	TestCost cost{1};
	RecordedGameLine line = LineForThisMoment(RecordedGameLine::Kind::Command);
''')
sub("src/game_recording.cpp", '''/** Begin a recording with the world as it is now, and keep the one before. */
static void OpenRecording()
{
''', '''/** Begin a recording with the world as it is now, and keep the one before. */
static void OpenRecording()
{
	TestCost cost{2};
''')
sub("src/game_recording.cpp", '''	SessionLog("The recording of the game ends.");
''', '''	SessionLog("The recording of the game ends.");
	Debug(misc, 0, "COST {} steps, {} bytes; checks {} took {} us, commands {} took {} us, beginnings {} took {} us", _recording_step, _recorded_size, _cost_n[0], _cost_ns[0] / 1000, _cost_n[1], _cost_ns[1] / 1000, _cost_n[2], _cost_ns[2] / 1000);
''')
sub("src/game_recording.cpp", '''_recorded_size > MAX_RECORDING_SIZE) {''', '''_recorded_size > TestRecordingMax()) {''')
sub("src/game_recording.cpp", '''/* What the game calls at every step. */
''', '''static size_t TestRecordingMax()
{
	static const size_t max = [] { const char *c = std::getenv("PX_RECORD_MAX"); size_t n = 0; for (; c != nullptr && *c >= '0' && *c <= '9'; c++) n = n * 10 + *c - '0'; return n == 0 ? MAX_RECORDING_SIZE : n; }();
	return max;
}
/* What the game calls at every step. */
''')

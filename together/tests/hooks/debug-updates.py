#!/usr/bin/env python3
"""For tests only, never in a program that is handed out. Usage: <this> <source folder> [undo]

The updater works without a window. PX_UPDATES says what to do, one after the other, with points between, as soon as the program runs and nothing else is under way:
look, update, check, restart, quit, sleep, which waits for a second, hold, which waits as long as there is a file with that name, and free, which removes it. Every change of its state goes into the file PX_UPDATES_OUT, in lines with UPDATES. PX_UPDATES_KEY is the key of the test,
and PX_UPDATES_FAULT the version that ends by itself before it runs. With PX_UPDATES_BLOCKED a new program cannot be started, with PX_UPDATES_SLOW that takes a while, and with PX_UPDATES_LATE the program looks late at what lies there. With PX_UPDATES_DIES a new program ends before it looks at anything.
"""
import sys
undo = "undo" in sys.argv; root = sys.argv[1]
def sub(path, a, b):
    p = root + "/" + path; s = open(p, encoding="utf-8").read()
    if undo: a, b = b, a
    assert s.count(a) == 1, (path, s.count(a), a[:70]); open(p, "w", encoding="utf-8").write(s.replace(a, b))
sub("src/game_updates.cpp", '''	this->HandleText();
	this->HandleReader();
	KeepAwake(this->fetcher != nullptr && this->fetcher->GetState() == GameFilesFetcher::State::Fetching);
	if (this->fetcher == nullptr) return;
''', '''	{
		static const auto say = [](const std::string &text) { if (const char *out = std::getenv("PX_UPDATES_OUT"); out != nullptr) std::ofstream(out, std::ios::app) << "UPDATES " << text << "\\n"; };
		static constexpr std::string_view STEPS[] = {"idle", "looking", "no answer", "up to date", "offer", "too old", "reading", "all right", "fetching", "not writable", "in use", "decided"};
		static constexpr std::string_view STATES[] = {"fetching", "paused", "offline", "no answer", "disk full", "not written", "missing", "finished"};
		static std::string last;
		static std::string plan = std::getenv("PX_UPDATES") == nullptr ? "" : std::getenv("PX_UPDATES");
		static auto next = std::chrono::steady_clock::now();
		static bool named = false;
		if (std::error_code error; this->runs && !std::exchange(named, true)) say(fmt::format("the program is {}", std::filesystem::read_symlink("/proc/self/exe", error).string()));
		std::string now{STEPS[to_underlying(this->step)]};
		if (this->step == Step::Fetching && this->fetcher != nullptr) now += fmt::format(" {}, {} parts, {} bytes", STATES[to_underlying(this->fetcher->GetState())], this->fetcher->GetCount(), this->fetcher->GetTotal());
		if (this->step == Step::Offer) now += fmt::format(" {}, {} bytes to fetch, {} bytes go", this->offer->version.name, this->offer_bytes, this->offer_gone_bytes);
		if (now != last) say(fmt::format("{}: {}", this->own.has_value() ? this->own->version.name : "?", now));
		last = now;
		const bool busy = this->step == Step::Looking || this->step == Step::Reading || (this->step == Step::Fetching && (this->fetcher == nullptr || this->fetcher->GetState() != GameFilesFetcher::State::Missing));
		if (this->runs && !busy && !plan.empty() && std::chrono::steady_clock::now() >= next) {
			const std::string what = plan.substr(0, plan.find('.'));
			plan.erase(0, what.size() + 1);
			say(fmt::format("does: {}", what));
			if (what == "look") this->Look(true);
			if (what == "update") this->BeginUpdate();
			if (what == "check") this->BeginCheck();
			if (what == "restart") say(this->StartAgain() ? "ends and starts again" : "does not start again");
			if (what == "sleep") next = std::chrono::steady_clock::now() + std::chrono::seconds(1);
			if (what == "hold" && std::filesystem::exists("hold")) plan = "hold." + plan;
			if (what == "free") std::filesystem::remove("hold");
			if (what == "quit") _exit_game = true;
			if (what == "check" && this->step == Step::Reading) last.clear();
		}
	}
	this->HandleText();
	this->HandleReader();
	KeepAwake(this->fetcher != nullptr && this->fetcher->GetState() == GameFilesFetcher::State::Fetching);
	if (this->fetcher == nullptr) return;
''')
sub("src/game_updates.cpp", '''	if (!this->is_mixed && GameFilesChange(this->game).Confirm()) SessionLog''', '''	if (const char *fault = std::getenv("PX_UPDATES_FAULT"); fault != nullptr && this->own->version.name == fault) { if (const char *out = std::getenv("PX_UPDATES_OUT"); out != nullptr) { std::ofstream(out, std::ios::app) << "UPDATES version " << fault << " ends by itself\\n"; } _exit(3); }
	if (!this->is_mixed && GameFilesChange(this->game).Confirm()) SessionLog''')
sub("src/game_updates.cpp", '''				if (StartProgram(this->program, arguments, [&change]()''', '''				if (std::getenv("PX_UPDATES_SLOW") != nullptr) std::this_thread::sleep_for(std::chrono::milliseconds(1500));
				if (std::getenv("PX_UPDATES_BLOCKED") == nullptr && StartProgram(this->program, arguments, [&change]()''')
sub("src/game_updates.cpp", '''	const bool by_itself = WasStartedByItself();
	this->program = GetPathOfProgram();
''', '''	const bool by_itself = WasStartedByItself();
	this->program = GetPathOfProgram();
	if (std::getenv("PX_UPDATES_LATE") != nullptr) std::this_thread::sleep_for(std::chrono::milliseconds(700));
	if (std::getenv("PX_UPDATES_DIES") != nullptr && by_itself && GameFilesChange(this->program.parent_path()).GetState() == GameFilesChange::State::Made) _exit(3);
''')
sub("src/game_updates.cpp", '''ReadNewestVersion(came->text, RELEASE_KEYS)''', '''ReadNewestVersion(came->text, []() { std::array<ReleaseKey, 1> keys{}; if (const char *key = std::getenv("PX_UPDATES_KEY"); key != nullptr) ConvertHexToBytes(key, keys[0]); return keys; }())''')

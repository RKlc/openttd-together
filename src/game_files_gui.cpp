/*
 * This file is part of OpenTTD.
 * OpenTTD is free software; you can redistribute it and/or modify it under the terms of the GNU General Public License as published by the Free Software Foundation, version 2.
 * OpenTTD is distributed in the hope that it will be useful, but WITHOUT ANY WARRANTY; without even the implied warranty of MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.
 * See the GNU General Public License for more details. You should have received a copy of the GNU General Public License along with OpenTTD. If not, see <https://www.gnu.org/licenses/old-licenses/gpl-2.0>.
 */

/**
 * @file game_files_gui.cpp The windows for the files of the game: what is fetched at the first start, a new version, the check of all files, and a game that is played with another version.
 *
 * What is done is in game_updates.cpp. These windows only say it, and ask.
 */

#include "stdafx.h"
#include "game_files_gui.h"
#include "console_func.h"
#include "core/string_consumer.hpp"
#include "error.h"
#include "fontcache.h"
#include "game_updates.h"
#include "gfx_func.h"
#include "last_game.h"
#include "light_look.h"
#include "loading_pictures.h"
#include "loading_screen.h"
#include "network/core/network_game_info.h"
#include "network/network.h"
#include "network/network_func.h"
#include "network/network_gamelist.h"
#include "network/network_internal.h"
#include "openttd.h"
#include "palette_func.h"
#include "string_func.h"
#include "strings_func.h"
#include "timer/timer.h"
#include "timer/timer_window.h"
#include "video/video_driver.hpp"
#include "window_func.h"
#include "window_gui.h"
#include "zoom_func.h"

#include "table/sprites.h"
#include "table/strings.h"

#include <map>

#include "safeguards.h"

bool SetClipboardContents(const std::string &contents); ///< Implemented per OS.

using UpdateStep = GameUpdates::Step;
using FetcherState = GameFilesFetcher::State;

static constexpr uint64_t MEGABYTE = 1000 * 1000; ///< As on the page where the game is offered, and as an internet connection is sold.

/** The first version that looks for new ones by itself. */
static constexpr ProgramName FIRST_WITH_UPDATES{{6, 2, 0}, 1};

/**
 * Write an amount as it is written on a web page.
 * @param bytes The amount.
 * @return The text.
 */
static std::string GetAmountText(uint64_t bytes)
{
	if (bytes >= 1000 * MEGABYTE) return GetString(STR_GAME_FILES_GIGABYTES, (bytes + 5 * MEGABYTE) / (10 * MEGABYTE), 2);
	return GetString(STR_GAME_FILES_MEGABYTES, bytes / MEGABYTE);
}

/**
 * Write how much there is to fetch. That is never nothing.
 * @param bytes The amount.
 * @return The text.
 */
static std::string GetFetchText(uint64_t bytes)
{
	return GetAmountText(std::max(bytes, MEGABYTE));
}

/**
 * Say what the update that is offered fetches, what it takes from the disk, and what comes then.
 * @param fetched The text when nothing is taken away. It gets one amount.
 * @param fetched_and_gone The text otherwise. It gets both.
 * @return The text.
 */
static std::string GetOfferText(StringID fetched, StringID fetched_and_gone)
{
	const uint64_t gone = _game_updates.GetOfferGoneBytes();
	if (gone < MEGABYTE) return GetString(fetched, GetFetchText(_game_updates.GetOfferBytes()));
	return GetString(fetched_and_gone, GetFetchText(_game_updates.GetOfferBytes()), GetAmountText(gone));
}

/**
 * Write how far something is.
 * @param done How much is done.
 * @param total How much there is to do.
 * @return The text.
 */
static std::string GetProgressText(uint64_t done, uint64_t total)
{
	return GetString(STR_GAME_FILES_PROGRESS, GetAmountText(done), GetFetchText(total));
}

/**
 * Say how long something still takes. Nobody can know it to the second, so nothing pretends to.
 * @param time The time.
 * @return The text.
 */
static std::string GetTimeText(std::chrono::seconds time)
{
	const uint64_t seconds = time.count();
	if (seconds < 50) return GetString(STR_GAME_FILES_SOON);
	const uint64_t minutes = (seconds + 30) / 60;
	if (minutes < 90) return GetString(STR_GAME_FILES_MINUTES_LEFT, minutes);
	return GetString(STR_GAME_FILES_HOURS_LEFT, (minutes + 30) / 60);
}

/**
 * Say how much room the disk lacks.
 * @param bytes The room.
 * @return The text.
 */
static std::string GetRoomText(uint64_t bytes)
{
	const std::string room = GetAmountText(bytes + MEGABYTE - 1);
	const std::string drive = _game_updates.GetFolder().root_name().string();
	if (drive.size() == 2 && drive[1] == ':') return GetString(STR_GAME_FILES_DRIVE_NEEDS, drive.substr(0, 1), room);
	return GetString(STR_GAME_FILES_DISK_NEEDS, room);
}

/**
 * Say that a server does not answer.
 * @param server The server.
 * @return The text.
 */
static std::string GetSilenceText(PartServer server)
{
	return GetString(server == PartServer::GitHub ? STR_GAME_FILES_NO_GITHUB : STR_GAME_FILES_NO_OPENTTD);
}

/**
 * Say how many files did not come.
 * @param missing How many.
 * @param all How many there are.
 * @return The text.
 */
static std::string GetMissingText(size_t missing, size_t all)
{
	return missing == 1 ? GetString(STR_GAME_FILES_ONE_MISSING, all) : GetString(STR_GAME_FILES_SEVERAL_MISSING, missing, all);
}

/**
 * Write the day on which a version came out.
 * @param date The day as it stands in the list of files, such as 2027-01-14.
 * @return The text, or nothing if that is not a day.
 */
static std::string GetDayText(std::string_view date)
{
	StringConsumer rest{date};
	const auto year = rest.TryReadIntegerBase<uint32_t>(10);
	if (!year.has_value() || !rest.ReadCharIf('-')) return {};
	const auto month = rest.TryReadIntegerBase<uint32_t>(10);
	if (!month.has_value() || *month < 1 || *month > 12 || !rest.ReadCharIf('-')) return {};
	const auto day = rest.TryReadIntegerBase<uint32_t>(10);
	if (!day.has_value()) return {};
	return GetString(STR_GAME_FILES_DATE, *day, STR_MONTH_JAN + *month - 1, *year);
}

/**
 * Get the full name of a version.
 * @param version The version.
 * @return The name.
 */
static std::string GetFullName(const GameVersion &version)
{
	return fmt::format("OpenTTD Together {}", version.name);
}

/* ---- The first start ---- */

/** What a button of the first start does. */
enum class FirstStartAction : uint8_t {
	None,        ///< There is no button.
	Pause,       ///< The fetching stops for a while.
	GoOn,        ///< It goes on.
	Begin,       ///< It begins once more.
	AskToQuit,   ///< The player wants to leave.
	Quit,        ///< The program ends.
	PlayWithout, ///< The game starts without what did not come.
};

/** What the first start says at one moment. */
struct FirstStartPage {
	/** One of its buttons. */
	struct Button {
		StringID text = STR_NULL;                          ///< What stands on it.
		FirstStartAction action = FirstStartAction::None;  ///< What it does.
		bool main = false;                                 ///< Whether it is the one that goes on.

		bool operator==(const Button &) const = default;
	};

	uint64_t done = 0;               ///< How much is there.
	uint64_t total = 0;              ///< How much there is to fetch.
	std::string left{};              ///< What stands below the left end of the bar.
	std::string right{};             ///< What stands below its right end.
	std::string word{};              ///< The large line.
	std::string details{};           ///< What stands below it, in one or two lines.
	std::string tip{};               ///< Something worth knowing about the game.
	bool warning = false;            ///< Whether something is wrong.
	bool moving = false;             ///< Whether the train drives.
	std::vector<Button> buttons{};   ///< The buttons.

	bool operator==(const FirstStartPage &) const = default;
};

static bool _first_start_ended; ///< Whether all is here, or the player starts without the rest.

/** The first start: the loading screen, with what is fetched. The game has no graphics yet, so everything here does without them. */
class FirstStartWindow : public Window {
	FirstStartPage page{};       ///< What it says.
	mutable TrainMotion train{}; ///< Moves the train.
	bool asks_to_quit = false;   ///< Whether it asks if the player really wants to leave.
	std::string time_left{};     ///< How long it still takes, as it was said last.
	std::chrono::steady_clock::time_point said{};                                        ///< When that was.
	const std::chrono::steady_clock::time_point opened = std::chrono::steady_clock::now(); ///< When the window opened.

	/** The train and its smoke move on. */
	const IntervalTimer<TimerWindow> train_interval = {TimerWindow::TPeriod(TRAIN_INTERVAL.count()), [](auto) {
		const Rect area = GetTrainBarArea(GetLoadingBar());
		SetDirtyBlocks(area.left, area.top, area.right + 1, area.bottom + 1);
	}};

	/** Look what is new. */
	const IntervalTimer<TimerWindow> look_interval = {TimerWindow::TPeriod(200), [this](auto) { this->Refresh(); }};

	static constexpr Colour BUTTON{38, 34, 26};         ///< A button.
	static constexpr Colour BUTTON_LINE{150, 116, 48};  ///< The line around it.
	static constexpr Colour MAIN_BUTTON{254, 196, 96};  ///< The button that goes on, as those of the main menu.
	static constexpr Colour MAIN_LINE{214, 146, 34};    ///< The line around it.

	/** Get the distance between two lines of the screen. */
	static int GetGap() { return std::max(ScaleGUITrad(8), _screen.height / 70); }

	/** Get the top of the large line. */
	static int GetWordTop() { return GetLoadingBar().bar.bottom + 2 * GetGap() + GetCharacterHeight(FontSize::Normal) + GetGap(); }

	/** Get what is worth knowing about the game now. It changes four times a minute. */
	std::string GetTip() const
	{
		static constexpr StringID TIPS[] = {STR_GAME_FILES_TIP_WHEEL, STR_GAME_FILES_TIP_BUTTON, STR_GAME_FILES_TIP_TOOLTIP};
		return GetString(TIPS[(std::chrono::steady_clock::now() - this->opened) / std::chrono::seconds(15) % std::size(TIPS)]);
	}

	/**
	 * Set the buttons of a page that says what keeps the files from coming. If the base graphics are here, the rest can wait: the game runs without it.
	 * @param p The page.
	 * @param text What is on the button that tries it again.
	 * @param action What that button does.
	 * @param missing How many files are missing.
	 * @param quit What the last button does.
	 * @return Whether the rest can wait.
	 */
	static bool OfferToPlay(FirstStartPage &p, StringID text, FirstStartAction action, size_t missing, FirstStartAction quit = FirstStartAction::AskToQuit)
	{
		const bool can_wait = missing != 0 && _game_updates.HasBaseGraphics();
		p.warning = true;
		p.buttons = {{text, action, true}};
		if (can_wait) p.buttons.push_back({missing == 1 ? STR_GAME_FILES_PLAY_WITHOUT_IT : STR_GAME_FILES_PLAY_WITHOUT_THEM, FirstStartAction::PlayWithout});
		p.buttons.push_back({STR_GAME_FILES_QUIT, quit});
		return can_wait;
	}

	/** Work out what there is to say. */
	FirstStartPage GetPage()
	{
		using Button = FirstStartPage::Button;
		static constexpr Button QUIT{STR_GAME_FILES_QUIT, FirstStartAction::AskToQuit};

		FirstStartPage p{};
		const GameFilesFetcher *fetcher = _game_updates.GetFetcher();
		if (fetcher == nullptr) {
			const bool in_use = _game_updates.GetStep() == UpdateStep::InUse;
			p.word = GetString(in_use ? STR_GAME_FILES_IN_USE : STR_GAME_FILES_NOT_WRITABLE);
			p.details = GetString(in_use ? STR_GAME_FILES_IN_USE_FIRST : STR_GAME_FILES_NOT_WRITABLE_FIRST);
			OfferToPlay(p, STR_GAME_FILES_TRY_AGAIN, FirstStartAction::Begin, _game_updates.GetMissingCount(), FirstStartAction::Quit);
			return p;
		}

		p.done = fetcher->GetDone();
		p.total = fetcher->GetTotal();
		p.left = GetProgressText(p.done, p.total);
		if (this->asks_to_quit) {
			p.word = GetString(STR_GAME_FILES_STOP_HERE);
			p.details = GetString(STR_GAME_FILES_STOP_HERE_KEPT);
			p.buttons = {{STR_GAME_FILES_GO_ON, FirstStartAction::GoOn, true}, {STR_GAME_FILES_QUIT_NOW, FirstStartAction::Quit}};
			return p;
		}

		switch (fetcher->GetState()) {
			case FetcherState::Fetching:
			case FetcherState::Finished: {
				/* A number that changes with every look is a number that nobody can read. */
				if (const auto now = std::chrono::steady_clock::now(); this->said == std::chrono::steady_clock::time_point{} || this->time_left.empty() || now - this->said > std::chrono::seconds(5)) {
					const auto left = fetcher->GetTimeLeft();
					this->time_left = left.has_value() ? GetTimeText(*left) : std::string{};
					this->said = now;
				}
				p.moving = true;
				p.right = this->time_left;
				p.word = GetString(STR_GAME_FILES_FETCHING);
				if (const auto skipped = fetcher->GetSkippedName(); skipped.has_value()) {
					p.details = GetString(STR_GAME_FILES_SKIPPED, std::string{*skipped});
				} else {
					p.details = GetString(STR_GAME_FILES_FETCHING_NOW, std::string{fetcher->GetPresentName()}, fetcher->GetPresentNumber(), fetcher->GetCount());
				}
				p.tip = this->GetTip();
				p.buttons = {{STR_GAME_FILES_PAUSE, FirstStartAction::Pause}, QUIT};
				break;
			}

			case FetcherState::Paused:
				p.word = GetString(STR_GAME_FILES_PAUSED);
				p.details = GetString(STR_GAME_FILES_PAUSED_KEPT);
				p.buttons = {{STR_GAME_FILES_GO_ON, FirstStartAction::GoOn, true}, QUIT};
				break;

			case FetcherState::Offline:
				p.word = GetString(STR_GAME_FILES_OFFLINE);
				p.details = GetString(STR_GAME_FILES_OFFLINE_KEPT, fetcher->GetTimeToNextTry().count());
				OfferToPlay(p, STR_GAME_FILES_TRY_NOW, FirstStartAction::GoOn, fetcher->GetMissingNames().size());
				break;

			case FetcherState::NoAnswer:
				p.word = GetSilenceText(fetcher->GetSilentServer());
				p.details = GetString(STR_GAME_FILES_STILL_MISSING, fetcher->GetMissingNames().size(), GetFetchText(fetcher->GetMissingBytes()), fetcher->GetTimeToNextTry().count());
				OfferToPlay(p, STR_GAME_FILES_TRY_NOW, FirstStartAction::GoOn, fetcher->GetMissingNames().size());
				break;

			case FetcherState::DiskFull:
				p.word = GetString(STR_GAME_FILES_DISK_FULL);
				p.details = GetRoomText(fetcher->GetMissingRoom());
				OfferToPlay(p, STR_GAME_FILES_GO_ON, FirstStartAction::GoOn, fetcher->GetMissingNames().size());
				break;

			case FetcherState::NotWritten:
				p.word = GetString(STR_GAME_FILES_NOT_WRITABLE);
				p.details = GetString(STR_GAME_FILES_NOT_WRITABLE_FIRST);
				OfferToPlay(p, STR_GAME_FILES_TRY_AGAIN, FirstStartAction::GoOn, fetcher->GetMissingNames().size());
				break;

			case FetcherState::Missing: {
				const std::vector<std::string_view> names = fetcher->GetMissingNames();
				p.word = GetMissingText(names.size(), fetcher->GetCount());
				if (OfferToPlay(p, STR_GAME_FILES_TRY_AGAIN, FirstStartAction::GoOn, names.size())) {
					p.details = GetString(names.size() == 1 ? STR_GAME_FILES_ONE_MISSING_PLAY : STR_GAME_FILES_SEVERAL_MISSING_PLAY, std::string{names.front()});
				} else {
					p.details = GetString(STR_GAME_FILES_NEEDED);
				}
				break;
			}
		}
		return p;
	}

	/** Say what is new, and go on when all is here. */
	void Refresh()
	{
		if (const GameFilesFetcher *fetcher = _game_updates.GetFetcher(); fetcher != nullptr && fetcher->GetState() == FetcherState::Finished) {
			_first_start_ended = true;
			_exit_game = true;
			return;
		}
		FirstStartPage now = this->GetPage();
		if (now == this->page) return;
		this->page = std::move(now);
		this->SetDirty();
	}

	/**
	 * Get the places of the buttons.
	 * @return The places, one for each button.
	 */
	std::vector<Rect> GetButtons() const
	{
		int width = ScaleGUITrad(84);
		for (const FirstStartPage::Button &button : this->page.buttons) width = std::max<int>(width, GetStringBoundingBox(button.text).width + ScaleGUITrad(24));
		const int count = static_cast<int>(this->page.buttons.size());
		const int height = GetCharacterHeight(FontSize::Normal) + ScaleGUITrad(10);
		const int gap = ScaleGUITrad(10);
		const int top = GetWordTop() + GetCharacterHeight(FontSize::Large) + 2 * GetCharacterHeight(FontSize::Normal) + GetGap() * 3;
		int x = (_screen.width - count * width - (count - 1) * gap) / 2;
		if (_current_text_dir == TD_RTL) x += (count - 1) * (width + gap);
		std::vector<Rect> places;
		for (int i = 0; i < count; i++) {
			places.push_back({x, top, x + width - 1, top + height - 1});
			x += (_current_text_dir == TD_RTL ? -1 : 1) * (width + gap);
		}
		return places;
	}

public:
	FirstStartWindow(WindowDesc &desc) : Window(desc)
	{
		this->page = this->GetPage();
		this->InitNested(0);
		this->flags.Reset(WindowFlag::WhiteBorder);
		ResizeWindow(this, _screen.width, _screen.height);
	}

	void OnPaint() override
	{
		const FirstStartPage &p = this->page;
		const int width = _screen.width;
		GfxFillRect(0, 0, width - 1, _screen.height - 1, PC_BLACK);
		DrawLoadingSign();

		TrainBar b = GetLoadingBar();
		b.steam = p.moving;
		b.progress = this->train.MoveTo(p.total == 0 ? 0 : static_cast<uint>(p.done * 1000 / p.total));
		DrawTrainBar(*_cur_dpi, b);

		const Rect below = b.bar.Translate(0, b.bar.Height() + GetGap()).WithHeight(GetCharacterHeight(FontSize::Normal));
		if (!p.left.empty()) DrawString(below, p.left, TextColour::White);
		if (!p.right.empty()) DrawString(below, p.right, TextColour::White, AlignmentH::End);

		int y = GetWordTop();
		DrawString(0, width - 1, y, p.word, p.warning ? TextColour::Orange : TextColour::White, AlignmentH::Centre, false, FontSize::Large);
		y += GetCharacterHeight(FontSize::Large) + GetGap() * 3 / 4;
		DrawStringMultiLine(width / 20, width - width / 20, y, y + 3 * GetCharacterHeight(FontSize::Normal), p.details, TextColour::Silver, {AlignmentH::Centre, AlignmentV::Top});

		const std::vector<Rect> places = this->GetButtons();
		for (size_t i = 0; i < places.size(); i++) {
			const FirstStartPage::Button &button = p.buttons[i];
			DrawRoundedBox(places[i], button.main ? MAIN_BUTTON : BUTTON, button.main ? MAIN_LINE : BUTTON_LINE, GetLightHairWidth(), GetLightRadius());
			DrawString(places[i].CentreToHeight(GetCharacterHeight(FontSize::Normal)), button.text, button.main ? TextColour::Black : TextColour::White, AlignmentH::Centre);
		}

		if (!p.tip.empty()) DrawString(0, width - 1, _screen.height - 3 * GetCharacterHeight(FontSize::Normal), p.tip, TextColour::Grey, AlignmentH::Centre);
	}

	void OnClick(Point pt, WidgetID, int) override
	{
		const std::vector<Rect> places = this->GetButtons();
		for (size_t i = 0; i < places.size(); i++) {
			if (places[i].Contains(pt)) {
				this->Do(this->page.buttons[i].action);
				break;
			}
		}
	}

	/**
	 * Do what a button stands for.
	 * @param action What to do.
	 */
	void Do(FirstStartAction action)
	{
		GameFilesFetcher *fetcher = _game_updates.GetFetcher();
		switch (action) {
			case FirstStartAction::None: break;
			case FirstStartAction::Pause: if (fetcher != nullptr) fetcher->Pause(); break;
			case FirstStartAction::Begin: _game_updates.BeginFirstStart(); break;

			case FirstStartAction::GoOn:
				this->asks_to_quit = false;
				if (fetcher != nullptr) fetcher->GoOn();
				break;

			case FirstStartAction::AskToQuit:
				this->asks_to_quit = true;
				if (fetcher != nullptr && fetcher->GetState() == FetcherState::Fetching) fetcher->Pause();
				break;

			case FirstStartAction::PlayWithout:
				_first_start_ended = true;
				[[fallthrough]];

			case FirstStartAction::Quit:
				_exit_game = true;
				break;
		}
		this->Refresh();
	}

	void OnResize() override
	{
		if (this->width != _screen.width || this->height != _screen.height) ResizeWindow(this, _screen.width - this->width, _screen.height - this->height);
	}
};

/** Widgets of the first start. */
static constexpr std::initializer_list<NWidgetPart> _first_start_widgets = {
	NWidget(WWT_PANEL, Colours::DarkBlue, 0), SetResize(1, 1),
	EndContainer(),
};

/** Description of the first start. */
static WindowDesc _first_start_desc(__FILE__, __LINE__,
	WindowPosition::Manual, nullptr, 0, 0,
	WindowClass::Bootstrap, WindowClass::None,
	WindowDefaultFlag::NoClose,
	_first_start_widgets
);

/**
 * Fetch what is not there, before anything of the game is opened. There may be no graphics at all, so the program runs as #HandleBootstrap lets it run.
 * @return Whether the program goes on. If not, the player has left it.
 */
bool RunFirstStart()
{
	_game_mode = GameMode::Bootstrap;

	/* Letters from a file, and the colours that the windows need. */
	InitializeUnicodeGlyphMap();
	CheckForMissingGlyphs(FontSize::Normal);
	GfxInitPalettes();
	static constexpr EnumIndexArray<uint8_t, Colours, Colours::End> offsets = {0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0x80, 0, 0, 0, 0x04, 0x08};
	for (Colours i : EnumRange(Colours::End)) {
		for (Shade j : EnumRange(Shade::End)) SetColourGradient(i, j, PixelColour(offsets[i] + to_underlying(j)));
	}

	_first_start_ended = false;
	_game_updates.BeginFirstStart();
	new FirstStartWindow(_first_start_desc);
	VideoDriver::GetInstance()->MainLoop();
	CloseWindowByClass(WindowClass::Bootstrap);

	/* The main loop ends in any case, and only one of the two ends is the end of the program. */
	_exit_game = !_first_start_ended;
	if (_exit_game) return false;
	_game_updates.EndFirstStart();
	_game_mode = GameMode::Menu;
	return true;
}

/* ---- The windows in the game ---- */

/** What a window is about. */
enum class FilesTopic : uint8_t {
	Update, ///< A new version that the game has found.
	Look,   ///< The player asks for one.
	News,   ///< What is new in this version.
	Failed, ///< A version that did not start.
	Check,  ///< Every file is read.
	Join,   ///< A game that is played with another version.
};

/** What a button of these windows does. */
enum class FilesAction : uint8_t {
	None,       ///< There is no button.
	Close,      ///< It closes the window. What is under way ends with it.
	Look,       ///< It asks which version is the newest.
	Update,     ///< It fetches the new version.
	GoOn,       ///< It goes on after a fault.
	StartAgain, ///< The program ends and starts again.
	Join,       ///< It joins the game.
	Copy,       ///< It copies the code.
	Page,       ///< It opens the page with all versions.
};

/** A button of these windows. */
struct FilesButton {
	StringID text = STR_NULL;               ///< What stands on it.
	FilesAction action = FilesAction::None; ///< What it does.

	bool operator==(const FilesButton &) const = default;
};

/** The mark beside the large line of a window. */
enum class FileMark : uint8_t {
	None,     ///< There is none.
	Right,    ///< All is right.
	Question, ///< Something does not fit.
	New,      ///< There is a new version.
};

/** What one of the windows says. */
struct FilesPage {
	std::string caption{};              ///< The title.
	FileMark mark = FileMark::None;     ///< The mark.
	std::string word{};                 ///< The large line.
	std::string note{};                 ///< What stands right below it.
	std::string text{};                 ///< The text below it.
	std::vector<std::string> points{};  ///< The points of a list.
	std::string after{};                ///< The text below the list, or below the bar.
	int progress = -1;                  ///< How far the bar is, in thousandths. No bar if it is negative.
	std::string bar{};                  ///< What stands on the bar.
	std::string code{};                 ///< The code of all files.
	FilesButton main_button{};          ///< The button that does what the window is for.
	FilesButton other_button{};         ///< The other one.

	bool operator==(const FilesPage &) const = default;

	/** Has the other page the same lines, so that nothing moves? What stands on a bar may change. */
	bool IsLaidOutLike(const FilesPage &other) const
	{
		return (this->progress >= 0) == (other.progress >= 0) && this->caption == other.caption && this->mark == other.mark && this->word == other.word && this->note == other.note && this->text == other.text &&
				this->points == other.points && this->after == other.after && this->code == other.code && this->main_button == other.main_button && this->other_button == other.other_button;
	}
};

/** A game that is played with another version. */
static struct {
	std::string address{};  ///< Where it is.
	std::string game{};     ///< Its name. Empty as long as nobody has said it.
	std::string revision{}; ///< What its program calls itself. Empty as long as nobody has said it.
} _host;

/** Get what this program calls itself in a network game. */
static std::optional<ProgramName> GetOwnProgram()
{
	return ReadProgramName(GetNetworkRevisionString());
}

/** Get the number of this version, as a player knows it. */
std::string GetOwnVersion()
{
	if (_game_updates.IsActive()) return _game_updates.GetOwnFiles().version.name;
	const auto own = GetOwnProgram();
	return own.has_value() ? own->GetVersion() : std::string{GetNetworkRevisionString()};
}

/**
 * Compare the version of a host with this one.
 * @param revision What the program of the host calls itself.
 * @return Whether it is older or newer, or nothing if it is no version of this edition, or if this program does not look after its versions.
 */
std::optional<std::strong_ordering> CompareWithHost(std::string_view revision)
{
	const auto own = GetOwnProgram();
	const auto host = ReadProgramName(revision);
	if (!_game_updates.IsActive() || !own.has_value() || !host.has_value() || *own == *host) return std::nullopt;
	return *host <=> *own;
}

/** Does the host have an older version? If it has not said which one it has, it is older when this one is the newest. */
static bool IsHostOlder()
{
	if (const auto order = CompareWithHost(_host.revision); order.has_value()) return *order < 0;
	return _game_updates.GetStep() == UpdateStep::UpToDate;
}

/**
 * Say what is new in a version.
 * @param p The page.
 * @param version The version.
 */
static void SayNews(FilesPage &p, const GameVersion &version)
{
	p.word = GetFullName(version);
	p.note = GetDayText(version.date);
	p.points = version.news;
}

/**
 * Say how far the fetching is, or what is wrong with it.
 * @param p The page.
 */
static void SayFetching(FilesPage &p)
{
	const GameFilesFetcher *fetcher = _game_updates.GetFetcher();
	const bool repair = _game_updates.GetReason() == GameUpdates::Reason::Repair;
	const uint64_t done = fetcher == nullptr ? 0 : fetcher->GetDone(), total = fetcher == nullptr ? 0 : fetcher->GetTotal();
	const FetcherState state = fetcher == nullptr ? FetcherState::Fetching : fetcher->GetState();
	if (state == FetcherState::Fetching || state == FetcherState::Finished || state == FetcherState::Paused) {
		p.progress = total == 0 ? 0 : static_cast<int>(done * 1000 / total);
		p.bar = GetProgressText(done, total);
		p.after = repair ? GetString(STR_GAME_FILES_REPAIRING, _game_updates.GetWrongCount()) : GetString(STR_GAME_FILES_WILL_RESTART);
		p.other_button = {STR_GAME_FILES_CANCEL, FilesAction::Close};
		return;
	}

	p.mark = FileMark::Question;
	if (done >= MEGABYTE) p.text = GetString(STR_GAME_FILES_KEPT, GetProgressText(done, total)); // Nothing to speak of is here before the first megabyte.
	p.main_button = {STR_GAME_FILES_TRY_AGAIN, FilesAction::GoOn};
	p.other_button = {STR_GAME_FILES_LATER, FilesAction::Close};
	switch (state) {
		case FetcherState::Offline:
			p.word = GetString(STR_GAME_FILES_OFFLINE);
			p.after = GetString(STR_GAME_FILES_TRIES_AGAIN, fetcher->GetTimeToNextTry().count());
			break;

		case FetcherState::NoAnswer:
			p.word = GetSilenceText(fetcher->GetSilentServer());
			p.after = GetString(STR_GAME_FILES_TRIES_AGAIN, fetcher->GetTimeToNextTry().count());
			break;

		case FetcherState::DiskFull:
			p.word = GetString(STR_GAME_FILES_DISK_FULL);
			p.after = GetRoomText(fetcher->GetMissingRoom());
			p.main_button.text = STR_GAME_FILES_GO_ON;
			break;

		case FetcherState::NotWritten:
			p.word = GetString(STR_GAME_FILES_NOT_WRITABLE);
			p.text = GetString(STR_GAME_FILES_NOT_WRITABLE_LATER);
			p.main_button = {STR_GAME_FILES_OPEN_PAGE, FilesAction::Page};
			break;

		default:
			p.word = GetMissingText(fetcher->GetMissingNames().size(), fetcher->GetCount());
			if (!repair) p.after = GetString(STR_GAME_FILES_PLAY_AS_BEFORE, GetOwnVersion());
			break;
	}
}

/**
 * Say that all is here, and what comes next.
 * @param p The page.
 */
static void SayDecided(FilesPage &p)
{
	const bool can_start = _game_updates.CanStartAgain();
	if (_game_updates.GetReason() == GameUpdates::Reason::Update) {
		const std::string name = _game_updates.GetOffer() == nullptr ? std::string{} : _game_updates.GetOffer()->version.name;
		p.caption = GetString(STR_GAME_FILES_CAPTION_UPDATING, name);
		if (can_start) {
			p.progress = 1000;
			p.bar = GetString(STR_GAME_FILES_ALL_HERE);
			p.after = GetString(STR_GAME_FILES_RESTARTS);
		} else {
			p.mark = FileMark::Right;
			p.word = GetString(STR_GAME_FILES_ALL_HERE);
			p.text = GetString(STR_GAME_FILES_NEXT_START, name);
			p.main_button = {STR_GAME_FILES_CLOSE, FilesAction::Close};
		}
		return;
	}

	static constexpr size_t MAX_NAMES = 5; ///< So many files are named.
	const std::vector<GameUpdates::WrongFile> &wrong = _game_updates.GetWrongFiles();
	const size_t named = wrong.size() > MAX_NAMES ? MAX_NAMES - 1 : wrong.size();
	p.caption = GetString(STR_GAME_FILES_CAPTION_CHECK);
	p.mark = FileMark::Right;
	p.word = GetString(STR_GAME_FILES_REPAIRED, _game_updates.GetWrongCount());
	for (size_t i = 0; i < named; i++) p.points.push_back(GetString(wrong[i].missing ? STR_GAME_FILES_WAS_MISSING : STR_GAME_FILES_WAS_DAMAGED, wrong[i].name));
	if (named < wrong.size()) p.points.push_back(GetString(STR_GAME_FILES_AND_MORE, wrong.size() - named));
	p.after = GetString(can_start ? STR_GAME_FILES_REPAIRED_RESTART : STR_GAME_FILES_REPAIRED_NEXT_START, _game_updates.GetOwnFiles().files.size());
	if (can_start) {
		p.main_button = {STR_GAME_FILES_START_AGAIN, FilesAction::StartAgain};
		p.other_button = {STR_GAME_FILES_LATER, FilesAction::Close};
	} else {
		p.main_button = {STR_GAME_FILES_CLOSE, FilesAction::Close};
	}
}

/**
 * Say that a game is played with another version, and what can be done about it.
 * @param p The page.
 * @return Whether that is what there is to say now. If not, the update is under way already.
 */
static bool SayOtherVersion(FilesPage &p)
{
	const auto order = CompareWithHost(_host.revision);
	const std::string own = GetOwnVersion();
	const std::string theirs = order.has_value() ? ReadProgramName(_host.revision)->GetVersion() : std::string{};
	p.caption = GetString(STR_GAME_FILES_CAPTION_JOIN);
	p.mark = FileMark::Question;
	p.text = order.has_value() ? GetString(STR_GAME_FILES_HOST_VERSIONS, _host.game, theirs, own) : GetString(STR_GAME_FILES_HOST_UNKNOWN, own);

	if (IsHostOlder()) {
		p.word = GetString(STR_GAME_FILES_HOST_OLDER);
		p.after = GetString(!order.has_value() || *ReadProgramName(_host.revision) < FIRST_WITH_UPDATES ? STR_GAME_FILES_HOST_UPDATES : STR_GAME_FILES_HOST_KNOWS);
		p.main_button = {STR_GAME_FILES_TRY_AGAIN, FilesAction::Join};
		p.other_button = {STR_GAME_FILES_CLOSE, FilesAction::Close};
		return true;
	}

	p.word = GetString(order.has_value() ? STR_GAME_FILES_HOST_NEWER : STR_GAME_FILES_HOST_OTHER);
	switch (_game_updates.GetStep()) {
		case UpdateStep::Looking:
			p.after = GetString(STR_GAME_FILES_ASKING);
			p.other_button = {STR_GAME_FILES_CANCEL, FilesAction::Close};
			return true;

		case UpdateStep::Offer:
			if (order.has_value() && _game_updates.GetOffer()->version.program != _host.revision) {
				p.after = fmt::format("{} {}", GetString(STR_GAME_FILES_BOTH_UPDATE, _game_updates.GetOffer()->version.name), GetOfferText(STR_GAME_FILES_FETCHED, STR_GAME_FILES_FETCHED_GONE));
				p.main_button = {STR_GAME_FILES_UPDATE_NOW, FilesAction::Update};
			} else {
				p.after = GetOfferText(STR_GAME_FILES_THEN_JOIN, STR_GAME_FILES_THEN_JOIN_GONE);
				p.main_button = {STR_GAME_FILES_UPDATE_AND_JOIN, FilesAction::Update};
			}
			p.other_button = {STR_GAME_FILES_NOT_NOW, FilesAction::Close};
			return true;

		case UpdateStep::Idle:
		case UpdateStep::UpToDate:
		case UpdateStep::NoAnswer:
			p.after = _game_updates.GetStep() == UpdateStep::NoAnswer ? fmt::format("{}.", GetString(STR_GAME_FILES_NO_GITHUB)) : GetString(STR_GAME_FILES_NOT_THERE_YET);
			p.main_button = {STR_GAME_FILES_TRY_AGAIN, FilesAction::Look};
			p.other_button = {STR_GAME_FILES_CLOSE, FilesAction::Close};
			return true;

		default:
			p = {};
			return false;
	}
}

/**
 * Work out what a window says now.
 * @param topic What it is about.
 * @return The page.
 */
static FilesPage GetFilesPage(FilesTopic topic)
{
	FilesPage p{};
	const GameFileList &own = _game_updates.GetOwnFiles();
	if (topic == FilesTopic::News) {
		p.caption = GetString(STR_GAME_FILES_CAPTION_NEWS);
		p.mark = FileMark::Right;
		SayNews(p, own.version);
		p.main_button = {STR_GAME_FILES_CLOSE, FilesAction::Close};
		return p;
	}
	if (topic == FilesTopic::Failed) {
		p.caption = GetString(STR_GAME_FILES_CAPTION_NEW);
		p.mark = FileMark::Question;
		p.word = GetString(STR_GAME_FILES_FAILED, _game_updates.GetFailedVersion());
		p.text = GetString(STR_GAME_FILES_FAILED_BACK, own.version.name);
		p.main_button = {STR_GAME_FILES_CLOSE, FilesAction::Close};
		return p;
	}
	if (topic == FilesTopic::Join && SayOtherVersion(p)) return p;

	const NewestVersion *offer = _game_updates.GetOffer();
	p.caption = topic == FilesTopic::Check ? GetString(STR_GAME_FILES_CAPTION_CHECK) : topic == FilesTopic::Look ? GetString(STR_GAME_FILES_CAPTION_LOOK) :
			offer != nullptr ? GetString(STR_GAME_FILES_CAPTION_UPDATING, offer->version.name) : GetString(STR_GAME_FILES_CAPTION_NEW);
	switch (_game_updates.GetStep()) {
		case UpdateStep::Idle:
		case UpdateStep::Looking:
			p.mark = FileMark::New;
			p.word = GetString(STR_GAME_FILES_ASKING);
			p.other_button = {STR_GAME_FILES_CANCEL, FilesAction::Close};
			break;

		case UpdateStep::NoAnswer:
			p.mark = FileMark::Question;
			p.word = GetString(STR_GAME_FILES_NO_GITHUB);
			p.text = GetString(STR_GAME_FILES_PLAY_AS_BEFORE, own.version.name);
			p.main_button = {STR_GAME_FILES_TRY_AGAIN, FilesAction::Look};
			p.other_button = {STR_GAME_FILES_CLOSE, FilesAction::Close};
			break;

		case UpdateStep::UpToDate:
			p.mark = FileMark::Right;
			p.word = GetString(STR_GAME_FILES_NEWEST);
			p.text = GetString(STR_GAME_FILES_NEWEST_IS, own.version.name);
			p.main_button = {STR_GAME_FILES_CLOSE, FilesAction::Close};
			break;

		case UpdateStep::Offer:
			p.caption = GetString(STR_GAME_FILES_CAPTION_NEW);
			p.mark = FileMark::New;
			SayNews(p, offer->version);
			p.after = GetOfferText(STR_GAME_FILES_THEN_RESTART, STR_GAME_FILES_THEN_RESTART_GONE);
			p.main_button = {STR_GAME_FILES_UPDATE_NOW, FilesAction::Update};
			p.other_button = {STR_GAME_FILES_LATER, FilesAction::Close};
			break;

		case UpdateStep::TooOld:
			p.caption = GetString(STR_GAME_FILES_CAPTION_NEW);
			p.mark = FileMark::New;
			SayNews(p, offer->version);
			p.after = GetString(STR_GAME_FILES_TOO_OLD);
			p.main_button = {STR_GAME_FILES_OPEN_PAGE, FilesAction::Page};
			p.other_button = {STR_GAME_FILES_LATER, FilesAction::Close};
			break;

		case UpdateStep::Reading: {
			const uint64_t all = std::max<uint64_t>(own.GetBytes(), 1);
			p.progress = static_cast<int>(std::min(_game_updates.GetRead(), all) * 1000 / all);
			p.bar = GetProgressText(_game_updates.GetRead(), all);
			p.after = GetString(STR_GAME_FILES_READING);
			p.other_button = {STR_GAME_FILES_CANCEL, FilesAction::Close};
			break;
		}

		case UpdateStep::AllRight:
			p.mark = FileMark::Right;
			p.word = GetString(STR_GAME_FILES_ALL_RIGHT, own.files.size());
			p.text = GetString(STR_GAME_FILES_CODE);
			p.code = own.GetCode();
			p.main_button = {STR_GAME_FILES_CLOSE, FilesAction::Close};
			p.other_button = {STR_GAME_FILES_COPY_CODE, FilesAction::Copy};
			break;

		case UpdateStep::Fetching:
			SayFetching(p);
			break;

		case UpdateStep::NotWritable:
			p.mark = FileMark::Question;
			p.word = GetString(STR_GAME_FILES_NOT_WRITABLE);
			p.text = GetString(STR_GAME_FILES_NOT_WRITABLE_LATER);
			p.main_button = {STR_GAME_FILES_OPEN_PAGE, FilesAction::Page};
			p.other_button = {STR_GAME_FILES_CLOSE, FilesAction::Close};
			break;

		case UpdateStep::InUse:
			p.mark = FileMark::Question;
			p.word = GetString(STR_GAME_FILES_IN_USE);
			p.text = GetString(STR_GAME_FILES_IN_USE_LATER);
			if (_game_updates.CanStartAgain()) p.main_button = {STR_GAME_FILES_TRY_AGAIN, FilesAction::StartAgain};
			p.other_button = {STR_GAME_FILES_LATER, FilesAction::Close};
			break;

		case UpdateStep::Decided:
			SayDecided(p);
			break;
	}
	return p;
}

/** Widgets of the windows. */
enum FilesWidgets : WidgetID {
	WID_GF_CLOSE_SEL, ///< Whether it can be closed with the cross.
	WID_GF_CAPTION,   ///< The title.
	WID_GF_TEXT,      ///< Everything that is written.
	WID_GF_BAR_SEL,   ///< Whether there is a bar.
	WID_GF_BAR,       ///< The bar.
	WID_GF_END,       ///< What is written below the bar.
	WID_GF_OTHER_SEL, ///< Whether there is another button.
	WID_GF_OTHER,     ///< The other button.
	WID_GF_MAIN_SEL,  ///< Whether there is a main button.
	WID_GF_MAIN,      ///< The main button.
};

/**
 * Draw a round mark.
 * @param x The left edge.
 * @param y The upper edge.
 * @param size How large it is.
 * @param mark Which one.
 */
static void DrawFileMark(int x, int y, int size, FileMark mark)
{
	static constexpr Colour GOOD{84, 150, 62};
	static constexpr Colour OTHER{230, 150, 36};
	DrawRoundedRect({x, y, x + size - 1, y + size - 1}, mark == FileMark::Question ? OTHER : GOOD, size / 2);
	const int line = size * 10 / 9;
	const auto at = [&](int px, int py) { return Point{x + size * px / 100, y + size * py / 100}; };
	if (mark == FileMark::Question) {
		const int w = std::max(2, size / 9);
		const int left = x + (size - w) / 2;
		DrawRoundedRect({left, y + size * 22 / 100, left + w - 1, y + size * 58 / 100}, LIGHT_PAPER, w / 2);
		DrawRoundedRect({left, y + size * 67 / 100, left + w - 1, y + size * 67 / 100 + w - 1}, LIGHT_PAPER, w / 2);
	} else if (mark == FileMark::New) {
		const Point shaft[] = {at(50, 74), at(50, 28)};
		const Point head[] = {at(30, 47), at(50, 27), at(70, 47)};
		DrawSmoothLine(shaft, LIGHT_PAPER, line, 0);
		DrawSmoothLine(head, LIGHT_PAPER, line, 0);
	} else {
		const Point points[] = {at(27, 53), at(43, 69), at(74, 35)};
		DrawSmoothLine(points, LIGHT_PAPER, line, 0);
	}
}

/** One of the windows about the files of the game. */
class FilesWindow : public Window {
	const FilesTopic topic;      ///< What it is about.
	FilesPage page{};            ///< What it says.
	mutable TrainMotion train{}; ///< The train that runs on the bar.
	std::chrono::steady_clock::time_point restart{}; ///< When the program ends to start again. Zero as long as it does not.

	/** The train and its smoke move on. */
	const IntervalTimer<TimerWindow> train_interval = {TimerWindow::TPeriod(TRAIN_INTERVAL.count()), [this](auto) {
		if (this->page.progress >= 0) this->SetWidgetDirty(WID_GF_BAR);
	}};

	/** Look what is new. */
	const IntervalTimer<TimerWindow> look_interval = {TimerWindow::TPeriod(200), [this](auto) { this->Refresh(); }};

	static int GetPageWidth() { return ScaleGUITrad(340); }
	int GetMarkSize() const { return this->page.mark == FileMark::None ? 0 : GetCharacterHeight(FontSize::Large) + ScaleGUITrad(4); }

	/** Show only the parts that this page has. */
	void ChooseParts()
	{
		this->GetWidget<NWidgetStacked>(WID_GF_CLOSE_SEL)->SetDisplayedPlane(this->page.progress >= 0 ? SZSP_NONE : 0);
		this->flags.Set(WindowFlag::Sticky, this->page.progress >= 0); // Without a cross it is not closed by a right click either, which would call off what is fetched.
		this->GetWidget<NWidgetStacked>(WID_GF_BAR_SEL)->SetDisplayedPlane(this->page.progress >= 0 ? 0 : SZSP_NONE);
		this->GetWidget<NWidgetStacked>(WID_GF_OTHER_SEL)->SetDisplayedPlane(this->page.other_button.action == FilesAction::None ? SZSP_NONE : 0);
		this->GetWidget<NWidgetStacked>(WID_GF_MAIN_SEL)->SetDisplayedPlane(this->page.main_button.action == FilesAction::None ? SZSP_NONE : 0);
	}

	/** Say what is new. */
	void Refresh()
	{
		/* The new version is here. Who looks at the window has a moment to read that, then the program starts again. */
		if (_game_updates.GetStep() == UpdateStep::Decided && _game_updates.GetReason() == GameUpdates::Reason::Update && _game_updates.CanStartAgain()) {
			const auto now = std::chrono::steady_clock::now();
			if (this->restart == std::chrono::steady_clock::time_point{}) {
				this->restart = now + std::chrono::milliseconds(1500);
			} else if (now >= this->restart) {
				this->restart = {};
				_game_updates.StartAgain();
			}
		}

		FilesPage now = GetFilesPage(this->topic);
		if (now == this->page) return;
		const bool moves = !now.IsLaidOutLike(this->page);
		this->page = std::move(now);
		if (moves) {
			/* It stays where it is, also when it gets higher. */
			const Point middle{this->left + this->width / 2, this->top + this->height / 2};
			this->SetDirty();
			this->ChooseParts();
			this->ReInit();
			this->left = middle.x - this->width / 2;
			this->top = std::max(0, middle.y - this->height / 2);
		}
		this->SetDirty();
	}

	/**
	 * Go through everything that is written above the bar.
	 * @param r Where to write. With no height nothing is drawn.
	 * @return How high it is.
	 */
	int WriteText(const Rect &r) const
	{
		const bool draw = r.bottom >= r.top;
		const bool rtl = _current_text_dir == TD_RTL;
		const int gap = ScaleGUITrad(7);
		int y = r.top;
		const auto paragraph = [&](std::string_view text, int indent, TextColour colour) {
			const Rect line = r.Indent(indent, rtl);
			const int height = GetStringHeight(text, line.Width());
			if (draw) DrawStringMultiLine(line.left, line.right, y, y + height, text, colour);
			y += height;
		};

		const FilesPage &p = this->page;
		const int mark = this->GetMarkSize();
		const int beside = mark == 0 ? 0 : mark + ScaleGUITrad(8);
		if (!p.word.empty()) {
			const int height = std::max(mark, GetCharacterHeight(FontSize::Large));
			if (draw) {
				if (mark != 0) DrawFileMark(rtl ? r.right - mark + 1 : r.left, y, mark, p.mark);
				const Rect line = r.Indent(beside, rtl);
				DrawString(line.left, line.right, y + (height - GetCharacterHeight(FontSize::Large)) / 2, p.word, TextColour::Black, AlignmentH::Start, false, FontSize::Large);
			}
			y += height;
			if (!p.note.empty()) paragraph(p.note, beside, TextColour::Grey);
			y += gap + ScaleGUITrad(2);
		}
		if (!p.text.empty()) {
			paragraph(p.text, beside, TextColour::Black);
			y += gap;
		}
		for (const std::string &point : p.points) {
			const int size = std::max(4, ScaleGUITrad(4));
			const int line = GetCharacterHeight(FontSize::Normal);
			if (draw) {
				const Rect place = r.Indent(beside + ScaleGUITrad(2), rtl).WithWidth(size, rtl);
				DrawRoundedRect({place.left, y + (line - size) / 2, place.right, y + (line - size) / 2 + size - 1}, LIGHT_GOLD_LINE, size / 2);
			}
			paragraph(point, beside + ScaleGUITrad(12), TextColour::Black);
			y += ScaleGUITrad(3);
		}
		if (!p.points.empty()) y += gap - ScaleGUITrad(3);
		if (!p.code.empty()) {
			const int height = GetCharacterHeight(FontSize::Large) + ScaleGUITrad(12);
			if (draw) {
				const Rect field = Rect{r.left, y, r.right, y + height - 1}.Indent(beside, rtl);
				DrawRoundedBox(field, LIGHT_PAPER, GetLightShades(Colours::Brown).button_line, GetLightHairWidth(), GetLightRadius());
				DrawString(field.CentreToHeight(GetCharacterHeight(FontSize::Large)), p.code, TextColour::Black, AlignmentH::Centre, false, FontSize::Large);
			}
			y += height + gap;
		}
		if (p.progress < 0 && !p.after.empty()) {
			paragraph(p.after, beside, TextColour::Black);
			y += gap;
		}
		return y - r.top;
	}

	/**
	 * Do what a button stands for.
	 * @param action What to do.
	 */
	void Do(FilesAction action)
	{
		switch (action) {
			case FilesAction::None: return;
			case FilesAction::Close: this->Close(); return;
			case FilesAction::Look: _game_updates.Look(true); break;
			case FilesAction::StartAgain: _game_updates.StartAgain(); break;
			case FilesAction::Copy: SetClipboardContents(this->page.code); return;
			case FilesAction::Page: OpenBrowser(_game_updates.GetOwnFiles().page_address); return;

			case FilesAction::GoOn:
				if (GameFilesFetcher *fetcher = _game_updates.GetFetcher(); fetcher != nullptr) fetcher->GoOn();
				break;

			case FilesAction::Update:
				/* After the update the game of the host is joined, if that will be possible. */
				_game_updates.BeginUpdate();
				if (this->topic == FilesTopic::Join && this->page.main_button.text == STR_GAME_FILES_UPDATE_AND_JOIN) _game_updates.join_next = _host.address;
				break;

			case FilesAction::Join:
				this->Close();
				NetworkClientConnectGame(_host.address, COMPANY_SPECTATOR);
				return;
		}
		this->Refresh();
	}

public:
	FilesWindow(WindowDesc &desc, FilesTopic topic) : Window(desc), topic(topic)
	{
		this->page = GetFilesPage(topic);
		this->CreateNestedTree();
		this->ChooseParts();
		this->FinishInitNested(0);
	}

	bool IsAbout(FilesTopic topic) const { return this->topic == topic; }

	void Close([[maybe_unused]] int data = 0) override
	{
		/* Nothing goes on where nobody sees it. What was fetched stays for the next time. */
		const UpdateStep step = _game_updates.GetStep();
		const bool busy = step == UpdateStep::Looking || step == UpdateStep::Reading || step == UpdateStep::Fetching;
		if (busy && this->topic != FilesTopic::News && this->topic != FilesTopic::Failed) _game_updates.Cancel();
		this->Window::Close();
	}

	std::string GetWidgetString(WidgetID widget, StringID stringid) const override
	{
		switch (widget) {
			case WID_GF_CAPTION: return this->page.caption;
			case WID_GF_MAIN: return GetString(this->page.main_button.text);
			case WID_GF_OTHER: return GetString(this->page.other_button.text);
			default: return this->Window::GetWidgetString(widget, stringid);
		}
	}

	void UpdateWidgetSize(WidgetID widget, Dimension &size, [[maybe_unused]] const Dimension &padding, [[maybe_unused]] Dimension &fill, [[maybe_unused]] Dimension &resize) override
	{
		switch (widget) {
			case WID_GF_TEXT:
				size.width = GetPageWidth();
				size.height = this->WriteText({0, 0, GetPageWidth() - 1, -1});
				break;

			case WID_GF_BAR:
				MakeRoomForTrain(size);
				break;

			case WID_GF_END:
				size.width = std::max<uint>(size.width, GetStringBoundingBox(this->page.after).width);
				size.height = GetCharacterHeight(FontSize::Normal);
				break;

			case WID_GF_MAIN:
			case WID_GF_OTHER:
				size.width = std::max<uint>(size.width + ScaleGUITrad(16), ScaleGUITrad(90));
				size.height = GetCharacterHeight(FontSize::Normal) + ScaleGUITrad(10);
				break;
		}
	}

	void DrawWidget(const Rect &r, WidgetID widget) const override
	{
		switch (widget) {
			case WID_GF_TEXT: if (r.Height() > 1) this->WriteText(r); break;
			case WID_GF_BAR: DrawProgressBar(r, this->page.progress, GetString(STR_GAME_FILES_BAR, this->page.bar), this->train); break;
			case WID_GF_END: DrawString(r, this->page.after, TextColour::Black, AlignmentH::Centre); break;
		}
	}

	void OnClick([[maybe_unused]] Point pt, WidgetID widget, [[maybe_unused]] int click_count) override
	{
		if (widget == WID_GF_MAIN) this->Do(this->page.main_button.action);
		if (widget == WID_GF_OTHER) this->Do(this->page.other_button.action);
	}
};

/** Widgets of the windows. */
static constexpr std::initializer_list<NWidgetPart> _files_widgets = {
	NWidget(NWID_HORIZONTAL),
		NWidget(NWID_SELECTION, Colours::Invalid, WID_GF_CLOSE_SEL),
			NWidget(WWT_CLOSEBOX, Colours::Brown),
		EndContainer(),
		NWidget(WWT_CAPTION, Colours::Brown, WID_GF_CAPTION), SetToolTip(STR_TOOLTIP_WINDOW_TITLE_DRAG_THIS),
	EndContainer(),
	NWidget(WWT_PANEL, Colours::Brown),
		NWidget(NWID_VERTICAL), SetPIP(0, WidgetDimensions::unscaled.vsep_wide, 0), SetPadding(12, 14, 12, 14),
			NWidget(WWT_EMPTY, Colours::Invalid, WID_GF_TEXT), SetFill(1, 0),
			NWidget(NWID_SELECTION, Colours::Invalid, WID_GF_BAR_SEL),
				NWidget(NWID_VERTICAL), SetPIP(0, WidgetDimensions::unscaled.vsep_wide, WidgetDimensions::unscaled.vsep_normal),
					NWidget(WWT_EMPTY, Colours::Invalid, WID_GF_BAR), SetFill(1, 0),
					NWidget(WWT_EMPTY, Colours::Invalid, WID_GF_END), SetFill(1, 0),
				EndContainer(),
			EndContainer(),
			NWidget(NWID_HORIZONTAL), SetPIPRatio(1, 0, 0), SetPIP(0, WidgetDimensions::unscaled.hsep_wide, 0),
				NWidget(NWID_SELECTION, Colours::Invalid, WID_GF_OTHER_SEL),
					NWidget(WWT_PUSHTXTBTN, Colours::White, WID_GF_OTHER),
				EndContainer(),
				NWidget(NWID_SELECTION, Colours::Invalid, WID_GF_MAIN_SEL),
					NWidget(WWT_PUSHTXTBTN, Colours::Green, WID_GF_MAIN),
				EndContainer(),
			EndContainer(),
		EndContainer(),
	EndContainer(),
};

/** Description of the windows. */
static WindowDesc _files_desc(__FILE__, __LINE__,
	WindowPosition::Center, nullptr, 0, 0,
	WindowClass::GameFiles, WindowClass::None,
	{},
	_files_widgets
);

/**
 * Show a window about the files of the game. There is only one at a time.
 * @param topic What it is about.
 */
static void ShowFilesWindow(FilesTopic topic)
{
	new FilesWindow(_files_desc, topic);
}

/** Show what is new in this version. */
void ShowWhatIsNew()
{
	if (!_game_updates.IsActive()) return;
	CloseWindowByClass(WindowClass::GameFiles);
	ShowFilesWindow(FilesTopic::News);
}

/** Ask whether there is a new version. */
void ShowLookForNewVersion()
{
	if (!_game_updates.IsActive()) return;
	CloseWindowByClass(WindowClass::GameFiles);
	_game_updates.Look(true);
	ShowFilesWindow(FilesTopic::Look);
}

/** Read every file of the game. */
void ShowCheckFiles()
{
	if (!_game_updates.IsActive()) return;
	CloseWindowByClass(WindowClass::GameFiles);
	_game_updates.BeginCheck();
	ShowFilesWindow(FilesTopic::Check);
}

/** Show the files that are wrong, and that are being fetched already. */
void ShowRepair()
{
	CloseWindowByClass(WindowClass::GameFiles);
	ShowFilesWindow(FilesTopic::Check);
}

/**
 * A game is played with another version. Say so, and offer what can be done about it.
 * @param address Where the game is.
 * @param game Its name. Empty if it is not known.
 * @param revision What its program calls itself. Empty if it is not known.
 * @return Whether there is something to say. If not, the usual message will do.
 */
bool ShowOtherVersion(std::string_view address, std::string_view game, std::string_view revision)
{
	if (!_game_updates.IsActive() || !GetOwnProgram().has_value()) return false;
	if (!revision.empty() && !CompareWithHost(revision).has_value()) return false;

	_host.address = address;
	_host.game = game;
	_host.revision = revision;
	CloseWindowByClass(WindowClass::GameFiles);
	if (revision.empty()) NetworkQueryServer(address); // It says which version it has, and its name.
	if (_game_updates.GetOffer() == nullptr && !IsHostOlder()) _game_updates.Look(true);
	ShowFilesWindow(FilesTopic::Join);
	return true;
}

/**
 * Somebody could not join this game, because the versions are not the same. Whoever wanted to join is told by their own game, and the host by this.
 * @param revision What the program of the other player calls itself.
 */
void TellHostAboutOtherVersion(std::string_view revision)
{
	const auto own = GetOwnProgram();
	const auto other = ReadProgramName(revision);
	if (!own.has_value() || !other.has_value() || *own == *other) return;

	/* Who tries it again and again is mentioned once a minute, and nobody can fill the chat with ever new versions. */
	static constexpr size_t MAX_LINES_IN_A_MINUTE = 3;
	static std::map<std::string, std::chrono::steady_clock::time_point, std::less<>> _told;
	const auto now = std::chrono::steady_clock::now();
	std::erase_if(_told, [now](const auto &told) { return now - told.second >= std::chrono::minutes(1); });
	if (_told.size() >= MAX_LINES_IN_A_MINUTE || _told.contains(revision)) return;
	_told.emplace(revision, now);

	const StringID text = *other > *own ? STR_GAME_FILES_CHAT_NEWER : *other < FIRST_WITH_UPDATES ? STR_GAME_FILES_CHAT_OLD : STR_GAME_FILES_CHAT_OLDER;
	const std::string line = GetString(text, other->GetVersion(), own->GetVersion());
	if (_network_dedicated) {
		IConsolePrint(CC_WARNING, "{}", line);
	} else {
		NetworkAddChatMessage(TextColour::Yellow, _settings_client.gui.network_chat_timeout * 4, line);
	}
}

/* ---- The line in the main menu ---- */

static bool _news_seen;    ///< Whether the player has looked at what is new after an update.
static bool _failure_seen; ///< Whether the player has looked at what became of a version that did not start.

/** What the main menu says about the versions of the game. */
enum class NewVersionLine : uint8_t {
	None,   ///< There is nothing to say.
	News,   ///< The new version was put in its place just now.
	Failed, ///< It did not start, so the one before is back.
	Offer,  ///< There is a new version.
};

/** Get what the main menu has to say. */
static NewVersionLine GetNewVersionLineKind()
{
	if (!_game_updates.IsActive()) return NewVersionLine::None;
	if (_game_updates.WasUpdated() && !_news_seen) return NewVersionLine::News;
	if (!_game_updates.GetFailedVersion().empty() && !_failure_seen) return NewVersionLine::Failed;
	if (_game_updates.IsOfferNews()) return NewVersionLine::Offer;
	return NewVersionLine::None;
}

/** Does the main menu say something about the versions of the game? */
bool HasNewVersionLine()
{
	return GetNewVersionLineKind() != NewVersionLine::None;
}

/** Get what the main menu says about the versions of the game, in two lines. */
std::string GetNewVersionLine()
{
	switch (GetNewVersionLineKind()) {
		case NewVersionLine::News: return GetString(STR_GAME_FILES_MENU_NEWS, GetOwnVersion());
		case NewVersionLine::Failed: return GetString(STR_GAME_FILES_MENU_FAILED, _game_updates.GetFailedVersion(), GetOwnVersion());
		case NewVersionLine::Offer:
			/* A version that this program cannot fetch by itself has no size that would matter here. */
			if (_game_updates.GetOfferBytes() == 0) return GetString(STR_GAME_FILES_MENU_OFFER_PAGE, _game_updates.GetOffer()->version.name);
			return GetString(STR_GAME_FILES_MENU_OFFER, _game_updates.GetOffer()->version.name, GetFetchText(_game_updates.GetOfferBytes()));
		default: return {};
	}
}

/**
 * Draw the line of the main menu about the versions of the game.
 * @param r Its place.
 * @param second_line The room that its second line takes.
 */
void DrawNewVersionLine(const Rect &r, int second_line)
{
	const NewVersionLine kind = GetNewVersionLineKind();
	const bool offer = kind == NewVersionLine::Offer;
	DrawRoundedBox(r, offer ? Colour{255, 252, 246} : Colour{250, 243, 230}, {214, 146, 34}, offer ? GetLightLineWidth() : GetLightHairWidth(), GetLightRadius());
	DrawImageAndText(r, SPR_EMPTY, TextColour::Black, GetNewVersionLine(), {AlignmentH::Start, AlignmentV::Middle}, FontSize::Menu);

	/* The mark is as large as the pictures of the other buttons, and stands above them. */
	const Rect inside = r.Shrink(WidgetDimensions::scaled.framerect);
	const int room = inside.Height() - second_line;
	const int size = room * 7 / 10;
	const Rect place = inside.WithWidth(room, _current_text_dir == TD_RTL);
	DrawFileMark(place.left + (room - size) / 2, inside.top + (inside.Height() - size) / 2, size, offer ? FileMark::New : kind == NewVersionLine::News ? FileMark::Right : FileMark::Question);
}

/** Somebody has clicked on the line of the main menu. */
void ClickNewVersionLine()
{
	const NewVersionLine kind = GetNewVersionLineKind();
	if (kind == NewVersionLine::None) return;
	CloseWindowByClass(WindowClass::GameFiles);
	switch (kind) {
		case NewVersionLine::News:
			_news_seen = true;
			ShowFilesWindow(FilesTopic::News);
			break;

		case NewVersionLine::Failed:
			_failure_seen = true;
			ShowFilesWindow(FilesTopic::Failed);
			break;

		default:
			ShowFilesWindow(FilesTopic::Update);
			break;
	}
}

/** What was found out changes the main menu, and a host may have said which version it has. */
static const IntervalTimer<TimerWindow> _game_updates_interval{TimerWindow::TPeriod(200), [](auto) {
	if (!_game_updates.IsActive() || _game_mode != GameMode::Menu) return;

	static std::string _said;
	if (std::string line = GetNewVersionLine(); line != _said) {
		_said = std::move(line);
		RefreshMainMenu();
	}

	const auto *window = static_cast<const FilesWindow *>(FindWindowByClass(WindowClass::GameFiles));
	if (_host.revision.empty() && !_host.address.empty() && window != nullptr && window->IsAbout(FilesTopic::Join)) {
		for (const auto &item : _network_game_list) {
			if (item->connection_string != _host.address || item->info.server_revision.empty()) continue;
			if (CompareWithHost(item->info.server_revision).has_value()) {
				_host.revision = item->info.server_revision;
				_host.game = item->info.server_name;
			} else {
				/* It is no version of this edition, or the very same one: nothing that we know helps. */
				_host = {};
				CloseWindowByClass(WindowClass::GameFiles); // From here on there is no window.
				ShowErrorMessage(GetEncodedString(STR_NETWORK_ERROR_WRONG_REVISION), {}, WarningLevel::Critical);
			}
			break;
		}
	}

	/* The new version has been put in its place, and the player wanted to join a game with it. */
	if (!_game_updates.join.empty() && _game_updates.WasUpdated() && _game_updates.GetStep() != UpdateStep::Decided && _switch_mode == SwitchMode::None) {
		NetworkClientConnectGame(std::exchange(_game_updates.join, {}), COMPANY_SPECTATOR);
	}
}};

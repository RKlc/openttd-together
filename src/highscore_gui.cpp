/*
 * This file is part of OpenTTD.
 * OpenTTD is free software; you can redistribute it and/or modify it under the terms of the GNU General Public License as published by the Free Software Foundation, version 2.
 * OpenTTD is distributed in the hope that it will be useful, but WITHOUT ANY WARRANTY; without even the implied warranty of MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.
 * See the GNU General Public License for more details. You should have received a copy of the GNU General Public License along with OpenTTD. If not, see <https://www.gnu.org/licenses/old-licenses/gpl-2.0>.
 */

/** @file highscore_gui.cpp Definition of the HighScore and EndGame windows. */

#include "stdafx.h"
#include "highscore.h"
#include "gfx_func.h"
#include "table/sprites.h"
#include "window_gui.h"
#include "window_func.h"
#include "network/network.h"
#include "command_func.h"
#include "company_func.h"
#include "company_base.h"
#include "strings_func.h"
#include "hotkeys.h"
#include "zoom_func.h"
#include "misc_cmd.h"
#include "blitter/factory.hpp"
#include "company_manager_face.h"
#include "painted_face_drawing.h"
#include "core/backup_type.hpp"
#include "core/format.hpp"
#include "core/utf8.hpp"
#include "date_func.h"
#include "fontcache.h"
#include "light_look.h"
#include "newspaper.h"
#include "station_base.h"
#include "town.h"
#include "toolbar_icons.h"
#include "vehicle_type.h"
#include "viewport_func.h"

#include "widgets/highscore_widget.h"

#include "table/control_codes.h"
#include "table/strings.h"

#include "safeguards.h"

struct EndGameHighScoreBaseWindow : Window {
	SpriteID background_img{};
	int8_t rank = 0;

	EndGameHighScoreBaseWindow(WindowDesc &desc) : Window(desc)
	{
		this->InitNested();
		this->flags.Reset(WindowFlag::WhiteBorder);
		ResizeWindow(this, _screen.width - this->width, _screen.height - this->height);
	}

	/** Always draw a maximized window and within it the centered background. */
	void SetupHighScoreEndWindow()
	{
		/* Resize window to "full-screen". */
		if (this->width != _screen.width || this->height != _screen.height) ResizeWindow(this, _screen.width - this->width, _screen.height - this->height);

		this->DrawWidgets();

		/* Fill with the appropriate background colour instead of leaving default window colour */
		GfxFillRect(Rect{0, 0, this->width, this->height}, PixelColour{105}, FillRectMode::Opaque);

		/* Standard background slices are 50 pixels high, but it's designed
		 * for 480 pixels total. 96% of 500 is 480. */
		Dimension dim = GetSpriteSize(this->background_img);
		auto total_height = dim.height * 96 / 10;
		Point pt = this->GetTopLeft(dim.width, total_height);

		/* Original graphics contain some transparency, which assumes a black background. */
		GfxFillRect(pt.x, pt.y, pt.x + dim.width - 1, pt.y + total_height - 1, PC_BLACK);

		/* Center Highscore/Endscreen background */
		for (uint i = 0; i < 10; i++) { // the image is split into 10 50px high parts
			DrawSprite(this->background_img + i, PAL_NONE, pt.x, pt.y + (i * dim.height));
		}
	}

	/**
	 * Return the coordinate of the screen such that a window of a given size is centered at the screen.
	 * @param width The width of the image.
	 * @param height The height of the image.
	 * @return The top left coordinate.
	 */
	Point GetTopLeft(int width, int height)
	{
		return {std::max(0, (_screen.width / 2) - (width / 2)), std::max(0, (_screen.height / 2) - (height / 2))};
	}

	void OnClick([[maybe_unused]] Point pt, [[maybe_unused]] WidgetID widget, [[maybe_unused]] int click_count) override
	{
		this->Close();
	}

	EventState OnKeyPress(char32_t key, uint16_t keycode) override
	{
		/* All keys are 'handled' by this window but we want to make
		 * sure that 'quit' still works correctly. Not handling the
		 * quit key is enough so the main toolbar can handle it. */
		if (IsQuitKey(keycode)) return EventState::NotHandled;

		switch (keycode) {
			/* Keys for telling we want to go on */
			case WKC_RETURN:
			case WKC_ESC:
			case WKC_SPACE:
				this->Close();
				return EventState::Handled;

			default:
				/* We want to handle all keys; we don't want windows in
				 * the background to open. Especially the ones that do
				 * locate themselves based on the status-/toolbars. */
				return EventState::Handled;
		}
	}
};

/** End game window shown at the end of the game */
struct EndGameWindow : EndGameHighScoreBaseWindow {
	EndGameWindow(WindowDesc &desc) : EndGameHighScoreBaseWindow(desc)
	{
		/* Pause in single-player to have a look at the highscore at your own leisure */
		if (!_networking) Command<Commands::Pause>::Post(PauseMode::Normal, true);

		this->background_img = SPR_TYCOON_IMG1_BEGIN;

		if (_local_company != COMPANY_SPECTATOR) {
			const Company *c = Company::Get(_local_company);
			if (c->old_economy[0].performance_history == SCORE_MAX) {
				this->background_img = SPR_TYCOON_IMG2_BEGIN;
			}
		}

		/* In a network game show the endscores of the custom difficulty 'network' which is
		 * a TOP5 of that game, and not an all-time TOP5. */
		if (_networking) {
			this->window_number = SP_MULTIPLAYER;
			this->rank = SaveHighScoreValueNetwork();
		} else {
			/* in singleplayer mode _local company is always valid */
			const Company *c = Company::Get(_local_company);
			this->window_number = SP_CUSTOM;
			this->rank = SaveHighScoreValue(c);
		}

		MarkWholeScreenDirty();
	}

	void Close([[maybe_unused]] int data = 0) override
	{
		if (!_networking) Command<Commands::Pause>::Post(PauseMode::Normal, false); // unpause
		if (_game_mode != GameMode::Menu && !_exit_game) ShowHighscoreTable(this->window_number, this->rank);
		this->EndGameHighScoreBaseWindow::Close();
	}

	void OnPaint() override
	{
		this->SetupHighScoreEndWindow();
		Point pt = this->GetTopLeft(ScaleSpriteTrad(640), ScaleSpriteTrad(480));

		const Company *c = Company::GetIfValid(_local_company);
		if (c == nullptr) return;

		/* We need to get performance from last year because the image is shown
		 * at the start of the new year when these things have already been copied */
		if (this->background_img == SPR_TYCOON_IMG2_BEGIN) { // Tycoon of the century \o/
			DrawStringMultiLine(pt.x + ScaleSpriteTrad(15), pt.x + ScaleSpriteTrad(640) - ScaleSpriteTrad(25), pt.y + ScaleSpriteTrad(90), pt.y + ScaleSpriteTrad(160),
					GetString(STR_HIGHSCORE_PRESIDENT_OF_COMPANY_ACHIEVES_STATUS, c->index, c->index, EndGameGetPerformanceTitleFromValue(c->old_economy[0].performance_history)),
					TextColour::FromString, {AlignmentH::Centre, AlignmentV::Middle});
		} else {
			DrawStringMultiLine(pt.x + ScaleSpriteTrad(36), pt.x + ScaleSpriteTrad(640), pt.y + ScaleSpriteTrad(140), pt.y + ScaleSpriteTrad(206),
					GetString(STR_HIGHSCORE_COMPANY_ACHIEVES_STATUS, c->index, EndGameGetPerformanceTitleFromValue(c->old_economy[0].performance_history)),
					TextColour::FromString, {AlignmentH::Centre, AlignmentV::Middle});
		}
	}
};

struct HighScoreWindow : EndGameHighScoreBaseWindow {
	bool game_paused_by_player = false; ///< True if the game was paused by the player when the highscore window was opened.

	HighScoreWindow(WindowDesc &desc, int difficulty, int8_t ranking) : EndGameHighScoreBaseWindow(desc)
	{
		/* pause game to show the chart */
		this->game_paused_by_player = _pause_mode == PauseMode::Normal;
		if (!_networking && !this->game_paused_by_player) Command<Commands::Pause>::Post(PauseMode::Normal, true);

		/* Close all always on-top windows to get a clean screen */
		if (_game_mode != GameMode::Menu) HideVitalWindows();

		MarkWholeScreenDirty();
		this->window_number = difficulty; // show highscore chart for difficulty...
		this->background_img = SPR_HIGHSCORE_CHART_BEGIN; // which background to show
		this->rank = ranking;
	}

	void Close([[maybe_unused]] int data = 0) override
	{
		if (_game_mode != GameMode::Menu && !_exit_game) ShowVitalWindows();

		if (!_networking && !this->game_paused_by_player) Command<Commands::Pause>::Post(PauseMode::Normal, false); // unpause

		this->EndGameHighScoreBaseWindow::Close();
	}

	void OnPaint() override
	{
		const auto &hs = _highscore_table[this->window_number];

		this->SetupHighScoreEndWindow();
		Point pt = this->GetTopLeft(ScaleSpriteTrad(640), ScaleSpriteTrad(480));

		/* Draw the title. */
		DrawStringMultiLine(pt.x + ScaleSpriteTrad(70), pt.x + ScaleSpriteTrad(570), pt.y, pt.y + ScaleSpriteTrad(140), STR_HIGHSCORE_TOP_COMPANIES, TextColour::FromString, {AlignmentH::Centre, AlignmentV::Middle});

		/* Draw Highscore peepz */
		for (uint8_t i = 0; i < ClampTo<uint8_t>(hs.size()); i++) {
			DrawString(pt.x + ScaleSpriteTrad(40), pt.x + ScaleSpriteTrad(600), pt.y + ScaleSpriteTrad(140 + i * 55),
					GetString(STR_HIGHSCORE_POSITION, i + 1));

			if (!hs[i].name.empty()) {
				TextColour colour = (this->rank == i) ? TextColour::Red : TextColour::Black; // draw new highscore in red

				DrawString(pt.x + ScaleSpriteTrad(71), pt.x + ScaleSpriteTrad(569), pt.y + ScaleSpriteTrad(140 + i * 55),
						GetString(STR_JUST_BIG_RAW_STRING, hs[i].name), colour);
				DrawString(pt.x + ScaleSpriteTrad(71), pt.x + ScaleSpriteTrad(569), pt.y + ScaleSpriteTrad(140) + GetCharacterHeight(FontSize::Large) + ScaleSpriteTrad(i * 55),
						GetString(STR_HIGHSCORE_STATS, hs[i].title, hs[i].score), colour);
			}
		}
	}
};

/**
 * The last page of a game in the light look: the front page of the newspaper, with a photograph of the place where the headquarters of the company stand, its manager, and its figures.
 * It lies on a darker still of what was on the screen before.
 */
struct LastPageWindow : EndGameWindow {
	static constexpr int PAGE_WIDTH = 674;    ///< Width of the page at the normal size of the interface.
	static constexpr int PAGE_MARGIN = 19;    ///< Room at the left and at the right of the page.
	static constexpr int PAGE_BOTTOM = 16;    ///< Room at the bottom of the page.
	static constexpr int PHOTO_HEIGHT = 297;  ///< Height of the photograph.
	static constexpr int LEAST_PHOTO = 60;    ///< It never becomes lower than this, however small the screen is.
	static constexpr int FIGURES_WIDTH = 189; ///< Width of the box with the figures, unless they need more.
	static constexpr int FIGURES_MARGIN = 11; ///< Room at the left and at the right of the figures.
	static constexpr int NAME_SIZE = 38;      ///< Size of the letters of the name of the newspaper.
	static constexpr int HEADLINE_SIZE = 26;  ///< Size of the letters of the headline.
	static constexpr uint DARKER = 55;        ///< How bright the still behind the page is, in percent.
	static constexpr Colour ROW_LINE{213, 203, 176}; ///< Line between two figures.

	/** Text in large letters, and as plain text for a font that cannot draw them. */
	struct LargeText {
		std::vector<LargeLine> lines{}; ///< The lines. Nothing if the font cannot draw them.
		std::string text{};             ///< The same as plain text.
		int size = 0;                   ///< Size of the letters in pixels.
		int height = 0;                 ///< Height of a line in pixels.

		/** Get the height of all lines. */
		int GetHeight() const
		{
			return this->height * static_cast<int>(std::max<size_t>(1, this->lines.size()));
		}
	};

	Dimension screen{};                ///< The size of the screen that everything has been prepared for.
	std::vector<Colour> still{};       ///< What was on the screen before, darker. Row by row.
	std::vector<Colour> photograph{};  ///< The photograph. Row by row.
	Rect page{};                       ///< Place of the page.
	Rect photo{};                      ///< Place of the photograph, with the line around it.
	Rect figures{};                    ///< Place of the box with the figures.
	LargeText name{};                  ///< The name of the newspaper.
	LargeText headline{};              ///< The headline.

	LastPageWindow(WindowDesc &desc) : EndGameWindow(desc) {}

	/**
	 * Decide what the photograph shows: the headquarters, or the first station of the company, or the largest town.
	 * @return The place, and what it says below the photograph.
	 */
	static std::pair<TileIndex, std::string> FindPlace()
	{
		const Company *c = Company::Get(_local_company);
		auto began_at = [](TileIndex tile) {
			const Town *town = ClosestTownFromTile(tile, UINT_MAX);
			return std::make_pair(tile, town == nullptr ? std::string{} : GetString(STR_LAST_PAGE_PLACE, town->index));
		};
		if (IsValidTile(c->location_of_HQ)) return began_at(c->location_of_HQ);
		for (const Station *st : Station::Iterate()) {
			if (st->owner == c->index) return began_at(st->xy);
		}

		const Town *largest = nullptr;
		for (const Town *t : Town::Iterate()) {
			if (largest == nullptr || t->cache.population > largest->cache.population) largest = t;
		}
		if (largest == nullptr) return {TileXY(Map::SizeX() / 2, Map::SizeY() / 2), {}};
		return {largest->xy, GetString(STR_TOWN_NAME, largest->index)};
	}

	/**
	 * Get a text without the codes for colours and sizes.
	 * @param str The text.
	 * @return The letters of it.
	 */
	static std::string GetPlainText(std::string_view str)
	{
		format_buffer plain;
		for (char32_t c : Utf8View(str)) {
			if (IsPrintable(c) && !IsTextDirectionChar(c) && (c < SCC_CONTROL_START || c > SCC_SPRITE_END)) plain.push_back_utf8(c);
		}
		return plain.to_string();
	}

	/**
	 * Prepare a text in large letters. A line that is too long goes on in the next one, or gets smaller letters.
	 * @param str The text.
	 * @param size Size of the letters in pixels.
	 * @param width The room for a line in pixels.
	 * @param most The most lines there may be.
	 * @return The text.
	 */
	static LargeText MakeLargeText(std::string_view str, int size, int width, uint most)
	{
		LargeText result;
		result.text = GetPlainText(str);
		result.height = GetCharacterHeight(FontSize::Large);
		if (_current_text_dir == TD_RTL) return result;

		FontCache *font = FontCache::Get(FontSize::Large);
		for (; size > GetCharacterHeight(FontSize::Large) / 2; size -= std::max(1, size / 12)) {
			std::vector<LargeLine> lines;
			std::string_view rest = result.text;
			while (!rest.empty() && lines.size() < most) {
				/* As many words as there is room for. */
				size_t end = rest.size();
				std::optional<LargeLine> line = font->DrawLargeLine(rest, size);
				while (line.has_value() && line->width > width) {
					const size_t space = rest.substr(0, end).rfind(' ');
					if (space == std::string_view::npos || space == 0) break;
					end = space;
					line = font->DrawLargeLine(rest.substr(0, end), size);
				}
				if (!line.has_value()) return result;
				if (line->width > width) break;
				lines.push_back(std::move(*line));
				rest = rest.substr(std::min(rest.size(), end + 1));
			}
			if (!rest.empty()) continue;
			result.lines = std::move(lines);
			result.size = size;
			result.height = size * 6 / 5;
			return result;
		}
		return result;
	}

	/**
	 * Draw a text in large letters, each line in the middle.
	 * @param left Left end of the room.
	 * @param right Right end of the room.
	 * @param top Top of the first line.
	 * @param text The text.
	 */
	static void DrawLargeText(int left, int right, int top, const LargeText &text)
	{
		if (text.lines.empty()) {
			DrawString(left, right, top, text.text, TextColour::Black, {AlignmentH::Centre, AlignmentV::Top}, false, FontSize::Large);
			return;
		}
		for (const LargeLine &line : text.lines) {
			const int x = (left + right + 1 - line.width) / 2;
			const int y = top + text.size - line.baseline;
			GfxBlendRect({x, y, x + line.width - 1, y + line.height - 1}, LIGHT_INK, line.cover.data());
			top += text.height;
		}
	}

	/** Get the height of the date with the two lines around it. */
	static int GetDateHeight()
	{
		return GetCharacterHeight(FontSize::Normal) + ScaleGUITrad(8);
	}

	/** Find the place for everything on the screen as large as it is now. */
	void Arrange()
	{
		if (this->width != _screen.width || this->height != _screen.height) ResizeWindow(this, _screen.width - this->width, _screen.height - this->height);

		const Company *c = Company::Get(_local_company);
		const int margin = ScaleGUITrad(PAGE_MARGIN);
		const int page_width = std::min(ScaleGUITrad(PAGE_WIDTH), this->width - ScaleGUITrad(8));
		const int inner = page_width - 2 * margin;

		const int score = c->old_economy[0].performance_history;
		const StringID title = EndGameGetPerformanceTitleFromValue(score);
		this->name = MakeLargeText(GetNewspaperName(), ScaleGUITrad(NAME_SIZE), inner, 1);
		this->headline = MakeLargeText(score == SCORE_MAX ? GetString(STR_HIGHSCORE_PRESIDENT_OF_COMPANY_ACHIEVES_STATUS, c->index, c->index, title) : GetString(STR_HIGHSCORE_COMPANY_ACHIEVES_STATUS, c->index, title),
				ScaleGUITrad(HEADLINE_SIZE), inner, 2);

		const int above = ScaleGUITrad(6) + this->name.GetHeight() + ScaleGUITrad(6) + GetDateHeight() + ScaleGUITrad(6) + this->headline.GetHeight() + ScaleGUITrad(11);
		const int below = ScaleGUITrad(3) + GetCharacterHeight(FontSize::Normal) + ScaleGUITrad(PAGE_BOTTOM);
		const int photo_height = Clamp(this->height - ScaleGUITrad(8) - above - below, ScaleGUITrad(LEAST_PHOTO), ScaleGUITrad(PHOTO_HEIGHT));

		this->page.left = (this->width - page_width) / 2;
		this->page.top = std::max(0, (this->height - above - photo_height - below) / 2);
		this->page.right = this->page.left + page_width - 1;
		this->page.bottom = this->page.top + above + photo_height + below - 1;

		/* No figure is ever cut off: rather the photograph becomes a little narrower. */
		int figures_width = ScaleGUITrad(FIGURES_WIDTH);
		for (const auto &[label, value] : GetFigures(c)) {
			figures_width = std::max<int>(figures_width, GetStringBoundingBox(label).width + GetStringBoundingBox(value).width + ScaleGUITrad(10) + 2 * ScaleGUITrad(FIGURES_MARGIN));
		}
		figures_width = std::min(figures_width, inner / 2);
		this->figures = {this->page.right - margin - figures_width + 1, this->page.top + above, this->page.right - margin, this->page.bottom - ScaleGUITrad(PAGE_BOTTOM)};
		this->photo = {this->page.left + margin, this->page.top + above, this->figures.left - ScaleGUITrad(16) - 1, this->page.top + above + photo_height - 1};
	}

	/**
	 * Copy a part of the screen.
	 * @param r The part.
	 * @param percent How bright it becomes.
	 * @return The pixels, row by row.
	 */
	static std::vector<Colour> CopyScreen(const Rect &r, uint percent)
	{
		ViewportDoDrawProcessAllPending(); // Other threads may still draw the world.

		Blitter *blitter = BlitterFactory::GetCurrentBlitter();
		std::vector<Colour> pixels;
		pixels.reserve(static_cast<size_t>(r.Width()) * r.Height());
		for (int y = r.top; y <= r.bottom; y++) {
			for (int x = r.left; x <= r.right; x++) {
				const Colour seen = blitter->GetPixel32(_screen.dst_ptr, x, y);
				pixels.emplace_back(seen.r * percent / 100, seen.g * percent / 100, seen.b * percent / 100);
			}
		}
		return pixels;
	}

	/**
	 * Get the date as a newspaper writes it, with the day of the week.
	 * @param day The day.
	 * @return The date.
	 */
	static std::string GetDateString(CalTime::Date day)
	{
		static constexpr int DAYS_IN_WEEK = 7;
		static constexpr int FIRST_WEEKDAY = 5; // The calendar begins with a Saturday.
		const CalTime::YearMonthDay ymd = CalTime::ConvertDateToYMD(day);
		return GetString(STR_LAST_PAGE_DATE, STR_WEEKDAY_MONDAY + (day.base() + FIRST_WEEKDAY) % DAYS_IN_WEEK, STR_DAY_NUMBER_1ST + ymd.day - 1, STR_MONTH_JAN + ymd.month, ymd.year);
	}

	/** Get the number of quarters in the year that has just ended. With a clock of its own, a year of the calendar has any length. */
	static uint GetQuartersOfYear()
	{
		static constexpr uint MINUTES_IN_QUARTER = 3;
		if (!EconTime::UsingWallclockUnits()) return 4;
		return std::max<uint>(1, _settings_game.economy.minutes_per_calendar_year / MINUTES_IN_QUARTER);
	}

	/** Get the last day of the game, the one before today. */
	static CalTime::Date GetLastDay()
	{
		return CalTime::CurDate() - 1;
	}

	/**
	 * Get the figures of a company.
	 * @param c The company.
	 * @return Each with its name.
	 */
	static std::vector<std::pair<std::string, std::string>> GetFigures(const Company *c)
	{
		std::vector<std::pair<std::string, std::string>> rows;
		rows.emplace_back(GetString(STR_LAST_PAGE_PERFORMANCE), GetString(STR_JUST_COMMA, c->old_economy[0].performance_history));
		rows.emplace_back(GetString(STR_LAST_PAGE_COMPANY_VALUE), GetString(STR_JUST_CURRENCY_LONG, c->old_economy[0].company_value));
		if (const uint quarters = GetQuartersOfYear(); quarters <= c->old_economy.size()) {
			Money income = 0;
			for (uint i = 0; i < std::min<uint>(quarters, c->num_valid_stat_ent); i++) income += c->old_economy[i].income;
			rows.emplace_back(GetString(STR_LAST_PAGE_INCOME, CalTime::ConvertDateToYMD(GetLastDay()).year), GetString(STR_JUST_CURRENCY_LONG, income));
		}
		for (VehicleType type = VehicleType::Begin; type != VehicleType::CompanyEnd; type++) {
			rows.emplace_back(GetString(STR_VEHICLE_TYPE_TRAINS + to_underlying(type)), GetString(STR_JUST_COMMA, c->group_all[type].num_vehicle));
		}
		return rows;
	}

	/**
	 * Draw the box with the manager and the figures of the company.
	 * @param c The company.
	 */
	void DrawFigures(const Company *c) const
	{
		DrawRoundedBox(this->figures, NEWSPAPER_PANEL, NEWSPAPER_LINE, GetLightHairWidth(), GetLightRadius());

		const bool rtl = _current_text_dir == TD_RTL;
		const std::vector<std::pair<std::string, std::string>> rows = GetFigures(c);
		Rect r = this->figures.Shrink(ScaleGUITrad(FIGURES_MARGIN), ScaleGUITrad(10));
		const int row = GetCharacterHeight(FontSize::Normal) + ScaleGUITrad(6);
		const int table = static_cast<int>(rows.size() + 1) * row;

		/* The manager, if there is room above the figures. */
		const Dimension face = ArePaintedFacesUsed() ? GetCompanyManagerFaceSize() : GetSpriteSize(SPR_GRADIENT);
		const int face_width = static_cast<int>(face.width);
		const int face_height = static_cast<int>(face.height);
		if (r.Height() >= table + face_height) {
			DrawCompanyManagerFace(c->face, c->colour, r.WithWidth(face_width, rtl).WithHeight(face_height));
			DrawStringMultiLine(r.WithHeight(face_height).Indent(face_width + ScaleGUITrad(9), rtl), GetPlainManager(c), TextColour::Black, {AlignmentH::Start, AlignmentV::Middle});
			r.top += face_height + std::min(ScaleGUITrad(8), r.Height() - table - face_height);
		}

		DrawString(r.left, r.right, r.top, STR_LAST_PAGE_FIGURES, TextColour::Black, {AlignmentH::Centre, AlignmentV::Top});
		r.top += row;
		for (const auto &[label, value] : rows) {
			if (r.top + row > this->figures.bottom) break;
			GfxBlendRect({r.left, r.top, r.right, r.top + GetLightHairWidth() - 1}, ROW_LINE);
			const int y = CentreBounds(r.top + GetLightHairWidth(), r.top + row - 1, GetCharacterHeight(FontSize::Normal));
			const int end = DrawString(r.left, r.right, y, label, TextColour::Black);
			DrawString(rtl ? r.left : end + ScaleGUITrad(2), rtl ? end - ScaleGUITrad(2) : r.right, y, value, TextColour::Black, {AlignmentH::End, AlignmentV::Top});
			r.top += row;
		}
	}

	/** Get the name of the manager, and what the manager is, without the colours that they have in the window of the company. */
	static std::string GetPlainManager(const Company *c)
	{
		format_buffer text;
		const std::string title = GetString(STR_COMPANY_VIEW_PRESIDENT_MANAGER_TITLE, c->index);
		for (char32_t ch : Utf8View(title)) {
			if (ch < SCC_BLUE || ch > SCC_BLACK) text.push_back_utf8(ch);
		}
		return text.to_string();
	}

	void Close([[maybe_unused]] int data = 0) override
	{
		if (_game_mode != GameMode::Menu && !_exit_game) ShowVitalWindows(); // The table that comes next leaves them where they are.
		this->EndGameWindow::Close();
	}

	void OnPaint() override
	{
		const Company *c = Company::GetIfValid(_local_company);
		if (c == nullptr) return;

		if (this->screen.width != static_cast<uint>(_screen.width) || this->screen.height != static_cast<uint>(_screen.height)) {
			const bool first = this->still.empty();
			this->Arrange();
			this->screen = {static_cast<uint>(this->width), static_cast<uint>(this->height)};
			if (first) {
				this->still = CopyScreen({0, 0, this->width - 1, this->height - 1}, DARKER);
			} else {
				/* The screen has another size by now, and nothing is on it but this window. */
				this->still.assign(static_cast<size_t>(this->width) * this->height, Colour(44, 52, 34));
			}

			const Rect r = this->photo.Shrink(GetLightHairWidth());
			this->photograph = PhotographMap(FindPlace().first, r.Width(), r.Height(), ScaleZoomGUI(ZoomLevel::News));
		}

		AutoRestoreBackup light_ground(_light_ground, true);
		DrawPixels({0, 0, this->width - 1, this->height - 1}, this->still);
		DrawRoundedBox(this->page, NEWSPAPER_GROUND, NEWSPAPER_EDGE, GetLightLineWidth(), GetLightRadius());

		const int left = this->page.left + ScaleGUITrad(PAGE_MARGIN);
		const int right = this->page.right - ScaleGUITrad(PAGE_MARGIN);
		int y = this->page.top + ScaleGUITrad(6);
		DrawLargeText(left, right, y, this->name);
		y += this->name.GetHeight() + ScaleGUITrad(6);

		/* The day that has just ended, between two lines. */
		GfxBlendRect({left, y, right, y + GetLightHairWidth() - 1}, NEWSPAPER_LINE);
		DrawString(left, right, CentreBounds(y, y + GetDateHeight() - 1, GetCharacterHeight(FontSize::Normal)), GetDateString(GetLastDay()), TextColour::Black, {AlignmentH::Centre, AlignmentV::Top});
		y += GetDateHeight();
		GfxBlendRect({left, y - GetLightHairWidth(), right, y - 1}, NEWSPAPER_LINE);
		DrawLargeText(left, right, y + ScaleGUITrad(6), this->headline);

		DrawPixels(this->photo.Shrink(GetLightHairWidth()), this->photograph);
		DrawRoundedFrame(this->photo, NEWSPAPER_LINE, GetLightHairWidth(), 0);
		DrawString(this->photo.left, this->photo.right, this->photo.bottom + 1 + ScaleGUITrad(3), FindPlace().second, TextColour::Gold);
		this->DrawFigures(c);

		DrawSprite(SPR_CLOSEBOX, to_underlying(TextColour::Black) | (1U << PALETTE_TEXT_RECOLOUR), this->page.left + ScaleGUITrad(8), this->page.top + ScaleGUITrad(8));
	}
};

/** The best companies in a window like all others. It belongs to the light look, and the game goes on behind it. */
struct TopCompaniesWindow : Window {
	static constexpr int TABLE_WIDTH = 574;  ///< Width of the table at the normal size of the interface.
	static constexpr int ROW_HEIGHT = 59;    ///< Height of a row.
	static constexpr int ROW_MARGIN = 8;     ///< Room at both ends of a row.
	static constexpr int CUP_WIDTH = 53;     ///< Width of the column with the cups and the numbers.
	static constexpr int CUP_SIZE = 46;      ///< Size of a cup.
	static constexpr int NUMBER_SIZE = 26;   ///< Size of the circle with a number.
	static constexpr int SCORE_WIDTH = 143;  ///< Width of the score, and of the bar below it.
	static constexpr int BAR_HEIGHT = 7;     ///< Height of the bar.
	static constexpr Colour OWN_ROW{255, 224, 154};       ///< Ground of the own row.
	static constexpr Colour ROW_LINE{213, 198, 171};      ///< Line between two rows.
	static constexpr Colour BAR_GROUND{216, 201, 173};    ///< The points that are missing.
	static constexpr Colour BAR_TOP{255, 214, 122};       ///< The points that somebody has, at the top of the bar.
	static constexpr Colour BAR_BOTTOM{237, 165, 33};     ///< The same at the bottom.
	static constexpr Colour NUMBER_GROUND{246, 239, 226}; ///< Ground of the number of a row without a cup.
	static constexpr Colour NUMBER_LINE{203, 183, 143};   ///< Line around it.

	const int8_t rank; ///< The row of the own company when it has just come into the table, or -1.
	std::array<PicturePixels, 3> cups{}; ///< A golden, a silver and a bronze cup.

	TopCompaniesWindow(WindowDesc &desc, int difficulty, int8_t rank) : Window(desc), rank(rank)
	{
		this->InitNested(difficulty);
	}

	void OnInit() override
	{
		const PicturePixels cup = ReadPicture(GetSharpIcon(ToolbarIcon::League, ScaleGUITrad(CUP_SIZE)));
		this->cups = {cup, MakeCupOf(cup, Colour(135, 142, 154), Colour(240, 240, 245)), MakeCupOf(cup, Colour(148, 85, 46), Colour(246, 193, 142))};
	}

	/**
	 * Make a cup of another metal out of the golden one. What has no colour, such as its foot, stays as it is.
	 * @param cup The golden cup.
	 * @param dark The colour of its dark places.
	 * @param bright The colour of its bright places.
	 * @return The cup.
	 */
	static PicturePixels MakeCupOf(PicturePixels cup, Colour dark, Colour bright)
	{
		static constexpr int DARK_GOLD = 94;
		static constexpr int BRIGHT_GOLD = 238;
		static constexpr int LEAST_COLOUR = 25;
		static constexpr int FULL_COLOUR = 60;

		for (Colour &c : cup.pixels) {
			const int most = std::max({c.r, c.g, c.b});
			const int metal = Clamp(most - std::min({c.r, c.g, c.b}) - LEAST_COLOUR, 0, FULL_COLOUR - LEAST_COLOUR);
			if (c.a == 0 || metal == 0) continue;
			auto mix = [&](uint8_t own, uint8_t from, uint8_t to) {
				const int other = from + (to - from) * (most - DARK_GOLD) / (BRIGHT_GOLD - DARK_GOLD);
				return ClampTo<uint8_t>(own + (other - own) * metal / (FULL_COLOUR - LEAST_COLOUR));
			};
			c = Colour(mix(c.r, dark.r, bright.r), mix(c.g, dark.g, bright.g), mix(c.b, dark.b, bright.b), c.a);
		}
		return cup;
	}

	/** Get the height of a row in pixels. */
	static int GetRowHeight()
	{
		return std::max(ScaleGUITrad(ROW_HEIGHT), GetCharacterHeight(FontSize::Large) + GetCharacterHeight(FontSize::Normal) + ScaleGUITrad(8));
	}

	/**
	 * Get the name of the company, and what stands below it: its manager, and what the points have made of the manager.
	 * @param entry The row of the table, which keeps the manager and the company as one text.
	 * @return Both texts.
	 */
	static std::pair<std::string, std::string> GetNames(const HighScore &entry)
	{
		for (std::string_view between : {", ", "、", "，"}) {
			const size_t pos = entry.name.find(between);
			if (pos != std::string::npos) return {entry.name.substr(pos + between.size()), GetString(STR_TOP_COMPANIES_MANAGER, entry.name.substr(0, pos), entry.title)};
		}
		return {entry.name, GetString(entry.title)};
	}

	std::string GetWidgetString(WidgetID widget, StringID stringid) const override
	{
		if (widget == WID_H_CAPTION) return LastPageWindow::GetPlainText(GetString(STR_HIGHSCORE_TOP_COMPANIES));
		return this->Window::GetWidgetString(widget, stringid);
	}

	void UpdateWidgetSize(WidgetID widget, Dimension &size, [[maybe_unused]] const Dimension &padding, [[maybe_unused]] Dimension &fill, [[maybe_unused]] Dimension &resize) override
	{
		if (widget != WID_H_TABLE) return;
		size.width = std::max(1, std::min(ScaleGUITrad(TABLE_WIDTH), _screen.width - ScaleGUITrad(30)));
		size.height = GetRowHeight() * static_cast<int>(std::tuple_size_v<HighScores>);
	}

	void DrawWidget(const Rect &r, WidgetID widget) const override
	{
		if (widget != WID_H_TABLE) return;

		const HighScores &table = _highscore_table[this->window_number];
		Rect row = r.WithHeight(GetRowHeight());
		for (int i = 0; i < static_cast<int>(table.size()); i++) {
			if (i == this->rank) {
				DrawRoundedBox(row, OWN_ROW, LIGHT_GOLD_LINE, GetLightHairWidth(), GetLightRadius());
			} else if (i > 0 && i != this->rank + 1) {
				GfxBlendRect({row.left, row.top, row.right, row.top + GetLightHairWidth() - 1}, ROW_LINE);
			}
			this->DrawRow(row.Shrink(ScaleGUITrad(ROW_MARGIN), 0), i, table[i], _current_text_dir == TD_RTL);
			row = row.Translate(0, row.Height());
		}
	}

	/**
	 * Draw the cup of a row, or its number.
	 * @param r The place for it.
	 * @param i The number of the row, from 0.
	 * @param entry What the row says.
	 */
	void DrawPlace(const Rect &r, int i, const HighScore &entry) const
	{
		if (i < static_cast<int>(this->cups.size()) && !entry.name.empty() && !this->cups[i].pixels.empty()) {
			const PicturePixels &cup = this->cups[i];
			const int left = CentreBounds(r.left, r.right, cup.width);
			const int top = CentreBounds(r.top, r.bottom, cup.height);
			for (size_t p = 0; p < cup.pixels.size(); p++) {
				/* Each pixel by itself, since the edges of the picture are soft. */
				const int x = left + static_cast<int>(p % cup.width);
				const int y = top + static_cast<int>(p / cup.width);
				if (cup.pixels[p].a != 0) GfxBlendRect({x, y, x, y}, cup.pixels[p]);
			}
			return;
		}

		const int size = ScaleGUITrad(NUMBER_SIZE);
		const int x = CentreBounds(r.left, r.right, size);
		const int y = CentreBounds(r.top, r.bottom, size);
		DrawRoundedBox({x, y, x + size - 1, y + size - 1}, NUMBER_GROUND, NUMBER_LINE, GetLightHairWidth(), size / 2);
		DrawString(x, x + size - 1, CentreBounds(y, y + size - 1, GetCharacterHeight(FontSize::Normal)), GetString(STR_JUST_COMMA, i + 1), TextColour::Black, {AlignmentH::Centre, AlignmentV::Top});
	}

	/**
	 * Draw a row of the table.
	 * @param r The place of it.
	 * @param i The number of the row, from 0.
	 * @param entry What the row says.
	 * @param rtl Whether it begins at the right end.
	 */
	void DrawRow(const Rect &r, int i, const HighScore &entry, bool rtl) const
	{
		this->DrawPlace(r.WithWidth(ScaleGUITrad(CUP_WIDTH), rtl), i, entry);
		if (entry.name.empty()) return;

		/* The name, and the manager below it. */
		const int large = GetCharacterHeight(FontSize::Large);
		const int normal = GetCharacterHeight(FontSize::Normal);
		const Rect text = r.Indent(ScaleGUITrad(CUP_WIDTH + 10), rtl).Indent(ScaleGUITrad(SCORE_WIDTH + 10), !rtl);
		const auto [company, manager] = GetNames(entry);
		int y = CentreBounds(r.top, r.bottom, large + normal);
		DrawString(text.left, text.right, y, company, TextColour::Black, AlignmentH::Start, false, FontSize::Large);
		DrawString(text.left, text.right, y + large, manager, TextColour::Gold);

		/* The points, and how many of all points these are. */
		const Rect score = r.WithWidth(ScaleGUITrad(SCORE_WIDTH), !rtl);
		const int thick = ScaleGUITrad(BAR_HEIGHT);
		y = CentreBounds(r.top, r.bottom, large + ScaleGUITrad(3) + thick);
		DrawString(score.left, score.right, y, GetString(STR_JUST_COMMA, entry.score), TextColour::Black, {AlignmentH::End, AlignmentV::Top}, false, FontSize::Large);
		y += large + ScaleGUITrad(3);
		const Rect bar{score.left, y, score.right, y + thick - 1};
		DrawRoundedRect(bar, BAR_GROUND, thick / 2);
		const Rect points = bar.WithWidth(bar.Width() * std::min<int>(entry.score, SCORE_MAX) / SCORE_MAX, rtl);
		for (int line = 0; line < thick; line++) {
			/* As long as its row in the round ends of the whole bar. */
			const float distance = std::abs(line + 0.5f - thick / 2.0f);
			const int indent = static_cast<int>(thick / 2.0f - std::sqrt(std::max(0.0f, thick * thick / 4.0f - distance * distance)) + 0.5f);
			const Rect part{std::max(points.left, bar.left + indent), y + line, std::min(points.right, bar.right - indent), y + line};
			if (part.left <= part.right) GfxBlendRect(part, MixColours(BAR_TOP, BAR_BOTTOM, static_cast<uint8_t>(100 * line / std::max(1, thick - 1))));
		}
	}

	EventState OnKeyPress([[maybe_unused]] char32_t key, uint16_t keycode) override
	{
		if (keycode != WKC_ESC && keycode != WKC_RETURN) return EventState::NotHandled;
		this->Close();
		return EventState::Handled;
	}
};

static constexpr std::initializer_list<NWidgetPart> _nested_top_companies_widgets = {
	NWidget(NWID_HORIZONTAL),
		NWidget(WWT_CLOSEBOX, Colours::Brown),
		NWidget(WWT_CAPTION, Colours::Brown, WID_H_CAPTION), SetStringTip(STR_JUST_RAW_STRING, STR_TOOLTIP_WINDOW_TITLE_DRAG_THIS),
	EndContainer(),
	NWidget(WWT_PANEL, Colours::Brown),
		NWidget(WWT_EMPTY, Colours::Invalid, WID_H_TABLE), SetPadding(6, 9, 7, 9),
	EndContainer(),
};

/** Window definition for the best companies in the light look. */
static WindowDesc _top_companies_desc(__FILE__, __LINE__,
	WindowPosition::Center, nullptr, 0, 0,
	WindowClass::TopCompanies, WindowClass::None,
	{},
	_nested_top_companies_widgets
);

static constexpr std::initializer_list<NWidgetPart> _nested_highscore_widgets = {
	NWidget(WWT_PANEL, Colours::Brown, WID_H_BACKGROUND), SetResize(1, 1), EndContainer(),
};

/** Window definition for the highscore window. */
static WindowDesc _highscore_desc(__FILE__, __LINE__,
	WindowPosition::Manual, nullptr, 0, 0,
	WindowClass::Highscore, WindowClass::None,
	{},
	_nested_highscore_widgets
);

/** Window definition for the endgame window. */
static WindowDesc _endgame_desc(__FILE__, __LINE__,
	WindowPosition::Manual, nullptr, 0, 0,
	WindowClass::Endscreen, WindowClass::None,
	{},
	_nested_highscore_widgets
);

/**
 * Show the highscore table for a given difficulty. When called from
 * endgame ranking is set to the top5 element that was newly added
 * and is thus highlighted
 * @param difficulty The difficulty level to show the high score for.
 * @param ranking The ranking to show the local company at.
 */
void ShowHighscoreTable(int difficulty, int8_t ranking)
{
	CloseWindowByClass(WindowClass::Highscore);
	CloseWindowByClass(WindowClass::TopCompanies);
	if (HasLightLook()) {
		new TopCompaniesWindow(_top_companies_desc, difficulty, ranking);
	} else {
		new HighScoreWindow(_highscore_desc, difficulty, ranking);
	}
}

/**
 * Show the endgame victory screen in 2050. Update the new highscore
 * if it was high enough
 */
void ShowEndGameChart()
{
	/* Dedicated server doesn't need the highscore window and neither does -v null. */
	if (IsHeadless() || (!_networking && !Company::IsValidID(_local_company))) return;

	CloseWindowByClass(WindowClass::Endscreen);
	if (HasLightLook() && !Company::IsValidID(_local_company)) {
		/* A newspaper writes about a company, and a spectator has none. */
		ShowHighscoreTable(SP_MULTIPLAYER, SaveHighScoreValueNetwork());
		return;
	}

	HideVitalWindows();
	if (HasLightLook()) {
		new LastPageWindow(_endgame_desc);
	} else {
		new EndGameWindow(_endgame_desc);
	}
}

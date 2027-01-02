/*
 * This file is part of OpenTTD.
 * OpenTTD is free software; you can redistribute it and/or modify it under the terms of the GNU General Public License as published by the Free Software Foundation, version 2.
 * OpenTTD is distributed in the hope that it will be useful, but WITHOUT ANY WARRANTY; without even the implied warranty of MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.
 * See the GNU General Public License for more details. You should have received a copy of the GNU General Public License along with OpenTTD. If not, see <https://www.gnu.org/licenses/old-licenses/gpl-2.0>.
 */

/**
 * @file loading_screen.cpp What a player sees from the start of the program until the main menu, or the game that it was started with, is there, and whenever another world is loaded: the sign, a bar with a small train
 * and a word on black, and the pointer with the hourglass.
 *
 * It is not a window. While a world is loaded there are no windows, or they show a world that is only half there. So as long as the loading screen is shown, it is the only thing that is drawn, and mouse and keys reach nothing.
 *
 * The thread of the game does the work and stops for a moment again and again, and then the thread of the video driver draws. The train and its smoke need nothing that belongs to the game, so they move on even when the
 * thread of the game is busy. At the very start, and in a program without a thread of its own for the game, the thread that draws does the work itself; then it draws a picture from time to time in between.
 */

#include "stdafx.h"
#include "loading_screen.h"
#include "blitter/factory.hpp"
#include "core/backup_type.hpp"
#include "fontcache.h"
#include "gfx_func.h"
#include "light_look.h"
#include "loading_pictures.h"
#include "progress.h"
#include "session_log.h"
#include "spritecache.h"
#include "string_func.h"
#include "strings_func.h"
#include "thread.h"
#include "toolbar_icons.h"
#include "core/utf8.hpp"
#include "video/video_driver.hpp"
#include "window_func.h"
#include "window_gui.h"
#include "zoom_func.h"

#include <atomic>
#include <chrono>

#include "table/sprites.h"
#include "table/strings.h"

#include "safeguards.h"

static constexpr Colour LOADING_GROUND{16, 16, 16}; ///< Black, as it is around the map.
static constexpr Colour LOADING_LINE{214, 164, 62}; ///< Line around the bar.

/** How far the bar is when a work is done, in thousandths. Measured with the graphics sets of a player, from a cold disk and from a warm one. */
static constexpr uint LOADING_SHARES[] = {340, 420, 540, 620, 1000};
static_assert(std::size(LOADING_SHARES) == to_underlying(LoadingWork::End));

static std::atomic<bool> _loading_screen = false;  ///< Whether it is shown.
static std::atomic<uint> _loading_progress = 0;    ///< How far the bar is, in thousandths.
static std::atomic<bool> _picture_waits = false;   ///< Whether the whole picture has to be drawn anew.
static std::atomic<uint> _progress_drawn = 0;      ///< How far the bar on the screen is.
static bool _word_is_missing = false;              ///< Whether the word could not be written yet.
static TrainMotion _motion;                        ///< The way of the train. Belongs to the thread that draws, as the next one does.
static LoadingPicture _pointer;                    ///< The pointer that lies on the screen. Its sprites are out of reach most of the time, and the train passes below it nevertheless.
static bool _windows_misplaced = false;            ///< Whether the program's window got another size meanwhile, so that the windows in it have to be put into their places.

/** The files that are being read one after the other. */
static struct {
	LoadingWork work{};  ///< What they are read for.
	uint64_t total = 0;  ///< The size of all of them. None are being read when it is 0.
	uint64_t before = 0; ///< The size of those that came before the file at hand.
	uint64_t size = 0;   ///< The size of the file at hand.
} _loading_files;

/**
 * Remember when a part of the start was done. The log of the session tells it once the main menu, or a game, is there.
 * @param what What was done. Nothing ends the list and writes it down.
 */
void NoteTimeOfStart(std::string_view what)
{
	static const auto begin = std::chrono::steady_clock::now();
	static std::string times;
	static bool over = false;
	if (over) return;

	if (!what.empty()) {
		fmt::format_to(std::back_inserter(times), "{}{} {}", times.empty() ? "" : ", ", what, std::chrono::duration_cast<std::chrono::milliseconds>(std::chrono::steady_clock::now() - begin).count());
	} else {
		over = true;
		SessionLog(fmt::format("the start in milliseconds: {}", times));
	}
}

/** Is the loading screen shown? Then nothing else may be drawn, and nobody may click on anything. */
bool IsLoadingScreenShown()
{
	return _loading_screen;
}

/**
 * Let the video driver draw what it has not drawn yet.
 * @param patience How long to wait for that, in milliseconds.
 * @param for_train Whether to wait for the train too, until it is where the bar ends.
 */
static void WaitForPicture(uint patience, bool for_train)
{
	for (uint i = 0; i < patience && (_picture_waits || (for_train && _progress_drawn < _loading_progress)); i++) {
		VideoDriver::GetInstance()->GameLoopPause();
		CSleep(1);
	}
}

/** Show the loading screen instead of everything else. If it is shown already, it is only drawn anew, for its word may have got other letters. */
void StartLoadingScreen()
{
	VideoDriver *driver = VideoDriver::GetInstance();
	if (IsHeadless() || !driver->HasGUI()) return;

	/* The button that gives up joining a game changes the world by itself, in the thread that draws. That one cannot draw meanwhile. */
	if (driver->HasGameThread() && IsNonGameThread()) return;

	if (!_loading_screen) {
		_loading_progress = 0;
		_progress_drawn = 0;
		_loading_files = {};
	}
	_picture_waits = true;
	_loading_screen = true;

	if (driver->HasGameThread()) {
		WaitForPicture(100, false); // The first work can be a long one.
	} else {
		driver->DrawLoadingScreenNow();
	}
}

/** Show the windows again. */
void EndLoadingScreen()
{
	if (!_loading_screen) return;

	_loading_screen = false;
	SetMouseCursorBusy(false);
	if (_windows_misplaced) {
		_windows_misplaced = false;
		RelocateAllWindows(_screen.width, _screen.height);
	}
	MarkWholeScreenDirty();
	NoteTimeOfStart("end");
	NoteTimeOfStart({});
}

/** From now on the program draws the mouse pointer itself. Until it has got a picture for that, the one of the system stays. */
void TakeOverPointer()
{
	static bool done = false;
	if (done) return;
	done = true;
	VideoDriver::GetInstance()->ClaimMousePointer();
}

/** The program's window has got another size. The windows in it follow when they are shown again. */
void PostponeRelocationOfWindows()
{
	_windows_misplaced = true;
}

/**
 * Move the bar and let it be drawn. Has to be called by the thread that does the work, at a moment when no picture and no text is half changed. Only while the base graphics are read this may be so.
 * @param work What is being done.
 * @param done How much of it is done.
 * @param total How much there is to do.
 */
void SetLoadingProgress(LoadingWork work, uint64_t done, uint64_t total)
{
	if (!_loading_screen) return;

	static LoadingWork last_work = LoadingWork::Graphics;
	if (work > last_work) {
		static constexpr std::string_view names[] = {"base graphics", "search", "read", "apply", "world"};
		static_assert(std::size(names) == to_underlying(LoadingWork::End));
		NoteTimeOfStart(names[to_underlying(last_work)]);
		last_work = work;
	}

	const uint from = work == LoadingWork::Graphics ? 0 : LOADING_SHARES[to_underlying(work) - 1];
	const uint to = LOADING_SHARES[to_underlying(work)];
	const uint progress = from + static_cast<uint>((to - from) * std::min(done, total) / std::max<uint64_t>(total, 1));
	if (progress > _loading_progress) _loading_progress = progress; // It never goes back.
	if (_word_is_missing && work != LoadingWork::Graphics) { // Now there are the letters of the base graphics.
		_word_is_missing = false;
		_picture_waits = true;
	}

	static std::chrono::steady_clock::time_point last_turn;
	const auto since_last_turn = std::chrono::steady_clock::now() - last_turn;
	VideoDriver *driver = VideoDriver::GetInstance();
	if (!driver->HasGameThread()) {
		if (since_last_turn < TRAIN_INTERVAL && progress < 1000) return;
		driver->DrawLoadingScreenNow(work == LoadingWork::Graphics);
	} else {
		/* The pointer needs its picture, and while the base graphics are read there is none. The train moves on without this. */
		if (work == LoadingWork::Graphics) return;

		/* The bar is seen full once. */
		if (progress == 1000) WaitForPicture(100, true);

		/* The mouse pointer moves too, so the driver has its turn even if the bar stands still. */
		if (since_last_turn < std::chrono::milliseconds(10)) return;
		driver->GameLoopPause();
	}
	last_turn = std::chrono::steady_clock::now();
}

/**
 * Several files will be read one after the other. From now on the bar goes by how much of them has been read.
 * @param work What they are read for.
 * @param size The size of all of them.
 */
void StartLoadingFiles(LoadingWork work, uint64_t size)
{
	_loading_files = {.work = work, .total = size};
	SetLoadingProgress(work, 0, size);
}

/**
 * The next of these files is read now.
 * @param size Its size.
 */
void StartLoadingFile(uint64_t size)
{
	if (_loading_files.total == 0) return;

	_loading_files.before += _loading_files.size;
	_loading_files.size = size;
	SetLoadingProgress(_loading_files.work, _loading_files.before, _loading_files.total);
}

/**
 * The file at hand has been read up to here.
 * @param position How much of it has been read.
 */
void SetPositionInLoadingFile(uint64_t position)
{
	if (!_loading_screen || _loading_files.total == 0) return;

	SetLoadingProgress(_loading_files.work, _loading_files.before + std::min(position, _loading_files.size), _loading_files.total);
}

/**
 * Get the bar as it has to be drawn now. Everything is measured by the program's window, for nobody has chosen a size for the interface when it is seen for the first time.
 * @return The bar.
 */
TrainBar GetLoadingBar()
{
	const int width = _screen.width;
	const int height = _screen.height;
	const int bar_width = std::max(width * 5 / 16, std::min(width - 20, 300));
	const int bar_height = std::max(12, height / 50);

	TrainBar b{};
	b.bar = Rect{0, 0, bar_width - 1, bar_height - 1}.Translate((width - bar_width) / 2, height * 62 / 100 - bar_height / 2);
	b.train = GetTrainHeight(bar_width * 2 / 3, height / 12);
	b.line = std::max(1, bar_height / 11);
	b.ground = LOADING_GROUND;
	b.frame = LOADING_LINE;
	b.empty = LOADING_GROUND;
	return b;
}

/** Draw the sign above the bar. */
void DrawLoadingSign()
{
	const int width = _screen.width;
	const int height = _screen.height;
	if (const LoadingPicture *sign = GetLoadingSign(std::max(width * 2 / 5, std::min(width, 340)), height / 3); sign != nullptr) {
		DrawLoadingPicture(*sign, (width - sign->width) / 2, height * 36 / 100 - sign->height / 2, LOADING_GROUND);
	}
}

/**
 * Make a picture of the mouse pointer. It is drawn on black and on white, and the difference tells how much of each pixel it covers.
 * @return The picture.
 */
static LoadingPicture PhotographPointer()
{
	LoadingPicture picture{_cursor.total_size.x, _cursor.total_size.y};
	const size_t size = static_cast<size_t>(picture.width) * picture.height;
	std::vector<Colour> on_black(size, Colour{0, 0, 0});
	std::vector<Colour> on_white(size, Colour{255, 255, 255});
	for (std::vector<Colour> *ground : {&on_black, &on_white}) {
		DrawPixelInfo dpi{};
		dpi.dst_ptr = ground->data();
		dpi.width = dpi.pitch = picture.width;
		dpi.height = picture.height;
		dpi.zoom = ZoomLevel::Min;
		AutoRestoreBackup dpi_backup(_cur_dpi, &dpi);
		AutoRestoreBackup no_animation(_screen_disable_anim, true);
		for (const CursorSprite &cs : GetSharpPointer(_cursor.sprites)) {
			DrawSprite(cs.image.sprite, cs.image.pal, cs.pos.x - _cursor.total_offs.x, cs.pos.y - _cursor.total_offs.y, nullptr, GetIconZoom(cs.image.sprite));
		}
	}

	picture.pixels.reserve(size);
	for (size_t i = 0; i < size; i++) {
		const int cover = 255 - Clamp(on_white[i].g - on_black[i].g, 0, 255);
		auto channel = [cover](int value) { return static_cast<uint8_t>(cover == 0 ? 0 : std::min(value * 255 / cover, 255)); };
		picture.pixels.emplace_back(channel(on_black[i].r), channel(on_black[i].g), channel(on_black[i].b), static_cast<uint8_t>(cover));
	}
	return picture;
}

/**
 * Is the pointer drawn over the train, the smoke or the bar?
 * @return \c true if it is. Never if the video driver draws the pointer itself, for then it lies on a layer of its own.
 */
static bool IsPointerOverTrain()
{
	const Rect area = GetTrainBarArea(GetLoadingBar());
	return _cursor.visible && _cursor.draw_pos.x <= area.right && _cursor.draw_pos.x + _cursor.draw_size.x > area.left && _cursor.draw_pos.y <= area.bottom && _cursor.draw_pos.y + _cursor.draw_size.y > area.top;
}

/** Draw the train where it is by now, with the bar and the smoke. It needs no sprite and nothing else that belongs to the game. */
static void DrawBar()
{
	const uint progress = _motion.MoveTo(_loading_progress);
	TrainBar b = GetLoadingBar();
	b.progress = progress;
	if (IsPointerOverTrain()) {
		b.above = &_pointer;
		b.above_at = _cursor.draw_pos;
	}
	if (BlitterFactory::GetCurrentBlitter()->GetScreenDepth() == 32) {
		DrawTrainBar(_screen, b);
	} else {
		AutoRestoreBackup dpi_backup(_cur_dpi, &_screen);
		GfxFillRect(b.bar, PC_WHITE);
		GfxFillRect(b.bar.Shrink(1), PC_BLACK);
		GfxFillRect(b.bar.WithWidth(std::max(b.bar.Height(), b.bar.Width() * static_cast<int>(progress) / 1000), _current_text_dir == TD_RTL), PC_WHITE);
	}
	const Rect area = GetTrainBarArea(b);
	VideoDriver::GetInstance()->MakeDirty(area.left, area.top, area.Width(), area.Height());
	_progress_drawn = progress;
}

/**
 * Can the word be written? As long as the base graphics are not there, neither are the letters that come from them, and the letters of a far language are only looked for later.
 * @param text The word.
 * @return \c true if there is a font with all of its letters.
 */
static bool HasLettersFor(std::string_view text)
{
	FontCache *fc = FontCache::Get(FontSize::Large);
	if (fc->IsBuiltInFont()) return SpriteExists(SPR_ASCII_SPACE_BIG);
	return std::ranges::all_of(Utf8View(text), [fc](char32_t c) { return !IsPrintable(c) || IsTextDirectionChar(c) || fc->MapCharToGlyph(c, false) != 0; });
}

/** Draw all of the loading screen if that has to be done, and the pointer. The state of the game has to be locked, or no thread of the game may be there. */
void DrawLoadingScreen()
{
	static Dimension size_drawn{};
	if (_screen.dst_ptr == nullptr) return;

	const bool with_pointer = !_cursor.sprites.empty(); // It gets its first picture together with the first world.
	if (with_pointer) {
		TakeOverPointer();
		SetMouseCursorBusy(true);
	}

	const Dimension size(_screen.width, _screen.height);
	if (_picture_waits || IsWholeScreenMarkedDirty() || size != size_drawn) {
		size_drawn = size;

		UndrawMouseCursor();
		{
			AutoRestoreBackup dpi_backup(_cur_dpi, &_screen);
			const int width = _screen.width;
			const int height = _screen.height;
			GfxFillRect(0, 0, width - 1, height - 1, PC_BLACK);

			DrawLoadingSign();
			DrawBar();

			const std::string word = GetString(STR_LOADING_SCREEN);
			_word_is_missing = !HasLettersFor(word);
			if (!_word_is_missing) {
				const int letters = GetCharacterHeight(FontSize::Large);
				DrawString(0, width - 1, std::max(height * 68 / 100 - letters / 2, GetLoadingBar().bar.bottom + letters / 3), word, TextColour::White, AlignmentH::Centre, false, FontSize::Large);
			}
		}
		_picture_waits = false;
		VideoDriver::GetInstance()->MakeDirty(0, 0, _screen.width, _screen.height);
		UnmarkWholeScreenDirty(); // Otherwise nobody would take the pointer away from where it was.
		NoteTimeOfStart("picture");
	}

	if (with_pointer) {
		if (_cursor.dirty && IsPointerOverTrain()) { // What is known to lie below it is the train as it was some time ago.
			UndrawMouseCursor();
			DrawBar();
		}
		DrawMouseCursor();
		if (_cursor.visible && (_pointer.width != _cursor.total_size.x || _pointer.height != _cursor.total_size.y)) _pointer = PhotographPointer();
	}
}

/** Move the train on. Nothing of the game has to be locked for that. */
void DrawLoadingTrain()
{
	static std::chrono::steady_clock::time_point last;
	const auto now = std::chrono::steady_clock::now();
	if (_picture_waits || _screen.dst_ptr == nullptr || (now - last < TRAIN_INTERVAL && _loading_progress < 1000)) return;

	last = now;
	DrawBar();
}

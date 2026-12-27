/*
 * This file is part of OpenTTD.
 * OpenTTD is free software; you can redistribute it and/or modify it under the terms of the GNU General Public License as published by the Free Software Foundation, version 2.
 * OpenTTD is distributed in the hope that it will be useful, but WITHOUT ANY WARRANTY; without even the implied warranty of MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.
 * See the GNU General Public License for more details. You should have received a copy of the GNU General Public License along with OpenTTD. If not, see <https://www.gnu.org/licenses/old-licenses/gpl-2.0>.
 */

/**
 * @file loading_screen.cpp What a player sees from the start of the program until the main menu, or the game that it was started with, is there: the sign, a word and a bar on black, and the pointer with the hourglass.
 *
 * It is not a window. While the world behind the main menu is loaded there are no windows, or they show a world that is only half there. So as long as the loading screen
 * is shown, it is the only thing that is drawn, and mouse and keys reach nothing.
 *
 * The thread of the game does the work and stops for a moment again and again, and then the thread of the video driver draws. Without a thread of its own for the game
 * nothing can be drawn meanwhile, and the player sees the last picture.
 */

#include "stdafx.h"
#include "loading_screen.h"
#include "blitter/factory.hpp"
#include "core/backup_type.hpp"
#include "gfx_func.h"
#include "light_look.h"
#include "progress.h"
#include "strings_func.h"
#include "thread.h"
#include "toolbar_icons.h"
#include "video/video_driver.hpp"
#include "window_func.h"
#include "window_gui.h"
#include "zoom_func.h"

#include <chrono>

#include "table/sprites.h"
#include "table/strings.h"

#include "safeguards.h"

static constexpr Colour LOADING_GROUND{16, 16, 16};     ///< Black, as it is around the map.
static constexpr Colour LOADING_LINE{214, 164, 62};     ///< Line around the bar.
static constexpr Colour LOADING_FILL_TOP{255, 214, 112}; ///< The bar at its upper edge.
static constexpr Colour LOADING_FILL_END{226, 160, 44}; ///< The bar at its lower edge.

/** How far the bar is when a work is done, in thousandths. Measured with the graphics sets of a player, from a cold disk and from a warm one. */
static constexpr uint LOADING_SHARES[] = {50, 550, 800, 1000};
static_assert(std::size(LOADING_SHARES) == to_underlying(LoadingWork::End));

static bool _loading_screen = false;    ///< Whether it is shown.
static bool _windows_misplaced = false; ///< Whether the program's window got another size meanwhile, so that the windows in it have to be put into their places.
static uint _loading_progress = 0;      ///< How far the bar is, in thousandths.
static bool _picture_waits = false;     ///< Whether it has changed and was not drawn since.

/** The files that are being read one after the other. */
static struct {
	LoadingWork work{};  ///< What they are read for.
	uint64_t total = 0;  ///< The size of all of them. None are being read when it is 0.
	uint64_t before = 0; ///< The size of those that came before the file at hand.
	uint64_t size = 0;   ///< The size of the file at hand.
} _loading_files;

/** Is the loading screen shown? Then nothing else may be drawn, and nobody may click on anything. */
bool IsLoadingScreenShown()
{
	return _loading_screen;
}

/** Show the loading screen instead of everything else. It is drawn as soon as the video driver has its turn. */
void StartLoadingScreen()
{
	if (IsHeadless() || !VideoDriver::GetInstance()->HasGUI()) return;

	_loading_progress = 0;
	_loading_files = {};
	_picture_waits = true;
	_loading_screen = true;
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
}

/** The program's window has got another size. The windows in it follow when they are shown again. */
void PostponeRelocationOfWindows()
{
	_windows_misplaced = true;
}

/**
 * Let the video driver draw the picture if it has changed.
 * @param patience How long to wait for that, in milliseconds.
 */
static void WaitForPicture(uint patience)
{
	for (uint i = 0; i < patience && _picture_waits; i++) {
		VideoDriver::GetInstance()->GameLoopPause();
		CSleep(1);
	}
}

/**
 * Move the bar and let it be drawn. Has to be called by the thread of the game, at a moment when no picture and no text is half changed.
 * @param work What is being done.
 * @param done How much of it is done.
 * @param total How much there is to do.
 */
void SetLoadingProgress(LoadingWork work, uint64_t done, uint64_t total)
{
	if (!_loading_screen) return;

	const uint from = work == LoadingWork::Search ? 0 : LOADING_SHARES[to_underlying(work) - 1];
	const uint to = LOADING_SHARES[to_underlying(work)];
	const uint progress = from + static_cast<uint>((to - from) * std::min(done, total) / std::max<uint64_t>(total, 1));
	if (progress > _loading_progress) { // It never goes back.
		_loading_progress = progress;
		_picture_waits = true;
	}

	/* The first picture is waited for, because the first work can be a long one, and the last one, because then the windows have to be drawn. */
	static bool first = true;
	if (first || progress == 1000) WaitForPicture(100);
	first = false;

	/* The mouse pointer moves too, so the driver has its turn even if the bar stands still. */
	static std::chrono::steady_clock::time_point last_turn;
	const auto now = std::chrono::steady_clock::now();
	if (now - last_turn < std::chrono::milliseconds(10)) return;
	VideoDriver::GetInstance()->GameLoopPause();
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
 * Draw the bar with smooth round ends.
 * @param r Where it is.
 * @param progress How much of it is filled, in thousandths.
 */
static void DrawLoadingBar(const Rect &r, uint progress)
{
	const int width = r.Width();
	const int height = r.Height();
	const double radius = height / 2.0;
	const double line = std::max(1.0, height / 11.0);
	const double end = std::max<double>(height, width * progress / 1000.0);

	if (BlitterFactory::GetCurrentBlitter()->GetScreenDepth() != 32) {
		GfxFillRect(r, PC_WHITE);
		GfxFillRect(r.Shrink(1), PC_BLACK);
		GfxFillRect(r.left, r.top, r.left + static_cast<int>(end) - 1, r.bottom, PC_WHITE);
		return;
	}

	/* How much of a pixel lies in a bar that is this much narrower than the whole one, and that ends here. */
	auto cover = [&](int x, int y, double narrower, double end) -> uint8_t {
		const double from_axis = std::hypot(x + 0.5 - Clamp(x + 0.5, radius, std::max(radius, end - radius)), y + 0.5 - radius);
		return static_cast<uint8_t>(Clamp(radius - narrower - from_axis + 0.5, 0.0, 1.0) * 100);
	};

	std::vector<Colour> pixels(static_cast<size_t>(width) * height);
	auto pixel = pixels.begin();
	for (int y = 0; y < height; y++) {
		const Colour fill = MixColours(LOADING_FILL_TOP, LOADING_FILL_END, static_cast<uint8_t>(y * 100 / height));
		for (int x = 0; x < width; x++) {
			Colour c = MixColours(LOADING_GROUND, LOADING_LINE, cover(x, y, 0, width));
			c = MixColours(c, LOADING_GROUND, cover(x, y, line, width));
			*pixel++ = MixColours(c, fill, cover(x, y, 0, end));
		}
	}
	DrawPixels(r, pixels);
}

/** Draw the loading screen, if there is anything new on it, and the pointer. */
void DrawLoadingScreen()
{
	static uint progress_drawn = 0;
	static Dimension size_drawn{};

	if (_screen.dst_ptr == nullptr) return;

	SetMouseCursorBusy(true);

	const Dimension size(_screen.width, _screen.height);
	if (_picture_waits || IsWholeScreenMarkedDirty() || size != size_drawn || _loading_progress != progress_drawn) {
		_picture_waits = false;
		size_drawn = size;
		progress_drawn = _loading_progress;

		UndrawMouseCursor();
		{
			AutoRestoreBackup dpi_backup(_cur_dpi, &_screen);
			const int width = _screen.width;
			const int height = _screen.height;
			GfxFillRect(0, 0, width - 1, height - 1, PC_BLACK);

			if (SpriteID sign = GetTitleSign(std::max(width * 2 / 5, std::min(width, 340)), height / 3); sign != 0) {
				const Dimension d = GetSpriteSize(sign, nullptr, ZoomLevel::Normal);
				DrawSprite(sign, PAL_NONE, (width - static_cast<int>(d.width)) / 2, height * 36 / 100 - static_cast<int>(d.height) / 2, nullptr, ZoomLevel::Normal);
			}

			DrawString(0, width - 1, height * 56 / 100 - GetCharacterHeight(FontSize::Large) / 2, STR_LOADING_SCREEN, TextColour::White, AlignmentH::Centre, false, FontSize::Large);

			const int bar_width = std::max(width * 5 / 16, std::min(width - 20, 300));
			const int bar_height = std::max(12, height / 50);
			DrawLoadingBar(Rect{0, 0, bar_width - 1, bar_height - 1}.Translate((width - bar_width) / 2, height * 62 / 100 - bar_height / 2), _loading_progress);
		}
		VideoDriver::GetInstance()->MakeDirty(0, 0, _screen.width, _screen.height);
		UnmarkWholeScreenDirty(); // Otherwise nobody would take the pointer away from where it was.
	}
	DrawMouseCursor();
}

/*
 * This file is part of OpenTTD.
 * OpenTTD is free software; you can redistribute it and/or modify it under the terms of the GNU General Public License as published by the Free Software Foundation, version 2.
 * OpenTTD is distributed in the hope that it will be useful, but WITHOUT ANY WARRANTY; without even the implied warranty of MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.
 * See the GNU General Public License for more details. You should have received a copy of the GNU General Public License along with OpenTTD. If not, see <https://www.gnu.org/licenses/old-licenses/gpl-2.0>.
 */

/** @file slider.cpp Implementation of the horizontal slider widget. */

#include "stdafx.h"
#include "window_gui.h"
#include "window_func.h"
#include "strings_func.h"
#include "slider_func.h"
#include "light_look.h"
#include "zoom_func.h"

#include <cmath>

#include "safeguards.h"

static const int SLIDER_WIDTH = 3;

/**
 * Draw a slider in the light look: a line that is full up to a round handle.
 * @param r Rectangle to draw the widget in, without the room for its labels.
 * @param colour Colour of the slider.
 * @param text_colour Colour of the labels.
 * @param min_value Minimum value of the slider.
 * @param range Difference between its maximum and its minimum value.
 * @param nmarks Number of marks to display.
 * @param value Value to put the slider at.
 * @param mark_func Callback function to get the label of a mark.
 */
static void DrawLightSlider(const Rect &r, Colours colour, TextColour text_colour, int min_value, int range, int nmarks, int value, SliderMarkFunc *mark_func)
{
	const bool rtl = _current_text_dir == TD_RTL;
	const LightShades &shades = GetLightShades(colour);
	const int sw = ScaleGUITrad(SLIDER_WIDTH);
	auto position = [&](int v) { return r.left + ((rtl ? range - v : v) * (r.right - r.left - sw) / range) + sw / 2; };

	const int thickness = std::max(3, ScaleGUITrad(3));
	const Rect track = r.WithX(r.left + sw / 2, r.right - sw / 2).CentreToHeight(thickness);
	const int middle = position(value - min_value);
	DrawRoundedRect(track, shades.track, thickness / 2);
	DrawRoundedRect(rtl ? track.WithX(middle, track.right) : track.WithX(track.left, middle), shades.handle, thickness / 2);

	if (mark_func != nullptr) {
		const int line = GetLightHairWidth();
		for (int mark = 0; mark < nmarks; ++mark) {
			const int mark_value = (range * mark) / (nmarks - 1);
			auto str = mark_func(nmarks, mark, mark_value + min_value);
			if (!str.has_value()) continue;

			int x = position(mark_value);
			GfxBlendRect({x, r.bottom - ScaleGUITrad(str->empty() ? 1 : 2), x + line - 1, r.bottom}, shades.button_line);
			if (str->empty()) continue;

			Dimension d = GetStringBoundingBox(*str, FontSize::Small);
			x = Clamp(x - d.width / 2, r.left, r.right - d.width);
			DrawString(x, x + d.width, r.bottom + 1 + WidgetDimensions::scaled.hsep_normal, *str, text_colour, {AlignmentH::Centre, AlignmentV::Middle}, false, FontSize::Small);
		}
	}

	const int size = std::min(r.Height(), ScaleGUITrad(9)) / 2 * 2;
	const Rect knob = r.WithX(middle - size / 2, middle - size / 2 + size - 1).CentreToHeight(size);
	DrawRoundedBox(knob, {255, 255, 255}, shades.pressed_line, GetLightLineWidth(), size / 2);
}

/**
 * Draw a slider widget with knob at given value
 * @param r Rectangle to draw the widget in
 * @param wedge_colour Colour to draw wedge.
 * @param handle_colour Colour to draw handle.
 * @param text_colour Colour of text.
 * @param min_value Minimum value of slider
 * @param max_value Maximum value of slider
 * @param nmarks Number of marks to display (when mark_func is provided.)
 * @param value Value to put the slider at
 * @param mark_func Callback function to get the StringID to draw on a mark.
 */
void DrawSliderWidget(Rect r, Colours wedge_colour, Colours handle_colour, TextColour text_colour, int min_value, int max_value, int nmarks, int value, SliderMarkFunc *mark_func)
{
	/* Allow space for labels. We assume they are in the small font. */
	if (mark_func != nullptr) r.bottom -= GetCharacterHeight(FontSize::Small) + WidgetDimensions::scaled.hsep_normal;

	max_value -= min_value;

	if (HasLightLook()) {
		DrawLightSlider(r, wedge_colour, text_colour, min_value, max_value, nmarks, value, mark_func);
		return;
	}

	/* Draw a wedge indicating low to high value. */
	const int ha = (r.bottom - r.top) / 5;
	const int sw = ScaleGUITrad(SLIDER_WIDTH);
	const int t = WidgetDimensions::scaled.bevel.top; /* Thickness of lines */
	int wx1 = r.left  + sw / 2;
	int wx2 = r.right - sw / 2;
	if (_current_text_dir == TD_RTL) std::swap(wx1, wx2);
	const PixelColour shadow = GetColourGradient(wedge_colour, Shade::Dark);
	const PixelColour fill = GetColourGradient(wedge_colour, Shade::Lighter);
	const PixelColour light = GetColourGradient(wedge_colour, Shade::Lightest);
	const std::array<Point, 3> wedge{ Point{wx1, r.bottom - ha}, Point{wx2, r.top + ha}, Point{wx2, r.bottom - ha} };
	GfxFillPolygon(wedge, fill);
	GfxDrawLine(wedge[0].x, wedge[0].y, wedge[2].x, wedge[2].y, light, t);
	GfxDrawLine(wedge[1].x, wedge[1].y, wedge[2].x, wedge[2].y, _current_text_dir == TD_RTL ? shadow : light, t);
	GfxDrawLine(wedge[0].x, wedge[0].y, wedge[1].x, wedge[1].y, shadow, t);

	int x;
	if (mark_func != nullptr) {
		for (int mark = 0; mark < nmarks; ++mark) {
			const int mark_value = (max_value * mark) / (nmarks - 1);

			auto str = mark_func(nmarks, mark, mark_value + min_value);
			if (!str.has_value()) continue;

			x = mark_value;
			if (_current_text_dir == TD_RTL) x = max_value - mark_value;
			x = r.left + (x * (r.right - r.left - sw) / max_value) + sw / 2;
			GfxDrawLine(x, r.bottom - ha + 1, x, r.bottom + (str->empty() ? 0 : WidgetDimensions::scaled.hsep_normal), shadow, t);
			if (str->empty()) continue;

			Dimension d = GetStringBoundingBox(*str, FontSize::Small);
			x = Clamp(x - d.width / 2, r.left, r.right - d.width);
			DrawString(x, x + d.width, r.bottom + 1 + WidgetDimensions::scaled.hsep_normal, *str, text_colour, {AlignmentH::Centre, AlignmentV::Middle}, false, FontSize::Small);
		}
	}

	/* Draw a slider handle indicating current value. */
	value -= min_value;
	if (_current_text_dir == TD_RTL) value = max_value - value;
	x = r.left + (value * (r.right - r.left - sw) / max_value);
	DrawFrameRect(x, r.top, x + sw, r.bottom, handle_colour, {});
}

/**
 * Handle click on a slider widget to change the value
 * @param r      Rectangle of the widget
 * @param pt     Clicked point
 * @param min_value Minimum value of slider
 * @param max_value Maximum value of slider
 * @param nmarks Number of marks displayed. Value will be rounded to nearest mark.
 * @param[in,out] value Value to modify
 * @return       True if the value setting was modified
 */
bool ClickSliderWidget(Rect r, Point pt, int min_value, int max_value, int nmarks, int &value)
{
	max_value -= min_value;

	const int sw = ScaleGUITrad(SLIDER_WIDTH);
	int new_value = Clamp((pt.x - r.left - sw / 2) * max_value / (r.right - r.left - sw), 0, max_value);
	if (_current_text_dir == TD_RTL) new_value = max_value - new_value;
	new_value += min_value;

	if (nmarks > 0) {
		const int step = max_value / (nmarks - 1);
		new_value = ((new_value + step / 2) / step) * step;
	}

	if (new_value != value) {
		value = new_value;
		return true;
	}

	return false;
}

static const int RANGE_HANDLE_WIDTH = 7;   ///< Width of the handles of a slider for a range, in pixels at an interface size of 100%.
static const int RANGE_HANDLE_HEIGHT = 11; ///< Height of them.

/**
 * Get where the middle of a handle of a slider for a range is.
 * @param r Rectangle of the slider.
 * @param position The position of the handle, from 0 to 1.
 * @return The x coordinate.
 */
static int GetRangeSliderX(const Rect &r, double position)
{
	const int half = ScaleGUITrad(RANGE_HANDLE_WIDTH) / 2;
	const int left = r.left + half;
	const int right = r.right - half;
	if (_current_text_dir == TD_RTL) position = 1 - position;
	return left + static_cast<int>(std::lround(std::clamp(position, 0.0, 1.0) * (right - left)));
}

/**
 * Get the position that a point of a slider for a range stands for.
 * @param r Rectangle of the slider.
 * @param x The x coordinate of the point. It may lie beside the slider.
 * @return The position, from 0 to 1.
 */
double GetRangeSliderPosition(const Rect &r, int x)
{
	const int half = ScaleGUITrad(RANGE_HANDLE_WIDTH) / 2;
	const int left = r.left + half;
	const int right = r.right - half;
	const double position = right > left ? std::clamp(static_cast<double>(x - left) / (right - left), 0.0, 1.0) : 0.0;
	return _current_text_dir == TD_RTL ? 1 - position : position;
}

/**
 * Get the handle of a slider for a range that a click is meant for.
 * @param r Rectangle of the slider.
 * @param x The x coordinate of the click.
 * @param slider Where the handles are.
 * @return The nearer one. If both are at the same place, the one that can be moved to that side.
 */
RangeSliderHandle GetRangeSliderHandle(const Rect &r, int x, const RangeSlider &slider)
{
	const int from = GetRangeSliderX(r, slider.from);
	const int to = GetRangeSliderX(r, slider.to);
	if (from == to) {
		if (slider.from >= 1) return RangeSliderHandle::From;
		if (slider.to <= 0) return RangeSliderHandle::To;
		return GetRangeSliderPosition(r, x) < slider.from ? RangeSliderHandle::From : RangeSliderHandle::To;
	}
	return abs(x - from) < abs(x - to) ? RangeSliderHandle::From : RangeSliderHandle::To;
}

/**
 * Draw a slider for a range.
 * @param r Rectangle to draw it in.
 * @param colour Colour of the slider.
 * @param slider Where the handles are.
 * @param chosen Whether the range leaves something out, so it is drawn in gold.
 */
void DrawRangeSlider(const Rect &r, Colours colour, const RangeSlider &slider, bool chosen)
{
	const int half = ScaleGUITrad(RANGE_HANDLE_WIDTH) / 2;
	const Rect area = r.CentreToHeight(std::min(r.Height(), ScaleGUITrad(RANGE_HANDLE_HEIGHT)));
	const int from = GetRangeSliderX(r, slider.from);
	const int to = GetRangeSliderX(r, slider.to);
	const Rect track = area.WithX(r.left + half, r.right - half).CentreToHeight(std::max(2, ScaleGUITrad(2)));
	const Rect range = track.WithX(std::min(from, to), std::max(from, to));

	if (HasLightLook()) {
		const LightShades &shades = GetLightShades(colour);
		GfxBlendRect(track, shades.track);
		GfxBlendRect(range, chosen ? LIGHT_GOLD_FRAME : shades.handle);
		for (int x : {from, to}) DrawRoundedBox(area.WithX(x - half, x + half), LIGHT_PAPER, shades.pressed_line, GetLightLineWidth(), GetLightButtonRadius());
		return;
	}

	DrawFrameRect(track.Expand(WidgetDimensions::scaled.bevel), colour, FrameFlag::Lowered);
	GfxFillRect(range, chosen ? GetColourGradient(Colours::Orange, Shade::Light) : GetColourGradient(colour, Shade::Lightest));
	for (int x : {from, to}) DrawFrameRect(area.WithX(x - half, x + half), colour, {});
}

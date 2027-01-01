/*
 * This file is part of OpenTTD.
 * OpenTTD is free software; you can redistribute it and/or modify it under the terms of the GNU General Public License as published by the Free Software Foundation, version 2.
 * OpenTTD is distributed in the hope that it will be useful, but WITHOUT ANY WARRANTY; without even the implied warranty of MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.
 * See the GNU General Public License for more details. You should have received a copy of the GNU General Public License along with OpenTTD. If not, see <https://www.gnu.org/licenses/old-licenses/gpl-2.0>.
 */

/** @file light_look.cpp The shades, the shapes and the letters of the light look, and what is behind the round corners of a window. */

#include "stdafx.h"
#include "light_look.h"
#include "blitter/factory.hpp"
#include "core/geometry_func.hpp"
#include "gfx_func.h"
#include "newspaper.h"
#include "palette_func.h"
#include "settings_type.h"
#include "spritecache.h"
#include "spriteloader/spriteloader.hpp"
#include "viewport_func.h"
#include "window_func.h"
#include "zoom_func.h"

#include "widgets/news_widget.h"

#include "table/letter_colours.h"
#include "table/sprites.h"
#include "table/toolbar_icons.h"

#include <cmath>

#include "safeguards.h"

bool _light_ground = false;
bool _telling_colours = false;
bool _town_name_on_glass = false;

/**
 * Are the windows drawn in the light look?
 * @return \c true if the player wants it, and if there are enough colours for it.
 */
bool HasLightLook()
{
	const Blitter *blitter = BlitterFactory::GetCurrentBlitter(); // There is none yet while the program starts.
	return blitter != nullptr && blitter->GetScreenDepth() == 32 && _settings_client.gui.light_windows;
}

/** Lay out everything anew after the look of the windows was changed: a line of text has another height, and with it every window and every name on the map. */
void ApplyWindowLook()
{
	LoadStringWidthTable(FONTSIZES_ALL);
	SetupWidgetDimensions();
	UpdateAllVirtCoords();
	ReInitAllWindows(true);
}

/**
 * Mix two colours.
 * @param a One colour.
 * @param b The other one.
 * @param percent How much of the other one there is in the result.
 * @return The mixed colour.
 */
Colour MixColours(Colour a, Colour b, uint8_t percent)
{
	auto mix = [percent](int from, int to) { return static_cast<uint8_t>((from * (100 - percent) + to * percent + 50) / 100); };
	return {mix(a.r, b.r), mix(a.g, b.g), mix(a.b, b.b)};
}

/** The colours that all shades are made of: those of the game, a little clearer. They are used by windows and by companies. */
static constexpr Colour _light_colours[] = {
	{ 44,  90, 164}, // Colours::DarkBlue
	{104, 150, 120}, // Colours::PaleGreen
	{208,  98, 124}, // Colours::Pink
	{232, 184,  24}, // Colours::Yellow
	{206,  52,  40}, // Colours::Red
	{ 66, 142, 176}, // Colours::LightBlue
	{ 84, 158,  44}, // Colours::Green
	{ 92, 140,  72}, // Colours::DarkGreen
	{ 40, 122, 206}, // Colours::Blue
	{204, 136, 100}, // Colours::Cream
	{122, 116, 172}, // Colours::Mauve
	{120,  88, 210}, // Colours::Purple
	{240, 160,  30}, // Colours::Orange
	{178, 140,  84}, // Colours::Brown
	{104, 116, 132}, // Colours::Grey
	{214, 218, 224}, // Colours::White
};
static_assert(std::size(_light_colours) == to_underlying(Colours::End));

/**
 * Get what a window of a certain colour is drawn with.
 * @param colour The colour.
 * @return The shades.
 */
const LightShades &GetLightShades(Colours colour)
{
	static const std::vector<LightShades> shades = []() {
		static constexpr Colour WHITE{255, 255, 255};
		static constexpr Colour DARK{20, 24, 30};
		std::vector<LightShades> shades;
		for (const Colour &c : _light_colours) {
			const Colour title = MixColours(c, WHITE, 10);
			const bool bright = title.r * 299 + title.g * 587 + title.b * 114 > 168 * 1000;
			shades.push_back({
				.ground       = MixColours(c, WHITE, 70),
				.title        = title,
				.title_text   = bright ? TextColour::Black : TextColour::White,
				.line         = MixColours(c, DARK, bright ? 40 : 18),
				.list         = MixColours(c, WHITE, 80),
				.row_line     = MixColours(c, WHITE, 58),
				.button       = MixColours(c, WHITE, 88),
				.button_line  = MixColours(c, WHITE, 36),
				.pressed      = MixColours(c, WHITE, 44),
				.pressed_line = MixColours(c, DARK, 5),
				.track        = MixColours(c, WHITE, 58),
				.handle       = MixColours(c, WHITE, 18),
			});
		}
		/* On brown windows there are orange buttons. They are pale, so that there can be many of them. */
		LightShades &orange = shades[to_underlying(Colours::Orange)];
		orange.button = {255, 247, 233};
		orange.button_line = {236, 186, 104};
		orange.pressed = LIGHT_GOLD;
		orange.pressed_line = LIGHT_GOLD_LINE;
		/* White has no lighter shades of its own to tell a line or a pressed button by. */
		LightShades &white = shades[to_underlying(Colours::White)];
		white.row_line = {200, 205, 212};
		white.button_line = {168, 175, 186};
		white.pressed = {196, 202, 211};
		white.pressed_line = {128, 136, 148};
		white.handle = {150, 158, 170};
		return shades;
	}();

	return shades[to_underlying(colour < Colours::End ? colour : Colours::Grey)];
}

/* == Letters == */

/**
 * Get a darker shade of a colour of the palette.
 * @param colour The colour.
 * @param brightest How bright the colour may be, from 0 to 255.
 * @param known The colours that were asked for before with the same brightness.
 * @return The same colour if it is dark enough, or else the nearest one of a darker shade.
 */
static PixelColour GetDarkerColour(PixelColour colour, int brightest, std::array<uint8_t, 256> &known)
{
	uint8_t &result = known[colour.p];
	if (result != 0) return PixelColour{result};

	auto brightness = [](const Colour &c) { return c.r * 299 + c.g * 587 + c.b * 114; };

	/* The shades of a colour follow each other in the palette, from the darkest to the lightest. */
	for (uint i = colour.p; i > 0; i--) {
		const Colour &c = _cur_palette.palette[i];
		if (i != colour.p && brightness(c) >= brightness(_cur_palette.palette[i + 1])) break; // Another colour begins.
		if (brightness(c) <= brightest * 1000) {
			result = i;
			return PixelColour{result};
		}
	}

	Colour c = _cur_palette.palette[colour.p];
	while (brightness(c) > (brightest - 10) * 1000) c = Colour(c.r * 15 / 16, c.g * 15 / 16, c.b * 15 / 16);
	result = GetNearestColourIndex(c);
	return PixelColour{result};
}

/**
 * Get a shade of a colour of the palette in which letters can be read on a light ground.
 * @param colour The colour.
 * @return The same colour, or a darker one.
 */
static PixelColour GetReadableColour(PixelColour colour)
{
	static std::array<uint8_t, 256> known{};
	return GetDarkerColour(colour, 105, known);
}

/**
 * Get a shade of a colour of the palette in which a line can be seen on the paper of a graph, which is white in the light look.
 * @param colour The colour.
 * @return The same colour, or a darker one.
 */
PixelColour GetColourOnPaper(PixelColour colour)
{
	if (!HasLightLook()) return colour;
	static std::array<uint8_t, 256> known{};
	return GetDarkerColour(colour, 190, known);
}

/**
 * Get the colour of letters that were meant for a dark ground, now that the ground is light.
 * @param colour The colour that was asked for.
 * @return The colour to use. These letters never have a shadow.
 */
ExtendedTextColour GetColourOnLightGround(ExtendedTextColour colour)
{
	static constexpr PixelColour colours[] = {
		PixelColour{147}, // TextColour::Blue
		PixelColour{  5}, // TextColour::Silver
		PixelColour{ 54}, // TextColour::Gold
		PixelColour{182}, // TextColour::Red
		PixelColour{171}, // TextColour::Purple
		PixelColour{ 34}, // TextColour::LightBrown
		PixelColour{  1}, // TextColour::Orange: most names in brown windows, not a warning.
		PixelColour{ 83}, // TextColour::Green
		PixelColour{ 53}, // TextColour::Yellow
		PixelColour{ 97}, // TextColour::DarkGreen
		PixelColour{ 74}, // TextColour::Cream
		PixelColour{114}, // TextColour::Brown
		PixelColour{  1}, // TextColour::White
		PixelColour{154}, // TextColour::LightBlue
		PixelColour{  5}, // TextColour::Grey
		PixelColour{130}, // TextColour::DarkBlue
		PixelColour{  1}, // TextColour::Black
	};
	static_assert(std::size(colours) == to_underlying(TextColour::End));

	if (_town_name_on_glass && !colour.flags.Test(ExtendedTextColourFlag::IsPaletteColour)) {
		switch (colour.colour) {
			case TextColour::Red: return {PC_LETTER_TOWN_RED, ExtendedTextColourFlag::NoShade};
			case TextColour::Orange:
			case TextColour::Yellow: return {PC_LETTER_TOWN_ORANGE, ExtendedTextColourFlag::NoShade};
			case TextColour::Green: return {PC_LETTER_TOWN_GREEN, ExtendedTextColourFlag::NoShade};
			default: break;
		}
	}
	if (_telling_colours && !colour.flags.Test(ExtendedTextColourFlag::IsPaletteColour)) {
		switch (colour.colour) {
			case TextColour::Orange:
			case TextColour::Gold:
			case TextColour::Yellow: return {PC_LETTER_ORANGE, ExtendedTextColourFlag::NoShade};
			default: break;
		}
	}
	if (colour.flags.Test(ExtendedTextColourFlag::IsPaletteColour)) return {GetReadableColour(PixelColour{to_underlying(colour.colour)}), ExtendedTextColourFlag::NoShade};
	if (colour.colour >= TextColour::End) return colour;
	return {colours[to_underlying(colour.colour)], ExtendedTextColourFlag::NoShade};
}

/* == Shapes == */

/**
 * Get a size that is given in tenths of a pixel at an interface size of 100%.
 * @param tenths The size.
 * @param scale The size of the interface, or of a part of it.
 * @return The size in pixels, rounded.
 */
static int ScaleTenths(int tenths, int scale = _gui_scale)
{
	return (tenths * scale + 500) / 1000;
}

/**
 * Get the width of the line around a window.
 * @param scale The size of the interface, or that of a window that has its own.
 * @return The width in pixels.
 */
int GetLightLineWidth(int scale)
{
	return std::max(1, ScaleTenths(10, scale));
}

/**
 * Get the width of the line around a button and between the rows of a list.
 * @return The width in pixels.
 */
int GetLightHairWidth()
{
	return std::max(1, _gui_scale / 200);
}

/**
 * Get the radius of the corners of a window.
 * @param scale The size of the interface, or that of a window that has its own.
 * @return The radius in pixels.
 */
int GetLightRadius(int scale)
{
	return ScaleTenths(35, scale);
}

/**
 * Get the radius of the corners of a button.
 * @return The radius in pixels.
 */
int GetLightButtonRadius()
{
	return ScaleTenths(25);
}

/**
 * Get how much of the pixels in the corner of a rectangle is covered if that corner is round.
 * @param radius The radius of the corner in pixels.
 * @param corner The corner.
 * @return The coverage from 0 to 255 for a square of that size, row by row.
 */
static const std::vector<uint8_t> &GetCornerCoverage(int radius, RectCorner corner)
{
	static std::vector<std::array<std::vector<uint8_t>, to_underlying(RectCorner::End)>> cache;
	if (static_cast<size_t>(radius) >= cache.size()) cache.resize(radius + 1);

	auto &coverage = cache[radius];
	if (coverage[0].empty()) {
		static constexpr int PARTS = 8; // Every pixel is looked at in 8 by 8 places.
		for (auto &c : coverage) c.resize(static_cast<size_t>(radius) * radius);
		for (int y = 0; y < radius; y++) {
			for (int x = 0; x < radius; x++) {
				int inside = 0;
				for (int i = 0; i < PARTS * PARTS; i++) {
					const int dx = (radius - x) * 2 * PARTS - (i % PARTS) * 2 - 1;
					const int dy = (radius - y) * 2 * PARTS - (i / PARTS) * 2 - 1;
					if (dx * dx + dy * dy <= 4 * PARTS * PARTS * radius * radius) inside++;
				}
				const uint8_t c = inside * 0xFF / (PARTS * PARTS);
				const int mirror_x = radius - 1 - x;
				const int mirror_y = radius - 1 - y;
				coverage[to_underlying(RectCorner::TopLeft)][y * radius + x] = c;
				coverage[to_underlying(RectCorner::TopRight)][y * radius + mirror_x] = c;
				coverage[to_underlying(RectCorner::BottomLeft)][mirror_y * radius + x] = c;
				coverage[to_underlying(RectCorner::BottomRight)][mirror_y * radius + mirror_x] = c;
			}
		}
	}
	return coverage[to_underlying(corner)];
}

/**
 * Get the square in a corner of a rectangle.
 * @param r The rectangle.
 * @param size Width and height of the square.
 * @param corner The corner.
 * @return The square.
 */
static Rect GetCornerSquare(const Rect &r, int size, RectCorner corner)
{
	return r.WithWidth(size, corner == RectCorner::TopRight || corner == RectCorner::BottomRight).WithHeight(size, corner == RectCorner::BottomLeft || corner == RectCorner::BottomRight);
}

/** All corners, to go through them. */
static constexpr RectCorner _corners[] = {RectCorner::TopLeft, RectCorner::TopRight, RectCorner::BottomLeft, RectCorner::BottomRight};

/**
 * Fill a rectangle with round corners.
 * @param r The rectangle.
 * @param colour The colour.
 * @param radius The radius of the corners in pixels.
 * @param corners The corners that are round.
 */
void DrawRoundedRect(const Rect &r, Colour colour, int radius, RectCorners corners)
{
	radius = std::min({radius, r.Width() / 2, r.Height() / 2});
	if (radius <= 0) {
		GfxBlendRect(r, colour);
		return;
	}

	auto indent = [&corners, radius](RectCorner corner) { return corners.Test(corner) ? radius : 0; };
	GfxBlendRect({r.left + indent(RectCorner::TopLeft), r.top, r.right - indent(RectCorner::TopRight), r.top + radius - 1}, colour);
	GfxBlendRect({r.left, r.top + radius, r.right, r.bottom - radius}, colour);
	GfxBlendRect({r.left + indent(RectCorner::BottomLeft), r.bottom - radius + 1, r.right - indent(RectCorner::BottomRight), r.bottom}, colour);
	for (RectCorner corner : _corners) {
		if (corners.Test(corner)) GfxBlendRect(GetCornerSquare(r, radius, corner), colour, GetCornerCoverage(radius, corner).data());
	}
}

/**
 * Fill a rectangle with round corners, with a line around it.
 * @param r The rectangle.
 * @param colour The colour.
 * @param line The colour of the line, which is inside of the rectangle.
 * @param width The width of the line in pixels.
 * @param radius The radius of the corners in pixels.
 * @param corners The corners that are round.
 */
void DrawRoundedBox(const Rect &r, Colour colour, Colour line, int width, int radius, RectCorners corners)
{
	DrawRoundedRect(r, line, radius, corners);
	DrawRoundedRect(r.Shrink(width), colour, radius - width, corners);
}

/**
 * Draw a line around a rectangle with round corners, and leave alone what is inside.
 * @param r The rectangle.
 * @param line The colour of the line, which is inside of the rectangle.
 * @param width The width of the line in pixels.
 * @param radius The radius of the corners in pixels.
 * @param corners The corners that are round.
 */
void DrawRoundedFrame(const Rect &r, Colour line, int width, int radius, RectCorners corners)
{
	radius = std::min({radius, r.Width() / 2, r.Height() / 2});
	if (radius <= width) corners = {};
	auto indent = [&corners, radius, width](RectCorner corner, bool vertical) { return corners.Test(corner) ? radius : vertical ? width : 0; };

	GfxBlendRect({r.left + indent(RectCorner::TopLeft, false), r.top, r.right - indent(RectCorner::TopRight, false), r.top + width - 1}, line);
	GfxBlendRect({r.left + indent(RectCorner::BottomLeft, false), r.bottom - width + 1, r.right - indent(RectCorner::BottomRight, false), r.bottom}, line);
	GfxBlendRect({r.left, r.top + indent(RectCorner::TopLeft, true), r.left + width - 1, r.bottom - indent(RectCorner::BottomLeft, true)}, line);
	GfxBlendRect({r.right - width + 1, r.top + indent(RectCorner::TopRight, true), r.right, r.bottom - indent(RectCorner::BottomRight, true)}, line);

	std::vector<uint8_t> ring;
	for (RectCorner corner : _corners) {
		if (!corners.Test(corner)) continue;
		/* The round corner of the rectangle without that of the area inside of the line. */
		ring = GetCornerCoverage(radius, corner);
		const int inner = radius - width;
		const std::vector<uint8_t> &hole = GetCornerCoverage(inner, corner);
		const int x = corner == RectCorner::TopLeft || corner == RectCorner::BottomLeft ? width : 0;
		const int y = corner == RectCorner::TopLeft || corner == RectCorner::TopRight ? width : 0;
		for (int i = 0; i < inner * inner; i++) ring[(y + i / inner) * radius + x + i % inner] -= std::min(ring[(y + i / inner) * radius + x + i % inner], hole[i]);
		GfxBlendRect(GetCornerSquare(r, radius, corner), line, ring.data());
	}
}

/**
 * Give round corners to something that has been drawn already.
 * @param r The place of it.
 * @param colour The colour of the ground around it.
 * @param radius The radius of the corners in pixels.
 */
void DrawRoundedMask(const Rect &r, Colour colour, int radius)
{
	radius = std::min({radius, r.Width() / 2, r.Height() / 2});
	if (radius <= 0) return;

	std::vector<uint8_t> outside;
	for (RectCorner corner : _corners) {
		outside = GetCornerCoverage(radius, corner);
		for (uint8_t &c : outside) c = 0xFF - c;
		GfxBlendRect(GetCornerSquare(r, radius, corner), colour, outside.data());
	}
}

/**
 * Draw a picture that is given by its pixels.
 * @param r The place of the picture.
 * @param pixels The pixels, row by row, exactly as many as this place has.
 * @param dpi Where to draw. Nothing means where everything else is drawn now.
 */
void DrawPixels(const Rect &r, std::span<const Colour> pixels, const DrawPixelInfo *dpi)
{
	if (dpi == nullptr) dpi = _cur_dpi;
	const int left = std::max(r.left, dpi->left);
	const int top = std::max(r.top, dpi->top);
	const int right = std::min(r.right, dpi->left + dpi->width - 1);
	const int bottom = std::min(r.bottom, dpi->top + dpi->height - 1);
	if (left > right || top > bottom || pixels.size() != static_cast<size_t>(r.Width()) * r.Height()) return;

	static_assert(sizeof(Colour) == sizeof(uint32_t));
	const uint32_t *first = &pixels[static_cast<size_t>(top - r.top) * r.Width() + left - r.left].data;
	BlitterFactory::GetCurrentBlitter()->SetRect32(dpi->dst_ptr, left - dpi->left, top - dpi->top, first, bottom - top + 1, right - left + 1, r.Width());
}

/**
 * Draw a line from point to point, with smooth edges, and round where it bends and ends.
 * @param points The points.
 * @param colour The colour.
 * @param width The width of the line in tenths of a pixel.
 * @param dash The length of a dash and of the gap after it in pixels, or 0 for a line without gaps.
 */
void DrawSmoothLine(std::span<const Point> points, Colour colour, int width, int dash)
{
	if (points.empty()) return;

	const float half = width / 20.0f;
	const int margin = static_cast<int>(half) + 2;
	Rect r{INT32_MAX, INT32_MAX, INT32_MIN, INT32_MIN};
	for (const Point &p : points) r = {std::min(r.left, p.x - margin), std::min(r.top, p.y - margin), std::max(r.right, p.x + margin), std::max(r.bottom, p.y + margin)};
	r = {std::max(r.left, _cur_dpi->left), std::max(r.top, _cur_dpi->top), std::min(r.right, _cur_dpi->left + _cur_dpi->width - 1), std::min(r.bottom, _cur_dpi->top + _cur_dpi->height - 1)};
	if (r.left > r.right || r.top > r.bottom) return;

	/* All pieces go into one mask first, so that nothing is drawn twice where they meet. */
	static std::vector<uint8_t> coverage;
	coverage.assign(static_cast<size_t>(r.Width()) * r.Height(), 0);
	auto add_piece = [&](float x0, float y0, float x1, float y1) {
		const float dx = x1 - x0;
		const float dy = y1 - y0;
		const float length2 = dx * dx + dy * dy;
		const float reach = half + 1.0f;
		const int left = std::max(r.left, static_cast<int>(std::floor(std::min(x0, x1) - reach)));
		const int right = std::min(r.right, static_cast<int>(std::ceil(std::max(x0, x1) + reach)));
		for (int x = left; x <= right; x++) {
			/* The part of the piece that can be near this column. */
			float from = 0.0f;
			float to = 1.0f;
			if (std::abs(dx) > 0.001f) {
				from = std::clamp((x - reach - x0) / dx, 0.0f, 1.0f);
				to = std::clamp((x + reach - x0) / dx, 0.0f, 1.0f);
			}
			const float y_from = y0 + dy * from;
			const float y_to = y0 + dy * to;
			const int top = std::max(r.top, static_cast<int>(std::floor(std::min(y_from, y_to) - reach)));
			const int bottom = std::min(r.bottom, static_cast<int>(std::ceil(std::max(y_from, y_to) + reach)));
			for (int y = top; y <= bottom; y++) {
				const float t = length2 > 0.0f ? std::clamp(((x - x0) * dx + (y - y0) * dy) / length2, 0.0f, 1.0f) : 0.0f;
				const float distance = std::hypot(x - x0 - t * dx, y - y0 - t * dy);
				const float covered = std::clamp(half + 0.5f - distance, 0.0f, 1.0f);
				uint8_t &c = coverage[static_cast<size_t>(y - r.top) * r.Width() + x - r.left];
				c = std::max(c, static_cast<uint8_t>(covered * 0xFF));
			}
		}
	};

	if (points.size() == 1) {
		add_piece(points[0].x, points[0].y, points[0].x, points[0].y);
	}
	float done = 0.0f; // How far the line has come, for the dashes.
	for (size_t i = 1; i < points.size(); i++) {
		const float x0 = points[i - 1].x;
		const float y0 = points[i - 1].y;
		const float dx = points[i].x - x0;
		const float dy = points[i].y - y0;
		if (dash <= 0) {
			add_piece(x0, y0, x0 + dx, y0 + dy);
			continue;
		}
		const float length = std::hypot(dx, dy);
		for (float at = 0.0f; at < length;) {
			const float in_pattern = std::fmod(done + at, 2.0f * dash);
			const float end = std::min(length, at + (in_pattern < dash ? dash : 2 * dash) - in_pattern);
			if (in_pattern < dash) add_piece(x0 + dx * at / length, y0 + dy * at / length, x0 + dx * end / length, y0 + dy * end / length);
			at = std::max(end, at + 0.01f);
		}
		done += length;
	}
	GfxBlendRect(r, colour, coverage.data());
}

/**
 * Draw a golden star with a thin dark line around it.
 * @param r The place. The star stands in the middle of it, as large as fits.
 */
void DrawGoldenStar(const Rect &r)
{
	static constexpr int POINTS = 5;
	static constexpr int SAMPLES = 4; // In each direction of a pixel.
	static constexpr float PI = 3.14159265f;

	/* Its width is that of the two points at the sides, its height from the upper point to the two at the bottom. */
	const float radius = std::min(r.Width() / 1.92f, r.Height() / 1.83f);
	const float centre_x = r.left + r.Width() / 2.0f;
	const float centre_y = r.top + (r.Height() - 1.81f * radius) / 2.0f + radius;

	std::vector<uint8_t> coverage(static_cast<size_t>(r.Width()) * r.Height());
	auto draw = [&](float outer, Colour colour) {
		/* By symmetry only half of one point has to be looked at: all that is on the inner side of the line from its tip to the corner beside it. */
		const float inner = outer * 0.46f;
		const float corner_x = inner * std::sin(PI / POINTS);
		const float corner_y = inner * std::cos(PI / POINTS);
		auto inside = [&](float x, float y) {
			const float distance = std::hypot(x, y);
			const float part = 2.0f * PI / POINTS;
			float angle = std::fmod(std::atan2(x, -y) + 2.0f * PI, part);
			if (angle > part / 2.0f) angle = part - angle;
			const float px = distance * std::sin(angle);
			const float py = distance * std::cos(angle);
			return (px - corner_x) * (outer - corner_y) + (py - corner_y) * corner_x <= 0.0f;
		};
		for (int y = 0; y < r.Height(); y++) {
			for (int x = 0; x < r.Width(); x++) {
				int covered = 0;
				for (int i = 0; i < SAMPLES * SAMPLES; i++) {
					covered += inside(r.left + x + (i % SAMPLES + 0.5f) / SAMPLES - centre_x, r.top + y + (i / SAMPLES + 0.5f) / SAMPLES - centre_y);
				}
				coverage[static_cast<size_t>(y) * r.Width() + x] = static_cast<uint8_t>(covered * 0xFF / (SAMPLES * SAMPLES));
			}
		}
		GfxBlendRect(r, colour, coverage.data());
	};
	draw(radius, {166, 108, 16});
	draw(radius * 0.80f, {255, 204, 72});
}

/**
 * Work out the shape of a small ghost: a round head, a hem of three folds, and two eyes to look through.
 * @param width The width in pixels.
 * @param height The height in pixels.
 * @return How much of each pixel it covers, from 0 to 255, row by row.
 */
std::vector<uint8_t> GetGhostCoverage(int width, int height)
{
	static constexpr int SAMPLES = 8; // In each direction of a pixel.
	static constexpr float PI = 3.14159265f;

	const float radius = width / 2.0f;
	const float fold = height * 0.08f; // Half the height of a fold.

	/* The eyes begin and end with whole pixels, so that they stay clear in the smallest size too. */
	const int eye_width = std::max(1, RoundDivSU(width * 21, 100));
	const int eye_height = std::max(1, RoundDivSU(height * 25, 100));
	const int eye_top = RoundDivSU(height * 30, 100);
	int nose = std::max(1, RoundDivSU(width * 14, 100)); // What is between the eyes.
	if ((width - nose) % 2 != 0) nose++;
	const int eye_left = (width - nose) / 2 - eye_width;

	auto in_eye = [&](float x, float y) {
		if (x > radius) x = width - x;
		if (x < eye_left || x >= eye_left + eye_width || y < eye_top || y >= eye_top + eye_height) return false;
		if (eye_width <= 2) return true;
		return std::hypot((x - eye_left) / eye_width * 2.0f - 1.0f, (y - eye_top) / eye_height * 2.0f - 1.0f) <= 1.0f;
	};
	auto inside = [&](float x, float y) {
		if (y < radius) return std::hypot(x - radius, y - radius) <= radius && !in_eye(x, y);
		return y <= height - fold - fold * std::cos(x / width * 3.0f * 2.0f * PI) && !in_eye(x, y);
	};

	std::vector<uint8_t> coverage;
	coverage.reserve(static_cast<size_t>(width) * height);
	for (int y = 0; y < height; y++) {
		for (int x = 0; x < width; x++) {
			int covered = 0;
			for (int i = 0; i < SAMPLES * SAMPLES; i++) covered += inside(x + (i % SAMPLES + 0.5f) / SAMPLES, y + (i / SAMPLES + 0.5f) / SAMPLES);
			coverage.push_back(static_cast<uint8_t>(covered * 0xFF / (SAMPLES * SAMPLES)));
		}
	}
	return coverage;
}

/**
 * Draw a small ghost, the sign for what is there no longer.
 * @param r The place. The ghost fills it.
 * @param colour The colour.
 */
void DrawGhost(const Rect &r, Colour colour)
{
	if (r.left > r.right || r.top > r.bottom) return;
	GfxBlendRect(r, colour, GetGhostCoverage(r.Width(), r.Height()).data());
}

/** Takes the pixels of a picture as they are in its file. */
class PictureReader : public SpriteEncoder {
public:
	PicturePixels picture{}; ///< The picture.

	PictureReader()
	{
		this->SetIs32BppSupported(true);
		this->SetSupportsMissingZoomLevels(true);
	}

	Sprite *Encode(SpriteType, const SpriteLoader::SpriteCollection &sprite, SpriteAllocator &) override
	{
		const SpriteLoader::Sprite &source = sprite[ZoomLevel::Normal];
		if (source.data == nullptr) return nullptr;
		this->picture.width = source.width;
		this->picture.height = source.height;
		this->picture.pixels.reserve(static_cast<size_t>(source.width) * source.height);
		for (int i = 0; i < source.width * source.height; i++) this->picture.pixels.emplace_back(source.data[i].r, source.data[i].g, source.data[i].b, source.data[i].a);
		return nullptr;
	}
};

/**
 * Read the pixels of a picture, to make something else of them.
 * @param sprite The picture, at an interface size of 100%.
 * @return The pixels, or none if there is no such picture.
 */
PicturePixels ReadPicture(SpriteID sprite)
{
	if (!SpriteExists(sprite)) return {};

	PictureReader reader;
	UniquePtrSpriteAllocator allocator;
	GetRawSprite(sprite, SpriteType::Normal, LOW_ZOOM_ALL_BITS, &allocator, &reader);
	return std::move(reader.picture);
}

/**
 * Find out how much room is left empty at the left and at the right of a picture.
 * @param sprite The picture.
 * @return The first and the last column with something in it that can be seen, counted in pixels at an interface size of 100%. The last one is less than the first one if there is nothing.
 */
std::pair<int, int> GetVisibleColumns(SpriteID sprite)
{
	static constexpr uint8_t LEAST_ALPHA = 64; // The outermost pixels of a soft shadow do not count.

	const PicturePixels picture = ReadPicture(sprite);
	int first = picture.width;
	int last = -1;
	for (size_t i = 0; i < picture.pixels.size(); i++) {
		if (picture.pixels[i].a < LEAST_ALPHA) continue;
		const int column = static_cast<int>(i % picture.width);
		first = std::min(first, column);
		last = std::max(last, column);
	}
	return {first, last};
}

/**
 * Draw the shape of a picture in one colour.
 * @param sprite The picture. Only how much of each pixel it covers counts.
 * @param x The left side of the picture.
 * @param y The top of the picture.
 * @param colour The colour.
 */
void DrawShape(SpriteID sprite, int x, int y, Colour colour)
{
	struct Shape {
		int width = 0;
		int height = 0;
		std::vector<uint8_t> coverage{};
	};
	static std::map<SpriteID, Shape> shapes;

	auto [it, unknown] = shapes.try_emplace(sprite);
	Shape &shape = it->second;
	if (unknown) {
		const PicturePixels picture = ReadPicture(sprite);
		shape.width = picture.width;
		shape.height = picture.height;
		for (const Colour &c : picture.pixels) shape.coverage.push_back(c.a);
	}
	if (!shape.coverage.empty()) GfxBlendRect({x, y, x + shape.width - 1, y + shape.height - 1}, colour, shape.coverage.data());
}

/**
 * Draw a vehicle that stands behind the name of a station.
 * @param number The number of the vehicle, in the order of plates.py.
 * @param x Where its place begins.
 * @param y The line that the letters stand on.
 * @param colour The colour of the vehicle.
 * @param line The colour of the fine line around it.
 * @param scale Its size in percent.
 */
void DrawNameVehicle(uint number, int x, int y, Colour colour, Colour line, int scale)
{
	const auto larger = std::ranges::upper_bound(SHARP_POINTER_SCALES, static_cast<uint>(scale));
	const uint scale_index = larger == std::begin(SHARP_POINTER_SCALES) ? 0 : static_cast<uint>(std::distance(std::begin(SHARP_POINTER_SCALES), larger)) - 1;
	const SpriteID sprite = SPR_NAME_VEHICLES_BASE + scale_index * NAME_VEHICLE_COUNT + 2 * number;

	/* The pictures have a margin of two units, and 10 units above the line. */
	x -= SHARP_POINTER_SCALES[scale_index] * 7 / 400;
	y -= SHARP_POINTER_SCALES[scale_index] * 12 / 100;
	DrawShape(sprite + 1, x, y, line);
	DrawShape(sprite, x, y, colour);
}

static constexpr float MARKER_SHADOW_REACH = 0.025f; ///< How far the shadow of a marker reaches, in pixels for each percent of the interface size.
static constexpr float MARKER_SHADOW_DROP = 0.01f;   ///< How far below the marker its shadow lies, in the same unit.

/**
 * Get the room that the shadow of a marker needs on every side.
 * @return The room in pixels.
 */
int GetMarkerMargin()
{
	return static_cast<int>(std::ceil((MARKER_SHADOW_REACH + MARKER_SHADOW_DROP) * _gui_scale)) + 1;
}

/**
 * Work out the shape of a marker: a box with round corners, and a pointer below the middle of it.
 * @param width The width of the box in pixels.
 * @param height The height of the box in pixels.
 * @param pointer The height of the pointer in pixels.
 * @param line_width The width of the line around the marker in pixels.
 * @return How much of each pixel is covered.
 */
MarkerShape MakeMarkerShape(int width, int height, int pointer, float line_width)
{
	MarkerShape shape;
	shape.margin = GetMarkerMargin();
	shape.width = width + 2 * shape.margin;
	shape.height = height + pointer + 2 * shape.margin;
	const size_t size = static_cast<size_t>(shape.width) * shape.height;
	shape.glass.resize(size);
	shape.line.resize(size);
	shape.shadow.resize(size);

	const float radius = std::min({_gui_scale * 0.03f, width / 2.0f, height / 2.0f});
	const float half = std::min(_gui_scale * 0.05f, width / 2.0f); // Half the width of the pointer where it leaves the box.
	const float inside = std::min(_gui_scale * 0.02f, height / 2.0f); // How far the pointer goes on inside of the box, so that no line runs between them.
	const float tip_x = width / 2 + 0.5f;
	const float tip_y = height + pointer;
	const float side = std::hypot(half, static_cast<float>(pointer));

	/* How far a point is from the edge of the marker, less than nothing inside of it. */
	auto distance = [&](float x, float y) {
		const float dx = std::abs(x - width / 2.0f) - (width / 2.0f - radius);
		const float dy = std::abs(y - height / 2.0f) - (height / 2.0f - radius);
		const float box = std::hypot(std::max(dx, 0.0f), std::max(dy, 0.0f)) + std::min(std::max(dx, dy), 0.0f) - radius;
		const float from_tip = std::abs(x - tip_x);
		const bool beyond_tip = from_tip * half + (tip_y - y) * pointer < 0.0f;
		const float sides = beyond_tip ? std::hypot(from_tip, y - tip_y) : (from_tip * pointer + (y - tip_y) * half) / side;
		return std::min(box, std::max(sides, height - inside - y));
	};

	size_t i = 0;
	for (int row = 0; row < shape.height; row++) {
		for (int column = 0; column < shape.width; column++, i++) {
			const float x = column - shape.margin + 0.5f;
			const float y = row - shape.margin + 0.5f;
			const float d = distance(x, y);
			const float all = std::clamp(0.5f - d, 0.0f, 1.0f);
			const float glass = std::clamp(0.5f - d - line_width, 0.0f, 1.0f);
			const float shadow = std::clamp(1.0f - distance(x, y - MARKER_SHADOW_DROP * _gui_scale) / (MARKER_SHADOW_REACH * _gui_scale), 0.0f, 1.0f);
			shape.glass[i] = static_cast<uint8_t>(glass * 0xFF);
			shape.line[i] = static_cast<uint8_t>((all - glass) * 0xFF);
			shape.shadow[i] = static_cast<uint8_t>((1.0f - all) * shadow * 0xFF);
		}
	}
	return shape;
}

/**
 * Draw the box of a marker on the map, with its pointer and a soft shadow around both.
 * @param r The place of the box. The pointer begins below it, and its tip is below the pixel at half of the width.
 * @param pointer The height of the pointer in pixels.
 * @param glass The colour of the ground.
 * @param line The colour of the line around it.
 * @param line_width The width of this line in pixels.
 */
void DrawMarkerBox(const Rect &r, int pointer, Colour glass, Colour line, float line_width)
{
	static constexpr Colour SHADOW{0, 0, 0, 60};
	static constexpr size_t MAX_SHAPES = 64;

	/* The map is drawn in small pieces and often, and most markers have one of a few sizes. */
	static std::map<std::tuple<int, int, int, int, float>, MarkerShape> shapes;
	const std::tuple key{_gui_scale, r.Width(), r.Height(), pointer, line_width};
	auto it = shapes.find(key);
	if (it == shapes.end()) {
		if (shapes.size() >= MAX_SHAPES) shapes.clear();
		it = shapes.emplace(key, MakeMarkerShape(r.Width(), r.Height(), pointer, line_width)).first;
	}

	const MarkerShape &shape = it->second;
	const Rect area = Rect{r.left, r.top, r.right, r.bottom + pointer}.Expand(shape.margin);
	GfxBlendRect(area, SHADOW, shape.shadow.data());
	GfxBlendRect(area, glass, shape.glass.data());
	GfxBlendRect(area, line, shape.line.data());
}

/**
 * Get the width of a small picture on a marker.
 * @param height The height of the picture in pixels.
 * @return The width in pixels.
 */
int GetMarkerPictureWidth(int height)
{
	return CeilDiv(height * 10, 9);
}

/**
 * Work out a small picture for a marker. It is made of a few straight lines, so it is sharp in every size.
 * @param picture The picture.
 * @param height The height in pixels.
 * @return How much of each pixel is covered, row by row, #GetMarkerPictureWidth pixels in each.
 */
std::vector<uint8_t> MakeMarkerPicture(MarkerPicture picture, int height)
{
	static constexpr int SAMPLES = 8; // In each direction of a pixel.
	using Corners = std::vector<std::pair<float, float>>;

	/* The pictures are 10 units wide and 9 units high. A second outline inside of the first one is a hole. */
	std::vector<Corners> outlines;
	auto add_ring = [&outlines](float radius) {
		static constexpr int CORNERS = 24;
		Corners &ring = outlines.emplace_back();
		for (int i = 0; i < CORNERS; i++) {
			const float angle = i * 2.0f * 3.14159265f / CORNERS;
			ring.emplace_back(5.0f + radius * std::cos(angle), 4.5f + radius * std::sin(angle));
		}
	};
	switch (picture) {
		case MarkerPicture::Waypoint:
			outlines = {{{1.6f, 0.0f}, {3.0f, 0.0f}, {3.0f, 0.3f}, {9.2f, 2.7f}, {3.0f, 5.1f}, {3.0f, 9.0f}, {1.6f, 9.0f}}};
			break;

		case MarkerPicture::Depot:
			outlines = {{{0.0f, 3.4f}, {5.0f, 0.0f}, {10.0f, 3.4f}, {10.0f, 9.0f}, {7.7f, 9.0f}, {7.7f, 4.8f}, {2.3f, 4.8f}, {2.3f, 9.0f}, {0.0f, 9.0f}}};
			break;

		case MarkerPicture::Passed:
			outlines = {{{0.0f, 3.6f}, {5.4f, 3.6f}, {5.4f, 1.0f}, {10.0f, 4.5f}, {5.4f, 8.0f}, {5.4f, 5.4f}, {0.0f, 5.4f}}};
			break;

		case MarkerPicture::NotOrdered:
			add_ring(3.2f);
			add_ring(1.7f);
			break;

		default:
			break;
	}

	auto is_covered = [&outlines](float x, float y) {
		bool covered = false;
		for (const Corners &corners : outlines) {
			for (size_t i = 0, j = corners.size() - 1; i < corners.size(); j = i++) {
				const auto &[x0, y0] = corners[i];
				const auto &[x1, y1] = corners[j];
				if ((y0 > y) != (y1 > y) && x < (x1 - x0) * (y - y0) / (y1 - y0) + x0) covered = !covered;
			}
		}
		return covered;
	};

	const int width = GetMarkerPictureWidth(height);
	const float unit = height / 9.0f;
	std::vector<uint8_t> coverage;
	coverage.reserve(static_cast<size_t>(width) * height);
	for (int y = 0; y < height; y++) {
		for (int x = 0; x < width; x++) {
			int covered = 0;
			for (int i = 0; i < SAMPLES * SAMPLES; i++) {
				covered += is_covered((x + (i % SAMPLES + 0.5f) / SAMPLES) / unit, (y + (i / SAMPLES + 0.5f) / SAMPLES) / unit);
			}
			coverage.push_back(static_cast<uint8_t>(covered * 0xFF / (SAMPLES * SAMPLES)));
		}
	}
	return coverage;
}

/**
 * Draw a small picture on a marker.
 * @param picture The picture.
 * @param x The left side of the picture.
 * @param y The top of the picture.
 * @param height The height of the picture in pixels.
 * @param colour The colour.
 */
void DrawMarkerPicture(MarkerPicture picture, int x, int y, int height, Colour colour)
{
	if (picture == MarkerPicture::None || height <= 0) return;

	static std::map<std::pair<MarkerPicture, int>, std::vector<uint8_t>> pictures;
	auto [it, unknown] = pictures.try_emplace({picture, height});
	if (unknown) it->second = MakeMarkerPicture(picture, height);
	GfxBlendRect({x, y, x + GetMarkerPictureWidth(height) - 1, y + height - 1}, colour, it->second.data());
}

/**
 * Draw a button without anything on it.
 * @param r The place of the button.
 * @param colour The colour of the button.
 * @param pressed Whether the button is pressed.
 */
void DrawLightButton(const Rect &r, Colours colour, bool pressed)
{
	const LightShades &shades = GetLightShades(colour);
	DrawRoundedBox(r, pressed ? shades.pressed : shades.button, pressed ? shades.pressed_line : shades.button_line, GetLightHairWidth(), GetLightButtonRadius());
}

/**
 * Draw a field that holds something, such as a list or a line of text.
 * @param r The place of the field.
 * @param colour The colour of the window.
 */
void DrawLightField(const Rect &r, Colours colour)
{
	GfxBlendRect(r, GetLightShades(colour).list);
}

/**
 * Draw the ground of something that is chosen, such as a row of a list.
 * @param r The place.
 * @param colour The colour of the window.
 */
void DrawLightChoice(const Rect &r, Colours colour)
{
	const LightShades &shades = GetLightShades(colour);
	DrawRoundedBox(r, shades.pressed, shades.pressed_line, GetLightHairWidth(), GetLightButtonRadius());
}

/**
 * Draw the ground of the line that the mouse is on in a menu.
 * @param r The place.
 */
void DrawLightMenuChoice(const Rect &r)
{
	DrawRoundedBox(r, LIGHT_GOLD, LIGHT_GOLD_LINE, GetLightHairWidth(), GetLightButtonRadius());
}

/**
 * Let something fade that cannot be used now.
 * @param r The place.
 * @param colour The colour of the window.
 */
void DrawLightDisabled(const Rect &r, Colours colour)
{
	Colour ground = GetLightShades(colour).ground;
	ground.a = 150;
	GfxBlendRect(r, ground);
}

/**
 * Draw in the light look what #DrawFrameRect was asked for.
 * @param r The place of the frame.
 * @param colour The colour of the frame.
 * @param flags How it is drawn.
 */
void DrawLightFrameRect(const Rect &r, Colours colour, FrameFlags flags)
{
	colour = GetLightButtonColour(colour);
	const LightShades &shades = GetLightShades(colour);
	if (flags.Test(FrameFlag::BorderOnly)) {
		/* A white frame marks what is chosen. White would not be seen now. */
		if (colour == Colours::White) {
			DrawRoundedFrame(r, LIGHT_GOLD_FRAME, std::max(2, GetLightLineWidth()), GetLightButtonRadius());
		} else {
			DrawRoundedFrame(r, shades.button_line, GetLightHairWidth(), GetLightButtonRadius());
		}
	} else if (flags.All({FrameFlag::Lowered, FrameFlag::Darkened})) {
		DrawRoundedBox(r, shades.list, shades.button_line, GetLightHairWidth(), GetLightButtonRadius());
	} else {
		DrawLightButton(r, colour, flags.Test(FrameFlag::Lowered));
	}
}

/* == Windows == */

/**
 * Does a window have a thin line around it, and round corners?
 * @param w The window.
 * @return \c true if it does.
 */
bool HasLightFrame(const Window *w)
{
	if (!HasLightLook()) return false;

	switch (w->window_class) {
		case WindowClass::MainWindow:
		case WindowClass::Console:
		case WindowClass::Bootstrap:
		case WindowClass::Highscore:
		case WindowClass::Endscreen:
			return false;

		default:
			return true;
	}
}

/**
 * Is this one of the windows with a bar that shows how far something is: a new world, the way into the game of somebody else, a search or a download?
 * @param w The window.
 * @return \c true if it is.
 */
bool HasProgressBar(const Window *w)
{
	return w->window_class == WindowClass::ModalProgress || w->window_class == WindowClass::NetworkStatus || w->window_class == WindowClass::GameFiles;
}

/**
 * Get the colour that a window has in the light look. The windows with a bar stand before or in place of the main menu, so they are brown as it is; in the traditional look they are grey.
 * @param w The window.
 * @param colour The colour it has in the traditional look.
 * @return The colour to use.
 */
Colours GetLightWindowColour(const Window *w, Colours colour)
{
	return HasProgressBar(w) ? Colours::Brown : colour;
}

/**
 * Get the colour of a window.
 * @param w The window.
 * @return The colour of its title bar, or else of its ground.
 */
static Colours GetWindowColour(const Window *w)
{
	for (WidgetType type : {WWT_CAPTION, WWT_PANEL, WWT_IMGBTN, WWT_PUSHTXTBTN}) {
		if (const NWidgetCore *widget = dynamic_cast<const NWidgetCore *>(w->nested_root->GetWidgetOfType(type)); widget != nullptr && widget->colour < Colours::End) return GetLightWindowColour(w, widget->colour);
	}
	return GetLightWindowColour(w, Colours::Grey);
}

/**
 * Get the colour of a list that opens at a button. A yellow button takes the colour of its window in the light look, so its list has to do the same.
 * @param parent The window with the button.
 * @param colour The colour of the button.
 * @return The colour for the list.
 */
Colours GetLightListColour(const Window *parent, Colours colour)
{
	if (!HasLightLook() || colour != Colours::Yellow) return colour;
	const Colours window_colour = GetWindowColour(parent);
	return window_colour == Colours::Red ? colour : window_colour;
}

/**
 * Get which corners of a window are round. Those at the edge of the screen that a bar belongs to are not.
 * @param w The window.
 * @return The corners.
 */
static RectCorners GetWindowCorners(const Window *w)
{
	switch (w->window_class) {
		case WindowClass::MainToolbar: return {RectCorner::BottomLeft, RectCorner::BottomRight};
		case WindowClass::Statusbar: return {RectCorner::TopLeft, RectCorner::TopRight};
		default: return ALL_RECT_CORNERS;
	}
}

/**
 * Get the part that two rectangles have in common.
 * @param a One rectangle.
 * @param b The other one.
 * @return The common part, or \c std::nullopt if there is none.
 */
static std::optional<Rect> GetCommonPart(const Rect &a, const Rect &b)
{
	const Rect r{std::max(a.left, b.left), std::max(a.top, b.top), std::min(a.right, b.right), std::min(a.bottom, b.bottom)};
	if (r.left > r.right || r.top > r.bottom) return std::nullopt;
	return r;
}

/**
 * Get the place of a window.
 * @param w The window.
 * @return The place on the screen.
 */
static Rect GetWindowRect(const Window *w)
{
	return {w->left, w->top, w->left + w->width - 1, w->top + w->height - 1};
}

/** An empty rectangle. */
static constexpr Rect NO_RECT{0, 0, -1, -1};

/**
 * Get the squares in the round corners of a window. Through a part of them one can see what is behind it.
 * @param w The window.
 * @return Their places on the screen. Those of the other corners are empty.
 */
std::array<Rect, to_underlying(RectCorner::End)> GetRoundCorners(const Window *w)
{
	std::array<Rect, to_underlying(RectCorner::End)> squares{NO_RECT, NO_RECT, NO_RECT, NO_RECT};
	if (!HasLightFrame(w)) return squares;

	const Rect window = GetWindowRect(w);
	const int radius = std::min({GetLightRadius(w->scale), w->width / 2, w->height / 2});
	const RectCorners corners = GetWindowCorners(w);
	for (RectCorner corner : _corners) {
		if (radius > 0 && corners.Test(corner)) squares[to_underlying(corner)] = GetCornerSquare(window, radius, corner);
	}
	return squares;
}

/**
 * Before a window is drawn, remember what is behind its round corners.
 * @param w The window.
 * @param area The part of the screen that is drawn.
 * @param drawn_behind Whether everything behind the window has just been drawn in that part. If not, the window itself is still there.
 */
void LookBehindRoundCorners(Window *w, const Rect &area, bool drawn_behind)
{
	const auto squares = GetRoundCorners(w);
	const Rect window = GetWindowRect(w);
	const int radius = std::min({GetLightRadius(w->scale), w->width / 2, w->height / 2});

	if (w->round_corners == nullptr) w->round_corners = std::make_unique<RoundCorners>();
	RoundCorners &round = *w->round_corners;
	if (round.radius != radius || round.window.left != window.left || round.window.top != window.top || round.window.right != window.right || round.window.bottom != window.bottom) {
		round.window = window;
		round.radius = radius;
		for (auto &behind : round.behind) behind.assign(static_cast<size_t>(radius) * radius, Colour{0u});
	}
	if (!drawn_behind) return;

	Blitter *blitter = BlitterFactory::GetCurrentBlitter();
	bool ready = false;
	for (uint i = 0; i < squares.size(); i++) {
		auto part = GetCommonPart(squares[i], area);
		if (!part.has_value()) continue;
		if (!ready) {
			/* Other threads may still draw the world there. */
			ViewportDoDrawProcessAllPending();
			ready = true;
		}
		for (int y = part->top; y <= part->bottom; y++) {
			for (int x = part->left; x <= part->right; x++) {
				Colour &behind = round.behind[i][(y - squares[i].top) * radius + x - squares[i].left];
				behind = blitter->GetPixel32(_screen.dst_ptr, x, y);
				behind.a = 0xFF;
			}
		}
	}
}

/**
 * After a window has been drawn, draw the line around it, and let its round corners show what is behind it.
 * @param w The window. #LookBehindRoundCorners has been called for it.
 * @param area The part of the screen that is drawn.
 */
void DrawLightWindowFrame(Window *w, const Rect &area)
{
	const Colour line = [w]() {
		if (w->flags.Test(WindowFlag::WhiteBorder)) return LIGHT_GOLD_FRAME;
		if (w->window_class == WindowClass::ToolTips) return Colour{206, 178, 96};
		if (w->window_class == WindowClass::News && w->GetWidget<NWidgetBase>(WID_N_PANEL) != nullptr) return NEWSPAPER_EDGE; // Printed on paper.
		return GetLightShades(GetWindowColour(w)).line;
	}();
	const int width = GetLightLineWidth(w->scale); // The main toolbar and the main menu have a scale of their own.
	const RectCorners corners = GetWindowCorners(w);
	const auto squares = GetRoundCorners(w);
	const RoundCorners &round = *w->round_corners;
	const int radius = round.radius;
	const bool top = w->window_class != WindowClass::MainToolbar;
	const bool bottom = w->window_class != WindowClass::Statusbar;

	/* The straight lines, as seen from the window. */
	auto indent = [&corners, radius](RectCorner corner) { return corners.Test(corner) ? radius : 0; };
	if (top) GfxBlendRect({indent(RectCorner::TopLeft), 0, w->width - 1 - indent(RectCorner::TopRight), width - 1}, line);
	if (bottom) GfxBlendRect({indent(RectCorner::BottomLeft), w->height - width, w->width - 1 - indent(RectCorner::BottomRight), w->height - 1}, line);
	GfxBlendRect({0, indent(RectCorner::TopLeft), width - 1, w->height - 1 - indent(RectCorner::BottomLeft)}, line);
	GfxBlendRect({w->width - width, indent(RectCorner::TopRight), w->width - 1, w->height - 1 - indent(RectCorner::BottomRight)}, line);

	/* The corners, pixel by pixel: what is behind, the line, and the window itself. */
	Blitter *blitter = BlitterFactory::GetCurrentBlitter();
	const int inner = std::max(0, radius - width);
	for (RectCorner corner : _corners) {
		const Rect &square = squares[to_underlying(corner)];
		auto part = GetCommonPart(square, area);
		if (!part.has_value()) continue;

		const std::vector<uint8_t> &outside = GetCornerCoverage(radius, corner);
		const std::vector<uint8_t> &inside = GetCornerCoverage(inner, corner);
		const int inner_left = corner == RectCorner::TopLeft || corner == RectCorner::BottomLeft ? width : 0;
		const int inner_top = corner == RectCorner::TopLeft || corner == RectCorner::TopRight ? width : 0;
		bool seen = true;
		for (int y = part->top; y <= part->bottom; y++) {
			for (int x = part->left; x <= part->right; x++) {
				const int column = x - square.left;
				const int row = y - square.top;
				const uint window_part = IsInsideBS(column, inner_left, inner) && IsInsideBS(row, inner_top, inner) ? inside[(row - inner_top) * inner + column - inner_left] : 0;
				if (window_part == 0xFF) continue;

				const uint line_part = outside[row * radius + column] - std::min<uint>(outside[row * radius + column], window_part);
				const uint behind_part = 0xFF - window_part - line_part;
				const Colour behind = round.behind[to_underlying(corner)][row * radius + column];
				if (behind.a == 0) seen = false;
				const Colour window = blitter->GetPixel32(_screen.dst_ptr, x, y);
				auto mix = [&](uint8_t b, uint8_t l, uint8_t w) { return static_cast<uint8_t>((b * behind_part + l * line_part + w * window_part) / 0xFF); };
				const Colour pixel{mix(behind.r, line.r, window.r), mix(behind.g, line.g, window.g), mix(behind.b, line.b, window.b)};
				blitter->BlendRect(blitter->MoveTo(_screen.dst_ptr, x, y), 1, 1, pixel, nullptr, 0);
			}
		}

		/* A new window, or one that was moved: once more, with all that is behind it. */
		if (!seen) SetPendingDirtyBlocks(square.left, square.top, square.right + 1, square.bottom + 1);
	}
}

/**
 * Something has been drawn behind other windows. Where it can be seen through their round corners, these have to be drawn once more.
 * @param w The window that was drawn.
 * @param area The part of the screen that was drawn.
 */
void RedrawRoundCornersInFront(const Window *w, const Rect &area)
{
	for (const Window *v : Window::IterateFromBack<const Window>(w->z_front)) {
		if (!MayBeShown(v) || !GetCommonPart(GetWindowRect(v), area).has_value()) continue;
		for (const Rect &square : GetRoundCorners(v)) {
			if (GetCommonPart(square, area).has_value()) SetPendingDirtyBlocks(square.left, square.top, square.right + 1, square.bottom + 1);
		}
	}
}

/*
 * This file is part of OpenTTD.
 * OpenTTD is free software; you can redistribute it and/or modify it under the terms of the GNU General Public License as published by the Free Software Foundation, version 2.
 * OpenTTD is distributed in the hope that it will be useful, but WITHOUT ANY WARRANTY; without even the implied warranty of MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.
 * See the GNU General Public License for more details. You should have received a copy of the GNU General Public License along with OpenTTD. If not, see <https://www.gnu.org/licenses/old-licenses/gpl-2.0>.
 */

/** @file light_look.h The light look of the windows: one thin line, round corners, light grounds and dark letters. */

#ifndef LIGHT_LOOK_H
#define LIGHT_LOOK_H

#include "palette_func.h"
#include "window_gui.h"

class TrainMotion;

/** What a window of one of the sixteen colours is drawn with. */
struct LightShades {
	Colour ground;          ///< Ground of the window.
	Colour title;           ///< Title bar.
	TextColour title_text;  ///< Letters and marks on the title bar.
	Colour line;            ///< Line around the window.
	Colour list;            ///< Ground of lists and other fields in the window. A little lighter than the window.
	Colour row_line;        ///< Line between two rows of a list.
	Colour button;          ///< Ground of a button. Lighter than a list.
	Colour button_line;     ///< Line around a button.
	Colour pressed;         ///< Ground of a button that is pressed, and of a row that is chosen.
	Colour pressed_line;    ///< Line around either of them.
	Colour track;           ///< Track of a scrollbar.
	Colour handle;          ///< Handle of a scrollbar.
};

static constexpr Colour LIGHT_GOLD{255, 214, 112};     ///< What the mouse is on in a menu.
static constexpr Colour LIGHT_GOLD_LINE{222, 160, 40}; ///< Line around it.
static constexpr Colour LIGHT_GOLD_FRAME{246, 166, 32}; ///< Frame around something that is chosen from a few pictures.
static constexpr Colour LIGHT_PAPER{255, 255, 255};    ///< Ground of graphs and of text that is typed.
static constexpr Colour LIGHT_INK{16, 16, 16};         ///< Letters and lines.

/** The corners of a rectangle. */
enum class RectCorner : uint8_t {
	TopLeft,
	TopRight,
	BottomLeft,
	BottomRight,

	End, ///< End marker.
};

/** Bitset of the corners of a rectangle. */
using RectCorners = EnumBitSet<RectCorner, uint8_t>;

static constexpr RectCorners ALL_RECT_CORNERS{RectCorner::TopLeft, RectCorner::TopRight, RectCorner::BottomLeft, RectCorner::BottomRight}; ///< All corners of a rectangle.

/** What can be seen behind the round corners of a window. */
struct RoundCorners {
	Rect window{};  ///< Where on the screen the window was when this was seen.
	int radius = 0; ///< Radius of the corners at that time.
	std::array<std::vector<Colour>, to_underlying(RectCorner::End)> behind{}; ///< The pixels of each corner, row by row. Those without alpha have not been seen yet.
};

/** The pixels of a picture as they are in its file. */
struct PicturePixels {
	std::vector<Colour> pixels{}; ///< The pixels, row by row.
	int width = 0; ///< Width of the picture in pixels.
	int height = 0; ///< Height of the picture in pixels.
};

/** The small pictures that say what kind of stop a marker on the map stands for. */
enum class MarkerPicture : uint8_t {
	None,       ///< No picture.
	Waypoint,   ///< A flag.
	Depot,      ///< A shed with an open door.
	Passed,     ///< An arrow: the vehicle goes through without a stop.
	NotOrdered, ///< A ring: the vehicle stops, though its orders do not say so.

	End, ///< End marker.
};

/** What a marker on the map covers: a box with round corners, a pointer below the middle of it, and the shadow of both. */
struct MarkerShape {
	int margin = 0; ///< How far the shadow reaches beyond the box, and beyond the tip of the pointer, in pixels.
	int width = 0; ///< Width of all of it in pixels.
	int height = 0; ///< Height of all of it in pixels.
	std::vector<uint8_t> glass{}; ///< How much of each pixel is inside of the line, from 0 to 255, row by row.
	std::vector<uint8_t> line{}; ///< How much of each pixel the line covers.
	std::vector<uint8_t> shadow{}; ///< How dark the shadow is in each pixel.
};

extern bool _light_ground; ///< Letters are drawn on a light ground now, so they have to be dark.
extern bool _telling_colours; ///< The colour of the letters that are drawn now says something, such as a warning. So orange, gold and yellow become an orange on a light ground, and not a colour that is nearly black.
extern bool _town_name_on_glass; ///< The text that is drawn now is the name of a town on its light glass, where its rating of the company has colours of its own.

bool HasLightLook();
void ApplyWindowLook();
bool HasLightFrame(const Window *w);
const LightShades &GetLightShades(Colours colour);
Colour MixColours(Colour a, Colour b, uint8_t percent);
ExtendedTextColour GetColourOnLightGround(ExtendedTextColour colour);
PixelColour GetColourOnPaper(PixelColour colour);

Point GetAlignedPosition(const Rect &r, const Dimension &d, Alignment align); // widget.cpp
Rect GetLetterBounds(std::string_view text, FontSize fs); // widget.cpp
Rect GetPictureArea(const Rect &r);

int GetLightLineWidth(int scale = _gui_scale);
int GetLightHairWidth();
int GetLightRadius(int scale = _gui_scale);
int GetLightButtonRadius();

void DrawRoundedRect(const Rect &r, Colour colour, int radius, RectCorners corners = ALL_RECT_CORNERS);
void DrawRoundedBox(const Rect &r, Colour colour, Colour line, int width, int radius, RectCorners corners = ALL_RECT_CORNERS);
void DrawRoundedFrame(const Rect &r, Colour line, int width, int radius, RectCorners corners = ALL_RECT_CORNERS);

void DrawRoundedMask(const Rect &r, Colour colour, int radius);
void DrawPixels(const Rect &r, std::span<const Colour> pixels, const DrawPixelInfo *dpi = nullptr);
void DrawSmoothLine(std::span<const Point> points, Colour colour, int width, int dash);
void DrawGoldenStar(const Rect &r);
std::vector<uint8_t> GetGhostCoverage(int width, int height);
void DrawGhost(const Rect &r, Colour colour);
PicturePixels ReadPicture(SpriteID sprite);
std::pair<int, int> GetVisibleColumns(SpriteID sprite);
void DrawShape(SpriteID sprite, int x, int y, Colour colour);
void DrawNameVehicle(uint number, int x, int y, Colour colour, Colour line, int scale = _gui_scale);

int GetMarkerMargin();
MarkerShape MakeMarkerShape(int width, int height, int pointer, float line_width);
void DrawMarkerBox(const Rect &r, int pointer, Colour glass, Colour line, float line_width);
int GetMarkerPictureWidth(int height);
std::vector<uint8_t> MakeMarkerPicture(MarkerPicture picture, int height);
void DrawMarkerPicture(MarkerPicture picture, int x, int y, int height, Colour colour);

void DrawLightText(const Rect &r, ExtendedTextColour colour, std::string_view str, Alignment align, FontSize fs = FontSize::Normal);
void DrawLightButton(const Rect &r, Colours colour, bool pressed);
void DrawLightField(const Rect &r, Colours colour);
void DrawLightChoice(const Rect &r, Colours colour);
void DrawLightMenuChoice(const Rect &r);
void DrawLightDisabled(const Rect &r, Colours colour);
void DrawLightFrameRect(const Rect &r, Colours colour, FrameFlags flags);

void DrawLightTitleGround(const Window *w);
std::optional<Dimension> GetLightPictureButtonSize(SpriteID sprite);
Rect GetLightButtonRect(const Window *w, const Rect &r);
Colours GetLightButtonColour(Colours colour);
bool HasProgressBar(const Window *w);
Colours GetLightWindowColour(const Window *w, Colours colour);
Colours GetLightListColour(const Window *parent, Colours colour);
void DrawLightDisabledWidget(const Window *w, const Rect &r, Colours colour);
void DrawLightWidget(const Window *w, const NWidgetLeaf *widget, const Rect &r, const std::string &text);
void DrawLightBackground(const Window *w, const NWidgetBackground *widget, const Rect &r, const std::string &text);
void DrawLightScrollbar(const Rect &r, Colours colour, bool horizontal, bool up_pressed, bool handle_pressed, bool down_pressed, std::pair<int, int> handle);

void DrawChosenRow(const Rect &row, std::optional<PixelColour> traditional = std::nullopt);
void DrawChosenLine(int left, int right, int y);
void DrawListGround(const Rect &r, PixelColour traditional);
void DrawHeadingGround(const Rect &r, Colours colour, Shade traditional);

void MakeRoomForTrain(Dimension &size);
void DrawProgressBar(const Rect &r, uint progress, std::string_view text, TrainMotion &motion);
void DrawColourPatch(const Rect &r, Colours colour);
void DrawLegendColour(const Rect &r, PixelColour colour, PixelColour line = PC_BLACK);
void DrawLegendColour(const Rect &r, Colour colour);
void DrawLightWarning(const Rect &r);

std::array<Rect, to_underlying(RectCorner::End)> GetRoundCorners(const Window *w);
void LookBehindRoundCorners(Window *w, const Rect &area, bool drawn_behind);
void DrawLightWindowFrame(Window *w, const Rect &area);
void RedrawRoundCornersInFront(const Window *w, const Rect &area);

#endif /* LIGHT_LOOK_H */

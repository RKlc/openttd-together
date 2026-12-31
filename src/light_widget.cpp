/*
 * This file is part of OpenTTD.
 * OpenTTD is free software; you can redistribute it and/or modify it under the terms of the GNU General Public License as published by the Free Software Foundation, version 2.
 * OpenTTD is distributed in the hope that it will be useful, but WITHOUT ANY WARRANTY; without even the implied warranty of MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.
 * See the GNU General Public License for more details. You should have received a copy of the GNU General Public License along with OpenTTD. If not, see <https://www.gnu.org/licenses/old-licenses/gpl-2.0>.
 */

/** @file light_widget.cpp The widgets in the light look. For the traditional look see widget.cpp. */

#include "stdafx.h"
#include "light_look.h"
#include "company_func.h"
#include "core/utf8.hpp"
#include "core/backup_type.hpp"
#include "core/geometry_func.hpp"
#include "gfx_func.h"
#include "loading_pictures.h"
#include "querystring_gui.h"
#include "settings_gui.h"
#include "spritecache.h"
#include "strings_func.h"
#include "toolbar_icons.h"
#include "zoom_func.h"

#include "widgets/news_widget.h"

#include "table/control_codes.h"
#include "table/sprites.h"
#include "table/strings.h"

#include "safeguards.h"

/**
 * Get the title bar of a window.
 * @param w The window.
 * @return The widget with the title if it is at the very top of the window, or \c nullptr if there is none.
 */
static const NWidgetCore *GetTitle(const Window *w)
{
	const NWidgetCore *title = w->window_class == WindowClass::News ?
			w->GetWidget<NWidgetCore>(WID_N_CAPTION) : // The window draws it itself, so that nobody can move the message.
			dynamic_cast<const NWidgetCore *>(w->nested_root->GetWidgetOfType(WWT_CAPTION));
	return title != nullptr && title->pos_y == 0 && title->current_y != 0 ? title : nullptr;
}

/** What the widgets of a window have to know about it while they are drawn. */
struct LightWindow {
	const Window *window = nullptr;       ///< The window that is drawn.
	int title_height = 0;                 ///< Height of its title bar.
	Colours colour = Colours::Invalid;    ///< The colour of the window.
	const LightShades *title = nullptr;   ///< The shades of the title bar: those of the company that the window belongs to, or of the window.
};
static LightWindow _light_window;

/**
 * Before the widgets of a window are drawn, draw its ground and that of its title bar, and remember what the widgets have to know.
 * @param w The window.
 */
void DrawLightTitleGround(const Window *w)
{
	const NWidgetCore *title = GetTitle(w);
	_light_window.window = w;
	_light_window.title_height = 0;
	_light_window.colour = Colours::Invalid;
	_light_window.title = nullptr;
	if (title == nullptr) return;

	_light_window.title_height = title->current_y;
	_light_window.colour = GetLightWindowColour(w, title->colour < Colours::End ? title->colour : Colours::LightBlue);
	_light_window.title = &GetLightShades(w->owner < MAX_COMPANIES ? _company_colours[w->owner] : _light_window.colour);
	GfxBlendRect({0, 0, w->width - 1, _light_window.title_height - 1}, _light_window.title->title);
	GfxBlendRect({0, _light_window.title_height, w->width - 1, w->height - 1}, GetLightShades(_light_window.colour).ground); // Buttons do not fill all of their place.
}

/**
 * Get the colour that a widget is drawn in. Grey stands for no colour of its own.
 * @param w The window.
 * @param colour The colour of the widget.
 * @return The colour of the window if the widget is grey, or else its own.
 */
static Colours GetWidgetColour(const Window *w, Colours colour)
{
	if (w != _light_window.window || _light_window.colour == Colours::Invalid) return colour;
	if (colour == Colours::White && HasProgressBar(w)) return _light_window.colour;
	return colour == Colours::Grey || colour >= Colours::End ? _light_window.colour : GetLightButtonColour(colour);
}

/**
 * Get the colour of a button in the window that is drawn. The traditional look has yellow buttons in many windows, for they stand out from the dark ground;
 * now the buttons are lighter than the ground anyway, and they have its colour. Only a question, which is red, keeps them.
 * @param colour The colour of the button in the traditional look.
 * @return The colour to use.
 */
Colours GetLightButtonColour(Colours colour)
{
	if (colour != Colours::Yellow || _light_window.colour == Colours::Invalid || _light_window.colour == Colours::Red) return colour;
	return _light_window.colour;
}

/**
 * Get the place of a button: a little smaller than its widget, so that buttons do not touch each other, nor the line around the window.
 * @param w The window.
 * @param r The place of the widget.
 * @return The place of the button.
 */
Rect GetLightButtonRect(const Window *w, const Rect &r)
{
	const int gap = GetLightLineWidth();
	const int title = w == _light_window.window ? _light_window.title_height : 0;
	return {
		r.left + (r.left == 0 ? 2 * gap : gap),
		r.top + (r.top == 0 || r.top == title ? 2 * gap : gap),
		r.right - (r.right == w->width - 1 ? 2 * gap : gap),
		r.bottom - (r.bottom == w->height - 1 ? 2 * gap : gap),
	};
}

/**
 * Get the room for a picture on a button that shows nothing else.
 * @param r The place of the widget.
 * @return The part of it inside the line or the bevel around the button.
 */
Rect GetPictureArea(const Rect &r)
{
	return HasLightLook() ? r.Shrink(GetLightLineWidth() + GetLightHairWidth()) : r.Shrink(WidgetDimensions::scaled.bevel);
}

/**
 * Are the pictures of a window a row of tools? Then they stand free, and only the one in use has a button around it.
 * @param w The window.
 * @return \c true if they are.
 */
static bool IsToolbar(const Window *w)
{
	switch (w->window_class) {
		case WindowClass::MainToolbar:
		case WindowClass::BuildToolbar:
		case WindowClass::ScenarioBuildToolbar:
		case WindowClass::TransparencyToolbar:
		case WindowClass::BlueprintToolbar:
		case WindowClass::BlueprintUndoToolbar:
			return true;

		default:
			return false;
	}
}

/**
 * Write a line of text. If it goes to the middle of its place, its capitals have the same room above and below them.
 * @param r The place for it.
 * @param colour The colour of the letters.
 * @param str The text.
 * @param align The place of the text there.
 * @param fs The size of the letters.
 */
void DrawLightText(const Rect &r, ExtendedTextColour colour, std::string_view str, Alignment align, FontSize fs)
{
	if (str.empty()) return;

	int top = GetAlignedPosition(r, GetStringBoundingBox(str, fs), align).y;
	if (align.v == AlignmentV::Middle) {
		/* The text itself may ask for letters of another size, before or after a colour. */
		for (char32_t c : Utf8View(str)) {
			if (!IsInsideMM(c, SCC_CONTROL_START, SCC_CONTROL_END + 1)) break;
			if (c == SCC_TINYFONT) fs = FontSize::Small;
			if (c == SCC_BIGFONT) fs = FontSize::Large;
		}
		const Rect capital = GetLetterBounds("H", fs);
		top = CentreBounds(r.top, r.bottom, capital.Height()) - capital.top;
	}
	DrawString(r.left, r.right, top, str, colour, align, false, fs);
}

/**
 * Draw a mark in the title bar.
 * @param r The place for it.
 * @param sprite The traditional picture of the mark.
 * @param pressed Whether it is pressed.
 */
static void DrawTitleMark(const Rect &r, SpriteID sprite, bool pressed)
{
	const LightShades *title = _light_window.title;
	if (pressed && title != nullptr) DrawRoundedRect(r.Shrink(GetLightLineWidth()), MixColours(title->title, {255, 255, 255}, 30), GetLightButtonRadius());

	const TextColour colour = title != nullptr ? title->title_text : TextColour::Black; // A newspaper has no title bar.
	if (colour == TextColour::White && (sprite == SPR_ARROW_UP || sprite == SPR_ARROW_DOWN || sprite == SPR_ARROW_LEFT || sprite == SPR_ARROW_RIGHT)) {
		/* There are no light copies of the arrows, for they stand on light buttons nearly everywhere. Here only their shape counts. */
		if (const auto mark = GetSharpMark(sprite, PAL_NONE); mark.has_value()) {
			const Point p = GetAlignedPosition(r, Dimension(mark->room.Width(), mark->room.Height()), {AlignmentH::Centre, AlignmentV::Middle});
			DrawShape(mark->sprite, p.x + mark->position.x - mark->room.left, p.y + mark->position.y - mark->room.top, {255, 255, 255});
			return;
		}
	}
	AutoRestoreBackup light_marks(_light_marks, colour == TextColour::White);
	DrawSpriteIgnorePadding(sprite, sprite == SPR_CLOSEBOX ? to_underlying(colour) | (1U << PALETTE_TEXT_RECOLOUR) : PAL_NONE, r, {AlignmentH::Centre, AlignmentV::Middle});
}

/**
 * Draw a button with a picture.
 * @param w The window.
 * @param r The place of the widget.
 * @param colour The colour of the widget.
 * @param pressed Whether the button is pressed.
 * @param sprite The picture.
 * @param align The place of the picture on the button.
 */
static void DrawPictureButton(const Window *w, const Rect &r, Colours colour, bool pressed, SpriteID sprite, Alignment align)
{
	Rect button = r;
	uint size = std::min<uint>(ScaleGUITrad(TRADITIONAL_ICON_SIZE), r.Height());
	if (w->window_class == WindowClass::MainToolbar) {
		if (pressed) DrawRoundedRect(r.Shrink(GetLightHairWidth()), LIGHT_GOLD, GetLightButtonRadius());
	} else if (IsToolbar(w)) {
		if (pressed) DrawLightButton(r.Shrink(GetLightHairWidth()), colour, true);
	} else {
		button = GetLightButtonRect(w, r);
		DrawLightButton(button, colour, pressed);
		size = std::min<uint>(size, button.Height() - 2 * GetLightHairWidth());
	}
	DrawSpriteIgnorePadding(GetButtonIcon(sprite, size), PAL_NONE, button, align);
}

/* == The pictures of the four kinds of world == */

/**
 * Make another size of a picture. Every pixel of the result is the mean of all that it covers in the picture.
 * @param picture The picture.
 * @param width The new width in pixels.
 * @param height The new height in pixels.
 * @return The pixels, row by row.
 */
static std::vector<Colour> ResizePicture(const PicturePixels &picture, int width, int height)
{
	/* Light adds up in squares, nearly. */
	std::vector<float> rows(static_cast<size_t>(width) * picture.height * 3);
	auto resize = [](int from, int to, auto &&add) {
		for (int i = 0; i < to; i++) {
			const float begin = static_cast<float>(i) * from / to;
			const float end = std::max(static_cast<float>(i + 1) * from / to, begin + 1.0f);
			for (int j = static_cast<int>(begin); j < std::min<int>(from, static_cast<int>(std::ceil(end))); j++) {
				const float part = std::min<float>(end, j + 1) - std::max<float>(begin, j);
				if (part > 0) add(i, j, part);
			}
		}
	};
	std::vector<float> weights(width);
	resize(picture.width, width, [&](int x, int from, float part) {
		weights[x] += part;
		for (int y = 0; y < picture.height; y++) {
			const Colour &c = picture.pixels[static_cast<size_t>(y) * picture.width + from];
			float *sum = &rows[(static_cast<size_t>(y) * width + x) * 3];
			sum[0] += part * c.r * c.r;
			sum[1] += part * c.g * c.g;
			sum[2] += part * c.b * c.b;
		}
	});
	std::vector<float> sums(static_cast<size_t>(width) * height * 3);
	std::vector<float> row_weights(height);
	resize(picture.height, height, [&](int y, int from, float part) {
		row_weights[y] += part;
		for (int i = 0; i < width * 3; i++) sums[static_cast<size_t>(y) * width * 3 + i] += part * rows[static_cast<size_t>(from) * width * 3 + i];
	});

	std::vector<Colour> pixels;
	pixels.reserve(static_cast<size_t>(width) * height);
	for (int y = 0; y < height; y++) {
		for (int x = 0; x < width; x++) {
			const float *sum = &sums[(static_cast<size_t>(y) * width + x) * 3];
			auto value = [&](int i) { return static_cast<uint8_t>(std::min(255.0f, std::sqrt(sum[i] / (weights[x] * row_weights[y])) + 0.5f)); };
			pixels.emplace_back(value(0), value(1), value(2));
		}
	}
	return pixels;
}

/** The buttons with the four kinds of world, and their names. */
static constexpr std::pair<SpriteID, StringID> _worlds[] = {
	{SPR_SELECT_TEMPERATE,    STR_MAPGEN_WORLD_TEMPERATE},
	{SPR_SELECT_SUB_ARCTIC,   STR_MAPGEN_WORLD_ARCTIC},
	{SPR_SELECT_SUB_TROPICAL, STR_MAPGEN_WORLD_TROPICAL},
	{SPR_SELECT_TOYLAND,      STR_MAPGEN_WORLD_TOYLAND},
};
static_assert(std::size(_worlds) == WORLD_PICTURE_COUNT);

/**
 * Find the kind of world that a button is for.
 * @param sprite The traditional picture of the button.
 * @return The number of the world, or \c std::nullopt if the button is for something else or if there is no better picture.
 */
static std::optional<uint> FindWorld(SpriteID sprite)
{
	auto it = std::ranges::find(_worlds, sprite, &std::pair<SpriteID, StringID>::first);
	if (it == std::end(_worlds) || !HasLightLook() || !SpriteExists(SPR_WORLD_PICTURES_BASE + WORLD_PICTURE_COUNT - 1)) return std::nullopt;
	return static_cast<uint>(std::distance(std::begin(_worlds), it));
}

/**
 * Get the size of the picture of a world.
 * @return The size in pixels. On a low screen it is smaller, so that the whole window fits.
 */
static Dimension GetWorldPictureSize()
{
	const uint width = ScaleGUITrad(_screen.height < ScaleGUITrad(400) ? 84 : 118);
	return {width, width * 11 / 16};
}

/**
 * Get the size of a button whose picture is another one in the light look.
 * @param sprite The traditional picture of the button.
 * @return The size of the button in pixels, or \c std::nullopt if it keeps its picture.
 */
std::optional<Dimension> GetLightPictureButtonSize(SpriteID sprite)
{
	if (!FindWorld(sprite).has_value()) return std::nullopt;

	Dimension size = GetWorldPictureSize();
	const uint frame = 2 * 4 * GetLightLineWidth();
	return Dimension{size.width + frame, size.height + frame + GetCharacterHeight(FontSize::Normal) + GetLightLineWidth()};
}

/**
 * Draw the button for a kind of world: its picture, with a golden frame if it is chosen, and its name.
 * @param world The number of the world.
 * @param r The place of the button.
 * @param colour The colour of the window.
 * @param chosen Whether this world is chosen.
 */
static void DrawWorldButton(uint world, const Rect &r, Colours colour, bool chosen)
{
	/* The pictures are kept in the size that was drawn last. */
	struct Picture {
		Dimension size{};
		std::vector<Colour> pixels{};
	};
	static std::array<Picture, WORLD_PICTURE_COUNT> pictures;

	const Dimension size = GetWorldPictureSize();
	Picture &picture = pictures[world];
	if (picture.size.width != size.width || picture.size.height != size.height) {
		const PicturePixels original = ReadPicture(SPR_WORLD_PICTURES_BASE + world);
		if (original.pixels.empty()) return;
		picture.pixels = ResizePicture(original, size.width, size.height);
		picture.size = size;
	}

	const LightShades &shades = GetLightShades(colour);
	const int unit = GetLightLineWidth();
	const int hair = GetLightHairWidth();
	const int radius = ScaleGUITrad(9) / 2;
	const Rect place = r.WithX(CentreBounds(r.left, r.right, size.width), CentreBounds(r.left, r.right, size.width) + size.width - 1).WithY(r.top + 4 * unit, r.top + 4 * unit + size.height - 1);
	if (chosen) {
		DrawRoundedRect(place.Expand(3 * unit + hair), LIGHT_GOLD_FRAME, radius + 3 * unit);
		DrawRoundedRect(place.Expand(unit), {255, 250, 238}, radius + unit);
	}
	DrawPixels(place, picture.pixels);
	DrawRoundedMask(place, chosen ? Colour{255, 250, 238} : shades.ground, radius);
	if (!chosen) DrawRoundedFrame(place, shades.line, hair, radius);
	DrawString(r.left, r.right, r.bottom - GetCharacterHeight(FontSize::Normal) + 1, _worlds[world].second, TextColour::Black, AlignmentH::Centre);
}

/**
 * Draw a button that opens a list, or one next to such a button.
 * @param w The window.
 * @param r The place of the widget.
 * @param colour The colour of the widget.
 * @param pressed_button Whether the part with the text is pressed.
 * @param pressed_list Whether the part with the arrow is pressed.
 * @param split Whether both parts can be pressed on their own.
 * @param str The text.
 * @param align The place of the text.
 */
static void DrawListButton(const Window *w, const Rect &r, Colours colour, bool pressed_button, bool pressed_list, bool split, std::string_view str, Alignment align)
{
	const bool rtl = _current_text_dir == TD_RTL;
	const int arrow_width = NWidgetLeaf::GetDropdownBoxDimension().width;
	const Rect button = GetLightButtonRect(w, r);
	const Rect arrow = button.WithWidth(arrow_width, !rtl);
	const LightShades &shades = GetLightShades(colour);

	DrawLightButton(button, colour, !split && pressed_list);
	if (split) {
		/* The part that is pressed, and a line between both of them. */
		const int border = rtl ? arrow.right : arrow.left;
		if (pressed_button || pressed_list) {
			const bool right = pressed_list != rtl;
			Rect part = right ? button.WithX(border, button.right) : button.WithX(button.left, border);
			DrawRoundedBox(part, shades.pressed, shades.pressed_line, GetLightHairWidth(), GetLightButtonRadius(), right ? RectCorners{RectCorner::TopRight, RectCorner::BottomRight} : RectCorners{RectCorner::TopLeft, RectCorner::BottomLeft});
		}
		GfxBlendRect({border, button.top, border + GetLightHairWidth() - 1, button.bottom}, shades.button_line);
	}

	if (!str.empty()) {
		const Rect text = button.Indent(arrow_width, !rtl).Indent(ScaleGUITrad(4), rtl);
		DrawLightText(text, TextColour::Black, str, {align.h, AlignmentV::Middle}, FontSize::Normal);
	}
	DrawSpriteIgnorePadding(SPR_ARROW_DOWN, PAL_NONE, arrow, {AlignmentH::Centre, AlignmentV::Middle});
}

/**
 * Draw the ground of a list, with a fine line between its rows and columns.
 * @param r The place of the list.
 * @param colour The colour of the widget.
 * @param widget The widget.
 */
static void DrawRows(const Rect &r, Colours colour, const NWidgetLeaf *widget)
{
	const LightShades &shades = GetLightShades(colour);
	GfxBlendRect(r, shades.list);

	const auto &matrix = widget->GetWidgetData().matrix;
	const int hair = GetLightHairWidth();
	const int column_width = matrix.width == 0 ? widget->resize_x : r.Width() / matrix.width;
	const int row_height = matrix.height == 0 ? widget->resize_y : r.Height() / matrix.height;
	const int columns = matrix.width == 0 ? r.Width() / std::max(1, column_width) : matrix.width;
	const int rows = matrix.height == 0 ? r.Height() / std::max(1, row_height) : matrix.height;
	for (int i = 1; i < columns; i++) GfxBlendRect({r.left + i * column_width, r.top, r.left + i * column_width + hair - 1, r.bottom}, shades.row_line);
	for (int i = 1; i < rows; i++) GfxBlendRect({r.left, r.top + i * row_height, r.right, r.top + i * row_height + hair - 1}, shades.row_line);
}

/**
 * Is this the button that everything else in its window prepares for? It is easier to see than the others.
 * @param widget The widget.
 * @return \c true if it is.
 */
static bool IsMainButton(const NWidgetLeaf *widget)
{
	return widget->type == WWT_PUSHTXTBTN && widget->colour == Colours::Green && (_light_window.window->window_class == WindowClass::GenerateLandscape || _light_window.window->window_class == WindowClass::GameFiles);
}

/**
 * Draw a widget. The window may draw something on it afterwards.
 * @param w The window.
 * @param widget The widget.
 * @param r The place of the widget.
 * @param text The text of the widget.
 */
void DrawLightWidget(const Window *w, const NWidgetLeaf *widget, const Rect &r, const std::string &text)
{
	const bool pressed = widget->IsLowered();
	const bool in_title = w == _light_window.window && r.top < _light_window.title_height;
	const Colours colour = GetWidgetColour(w, widget->colour);
	const Alignment align = widget->GetAlignment();
	const FontSize fs = widget->GetFontSize();
	const TextColour text_colour = widget->GetTextColour();

	switch (widget->type) {
		case WWT_EMPTY:
			break;

		case WWT_PUSHBTN:
			if (w->window_class == WindowClass::Statusbar) {
				const LightShades &shades = GetLightShades(colour);
				GfxBlendRect(r, pressed ? shades.pressed : shades.ground);
				if (r.left > 0) GfxBlendRect(r.WithWidth(GetLightHairWidth(), false), shades.line);
			} else if (w->window_class == WindowClass::MainToolbar) {
				if (pressed) DrawRoundedRect(r.Shrink(GetLightHairWidth()), LIGHT_GOLD, GetLightButtonRadius()); // The ticket draws itself.
			} else {
				DrawLightButton(GetLightButtonRect(w, r), colour, pressed);
			}
			break;

		case WWT_BOOLBTN: {
			Point pt = GetAlignedPosition(r, Dimension(SETTING_BUTTON_WIDTH, SETTING_BUTTON_HEIGHT), align);
			Colours button_colour = widget->GetWidgetData().alternate_colour;
			if (button_colour == Colours::Invalid) button_colour = widget->colour;
			DrawBoolButton(pt.x, pt.y, button_colour, colour, pressed, !widget->IsDisabled());
			break;
		}

		case WWT_IMGBTN:
		case WWT_PUSHIMGBTN:
		case WWT_IMGBTN_2: {
			SpriteID sprite = widget->GetSprite();
			if (auto world = FindWorld(sprite); world.has_value()) {
				DrawWorldButton(*world, r, colour == Colours::Orange ? _light_window.colour : colour, pressed);
				break;
			}
			if (sprite == SPR_EMPTY && widget->GetToolTip() == STR_NULL) break; // Only keeps a place free.
			if (widget->type == WWT_IMGBTN_2 && pressed) sprite++; // The picture of a pressed button.
			if (in_title) {
				DrawTitleMark(r, sprite, pressed);
			} else {
				DrawPictureButton(w, r, colour, pressed, sprite, align);
			}
			break;
		}

		case WWT_TEXTBTN:
		case WWT_PUSHTXTBTN:
		case WWT_TEXTBTN_2:
			if (IsMainButton(widget)) {
				DrawRoundedBox(GetLightButtonRect(w, r), pressed ? Colour{64, 122, 46} : Colour{84, 150, 62}, {58, 112, 40}, GetLightHairWidth(), GetLightRadius());
				AutoRestoreBackup light_ground(_light_ground, false);
				DrawLightText(r, TextColour::White, text, align, fs);
			} else {
				const Rect button = GetLightButtonRect(w, r);
				DrawLightButton(button, colour, pressed);
				DrawLightText(button, text_colour, text, align, fs);
			}
			break;

		case WWT_IMGTEXTBTN:
		case WWT_PUSHIMGTEXTBTN:
			if (fs == FontSize::Menu) {
				/* The main menu keeps the full orange of the game, only lighter. */
				DrawRoundedBox(r, pressed ? Colour{246, 172, 52} : Colour{254, 196, 96}, {214, 146, 34}, GetLightHairWidth(), GetLightRadius());
			} else {
				DrawLightButton(GetLightButtonRect(w, r), colour, pressed);
			}
			DrawImageAndText(r, widget->GetSprite(), text_colour, text, align, fs);
			break;

		case WWT_ARROWBTN:
		case WWT_PUSHARROWBTN: {
			bool left = false;
			switch (widget->GetWidgetData().arrow_widget_type) {
				case ArrowWidgetType::Decrease: left = _current_text_dir != TD_RTL; break;
				case ArrowWidgetType::Increase: left = _current_text_dir == TD_RTL; break;
				case ArrowWidgetType::Left: left = true; break;
				case ArrowWidgetType::Right: break;
			}
			DrawPictureButton(w, r, colour, pressed, left ? SPR_ARROW_LEFT : SPR_ARROW_RIGHT, align);
			break;
		}

		case WWT_LABEL:
		case WWT_TEXT: {
			/* No text begins at the line around the window. But a text that has only just enough room is not cut off for that, and a newspaper has no such line. */
			Rect place = r;
			if (w == _light_window.window && HasLightFrame(w)) {
				place.left = std::max<int>(place.left, WidgetDimensions::scaled.framerect.left);
				place.right = std::min<int>(place.right, w->width - 1 - WidgetDimensions::scaled.framerect.right);
				if (static_cast<int>(GetStringBoundingBox(text, fs).width) > place.Width()) place = r;
			}
			DrawLightText(place, text_colour, text, align, fs);
			break;
		}

		case WWT_MATRIX:
			DrawRows(r, colour, widget);
			break;

		case WWT_EDITBOX: {
			const QueryString *query = w->GetQueryString(widget->GetIndex());
			if (query != nullptr) query->DrawEditBox(w, widget->GetIndex());
			break;
		}

		case WWT_CAPTION: {
			const LightShades &shades = in_title ? *_light_window.title : GetLightShades(w->owner < MAX_COMPANIES ? _company_colours[w->owner] : widget->colour);
			if (!in_title) GfxBlendRect(r, shades.title);
			AutoRestoreBackup light_ground(_light_ground, shades.title_text != TextColour::White);
			/* All of the title has one colour and no shadow, whatever its text asks for. */
			DrawLightText(r.Shrink(WidgetDimensions::scaled.captiontext, RectPadding::zero), {TextColour::White, {ExtendedTextColourFlag::NoShade, ExtendedTextColourFlag::Forced}}, text, align, fs);
			break;
		}

		case WWT_SHADEBOX:
			DrawTitleMark(r, w->IsShaded() ? SPR_WINDOW_SHADE : SPR_WINDOW_UNSHADE, false);
			break;

		case WWT_DEBUGBOX:
			DrawTitleMark(r, SPR_WINDOW_DEBUG, pressed);
			break;

		case WWT_STICKYBOX:
			DrawTitleMark(r, w->flags.Test(WindowFlag::Sticky) ? SPR_PIN_UP : SPR_PIN_DOWN, false);
			break;

		case WWT_DEFSIZEBOX:
			DrawTitleMark(r, SPR_WINDOW_DEFSIZE, pressed);
			break;

		case WWT_CLOSEBOX:
			DrawTitleMark(r, SPR_CLOSEBOX, false);
			break;

		case WWT_RESIZEBOX: {
			const bool at_left = widget->pos_x < w->width / 2;
			DrawSpriteIgnorePadding(at_left ? SPR_WINDOW_RESIZE_LEFT : SPR_WINDOW_RESIZE_RIGHT, PAL_NONE, r.Shrink(3 * GetLightLineWidth()), {at_left ? AlignmentH::ForceLeft : AlignmentH::ForceRight, AlignmentV::Bottom});
			break;
		}

		case WWT_DROPDOWN:
			DrawListButton(w, r, colour, false, pressed, false, text, align);
			break;

		case NWID_BUTTON_DROPDOWN:
		case NWID_PUSHBUTTON_DROPDOWN:
			DrawListButton(w, r, colour, pressed, widget->disp_flags.Test(NWidgetDisplayFlag::DropdownActive), true, text, align);
			break;

		default:
			NOT_REACHED();
	}
}

/**
 * Let a widget fade that cannot be used now.
 * @param w The window.
 * @param r The place of the widget.
 * @param colour The colour of the widget.
 */
void DrawLightDisabledWidget(const Window *w, const Rect &r, Colours colour)
{
	if (w == _light_window.window && r.top < _light_window.title_height) {
		Colour title = _light_window.title->title;
		title.a = 150;
		GfxBlendRect(r, title);
	} else {
		DrawLightDisabled(r.Shrink(GetLightLineWidth()), GetWidgetColour(w, colour));
	}
}

/**
 * Can a panel be clicked like a button, because it holds one of several pictures to choose from?
 * @param w The window.
 * @param widget The panel.
 * @return \c true if it can.
 */
static bool IsPictureChoice(const Window *w, const NWidgetBackground *widget)
{
	if (IsToolbar(w)) return false;
	if (widget->parent != nullptr && widget->parent->type == NWID_MATRIX) return true;
	return widget->IsLeaf() && widget->GetIndex() >= 0 && widget->resize_x == 0 && widget->resize_y == 0 && widget->GetToolTip() != STR_NULL;
}

/**
 * Draw the ground that other widgets stand on.
 * @param w The window.
 * @param widget The widget.
 * @param r The place of the widget.
 * @param text The text of the widget.
 */
void DrawLightBackground(const Window *w, const NWidgetBackground *widget, const Rect &r, const std::string &text)
{
	const Colours colour = GetWidgetColour(w, widget->colour);
	const LightShades &shades = GetLightShades(colour);
	const bool on_ground = widget->GetParentWidget<NWidgetBackground>() != nullptr;

	switch (widget->type) {
		case WWT_PANEL:
			if (IsPictureChoice(w, widget)) {
				if (widget->parent != nullptr && widget->parent->type == NWID_MATRIX) {
					/* The matrix has a ground of its own, and its panels are drawn as if the window began at its corner. */
					DrawLightButton(r.Shrink(GetLightLineWidth()), colour, widget->IsLowered());
				} else {
					if (!on_ground) GfxBlendRect(r, shades.ground);
					DrawLightButton(GetLightButtonRect(w, r), colour, widget->IsLowered());
				}
			} else if (widget->IsLowered()) {
				if (!on_ground) GfxBlendRect(r, shades.ground);
				DrawLightButton(GetLightButtonRect(w, r), colour, true);
			} else {
				GfxBlendRect(r, shades.ground);
			}
			break;

		case WWT_INSET:
			if (!on_ground) GfxBlendRect(r, shades.ground);
			DrawRoundedRect(r, shades.list, GetLightButtonRadius());
			if (!text.empty()) DrawString(r.Shrink(WidgetDimensions::scaled.inset), text, widget->GetTextColour(), widget->GetAlignment(), false, widget->GetFontSize());
			break;

		case WWT_FRAME: {
			if (!on_ground) GfxBlendRect(r, shades.ground);
			Rect frame = r;
			if (!text.empty()) frame.top += GetCharacterHeight(widget->GetFontSize()) / 2;
			DrawRoundedFrame(frame, shades.button_line, GetLightHairWidth(), GetLightRadius());
			if (!text.empty()) {
				/* The title interrupts the line. */
				const RectPadding &padding = WidgetDimensions::scaled.frametext;
				const Dimension d = GetStringBoundingBox(text, widget->GetFontSize());
				const Rect line = r.Shrink(padding, RectPadding::zero).WithHeight(d.height);
				const Point p = GetAlignedPosition(line, d, widget->GetAlignment());
				const int gap = 2 * GetLightLineWidth();
				GfxBlendRect({p.x - gap, r.top, p.x + static_cast<int>(d.width) + gap - 1, r.top + static_cast<int>(d.height) - 1}, shades.ground);
				DrawString(line, text, widget->GetTextColour(), widget->GetAlignment(), false, widget->GetFontSize());
			}
			break;
		}

		default:
			NOT_REACHED();
	}
}

/**
 * Draw a scrollbar.
 * @param r The place of the scrollbar.
 * @param colour The colour of the scrollbar.
 * @param horizontal Whether it scrolls to the left and to the right.
 * @param up_pressed Whether the arrow up or to the left is pressed.
 * @param handle_pressed Whether the handle is dragged.
 * @param down_pressed Whether the arrow down or to the right is pressed.
 * @param handle First and last pixel of the handle, along the scrollbar.
 */
void DrawLightScrollbar(const Rect &r, Colours colour, bool horizontal, bool up_pressed, bool handle_pressed, bool down_pressed, std::pair<int, int> handle)
{
	const LightShades &shades = GetLightShades(_light_window.window != nullptr ? GetWidgetColour(_light_window.window, colour) : colour);
	const int arrow = horizontal ? NWidgetScrollbar::GetHorizontalDimension().width : NWidgetScrollbar::GetVerticalDimension().height;
	const int gap = GetLightLineWidth() + GetLightHairWidth();

	GfxBlendRect(r, shades.list);
	const Rect first = horizontal ? r.WithWidth(arrow, false) : r.WithHeight(arrow, false);
	const Rect last = horizontal ? r.WithWidth(arrow, true) : r.WithHeight(arrow, true);
	if (up_pressed) DrawRoundedRect(first.Shrink(GetLightHairWidth()), shades.pressed, GetLightButtonRadius());
	if (down_pressed) DrawRoundedRect(last.Shrink(GetLightHairWidth()), shades.pressed, GetLightButtonRadius());
	DrawSpriteIgnorePadding(horizontal ? SPR_ARROW_LEFT : SPR_ARROW_UP, PAL_NONE, first, {AlignmentH::Centre, AlignmentV::Middle});
	DrawSpriteIgnorePadding(horizontal ? SPR_ARROW_RIGHT : SPR_ARROW_DOWN, PAL_NONE, last, {AlignmentH::Centre, AlignmentV::Middle});

	const Rect track = horizontal ? r.Shrink(arrow, gap) : r.Shrink(gap, arrow);
	const int radius = (horizontal ? track.Height() : track.Width()) / 2;
	DrawRoundedRect(track, shades.track, radius);
	DrawRoundedRect(horizontal ? track.WithX(handle.first, handle.second) : track.WithY(handle.first, handle.second), handle_pressed ? shades.pressed_line : shades.handle, radius);
}

/**
 * Draw the ground of a row in a list that is chosen.
 * @param row The place of the row.
 * @param traditional The colour in the traditional look, or \c std::nullopt if white letters are all that shows it there.
 */
void DrawChosenRow(const Rect &row, std::optional<PixelColour> traditional)
{
	if (HasLightLook()) {
		DrawLightChoice(row, _light_window.colour);
	} else if (traditional.has_value()) {
		GfxFillRect(row, *traditional);
	}
}

/**
 * Draw the ground of a line of text that is chosen, where white letters are all that shows it in the traditional look.
 * @param left Where the text may begin.
 * @param right Where it has to end.
 * @param y The top of the text.
 */
void DrawChosenLine(int left, int right, int y)
{
	const int gap = GetLightLineWidth();
	DrawChosenRow({left - gap, y, right + gap, y + GetCharacterHeight(FontSize::Normal) - 1});
}

/**
 * Draw the ground of a list that is dark in the traditional look.
 * @param r The place of the list.
 * @param traditional The colour in the traditional look.
 */
void DrawListGround(const Rect &r, PixelColour traditional)
{
	if (HasLightLook()) {
		DrawRoundedRect(r, GetLightShades(_light_window.colour).list, GetLightButtonRadius());
	} else {
		GfxFillRect(r.Shrink(WidgetDimensions::scaled.bevel), traditional);
	}
}

/**
 * Draw the ground of a heading above the details of something.
 * @param r The place of the heading.
 * @param colour The colour of the window.
 * @param traditional Its shade in the traditional look.
 */
void DrawHeadingGround(const Rect &r, Colours colour, Shade traditional)
{
	if (HasLightLook()) {
		GfxBlendRect(r.Shrink(GetLightLineWidth(), 0), GetLightShades(colour).row_line);
	} else {
		GfxFillRect(r.Shrink(WidgetDimensions::scaled.bevel.left, WidgetDimensions::scaled.bevel.top, WidgetDimensions::scaled.bevel.right, 0), GetColourGradient(colour, traditional));
	}
}

/** Height of the train on a bar in a window, at the normal size of the interface. */
static constexpr int TRAIN_ON_BAR = 26;

/**
 * Make the place of a bar large enough for the train that runs on it.
 * @param[in,out] size The room that the words on the bar need.
 */
void MakeRoomForTrain(Dimension &size)
{
	if (!HasLightLook()) return;

	size.width = std::max<uint>(size.width, ScaleGUITrad(250));
	size.height = GetCharacterHeight(FontSize::Normal) + ScaleGUITrad(6);
	if (HasLoadingTrain()) size.height += GetTrainBarHeadroom(ScaleGUITrad(TRAIN_ON_BAR));
}

/**
 * Draw a bar that grows until something is done. In the light look a small train runs on it.
 * @param r The place of the bar and of the train.
 * @param progress How much is done, in thousandths.
 * @param text What stands on the bar.
 * @param motion Moves the train.
 */
void DrawProgressBar(const Rect &r, uint progress, std::string_view text, TrainMotion &motion)
{
	Rect bar = r;
	if (HasLightLook()) {
		bar = r.WithHeight(std::min(r.Height(), GetCharacterHeight(FontSize::Normal) + ScaleGUITrad(6)), true);

		TrainBar b{};
		b.bar = bar;
		b.train = HasLoadingTrain() ? ScaleGUITrad(TRAIN_ON_BAR) : 0;
		b.line = std::max(1, bar.Height() / 24);
		b.progress = motion.MoveTo(progress);
		b.ground = GetLightShades(_light_window.colour).ground;
		b.frame = {186, 134, 52};
		b.empty = {255, 251, 243};
		DrawTrainBar(*_cur_dpi, b);
	} else {
		DrawFrameRect(r, Colours::Grey, {FrameFlag::BorderOnly, FrameFlag::Lowered});
		const Rect ir = r.Shrink(WidgetDimensions::scaled.bevel);
		DrawFrameRect(ir.WithWidth(ir.Width() * std::min(progress / 10, 100U) / 100, _current_text_dir == TD_RTL), Colours::Mauve, {});
	}
	DrawString(bar.Shrink(WidgetDimensions::scaled.bevel).CentreToHeight(GetCharacterHeight(FontSize::Normal)), text, TextColour::FromString, AlignmentH::Centre);
}

/**
 * Draw a patch of the colour of a company.
 * @param r The place of the patch.
 * @param colour The colour.
 */
void DrawColourPatch(const Rect &r, Colours colour)
{
	if (HasLightLook()) {
		const LightShades &shades = GetLightShades(colour);
		DrawRoundedBox(r, shades.pressed, shades.pressed_line, GetLightHairWidth(), GetLightButtonRadius());
	} else {
		DrawFrameRect(r, colour, {});
	}
}

/**
 * Draw the small square that says which colour something has on a map or in a graph.
 * @param r The place of the square.
 * @param colour The colour.
 * @param line The colour of the line around it in the traditional look. In the light look it is a darker shade of the colour itself.
 */
void DrawLegendColour(const Rect &r, PixelColour colour, PixelColour line)
{
	if (HasLightLook()) {
		const Colour ground = _cur_palette.palette[colour.p];
		DrawRoundedBox(r, ground, MixColours(ground, LIGHT_INK, 40), GetLightHairWidth(), GetLightButtonRadius());
	} else {
		GfxFillRect(r, line);
		GfxFillRect(r.Shrink(WidgetDimensions::scaled.bevel), colour);
	}
}

/**
 * Draw the small square that says which colour something has on a map, in a colour that is not in the palette.
 * @param r The place of the square.
 * @param colour The colour.
 */
void DrawLegendColour(const Rect &r, Colour colour)
{
	if (HasLightLook()) {
		DrawRoundedBox(r, colour, MixColours(colour, LIGHT_INK, 40), GetLightHairWidth(), GetLightButtonRadius());
	} else {
		GfxFillRect(r, PC_BLACK);
		DrawRoundedRect(r.Shrink(WidgetDimensions::scaled.bevel), colour, 0);
	}
}

/**
 * Draw the warning sign, larger than in a list.
 * @param r The place for it. The sign gets the width of this place.
 */
void DrawLightWarning(const Rect &r)
{
	if (SpriteID sprite = GetSharpMark(SmallMark::Warning, r.Width()); sprite != 0) {
		DrawSpriteIgnorePadding(sprite, PAL_NONE, r, {AlignmentH::Centre, AlignmentV::Middle});
	} else {
		DrawSpriteIgnorePadding(SPR_WARNING_SIGN, PAL_NONE, r, {AlignmentH::Centre, AlignmentV::Middle});
	}
}

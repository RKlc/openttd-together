/*
 * This file is part of OpenTTD.
 * OpenTTD is free software; you can redistribute it and/or modify it under the terms of the GNU General Public License as published by the Free Software Foundation, version 2.
 * OpenTTD is distributed in the hope that it will be useful, but WITHOUT ANY WARRANTY; without even the implied warranty of MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.
 * See the GNU General Public License for more details. You should have received a copy of the GNU General Public License along with OpenTTD. If not, see <https://www.gnu.org/licenses/old-licenses/gpl-2.0>.
 */

/** @file painted_face_gui.cpp The window in which a player puts the painted face of the manager together. */

#include "stdafx.h"
#include "painted_face_gui.h"
#include "command_func.h"
#include "company_base.h"
#include "company_cmd.h"
#include "company_func.h"
#include "company_manager_face.h"
#include "core/geometry_func.hpp"
#include "light_look.h"
#include "painted_face_drawing.h"
#include "painted_face_parts.h"
#include "slider_func.h"
#include "sound_func.h"
#include "strings_func.h"
#include "window_func.h"
#include "window_gui.h"
#include "zoom_func.h"

#include "widgets/painted_face_widget.h"

#include "table/strings.h"

#include <chrono>
#include <cmath>
#include <map>

#include "safeguards.h"

/** A point of an icon, on a field of 26 by 26. */
struct FaceIconPoint {
	float x; ///< From the left.
	float y; ///< From above.
};

/** Something that an icon is drawn with. */
struct FaceIconShape {
	/** What it is. */
	enum class Kind : uint8_t {
		Line,   ///< A line from point to point, with round ends.
		Filled, ///< What lies inside of the points.
		Erased, ///< A line that is taken away again.
	};

	Kind kind;   ///< What it is.
	float width; ///< The width of the line.
	std::span<const FaceIconPoint> points; ///< Its points.
};

#include "table/face_icons.h"

/** The icons of this window, in the order of the table. Those of the tabs come first. */
enum class FaceIcon : uint8_t {
	Tab,       ///< The first of the tabs.
	Dice = 11, ///< Chance decides.
	Undo,      ///< Undo.
	Redo,      ///< Do it again.

	End, ///< End marker.
};
static_assert(std::size(_face_icons) == to_underlying(FaceIcon::End));

/** What a tab of this window is about. */
struct FaceTab {
	StringID name;                 ///< What it is called.
	std::optional<FacePart> part;  ///< The part of the face, or nothing for the finished people.
	FaceView view;                 ///< What its pictures show of a face.
	std::initializer_list<FaceSize> sizes; ///< What can be made larger or smaller here.
	bool hair_colours = false;     ///< Whether one chooses the colour of the hair here.
	bool eye_colours = false;      ///< Whether one chooses the colour of the eyes here.
};

/** The tabs. */
static constexpr FaceTab _face_tabs[] = {
	{STR_PAINTED_FACE_TAB_PEOPLE,  std::nullopt,      WHOLE_FACE,      {}},
	{STR_PAINTED_FACE_TAB_HEAD,    FacePart::Head,    { 40,  50, 470}, {FaceSize::Jaw, FaceSize::Chin, FaceSize::Ears}},
	{STR_PAINTED_FACE_TAB_EYES,    FacePart::Eyes,    {232, 178, 256}, {FaceSize::Eyes}, false, true},
	{STR_PAINTED_FACE_TAB_BROWS,   FacePart::Brows,   {232, 138, 256}, {FaceSize::BrowHeight, FaceSize::Frown}, true},
	{STR_PAINTED_FACE_TAB_NOSE,    FacePart::Nose,    {250, 220, 256}, {FaceSize::Nose, FaceSize::NoseLength}},
	{STR_PAINTED_FACE_TAB_MOUTH,   FacePart::Mouth,   {250, 290, 244}, {FaceSize::Mouth, FaceSize::Lips}},
	{STR_PAINTED_FACE_TAB_HAIR,    FacePart::Hair,    WHOLE_FACE,      {}, true},
	{STR_PAINTED_FACE_TAB_BEARD,   FacePart::Beard,   {170, 220, 340}, {}, true},
	{STR_PAINTED_FACE_TAB_GLASSES, FacePart::Glasses, {150, 120, 380}, {}},
	{STR_PAINTED_FACE_TAB_CLOTHES, FacePart::Clothes, WHOLE_FACE,      {}},
	{STR_PAINTED_FACE_TAB_HAT,     FacePart::Hat,     WHOLE_FACE,      {}},
};
static_assert(std::size(_face_tabs) == WID_PMF_TAB_END - WID_PMF_TAB_BEGIN && std::size(_face_tabs) == to_underlying(FaceIcon::Dice));

/** What each size is called, in the order of #FaceSize. */
static constexpr StringID _face_size_names[] = {
	STR_PAINTED_FACE_SIZE_EYES, STR_PAINTED_FACE_SIZE_NOSE, STR_PAINTED_FACE_SIZE_NOSE_LENGTH, STR_PAINTED_FACE_SIZE_MOUTH, STR_PAINTED_FACE_SIZE_LIPS,
	STR_PAINTED_FACE_SIZE_JAW, STR_PAINTED_FACE_SIZE_CHIN, STR_PAINTED_FACE_SIZE_EARS, STR_PAINTED_FACE_SIZE_BROW_HEIGHT, STR_PAINTED_FACE_SIZE_FROWN,
};
static_assert(std::size(_face_size_names) == to_underlying(FaceSize::End));

/**
 * Draw one of the icons of this window.
 * @param icon Its number.
 * @param r Where. It is drawn as large as it fits, in the middle.
 * @param colour Its colour.
 */
static void DrawFaceIcon(uint icon, const Rect &r, Colour colour)
{
	static constexpr float FIELD = 26; // The points lie on a field of this size.
	const int size = std::min(r.Width(), r.Height());
	if (size <= 0) return;

	static std::map<std::pair<uint, int>, std::vector<uint8_t>> known;
	auto [it, unknown] = known.try_emplace({icon, size});
	if (unknown) {
		const float scale = size / FIELD;
		it->second.reserve(static_cast<size_t>(size) * size);
		for (int i = 0; i < size * size; i++) {
			const float x = (i % size + 0.5f) / scale;
			const float y = (i / size + 0.5f) / scale;
			float covered = 0;
			for (const FaceIconShape &shape : _face_icons[icon]) {
				float nearest = FIELD * FIELD;
				bool inside = false;
				for (size_t p = 1; p < shape.points.size(); p++) {
					const FaceIconPoint &a = shape.points[p - 1];
					const FaceIconPoint &b = shape.points[p];
					const float dx = b.x - a.x;
					const float dy = b.y - a.y;
					const float length = dx * dx + dy * dy;
					const float along = length == 0 ? 0 : Clamp(((x - a.x) * dx + (y - a.y) * dy) / length, 0.0f, 1.0f);
					nearest = std::min(nearest, std::hypot(x - a.x - dx * along, y - a.y - dy * along));
					if ((a.y > y) != (b.y > y) && x < a.x + (y - a.y) * dx / dy) inside = !inside;
				}
				const float reach = shape.kind == FaceIconShape::Kind::Filled ? (inside ? nearest : -nearest) : shape.width / 2 - nearest;
				const float covers = Clamp(reach * scale + 0.5f, 0.0f, 1.0f);
				covered = shape.kind == FaceIconShape::Kind::Erased ? covered * (1 - covers) : std::max(covered, covers);
			}
			it->second.push_back(static_cast<uint8_t>(covered * 255 + 0.5f));
		}
	}

	const int left = CentreBounds(r.left, r.right, size);
	const int top = CentreBounds(r.top, r.bottom, size);
	GfxBlendRect({left, top, left + size - 1, top + size - 1}, colour, it->second.data());
}

static constexpr int ITEM_WIDTH = 92;    ///< Width of a small picture at an interface size of 100%.
static constexpr int ITEM_HEIGHT = 119;  ///< Height of it.
static constexpr int FACE_WIDTH = 342;   ///< Width of the large picture.
static constexpr int FACE_HEIGHT = 440;  ///< Height of it.
static constexpr int LEAST_FACE_HEIGHT = 200; ///< On a small screen the large picture may become this low.
static constexpr int WINDOW_HEIGHT = 608; ///< Height of the window when it opens. All finished people are seen then.
static constexpr int AROUND_FACE = 108;  ///< The height of everything above and below the large picture.
static constexpr int ITEM_FRAME = 3;     ///< The room around a small picture, for the frame of the one that is chosen.
static constexpr int LIST_COLUMNS = 5;   ///< So many small pictures stand side by side.
static constexpr int TAB_ICON = 26;      ///< The size of the icon of a tab.
static constexpr int BUTTON_ICON = 16;   ///< The size of the icon on a button.
static constexpr int COLOUR_SIZE = 20;   ///< The size of a field for a colour.
static constexpr int COLOUR_GAP = 7;     ///< The room between two of them.
static constexpr int SCALE_WIDTH = 100;   ///< The least width of the scale for a size.

/** Widgets of the window for the painted face. */
static constexpr std::initializer_list<NWidgetPart> _nested_painted_face_widgets = {
	NWidget(NWID_HORIZONTAL),
		NWidget(WWT_CLOSEBOX, Colours::Grey),
		NWidget(WWT_CAPTION, Colours::Grey, WID_PMF_CAPTION), SetStringTip(STR_PAINTED_FACE_CAPTION, STR_TOOLTIP_WINDOW_TITLE_DRAG_THIS),
		NWidget(WWT_SHADEBOX, Colours::Grey),
		NWidget(WWT_DEFSIZEBOX, Colours::Grey),
		NWidget(WWT_STICKYBOX, Colours::Grey),
	EndContainer(),
	NWidget(WWT_PANEL, Colours::Grey),
		NWidget(NWID_HORIZONTAL), SetPIP(0, 10, 0), SetPadding(8, 8, 2, 8),
			NWidget(NWID_VERTICAL), SetPIP(0, 6, 0),
				NWidget(WWT_EMPTY, Colours::Invalid, WID_PMF_FACE),
				NWidget(WWT_EMPTY, Colours::Invalid, WID_PMF_NAME), SetMinimalTextLines(2, 0), SetFill(1, 0),
				NWidget(NWID_HORIZONTAL), SetPIP(0, 4, 0),
					NWidget(WWT_PUSHTXTBTN, Colours::Grey, WID_PMF_NEW_FACE), SetFill(1, 0), SetToolTip(STR_PAINTED_FACE_TOOLTIP_NEW_FACE),
					NWidget(WWT_PUSHTXTBTN, Colours::Grey, WID_PMF_UNDO), SetToolTip(STR_PAINTED_FACE_TOOLTIP_UNDO),
					NWidget(WWT_PUSHTXTBTN, Colours::Grey, WID_PMF_REDO), SetToolTip(STR_PAINTED_FACE_TOOLTIP_REDO),
				EndContainer(),
				NWidget(NWID_SPACER), SetFill(0, 1), SetResize(0, 1),
			EndContainer(),
			NWidget(NWID_VERTICAL), SetPIP(0, 6, 0),
				NWidget(NWID_HORIZONTAL, NWidContainerFlag::EqualSize), SetPIP(0, 2, 0),
					NWidget(WWT_TEXTBTN, Colours::Grey, WID_PMF_TAB_BEGIN), SetFill(1, 0), SetResize(1, 0),
					NWidget(WWT_TEXTBTN, Colours::Grey, WID_PMF_TAB_BEGIN + 1), SetFill(1, 0), SetResize(1, 0),
					NWidget(WWT_TEXTBTN, Colours::Grey, WID_PMF_TAB_BEGIN + 2), SetFill(1, 0), SetResize(1, 0),
					NWidget(WWT_TEXTBTN, Colours::Grey, WID_PMF_TAB_BEGIN + 3), SetFill(1, 0), SetResize(1, 0),
					NWidget(WWT_TEXTBTN, Colours::Grey, WID_PMF_TAB_BEGIN + 4), SetFill(1, 0), SetResize(1, 0),
					NWidget(WWT_TEXTBTN, Colours::Grey, WID_PMF_TAB_BEGIN + 5), SetFill(1, 0), SetResize(1, 0),
					NWidget(WWT_TEXTBTN, Colours::Grey, WID_PMF_TAB_BEGIN + 6), SetFill(1, 0), SetResize(1, 0),
					NWidget(WWT_TEXTBTN, Colours::Grey, WID_PMF_TAB_BEGIN + 7), SetFill(1, 0), SetResize(1, 0),
					NWidget(WWT_TEXTBTN, Colours::Grey, WID_PMF_TAB_BEGIN + 8), SetFill(1, 0), SetResize(1, 0),
					NWidget(WWT_TEXTBTN, Colours::Grey, WID_PMF_TAB_BEGIN + 9), SetFill(1, 0), SetResize(1, 0),
					NWidget(WWT_TEXTBTN, Colours::Grey, WID_PMF_TAB_BEGIN + 10), SetFill(1, 0), SetResize(1, 0),
				EndContainer(),
				NWidget(NWID_HORIZONTAL),
					NWidget(WWT_INSET, Colours::Grey), SetScrollbar(WID_PMF_SCROLLBAR),
						NWidget(NWID_MATRIX, Colours::Grey, WID_PMF_LIST), SetPIP(0, 2, 0), SetPadding(4),
							NWidget(WWT_EMPTY, Colours::Grey, WID_PMF_ITEM),
						EndContainer(),
					EndContainer(),
					NWidget(NWID_VSCROLLBAR, Colours::Grey, WID_PMF_SCROLLBAR),
				EndContainer(),
				NWidget(NWID_HORIZONTAL), SetPIP(0, 10, 0),
					NWidget(NWID_VERTICAL), SetPIPRatio(0, 0, 1),
						NWidget(WWT_PUSHTXTBTN, Colours::Grey, WID_PMF_NEW_PART), SetToolTip(STR_PAINTED_FACE_TOOLTIP_NEW_PART),
					EndContainer(),
					NWidget(NWID_VERTICAL), SetPIP(0, 2, 0),
						NWidget(WWT_EMPTY, Colours::Invalid, WID_PMF_SIZES), SetFill(1, 0), SetResize(1, 0),
						NWidget(WWT_EMPTY, Colours::Invalid, WID_PMF_COLOURS), SetFill(1, 0), SetResize(1, 0),
					EndContainer(),
				EndContainer(),
			EndContainer(),
		EndContainer(),
		NWidget(NWID_HORIZONTAL),
			NWidget(NWID_SPACER), SetFill(1, 0), SetResize(1, 0),
			NWidget(WWT_RESIZEBOX, Colours::Grey), SetResizeWidgetTypeTip(ResizeWidgetType::HideBevel, STR_TOOLTIP_RESIZE),
		EndContainer(),
	EndContainer(),
};

/** The window in which a player puts the painted face of the manager together. */
class PaintedFaceWindow : public Window {
	/** One of the pictures to choose from. */
	struct Choice {
		PaintedFace face;      ///< The face that one gets.
		PaintedFace shown;     ///< The face that the picture shows, for example without the glasses that hide the eyes.
		StringID name;         ///< What stands below it, or \c STR_NULL.
		bool chosen;           ///< Whether the face is like this now.
	};

	static constexpr size_t MOST_STEPS = 200; ///< So many steps can be undone.

	PaintedFace face;                 ///< The face as it is now.
	std::vector<PaintedFace> before{}; ///< The faces before it, the last one at the end.
	std::vector<PaintedFace> after{};  ///< The faces after it that have been undone, the next one at the end.
	uint tab = 0;                     ///< The open tab.
	std::vector<Choice> choices{};    ///< What can be chosen there.
	std::optional<FaceSize> moved{};  ///< The size whose handle the player holds.
	PaintedFace face_before_move{};   ///< The face before that.

	mutable std::vector<FacePicture> missing{}; ///< The pictures that are seen, but have not been put together yet. The first one comes next.
	mutable std::vector<std::optional<FacePicture>> last{}; ///< What was drawn at each place of the list. It stays there until the new picture is ready.
	int line = 0;                     ///< Height of a line of small letters.

	const FaceTab &GetTab() const { return _face_tabs[this->tab]; }
	Colours GetCompanyColour() const { return Company::Get(static_cast<CompanyID>(this->window_number))->colour; }

	/** Find out what can be chosen now. */
	void UpdateChoices()
	{
		this->choices.clear();
		this->missing.clear();
		const std::optional<FacePart> part = this->GetTab().part;
		if (!part.has_value()) {
			for (const FacePerson &person : GetFacePeople()) this->choices.push_back({person.face, person.face, person.name, person.face == this->face});
		} else {
			for (uint8_t i = 0; i < GetFacePartCount(*part); i++) {
				if (*part == FacePart::Hair && GetFaceParts(*part)[i].needs_hat && !GetFacePart(this->face, FacePart::Hat).IsPainted()) continue;

				Choice choice{this->face, {}, GetFacePartName(*part, i), this->face[*part] == i};
				choice.face[*part] = i;
				choice.face = GetWithHairThatFits(choice.face);
				choice.shown = choice.face;
				if (*part == FacePart::Mouth) choice.shown[FacePart::Beard] = 0;
				if (*part == FacePart::Eyes || *part == FacePart::Brows) choice.shown[FacePart::Glasses] = 0;
				this->choices.push_back(choice);
			}
		}

		auto *matrix = this->GetWidget<NWidgetMatrix>(WID_PMF_LIST);
		matrix->SetCount(static_cast<int>(this->choices.size()));
		auto chosen = std::ranges::find(this->choices, true, &Choice::chosen);
		matrix->SetClicked(chosen == std::end(this->choices) ? -1 : static_cast<int>(std::distance(std::begin(this->choices), chosen)));
		this->SetWidgetsDisabledState(this->before.empty(), WID_PMF_UNDO);
		this->SetWidgetsDisabledState(this->after.empty(), WID_PMF_REDO);
		this->SetDirty();
	}

	/** Tell everybody about the face, and keep it in mind for the next company. */
	void SendFace()
	{
		_company_painted_face = FormatPaintedFaceCode(this->face);
		Command<Commands::SetCompanyPaintedFace>::Post(_company_painted_face);
	}

	/**
	 * Change the face.
	 * @param face The new face.
	 */
	void Choose(const PaintedFace &face)
	{
		if (face == this->face) return;
		this->before.push_back(this->face);
		if (this->before.size() > MOST_STEPS) this->before.erase(std::begin(this->before));
		this->after.clear();
		this->face = face;
		this->UpdateChoices();
		this->SendFace();
	}

	/** Go one step to the one side or the other. */
	void Step(std::vector<PaintedFace> &from, std::vector<PaintedFace> &to)
	{
		if (from.empty()) return;
		to.push_back(this->face);
		this->face = from.back();
		from.pop_back();
		this->UpdateChoices();
		this->SendFace();
	}

	/** Have a picture put together as soon as there is time for it. */
	void AskFor(const FacePicture &picture) const
	{
		if (std::ranges::find(this->missing, picture) == std::end(this->missing)) this->missing.push_back(picture);
	}

	/** Get the picture of a face for the list. */
	FacePicture GetPicture(const PaintedFace &face) const
	{
		return {face, this->GetCompanyColour(), ScaleGUITrad(ITEM_WIDTH), ScaleGUITrad(ITEM_HEIGHT), this->GetTab().view};
	}

	/** Get the place of one of the sizes. */
	Rect GetSizeRect(size_t number) const
	{
		const Rect r = this->GetWidget<NWidgetBase>(WID_PMF_SIZES)->GetCurrentRect();
		const int count = static_cast<int>(this->GetTab().sizes.size());
		const int gap = WidgetDimensions::scaled.hsep_wide * 2;
		/* A single one does not become as long as three of them. */
		const int width = (r.Width() + gap) / std::max(count, 2) - gap;
		return r.WithWidth(width, _current_text_dir == TD_RTL).Translate((_current_text_dir == TD_RTL ? -1 : 1) * static_cast<int>(number) * (width + gap), 0);
	}

	/** Get the place of the scale of a size, beside its name. */
	Rect GetScaleRect(size_t number) const
	{
		return this->GetSizeRect(number).Indent(GetSizeNameWidth(this->GetTab()) + WidgetDimensions::scaled.hsep_wide, _current_text_dir == TD_RTL).CentreToHeight(ScaleGUITrad(14));
	}

	/** Get the width of the longest name of the sizes of a tab. */
	static int GetSizeNameWidth(const FaceTab &tab)
	{
		uint width = 0;
		for (FaceSize size : tab.sizes) width = std::max(width, GetStringBoundingBox(_face_size_names[to_underlying(size)]).width);
		return width;
	}

	/** How many colours are there to choose from? */
	static size_t GetColourCount(const FaceTab &tab) { return tab.hair_colours ? GetFaceHairColours().size() : tab.eye_colours ? GetFaceEyeColours().size() : 0; }

	/** Get the place of one of the colours. */
	Rect GetColourRect(size_t number) const
	{
		const bool rtl = _current_text_dir == TD_RTL;
		const int size = ScaleGUITrad(COLOUR_SIZE);
		const Rect r = this->GetWidget<NWidgetBase>(WID_PMF_COLOURS)->GetCurrentRect().Indent(GetStringBoundingBox(STR_PAINTED_FACE_COLOUR).width + WidgetDimensions::scaled.hsep_wide, rtl);
		return r.WithWidth(size, rtl).Translate((rtl ? -1 : 1) * static_cast<int>(number) * (size + ScaleGUITrad(COLOUR_GAP)), 0).CentreToHeight(size);
	}

	/** Find out on which colour the mouse is. */
	std::optional<size_t> GetColourAt(Point pt) const
	{
		for (size_t i = 0; i < GetColourCount(this->GetTab()); i++) {
			const Rect r = this->GetColourRect(i).Expand(ScaleGUITrad(3));
			if (IsInsideMM(pt.x, r.left, r.right + 1) && IsInsideMM(pt.y, r.top, r.bottom + 1)) return i;
		}
		return std::nullopt;
	}

	/** Is this the colour of the face now? */
	bool IsColourChosen(size_t number) const { return this->GetTab().hair_colours ? this->face.hair_colour == number : this->face.eye_colour == number + 1; }

	/** The large picture. */
	FacePicture GetLargePicture() const
	{
		const Rect r = this->GetFaceRect();
		return {this->face, this->GetCompanyColour(), r.Width(), r.Height()};
	}

	/** The place of the large picture. */
	Rect GetFaceRect() const { return GetFacePictureRect(this->GetWidget<NWidgetBase>(WID_PMF_FACE)->GetCurrentRect()); }

	/** How large is the large picture? It shrinks when the screen is too small for all that belongs to the window. */
	static Dimension GetFaceSize()
	{
		const int free = GetMainViewBottom() - GetMainViewTop() - ScaleGUITrad(AROUND_FACE);
		const int height = Clamp(free, ScaleGUITrad(LEAST_FACE_HEIGHT), ScaleGUITrad(FACE_HEIGHT));
		return {static_cast<uint>(height * FACE_WIDTH / FACE_HEIGHT), static_cast<uint>(height)};
	}

	/** The colour of letters and icons. */
	Colour GetInk(bool disabled = false) const
	{
		Colour ink = LIGHT_INK;
		if (disabled) ink.a = 0x60;
		return ink;
	}

	/** Draw an icon and a text on a button, side by side. */
	void DrawButton(const Rect &r, FaceIcon icon, StringID text, bool disabled = false) const
	{
		const int size = ScaleGUITrad(BUTTON_ICON);
		const Dimension d = text == STR_NULL ? Dimension{} : GetStringBoundingBox(text);
		const int width = size + (d.width == 0 ? 0 : WidgetDimensions::scaled.hsep_wide + d.width);
		const bool rtl = _current_text_dir == TD_RTL;
		const Rect all = r.WithWidth(width, false).Translate((r.Width() - width) / 2, 0);
		DrawFaceIcon(to_underlying(icon), all.WithWidth(size, rtl).CentreToHeight(size), this->GetInk(disabled));
		if (d.width != 0) DrawString(all.Indent(size + WidgetDimensions::scaled.hsep_wide, rtl).CentreToHeight(GetCharacterHeight(FontSize::Normal)), text, TextColour::Black);
	}

public:
	PaintedFaceWindow(WindowDesc &desc, Window *parent) : Window(desc)
	{
		this->face = GetPaintedFace(Company::Get(static_cast<CompanyID>(parent->window_number))->face);
		this->CreateNestedTree();
		this->GetWidget<NWidgetMatrix>(WID_PMF_LIST)->SetScrollbar(this->GetScrollbar(WID_PMF_SCROLLBAR));
		this->LowerWidget(WID_PMF_TAB_BEGIN + this->tab);
		this->FinishInitNested(parent->window_number);
		this->parent = parent;
		this->owner = static_cast<Owner>(this->window_number);
		this->UpdateChoices();
	}

	void Close([[maybe_unused]] int data = 0) override
	{
		this->Window::Close();
		ForgetFacePictures();
	}

	void OnInit() override
	{
		this->line = GetCharacterHeight(FontSize::Small);
	}

	Point OnInitialPosition(int16_t sm_width, int16_t sm_height, int window_number) override
	{
		/* It is a high window. On a small screen all of it is seen only when it begins at the top. */
		Point pt = this->Window::OnInitialPosition(sm_width, sm_height, window_number);
		const int height = std::max<int>(sm_height, this->GetDefaultSize().height);
		pt.y = std::max(std::min(pt.y, GetMainViewBottom() - height), GetMainViewTop());
		return pt;
	}

	void UpdateWidgetSize(WidgetID widget, Dimension &size, [[maybe_unused]] const Dimension &padding, [[maybe_unused]] Dimension &fill, [[maybe_unused]] Dimension &resize) override
	{
		switch (widget) {
			case WID_PMF_FACE:
				size = maxdim(size, GetFaceSize());
				break;

			case WID_PMF_LIST:
				size.width += (LIST_COLUMNS - 1) * resize.width;
				fill.width = resize.width;
				fill.height = 1;
				/* A new row of pictures begins only when there is room for a whole one, but the height may be any. */
				resize.height = 1;
				break;

			case WID_PMF_ITEM: {
				const int frame = 2 * ScaleGUITrad(ITEM_FRAME);
				size.width = ScaleGUITrad(ITEM_WIDTH) + frame;
				size.height = ScaleGUITrad(ITEM_HEIGHT) + frame + (this->GetTab().part.has_value() ? 0 : this->line + ScaleGUITrad(2));
				break;
			}

			case WID_PMF_NEW_FACE: {
				const Dimension d = GetStringBoundingBox(STR_PAINTED_FACE_NEW_FACE);
				size.width = std::max<uint>(size.width, ScaleGUITrad(BUTTON_ICON) + WidgetDimensions::scaled.hsep_wide + d.width + padding.width);
				size.height = std::max<uint>(size.height, std::max<uint>(ScaleGUITrad(BUTTON_ICON), d.height) + padding.height + ScaleGUITrad(2));
				break;
			}

			case WID_PMF_UNDO:
			case WID_PMF_REDO:
			case WID_PMF_NEW_PART:
				size.width = std::max<uint>(size.width, ScaleGUITrad(40));
				size.height = std::max<uint>(size.height, std::max<uint>(ScaleGUITrad(BUTTON_ICON), GetCharacterHeight(FontSize::Normal)) + padding.height + ScaleGUITrad(2));
				break;

			case WID_PMF_SIZES:
				/* The window does not change when one goes to another tab, so there is room for the sizes of each of them. */
				for (const FaceTab &tab : _face_tabs) {
					const int width = GetSizeNameWidth(tab) + WidgetDimensions::scaled.hsep_wide + ScaleGUITrad(SCALE_WIDTH);
					size.width = std::max<uint>(size.width, static_cast<uint>(tab.sizes.size()) * (width + 2 * WidgetDimensions::scaled.hsep_wide));
				}
				size.height = std::max<uint>(size.height, std::max<uint>(ScaleGUITrad(BUTTON_ICON + 4), GetCharacterHeight(FontSize::Normal)));
				break;

			case WID_PMF_COLOURS: {
				const uint name = GetStringBoundingBox(STR_PAINTED_FACE_COLOUR).width + WidgetDimensions::scaled.hsep_wide;
				for (const FaceTab &tab : _face_tabs) size.width = std::max<uint>(size.width, name + static_cast<uint>(GetColourCount(tab)) * ScaleGUITrad(COLOUR_SIZE + COLOUR_GAP));
				size.height = std::max<uint>(size.height, ScaleGUITrad(COLOUR_SIZE) + 2 * ScaleGUITrad(3));
				break;
			}

			default:
				if (IsInsideMM(widget, WID_PMF_TAB_BEGIN, WID_PMF_TAB_END)) {
					uint width = ScaleGUITrad(TAB_ICON);
					for (const FaceTab &tab : _face_tabs) width = std::max(width, GetStringBoundingBox(tab.name, FontSize::Small).width);
					size.width = std::max(size.width, width + ScaleGUITrad(8));
					size.height = std::max<uint>(size.height, ScaleGUITrad(TAB_ICON) + this->line + ScaleGUITrad(8));
				}
				break;
		}
	}

	void DrawWidget(const Rect &r, WidgetID widget) const override
	{
		switch (widget) {
			case WID_PMF_FACE: {
				const Rect place = this->GetFaceRect();
				const FacePicture picture = this->GetLargePicture();
				MakeFacePicture(picture, true);
				if (!this->moved.has_value() && !IsFacePictureReady(picture)) this->AskFor(picture);
				DrawFacePicture(picture, place.left, place.top);
				DrawRoundedFrame(place, this->GetInk(true), GetLightHairWidth(), 0);
				break;
			}

			case WID_PMF_NAME:
				DrawStringMultiLine(r, GetString(STR_COMPANY_VIEW_PRESIDENT_MANAGER_TITLE, static_cast<CompanyID>(this->window_number)), TextColour::FromString, {AlignmentH::Centre, AlignmentV::Middle});
				break;

			case WID_PMF_NEW_FACE:
				this->DrawButton(r, FaceIcon::Dice, STR_PAINTED_FACE_NEW_FACE);
				break;

			case WID_PMF_UNDO:
				this->DrawButton(r, FaceIcon::Undo, STR_NULL, this->before.empty());
				break;

			case WID_PMF_REDO:
				this->DrawButton(r, FaceIcon::Redo, STR_NULL, this->after.empty());
				break;

			case WID_PMF_NEW_PART:
				this->DrawButton(r, FaceIcon::Dice, STR_NULL);
				break;

			case WID_PMF_ITEM:
				this->DrawItem(r, this->GetWidget<NWidgetBase>(widget)->GetParentWidget<NWidgetMatrix>()->GetCurrentElement());
				break;

			case WID_PMF_SIZES: {
				size_t i = 0;
				for (FaceSize size : this->GetTab().sizes) {
					const Rect place = this->GetSizeRect(i);
					DrawString(place.CentreToHeight(GetCharacterHeight(FontSize::Normal)), _face_size_names[to_underlying(size)], TextColour::Black);
					DrawSliderWidget(this->GetScaleRect(i), Colours::Green, Colours::Grey, TextColour::Black, -PaintedFace::MAX_SIZE, PaintedFace::MAX_SIZE, 0, this->face[size], nullptr);
					i++;
				}
				break;
			}

			case WID_PMF_COLOURS:
				if (GetColourCount(this->GetTab()) == 0) break;
				DrawString(r.CentreToHeight(GetCharacterHeight(FontSize::Normal)), STR_PAINTED_FACE_COLOUR, TextColour::Black);
				for (size_t i = 0; i < GetColourCount(this->GetTab()); i++) this->DrawColour(this->GetColourRect(i), i);
				break;

			default:
				if (IsInsideMM(widget, WID_PMF_TAB_BEGIN, WID_PMF_TAB_END)) {
					const uint number = widget - WID_PMF_TAB_BEGIN;
					if (HasLightLook() && number == this->tab) DrawLightMenuChoice(GetLightButtonRect(this, r));
					const Rect all = r.CentreToHeight(ScaleGUITrad(TAB_ICON) + this->line);
					DrawFaceIcon(number, all.WithHeight(ScaleGUITrad(TAB_ICON)), this->GetInk());
					DrawString(all.WithHeight(this->line, true), _face_tabs[number].name, TextColour::Black, {AlignmentH::Centre, AlignmentV::Top}, false, FontSize::Small);
				}
				break;
		}
	}

	/** Draw one of the pictures to choose from. */
	void DrawItem(const Rect &r, int number) const
	{
		if (number >= static_cast<int>(this->choices.size())) return;
		const Choice &choice = this->choices[number];
		const Rect inner = r.Shrink(ScaleGUITrad(ITEM_FRAME));
		const Rect place = inner.WithWidth(ScaleGUITrad(ITEM_WIDTH), false).WithHeight(ScaleGUITrad(ITEM_HEIGHT));

		if (choice.chosen) {
			const Rect frame = r.Shrink(ScaleGUITrad(ITEM_FRAME) - GetLightLineWidth());
			if (HasLightLook() && !this->GetTab().part.has_value()) DrawLightMenuChoice(frame);
			DrawFrameRect(frame, Colours::White, FrameFlag::BorderOnly);
		}

		const FacePicture picture = this->GetPicture(choice.shown);
		if (this->last.size() <= static_cast<size_t>(number)) this->last.resize(number + 1);
		std::optional<FacePicture> &before = this->last[number];
		if (IsFacePictureReady(picture)) {
			before = picture;
		} else {
			this->AskFor(picture);
		}
		if (before.has_value() && IsFacePictureReady(*before)) {
			DrawFacePicture(*before, place.left, place.top);
		} else {
			DrawFaceGround(place, picture.colour);
		}

		if (choice.name == STR_NULL) return;
		if (!this->GetTab().part.has_value()) {
			DrawString(inner.WithHeight(this->line, true), choice.name, TextColour::Black, {AlignmentH::Centre, AlignmentV::Top}, false, FontSize::Small);
		} else {
			/* Only what stands for none has a name. It lies on the picture, so that all of them stay as high as the others. */
			const Rect strip = place.WithHeight(this->line + ScaleGUITrad(2), true);
			GfxBlendRect(strip, Colour(255, 255, 255, 200));
			DrawString(strip.CentreToHeight(this->line), choice.name, TextColour::Black, {AlignmentH::Centre, AlignmentV::Top}, false, FontSize::Small);
		}
	}

	/** Draw one of the colours to choose from. */
	void DrawColour(const Rect &r, size_t number) const
	{
		const int radius = GetLightButtonRadius();
		if (this->IsColourChosen(number)) DrawRoundedRect(r.Expand(ScaleGUITrad(3)), LIGHT_GOLD_LINE, radius + ScaleGUITrad(2));

		const Colour line(0, 0, 0, 110);
		if (this->GetTab().hair_colours && number == 0) {
			/* It leaves every hair as it is, so it has the colours of them all. */
			const Colour all[] = {GetFaceHairColours()[4].ramp[1], GetFaceHairColours()[5].ramp[1], GetFaceHairColours()[2].ramp[1], GetFaceHairColours()[7].ramp[1]};
			const int middle_x = (r.left + r.right) / 2;
			const int middle_y = (r.top + r.bottom) / 2;
			DrawRoundedRect({r.left, r.top, middle_x, middle_y}, all[0], radius, RectCorner::TopLeft);
			DrawRoundedRect({middle_x + 1, r.top, r.right, middle_y}, all[1], radius, RectCorner::TopRight);
			DrawRoundedRect({r.left, middle_y + 1, middle_x, r.bottom}, all[2], radius, RectCorner::BottomLeft);
			DrawRoundedRect({middle_x + 1, middle_y + 1, r.right, r.bottom}, all[3], radius, RectCorner::BottomRight);
			DrawRoundedFrame(r, line, GetLightHairWidth(), radius);
		} else {
			DrawRoundedRect(r, this->GetTab().hair_colours ? GetFaceHairColours()[number].ramp[1] : GetFaceEyeColours()[number].colour, radius);
			DrawRoundedFrame(r, line, GetLightHairWidth(), radius);
		}
	}

	void OnClick([[maybe_unused]] Point pt, WidgetID widget, [[maybe_unused]] int click_count) override
	{
		switch (widget) {
			case WID_PMF_NEW_FACE:
				this->Choose(MakeRandomPaintedFace(this->face, std::nullopt, _interactive_random));
				break;

			case WID_PMF_NEW_PART:
				if (this->GetTab().part.has_value()) {
					this->Choose(MakeRandomPaintedFace(this->face, this->GetTab().part, _interactive_random));
				} else {
					const std::span<const FacePerson> people = GetFacePeople();
					this->Choose(people[_interactive_random.Next(static_cast<uint32_t>(people.size()))].face);
				}
				break;

			case WID_PMF_UNDO:
				this->Step(this->before, this->after);
				break;

			case WID_PMF_REDO:
				this->Step(this->after, this->before);
				break;

			case WID_PMF_ITEM: {
				const int number = this->GetWidget<NWidgetBase>(widget)->GetParentWidget<NWidgetMatrix>()->GetCurrentElement();
				if (number >= static_cast<int>(this->choices.size())) break;
				SndClickBeep();
				this->Choose(PaintedFace{this->choices[number].face});
				break;
			}

			case WID_PMF_SIZES:
				if (click_count > 0) {
					this->moved.reset();
					size_t i = 0;
					for (FaceSize size : this->GetTab().sizes) {
						const Rect r = this->GetScaleRect(i++).Expand(WidgetDimensions::scaled.hsep_normal);
						if (IsInsideMM(pt.x, r.left, r.right + 1)) this->moved = size;
					}
					if (!this->moved.has_value()) break;
					this->face_before_move = this->face;
					this->mouse_capture_widget = widget;
				}
				this->MoveSize(pt);
				break;

			case WID_PMF_COLOURS:
				if (const std::optional<size_t> number = this->GetColourAt(pt); number.has_value()) {
					SndClickBeep();
					PaintedFace changed = this->face;
					if (this->GetTab().hair_colours) {
						changed.hair_colour = static_cast<uint8_t>(*number);
					} else {
						/* A second click gives back the colour that the eyes are painted with. */
						changed.eye_colour = this->IsColourChosen(*number) ? 0 : static_cast<uint8_t>(*number + 1);
					}
					this->Choose(changed);
				}
				break;

			default:
				if (IsInsideMM(widget, WID_PMF_TAB_BEGIN, WID_PMF_TAB_END) && this->tab != static_cast<uint>(widget - WID_PMF_TAB_BEGIN)) {
					SndClickBeep();
					this->RaiseWidget(WID_PMF_TAB_BEGIN + this->tab);
					this->tab = widget - WID_PMF_TAB_BEGIN;
					this->LowerWidget(widget);
					this->last.clear();
					this->ReInit(); // The people have names below their pictures.
					this->GetScrollbar(WID_PMF_SCROLLBAR)->SetPosition(0);
					this->UpdateChoices();
				}
				break;
		}
	}

	/** Let a size follow the mouse. The face changes at once, but the others hear of it only when the player lets go. */
	void MoveSize(Point pt)
	{
		if (!this->moved.has_value()) return;
		const auto &sizes = this->GetTab().sizes;
		const size_t number = std::distance(std::begin(sizes), std::ranges::find(sizes, *this->moved));
		if (number >= sizes.size()) return;

		int value = this->face[*this->moved];
		if (ClickSliderWidget(this->GetScaleRect(number), pt, -PaintedFace::MAX_SIZE, PaintedFace::MAX_SIZE, 0, value)) {
			this->face[*this->moved] = static_cast<int8_t>(value);
			this->SetWidgetDirty(WID_PMF_SIZES);
			this->SetWidgetDirty(WID_PMF_FACE);
		}
	}

	bool OnTooltip([[maybe_unused]] Point pt, WidgetID widget, TooltipCloseCondition close_cond) override
	{
		if (widget != WID_PMF_COLOURS) return false;
		const std::optional<size_t> number = this->GetColourAt(pt);
		if (!number.has_value()) return false;
		GuiShowTooltips(this, GetEncodedString(this->GetTab().hair_colours ? GetFaceHairColours()[*number].name : GetFaceEyeColours()[*number].name), close_cond);
		return true;
	}

	void OnRealtimeTick([[maybe_unused]] uint delta_ms) override
	{
		if (this->moved.has_value() && this->mouse_capture_widget != WID_PMF_SIZES) {
			/* The player has let go. */
			this->moved.reset();
			const PaintedFace changed = this->face;
			this->face = this->face_before_move;
			this->Choose(changed);
			this->SetWidgetDirty(WID_PMF_FACE);
		}
		if (this->missing.empty()) return;

		/* A few pictures at a time, so that a click is always answered at once. */
		static constexpr std::chrono::milliseconds MOST_TIME{15};
		const auto end = std::chrono::steady_clock::now() + MOST_TIME;
		do {
			MakeFacePicture(this->missing.front());
			this->missing.erase(std::begin(this->missing));
		} while (!this->missing.empty() && std::chrono::steady_clock::now() < end);
		this->SetWidgetDirty(WID_PMF_FACE);
		this->SetWidgetDirty(WID_PMF_LIST);
	}

	void OnResize() override
	{
		this->GetWidget<NWidgetMatrix>(WID_PMF_LIST)->SetCount(static_cast<int>(this->choices.size()));
	}

	/**
	 * Some data on this window has become invalid.
	 * @param data Information about the changed data.
	 * @param gui_scope Whether the call is done from GUI scope. You may not do everything when not in GUI scope. See #InvalidateWindowData() for details.
	 */
	void OnInvalidateData([[maybe_unused]] int data = 0, [[maybe_unused]] bool gui_scope = true) override
	{
		if (gui_scope) this->UpdateChoices();
	}
};

/** The window for the painted face. */
static WindowDesc _painted_face_desc(__FILE__, __LINE__,
	WindowPosition::Automatic, "painted_face", 0, WINDOW_HEIGHT,
	WindowClass::CompanyManagerFace, WindowClass::None,
	WindowDefaultFlag::Construction,
	_nested_painted_face_widgets
);

/**
 * Open the window for the painted face of a manager.
 * @param parent The window of the company.
 */
void ShowPaintedFaceWindow(Window *parent)
{
	if (!Company::IsValidID(static_cast<CompanyID>(parent->window_number))) return;
	if (BringWindowToFrontById(WindowClass::CompanyManagerFace, parent->window_number) != nullptr) return;
	new PaintedFaceWindow(_painted_face_desc, parent);
}

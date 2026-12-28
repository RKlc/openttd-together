/*
 * This file is part of OpenTTD.
 * OpenTTD is free software; you can redistribute it and/or modify it under the terms of the GNU General Public License as published by the Free Software Foundation, version 2.
 * OpenTTD is distributed in the hope that it will be useful, but WITHOUT ANY WARRANTY; without even the implied warranty of MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.
 * See the GNU General Public License for more details. You should have received a copy of the GNU General Public License along with OpenTTD. If not, see <https://www.gnu.org/licenses/old-licenses/gpl-2.0>.
 */

/** @file purchase_info_gui.cpp What the windows have in common that list vehicles for sale and tell about the chosen ones below the lists. */

#include "stdafx.h"
#include "purchase_info_gui.h"
#include "core/backup_type.hpp"
#include "core/geometry_func.hpp"
#include "dropdown_func.h"
#include "gfx_func.h"
#include "purchase_info.h"
#include "settings_type.h"
#include "strings_func.h"
#include "vehicle_gui.h"
#include "window_func.h"

#include "table/strings.h"

#include "safeguards.h"

/** The names of the settings for how much is told about a vehicle. */
static constexpr StringID _purchase_views[] = {STR_PURCHASE_VIEW_BASIC, STR_PURCHASE_VIEW_NORMAL, STR_PURCHASE_VIEW_FULL};
static_assert(std::size(_purchase_views) == to_underlying(PurchaseView::End));

/**
 * Get the size of the button for how much is told.
 * @param padding The padding of the button.
 * @return The size.
 */
Dimension PurchaseInfoWindow::GetViewButtonSize(const Dimension &padding)
{
	Dimension size{};
	for (StringID view : _purchase_views) size = maxdim(size, GetStringBoundingBox(GetString(STR_PURCHASE_VIEW_BUTTON, view)));
	return {size.width + padding.width, size.height + padding.height};
}

/** Get the text of that button. */
std::string PurchaseInfoWindow::GetViewButtonText()
{
	return GetString(STR_PURCHASE_VIEW_BUTTON, _purchase_views[_settings_client.gui.purchase_view]);
}

/**
 * Let the player choose how much is told.
 * @param widget The button.
 */
void PurchaseInfoWindow::ShowViewMenu(WidgetID widget)
{
	ShowDropDownMenu(this, _purchase_views, _settings_client.gui.purchase_view, widget, 0, 0);
}

/**
 * Tell more or less, in all windows in which vehicles are bought or replaced.
 * @param view How much.
 */
void PurchaseInfoWindow::ChooseView(int view)
{
	_settings_client.gui.purchase_view = static_cast<uint8_t>(view);
	InvalidateWindowClassesData(WindowClass::BuildVehicle); // The words that are typed there are looked for in what is told.
	InvalidateWindowClassesData(WindowClass::BuildVirtualTrain);
	SetWindowClassesDirty(WindowClass::ReplaceVehicle);
	SetWindowDirty(WindowClass::GameOptions, GameOptionsWindowNumber::GameOptions);
}

/** To be called by OnInit(), which begins every change of the size that the player did not make. */
void PurchaseInfoWindow::StartReinit()
{
	this->reinitialising = true;
	this->answered.reset();
	if (this->chosen_scale != 0 && this->chosen_scale != _gui_scale) {
		this->chosen_height = this->chosen_height * _gui_scale / this->chosen_scale;
		this->details_height = this->details_height * _gui_scale / this->chosen_scale;
		this->moved.reset();
	}
	this->chosen_scale = _gui_scale;
}

/** To be called by OnResize(): what the player makes of the window counts from now on. */
void PurchaseInfoWindow::FinishResize()
{
	if (!this->reinitialising && !this->IsShaded()) {
		this->chosen_height = this->height;
		this->moved.reset();
	}
	this->reinitialising = false;
}

/** To be called at the end of the constructor of a window. */
void PurchaseInfoWindow::FinishOpening()
{
	this->reinitialising = false;
	this->FinishResize();
}

/**
 * Measure how much room the text about a vehicle needs.
 * @param panel The panel for it.
 * @param engine The vehicle.
 * @param te Extra information about refits and capacities.
 * @return The height in pixels, with the frame around the text.
 */
int PurchaseInfoWindow::GetNeededHeight(WidgetID panel, EngineID engine, TestedEngineDetails &te) const
{
	/* It is written to where nobody sees it. */
	DrawPixelInfo nowhere = *_cur_dpi;
	nowhere.left = nowhere.top = INT16_MIN;
	nowhere.width = nowhere.height = 0;
	AutoRestoreBackup dpi_backup(_cur_dpi, &nowhere);

	const Rect r = this->GetWidget<NWidgetBase>(panel)->GetCurrentRect().Shrink(WidgetDimensions::scaled.framerect);
	return DrawVehiclePurchaseInfo(r.left, r.right, 0, engine, te, static_cast<PurchaseView>(_settings_client.gui.purchase_view)) + WidgetDimensions::scaled.framerect.Vertical();
}

/**
 * Write about a vehicle in its panel.
 * @param panel The panel.
 * @param engine The vehicle.
 * @param te Extra information about refits and capacities.
 */
void PurchaseInfoWindow::DrawDetails(WidgetID panel, EngineID engine, TestedEngineDetails &te) const
{
	if (engine == EngineID::Invalid()) return;

	const Rect r = this->GetWidget<NWidgetBase>(panel)->GetCurrentRect().Shrink(WidgetDimensions::scaled.framerect);
	DrawPixelInfo dpi;
	if (!FillDrawPixelInfo(&dpi, r)) return;
	dpi.left += r.left;
	dpi.top += r.top;
	AutoRestoreBackup dpi_backup(_cur_dpi, &dpi);
	DrawVehiclePurchaseInfo(r.left, r.right, r.top, engine, te, static_cast<PurchaseView>(_settings_client.gui.purchase_view), r.bottom);
}

/**
 * Share the room between a list and the text below it: the list gets all that the text does not need. The window keeps the height that the player gave it, unless a text needs more. Then
 * it grows for as long as that text is shown.
 * @param needed The height that the text needs, with the frame around it.
 * @return \c true if anything has changed. The window has to be painted again then.
 */
bool PurchaseInfoWindow::ShareRoom(int needed)
{
	const int row = GetEngineListHeight(this->vehicle_type);
	/* All that is neither list nor text. The panels themselves cannot be asked: what stands beside them can make them higher. */
	const int others = this->nested_root->smallest_y - this->least_rows * row - this->details_height;
	const Rect area{0, GetMainViewTop(), _screen.width - 1, GetMainViewBottom() - 1};

	/* It is done once for the same question. Otherwise a window that cannot get the size it wants would be laid out for ever, and the game would stand still. */
	const std::array<int, 4> question{this->chosen_height, others, needed, area.Height()};
	if (this->answered == question) return false;

	int new_height = this->chosen_height;
	const int least = others + this->least_rows * row + needed;
	if (least > new_height) new_height = std::max(new_height, std::min(least, area.Height()));
	const int rows = std::max(this->least_rows, (new_height - others - needed) / row);
	const int new_details = std::max(new_height - others - rows * row, GetCharacterHeight(FontSize::Normal));
	new_height = others + rows * row + new_details;
	if (new_height == this->height && new_details == this->details_height) return false;

	/* The buttons at the lower edge must not leave the screen. Afterwards the window goes back. */
	if (new_height > this->chosen_height) {
		const int new_top = std::max(area.top, area.bottom + 1 - new_height);
		if (new_top < this->top) {
			this->SetDirtyAsBlocks();
			this->moved = {this->moved.has_value() && this->moved->second == this->top ? this->moved->first : this->top, new_top};
			this->top = new_top;
		}
	} else if (this->moved.has_value()) {
		if (this->moved->second == this->top) {
			this->SetDirtyAsBlocks();
			this->top = this->moved->first;
		}
		this->moved.reset();
	}

	this->details_height = new_details;
	this->ReInit(0, new_height - this->height);
	if (const int rest = new_height - this->height; rest != 0 && this->resize.step_height != 0) { // A window that is partly outside of the screen would get smaller.
		this->reinitialising = true;
		ResizeWindow(this, 0, rest - rest % static_cast<int>(this->resize.step_height), false, false);
	}
	this->answered = question;
	return true;
}

/**
 * Keep the chosen vehicle in sight when its list gets shorter.
 * @param list The list.
 * @param sb Its scrollbar.
 * @param engine The chosen vehicle.
 * @param was_visible Whether it was in sight.
 */
void PurchaseInfoWindow::KeepInSight(const GUIEngineList &list, Scrollbar &sb, EngineID engine, bool was_visible)
{
	if (!was_visible) return;
	if (auto it = std::ranges::find(list, engine, &GUIEngineListItem::engine_id); it != list.end()) sb.ScrollTowards(static_cast<Scrollbar::size_type>(std::distance(list.begin(), it)));
}

/**
 * Is a vehicle in sight?
 * @param list The list.
 * @param sb Its scrollbar.
 * @param engine The vehicle.
 * @return Whether it is.
 */
bool PurchaseInfoWindow::IsInSight(const GUIEngineList &list, const Scrollbar &sb, EngineID engine)
{
	auto it = std::ranges::find(list, engine, &GUIEngineListItem::engine_id);
	return it != list.end() && sb.IsVisible(static_cast<Scrollbar::size_type>(std::distance(list.begin(), it)));
}

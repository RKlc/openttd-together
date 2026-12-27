/*
 * This file is part of OpenTTD.
 * OpenTTD is free software; you can redistribute it and/or modify it under the terms of the GNU General Public License as published by the Free Software Foundation, version 2.
 * OpenTTD is distributed in the hope that it will be useful, but WITHOUT ANY WARRANTY; without even the implied warranty of MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.
 * See the GNU General Public License for more details. You should have received a copy of the GNU General Public License along with OpenTTD. If not, see <https://www.gnu.org/licenses/old-licenses/gpl-2.0>.
 */

/** @file purchase_filter_widget.h Types related to the purchase filter widgets. */

#ifndef WIDGETS_PURCHASE_FILTER_WIDGET_H
#define WIDGETS_PURCHASE_FILTER_WIDGET_H

/** Widgets of the #PurchaseFilterWindow class. */
enum PurchaseFilterWidgets : WidgetID {
	WID_PF_CAPTION,             ///< Caption of the window.
	WID_PF_DRIVE_SEL,           ///< The row with the drives.
	WID_PF_DRIVE_LABEL,         ///< Its name.
	WID_PF_DRIVE_FIRST,         ///< First of the buttons for the drives, in the order of #EngineDrive.
	WID_PF_DRIVE_LAST = WID_PF_DRIVE_FIRST + 2, ///< Last of them.
	WID_PF_CARGO_LABEL,         ///< Name of the row with the cargo.
	WID_PF_CARGO,               ///< The cargo.
	WID_PF_SHOWN,               ///< How many are shown.
	WID_PF_CLEAR,               ///< Take the filter away.
	WID_PF_HIDE,                ///< Hide what was found.
	WID_PF_OK,                  ///< Close the window.

	/* For each of #EngineValue. */
	WID_PF_ROW_SEL = 0x100,     ///< The row.
	WID_PF_LABEL   = 0x200,     ///< Its name.
	WID_PF_FROM    = 0x300,     ///< The least value.
	WID_PF_SLIDER  = 0x400,     ///< The slider.
	WID_PF_TO      = 0x500,     ///< The greatest value.
	WID_PF_UNIT    = 0x600,     ///< The unit.
};

#endif /* WIDGETS_PURCHASE_FILTER_WIDGET_H */

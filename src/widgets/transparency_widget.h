/*
 * This file is part of OpenTTD.
 * OpenTTD is free software; you can redistribute it and/or modify it under the terms of the GNU General Public License as published by the Free Software Foundation, version 2.
 * OpenTTD is distributed in the hope that it will be useful, but WITHOUT ANY WARRANTY; without even the implied warranty of MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.
 * See the GNU General Public License for more details. You should have received a copy of the GNU General Public License along with OpenTTD. If not, see <https://www.gnu.org/licenses/old-licenses/gpl-2.0>.
 */

/** @file transparency_widget.h Types related to the transparency widgets. */

#ifndef WIDGETS_TRANSPARENCY_WIDGET_H
#define WIDGETS_TRANSPARENCY_WIDGET_H

/** Widgets of the #TransparenciesWindow class: for each state its row, the button that switches to it, and one picture for every #TransparencyOption, in their order. */
enum TransparencyToolbarWidgets : WidgetID {
	WID_TT_NORMAL_ROW,            ///< Row of the normal state.
	WID_TT_NORMAL,                ///< Button that switches to the normal state.
	WID_TT_NORMAL_BEGIN,          ///< First picture of the normal state.
	WID_TT_NORMAL_LAST = WID_TT_NORMAL_BEGIN + 9, ///< Last picture of the normal state.

	WID_TT_SEE_THROUGH_ROW,       ///< Row of the see-through state.
	WID_TT_SEE_THROUGH,           ///< Button that switches to the see-through state.
	WID_TT_SEE_THROUGH_BEGIN,     ///< First picture of the see-through state.
	WID_TT_SEE_THROUGH_LAST = WID_TT_SEE_THROUGH_BEGIN + 9, ///< Last picture of the see-through state.
};

#endif /* WIDGETS_TRANSPARENCY_WIDGET_H */

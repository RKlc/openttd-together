/*
 * This file is part of OpenTTD.
 * OpenTTD is free software; you can redistribute it and/or modify it under the terms of the GNU General Public License as published by the Free Software Foundation, version 2.
 * OpenTTD is distributed in the hope that it will be useful, but WITHOUT ANY WARRANTY; without even the implied warranty of MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.
 * See the GNU General Public License for more details. You should have received a copy of the GNU General Public License along with OpenTTD. If not, see <https://www.gnu.org/licenses/old-licenses/gpl-2.0>.
 */

/** @file painted_face_widget.h Types related to the painted face widgets. */

#ifndef WIDGETS_PAINTED_FACE_WIDGET_H
#define WIDGETS_PAINTED_FACE_WIDGET_H

/** Widgets of the #PaintedFaceWindow class. */
enum PaintedFaceWidgets : WidgetID {
	WID_PMF_CAPTION,       ///< Caption of the window.
	WID_PMF_FACE,          ///< The face as it is now.
	WID_PMF_NAME,          ///< The name of the manager.
	WID_PMF_NEW_FACE,      ///< Button for a whole new face by chance.
	WID_PMF_UNDO,          ///< Button to undo.
	WID_PMF_REDO,          ///< Button to do it again.
	WID_PMF_NEW_PART,      ///< Button to change only what the open tab is about by chance.
	WID_PMF_LIST,          ///< Everything to choose from.
	WID_PMF_ITEM,          ///< One picture in it.
	WID_PMF_SCROLLBAR,     ///< Scrollbar of the list.
	WID_PMF_SIZES,         ///< The sizes of what the open tab is about.
	WID_PMF_COLOURS,       ///< The colours of what the open tab is about.
	WID_PMF_TAB_BEGIN,     ///< The first of the tabs, in the order of #FaceTab.
	WID_PMF_TAB_END = WID_PMF_TAB_BEGIN + 11, ///< Behind the last of them.
};

#endif /* WIDGETS_PAINTED_FACE_WIDGET_H */

/*
 * This file is part of OpenTTD.
 * OpenTTD is free software; you can redistribute it and/or modify it under the terms of the GNU General Public License as published by the Free Software Foundation, version 2.
 * OpenTTD is distributed in the hope that it will be useful, but WITHOUT ANY WARRANTY; without even the implied warranty of MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.
 * See the GNU General Public License for more details. You should have received a copy of the GNU General Public License along with OpenTTD. If not, see <https://www.gnu.org/licenses/old-licenses/gpl-2.0>.
 */

/** @file newspaper.h The paper that the news and the last page of a game are printed on in the light look. */

#ifndef NEWSPAPER_H
#define NEWSPAPER_H

#include "date_type.h"
#include "gfx_type.h"

static constexpr Colour NEWSPAPER_GROUND{251, 248, 239}; ///< The paper.
static constexpr Colour NEWSPAPER_PANEL{243, 237, 222};  ///< A part of the page that is set off from the rest.
static constexpr Colour NEWSPAPER_PHOTO{250, 249, 246};  ///< The ground of a picture that has none of its own.
static constexpr Colour NEWSPAPER_LINE{186, 174, 146};   ///< Lines on the page, and those around pictures.
static constexpr Colour NEWSPAPER_EDGE{126, 114, 88};    ///< The line around the whole page.

/** The space that the name of the newspaper takes on top of a page, in pixels at the normal size of the interface. */
static constexpr uint8_t NEWSPAPER_HEAD_HEIGHT = 23;

std::string GetNewspaperName();
void DrawNewspaperHead(const Rect &r, CalTime::Date date);

#endif /* NEWSPAPER_H */

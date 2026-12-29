/*
 * This file is part of OpenTTD.
 * OpenTTD is free software; you can redistribute it and/or modify it under the terms of the GNU General Public License as published by the Free Software Foundation, version 2.
 * OpenTTD is distributed in the hope that it will be useful, but WITHOUT ANY WARRANTY; without even the implied warranty of MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.
 * See the GNU General Public License for more details. You should have received a copy of the GNU General Public License along with OpenTTD. If not, see <https://www.gnu.org/licenses/old-licenses/gpl-2.0>.
 */

/** @file newspaper.cpp The paper that the news and the last page of a game are printed on in the light look. */

#include "stdafx.h"
#include "gfx_func.h"
#include "light_look.h"
#include "newspaper.h"
#include "strings_func.h"
#include "town.h"
#include "zoom_func.h"

#include "table/strings.h"

#include "safeguards.h"

/** Get the name of the newspaper. It comes from the largest town. */
std::string GetNewspaperName()
{
	const Town *largest = nullptr;
	for (const Town *t : Town::Iterate()) {
		if (largest == nullptr || t->cache.population > largest->cache.population) largest = t;
	}
	return largest == nullptr ? GetString(STR_NEWSPAPER_NAME_NO_TOWN) : GetString(STR_NEWSPAPER_NAME, largest->index);
}

/**
 * Draw the top of a page: the name of the newspaper, the date, and two lines below them.
 * @param r The page. The top takes #NEWSPAPER_HEAD_HEIGHT of it.
 * @param date The date.
 */
void DrawNewspaperHead(const Rect &r, CalTime::Date date)
{
	const Rect inner = r.Shrink(ScaleGUITrad(6), 0);
	const int top = r.top + ScaleGUITrad(4), bottom = top + GetCharacterHeight(FontSize::Normal);

	DrawString(inner.left, inner.right, top, GetNewspaperName(), TextColour::Black, {AlignmentH::Centre, AlignmentV::Top});
	DrawString(inner.left, inner.right, bottom - GetCharacterHeight(FontSize::Small) - ScaleGUITrad(1), GetString(STR_JUST_DATE_LONG, date), TextColour::Black, {AlignmentH::End, AlignmentV::Top}, false, FontSize::Small);

	for (int distance : {2, 4}) {
		const int y = bottom + ScaleGUITrad(distance);
		GfxBlendRect({inner.left, y, inner.right, y + GetLightHairWidth() - 1}, NEWSPAPER_LINE);
	}
}

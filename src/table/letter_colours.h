/*
 * This file is part of OpenTTD.
 * OpenTTD is free software; you can redistribute it and/or modify it under the terms of the GNU General Public License as published by the Free Software Foundation, version 2.
 * OpenTTD is distributed in the hope that it will be useful, but WITHOUT ANY WARRANTY; without even the implied warranty of MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.
 * See the GNU General Public License for more details. You should have received a copy of the GNU General Public License along with OpenTTD. If not, see <https://www.gnu.org/licenses/old-licenses/gpl-2.0>.
 */

/**
 * @file letter_colours.h Colours of letters on a light ground that say something.
 * Letters can only have a colour of the palette, and the palette of the original game has no such shades. So they stand in entries that no picture uses.
 */

#ifndef LETTER_COLOURS_H
#define LETTER_COLOURS_H

#include "../gfx_type.h"

static constexpr Colour LETTER_ORANGE{220, 78, 0};          ///< In the windows: what is orange, gold or yellow on a dark ground.
static constexpr Colour LETTER_TOWN_RED{210, 0, 0};         ///< Number of inhabitants of a town that thinks badly of the company.
static constexpr Colour LETTER_TOWN_ORANGE{244, 104, 0};    ///< The same for a poor, mediocre or good rating. The good one is yellow on the map itself, but no yellow can be read on light glass.
static constexpr Colour LETTER_TOWN_GREEN{44, 140, 22};     ///< The same for an excellent or outstanding rating.

static constexpr PixelColour PC_LETTER_ORANGE{215};         ///< Entry of #LETTER_ORANGE in the palette.
static constexpr PixelColour PC_LETTER_TOWN_RED{216};       ///< Entry of #LETTER_TOWN_RED in the palette.
static constexpr PixelColour PC_LETTER_TOWN_ORANGE{217};    ///< Entry of #LETTER_TOWN_ORANGE in the palette.
static constexpr PixelColour PC_LETTER_TOWN_GREEN{218};     ///< Entry of #LETTER_TOWN_GREEN in the palette.

#endif /* LETTER_COLOURS_H */

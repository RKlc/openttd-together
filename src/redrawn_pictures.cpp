/*
 * This file is part of OpenTTD.
 * OpenTTD is free software; you can redistribute it and/or modify it under the terms of the GNU General Public License as published by the Free Software Foundation, version 2.
 * OpenTTD is distributed in the hope that it will be useful, but WITHOUT ANY WARRANTY; without even the implied warranty of MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.
 * See the GNU General Public License for more details. You should have received a copy of the GNU General Public License along with OpenTTD. If not, see <https://www.gnu.org/licenses/old-licenses/gpl-2.0>.
 */

/** @file redrawn_pictures.cpp Pictures of the original game that are drawn anew in high resolution. */

#include "stdafx.h"
#include "blitter/factory.hpp"
#include "core/enum_type.hpp"
#include "redrawn_pictures.h"
#include "settings_type.h"
#include "spritecache.h"
#include "table/sprites.h"

#include <array>

#include "safeguards.h"

/** One of the old pictures, and the first of the new ones. */
struct RedrawnPictures {
	SpriteID original; ///< One of the old pictures of the base graphics. The others come from the same file, but for a climate that has some of its own.
	SpriteID redrawn;  ///< The first of the new pictures.
};

/** The pictures for each kind of #RedrawnPicture. */
static constexpr std::array<RedrawnPictures, to_underlying(RedrawnPicture::End)> _redrawn_pictures = {{
	{SPR_HUGEHQ_NORTH_BUILD, SPR_HEADQUARTERS_BASE},
	{SPR_ORIGINAL_SHIPS, SPR_SHIPS_BASE},
}};

/** The files the old pictures come from as long as neither a climate nor a NewGRF has brought others. */
static std::array<const SpriteFile *, to_underlying(RedrawnPicture::End)> _original_files{};

/** Keep in mind which files the old pictures come from, before a climate or a NewGRF can bring others. */
void RememberOriginalPictures()
{
	for (size_t i = 0; i < _redrawn_pictures.size(); i++) _original_files[i] = GetOriginFile(_redrawn_pictures[i].original);
}

/**
 * Whether something is drawn with the new pictures. What toyland or a NewGRF brings is never covered by them, and there are none for a screen with 256 colours.
 * @param what What is drawn.
 * @param original The old picture that it would be drawn with.
 * @return True if the new pictures are to be used.
 */
bool IsRedrawn(RedrawnPicture what, SpriteID original)
{
	return _settings_client.gui.redrawn_pictures && SpriteExists(_redrawn_pictures[to_underlying(what)].redrawn) &&
			GetOriginFile(original) == _original_files[to_underlying(what)] &&
			BlitterFactory::GetCurrentBlitter()->GetScreenDepth() != 8;
}

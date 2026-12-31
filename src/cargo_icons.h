/*
 * This file is part of OpenTTD.
 * OpenTTD is free software; you can redistribute it and/or modify it under the terms of the GNU General Public License as published by the Free Software Foundation, version 2.
 * OpenTTD is distributed in the hope that it will be useful, but WITHOUT ANY WARRANTY; without even the implied warranty of MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.
 * See the GNU General Public License for more details. You should have received a copy of the GNU General Public License along with OpenTTD. If not, see <https://www.gnu.org/licenses/old-licenses/gpl-2.0>.
 */

/** @file cargo_icons.h Pictures of the cargoes, and the colours of their buttons. */

#ifndef CARGO_ICONS_H
#define CARGO_ICONS_H

#include "cargo_type.h"
#include "gfx_type.h"
#include "table/cargo_pictures.h"

static constexpr uint CARGO_ICON_SIZE_COUNT = 13; ///< For so many sizes each picture is drawn.
static constexpr uint CARGO_ICONS_SPRITE_COUNT = CARGO_ICON_SIZE_COUNT * static_cast<uint>(CargoPicture::End); ///< Number of all of them.

/** How the picture of a cargo is drawn. */
enum class CargoIconLook : uint8_t {
	Normal, ///< With its colours.
	Faint, ///< With its colours, but less strong: there is none of this cargo now.
	Off, ///< Grey: the cargo is switched off.
};

bool HasCargoIcons();
CargoPicture GetCargoPicture(CargoType cargo);
Colour GetCargoColour(CargoType cargo);
uint GetCargoIconSize(uint room);
void DrawCargoIcon(CargoType cargo, int x, int y, uint size, CargoIconLook look = CargoIconLook::Normal);

#endif /* CARGO_ICONS_H */

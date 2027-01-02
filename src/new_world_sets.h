/*
 * This file is part of OpenTTD.
 * OpenTTD is free software; you can redistribute it and/or modify it under the terms of the GNU General Public License as published by the Free Software Foundation, version 2.
 * OpenTTD is distributed in the hope that it will be useful, but WITHOUT ANY WARRANTY; without even the implied warranty of MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.
 * See the GNU General Public License for more details. You should have received a copy of the GNU General Public License along with OpenTTD. If not, see <https://www.gnu.org/licenses/old-licenses/gpl-2.0>.
 */

/** @file new_world_sets.h The graphics sets that this edition chose for new worlds: once after an update, the list in the settings of a player gets their newest releases. */

#ifndef NEW_WORLD_SETS_H
#define NEW_WORLD_SETS_H

#include "ini_type.h"
#include "newgrf_config.h"

/** What has changed in the settings. */
struct RenewedSets {
	bool list = false;     ///< The list for new worlds.
	bool settings = false; ///< Anything at all, so they have to be saved.
};

/** Tells whether a release of a graphics set is installed. */
using IsSetHereProc = bool(const GRFIdentifier &ident);

RenewedSets RenewSetsOfNewWorlds(IniLoadFile &ini, IsSetHereProc *is_here);
bool RenewDefaultsOfNewWorlds(IniLoadFile &ini);

#endif /* NEW_WORLD_SETS_H */

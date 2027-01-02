/*
 * This file is part of OpenTTD.
 * OpenTTD is free software; you can redistribute it and/or modify it under the terms of the GNU General Public License as published by the Free Software Foundation, version 2.
 * OpenTTD is distributed in the hope that it will be useful, but WITHOUT ANY WARRANTY; without even the implied warranty of MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.
 * See the GNU General Public License for more details. You should have received a copy of the GNU General Public License along with OpenTTD. If not, see <https://www.gnu.org/licenses/old-licenses/gpl-2.0>.
 */

/** @file older_sets.h Older releases of graphics sets that take most of their pictures from the newer release beside them. */

#ifndef OLDER_SETS_H
#define OLDER_SETS_H

#include "newgrf_config.h"
#include "picture_places.h"

void NoteOlderSet(const GRFConfig &config, FILE *file);
void SettleOlderSets(GRFConfigList &sets);
bool HasNewerSet(const std::string &filename);
void AddPicturesOfNewerSet(SpriteFile &file, GrfSpriteOffsets &places);
void CloseNewerSets();

#endif /* OLDER_SETS_H */

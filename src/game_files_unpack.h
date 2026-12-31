/*
 * This file is part of OpenTTD.
 * OpenTTD is free software; you can redistribute it and/or modify it under the terms of the GNU General Public License as published by the Free Software Foundation, version 2.
 * OpenTTD is distributed in the hope that it will be useful, but WITHOUT ANY WARRANTY; without even the implied warranty of MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.
 * See the GNU General Public License for more details. You should have received a copy of the GNU General Public License along with OpenTTD. If not, see <https://www.gnu.org/licenses/old-licenses/gpl-2.0>.
 */

/** @file game_files_unpack.h Takes the files of the game out of what was fetched. */

#ifndef GAME_FILES_UNPACK_H
#define GAME_FILES_UNPACK_H

#include "game_files.h"

#include <filesystem>
#include <functional>

/** Says where a file of the game is to be written. */
using PlaceOfFile = std::function<std::filesystem::path(const GameFile &)>;

bool UnpackGameFiles(PartKind kind, const std::filesystem::path &packed, std::span<const GameFile * const> files, const PlaceOfFile &place, const std::atomic<bool> &stop);

#endif /* GAME_FILES_UNPACK_H */

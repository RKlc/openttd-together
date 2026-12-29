/*
 * This file is part of OpenTTD.
 * OpenTTD is free software; you can redistribute it and/or modify it under the terms of the GNU General Public License as published by the Free Software Foundation, version 2.
 * OpenTTD is distributed in the hope that it will be useful, but WITHOUT ANY WARRANTY; without even the implied warranty of MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.
 * See the GNU General Public License for more details. You should have received a copy of the GNU General Public License along with OpenTTD. If not, see <https://www.gnu.org/licenses/old-licenses/gpl-2.0>.
 */

/** @file together.h The name of this edition: OpenTTD with JGR's Patchpack and the PX patch, changed. It is not a release of their authors. */

#ifndef TOGETHER_H
#define TOGETHER_H

#include "rev.h"
#include "core/format.hpp"
#include <string>
#include <string_view>

/** Name and version of this edition, as in its package. */
static constexpr std::string_view TOGETHER_NAME = "OpenTTD Together 5.8";

/** The tag in the source repository from which the program of the package is built. */
static constexpr std::string_view TOGETHER_TAG = "together-5.8";

/**
 * Which program of this version this is. The package of a version can be made anew with a repair in it, under the same name and number.
 * Only the very same program may join a network game, so the second one tells other programs that it is another.
 * It is 1 again with the next version.
 */
static constexpr uint TOGETHER_PROGRAM = 1;

/**
 * The name of this program: name and version of the edition, and for every other build than the package's own also its revision.
 * @return The name.
 */
inline std::string GetTogetherName()
{
	if (TOGETHER_TAG == _openttd_revision) return std::string{TOGETHER_NAME};
	return fmt::format("{} ({})", TOGETHER_NAME, _openttd_revision);
}

#endif /* TOGETHER_H */

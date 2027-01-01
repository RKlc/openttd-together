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
#include <array>
#include <string>
#include <string_view>

/** Name and version of this edition, as in its package. */
static constexpr std::string_view TOGETHER_NAME = "OpenTTD Together 7.0";

/** The tag in the source repository from which the program of the package is built. */
static constexpr std::string_view TOGETHER_TAG = "together-7.0";

/**
 * Which program of this version this is. The package of a version can be made anew with a repair in it, under the same name and number.
 * Only the very same program may join a network game, so the second one tells other programs that it is another.
 * It is 1 again with the next version.
 */
static constexpr uint TOGETHER_PROGRAM = 1;

/** The public halves of the keys that sign releases: the one in use, and one in reserve whose other half lies apart. All zeros is no key. */
static constexpr std::array<std::array<uint8_t, 32>, 2> RELEASE_KEYS = {{
	{
		0xf2, 0xcd, 0x78, 0xc8, 0xdd, 0x18, 0x8a, 0x32, 0xfd, 0x91, 0x84, 0x14, 0x05, 0x73, 0xbe, 0x6f,
		0xaf, 0xdc, 0x8b, 0x08, 0x44, 0xa1, 0x31, 0xcf, 0xcf, 0xa8, 0x55, 0xce, 0x7f, 0xa9, 0x13, 0xa4,
	},
	{
		0xe9, 0x14, 0xc7, 0xb8, 0xde, 0xa2, 0x08, 0x8c, 0xda, 0xd1, 0xa1, 0xf8, 0xf6, 0x60, 0xcd, 0xe7,
		0x29, 0xc6, 0xc3, 0x00, 0x5e, 0xda, 0x74, 0xcc, 0x2c, 0xcb, 0x6b, 0xf8, 0x38, 0x47, 0x51, 0xc0,
	},
}};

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

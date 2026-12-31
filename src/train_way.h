/*
 * This file is part of OpenTTD.
 * OpenTTD is free software; you can redistribute it and/or modify it under the terms of the GNU General Public License as published by the Free Software Foundation, version 2.
 * OpenTTD is distributed in the hope that it will be useful, but WITHOUT ANY WARRANTY; without even the implied warranty of MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.
 * See the GNU General Public License for more details. You should have received a copy of the GNU General Public License along with OpenTTD. If not, see <https://www.gnu.org/licenses/old-licenses/gpl-2.0>.
 */

/** @file train_way.h Whether a train can come to its next stop at all. */

#ifndef TRAIN_WAY_H
#define TRAIN_WAY_H

struct Train;

static constexpr size_t MOST_PIECES_ON_THE_WAY = 100000; ///< In a larger network the search would take longer than a step of the game.

bool HasNoWay(const Train *consist, size_t most = MOST_PIECES_ON_THE_WAY);

#endif /* TRAIN_WAY_H */

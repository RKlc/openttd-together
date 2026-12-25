/*
 * This file is part of OpenTTD.
 * OpenTTD is free software; you can redistribute it and/or modify it under the terms of the GNU General Public License as published by the Free Software Foundation, version 2.
 * OpenTTD is distributed in the hope that it will be useful, but WITHOUT ANY WARRANTY; without even the implied warranty of MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.
 * See the GNU General Public License for more details. You should have received a copy of the GNU General Public License along with OpenTTD. If not, see <https://www.gnu.org/licenses/old-licenses/gpl-2.0>.
 */

/** @file transparency.h Functions related to transparency. */

#ifndef TRANSPARENCY_H
#define TRANSPARENCY_H

#include "gfx_func.h"
#include "openttd.h"
#include "core/bitmath_func.hpp"
#include "station_type.h"

/**
 * Transparency option bits: which position in _transparency_opt stands for which transparency.
 * If you change the order, change the order of the ShowTransparencyToolbar() stuff in transparency_gui.cpp too.
 * If you add or remove an option don't forget to change the transparency 'hot keys' in main_gui.cpp.
 */
enum class TransparencyOption : uint8_t {
	Signs = 0, ///< signs
	Trees = 1, ///< trees
	Houses = 2, ///< town buildings
	Industries = 3, ///< industries
	Buildings = 4, ///< company buildings - depots, stations, HQ, ...
	Bridges = 5, ///< bridges
	Structures = 6, ///< other objects such as transmitters and lighthouses
	Catenary = 7, ///< catenary
	Loading = 8, ///< loading indicators
	Tunnels = 9, ///< vehicles in tunnels
	Invalid, ///< Invalid transparency option
};

/** Bitset of \c TransparencyOption elements. */
using TransparencyOptions = EnumBitSet<TransparencyOption, uint32_t>;

/** The two states that the player switches between with one key. Each remembers its own choices. */
enum class TransparencyState : uint8_t {
	Normal, ///< The map as it is, at the beginning.
	SeeThrough, ///< What lies behind the buildings can be seen.

	End, ///< End marker.
};

/** How things of one kind are drawn. */
enum class TransparencyLook : uint8_t {
	Solid, ///< As they are.
	SeeThrough, ///< What is behind them can be seen.
	Invisible, ///< Not at all.
};

/** What a state remembers. */
struct TransparencyChoices {
	TransparencyOptions transparent{}; ///< The kinds that are not solid.
	TransparencyOptions invisible{}; ///< The kinds that are not drawn at all when they are not solid.
};

extern TransparencyOptions _transparency_opt; ///< What the map is drawn with now: the choices of the present state.
extern TransparencyOptions _invisibility_opt; ///< What the map is drawn with now: the choices of the present state.
extern TransparencyState _transparency_state;
extern TransparencyChoices _normal_choices;
extern TransparencyChoices _see_through_choices;

extern DisplayOptions _display_opt;
extern uint8_t _extra_display_opt;
extern StationFacilities _facility_display_opt;

void PostTransparencyOptionLoad();
TransparencyChoices &GetTransparencyChoices(TransparencyState state);
TransparencyLook GetTransparencyLook(TransparencyState state, TransparencyOption to);
void SetTransparencyLook(TransparencyState state, TransparencyOption to, TransparencyLook look);
void SwitchTransparencyState(TransparencyState state);
void ToggleTransparencyState();
void ToggleTransparency(TransparencyOption to);
void ToggleInvisibilityWithTransparency(TransparencyOption to);

/**
 * Check if the transparency option bit is set
 * and if we aren't in the game menu (there's never transparency)
 *
 * @param to the structure which transparency option is ask for
 * @return \c true if transparency is set for the option, and not in the main menu.
 */
inline bool IsTransparencySet(TransparencyOption to)
{
	return _transparency_opt.Test(to) && _game_mode != GameMode::Menu;
}

/**
 * Check if the invisibility option bit is set
 * and if we aren't in the game menu (there's never transparency)
 *
 * @param to the structure which invisibility option is ask for
 * @return \c true if invisibility is set for the option, and not in the main menu.
 */
inline bool IsInvisibilitySet(TransparencyOption to)
{
	return IsTransparencySet(to) && _invisibility_opt.Test(to) && _game_mode != GameMode::Menu;
}

/**
 * Can things of a kind vanish altogether? The texts over the map and the vehicles in tunnels are either there or can be seen through.
 * @param to The kind.
 * @return \c true if they can.
 */
inline bool CanBeInvisible(TransparencyOption to)
{
	return to != TransparencyOption::Loading && to != TransparencyOption::Tunnels;
}

#endif /* TRANSPARENCY_H */

/*
 * This file is part of OpenTTD.
 * OpenTTD is free software; you can redistribute it and/or modify it under the terms of the GNU General Public License as published by the Free Software Foundation, version 2.
 * OpenTTD is distributed in the hope that it will be useful, but WITHOUT ANY WARRANTY; without even the implied warranty of MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.
 * See the GNU General Public License for more details. You should have received a copy of the GNU General Public License along with OpenTTD. If not, see <https://www.gnu.org/licenses/old-licenses/gpl-2.0>.
 */

/** @file cargo_pictures.h The pictures of the cargoes and the colours of their buttons, written by together/icons/cargoes.py. */

#ifndef CARGO_PICTURES_H
#define CARGO_PICTURES_H

#include "../gfx_type.h"

/** The pictures in cargo_icons.grf, in their order. */
enum class CargoPicture : uint8_t {
	Passengers, Workers, Students, Tourists, Prisoners, Players, Mail, Valuables,
	Gold, Copper, Aluminium, Gems, Coal, IronOre, Ore, CopperOre,
	Bauxite, Heap, Peat, Sulphur, Slag, Sand, Clay, Kaolin,
	Stone, Limestone, Bricks, Salt, Uranium, Oil, Barrels, Fuel,
	Water, Milk, Chemicals, Beer, Wine, EdibleOil, Grain, Maize,
	Cattle, Sheep, Wool, Fish, Fruit, Food, Coffee, Beans,
	Beet, Cane, Cotton, Rubber, Wood, Timber, Paper, Textiles,
	Goods, Crate, Cooled, Covered, Cement, Honey, Sprout, Supplies,
	Steel, Pipes, Scrap, Trash, Glass, Plastics, Tyres, Car,
	CarBlue, Truck, Train, Battery, Sugar, Sweets, Toffee, Candyfloss,
	Bubbles, Cola, Fizzy, Toys,

	End, ///< End marker.
};

/** The ground of the button of each picture. */
static constexpr Colour CARGO_PICTURE_GROUNDS[] = {
	{138, 198, 244}, // Passengers
	{111, 164, 220}, // Workers
	{183, 164, 234}, // Students
	{92, 200, 204}, // Tourists
	{165, 177, 191}, // Prisoners
	{108, 184, 79}, // Players
	{248, 207, 78}, // Mail
	{245, 198, 74}, // Valuables
	{109, 143, 216}, // Gold
	{169, 207, 208}, // Copper
	{127, 156, 196}, // Aluminium
	{63, 108, 196}, // Gems
	{180, 186, 195}, // Coal
	{238, 183, 154}, // IronOre
	{217, 208, 191}, // Ore
	{243, 196, 157}, // CopperOre
	{233, 195, 166}, // Bauxite
	{216, 203, 182}, // Heap
	{201, 169, 129}, // Peat
	{168, 191, 212}, // Sulphur
	{205, 211, 218}, // Slag
	{168, 213, 238}, // Sand
	{232, 205, 178}, // Clay
	{185, 201, 216}, // Kaolin
	{223, 227, 232}, // Stone
	{184, 196, 166}, // Limestone
	{243, 205, 176}, // Bricks
	{169, 199, 234}, // Salt
	{143, 152, 163}, // Uranium
	{170, 180, 192}, // Oil
	{197, 211, 227}, // Barrels
	{248, 197, 106}, // Fuel
	{179, 222, 251}, // Water
	{141, 197, 238}, // Milk
	{166, 227, 216}, // Chemicals
	{185, 136, 80}, // Beer
	{227, 163, 178}, // Wine
	{195, 210, 122}, // EdibleOil
	{251, 227, 111}, // Grain
	{181, 218, 124}, // Maize
	{220, 180, 138}, // Cattle
	{150, 203, 116}, // Sheep
	{205, 187, 154}, // Wool
	{183, 226, 242}, // Fish
	{246, 227, 154}, // Fruit
	{244, 165, 150}, // Food
	{227, 193, 156}, // Coffee
	{211, 234, 159}, // Beans
	{243, 198, 220}, // Beet
	{242, 230, 164}, // Cane
	{201, 180, 140}, // Cotton
	{158, 211, 160}, // Rubber
	{156, 203, 130}, // Wood
	{191, 148, 104}, // Timber
	{169, 200, 232}, // Paper
	{242, 207, 232}, // Textiles
	{249, 181, 79}, // Goods
	{236, 214, 179}, // Crate
	{191, 227, 248}, // Cooled
	{230, 211, 177}, // Covered
	{214, 219, 225}, // Cement
	{185, 221, 139}, // Honey
	{236, 215, 168}, // Sprout
	{207, 218, 234}, // Supplies
	{143, 171, 201}, // Steel
	{211, 219, 228}, // Pipes
	{207, 214, 221}, // Scrap
	{196, 206, 214}, // Trash
	{201, 236, 217}, // Glass
	{247, 176, 207}, // Plastics
	{210, 215, 221}, // Tyres
	{169, 198, 228}, // Car
	{245, 215, 161}, // CarBlue
	{163, 185, 208}, // Truck
	{199, 217, 168}, // Train
	{255, 223, 126}, // Battery
	{169, 195, 238}, // Sugar
	{251, 198, 220}, // Sweets
	{251, 230, 162}, // Toffee
	{185, 227, 250}, // Candyfloss
	{213, 238, 252}, // Bubbles
	{238, 106, 92}, // Cola
	{255, 233, 140}, // Fizzy
	{211, 189, 245}, // Toys
};

#endif /* CARGO_PICTURES_H */

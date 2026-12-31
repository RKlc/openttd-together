/*
 * This file is part of OpenTTD.
 * OpenTTD is free software; you can redistribute it and/or modify it under the terms of the GNU General Public License as published by the Free Software Foundation, version 2.
 * OpenTTD is distributed in the hope that it will be useful, but WITHOUT ANY WARRANTY; without even the implied warranty of MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.
 * See the GNU General Public License for more details. You should have received a copy of the GNU General Public License along with OpenTTD. If not, see <https://www.gnu.org/licenses/old-licenses/gpl-2.0>.
 */

/** @file cargo_icons.cpp Pictures of the cargoes, and the colours of their buttons. */

#include "stdafx.h"
#include "cargo_icons.h"
#include "blitter/factory.hpp"
#include "cargotype.h"
#include "gfx_func.h"
#include "light_look.h"
#include "palette_func.h"
#include "spritecache.h"
#include "table/sprites.h"
#include "table/strings.h"

#include <map>

#include "safeguards.h"

/** Width and height of the pictures, as SIZES in together/icons/cargoes.py. */
static constexpr std::array<uint, CARGO_ICON_SIZE_COUNT> CARGO_ICON_SIZES{12, 14, 16, 18, 20, 22, 24, 28, 32, 36, 40, 48, 56};

/** Which picture the cargoes have that graphics sets usually bring. The same label may mean something slightly different in two sets, so the pictures are general. */
static constexpr std::pair<CargoLabel, CargoPicture> CARGO_PICTURES[] = {
	{"PASS", CargoPicture::Passengers}, {"WORK", CargoPicture::Workers}, {"STUD", CargoPicture::Students}, {"OTI2", CargoPicture::Tourists}, {"TOUR", CargoPicture::Tourists}, {"PRIS", CargoPicture::Prisoners}, {"PLAY", CargoPicture::Players},
	{"MAIL", CargoPicture::Mail}, {"VALU", CargoPicture::Valuables}, {"GOLD", CargoPicture::Gold}, {"COPR", CargoPicture::Copper}, {"ALUM", CargoPicture::Aluminium}, {"DIAM", CargoPicture::Gems}, {"JEWL", CargoPicture::Gems},
	{"COAL", CargoPicture::Coal}, {"COKE", CargoPicture::Coal}, {"CTAR", CargoPicture::Oil}, {"PEAT", CargoPicture::Peat}, {"IORE", CargoPicture::IronOre}, {"CORE", CargoPicture::CopperOre}, {"AORE", CargoPicture::Bauxite}, {"MNO2", CargoPicture::Ore}, {"NIOR", CargoPicture::Ore}, {"ZINC", CargoPicture::Ore}, {"PORE", CargoPicture::Ore}, {"GORE", CargoPicture::Ore},
	{"GRVL", CargoPicture::Heap}, {"SLAG", CargoPicture::Slag}, {"PHOS", CargoPicture::Heap}, {"SULP", CargoPicture::Sulphur}, {"CLAY", CargoPicture::Clay}, {"SAND", CargoPicture::Sand}, {"KAOL", CargoPicture::Kaolin}, {"STON", CargoPicture::Stone}, {"LIME", CargoPicture::Limestone}, {"BRCK", CargoPicture::Bricks}, {"BDMT", CargoPicture::Bricks}, {"SALT", CargoPicture::Salt}, {"SASH", CargoPicture::Kaolin}, {"POTA", CargoPicture::Clay}, {"URAN", CargoPicture::Uranium}, {"NUKF", CargoPicture::Uranium}, {"NUKW", CargoPicture::Uranium},
	{"OIL_", CargoPicture::Oil}, {"PETR", CargoPicture::Fuel}, {"FUEL", CargoPicture::Fuel}, {"RFPR", CargoPicture::Chemicals}, {"CHEM", CargoPicture::Chemicals}, {"ACID", CargoPicture::Chemicals}, {"NITR", CargoPicture::Chemicals}, {"CHLO", CargoPicture::Chemicals}, {"LYE_", CargoPicture::Chemicals}, {"NH3_", CargoPicture::Chemicals}, {"RGAS", CargoPicture::Barrels}, {"O2__", CargoPicture::Barrels}, {"H2__", CargoPicture::Barrels}, {"PNTS", CargoPicture::Barrels},
	{"WATR", CargoPicture::Water}, {"MILK", CargoPicture::Milk}, {"BEER", CargoPicture::Beer}, {"ALCO", CargoPicture::Beer}, {"WINE", CargoPicture::Wine}, {"EOIL", CargoPicture::EdibleOil},
	{"GRAI", CargoPicture::Grain}, {"WHEA", CargoPicture::Grain}, {"CERE", CargoPicture::Grain}, {"MAIZ", CargoPicture::Maize}, {"LVST", CargoPicture::Cattle}, {"WOOL", CargoPicture::Wool}, {"FISH", CargoPicture::Fish}, {"FRUT", CargoPicture::Fruit}, {"FRVG", CargoPicture::Fruit}, {"VEGE", CargoPicture::Beans}, {"FOOD", CargoPicture::Food}, {"JAVA", CargoPicture::Coffee}, {"COCO", CargoPicture::Coffee}, {"NUTS", CargoPicture::Coffee}, {"BEAN", CargoPicture::Beans}, {"OLSD", CargoPicture::Beans}, {"SGBT", CargoPicture::Beet}, {"CASS", CargoPicture::Beet}, {"SGCN", CargoPicture::Cane}, {"FICR", CargoPicture::Cotton}, {"CTTN", CargoPicture::Cotton}, {"RUBR", CargoPicture::Rubber},
	{"WOOD", CargoPicture::Wood}, {"WDPR", CargoPicture::Timber}, {"PAPR", CargoPicture::Paper}, {"PULP", CargoPicture::Paper}, {"TEXT", CargoPicture::Textiles}, {"TXTL", CargoPicture::Textiles},
	{"GOOD", CargoPicture::Goods}, {"BOOM", CargoPicture::Crate}, {"CMNT", CargoPicture::Cement}, {"QLME", CargoPicture::Cement}, {"FERT", CargoPicture::Sprout}, {"FMSP", CargoPicture::Honey}, {"ENSP", CargoPicture::Supplies}, {"MNSP", CargoPicture::Supplies}, {"VPTS", CargoPicture::Supplies}, {"VENG", CargoPicture::Supplies}, {"POWR", CargoPicture::Battery},
	{"STEL", CargoPicture::Steel}, {"IRON", CargoPicture::Steel}, {"STAL", CargoPicture::Steel}, {"STCB", CargoPicture::Steel}, {"STSE", CargoPicture::Steel}, {"METL", CargoPicture::Steel}, {"PIPE", CargoPicture::Pipes}, {"STWR", CargoPicture::Pipes}, {"SCMT", CargoPicture::Scrap}, {"WSTE", CargoPicture::Scrap}, {"RCYC", CargoPicture::Scrap}, {"TRSH", CargoPicture::Trash}, {"GLAS", CargoPicture::Glass},
	{"PLAS", CargoPicture::Plastics}, {"PLST", CargoPicture::Plastics}, {"TYRE", CargoPicture::Tyres}, {"VEHI", CargoPicture::Car}, {"VEHC", CargoPicture::CarBlue}, {"HVEH", CargoPicture::Truck}, {"RAIL", CargoPicture::Train},
	{"SUGR", CargoPicture::Sugar}, {"SWET", CargoPicture::Sweets}, {"TOFF", CargoPicture::Toffee}, {"CTCD", CargoPicture::Candyfloss}, {"BUBL", CargoPicture::Bubbles}, {"COLA", CargoPicture::Cola}, {"FZDR", CargoPicture::Fizzy}, {"TOYS", CargoPicture::Toys}, {"BATT", CargoPicture::Battery},
};

static_assert(CARGO_ICONS_SPRITE_COUNT == SPR_CARGO_ICONS_COUNT, "table/sprites.h does not have the right number of pictures");
static_assert(std::size(CARGO_PICTURE_GROUNDS) == to_underlying(CargoPicture::End));

/** What is laid over the pixels of a picture, or drawn in place of it, when it is not drawn with all of its colours. */
struct CargoIconLayers {
	std::vector<uint8_t> all{}; ///< How much of each pixel the picture covers.
	std::vector<uint8_t> dark{}; ///< The dark part of the grey picture, first.
	std::vector<uint8_t> light{}; ///< The light part of the grey picture, over it.
};

/**
 * Can the pictures of the cargoes be drawn?
 * @return \c false if their file is missing or if there are only 256 colours.
 */
bool HasCargoIcons()
{
	return SpriteExists(SPR_CARGO_ICONS_BASE + CARGO_ICONS_SPRITE_COUNT - 1) && BlitterFactory::GetCurrentBlitter()->GetScreenDepth() == 32;
}

/**
 * Find the picture that was made for a cargo.
 * @param cs The cargo.
 * @return The picture, or nothing if the cargo is not known.
 */
static std::optional<CargoPicture> FindCargoPicture(const CargoSpec *cs)
{
	if (cs->label == CT_LIVESTOCK && cs->name == STR_CARGO_PLURAL_LIVESTOCK) return CargoPicture::Sheep; // Where a graphics set calls it by a name of its own, it is usually cattle.
	for (const auto &[label, picture] : CARGO_PICTURES) {
		if (cs->label == label) return picture;
	}
	return std::nullopt;
}

/**
 * Get the picture of a cargo. If it is not known, there is one for its kind.
 * @param cargo The cargo.
 * @return The picture.
 */
CargoPicture GetCargoPicture(CargoType cargo)
{
	const CargoSpec *cs = CargoSpec::Get(cargo);
	if (const auto picture = FindCargoPicture(cs); picture.has_value()) return *picture;

	const CargoClasses classes = cs->classes;
	if (classes.Test(CargoClass::Passengers)) return CargoPicture::Passengers;
	if (classes.Test(CargoClass::Mail)) return CargoPicture::Mail;
	if (classes.Test(CargoClass::Armoured)) return CargoPicture::Valuables;
	if (classes.Test(CargoClass::Refrigerated)) return CargoPicture::Cooled;
	if (classes.Test(CargoClass::Liquid)) return classes.Test(CargoClass::Hazardous) ? CargoPicture::Chemicals : CargoPicture::Barrels;
	if (classes.Test(CargoClass::Covered)) return CargoPicture::Covered;
	if (classes.Test(CargoClass::Bulk)) return CargoPicture::Heap;
	if (classes.Test(CargoClass::Express)) return CargoPicture::Goods;
	return CargoPicture::Crate;
}

/**
 * Get the colour of the button of a cargo. One that is not known has its colour of the graphs, so that two of the same kind differ.
 * @param cargo The cargo.
 * @return The colour.
 */
Colour GetCargoColour(CargoType cargo)
{
	const CargoSpec *cs = CargoSpec::Get(cargo);
	if (const auto picture = FindCargoPicture(cs); picture.has_value()) return CARGO_PICTURE_GROUNDS[to_underlying(*picture)];
	return _cur_palette.palette[cs->legend_colour.p];
}

/**
 * Get the size of the largest picture that has enough room.
 * @param room Width and height of the room in pixels.
 * @return Width and height of the picture.
 */
uint GetCargoIconSize(uint room)
{
	uint best = CARGO_ICON_SIZES.front();
	for (uint size : CARGO_ICON_SIZES) {
		if (size <= room) best = size;
	}
	return best;
}

/**
 * Get one of the pictures.
 * @param picture The picture.
 * @param size Its size, one of those that exist.
 * @return The sprite.
 */
static SpriteID GetCargoIconSprite(CargoPicture picture, uint size)
{
	const uint size_index = static_cast<uint>(std::ranges::find(CARGO_ICON_SIZES, size) - CARGO_ICON_SIZES.begin());
	assert(size_index < CARGO_ICON_SIZES.size());
	return SPR_CARGO_ICONS_BASE + size_index * to_underlying(CargoPicture::End) + to_underlying(picture);
}

/**
 * Get the layers of a picture.
 * @param sprite The picture.
 * @return The layers.
 */
static const CargoIconLayers &GetCargoIconLayers(SpriteID sprite)
{
	static constexpr float GREY_STRENGTH = 0.6f; // A grey picture stays behind the others.

	static std::map<SpriteID, CargoIconLayers> cache;
	auto [it, is_new] = cache.try_emplace(sprite);
	CargoIconLayers &layers = it->second;
	if (!is_new) return layers;

	for (const Colour &pixel : ReadPicture(sprite).pixels) {
		const float covered = GREY_STRENGTH * pixel.a / 255.0f;
		const float light = covered * (0.3f * pixel.r + 0.59f * pixel.g + 0.11f * pixel.b) / 255.0f;
		const float dark = light < 1.0f ? 1.0f - (1.0f - covered) / (1.0f - light) : 0.0f;
		layers.all.push_back(pixel.a);
		layers.dark.push_back(static_cast<uint8_t>(std::clamp(dark, 0.0f, 1.0f) * 255.0f + 0.5f));
		layers.light.push_back(static_cast<uint8_t>(light * 255.0f + 0.5f));
	}
	return layers;
}

/**
 * Draw the picture of a cargo.
 * @param cargo The cargo.
 * @param x The left edge.
 * @param y The upper edge.
 * @param size Its size, from #GetCargoIconSize.
 * @param look How it is drawn.
 */
void DrawCargoIcon(CargoType cargo, int x, int y, uint size, CargoIconLook look)
{
	static constexpr Colour VEIL{248, 249, 251, 115};

	const SpriteID sprite = GetCargoIconSprite(GetCargoPicture(cargo), size);
	if (look != CargoIconLook::Off) DrawSprite(sprite, PAL_NONE, x, y, nullptr, ZoomLevel::Normal);
	if (look == CargoIconLook::Normal) return;

	const CargoIconLayers &layers = GetCargoIconLayers(sprite);
	if (layers.all.size() != static_cast<size_t>(size) * size) return;

	const Rect r{x, y, x + static_cast<int>(size) - 1, y + static_cast<int>(size) - 1};
	if (look == CargoIconLook::Faint) {
		GfxBlendRect(r, VEIL, layers.all.data());
	} else {
		GfxBlendRect(r, {40, 46, 56}, layers.dark.data());
		GfxBlendRect(r, {255, 255, 255}, layers.light.data());
	}
}

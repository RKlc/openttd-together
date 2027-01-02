/*
 * This file is part of OpenTTD.
 * OpenTTD is free software; you can redistribute it and/or modify it under the terms of the GNU General Public License as published by the Free Software Foundation, version 2.
 * OpenTTD is distributed in the hope that it will be useful, but WITHOUT ANY WARRANTY; without even the implied warranty of MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.
 * See the GNU General Public License for more details. You should have received a copy of the GNU General Public License along with OpenTTD. If not, see <https://www.gnu.org/licenses/old-licenses/gpl-2.0>.
 */

/** @file new_ground.cpp Painting the land as one surface. Each kind of ground is one large picture that goes on over all squares, and where two kinds meet the border is ragged. */

#include "stdafx.h"

#include "new_ground.h"
#include "blitter/factory.hpp"
#include "core/backup_type.hpp"
#include "clear_map.h"
#include "crop_field.h"
#include "excavation.h"
#include "far_view.h"
#include "ground_grid.h"
#include "ground_shape.h"
#include "ground_things.h"
#include "land_light.h"
#include "landscape.h"
#include "large_picture.h"
#include "map_func.h"
#include "mouth_bank.h"
#include "object_map.h"
#include "own_mouth.h"
#include "rail_map.h"
#include "settings_type.h"
#include "slope_func.h"
#include "tile_cmd.h"
#include "tree_map.h"
#include "tunnel_map.h"
#include "tunnelbridge_map.h"
#include "underground_rail.h"
#include "underground_road.h"
#include "viewport_func.h"
#include "town.h"
#include "water.h"
#include "water_map.h"
#include "zoom_func.h"

#include "table/sprites.h"

#include "safeguards.h"

static constexpr int LEVEL = GroundShape::LEVEL;                   ///< How high a level is in the viewport.
static constexpr int HALF_WIDTH = GroundShape::HALF_WIDTH;         ///< Half the width of a square.
static constexpr int HEIGHT = GroundShape::HEIGHT;                 ///< How high a flat square is.
static constexpr int SLOPES = 19;                                  ///< In how many shapes each kind of ground comes.
static constexpr int ASIDE = ZOOM_BASE;                            ///< The pictures of the squares begin a little farther to the right than the squares.
static constexpr float RAGGED = .8f;                               ///< How ragged the border between two kinds of ground is.

static bool _square_alone = false; ///< Whether a square is painted as if all land around it were flat and like it: that is how the far view looks at one of its kind.

/** The kinds of ground, each with its own picture. In the green land there is hay where the original game has rocks. */
enum Kind : uint8_t { EARTH, GRASS, ROUGH, MEADOW, SAND, STEPPE, SNOW, DRY_ROCK, KINDS };
using Parts = std::array<float, KINDS>; ///< How much of each kind there is.

/** The pictures of the kinds of ground. Of rocks without green there are two, for sand and for snow. */
static LargePicture _earth{"ground_earth.dat"}, _grass{"ground_grass.dat"}, _rough{"ground_rough.dat"}, _meadow{"ground_meadow.dat"}, _sand{"ground_sand.dat"}, _steppe{"ground_steppe.dat"},
		_snow{"ground_snow.dat"}, _sand_rock{"ground_sandrock.dat"}, _snow_rock{"ground_snowrock.dat"};

/** Four kinds of chance, as red, green, blue and alpha, each between 0 and 255 equally often. They decide where a border runs. */
static LargePicture _chance{"ground_chance.dat"};

/** Get the picture of a kind of ground. */
static LargePicture &GetPicture(Kind kind)
{
	switch (kind) {
		case EARTH: return _earth;
		case ROUGH: return _rough;
		case MEADOW: return _meadow;
		case SAND: return _sand;
		case STEPPE: return _steppe;
		case SNOW: return _snow;
		case DRY_ROCK: return _settings_game.game_creation.landscape == LandscapeType::Arctic ? _snow_rock : _sand_rock;
		default: return _grass;
	}
}

static void ForgetGroundFromAfar();

/** Begin to read the pictures that the land of this world needs, and give back the memory of the others. Nobody may be drawing. */
void PrepareNewGround()
{
	const LandscapeType land = _settings_game.game_creation.landscape;
	const bool used = _settings_client.gui.painted_ground && land != LandscapeType::Toyland && BlitterFactory::GetCurrentBlitter()->GetScreenDepth() == 32;
	auto keep = [used](LargePicture &picture, bool needed) { if (used && needed) picture.Prepare(); else picture.Forget(); };
	for (LargePicture *picture : {&_earth, &_grass, &_rough, &_meadow, &_sand, &_chance}) keep(*picture, true);
	keep(_steppe, land == LandscapeType::Tropic);
	keep(_sand_rock, land == LandscapeType::Tropic);
	keep(_snow, land == LandscapeType::Arctic);
	keep(_snow_rock, land == LandscapeType::Arctic);
	CropsOnSquare::Forget();
	ForgetGroundFromAfar();
	ForgetFarView();
}

/** Is the land painted at the moment? */
bool HasNewGround()
{
	return _settings_client.gui.painted_ground && _settings_game.game_creation.landscape != LandscapeType::Toyland && BlitterFactory::GetCurrentBlitter()->GetScreenDepth() == 32 && _chance.IsThere();
}

/** What would lie on this square, if nothing stood on it? */
static Parts GetPartsOfZone(TileIndex tile)
{
	Parts parts{};
	switch (_settings_game.game_creation.landscape) {
		case LandscapeType::Tropic: parts[GetTropicZone(tile) == TropicZone::Desert ? SAND : GRASS] = 1; break;
		case LandscapeType::Arctic: parts[GetTileZ(tile) > GetSnowLine() ? SNOW : GRASS] = 1; break;
		default: parts[GRASS] = 1; break;
	}
	return parts;
}

/** The pictures of a track and of a canal have grass at their edges. Put what lies on this square in its place. */
void DrawVerges(Slope slope, const SubSprite *sub)
{
	if (HasNewGround()) DrawGroundSprite(SPR_VERGES + SlopeToSpriteOffset(slope), PAL_NONE, sub);
}

/** Is this the mark that DrawVerges() leaves? */
static bool IsVergeSprite(SpriteID image)
{
	return image >= SPR_VERGES && image < SPR_VERGES + SLOPES;
}

static bool IsBankSprite(SpriteID image)
{
	return image >= SPR_RIVER_BANKS && image < SPR_RIVER_BANKS + SLOPES;
}

/** Is there water on this square, in which no bank is needed towards it? */
static bool IsWaterAt(int x, int y)
{
	return x <= 0 || y <= 0 || x >= int(Map::MaxX()) || y >= int(Map::MaxY()) || HasTileWaterGround(TileXY(x, y));
}

static bool IsShoreSprite(SpriteID image)
{
	return image >= SPR_SHORE_BASE && image < SPR_SHORE_BASE + SHORE_SPRITE_COUNT;
}

/** Is this a square of a field? */
static bool IsFieldSprite(SpriteID image)
{
	return image >= SPR_FARMLAND_BARE && image < SPR_FARMLAND_HAYPACKS + SLOPES;
}

/** Is this one of the old pictures of rocks, in whose place hay stands on a meadow? */
static bool IsMeadowSprite(SpriteID image)
{
	return image >= SPR_FLAT_ROCKY_LAND_1 && image < SPR_FLAT_ROCKY_LAND_2 + SLOPES;
}

static std::optional<Parts> GetPartsOfTile(int x, int y);

/** What kind of ground has the game asked for with this picture? */
static std::optional<Parts> GetPartsOfSprite(SpriteID image, PaletteID pal, TileIndex tile)
{
	if (pal != PAL_NONE && pal != PALETTE_TO_BARE_LAND) return std::nullopt; // The black squares at the end of the map, for instance.
	Parts parts{};
	if (image >= SPR_FLAT_BARE_LAND && image < SPR_FLAT_ROUGH_LAND) {
		const float grass = pal == PALETTE_TO_BARE_LAND ? 0.f : ((image - SPR_FLAT_BARE_LAND) / SLOPES) / 3.f;
		parts[GRASS] = grass;
		parts[EARTH] = 1 - grass;
	} else if (image >= SPR_FLAT_ROUGH_LAND && image < SPR_FLAT_ROCKY_LAND_1) {
		parts[ROUGH] = 1;
	} else if (IsMeadowSprite(image)) {
		parts[MEADOW] = 1;
	} else if (image >= SPR_FLAT_1_QUART_SNOW_DESERT_TILE && image < SPR_FLAT_SNOW_DESERT_TILE + SLOPES) {
		const float much = ((image - SPR_FLAT_1_QUART_SNOW_DESERT_TILE) / SLOPES + 1) / 4.f;
		const bool rocks = IsTileType(tile, TileType::Clear) && GetClearGround(tile) == ClearGround::Rocks;
		parts[rocks ? DRY_ROCK : _settings_game.game_creation.landscape == LandscapeType::Arctic ? SNOW : SAND] = much;
		parts[GRASS] = 1 - much;
	} else if (IsVergeSprite(image)) {
		return GetPartsOfTile(TileX(tile), TileY(tile)).value_or(GetPartsOfZone(tile));
	} else if (IsBankSprite(image) || IsFieldSprite(image)) {
		return GetPartsOfZone(tile);
	} else if (IsShoreSprite(image)) {
		parts[GetTropicZone(tile) == TropicZone::Desert ? SAND : GRASS] = 1;
	} else {
		return std::nullopt;
	}
	return parts;
}

/** What kind of ground does a square have, as its neighbours see it? Nothing for squares that have pictures of their own. */
static std::optional<Parts> GetPartsOfTile(int x, int y)
{
	if (x < 0 || y < 0 || x >= int(Map::MaxX()) || y >= int(Map::MaxY())) return std::nullopt;
	const TileIndex tile = TileXY(x, y);
	const Kind dry = _settings_game.game_creation.landscape == LandscapeType::Arctic ? SNOW : SAND;
	Parts parts{};
	auto cover = [&](int density, Kind above, Kind below) { parts[above] = (density + 1) / 4.f; parts[below] = 1 - parts[above]; };
	auto green = [&](int density) { parts[GRASS] = density / 3.f; parts[EARTH] = 1 - parts[GRASS]; };
	switch (GetTileType(tile)) {
		case TileType::Clear:
			if (IsSnowTile(tile)) { cover(GetClearDensity(tile), GetClearGround(tile) == ClearGround::Rocks ? DRY_ROCK : SNOW, GetClearGround(tile) == ClearGround::Rough ? ROUGH : GRASS); break; }
			switch (GetClearGround(tile)) {
				case ClearGround::Grass: green(GetClearDensity(tile)); break;
				case ClearGround::Rough: parts[ROUGH] = 1; break;
				case ClearGround::Rocks: if (GetTropicZone(tile) == TropicZone::Desert) cover(GetClearDensity(tile), DRY_ROCK, GRASS); else parts[MEADOW] = 1; break;
				case ClearGround::Desert: cover(GetClearDensity(tile), SAND, GRASS); break;
				case ClearGround::Fields: return GetPartsOfZone(tile); // A strip of grass runs around every field.
				default: return std::nullopt;
			}
			break;

		case TileType::Trees:
			switch (GetTreeGround(tile)) {
				case TreeGround::Grass: green(GetTreeDensity(tile)); break;
				case TreeGround::Rough: parts[ROUGH] = 1; break;
				case TreeGround::SnowOrDesert: cover(GetTreeDensity(tile), dry, GRASS); break;
				case TreeGround::RoughSnow: cover(GetTreeDensity(tile), dry, ROUGH); break;
				case TreeGround::Shore: parts[GetTropicZone(tile) == TropicZone::Desert ? SAND : GRASS] = 1; break;
				default: return std::nullopt;
			}
			break;

		case TileType::Water:
			if (!IsCoastTile(tile)) return std::nullopt;
			parts[GetTropicZone(tile) == TropicZone::Desert ? SAND : GRASS] = 1;
			break;

		case TileType::Railway:
			switch (GetRailGroundType(tile)) {
				case RailGroundType::Barren: parts[EARTH] = 1; break;
				case RailGroundType::SnowOrDesert: parts[dry] = 1; break;
				case RailGroundType::HalfTileWater: case RailGroundType::HalfTileSnow: return std::nullopt;
				default: parts[GRASS] = 1; break;
			}
			break;

		default: return std::nullopt;
	}
	return parts;
}

/** Does something stand here that the land around it takes notice of? */
static bool IsBuiltOn(int x, int y)
{
	if (x < 0 || y < 0 || x >= int(Map::MaxX()) || y >= int(Map::MaxY())) return false;
	const TileIndex tile = TileXY(x, y);
	switch (GetTileType(tile)) {
		case TileType::House: case TileType::Road: case TileType::Industry: return true;
		case TileType::Object: return !IsObjectType(tile, OBJECT_OWNED_LAND) && GetMouthOnLand(tile) == DiagDirection::Invalid;
		case TileType::Station: return !HasTileWaterGround(tile);
		default: return false;
	}
}

/** On which of the squares around is something built? Beside it the grass is thin and dry grass grows in the sand, and the ground is a little darker, or a town would look as if it were cut out. */
struct BuiltAround {
	std::array<std::array<bool, 3>, 3> squares{}; ///< By the distance along x and along y. The square itself is in the middle.
	bool any = false; ///< Whether there is one.
	std::array<std::pair<uint8_t, uint8_t>, 8> beside; ///< Those around it, one after the other.
	uint8_t count = 0; ///< How many these are.

	/** Nothing is built. */
	BuiltAround() = default;

	BuiltAround(int x, int y)
	{
		for (uint8_t a = 0; a < 3; a++) for (uint8_t b = 0; b < 3; b++) {
			this->squares[a][b] = IsBuiltOn(x + a - 1, y + b - 1);
			this->any |= this->squares[a][b];
			if (this->squares[a][b] && (a != 1 || b != 1)) this->beside[this->count++] = {a, b};
		}
	}

	/** How bright is the ground at a place, where 1 is as far away from everything? */
	float GetLight(float u, float v) const
	{
		static constexpr float DARK = .2f, REACH = .07f; // How much darker it is right at the edge, and how soon that ends.
		static constexpr float END = .4f; // Farther away nobody sees it.
		const std::array<float, 3> along_x{std::max(0.f, u), 0.f, std::max(0.f, 1 - u)}, along_y{std::max(0.f, v), 0.f, std::max(0.f, 1 - v)}; // How far it is to the squares there.
		float away = 1; // In squares, multiplied with itself.
		for (uint i = 0; i < this->count; i++) {
			const float x = along_x[this->beside[i].first], y = along_y[this->beside[i].second];
			away = std::min(away, x * x + y * y);
		}
		return away > END * END ? 1.f : 1 - DARK * std::exp(-std::sqrt(away) / REACH);
	}
};

/** The ground of one square: which kinds meet there, and where each of them lies. */
struct GroundOfSquare {
	bool valid = false; ///< Whether all pictures are there.
	uint count = 0;     ///< How many kinds meet.
	std::array<Kind, KINDS> kinds{};

	/**
	 * Look around a square.
	 * @param tile The square.
	 * @param own What lies on it.
	 * @param guest Whether only a part of it is land, such as the bank of a river. Then it has the ground of the squares around it, and its own only if they have none.
	 * @param built What is built around it.
	 * @param zoom How far away one is.
	 * @param alone Whether it is seen as if all land around it were like it.
	 */
	GroundOfSquare(TileIndex tile, const Parts &own, bool guest, const BuiltAround &built, uint zoom, bool alone = _square_alone)
	{
		const int tx = TileX(tile), ty = TileY(tile);
		/* How much of each kind there is at nine points: the corners, the middle of the sides, and the middle of the square. Only squares whose ground is seen count, so that it is the same from both sides of an edge. */
		std::array<std::array<std::optional<Parts>, 3>, 3> around;
		Parts mean = own;
		if (guest) {
			Parts sum{};
			int seen = 0;
			for (int a = 0; a < 3; a++) for (int b = 0; b < 3; b++) {
				if (alone || (a == 1 && b == 1)) continue;
				around[a][b] = GetPartsOfTile(tx + a - 1, ty + b - 1);
				if (!around[a][b].has_value()) continue;
				seen++;
				for (uint k = 0; k < KINDS; k++) sum[k] += (*around[a][b])[k];
			}
			if (seen > 0) for (uint k = 0; k < KINDS; k++) mean[k] = sum[k] / seen;
		} else {
			const bool floor = alone || IsSquareOpened(tile); // Below the ground there is only earth, whatever grows on the land above the squares around it.
			for (int a = 0; a < 3; a++) for (int b = 0; b < 3; b++) {
				if (a == 1 && b == 1) around[a][b] = own; else if (!floor) around[a][b] = GetPartsOfTile(tx + a - 1, ty + b - 1);
			}
		}
		Parts most{};
		for (int a = 0; a < 3; a++) for (int b = 0; b < 3; b++) {
			const int a0 = a == 2 ? 1 : a, a1 = a == 0 ? 1 : a, b0 = b == 2 ? 1 : b, b1 = b == 0 ? 1 : b; // The squares that touch this point, some of them twice.
			Parts &p = this->points[a][b];
			int seen = 0;
			for (const auto &[c, d] : {std::pair{a0, b0}, std::pair{a0, b1}, std::pair{a1, b0}, std::pair{a1, b1}}) {
				if (!around[c][d].has_value()) continue;
				seen++;
				for (uint k = 0; k < KINDS; k++) p[k] += (*around[c][d])[k];
			}
			if (seen == 0) p = mean; else for (uint k = 0; k < KINDS; k++) p[k] /= seen;
			if (p[SAND] > 0) { // Between sand and green land lies dry grass.
				const float all = p[SAND] + p[GRASS] + p[ROUGH] + p[EARTH], part = p[SAND] / std::max(.001f, all);
				const float dry = 1 - std::abs(2 * part - 1), left = std::max(0.f, 1 - 2 * part) / std::max(.001f, 1 - part);
				p[STEPPE] = dry * all;
				p[SAND] = std::max(0.f, 2 * part - 1) * all;
				for (Kind k : {GRASS, ROUGH, EARTH}) p[k] *= left;
			}
			if (built.any && !guest && (built.squares[a0][b0] || built.squares[a0][b1] || built.squares[a1][b0] || built.squares[a1][b1])) {
				auto turn = [&p](Kind from, Kind to, float much) { const float part = p[from] * much; p[from] -= part; p[to] += part; };
				turn(GRASS, EARTH, .24f);
				turn(ROUGH, EARTH, .24f);
				turn(SAND, STEPPE, .8f);
				turn(SNOW, GRASS, .13f);
			}
			for (uint k = 0; k < KINDS; k++) most[k] = std::max(most[k], p[k]);
		}
		for (uint k = 0; k < KINDS; k++) if (most[k] > .01f) this->kinds[this->count++] = static_cast<Kind>(k);
		this->valid = _chance.IsThere();
		this->chance = _chance.GetSize(zoom);
		for (uint i = 0; i < this->count; i++) {
			LargePicture &picture = GetPicture(this->kinds[i]);
			this->valid &= picture.IsThere();
			this->pictures[i] = picture.GetSize(zoom);
			this->blurred[i] = picture.GetSize(LargePicture::SIZES - 1);
		}
	}

	/** How the ground is read from its pictures. */
	enum class Reading : uint8_t {
		Level, ///< The land is flat there: the rows of the pictures are those of the screen.
		Slope, ///< They are not.
		Blurred, ///< Only how it looks by and large is wanted.
	};

	/** The ground at a place: of the two kinds that have the most to say, the stronger one, and both where they are equally strong. */
	Colour Get(int gx, float place, float u, float v, Reading reading) const
	{
		const int gy = int(std::floor(place));
		auto get = [&](uint i) { return reading == Reading::Blurred ? this->blurred[i].Get(gx, gy) : reading == Reading::Level ? this->pictures[i].Get(gx, gy) : this->pictures[i].GetBetween(gx, place); };
		if (this->count == 1) return get(0);
		const float s = Clamp(u * 2, 0.f, 1.9999f), t = Clamp(v * 2, 0.f, 1.9999f);
		const int a = int(s), b = int(t);
		const float fs = s - a, ft = t - b;
		const Colour luck = this->chance.Get(gx, gy);
		const std::array<uint8_t, 4> lucks{luck.r, luck.g, luck.b, luck.a};
		float first = -9, second = -9;
		uint best = 0, next = 0;
		for (uint i = 0; i < this->count; i++) {
			const Kind k = this->kinds[i];
			const float w = (this->points[a][b][k] * (1 - fs) + this->points[a + 1][b][k] * fs) * (1 - ft) + (this->points[a][b + 1][k] * (1 - fs) + this->points[a + 1][b + 1][k] * fs) * ft;
			if (w < .01f) continue;
			const float l = lucks[k % 4] / 255.f, score = w + RAGGED * std::min(1.f, w * 5) * ((k >= 4 ? 1 - l : l) - .5f);
			if (score > first) { second = first; next = best; first = score; best = i; } else if (score > second) { second = score; next = i; }
		}
		Colour c = get(best);
		const float lead = first - second;
		if (second < -8 || lead > .16f) return c;
		const Colour d = get(next);
		const int part = Clamp(int(128 + 128 * (lead / .16f) + (int(c.a) - int(d.a)) * .5f), 0, 256); // What stands higher covers what lies lower.
		return Colour((c.r * part + d.r * (256 - part)) >> 8, (c.g * part + d.g * (256 - part)) >> 8, (c.b * part + d.b * (256 - part)) >> 8);
	}

	/** Is this the colour of snow? In the other lands nothing is. */
	bool IsWhite(Colour c) const
	{
		if (_settings_game.game_creation.landscape != LandscapeType::Arctic) return false;
		return this->count == 1 ? this->kinds[0] == SNOW || this->kinds[0] == DRY_ROCK : c.r > 150 && c.b > 160;
	}

	/** A colour of the ground in the light of the place, where 256 is that of flat land. */
	Colour Lit(Colour c, int gx, int gy, int light) const
	{
		const bool white = this->IsWhite(c);
		const Colour wide = this->patches.Get(gx >> 3, gy >> 3); // A few large patches that are brighter or darker, so that one does not see the picture repeat.
		light += (int(wide.r) - 128) * (white ? 4 : 9) / 128;
		if (white) { // In the shadow it turns blue and not grey.
			const int off = light > 256 ? (light - 256) * 2 / 5 : light - 256;
			return Colour(Clamp(c.r * (256 + off * 72 / 100) >> 8, 0, 255), Clamp(c.g * (256 + off * 56 / 100) >> 8, 0, 255), Clamp(c.b * (256 + off * 34 / 100) >> 8, 0, 255));
		}
		if (light > 256) light -= (light - 256) / 4; // It does not glare.
		return Colour(std::min(255, c.r * light >> 8), std::min(255, c.g * light >> 8), std::min(255, c.b * light >> 8));
	}

private:
	LargePicture::Size chance;
	std::array<std::array<Parts, 3>, 3> points{};
	std::array<LargePicture::Size, KINDS> pictures{};
	std::array<LargePicture::Size, KINDS> blurred{};
	const LargePicture::Size patches = _chance.GetSize(1);
};
using Reading = GroundOfSquare::Reading;

/** Get the light on a square. */
struct LightOfSquare : LandLight {
	LightOfSquare(int x, int y, uint zoom) : LandLight(_square_alone ? HeightsAround{} : GetHeightsAround(x, y), zoom) {}

	/** The light at a place, where 1 is that of flat land. */
	float At(float u, float v, bool white) const { return this->IsEven() ? 1.f : this->Get(u, v, white); }
};

/**
 * Paint the bank around the mouth of a tunnel with the ground that lies around it.
 * @param image The masonry that is drawn next. For the part that covers a vehicle only the land is painted that lies before the vehicle.
 * @param tile The square.
 * @param x Where its top corner lies in the viewport.
 * @param y The same, on the level of the track.
 * @param dpi The part of the screen that is painted.
 * @param whole Whether the floor in front of the mouth is painted as well. Otherwise it is there already, with the track or the road on it.
 * @return Whether it was painted.
 */
bool PaintHillOfMouth(SpriteID image, TileIndex tile, int x, int y, const DrawPixelInfo &dpi, bool whole)
{
	static constexpr std::array<float, 4> SLOPE{.815f, .785f, 1.185f, 1.215f}; // For each direction, the light in the file on the bare slope without the bank.
	static constexpr float CONTRAST = .45f; // The sides of the bank are not as bright or as dark as they would be in the sun alone, or they stand out of the hill around them.
	static constexpr float PLAIN = .5f; // So much of the fine pattern of the ground is not seen on it.
	const std::optional<MouthPicture> mouth = MouthPicture::Of(image);
	if (!mouth.has_value()) return false;
	const MouthBank *bank = MouthBank::Get(*mouth);
	if (bank == nullptr) return false;
	const uint dir = to_underlying(mouth->dir), zoom = to_underlying(dpi.zoom);
	const int step = 1 << zoom, flat = (TileX(tile) + TileY(tile)) * (HEIGHT / 2);
	x += ASIDE;
	const int left = x - MouthBank::LEFT, top = y - MouthBank::TOP;
	if (left > dpi.left + dpi.width || left + MouthBank::WIDTH < dpi.left || top > dpi.top + dpi.height || top + MouthBank::HEIGHT < dpi.top) return true;
	const GroundOfSquare ground(tile, GetPartsOfZone(tile), true, {}, zoom);
	if (!ground.valid) return false;
	const LightOfSquare lights(TileX(tile), TileY(tile), zoom);
	Blitter *blitter = BlitterFactory::GetCurrentBlitter();
	for (int j = GetFirstStep(top - dpi.top, step); j * step < dpi.height && dpi.top + j * step < top + MouthBank::HEIGHT; j++) {
		const MouthBank::Row &row = bank->GetRow(dpi.top + j * step - top);
		for (int i = GetFirstStep(left + row.first - dpi.left, step); i * step < dpi.width && dpi.left + i * step < left + row.end; i++) {
			const BankPoint point = row.Get(dpi.left + i * step - left);
			if (point.part < (mouth->over ? BankPoint::OVER : whole ? 1 : BankPoint::FLOOR)) continue;
			const float u = point.u / 255.f, v = point.v / 255.f;
			/* The picture of the ground goes on from the squares around as if only the bare slope were here. On the steep sides of the bank it would be stretched otherwise. */
			const float up = dir == 0 ? 1 - u : dir == 1 ? v : dir == 2 ? u : 1 - v;
			const int gx = x + int((v - u) * HALF_WIDTH), gy = flat + dpi.top + j * step - y + int(LEVEL * up);
			/* Towards the edges of the square it becomes like the land around it. Where the next mouth stands the bank goes on. */
			const float along = dir % 2 == 0 ? u : v, across = dir % 2 == 0 ? v : u;
			const float inside = std::min({along, 1 - along, (mouth->row & MouthPicture::BEFORE) != 0 ? 1.f : across, (mouth->row & MouthPicture::BEHIND) != 0 ? 1.f : 1 - across});
			auto soft = [inside](float reach) { const float t = Clamp(inside / reach, 0.f, 1.f); return t * t * (3 - 2 * t); };
			const float there = point.light / 128.f, more = point.part < BankPoint::FLOOR ? there : 1 + CONTRAST * soft(.16f) * (there / SLOPE[dir] - 1); // In the tunnel it is dark.
			const Colour fine = ground.Get(gx, gy, u, v, Reading::Level), blurred = ground.Get(gx, gy, u, v, Reading::Blurred);
			const float plain = PLAIN * soft(.30f);
			auto of = [plain](uint8_t fine, uint8_t blurred) { return static_cast<uint8_t>(fine + (blurred - fine) * plain); };
			const Colour c(of(fine.r, blurred.r), of(fine.g, blurred.g), of(fine.b, blurred.b));
			blitter->SetPixel32(dpi.dst_ptr, i, j, PixelColour{0}, ground.Lit(c, gx, gy, int(256 * lights.At(u, v, ground.IsWhite(c)) * more)).data);
		}
	}
	return true;
}

/** Is this square painted right to its edges? */
static bool IsPaintedToTheEdge(int x, int y)
{
	if (x < 0 || y < 0) return true;
	const TileIndex tile = TileXY(x, y);
	return IsTileType(tile, TileType::Trees) || IsTileType(tile, TileType::Clear);
}

/** How high is the land at a place of this shape? */
static float GetHeightOnShape(const GroundShape &shape, float u, float v)
{
	const GroundShape::Plane &plane = shape.GetPlane(GroundShape::GetHalfAt(u, v, shape.IsBentWestEast()));
	return plane.base + plane.along_x * u + plane.along_y * v;
}

/** Which of the 19 shapes of a square does a picture of open land show? */
static uint GetShapeOfSprite(SpriteID image)
{
	if (image >= SPR_FLAT_1_QUART_SNOW_DESERT_TILE) return (image - SPR_FLAT_1_QUART_SNOW_DESERT_TILE) % SLOPES;
	if (image >= SPR_FARMLAND_BARE) return (image - SPR_FARMLAND_BARE) % SLOPES;
	if (image >= SPR_FLAT_ROCKY_LAND_1) return (image - SPR_FLAT_ROCKY_LAND_1) % SLOPES;
	return image >= SPR_FLAT_ROUGH_LAND_1 ? 0 : (image - SPR_FLAT_BARE_LAND) % SLOPES;
}

/**
 * Paint a square of the land, if it is one of those that the game draws with its own pictures of the ground.
 * @param image The sprite that would be drawn.
 * @param pal Its recolouring.
 * @param sub The part of the sprite that would be drawn, or nothing for all of it.
 * @param tile The square.
 * @param x Where its top corner lies in the viewport.
 * @param y The same, at the height of its lowest corner.
 * @param dpi The part of the screen that is painted.
 * @param edge Whether only a narrow strip behind the square is painted, and not the square.
 * @param edges How far it reaches over its edges.
 * @return Whether it was painted.
 */
static bool PaintSquare(SpriteID image, PaletteID pal, const SubSprite *sub, TileIndex tile, int x, int y, const DrawPixelInfo &dpi, bool edge, GroundEdges edges)
{
	if (tile >= Map::Size() || !HasNewGround()) return false;
	if (image >= SPR_OVERLAY_ROCKS_BASE && image < SPR_OVERLAY_ROCKS_WATER_COAST && IsTileType(tile, TileType::Clear)) return true; // They are in the picture already.
	const std::optional<Parts> own = GetPartsOfSprite(image, pal, tile);
	if (!own.has_value()) return false;
	if (image < SPR_FLAT_ROUGH_LAND && GetMouthOnLand(tile) != DiagDirection::Invalid) return PaintHillOfMouth(GetMouthImage(tile), tile, x, y, dpi, true);
	Blitter *blitter = BlitterFactory::GetCurrentBlitter();
	x += ASIDE;
	if (x + HALF_WIDTH < dpi.left || x - HALF_WIDTH > dpi.left + dpi.width || y + HEIGHT < dpi.top || y - 2 * LEVEL > dpi.top + dpi.height) return true;

	const uint shape = GetShapeOfSprite(image);
	const bool shore = IsShoreSprite(image), bank = IsBankSprite(image), verge = IsVergeSprite(image);
	const GroundShape &piece = GroundShape::Get(shore ? SlopeToSpriteOffset(GetTileSlope(tile)) : bank ? image - SPR_RIVER_BANKS : verge ? image - SPR_VERGES : shape);
	const int tx = TileX(tile), ty = TileY(tile), flat = (tx + ty) * (HEIGHT / 2);
	const uint zoom = to_underlying(dpi.zoom);
	const int step = 1 << zoom;

	const bool canal = verge && IsTileType(tile, TileType::Water);
	const BuiltAround built = _square_alone ? BuiltAround{} : BuiltAround{tx, ty};
	const GroundOfSquare ground(tile, *own, bank || canal, built, zoom);
	if (!ground.valid) return false;
	std::optional<CropsOnSquare> crops;
	if (IsFieldSprite(image)) {
		crops.emplace(tile, zoom, _square_alone);
		if (!crops->IsValid()) return false;
	}
	const LargePicture::Size chance = _chance.GetSize(zoom);
	const LightOfSquare lights(tx, ty, zoom);
	const GridLines grid(zoom);
	LargePicture &beach_picture = GetPicture(bank && (_settings_game.game_creation.landscape != LandscapeType::Tropic || GetTropicZone(tile) != TropicZone::Desert) ? EARTH : SAND);
	if (!beach_picture.IsThere()) return false;
	const LargePicture::Size beach = beach_picture.GetSize(bank ? zoom : std::min(zoom + 2, LargePicture::SIZES - 1)); // A beach has no dunes: it is seen as from far away, where the sand is smooth.
	const LargePicture::Size patches = _chance.GetSize(1);
	const bool tropic = _settings_game.game_creation.landscape == LandscapeType::Tropic, hot_sand = tropic && GetTropicZone(tile) == TropicZone::Desert;

	/* A river: how much water there is around at nine points. The bank runs a little inside of the square. */
	std::array<std::array<float, 3>, 3> water{};
	if (bank) {
		bool dry = false;
		std::array<std::array<bool, 3>, 3> wet;
		for (int a = 0; a < 3; a++) for (int b = 0; b < 3; b++) {
			wet[a][b] = (a == 1 && b == 1) || IsWaterAt(tx + a - 1, ty + b - 1);
			dry |= !wet[a][b];
		}
		if (!dry) return true;
		for (int a = 0; a < 3; a++) for (int b = 0; b < 3; b++) {
			const int a0 = a == 2 ? 1 : a, a1 = a == 0 ? 1 : a, b0 = b == 2 ? 1 : b, b1 = b == 0 ? 1 : b;
			const int count = wet[a0][b0] + wet[a0][b1] + wet[a1][b0] + wet[a1][b1];
			water[a][b] = count == 4 ? 1.f : std::min(.5f, count / 4.f); // The water never touches a square that is dry.
		}
	}
	/* A canal: on which sides is land, and behind which corners? */
	struct DrySides { bool x, y, corner; }; // Seen from a corner: the side along which x does not change, the other one, and what lies beyond the corner.
	std::array<std::array<DrySides, 2>, 2> dry{}; // By the end along x and along y.
	if (canal) {
		auto is_dry = [tile](int dx, int dy, Direction from) { return !IsWateredTile(TileAddXY(tile, dx, dy), from); };
		const std::array<bool, 2> along_x{is_dry(-1, 0, Direction::SW), is_dry(1, 0, Direction::NE)}, along_y{is_dry(0, -1, Direction::SE), is_dry(0, 1, Direction::NW)};
		for (int a : {0, 1}) for (int b : {0, 1}) dry[a][b] = {along_x[a], along_y[b], is_dry(a * 2 - 1, b * 2 - 1, a == 0 ? (b == 0 ? Direction::S : Direction::W) : (b == 0 ? Direction::E : Direction::N))};
	}
	/* How far is a place on a canal away from the land, in parts of a square? The ends of a canal are round. */
	auto from_land = [&dry](float u, float v) {
		static constexpr float ROUNDED = .42f;
		if (u < 0 && v < 0) return dry[0][0].corner ? 0.f : 1.f; // Behind the square is land, or the canal goes on.
		if ((u < 0 && !dry[0][0].x) || (v < 0 && !dry[0][0].y)) return 1.f;
		float nearest = 1;
		for (int i : {0, 1}) for (int j : {0, 1}) {
			const DrySides &sides = dry[i][j];
			const float a = i == 0 ? u : 1 - u, b = j == 0 ? v : 1 - v;
			if (sides.x && sides.y && a < ROUNDED && b < ROUNDED) nearest = std::min(nearest, ROUNDED - std::sqrt((ROUNDED - a) * (ROUNDED - a) + (ROUNDED - b) * (ROUNDED - b)));
			if (sides.x) nearest = std::min(nearest, a);
			if (sides.y) nearest = std::min(nearest, b);
			if (!sides.x && !sides.y && sides.corner) nearest = std::min(nearest, std::sqrt(a * a + b * b));
		}
		return nearest;
	};
	auto paint = [&](int i, int j, int aside, float down, float z) {
		const float u = (down - aside / 2.f) / HEIGHT, v = (down + aside / 2.f) / HEIGHT;
		if (canal) {
			if (from_land(u, v) > .125f + .05f * (chance.Get(x + aside, flat + int(std::floor(down))).g / 255.f - .5f)) return;
		} else if (verge) {
			const Colour there = blitter->GetPixel32(dpi.dst_ptr, i, j);
			if (there.g * 10 < there.r * 11 || there.g * 10 < there.b * 13) return;
		}
		const int gx = x + aside, gy = flat + int(std::floor(down));
		auto get = [&](Reading reading) {
			if (!crops.has_value()) return ground.Get(gx, flat + down, u, v, reading);
			const uint8_t luck = chance.Get(gx, gy).g;
			const float much = crops->GetCover(u, v, luck);
			if (much == 0) return ground.Get(gx, flat + down, u, v, reading);
			const Colour crop = crops->Get(gx, flat + down, u, v, luck, piece.IsFlat(), reading == Reading::Blurred);
			return much == 1 ? crop : Mix(ground.Get(gx, flat + down, u, v, reading), crop, much);
		};
		Colour c = get(piece.IsFlat() ? Reading::Level : Reading::Slope);
		float shallow = 0; // How much of the water one sees here, where the land ends.
		bool sandy = false;
		if (shore || bank) {
			const Colour luck = chance.Get(gx, gy);
			const float edge = luck.r / 255.f, depth = bank ? 15.f : 7.f; // How deep one sees the ground in the water.
			float dry; // How far above the water it is.
			if (bank) {
				const float s = Clamp(u * 2, 0.f, 1.9999f), t = Clamp(v * 2, 0.f, 1.9999f);
				const int a = int(s), b = int(t);
				const float much = (water[a][b] * (1 - s + a) + water[a + 1][b] * (s - a)) * (1 - t + b) + (water[a][b + 1] * (1 - s + a) + water[a + 1][b + 1] * (s - a)) * (t - b);
				dry = (.625f + .14f * (edge - .5f) + .12f * (patches.Get(gx >> 1, gy >> 1).g / 255.f - .5f) - much) * 150.f;
			} else {
				dry = z - 5.f - 7.f * edge;
			}
			if (dry < -depth) return;
			if (bank) {
				/* Dark mud, and the grass begins at once behind it. */
				const float grass = Clamp((dry - 2.f - 5.f * luck.g / 255.f) / 4.f, 0.f, 1.f);
				if (grass < 1.f) {
					const Colour mud = beach.Get(gx, gy);
					auto of = [&](int earth, int green) { const int dark = hot_sand ? earth * 200 / 256 : (earth * 2 + green * 3) * 40 / 256; return uint8_t(dark + (green - dark) * grass); };
					c = Colour(of(mud.r, c.r), of(mud.g, c.g), of(mud.b, c.b));
				}
			} else {
				const float grass = Clamp((dry - 5.5f - 9.f * luck.g / 255.f + 3.f * (c.a - 128) / 128.f) / 3.f, 0.f, 1.f);
				sandy = grass < .5f;
				if (grass < 1.f) {
					const Colour s = beach.GetBetween(gx, flat + down);
					const float wet = dry < 2.5f ? .74f : dry < 5.f ? .74f + .26f * (dry - 2.5f) / 2.5f : 1.f; // Wet sand is darker.
					auto of = [&](int sand, int stone, int green) { const int there = Clamp(int((tropic ? sand : (sand * 5 + stone * 3) / 8) * wet), 0, 255); return uint8_t(there + (green - there) * grass); };
					c = Colour(of(s.r, 128, c.r), of(s.g, 122, c.g), of(s.b, 110, c.b));
				}
			}
			if (dry < 0) shallow = -dry / depth;
		}
		float light = lights.At(u, v, ground.IsWhite(c));
		if (sandy) light = (1 + light) / 2;
		if (built.count > 0) light *= built.GetLight(u, v);
		c = ground.Lit(c, gx, gy, int(256 * light));
		if (grid.AreSeen()) {
			if (const float cover = grid.GetCover(u, v); cover > 0) c = grid.Draw(c, cover, GetBrightness(get(Reading::Blurred)) * light);
		}
		if (shallow > 0) {
			const Colour below = blitter->GetPixel32(dpi.dst_ptr, i, j);
			shallow = .25f + .75f * shallow;
			c = Colour(uint8_t(c.r + (below.r - c.r) * shallow), uint8_t(c.g + (below.g - c.g) * shallow), uint8_t(c.b + (below.b - c.b) * shallow));
		}
		blitter->SetPixel32(dpi.dst_ptr, i, j, PixelColour{0}, c.data);
	};

	/* The pictures of the water begin a little earlier and end a little later, and the grass beside a canal stands out behind it. */
	const bool wet = shore || bank || canal;
	const int more = wet ? std::max(2, step) : verge ? 6 : edge ? std::max(10, step) : edges == GroundEdges::Raised ? std::max(4, step) : 0;
	auto is_ours = [](int x, int y) { return IsPaintedToTheEdge(x, y) || IsTileType(TileXY(x, y), TileType::Water); };
	const std::array<int, 2> behind = {wet && is_ours(tx, ty - 1) ? (canal ? 28 : 12) : more, wet && is_ours(tx - 1, ty) ? (canal ? 28 : 12) : more};
	const int left = std::max(-HALF_WIDTH, sub == nullptr || sub->left <= -HALF_WIDTH ? -HALF_WIDTH : sub->left * int(ZOOM_BASE) - ASIDE);
	const int right = std::min(HALF_WIDTH, sub == nullptr || sub->right >= HALF_WIDTH ? HALF_WIDTH : (sub->right + 1) * int(ZOOM_BASE) - ASIDE);
	const int highest = sub == nullptr || sub->top <= -HEIGHT ? INT_MIN : sub->top * int(ZOOM_BASE), lowest = sub == nullptr || sub->bottom >= 2 * HEIGHT ? INT_MAX : (sub->bottom + 1) * int(ZOOM_BASE);
	for (int i = GetFirstStep(x + left - dpi.left, step); i * step < dpi.width && dpi.left + i * step < x + right; i++) {
		const int aside = dpi.left + i * step - x;
		const GroundShape::Column column = piece.GetColumn(aside);
		const int first = std::max(highest, int(std::floor(column.first)) - behind[aside < 0 ? 0 : 1]);
		const int last = edge ? int(std::floor(column.first)) : std::min<int>(lowest, int(std::floor(column.last)) + (wet ? 2 * step : edges == GroundEdges::Exact ? 0 : step)); // One step more at the end, or there is a gap to the next square.
		for (int j = GetFirstStep(y + first - dpi.top, step); j * step < dpi.height && dpi.top + j * step < y + last; j++) {
			const GroundShape::Place place = column.Get(dpi.top + j * step - y);
			paint(i, j, aside, place.down, place.high);
		}
	}
	if (edge) return true;

	/* What stands on the ground. */
	const ThingsOnSquare things = IsMeadowSprite(image) ? GetHayOnSquare(tx, ty) : crops.has_value() && crops->HasBales() ? GetBalesOnSquare(tx, ty) : ThingsOnSquare{};
	for (const PlacedThing &thing : things) {
		PaintGroundThing(thing.thing, x + int((thing.v - thing.u) * HALF_WIDTH), y + int((thing.u + thing.v) * (HEIGHT / 2) - GetHeightOnShape(piece, thing.u, thing.v)), dpi, lights.At(thing.u, thing.v, false));
	}
	return true;
}

/**
 * Draw the grid over a square with its old picture, which is there already.
 * @param image The sprite.
 * @param x Where its top corner lies in the viewport.
 * @param y The same, at the height of its lowest corner.
 * @param dpi The part of the screen that is painted.
 */
void PaintGridOnOldGround(SpriteID image, int x, int y, const DrawPixelInfo &dpi)
{
	if (image < SPR_FLAT_BARE_LAND || image >= SPR_FLAT_SNOW_DESERT_TILE + SLOPES || BlitterFactory::GetCurrentBlitter()->GetScreenDepth() != 32) return;
	const GridLines grid(to_underlying(dpi.zoom));
	if (!grid.AreSeen()) return;
	x += ASIDE;
	if (x + HALF_WIDTH < dpi.left || x - HALF_WIDTH > dpi.left + dpi.width || y + HEIGHT < dpi.top || y - 2 * LEVEL > dpi.top + dpi.height) return;

	const LandscapeType land = _settings_game.game_creation.landscape;
	const bool ripe = image >= SPR_FARMLAND_STATE_6 && image < SPR_FARMLAND_HAYPACKS + SLOPES, bright = ripe || land == LandscapeType::Toyland || image >= SPR_FLAT_1_QUART_SNOW_DESERT_TILE + 2 * SLOPES;
	const float around = !bright ? 90.f : land == LandscapeType::Arctic && !ripe ? 225.f : 152.f;
	const GroundShape &piece = GroundShape::Get(GetShapeOfSprite(image));
	const int step = 1 << to_underlying(dpi.zoom);
	Blitter *blitter = BlitterFactory::GetCurrentBlitter();
	for (int i = GetFirstStep(x - HALF_WIDTH - dpi.left, step); i * step < dpi.width && dpi.left + i * step < x + HALF_WIDTH; i++) {
		const int aside = dpi.left + i * step - x;
		const GroundShape::Column column = piece.GetColumn(aside);
		for (int j = GetFirstStep(y + int(std::floor(column.first)) - dpi.top, step); j * step < dpi.height && dpi.top + j * step < y + int(std::floor(column.last)) + step; j++) {
			const float down = column.Get(dpi.top + j * step - y).down;
			const float cover = grid.GetCover((down - aside / 2.f) / HEIGHT, (down + aside / 2.f) / HEIGHT);
			if (cover > 0) blitter->SetPixel32(dpi.dst_ptr, i, j, PixelColour{0}, grid.Draw(blitter->GetPixel32(dpi.dst_ptr, i, j), cover, around).data);
		}
	}
}

/**
 * Many pictures of houses, roads and canals end a point before the next square begins. Paint the land there first, so that whatever is drawn afterwards covers it and no gap is seen.
 * The parameters are those of PaintNewGround().
 */
void PaintEdgeOfNewGround(SpriteID image, PaletteID pal, TileIndex tile, int x, int y, const DrawPixelInfo &dpi)
{
	if (image < SPR_FLAT_BARE_LAND || image >= SPR_FLAT_SNOW_DESERT_TILE + SLOPES || tile >= Map::Size()) return;
	const int tx = TileX(tile), ty = TileY(tile);
	if (IsPaintedToTheEdge(tx - 1, ty) && IsPaintedToTheEdge(tx, ty - 1) && IsPaintedToTheEdge(tx - 1, ty - 1)) return;
	if (GetMouthOnLand(tile) == DiagDirection::Invalid) PaintSquare(image, pal, nullptr, tile, x, y, dpi, true, GroundEdges::Level);
}

/**
 * Paint a square of the land, if it is one of those that the game draws with its own pictures of the ground.
 * @param image The sprite that would be drawn.
 * @param pal Its recolouring.
 * @param sub The part of the sprite that would be drawn, or nothing for all of it.
 * @param tile The square.
 * @param x Where its top corner lies in the viewport.
 * @param y The same, at the height of its lowest corner.
 * @param dpi The part of the screen that is painted.
 * @param edges How far it reaches over its edges.
 * @return Whether it was painted.
 */
bool PaintNewGround(SpriteID image, PaletteID pal, const SubSprite *sub, TileIndex tile, int x, int y, const DrawPixelInfo &dpi, GroundEdges edges)
{
	return PaintSquare(image, pal, sub, tile, x, y, dpi, false, edges);
}

/* The same land, seen from so far away that it is not painted any more. */

/** A mixture of kinds of ground, as it looks on the whole. */
struct MixtureFromAfar {
	GroundOfSquare ground; ///< A square of it.
	GroundFromAfar look; ///< What one sees of it from afar, not yet in the light of a place.
};
static std::unordered_map<uint32_t, std::optional<MixtureFromAfar>> _mixtures; ///< By how much of each kind there is. Empty if one of their pictures is missing: then such land has the pictures that it had before.

/** How much a picture of the ground differs from place to place, once for each zoom of the far view. */
struct PatternsFromAfar {
	struct Size {
		std::vector<PatternFromAfar> places; ///< Row by row. Empty if the picture is too small for it.
		int width = 0; ///< Number of columns, a power of two.
		int height = 0; ///< Number of rows, a power of two.
		int drop = 0; ///< By how many rows every second copy is moved.
	};
	std::array<Size, to_underlying(ZoomLevel::Max) - to_underlying(ZoomLevel::SpriteMax)> sizes;
};
static std::array<std::optional<PatternsFromAfar>, KINDS> _patterns;

/** Forget what has been worked out for the far view: there are other pictures of the ground. */
static void ForgetGroundFromAfar()
{
	_mixtures.clear();
	for (auto &pattern : _patterns) pattern.reset();
}

/** Halve the smallest size of a picture again and again. */
static PatternsFromAfar MakePatterns(const LargePicture::Size &picture)
{
	PatternsFromAfar result;
	int width = picture.width, height = picture.height, drop = picture.drop;
	if (!HasAtMostOneBit(height)) return result;
	std::vector<std::array<float, 3>> pixels;
	std::array<float, 3> mean{};
	for (int i = 0; i < width * height; i++) {
		const Colour c = picture.pixels[i];
		pixels.push_back({float(c.r), float(c.g), float(c.b)});
		for (uint k = 0; k < 3; k++) mean[k] += pixels.back()[k] / (width * height);
	}
	for (auto &size : result.sizes) {
		if (width < 2 || height < 2 || drop % 2 != 0) break;
		for (int y = 0; y < height / 2; y++) for (int x = 0; x < width / 2; x++) for (uint k = 0; k < 3; k++) {
			const size_t at = size_t(2 * y) * width + 2 * x;
			pixels[size_t(y) * (width / 2) + x][k] = (pixels[at][k] + pixels[at + 1][k] + pixels[at + width][k] + pixels[at + width + 1][k]) / 4;
		}
		size.width = width /= 2;
		size.height = height /= 2;
		size.drop = drop /= 2;
		auto off = [&mean](const std::array<float, 3> &c, uint k) { return static_cast<int8_t>(Clamp(std::lround(c[k] - mean[k]), -127L, 127L)); };
		for (int i = 0; i < width * height; i++) size.places.push_back({off(pixels[i], 0), off(pixels[i], 1), off(pixels[i], 2)});
	}
	return result;
}

/** Paint some of a mixture and see what colour that is. */
static GroundFromAfar LookFromAfar(const GroundOfSquare &ground)
{
	static constexpr int PLACES = 48; // As many along each axis.
	static constexpr int APART = 1 << to_underlying(ZoomLevel::SpriteMax);
	uint64_t r = 0, g = 0, b = 0;
	for (int y = 0; y < PLACES; y++) for (int x = 0; x < PLACES; x++) {
		const int gx = x * 3 * APART, gy = y * 3 * APART;
		const Colour c = ground.Lit(ground.Get(gx, gy, .5f, .5f, Reading::Level), gx, gy, 256);
		r += c.r;
		g += c.g;
		b += c.b;
	}
	static constexpr int ALL = PLACES * PLACES;
	return {Colour(r / ALL, g / ALL, b / ALL)};
}

/** How bright is a square of the land in the far view? 256 is the light of flat land. @param white Whether snow lies there. */
int GetLightFromAfar(TileIndex tile, bool white)
{
	return int(256 * GetMeanLight(GetHeightsAround(TileX(tile), TileY(tile)), white));
}

/**
 * Get the colour of open land as one sees it from far away. It is taken from what is painted near by.
 * @param tile The square.
 * @param lit Whether the hills have light and shadow.
 * @param[out] unknown Set if nobody has looked at such ground yet. Without this it is painted now, which only the main thread may do.
 * @return The colour, or nothing if this square has a picture of its own.
 */
std::optional<GroundFromAfar> GetGroundFromAfar(TileIndex tile, bool lit, bool *unknown)
{
	const std::optional<Parts> parts = GetPartsOfTile(TileX(tile), TileY(tile));
	if (!parts.has_value()) return std::nullopt;
	uint32_t key = 0;
	for (uint k = 0; k < KINDS; k++) key |= uint32_t((*parts)[k] * 12 + .5f) << (4 * k);
	auto it = _mixtures.find(key);
	if (it == _mixtures.end()) {
		if (unknown != nullptr) {
			*unknown = true;
			return std::nullopt;
		}
		it = _mixtures.try_emplace(key).first;
		const GroundOfSquare ground(tile, *parts, false, {}, to_underlying(ZoomLevel::SpriteMax), true); // Other threads may be painting squares near by, and those are not alone.
		if (ground.valid) {
			MixtureFromAfar &mixture = it->second.emplace(ground, LookFromAfar(ground));
			const auto most = std::ranges::max_element(*parts);
			mixture.look.picture = static_cast<uint8_t>(most - parts->begin());
			mixture.look.much = static_cast<uint8_t>(*most * 255);
			auto &patterns = _patterns[mixture.look.picture];
			if (!patterns.has_value()) patterns = MakePatterns(GetPicture(static_cast<Kind>(mixture.look.picture)).GetSize(to_underlying(ZoomLevel::SpriteMax)));
		}
	}
	if (!it->second.has_value()) return std::nullopt;
	GroundFromAfar look = it->second->look;
	const int gx = (int(TileY(tile)) - int(TileX(tile))) * HALF_WIDTH, gy = (TileX(tile) + TileY(tile) + 1) * (HEIGHT / 2);
	const GroundOfSquare &ground = it->second->ground;
	look.colour = ground.Lit(look.colour, gx, gy, lit ? GetLightFromAfar(tile, ground.IsWhite(look.colour)) : 256);
	return look;
}

/**
 * The large patches and the dunes go on into the far view.
 * @param picture Of which ground, from GetGroundFromAfar().
 * @param x The place, as if all land were flat.
 * @param y The same.
 * @param zoom The zoom of the far view.
 */
PatternFromAfar GetPatternFromAfar(uint8_t picture, int x, int y, ZoomLevel zoom)
{
	if (picture >= KINDS || !_patterns[picture].has_value()) return {};
	const PatternsFromAfar::Size &size = _patterns[picture]->sizes[to_underlying(zoom) - to_underlying(ZoomLevel::DrawMap)];
	if (size.places.empty()) return {};
	const int column = (x + ASIDE) >> to_underlying(zoom), row = y >> to_underlying(zoom);
	return size.places[size_t((row + ((column & size.width) != 0 ? size.drop : 0)) & (size.height - 1)) * size.width + (column & (size.width - 1))];
}

/** Paint squares from now on as if all land around them were flat and like them, or as they are. Nobody else may be drawing. @return How it was before. */
bool ShowSquareAlone(bool alone)
{
	return std::exchange(_square_alone, alone);
}

/** Are squares painted that way now? */
bool IsSquareShownAlone()
{
	return _square_alone;
}

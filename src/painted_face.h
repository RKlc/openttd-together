/*
 * This file is part of OpenTTD.
 * OpenTTD is free software; you can redistribute it and/or modify it under the terms of the GNU General Public License as published by the Free Software Foundation, version 2.
 * OpenTTD is distributed in the hope that it will be useful, but WITHOUT ANY WARRANTY; without even the implied warranty of MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.
 * See the GNU General Public License for more details. You should have received a copy of the GNU General Public License along with OpenTTD. If not, see <https://www.gnu.org/licenses/old-licenses/gpl-2.0>.
 */

/** @file painted_face.h The painted faces of the managers: what one consists of, and how it is kept. */

#ifndef PAINTED_FACE_H
#define PAINTED_FACE_H

#include "company_type.h"
#include "core/random_func.hpp"

#include <array>

/** What a face is put together from. Saved games know the parts by their place here, so a new one comes last. */
enum class FacePart : uint8_t {
	Head,    ///< The bare head. Everything else hangs on its points.
	Brows,   ///< The eyebrows.
	Eyes,    ///< The eyes.
	Nose,    ///< The nose.
	Mouth,   ///< The mouth.
	Beard,   ///< The beard or moustache.
	Hair,    ///< The hair.
	Glasses, ///< The glasses.
	Hat,     ///< The hat.
	Clothes, ///< The clothes.

	End, ///< End marker.
};

/** What of a face can be made larger or smaller, or moved. A new one comes last, too. */
enum class FaceSize : uint8_t {
	Eyes,       ///< The size of the eyes.
	Nose,       ///< The size of the nose.
	NoseLength, ///< How far down the nose reaches.
	Mouth,      ///< The width of the mouth.
	Lips,       ///< How full the lips are.
	Jaw,        ///< The width of the jaw.
	Chin,       ///< How far down the chin reaches.
	Ears,       ///< The size of the ears.
	BrowHeight, ///< How high the eyebrows are.
	Frown,      ///< How far the eyebrows go down towards the nose.

	End, ///< End marker.
};

/** A painted face. */
struct PaintedFace {
	static constexpr int8_t MAX_SIZE = 10; ///< Everything in #FaceSize goes from minus this to this. Nought is as it was painted.

	std::array<uint8_t, to_underlying(FacePart::End)> parts{}; ///< Which one of each #FacePart it is.
	uint8_t hair_colour = 0; ///< The colour of hair, beard and eyebrows, or 0 as they are painted.
	uint8_t eye_colour = 0; ///< The colour of the eyes, counted from 1, or 0 as they are painted.
	std::array<int8_t, to_underlying(FaceSize::End)> sizes{}; ///< What has been made larger or smaller.

	uint8_t &operator[](FacePart part) { return this->parts[to_underlying(part)]; }
	uint8_t operator[](FacePart part) const { return this->parts[to_underlying(part)]; }
	int8_t &operator[](FaceSize size) { return this->sizes[to_underlying(size)]; }
	int8_t operator[](FaceSize size) const { return this->sizes[to_underlying(size)]; }

	auto operator<=>(const PaintedFace &) const = default;
};

bool IsPaintedFaceValid(const PaintedFace &face);
bool IsPaintedFaceOfWoman(const PaintedFace &face);
std::string FormatPaintedFaceCode(const PaintedFace &face);
std::optional<PaintedFace> ParsePaintedFaceCode(std::string_view code);

PaintedFace GetPaintedFace(const CompanyManagerFace &cmf);
void SetPaintedFace(CompanyManagerFace &cmf, const PaintedFace &face);
void ChooseFacePerson(Company &c);

PaintedFace GetWithHairThatFits(PaintedFace face);
PaintedFace MakeRandomPaintedFace(const PaintedFace &face, std::optional<FacePart> only, Randomizer &randomizer);

#endif /* PAINTED_FACE_H */

/*
 * This file is part of OpenTTD.
 * OpenTTD is free software; you can redistribute it and/or modify it under the terms of the GNU General Public License as published by the Free Software Foundation, version 2.
 * OpenTTD is distributed in the hope that it will be useful, but WITHOUT ANY WARRANTY; without even the implied warranty of MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.
 * See the GNU General Public License for more details. You should have received a copy of the GNU General Public License along with OpenTTD. If not, see <https://www.gnu.org/licenses/old-licenses/gpl-2.0>.
 */

/** @file painted_face.cpp The painted faces of the managers: which there are, and how a face is kept. How they are drawn is in painted_face_drawing.cpp. */

#include "stdafx.h"
#include "painted_face.h"
#include "company_base.h"
#include "company_manager_face.h"
#include "core/format.hpp"
#include "core/string_consumer.hpp"
#include "painted_face_parts.h"

#include "table/strings.h"
#include "table/painted_faces.h"

#include "safeguards.h"

/** Get what the file with the pictures has to be like. */
FacePictureFileInfo GetFacePictureFileInfo()
{
	return {FACE_PICTURE_COUNT, FACE_PICTURES_CHECKSUM};
}

/** Get the bare heads. */
std::span<const FaceHead> GetFaceHeads()
{
	return _face_heads;
}

/**
 * Get all parts of a kind.
 * @param part The kind, but not the heads.
 * @return The parts.
 */
std::span<const FacePartSpec> GetFaceParts(FacePart part)
{
	switch (part) {
		case FacePart::Brows:   return _face_brows;
		case FacePart::Eyes:    return _face_eyes;
		case FacePart::Nose:    return _face_nose;
		case FacePart::Mouth:   return _face_mouth;
		case FacePart::Beard:   return _face_beard;
		case FacePart::Hair:    return _face_hair;
		case FacePart::Glasses: return _face_glasses;
		case FacePart::Hat:     return _face_hat;
		case FacePart::Clothes: return _face_clothes;
		default: NOT_REACHED();
	}
}

/** Get the colours of hair. The first one leaves it as it is painted. */
std::span<const FaceHairColour> GetFaceHairColours()
{
	return _face_hair_colours;
}

/** Get the colours of eyes. */
std::span<const FaceEyeColour> GetFaceEyeColours()
{
	return _face_eye_colours;
}

/** Get the finished people. */
std::span<const FacePerson> GetFacePeople()
{
	return _face_people;
}

/**
 * Get how many there are of a kind.
 * @param part The kind.
 * @return Their number.
 */
size_t GetFacePartCount(FacePart part)
{
	return part == FacePart::Head ? std::size(_face_heads) : GetFaceParts(part).size();
}

/**
 * Get the name of a part, if it has one: only what stands for none is called by a name, the others are seen.
 * @param part The kind.
 * @param number Which one of them.
 * @return The name, or \c STR_NULL.
 */
StringID GetFacePartName(FacePart part, uint number)
{
	if (part == FacePart::Head || GetFaceParts(part)[number].IsPainted()) return STR_NULL;

	switch (part) {
		case FacePart::Hair:    return STR_PAINTED_FACE_BALD;
		case FacePart::Clothes: return STR_PAINTED_FACE_T_SHIRT;
		default:                return STR_PAINTED_FACE_NONE;
	}
}

/**
 * Is there everything that a face says it has?
 * @param face The face.
 * @return Whether it can be drawn.
 */
bool IsPaintedFaceValid(const PaintedFace &face)
{
	for (FacePart part : EnumRange(FacePart::End)) {
		if (face[part] >= GetFacePartCount(part)) return false;
	}
	for (int8_t size : face.sizes) {
		if (size < -PaintedFace::MAX_SIZE || size > PaintedFace::MAX_SIZE) return false;
	}
	return face.hair_colour < std::size(_face_hair_colours) && face.eye_colour <= std::size(_face_eye_colours);
}

/**
 * Is it the face of a woman?
 * @param face The face.
 * @return Whether its head is that of a woman.
 */
bool IsPaintedFaceOfWoman(const PaintedFace &face)
{
	return _face_heads[face[FacePart::Head]].woman;
}

/**
 * Write a face as text: its parts, its colours and its sizes, as in "4,1,0,0,0,0,1,1,0,1;0,0;0,0,0,0,0,0,0,0,0,0". Saved games, the settings of the player and the network know it like this.
 * @param face The face.
 * @return The text.
 */
std::string FormatPaintedFaceCode(const PaintedFace &face)
{
	auto join = [](const auto &values) {
		std::string result;
		for (int value : values) fmt::format_to(std::back_inserter(result), "{}{}", result.empty() ? "" : ",", value);
		return result;
	};
	return fmt::format("{};{},{};{}", join(face.parts), face.hair_colour, face.eye_colour, join(face.sizes));
}

/**
 * Read a face from text. What a shorter text from an earlier version does not say stays as it is painted.
 * @param code The text.
 * @return The face, or nothing if the text is empty or names something that there is not.
 */
std::optional<PaintedFace> ParsePaintedFaceCode(std::string_view code)
{
	if (code.empty()) return std::nullopt;

	StringConsumer consumer{code};
	auto read = [&consumer](auto &...values) {
		bool good = true;
		bool more = true;
		auto next = [&](auto &value) {
			if (!good || !more) return;
			const auto number = consumer.TryReadIntegerBase<int>(10);
			good = number.has_value() && IsInsideMM(*number, std::numeric_limits<std::remove_reference_t<decltype(value)>>::min(), std::numeric_limits<std::remove_reference_t<decltype(value)>>::max() + 1);
			if (good) value = *number;
			more = consumer.ReadCharIf(',');
		};
		(next(values), ...);
		return good && !more;
	};

	PaintedFace face;
	if (!std::apply(read, face.parts)) return std::nullopt;
	if (consumer.ReadCharIf(';') && !read(face.hair_colour, face.eye_colour)) return std::nullopt;
	if (consumer.ReadCharIf(';') && !std::apply(read, face.sizes)) return std::nullopt;
	if (consumer.AnyBytesLeft() || !IsPaintedFaceValid(face)) return std::nullopt;
	return face;
}

/**
 * Find the finished person who fits best to a manager of whom only the face of the original game is known.
 * @param cmf The face of the original game.
 * @param taken The heads that others have already.
 * @return The person. It is the same on every computer, and as long as the others stay the same.
 */
static const FacePerson &FindFacePerson(const CompanyManagerFace &cmf, std::span<const uint8_t> taken)
{
	/* The styles of the original game are a man and a woman with light skin, and both again with dark skin. */
	const bool woman = HasBit(cmf.style, 0);
	const bool dark = HasBit(cmf.style, 1);

	static constexpr float DARK_SKIN = 0.45f; // How much red there is in the lightest one.
	std::vector<const FacePerson *> fitting;
	for (uint accuracy = 3; fitting.empty(); accuracy--) {
		for (const FacePerson &person : _face_people) {
			const uint8_t number = person.face[FacePart::Head];
			const FaceHead &head = _face_heads[number];
			if (accuracy >= 1 && head.woman != woman) continue;
			if (accuracy >= 2 && std::ranges::find(taken, number) != std::end(taken)) continue;
			if (accuracy >= 3 && (head.neck[0] < DARK_SKIN) != dark) continue;
			fitting.push_back(&person);
		}
	}
	return *fitting[(cmf.bits ^ cmf.bits >> 11 ^ cmf.bits >> 22) % fitting.size()];
}

/**
 * Get the painted face of a manager.
 * @param cmf What is known of the face.
 * @return The face that has been chosen, or else a person who fits to the face of the original game.
 */
PaintedFace GetPaintedFace(const CompanyManagerFace &cmf)
{
	if (const auto face = ParsePaintedFaceCode(cmf.painted); face.has_value()) return *face;
	return FindFacePerson(cmf, {}).face;
}

/**
 * Set the painted face of a manager.
 * @param cmf The face of the manager.
 * @param face The painted face. It has to be valid.
 */
void SetPaintedFace(CompanyManagerFace &cmf, const PaintedFace &face)
{
	cmf.painted = FormatPaintedFaceCode(face);

	/* Who sees the faces of the original game should not take a woman for a man, and scripts neither. */
	if (const uint other = cmf.style ^ 1; HasBit(cmf.style, 0) != IsPaintedFaceOfWoman(face) && other < GetNumCompanyManagerFaceStyles()) {
		SetCompanyManagerFaceStyle(cmf, other);
		ScaleAllCompanyManagerFaceBits(cmf, GetCompanyManagerFaceVars(other));
	}
}

/**
 * Give the manager of a company a painted face: one of the finished people whom no other company has, as long as there are enough.
 * @param c The company. The face of the original game that it has says whether it is a man or a woman.
 */
void ChooseFacePerson(Company &c)
{
	std::vector<uint8_t> taken;
	for (const Company *other : Company::Iterate()) {
		if (other == &c) continue;
		if (const auto face = ParsePaintedFaceCode(other->face.painted); face.has_value()) taken.push_back((*face)[FacePart::Head]);
	}
	c.face.painted = FormatPaintedFaceCode(FindFacePerson(c.face, taken).face);
}

/**
 * Some hair is only that what is seen below a hat. Without a hat the head gets another one.
 * @param face The face.
 * @return The face with hair that goes with it.
 */
PaintedFace GetWithHairThatFits(PaintedFace face)
{
	if (GetFacePart(face, FacePart::Hat).IsPainted() || !GetFacePart(face, FacePart::Hair).needs_hat) return face;

	for (uint8_t i = 0; i < std::size(_face_hair); i++) {
		const FacePartSpec &hair = _face_hair[i];
		if (hair.IsPainted() && !hair.needs_hat && _face_heads[hair.wearer].woman == IsPaintedFaceOfWoman(face)) {
			face[FacePart::Hair] = i;
			break;
		}
	}
	return face;
}

/**
 * Let chance decide about a face.
 * @param face The face as it is now.
 * @param only The only part that changes, or nothing for all of it.
 * @param randomizer Where chance comes from.
 * @return The new face.
 */
PaintedFace MakeRandomPaintedFace(const PaintedFace &face, std::optional<FacePart> only, Randomizer &randomizer)
{
	PaintedFace result = face;
	auto changes = [&only](FacePart part) { return !only.has_value() || *only == part; };

	if (changes(FacePart::Head)) result[FacePart::Head] = randomizer.Next(static_cast<uint32_t>(std::size(_face_heads)));
	const bool woman = IsPaintedFaceOfWoman(result);

	for (FacePart part : {FacePart::Hat, FacePart::Eyes, FacePart::Mouth, FacePart::Nose, FacePart::Brows, FacePart::Hair, FacePart::Beard, FacePart::Glasses, FacePart::Clothes}) {
		if (!changes(part)) continue;

		result[part] = 0;
		if (part == FacePart::Beard && woman) continue;
		/* Not everybody has everything. */
		if (!only.has_value() && part == FacePart::Hat && randomizer.Next(4) != 0) continue;
		if (!only.has_value() && (part == FacePart::Beard || part == FacePart::Glasses) && randomizer.Next(2) != 0) continue;

		std::vector<uint8_t> fitting;
		const std::span<const FacePartSpec> parts = GetFaceParts(part);
		for (uint8_t i = 0; i < parts.size(); i++) {
			if (parts[i].IsPainted() ? _face_heads[parts[i].wearer].woman != woman : part == FacePart::Brows) continue;
			if (parts[i].needs_hat && result[FacePart::Hat] == 0) continue;
			fitting.push_back(i);
		}
		result[part] = fitting[randomizer.Next(static_cast<uint32_t>(fitting.size()))];
	}

	if (changes(FacePart::Eyes)) {
		/* Twice as often as any other colour the one that they are painted with. */
		const uint32_t colour = randomizer.Next(static_cast<uint32_t>(std::size(_face_eye_colours) + 2));
		result.eye_colour = colour <= std::size(_face_eye_colours) ? static_cast<uint8_t>(colour) : 0;
	}
	if (changes(FacePart::Hair)) result.hair_colour = randomizer.Next(static_cast<uint32_t>(std::size(_face_hair_colours)));
	if (!only.has_value()) {
		for (int8_t &size : result.sizes) size = randomizer.Next(20) < 7 ? static_cast<int8_t>(randomizer.Next(2 * PaintedFace::MAX_SIZE + 1)) - PaintedFace::MAX_SIZE : 0;
	}
	return GetWithHairThatFits(result);
}

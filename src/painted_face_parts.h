/*
 * This file is part of OpenTTD.
 * OpenTTD is free software; you can redistribute it and/or modify it under the terms of the GNU General Public License as published by the Free Software Foundation, version 2.
 * OpenTTD is distributed in the hope that it will be useful, but WITHOUT ANY WARRANTY; without even the implied warranty of MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.
 * See the GNU General Public License for more details. You should have received a copy of the GNU General Public License along with OpenTTD. If not, see <https://www.gnu.org/licenses/old-licenses/gpl-2.0>.
 */

/** @file painted_face_parts.h The parts that painted faces are put together from. */

#ifndef PAINTED_FACE_PARTS_H
#define PAINTED_FACE_PARTS_H

#include "gfx_type.h"
#include "painted_face.h"
#include "strings_type.h"

static constexpr uint16_t NO_FACE_PICTURE = UINT16_MAX; ///< There is no such picture.

/** A place on the canvas on which all faces are painted, 560 by 760 pixels. */
struct FacePosition {
	double x = 0; ///< From its left edge.
	double y = 0; ///< From its upper edge.
};

/** The points of a head, in the order of the table. Every other part hangs on some of them. */
enum class FacePoint : uint8_t {
	Eye1, Eye2,                                                                     ///< The middle of both eyes.
	Root, Nose,                                                                     ///< The root of the nose, and its lower end.
	Mouth, Mouth1, Mouth2, Lip,                                                     ///< The mouth, its corners, and the lower edge of its lip.
	Chin, Jaw1, Jaw2, JawEar,                                                       ///< The chin, both sides of the jaw, and where it meets the ear.
	EarTop, EarBack, EarLow,                                                        ///< The ear.
	Forehead, Temple1, Temple2, Cheek1, Cheek2, Nape,                               ///< Where the hair ends.
	NeckLeft, NeckRight, NeckLeft2, NeckRight2, Pit,                                ///< Both sides of the neck, below and higher up, and the pit of the throat.
	SkullMinus70, SkullMinus50, SkullMinus30, SkullMinus10, Skull10, Skull30, Skull48, Skull65, ///< The outline of the skull, by the angle from its top.

	End, ///< End marker.
};

/** The points of a head and of its eyebrows. */
struct FacePoints {
	std::array<FacePosition, to_underlying(FacePoint::End)> points{}; ///< The points in the order of #FacePoint.
	std::array<FacePosition, 12> brows{}; ///< Six points along each eyebrow, from the outside to the nose and on to the outside.

	FacePosition &operator[](FacePoint point) { return this->points[to_underlying(point)]; }
	const FacePosition &operator[](FacePoint point) const { return this->points[to_underlying(point)]; }
};

/** A bare head. */
struct FaceHead {
	bool woman;                 ///< Whether it is the head of a woman.
	uint16_t skin;              ///< The head without eyebrows, eyes, nose and mouth.
	uint16_t jaw;               ///< What of it lies in front of the clothes.
	uint16_t shirt;             ///< The shirt in which it was painted.
	std::array<float, 3> neck;  ///< The colour of its neck.
	FacePoints points;          ///< Its points.
};

/** A point of a coat that comes to lie beside a point of the neck. */
struct FaceHold {
	FacePosition at;     ///< The point of the coat, as it was painted.
	FacePoint to;        ///< The point of the wearer.
	FacePosition offset; ///< How far beside it.
};

/** One of the eyebrows, eyes, noses, hats and so on. What it does not have is left out. */
struct FacePartSpec {
	uint8_t wearer = 0;                      ///< The head on which it was painted.
	bool needs_hat = false;                  ///< This is what is seen of the hair below a hat.
	bool moustache = false;                  ///< This beard hangs on nose and mouth alone.
	uint16_t picture = NO_FACE_PICTURE;      ///< The part itself.
	uint16_t around = NO_FACE_PICTURE;       ///< The skin around it, in a few points. Its light and shade are measured by it.
	uint16_t keep = NO_FACE_PICTURE;         ///< How much of a pixel is the iris, and how much of it keeps its colour on every skin.
	uint16_t shade = NO_FACE_PICTURE;        ///< The shadow that it throws on the face, in a quarter of the size.
	uint16_t behind = NO_FACE_PICTURE;       ///< What of it lies behind the head.
	uint16_t trim = NO_FACE_PICTURE;         ///< What of the head this hair takes away, such as the edge of a skull that is broader.
	uint16_t hide = NO_FACE_PICTURE;         ///< What of head and hair cannot be seen below this hat.
	uint16_t far_lens = NO_FACE_PICTURE;     ///< The lens that stands behind the nose.
	uint16_t under = NO_FACE_PICTURE;        ///< The underside of the hat, behind the head.
	uint16_t cut = NO_FACE_PICTURE;          ///< Where no neck is seen beside these clothes.
	uint16_t inside = NO_FACE_PICTURE;       ///< The inside of the collar, behind the neck.
	uint16_t chest = NO_FACE_PICTURE;        ///< The skin in an open collar.
	uint16_t jewel = NO_FACE_PICTURE;        ///< An earring that belongs to the hair.
	uint16_t jewel_behind = NO_FACE_PICTURE; ///< The one at the other ear.
	Rect box{};                              ///< Where it was cut out. The skin around it fills this.
	std::array<float, 3> light{};            ///< How dark and how light the hair is, and its middle, from 0 to 1.
	std::array<float, 3> neck{};             ///< The colour of the neck that it was painted with.
	std::span<const FacePosition> line{};    ///< The edge of the nose from top to bottom. The far lens ends there.
	std::span<const FaceHold> hold{};        ///< Points of its own that lie beside points of the neck.

	/** Whether anything is painted at all. Otherwise it stands for none. */
	constexpr bool IsPainted() const { return this->picture != NO_FACE_PICTURE; }
};

/** A colour of the hair. */
struct FaceHairColour {
	StringID name; ///< What it is called.
	std::array<Colour, 3> ramp; ///< What is dark, middle and light in it. The first colour of all has none.
};

/** A colour of the eyes. */
struct FaceEyeColour {
	StringID name; ///< What it is called.
	Colour colour; ///< The colour.
};

/** One of the finished people. */
struct FacePerson {
	StringID name;    ///< What this person is called.
	PaintedFace face; ///< The face.
};

/** By this the program knows the file with the pictures that belongs to it. */
struct FacePictureFileInfo {
	size_t count;      ///< How many pictures there are in it.
	uint32_t checksum; ///< Its checksum.
};

FacePictureFileInfo GetFacePictureFileInfo();
std::span<const FaceHead> GetFaceHeads();
std::span<const FacePartSpec> GetFaceParts(FacePart part);
std::span<const FaceHairColour> GetFaceHairColours();
std::span<const FaceEyeColour> GetFaceEyeColours();
std::span<const FacePerson> GetFacePeople();
size_t GetFacePartCount(FacePart part);
StringID GetFacePartName(FacePart part, uint number);

/**
 * Get what a face has of one kind.
 * @param face The face.
 * @param part The kind, but not the head.
 * @return The part.
 */
inline const FacePartSpec &GetFacePart(const PaintedFace &face, FacePart part)
{
	return GetFaceParts(part)[face[part]];
}

#endif /* PAINTED_FACE_PARTS_H */

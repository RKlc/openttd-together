/*
 * This file is part of OpenTTD.
 * OpenTTD is free software; you can redistribute it and/or modify it under the terms of the GNU General Public License as published by the Free Software Foundation, version 2.
 * OpenTTD is distributed in the hope that it will be useful, but WITHOUT ANY WARRANTY; without even the implied warranty of MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.
 * See the GNU General Public License for more details. You should have received a copy of the GNU General Public License along with OpenTTD. If not, see <https://www.gnu.org/licenses/old-licenses/gpl-2.0>.
 */

/** @file painted_face.cpp Tests for the painted faces of the managers: how they are kept, and who gets which. */

#include "../stdafx.h"

#include "../3rdparty/catch2/catch.hpp"

#include "../command_func.h"
#include "../company_base.h"
#include "../company_cmd.h"
#include "../company_func.h"
#include "../company_manager_face.h"
#include "../core/backup_type.hpp"
#include "../painted_face.h"
#include "../painted_face_parts.h"

#include <set>

#include "../safeguards.h"

/** Companies for these tests. They go away at the end. */
struct PaintedFaceFixture {
	AutoRestoreBackup<CompanyID> current{_current_company, _current_company};

	PaintedFaceFixture()
	{
		_company_pool.CleanPool();
		ResetFaces();
	}
	~PaintedFaceFixture() { _company_pool.CleanPool(); }

	/** Found a company whose manager has this face of the original game. */
	Company *Found(uint style, uint32_t bits)
	{
		REQUIRE(Company::CanAllocateItem());
		Company *c = Company::Create();
		SetCompanyManagerFaceStyle(c->face, style);
		c->face.bits = bits;
		return c;
	}
};

TEST_CASE("Every part of a painted face has pictures and a head on which it was painted", "[painted-face]")
{
	const size_t pictures = GetFacePictureFileInfo().count;
	for (const FaceHead &head : GetFaceHeads()) {
		CHECK(head.skin < pictures);
		CHECK(head.jaw < pictures);
		CHECK(head.shirt < pictures);
	}
	for (FacePart part : EnumRange(FacePart::Brows, FacePart::End)) {
		CAPTURE(part);
		REQUIRE(GetFacePartCount(part) == GetFaceParts(part).size());
		for (const FacePartSpec &spec : GetFaceParts(part)) {
			CHECK(spec.wearer < GetFaceHeads().size());
			for (uint16_t picture : {spec.picture, spec.around, spec.keep, spec.shade, spec.behind, spec.trim, spec.hide, spec.far_lens, spec.under, spec.cut, spec.inside, spec.chest, spec.jewel, spec.jewel_behind}) {
				CHECK((picture == NO_FACE_PICTURE || (spec.IsPainted() && picture < pictures)));
			}
		}
	}

	/* A face always has eyes, a nose and a mouth. */
	for (FacePart part : {FacePart::Eyes, FacePart::Nose, FacePart::Mouth}) {
		CHECK(std::ranges::all_of(GetFaceParts(part), &FacePartSpec::IsPainted));
		CHECK(std::ranges::all_of(GetFaceParts(part), [&](const FacePartSpec &spec) { return spec.around < pictures && spec.box.Width() > 1 && spec.box.Height() > 1; }));
	}
	/* What stands for none comes first. */
	for (FacePart part : {FacePart::Brows, FacePart::Beard, FacePart::Hair, FacePart::Glasses, FacePart::Hat, FacePart::Clothes}) CHECK_FALSE(GetFaceParts(part)[0].IsPainted());

	/* The finished people wear what was painted on them. */
	for (const FacePerson &person : GetFacePeople()) {
		CHECK(IsPaintedFaceValid(person.face));
		for (FacePart part : EnumRange(FacePart::Brows, FacePart::End)) {
			const FacePartSpec &spec = GetFacePart(person.face, part);
			CHECK((!spec.IsPainted() || spec.wearer == person.face[FacePart::Head]));
		}
	}
}

TEST_CASE("A painted face can be written down and read again", "[painted-face]")
{
	for (const FacePerson &person : GetFacePeople()) CHECK(ParsePaintedFaceCode(FormatPaintedFaceCode(person.face)) == person.face);

	PaintedFace face = GetFacePeople()[0].face;
	face.hair_colour = 7;
	face.eye_colour = 6;
	face[FaceSize::Eyes] = 10;
	face[FaceSize::Frown] = -10;
	CHECK(FormatPaintedFaceCode(face) == "4,1,0,0,0,0,1,1,0,1;7,6;10,0,0,0,0,0,0,0,0,-10");
	CHECK(ParsePaintedFaceCode("4,1,0,0,0,0,1,1,0,1;7,6;10,0,0,0,0,0,0,0,0,-10") == face);

	SECTION("What an earlier version did not know stays as it is painted")
	{
		CHECK(ParsePaintedFaceCode("4,1,0,0,0,0,1,1,0,1") == GetFacePeople()[0].face);
		CHECK(ParsePaintedFaceCode("4,1,0,0,0,0,1,1,0,1;0;0,0") == GetFacePeople()[0].face);
		CHECK(ParsePaintedFaceCode("4") == PaintedFace{{4}});
	}
	SECTION("Something else is not a face")
	{
		const std::string_view code = GENERATE("", "x", "-1", "18", "300", "4,", "4,99", "4,1,0,0,0,0,1,1,0,1,0", "4,1,0,0,0,0,1,1,0,1;8", "4,1,0,0,0,0,1,1,0,1;0,7", "4,1,0,0,0,0,1,1,0,1;0,0,0", "4,1,0,0,0,0,1,1,0,1;0,0;11", "4,1,0,0,0,0,1,1,0,1;0,0;-11",
				"4,1,0,0,0,0,1,1,0,1;0,0;0,0,0,0,0,0,0,0,0,0,0", "4;0,0;0;0", "4 ", " 4", "4;0,0;0 0", "4,1,0,0,0,0,1,1,0,1;7,6;1000");
		CAPTURE(code);
		CHECK_FALSE(ParsePaintedFaceCode(code).has_value());
	}
}

TEST_CASE_METHOD(PaintedFaceFixture, "Every manager gets a person of the same sex whom no other company has", "[painted-face]")
{
	/* Eight men and six women are there. */
	std::set<uint8_t> men;
	std::set<uint8_t> women;
	for (uint i = 0; i < 14; i++) {
		CAPTURE(i);
		const bool woman = i % 2 != 0 && i < 12;
		Company *c = this->Found((woman ? 1 : 0) + (i % 4 < 2 ? 0 : 2), 0x12345678 * i);
		const PaintedFace expected = GetPaintedFace(c->face);
		CHECK(IsPaintedFaceOfWoman(expected) == woman);
		ChooseFacePerson(*c);
		const auto face = ParsePaintedFaceCode(c->face.painted);
		REQUIRE(face.has_value());
		CHECK(GetPaintedFace(c->face) == *face);
		CHECK(IsPaintedFaceOfWoman(*face) == woman);
		CHECK((woman ? women : men).insert((*face)[FacePart::Head]).second);
	}
	CHECK(men.size() == 8);
	CHECK(women.size() == 6);

	/* Now somebody has to come twice. */
	Company *last = this->Found(1, 7);
	ChooseFacePerson(*last);
	CHECK(IsPaintedFaceOfWoman(GetPaintedFace(last->face)));
}

TEST_CASE_METHOD(PaintedFaceFixture, "A player changes the painted face of the manager, and everybody gets to know it", "[painted-face]")
{
	Company *c = this->Found(0, 0);
	ChooseFacePerson(*c);
	_current_company = c->index;
	const std::string before = c->face.painted;

	CHECK(Command<Commands::SetCompanyPaintedFace>::Do(DoCommandFlag::Execute, "99").Failed());
	CHECK(Command<Commands::SetCompanyPaintedFace>::Do(DoCommandFlag::Execute, "").Failed());
	CHECK(c->face.painted == before);

	/* The aviator, with other hair. Who sees the faces of the original game sees a woman, too. */
	PaintedFace face = GetFacePeople()[7].face;
	REQUIRE(IsPaintedFaceOfWoman(face));
	face.hair_colour = 4;
	CHECK(Command<Commands::SetCompanyPaintedFace>::Do(DoCommandFlags{}, FormatPaintedFaceCode(face)).Succeeded());
	CHECK(c->face.painted == before);
	CHECK(Command<Commands::SetCompanyPaintedFace>::Do(DoCommandFlag::Execute, FormatPaintedFaceCode(face)).Succeeded());
	CHECK(GetPaintedFace(c->face) == face);
	CHECK(c->face.style == 1);
	CHECK(c->face.style_label == GetCompanyManagerFaceSpec(1)->label);

	/* A script, or somebody who sees the faces of the original game, chooses a man. */
	CHECK(Command<Commands::SetCompanyManagerFace>::Do(DoCommandFlag::Execute, 2, 0).Succeeded());
	CHECK_FALSE(IsPaintedFaceOfWoman(GetPaintedFace(c->face)));
}

TEST_CASE("The dice make faces that fit together", "[painted-face]")
{
	Randomizer randomizer;
	randomizer.SetSeed(20261230);
	PaintedFace face = GetFacePeople()[0].face;
	std::array<std::set<uint8_t>, to_underlying(FacePart::End)> seen;
	for (int i = 0; i < 3000; i++) {
		face = MakeRandomPaintedFace(face, std::nullopt, randomizer);
		REQUIRE(IsPaintedFaceValid(face));
		REQUIRE((!IsPaintedFaceOfWoman(face) || !GetFacePart(face, FacePart::Beard).IsPainted()));
		REQUIRE((GetFacePart(face, FacePart::Hat).IsPainted() || !GetFacePart(face, FacePart::Hair).needs_hat));
		REQUIRE(GetFacePart(face, FacePart::Brows).IsPainted());
		for (FacePart part : EnumRange(FacePart::End)) seen[to_underlying(part)].insert(face[part]);
	}
	for (FacePart part : EnumRange(FacePart::End)) CHECK(seen[to_underlying(part)].size() == GetFacePartCount(part) - (part == FacePart::Brows ? 1 : 0));

	SECTION("The small dice change one part only")
	{
		const PaintedFace before = face;
		const FacePart only = GENERATE(FacePart::Head, FacePart::Brows, FacePart::Eyes, FacePart::Nose, FacePart::Mouth, FacePart::Beard, FacePart::Glasses, FacePart::Clothes);
		CAPTURE(only);
		for (int i = 0; i < 50; i++) {
			PaintedFace changed = MakeRandomPaintedFace(before, only, randomizer);
			REQUIRE(IsPaintedFaceValid(changed));
			changed[only] = before[only];
			if (only == FacePart::Eyes) changed.eye_colour = before.eye_colour;
			REQUIRE(changed == before);
		}
	}
	SECTION("Whoever takes off a hat gets hair that can be seen")
	{
		face = GetFacePeople()[8].face; // The captain.
		REQUIRE(GetFacePart(face, FacePart::Hair).needs_hat);
		CHECK(GetWithHairThatFits(face) == face);
		face[FacePart::Hat] = 0;
		const PaintedFace changed = GetWithHairThatFits(face);
		CHECK(GetFacePart(changed, FacePart::Hair).IsPainted());
		CHECK_FALSE(GetFacePart(changed, FacePart::Hair).needs_hat);
	}
}

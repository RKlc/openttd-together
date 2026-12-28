/*
 * This file is part of OpenTTD.
 * OpenTTD is free software; you can redistribute it and/or modify it under the terms of the GNU General Public License as published by the Free Software Foundation, version 2.
 * OpenTTD is distributed in the hope that it will be useful, but WITHOUT ANY WARRANTY; without even the implied warranty of MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.
 * See the GNU General Public License for more details. You should have received a copy of the GNU General Public License along with OpenTTD. If not, see <https://www.gnu.org/licenses/old-licenses/gpl-2.0>.
 */

/** @file purchase_info.cpp What a window for buying vehicles tells about a vehicle: what drives it, and how much of the text of its graphics set is shown. */

#include "stdafx.h"
#include "purchase_info.h"

#include "core/string_consumer.hpp"
#include "core/utf8.hpp"
#include "elrail_func.h"
#include "engine_base.h"

#include "table/control_codes.h"
#include "table/strings.h"

#include <vector>

#include "safeguards.h"

/**
 * Find out what drives a rail vehicle.
 *
 * The game asks for the class only to choose a sound and the smoke. Sets that bring both themselves leave it empty, and empty is steam. So steam alone means nothing, and what the running
 * costs go by counts. A few motor cars run at the price of steam: they are known by the smoke that they never make.
 * @param facts What the vehicle says.
 * @return What drives it, or \c std::nullopt if nothing does or if it does not tell.
 */
std::optional<EngineDrive> GetEngineDrive(const EngineDriveFacts &facts)
{
	if (!facts.has_power && !facts.needs_wires) return std::nullopt; // A control car.

	if (facts.engclass == EngineClass::Diesel) return EngineDrive::Diesel;
	if (facts.engclass == EngineClass::Electric) return EngineDrive::Electric;

	switch (facts.running_cost_class) {
		case Price::RunningTrainSteam: return facts.never_smokes ? EngineDrive::Diesel : EngineDrive::Steam;
		case Price::RunningTrainDiesel: return EngineDrive::Diesel;
		case Price::RunningTrainElectric: return EngineDrive::Electric;
		default: break;
	}

	if (facts.engclass == EngineClass::Monorail || facts.engclass == EngineClass::Maglev) return EngineDrive::Electric;
	return std::nullopt;
}

/**
 * Find out what drives an engine.
 * @param e The engine.
 * @return What drives it, or \c std::nullopt if it is a wagon or not a rail vehicle, if nothing drives it or if it does not tell.
 */
std::optional<EngineDrive> GetEngineDrive(const Engine *e)
{
	if (e->type != VehicleType::Train) return std::nullopt;
	const RailVehicleInfo &rvi = e->VehInfo<RailVehicleInfo>();
	if (rvi.railveh_type == RailVehicleType::Wagon) return std::nullopt;

	bool needs_wires = rvi.intended_railtypes.Any();
	for (RailType rt : rvi.intended_railtypes) needs_wires &= HasRailCatenary(rt);

	return GetEngineDrive({
		.engclass = rvi.engclass,
		.running_cost_class = rvi.running_cost_class,
		.has_power = e->GetPower() != 0,
		.needs_wires = needs_wires,
		.never_smokes = HasBit(rvi.visual_effect, VE_DISABLE_EFFECT) && rvi.visual_effect != VE_DEFAULT && !e->info.callback_mask.Test(VehicleCallbackMask::VisualEffect),
	});
}

/**
 * Get the word for what drives an engine.
 * @param drive What drives it.
 * @return The text.
 */
StringID GetEngineDriveName(EngineDrive drive)
{
	return STR_ENGINE_DRIVE_STEAM + to_underlying(drive);
}

/**
 * Get the mark for what drives an engine.
 * @param drive What drives it.
 * @return The mark.
 */
SmallMark GetEngineDriveMark(EngineDrive drive)
{
	return static_cast<SmallMark>(to_underlying(SmallMark::DriveSteam) + to_underlying(drive));
}

/**
 * Count the letters of a text.
 * @param text The text, without codes.
 * @return Their number.
 */
static size_t CountLetters(std::string_view text)
{
	const Utf8View view{text};
	return std::distance(view.begin(), view.end());
}

/**
 * Add a letter or a code to a text.
 * @param text The text.
 * @param c The letter.
 */
static void AppendUtf8(std::string &text, char32_t c)
{
	const auto [buffer, length] = EncodeUtf8(c);
	text.append(buffer, length);
}

/** A line of the text of a graphics set. */
struct FactsLine {
	std::string text{};     ///< The line as it is shown, with its colours, but without what is green.
	std::string letters{};  ///< Only what is read of it.
	size_t count = 0;       ///< The number of its letters.
	bool has_value = false; ///< Whether a golden value stands in it.
};

/**
 * Is a line a short fact, and not a part of a story?
 * @param line The line.
 * @return \c true for a value with its heading, and for a few words of any kind that are not a sentence.
 */
static bool IsShortFact(const FactsLine &line)
{
	static constexpr size_t LONGEST_HEADING = 45;
	static constexpr size_t LONGEST_PLAIN_VALUE = 160; ///< With its heading, if the value has no colour of its own.
	static constexpr size_t LONGEST_WORDS = 60;
	static constexpr size_t SHORTEST_SENTENCE = 40;

	const std::string_view letters = line.letters;
	if (const size_t colon = letters.find(": "); colon != std::string_view::npos && colon > 0) {
		const std::string_view heading = letters.substr(0, colon);
		if (CountLetters(heading) <= LONGEST_HEADING && heading.find(". ") == std::string_view::npos) {
			return line.has_value || line.count <= LONGEST_PLAIN_VALUE;
		}
	}
	if (line.count >= SHORTEST_SENTENCE && letters.ends_with('.')) return false;
	return line.count <= LONGEST_WORDS;
}

/**
 * Take the stories out of the text that a graphics set shows for a vehicle, so that its short facts are left.
 *
 * Many sets hand over one text for everything. The CZTR sets write a story in dark green, and some of them in black. After it, facts may go on. What other sets write has no such colours, so
 * there the form of a line decides.
 * @param text The text, with its colours.
 * @return The lines with short facts, or an empty text if there are none.
 */
std::string GetShortFacts(std::string_view text)
{
	std::string result;
	std::vector<char32_t> pushed;
	char32_t colour = SCC_BLACK;
	char32_t written = 0; // The colour that the line has now.
	FactsLine line;

	auto finish = [&]() {
		while (line.letters.ends_with(' ')) line.letters.pop_back();
		line.count = CountLetters(line.letters);
		if (line.count > 0 && IsShortFact(line)) {
			if (!result.empty()) result += '\n';
			result += line.text;
		}
		line = {};
		written = 0;
	};

	StringConsumer consumer{text};
	while (consumer.AnyBytesLeft()) {
		const char32_t c = consumer.ReadUtf8();
		if (c == '\n') {
			finish();
		} else if (c == SCC_PUSH_COLOUR) {
			pushed.push_back(colour);
		} else if (c == SCC_POP_COLOUR) {
			if (!pushed.empty()) {
				colour = pushed.back();
				pushed.pop_back();
			}
		} else if (IsInsideMM(c, SCC_BLUE, SCC_COLOUR)) {
			colour = c;
		} else if (colour != SCC_GREEN && colour != SCC_DKGREEN) {
			const bool blank = c == ' ' || c == 0x00A0;
			if (blank && line.letters.empty()) continue; // Lines begin below each other.
			if (written != colour) AppendUtf8(line.text, colour);
			written = colour;
			AppendUtf8(line.text, c);
			if (IsInsideMM(c, SCC_CONTROL_START, SCC_SPRITE_END + 1)) continue; // Neither a letter nor a colour.
			AppendUtf8(line.letters, c);
			if (!blank && colour == SCC_GOLD) line.has_value = true;
		}
	}
	finish();
	return result;
}

/**
 * Leave out the words before the short facts. They are the same for every vehicle, so nobody finds one by them.
 * @param facts What #GetShortFacts has made.
 * @return Only what is told, a line for each fact.
 */
std::string GetValuesOfFacts(std::string_view facts)
{
	std::string result;
	char32_t colour = SCC_BLACK;
	StringConsumer consumer{facts};
	while (consumer.AnyBytesLeft()) {
		const char32_t c = consumer.ReadUtf8();
		if (IsInsideMM(c, SCC_BLUE, SCC_COLOUR)) {
			colour = c;
		} else if (c == '\n' || colour == SCC_GOLD) {
			AppendUtf8(result, c);
		}
	}
	return result;
}

/**
 * Take away the empty lines at the end of a text of a graphics set, which would leave an empty place in the window.
 * @param text The text, with its colours.
 * @return The text up to its last letter.
 */
std::string_view TrimEmptyLines(std::string_view text)
{
	size_t end = 0;
	StringConsumer consumer{text};
	while (consumer.AnyBytesLeft()) {
		const char32_t c = consumer.ReadUtf8();
		if (c != '\n' && c != ' ' && !IsInsideMM(c, SCC_BLUE, SCC_COLOUR) && c != SCC_PUSH_COLOUR && c != SCC_POP_COLOUR) end = consumer.GetBytesRead();
	}
	return text.substr(0, end);
}
